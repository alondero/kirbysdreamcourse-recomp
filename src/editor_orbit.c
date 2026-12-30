#include "editor_orbit.h"
#include "course_camera.h"
#include "course_geometry.h"
#include "course_terrain.h"
#include "decomp_scene_memory.h"
#include "editor_map.h"
#include "editor_view.h"
#include "hole_editor.h"
#include "host_parallel.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    MAX_WIDTH = 1024 * KDC_ORBIT_SCALE, MAX_HEIGHT = 224 * KDC_ORBIT_SCALE, BAND_ROWS = 32,
    MAX_CELLS = KDC_EDITOR_MAX_CELLS, TRIANGLES_PER_CELL = 12
};

typedef struct {
    double x, y, z, u, v;
} MeshVertex;

typedef struct {
    MeshVertex vertex[3];
    unsigned cell;
    uint8_t wall; /* 0: top, otherwise 1 + the side it faces */
} MeshTriangle;

typedef struct {
    double x[3], y[3], depth[3], u[3], v[3], z[3];
    unsigned cell;
    uint8_t wall;
    uint32_t color;
} ProjectedTriangle;

static KdcCourseCamera camera = {.zoom = 1};
static bool home_pending = true;
static unsigned stamp;
static int view_width = 256;
static int origin_x, origin_y; /* canvas cell of the geometry's first */
static uint8_t orbit_ram[0x20000];
static unsigned ram_revision;
static bool ram_valid;
static KdcCourseGeometry geometry;
static bool geometry_valid;

static MeshTriangle *mesh_triangles;
static double (*mesh_centers)[2], (*mesh_walls)[2];
static unsigned mesh_count, mesh_capacity, mesh_wall_count, mesh_wall_capacity;
static unsigned mesh_width, mesh_height;
static uint8_t mesh_shape[MAX_CELLS], mesh_elevation[MAX_CELLS];
static bool mesh_valid;

static ProjectedTriangle *projected;
static unsigned projected_count, projected_capacity;
static const KdcTerrain *projected_terrain;

static float *depth_buffer;
static size_t depth_capacity;

static void UpdateCameraHome(void);

static double Clamp(double value, double low, double high)
{
    return value < low ? low : value > high ? high : value;
}

void KdcEditorOrbitReset(void)
{
    KdcCameraReset(&camera);
    home_pending = true;
    ++stamp;
    /* Keep a reset immediately usable by mouse panning even when the next
     * input arrives before the next draw. Geometry from the previous scene is
     * enough to re-establish the same hole-centre target. */
    if (geometry_valid) UpdateCameraHome();
}

void KdcEditorOrbitInput(int horizontal, int vertical, bool reset, double seconds)
{
    if (reset) {
        KdcEditorOrbitReset();
        return;
    }
    ++stamp;
    KdcCameraStep(&camera, horizontal, vertical, false, seconds);
}

void KdcEditorOrbitDrag(double dx, double dy)
{
    if (!isfinite(dx) || !isfinite(dy)) return;
    camera.active = true;
    ++stamp;
    camera.yaw = remainder(camera.yaw + dx * 0.008, 2.0 * 3.14159265358979323846);
    camera.zoom = Clamp(camera.zoom * exp2(-dy * 0.01), 0.25, 4.0);
}

void KdcEditorOrbitZoom(double steps)
{
    if (!isfinite(steps)) return;
    camera.active = true;
    ++stamp;
    camera.zoom = Clamp(camera.zoom * exp2(steps * 0.25), 0.15, 4.0);
}

void KdcEditorOrbitPan(double dx, double dy)
{
    if (!isfinite(dx) || !isfinite(dy) || !(camera.zoom > 0)) return;
    double c = cos(camera.yaw), s = sin(camera.yaw);
    double horizontal = dx / camera.zoom;
    double planar = 2.0 * dy / camera.zoom;
    double right = c * horizontal + s * planar;
    double forward = -s * horizontal + c * planar;
    camera.target_x -= (right + forward) / 64.0;
    camera.target_y -= (right - forward) / 64.0;
    camera.target_x = Clamp(camera.target_x, 0, KDC_EDITOR_SIZE);
    camera.target_y = Clamp(camera.target_y, 0, KDC_EDITOR_SIZE);
    camera.active = true;
    ++stamp;
}

unsigned KdcEditorOrbitStamp(void) { return stamp; }

static void BuildDraftRam(void)
{
    if (ram_valid && ram_revision == kdc_editor.revision) return;
    memset(orbit_ram, 0, sizeof(orbit_ram));
    KdcEditorLoadMap(orbit_ram, false);
    KdcEditorLoadMap(orbit_ram, true);
    /* Growing the hole towards the first row or column renumbers its cells;
     * the picture must stay where it was. */
    int x, y;
    KdcEditorCropOrigin(&x, &y);
    camera.target_x -= x - origin_x;
    camera.target_y -= y - origin_y;
    origin_x = x;
    origin_y = y;
    ram_revision = kdc_editor.revision;
    ram_valid = true;
    geometry_valid = false;
    mesh_valid = false;
}

static bool PrepareGeometry(const uint8_t *rom, size_t rom_size)
{
    BuildDraftRam();
    if (geometry_valid) return true;
    geometry_valid = KdcCourseGeometryInit(&geometry, orbit_ram, sizeof(orbit_ram), rom, rom_size);
    return geometry_valid;
}

static void UpdateCameraHome(void)
{
    int width, height;
    if (!home_pending) return;
    KdcEditorDimensions(&width, &height);
    double x = width * 0.5, y = height * 0.5, z = 1;
    (void)KdcCourseGeometrySample(&geometry, x, y, &z);
    camera.target_x = x;
    camera.target_y = y;
    camera.target_z = z;
    camera.lead_x = camera.lead_y = 0;
    /* Close enough to fill the space the interface leaves free. */
    double span = width + height;
    camera.zoom = fmax(0.15, fmin(1.5, fmin((view_width - 60) / (32 * span),
                                            136 / (16 * span + 32))));
    home_pending = false;
}

static bool MeshPush(MeshVertex a, MeshVertex b, MeshVertex c, unsigned cell, uint8_t wall)
{
    double ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z;
    double vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
    double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    if (nx * nx + ny * ny + nz * nz < 1e-18) return true;
    if (mesh_count == mesh_capacity) return false;
    mesh_triangles[mesh_count++] = (MeshTriangle){{a, b, c}, cell, wall};
    return true;
}

static bool MeshMatches(void)
{
    size_t cells = (size_t)geometry.width * geometry.height;
    return mesh_valid && mesh_width == geometry.width && mesh_height == geometry.height &&
        !memcmp(mesh_shape, geometry.ram + CELL_SHAPES, cells) &&
        !memcmp(mesh_elevation, geometry.ram + CELL_ELEVATIONS, cells);
}

static bool MeshUpdate(void)
{
    size_t cells = (size_t)geometry.width * geometry.height;
    if (MeshMatches()) return true;
    mesh_valid = false;
    mesh_count = mesh_wall_count = 0;
    if (cells > MAX_CELLS) return false;
    if (cells * TRIANGLES_PER_CELL > mesh_capacity) {
        MeshTriangle *grown = realloc(mesh_triangles,
            cells * TRIANGLES_PER_CELL * sizeof(*mesh_triangles));
        if (!grown) return false;
        mesh_triangles = grown;
        mesh_capacity = (unsigned)(cells * TRIANGLES_PER_CELL);
    }
    double (*centers)[2] = realloc(mesh_centers, cells * sizeof(*centers));
    if (!centers) return false;
    mesh_centers = centers;
    if (cells * 2 > mesh_wall_capacity) {
        double (*walls)[2] = realloc(mesh_walls, cells * 2 * sizeof(*walls));
        if (!walls) return false;
        mesh_walls = walls;
        mesh_wall_capacity = (unsigned)(cells * 2);
    }
    static const double corners[5][2] = {{0,0},{1,0},{1,1},{0,1},{0.5,0.5}};
    static const int neighbor_x[4] = {0,1,0,-1};
    static const int neighbor_y[4] = {-1,0,1,0};
    const double base_height = 0;
    for (unsigned y = 0; y < geometry.height; ++y)
        for (unsigned x = 0; x < geometry.width; ++x)
            for (unsigned edge = 0; edge < 2; ++edge) {
                double u = edge ? 1 : 0.5, v = edge ? 0.5 : 0, z, neighbor;
                if (!KdcCourseCellHeight(&geometry, x, y, u, v, &z)) continue;
                int nx = (int)x + neighbor_x[edge], ny = (int)y + neighbor_y[edge];
                if (nx >= 0 && ny >= 0 && KdcCourseCellHeight(&geometry,
                    (unsigned)nx, (unsigned)ny, x + u - nx, y + v - ny, &neighbor)) continue;
                if (z <= base_height) continue;
                KdcCourseGeometryProject(&geometry, x + u, y + v, (z + base_height) * 0.5,
                    &mesh_walls[mesh_wall_count][0], &mesh_walls[mesh_wall_count][1]);
                ++mesh_wall_count;
            }
    for (unsigned y = 0; y < geometry.height; ++y)
        for (unsigned x = 0; x < geometry.width; ++x) {
            unsigned cell = y * geometry.width + x;
            MeshVertex vertices[5];
            bool valid = true;
            for (unsigned i = 0; i < 5; ++i) {
                MeshVertex *v = &vertices[i];
                v->x = x + corners[i][0];
                v->y = y + corners[i][1];
                if (!KdcCourseCellHeight(&geometry, x, y, corners[i][0], corners[i][1], &v->z)) {
                    valid = false;
                    break;
                }
                KdcCourseGeometryProject(&geometry, v->x, v->y, v->z, &v->u, &v->v);
            }
            mesh_centers[cell][0] = mesh_centers[cell][1] = 0;
            if (!valid) continue;
            mesh_centers[cell][0] = vertices[4].u;
            mesh_centers[cell][1] = vertices[4].v;
            for (unsigned i = 0; i < 4; ++i) {
                unsigned next = (i + 1) & 3;
                if (!MeshPush(vertices[i], vertices[next], vertices[4], cell, 0)) return false;
                MeshVertex lower_a = vertices[i], lower_b = vertices[next];
                int nx = (int)x + neighbor_x[i], ny = (int)y + neighbor_y[i];
                double za = base_height, zb = base_height;
                if (nx >= 0 && ny >= 0) {
                    (void)KdcCourseCellHeight(&geometry, (unsigned)nx, (unsigned)ny,
                        lower_a.x - nx, lower_a.y - ny, &za);
                    (void)KdcCourseCellHeight(&geometry, (unsigned)nx, (unsigned)ny,
                        lower_b.x - nx, lower_b.y - ny, &zb);
                }
                lower_a.z = fmin(lower_a.z, za);
                lower_b.z = fmin(lower_b.z, zb);
                KdcCourseGeometryProject(&geometry, lower_a.x, lower_a.y, lower_a.z,
                                         &lower_a.u, &lower_a.v);
                KdcCourseGeometryProject(&geometry, lower_b.x, lower_b.y, lower_b.z,
                                         &lower_b.u, &lower_b.v);
                if (!MeshPush(vertices[i], lower_a, lower_b, cell, (uint8_t)(i + 1)) ||
                    !MeshPush(vertices[i], lower_b, vertices[next], cell, (uint8_t)(i + 1))) return false;
            }
        }
    mesh_width = geometry.width;
    mesh_height = geometry.height;
    memcpy(mesh_shape, geometry.ram + CELL_SHAPES, cells);
    memcpy(mesh_elevation, geometry.ram + CELL_ELEVATIONS, cells);
    mesh_valid = true;
    return true;
}

static uint32_t TerrainColor(const KdcTerrain *terrain, double u, double v)
{
    if (!terrain) return 0;
    int x = (int)floor(u) - terrain->left;
    int y = (int)floor(v) - terrain->top;
    if (x < 0 || x >= terrain->width || y < 0 || y >= terrain->height) return 0;
    unsigned ink = terrain->native[(size_t)y * terrain->width + x];
    return ink ? terrain->colors[ink] : 0;
}

/* The same lookup in the enlarged artwork. */
static uint32_t TerrainColorHd(const KdcTerrain *terrain, double u, double v)
{
    if (!terrain->hd) return TerrainColor(terrain, u, v);
    int x = (int)floor((u - terrain->left) * kKdcTerrainScale);
    int y = (int)floor((v - terrain->top) * kKdcTerrainScale);
    if (x < 0 || x >= terrain->width * kKdcTerrainScale ||
        y < 0 || y >= terrain->height * kKdcTerrainScale) return 0;
    unsigned ink = terrain->hd[(size_t)y * terrain->width * kKdcTerrainScale + x];
    return ink ? terrain->colors[ink] : 0;
}

static uint32_t Shade(uint32_t color, unsigned percent)
{
    unsigned r = ((color >> 16) & 255) * percent / 100, g = ((color >> 8) & 255) * percent / 100;
    return 0xff000000u | r << 16 | g << 8 | (color & 255) * percent / 100;
}

/* The camera drawing onto a surface `scale` times the logical frame. */
static KdcCourseCamera ScaledCamera(int scale)
{
    KdcCourseCamera scaled = camera;
    scaled.zoom *= scale;
    return scaled;
}

static bool ProjectMesh(int width, int height, int scale)
{
    KdcCourseCamera view = ScaledCamera(scale);
    width *= scale;
    height *= scale;
    if (!MeshUpdate()) return false;
    if (mesh_count > projected_capacity) {
        ProjectedTriangle *grown = realloc(projected, mesh_count * sizeof(*projected));
        if (!grown) return false;
        projected = grown;
        projected_capacity = mesh_count;
    }
    KdcCameraPoint o = KdcCameraProject(&view, 0, 0, 0, width, height);
    KdcCameraPoint px = KdcCameraProject(&view, 1, 0, 0, width, height);
    KdcCameraPoint py = KdcCameraProject(&view, 0, 1, 0, width, height);
    KdcCameraPoint pz = KdcCameraProject(&view, 0, 0, 1, width, height);
    unsigned r = 0, g = 0, b = 0, samples = 0;
    for (unsigned i = 0; i < mesh_wall_count; ++i) {
        uint32_t color = TerrainColor(projected_terrain, mesh_walls[i][0], mesh_walls[i][1]);
        if (!color) continue;
        r += (color >> 16) & 255;
        g += (color >> 8) & 255;
        b += color & 255;
        ++samples;
    }
    uint32_t wall_color = samples ? 0xff000000u | (r / samples << 16) |
        (g / samples << 8) | b / samples : 0xff5a5348;
    unsigned last_cell = ~0u;
    uint32_t top_color = 0xff739a52;
    projected_count = 0;
    for (unsigned i = 0; i < mesh_count; ++i) {
        MeshTriangle *source = &mesh_triangles[i];
        ProjectedTriangle *out = &projected[projected_count];
        for (unsigned k = 0; k < 3; ++k) {
            MeshVertex *v = &source->vertex[k];
            out->x[k] = o.x + (px.x - o.x) * v->x + (py.x - o.x) * v->y + (pz.x - o.x) * v->z;
            out->y[k] = o.y + (px.y - o.y) * v->x + (py.y - o.y) * v->y + (pz.y - o.y) * v->z;
            out->depth[k] = o.depth + (px.depth - o.depth) * v->x +
                (py.depth - o.depth) * v->y + (pz.depth - o.depth) * v->z;
            out->z[k] = v->z;
            out->u[k] = v->u;
            out->v[k] = v->v;
        }
        out->cell = source->cell;
        out->wall = source->wall;
        if (!source->wall) {
            if (source->cell != last_cell) {
                last_cell = source->cell;
                top_color = TerrainColor(projected_terrain,
                    mesh_centers[source->cell][0], mesh_centers[source->cell][1]);
                if (!top_color) top_color = 0xff739a52;
            }
            out->color = top_color;
        } else {
            /* Light from the left, as the original walls are drawn. */
            static const uint8_t light[4] = {100, 74, 80, 92};
            out->color = Shade(wall_color, light[source->wall - 1]);
        }
        ++projected_count;
    }
    return true;
}

static bool PrepareScene(const uint8_t *rom, size_t rom_size, int width, int height,
                         int scale, bool art)
{
    if (!rom || rom_size != 0x100000 || width < 1 || width > MAX_WIDTH / scale ||
        height < 1 || height > MAX_HEIGHT / scale || !PrepareGeometry(rom, rom_size))
        return false;
    if (width != view_width) {
        view_width = width;
        KdcCameraReset(&camera);
        home_pending = true;
    }
    UpdateCameraHome();
    projected_terrain = NULL;
    if (art && KdcEditorPrepareCourseArt(rom, rom_size))
        projected_terrain = KdcTerrainFromTiles(KdcEditorCourseChars(),
            KdcEditorCourseTerrainPalette(), orbit_ram, true);
    return ProjectMesh(width, height, scale);
}

static double Edge(double ax, double ay, double bx, double by, double x, double y)
{
    return (x - ax) * (by - ay) - (y - ay) * (bx - ax);
}

static bool TriangleWeights(const ProjectedTriangle *triangle, double x, double y,
                            double weights[3])
{
    double area = Edge(triangle->x[1], triangle->y[1], triangle->x[2], triangle->y[2],
                       triangle->x[0], triangle->y[0]);
    if (fabs(area) < 1e-9) return false;
    weights[0] = Edge(triangle->x[1], triangle->y[1], triangle->x[2], triangle->y[2], x, y) / area;
    weights[1] = Edge(triangle->x[2], triangle->y[2], triangle->x[0], triangle->y[0], x, y) / area;
    weights[2] = Edge(triangle->x[0], triangle->y[0], triangle->x[1], triangle->y[1], x, y) / area;
    return weights[0] >= -1e-7 && weights[1] >= -1e-7 && weights[2] >= -1e-7;
}

static double TriangleValue(const ProjectedTriangle *triangle, const double value[3],
                            const double weights[3])
{
    (void)triangle;
    return value[0] * weights[0] + value[1] * weights[1] + value[2] * weights[2];
}

bool KdcEditorOrbitCellAt(float fx, float fy, int width, int height,
                          const uint8_t *rom, size_t rom_size,
                          int *cell_x, int *cell_y)
{
    if (!cell_x || !cell_y || !isfinite(fx) || !isfinite(fy) ||
        !PrepareScene(rom, rom_size, width, height, 1, false))
        return false;
    double x = fx + 0.5, y = fy + 0.5, weights[3];
    double best_depth = -DBL_MAX;
    int best = -1;
    for (unsigned i = 0; i < projected_count; ++i) {
        ProjectedTriangle *triangle = &projected[i];
        if (!TriangleWeights(triangle, x, y, weights)) continue;
        double depth = TriangleValue(triangle, triangle->depth, weights);
        if (depth > best_depth) {
            best_depth = depth;
            best = (int)i;
        }
    }
    if (best >= 0) {
        unsigned cell = projected[best].cell;
        *cell_x = origin_x + (int)(cell % geometry.width);
        *cell_y = origin_y + (int)(cell / geometry.width);
        return true;
    }
    double wx, wy, depth;
    if (!KdcCameraUnprojectPlane(&camera, x, y, 1.0, width, height, &wx, &wy, &depth))
        return false;
    int cx = origin_x + (int)floor(wx), cy = origin_y + (int)floor(wy);
    if (cx < 0 || cx >= KDC_EDITOR_SIZE || cy < 0 || cy >= KDC_EDITOR_SIZE ||
        kdc_editor.cells[cy][cx].terrain)
        return false;
    *cell_x = cx;
    *cell_y = cy;
    return true;
}

static void ViewLine(KdcCanvas *c, const KdcCourseCamera *view, double x0, double y0, double z0,
                     double x1, double y1, double z1, float thickness, uint32_t color)
{
    KdcCameraPoint a = KdcCameraProject(view, x0, y0, z0, c->width, c->height);
    KdcCameraPoint b = KdcCameraProject(view, x1, y1, z1, c->width, c->height);
    KdcCanvasLine(c, (float)a.x * c->aspect, (float)a.y, (float)b.x * c->aspect, (float)b.y,
                  thickness, color);
}

typedef struct {
    KdcCanvas *canvas;
    KdcCourseCamera view;
    uint32_t background;
} OrbitScene;

/* Edges of neighbouring triangles share samples exactly, so no seam shows. */
static void RasterTriangle(const ProjectedTriangle *t, KdcCanvas *c)
{
    double min_x = fmin(t->x[0], fmin(t->x[1], t->x[2])), max_x = fmax(t->x[0], fmax(t->x[1], t->x[2]));
    double min_y = fmin(t->y[0], fmin(t->y[1], t->y[2])), max_y = fmax(t->y[0], fmax(t->y[1], t->y[2]));
    int left = (int)fmax(0, floor(min_x)), right = (int)fmin(c->width - 1, ceil(max_x));
    int top = (int)fmax(c->clip_y0, floor(min_y)), bottom = (int)fmin(c->clip_y1 - 1, ceil(max_y));
    double area = Edge(t->x[1], t->y[1], t->x[2], t->y[2], t->x[0], t->y[0]);
    if (fabs(area) < 1e-9 || left > right) return;
    double step0 = (t->y[2] - t->y[1]) / area, step1 = (t->y[0] - t->y[2]) / area;
    for (int y = top; y <= bottom; ++y) {
        double px = left + 0.5, py = y + 0.5;
        double w0 = Edge(t->x[1], t->y[1], t->x[2], t->y[2], px, py) / area;
        double w1 = Edge(t->x[2], t->y[2], t->x[0], t->y[0], px, py) / area;
        float *depths = depth_buffer + (size_t)y * c->width;
        uint32_t *row = c->pixels + (size_t)y * c->stride;
        for (int x = left; x <= right; ++x, w0 += step0, w1 += step1) {
            double w2 = 1 - w0 - w1;
            if (w0 < -1e-7 || w1 < -1e-7 || w2 < -1e-7) continue;
            float depth = (float)(t->depth[0] * w0 + t->depth[1] * w1 + t->depth[2] * w2);
            if (depth < depths[x]) continue;
            uint32_t color = t->color;
            if (t->wall) {
                /* One course of stone for each step of height. */
                double z = t->z[0] * w0 + t->z[1] * w1 + t->z[2] * w2;
                if (z - floor(z) < 0.07) color = Shade(color, 86);
            } else if (projected_terrain) {
                uint32_t texel = TerrainColorHd(projected_terrain,
                    t->u[0] * w0 + t->u[1] * w1 + t->u[2] * w2,
                    t->v[0] * w0 + t->v[1] * w1 + t->v[2] * w2);
                if (texel) color = texel;
            }
            depths[x] = depth;
            row[x] = color;
        }
    }
}

typedef struct {
    unsigned object;
    double screen_x, screen_y, depth;
} EditorObject;
static EditorObject objects[MAX_CELLS];
static unsigned object_count;

static int CompareObjects(const void *av, const void *bv)
{
    const EditorObject *a = av, *b = bv;
    return a->depth < b->depth ? -1 : a->depth > b->depth;
}

static void PrepareObjects(const KdcCourseCamera *view, int width, int height)
{
    object_count = 0;
    for (int y = 0; y < (int)geometry.height; ++y)
        for (int x = 0; x < (int)geometry.width; ++x) {
            unsigned object = kdc_editor.cells[origin_y + y][origin_x + x].object;
            if (!object || !KdcEditorObjectImage(object) || object_count == MAX_CELLS) continue;
            double z = 1;
            (void)KdcCourseCellHeight(&geometry, (unsigned)x, (unsigned)y, 0.5, 0.5, &z);
            KdcCameraPoint point = KdcCameraProject(view, x + 0.5, y + 0.5, z, width, height);
            objects[object_count++] = (EditorObject){object, point.x, point.y, point.depth};
        }
    qsort(objects, object_count, sizeof(*objects), CompareObjects);
}

static void DrawObject(const EditorObject *object, double zoom, KdcCanvas *c)
{
    const KdcImage *image = KdcEditorObjectImage(object->object);
    double scale = zoom / 4; /* surface pixels per image pixel */
    double left = object->screen_x - image->anchor_x * scale;
    double top = object->screen_y - image->anchor_y * scale;
    int y1 = (int)ceil(top + image->height * scale), x1 = (int)ceil(left + image->width * scale);
    for (int y = (int)fmax(c->clip_y0, floor(top)); y < y1 && y < c->clip_y1; ++y) {
        int sy = (int)floor((y + 0.5 - top) / scale);
        if (sy < 0 || sy >= image->height) continue;
        for (int x = (int)fmax(0, floor(left)); x < x1 && x < c->width; ++x) {
            int sx = (int)floor((x + 0.5 - left) / scale);
            if (sx < 0 || sx >= image->width) continue;
            uint32_t color = image->levels[0][(size_t)sy * image->width + sx];
            if (color >> 24 < 128 ||
                object->depth < depth_buffer[(size_t)y * c->width + x] - 0.5) continue;
            c->pixels[(size_t)y * c->stride + x] = color | 0xff000000u;
        }
    }
}

static void DrawBand(void *context, unsigned index)
{
    const OrbitScene *scene = context;
    KdcCanvas c = *scene->canvas;
    c.clip_y0 = (int)index * BAND_ROWS;
    c.clip_y1 = c.clip_y0 + BAND_ROWS < c.height ? c.clip_y0 + BAND_ROWS : c.height;
    for (int y = c.clip_y0; y < c.clip_y1; ++y)
        for (int x = 0; x < c.width; ++x) {
            c.pixels[(size_t)y * c.stride + x] = scene->background;
            depth_buffer[(size_t)y * c.width + x] = -FLT_MAX;
        }
    for (int i = 0; i <= KDC_EDITOR_SIZE; ++i) {
        ViewLine(&c, &scene->view, i - origin_x, -origin_y, 1,
                 i - origin_x, KDC_EDITOR_SIZE - origin_y, 1, 1.6f, 0x50ffffff);
        ViewLine(&c, &scene->view, -origin_x, i - origin_y, 1,
                 KDC_EDITOR_SIZE - origin_x, i - origin_y, 1, 1.6f, 0x50ffffff);
    }
    for (unsigned i = 0; i < projected_count; ++i) RasterTriangle(&projected[i], &c);
    for (unsigned i = 0; i < object_count; ++i) DrawObject(&objects[i], scene->view.zoom, &c);
}

static void DrawSelection(KdcCanvas *c, const KdcCourseCamera *view)
{
    int x = kdc_editor.x - origin_x, y = kdc_editor.y - origin_y;
    static const double corners[4][2] = {{0,0},{1,0},{1,1},{0,1}};
    double z[4];
    for (unsigned i = 0; i < 4; ++i) {
        z[i] = 1;
        if (x >= 0 && y >= 0 && x < (int)geometry.width && y < (int)geometry.height)
            (void)KdcCourseCellHeight(&geometry, (unsigned)x, (unsigned)y,
                                      corners[i][0], corners[i][1], &z[i]);
    }
    for (int pass = 0; pass < 2; ++pass)
        for (unsigned i = 0; i < 4; ++i) {
            unsigned j = (i + 1) & 3;
            ViewLine(c, view, x + corners[i][0], y + corners[i][1], z[i],
                     x + corners[j][0], y + corners[j][1], z[j],
                     pass ? 4 : 8, pass ? 0xffffe04a : 0xa02c2350);
        }
}

void KdcEditorOrbitDrawCourse(KdcCanvas *canvas, bool show_cell,
                              const uint8_t *rom, size_t rom_size)
{
    int width = canvas->width / KDC_ORBIT_SCALE, height = canvas->height / KDC_ORBIT_SCALE;
    if (!PrepareScene(rom, rom_size, width, height, KDC_ORBIT_SCALE, true)) return;
    size_t pixels = (size_t)canvas->width * canvas->height;
    if (pixels > depth_capacity) {
        float *grown = realloc(depth_buffer, pixels * sizeof(*grown));
        if (!grown) return;
        depth_buffer = grown;
        depth_capacity = pixels;
    }
    OrbitScene scene = {canvas, ScaledCamera(KDC_ORBIT_SCALE), 0xff182048};
    if (KdcEditorPrepareCourseArt(rom, rom_size)) {
        unsigned rgb = KdcEditorCoursePalette()[0];
        unsigned r = rgb & 31, g = (rgb >> 5) & 31, b = (rgb >> 10) & 31;
        scene.background = 0xff000000u | ((r << 3 | r >> 2) << 16) |
            ((g << 3 | g >> 2) << 8) | (b << 3 | b >> 2);
    }
    PrepareObjects(&scene.view, canvas->width, canvas->height);
    KdcParallelFor((unsigned)((canvas->height + BAND_ROWS - 1) / BAND_ROWS), DrawBand, &scene);
    if (show_cell) DrawSelection(canvas, &scene.view);
    /* The enlarged artwork of a big hole arrives over a few frames. */
    if (projected_terrain && !projected_terrain->hd) ++stamp;
}

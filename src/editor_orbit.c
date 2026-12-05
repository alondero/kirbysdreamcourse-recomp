#include "editor_orbit.h"
#include "course_camera.h"
#include "course_geometry.h"
#include "course_terrain.h"
#include "editor_map.h"
#include "editor_view.h"
#include "hole_editor.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    MAX_WIDTH = 1024, MAX_HEIGHT = 224,
    MAX_CELLS = KDC_EDITOR_MAX_CELLS, TRIANGLES_PER_CELL = 12
};

typedef struct {
    double x, y, z, u, v;
} MeshVertex;

typedef struct {
    MeshVertex vertex[3];
    unsigned cell;
    bool wall;
} MeshTriangle;

typedef struct {
    double x[3], y[3], depth[3], u[3], v[3];
    unsigned cell;
    bool wall;
    uint32_t color;
} ProjectedTriangle;

static KdcCourseCamera camera = {.zoom = 1};
static bool home_pending = true;
static unsigned home_width, home_height;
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

static uint32_t frame[MAX_HEIGHT][MAX_WIDTH];
static float depth_buffer[MAX_HEIGHT][MAX_WIDTH];

static void UpdateCameraHome(void);

static double Clamp(double value, double low, double high)
{
    return value < low ? low : value > high ? high : value;
}

void KdcEditorOrbitReset(void)
{
    KdcCameraReset(&camera);
    home_pending = true;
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
    KdcCameraStep(&camera, horizontal, vertical, false, seconds);
}

void KdcEditorOrbitDrag(double dx, double dy)
{
    if (!isfinite(dx) || !isfinite(dy)) return;
    camera.active = true;
    camera.yaw = remainder(camera.yaw + dx * 0.008, 2.0 * 3.14159265358979323846);
    camera.zoom = Clamp(camera.zoom * exp2(-dy * 0.01), 0.25, 4.0);
}

void KdcEditorOrbitZoom(double steps)
{
    if (!isfinite(steps)) return;
    camera.active = true;
    camera.zoom = Clamp(camera.zoom * exp2(steps * 0.25), 0.25, 4.0);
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
}

static void BuildDraftRam(void)
{
    if (ram_valid && ram_revision == kdc_editor.revision) return;
    memset(orbit_ram, 0, sizeof(orbit_ram));
    KdcEditorLoadMap(orbit_ram, false);
    KdcEditorLoadMap(orbit_ram, true);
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
    KdcEditorDimensions(&width, &height);
    if (!home_pending && (width == (int)home_width && height == (int)home_height)) return;
    double x = width * 0.5, y = height * 0.5, z = 1;
    (void)KdcCourseGeometrySample(&geometry, x, y, &z);
    camera.target_x = x;
    camera.target_y = y;
    camera.target_z = z;
    camera.lead_x = camera.lead_y = 0;
    home_width = (unsigned)width;
    home_height = (unsigned)height;
    home_pending = false;
}

static bool MeshPush(MeshVertex a, MeshVertex b, MeshVertex c, unsigned cell, bool wall)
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
        !memcmp(mesh_shape, geometry.ram + 0x6b90, cells) &&
        !memcmp(mesh_elevation, geometry.ram + 0x7390, cells);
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
                if (!MeshPush(vertices[i], vertices[next], vertices[4], cell, false)) return false;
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
                if (!MeshPush(vertices[i], lower_a, lower_b, cell, true) ||
                    !MeshPush(vertices[i], lower_b, vertices[next], cell, true)) return false;
            }
        }
    mesh_width = geometry.width;
    mesh_height = geometry.height;
    memcpy(mesh_shape, geometry.ram + 0x6b90, cells);
    memcpy(mesh_elevation, geometry.ram + 0x7390, cells);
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

static bool ProjectMesh(int width, int height)
{
    if (!MeshUpdate()) return false;
    if (mesh_count > projected_capacity) {
        ProjectedTriangle *grown = realloc(projected, mesh_count * sizeof(*projected));
        if (!grown) return false;
        projected = grown;
        projected_capacity = mesh_count;
    }
    KdcCameraPoint o = KdcCameraProject(&camera, 0, 0, 0, width, height);
    KdcCameraPoint px = KdcCameraProject(&camera, 1, 0, 0, width, height);
    KdcCameraPoint py = KdcCameraProject(&camera, 0, 1, 0, width, height);
    KdcCameraPoint pz = KdcCameraProject(&camera, 0, 0, 1, width, height);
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
            out->color = wall_color;
        }
        ++projected_count;
    }
    return true;
}

static bool PrepareScene(const uint8_t *rom, size_t rom_size, int width, int height, bool art)
{
    if (!rom || rom_size != 0x100000 || width < 1 || width > MAX_WIDTH ||
        height < 1 || height > MAX_HEIGHT || !PrepareGeometry(rom, rom_size))
        return false;
    UpdateCameraHome();
    projected_terrain = NULL;
    if (art && KdcEditorPrepareCourseArt(rom, rom_size))
        projected_terrain = KdcTerrainFromTiles(KdcEditorCourseChars(),
            KdcEditorCourseTerrainPalette(), orbit_ram, false);
    return ProjectMesh(width, height);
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
        !PrepareScene(rom, rom_size, width, height, false))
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
        *cell_x = (int)(cell % geometry.width);
        *cell_y = (int)(cell / geometry.width);
        return true;
    }
    double wx, wy, depth;
    if (!KdcCameraUnprojectPlane(&camera, x, y, 1.0, width, height, &wx, &wy, &depth))
        return false;
    int cx = (int)floor(wx), cy = (int)floor(wy);
    if (cx < 0 || cx >= KDC_EDITOR_SIZE || cy < 0 || cy >= KDC_EDITOR_SIZE ||
        kdc_editor.cells[cy][cx].terrain)
        return false;
    *cell_x = cx;
    *cell_y = cy;
    return true;
}

static void Plot(int x, int y, uint32_t color)
{
    if (x >= 0 && x < MAX_WIDTH && y >= 0 && y < MAX_HEIGHT) frame[y][x] = color;
}

static void DrawLine(KdcCameraPoint a, KdcCameraPoint b, uint32_t color, bool dotted)
{
    int steps = (int)ceil(fmax(fabs(b.x - a.x), fabs(b.y - a.y)));
    if (steps < 1) steps = 1;
    for (int i = 0; i <= steps; ++i) {
        if (dotted && (i & 1)) continue;
        double t = (double)i / steps;
        Plot((int)floor(a.x + (b.x - a.x) * t), (int)floor(a.y + (b.y - a.y) * t), color);
    }
}

static void DrawVoidGuides(int width, int height)
{
    static const double corners[4][2] = {{0,0},{1,0},{1,1},{0,1}};
    for (int y = 0; y < KDC_EDITOR_SIZE; ++y)
        for (int x = 0; x < KDC_EDITOR_SIZE; ++x) {
            if (kdc_editor.cells[y][x].terrain) continue;
            KdcCameraPoint p[4];
            bool offscreen = true;
            for (unsigned i = 0; i < 4; ++i) {
                p[i] = KdcCameraProject(&camera, x + corners[i][0], y + corners[i][1], 1,
                                        width, height);
                if (p[i].x >= -64 && p[i].x < width + 64 && p[i].y >= -64 && p[i].y < height + 64)
                    offscreen = false;
            }
            if (offscreen) continue;
            for (unsigned i = 0; i < 4; ++i)
                DrawLine(p[i], p[(i + 1) & 3], 0xff777088, true);
        }
}

static void RasterTriangle(const ProjectedTriangle *triangle, int width, int height)
{
    double min_x = fmin(triangle->x[0], fmin(triangle->x[1], triangle->x[2]));
    double max_x = fmax(triangle->x[0], fmax(triangle->x[1], triangle->x[2]));
    double min_y = fmin(triangle->y[0], fmin(triangle->y[1], triangle->y[2]));
    double max_y = fmax(triangle->y[0], fmax(triangle->y[1], triangle->y[2]));
    int left = (int)fmax(0, floor(min_x));
    int right = (int)fmin(width - 1, ceil(max_x));
    int top = (int)fmax(0, floor(min_y));
    int bottom = (int)fmin(height - 1, ceil(max_y));
    double weights[3];
    for (int y = top; y <= bottom; ++y)
        for (int x = left; x <= right; ++x) {
            if (!TriangleWeights(triangle, x + 0.5, y + 0.5, weights)) continue;
            double depth = TriangleValue(triangle, triangle->depth, weights);
            if (depth < depth_buffer[y][x]) continue;
            uint32_t color = triangle->color;
            if (!triangle->wall && projected_terrain) {
                double u = TriangleValue(triangle, triangle->u, weights);
                double v = TriangleValue(triangle, triangle->v, weights);
                uint32_t texel = TerrainColor(projected_terrain, u, v);
                if (texel) color = texel;
            }
            depth_buffer[y][x] = (float)depth;
            frame[y][x] = color;
        }
}

typedef struct {
    unsigned object;
    double screen_x, screen_y, depth, scale;
} EditorObject;

static int CompareObjects(const void *av, const void *bv)
{
    const EditorObject *a = av, *b = bv;
    return a->depth < b->depth ? -1 : a->depth > b->depth;
}

static void DrawObjects(int width, int height)
{
    static EditorObject objects[MAX_CELLS];
    unsigned count = 0;
    for (int y = 0; y < (int)geometry.height; ++y)
        for (int x = 0; x < (int)geometry.width; ++x) {
            unsigned object = kdc_editor.cells[y][x].object;
            int pose_width, pose_height;
            if (!object || !KdcEditorObjectPose(object, &pose_width, &pose_height)) continue;
            double z = 1;
            (void)KdcCourseCellHeight(&geometry, (unsigned)x, (unsigned)y, 0.5, 0.5, &z);
            KdcCameraPoint point = KdcCameraProject(&camera, x + 0.5, y + 0.5, z,
                                                    width, height);
            objects[count++] = (EditorObject){object, point.x, point.y,
                point.depth, camera.zoom};
        }
    qsort(objects, count, sizeof(*objects), CompareObjects);
    for (unsigned n = 0; n < count; ++n) {
        EditorObject *object = &objects[n];
        int pose_width, pose_height;
        const uint32_t *pose = KdcEditorObjectPose(object->object, &pose_width, &pose_height);
        if (!pose) continue;
        double scale = object->scale;
        int out_width = (int)fmax(1, floor(pose_width * scale + 0.5));
        int out_height = (int)fmax(1, floor(pose_height * scale + 0.5));
        int left = (int)floor(object->screen_x - out_width * 0.5);
        int top = (int)floor(object->screen_y - out_height + 4 * scale);
        if (object->object >= 0x50 && object->object <= 0x52) top -= (int)(16 * scale);
        if (object->object >= 0xac && object->object <= 0xae) top -= (int)(16 * scale);
        for (int dy = 0; dy < out_height; ++dy) {
            int py = top + dy;
            if (py < 0 || py >= height) continue;
            int sy = (int)(dy / scale);
            if (sy < 0 || sy >= pose_height) continue;
            for (int dx = 0; dx < out_width; ++dx) {
                int px = left + dx;
                if (px < 0 || px >= width) continue;
                int sx = (int)(dx / scale);
                if (sx < 0 || sx >= pose_width) continue;
                uint32_t color = pose[sy * pose_width + sx];
                if (color && object->depth >= depth_buffer[py][px] - 0.5) {
                    depth_buffer[py][px] = (float)object->depth;
                    frame[py][px] = color;
                }
            }
        }
    }
}

static void DrawSelection(int width, int height)
{
    int x = kdc_editor.x, y = kdc_editor.y;
    if (x < 0 || x >= KDC_EDITOR_SIZE || y < 0 || y >= KDC_EDITOR_SIZE) return;
    static const double corners[4][2] = {{0,0},{1,0},{1,1},{0,1}};
    KdcCameraPoint p[4];
    for (unsigned i = 0; i < 4; ++i) {
        double z = 1;
        if (x < (int)geometry.width && y < (int)geometry.height)
            (void)KdcCourseCellHeight(&geometry, (unsigned)x, (unsigned)y,
                                      corners[i][0], corners[i][1], &z);
        p[i] = KdcCameraProject(&camera, x + corners[i][0], y + corners[i][1], z,
                                width, height);
    }
    for (unsigned i = 0; i < 4; ++i)
        DrawLine(p[i], p[(i + 1) & 3], 0xffffed82, false);
}

void KdcEditorOrbitDrawCourse(uint32_t *dst, int stride, int width, int height,
                              int scale, const uint8_t *rom, size_t rom_size)
{
    if (!dst || stride < width || scale < 1 || width > MAX_WIDTH || height > MAX_HEIGHT ||
        !PrepareScene(rom, rom_size, width, height, true))
        return;
    uint32_t background = 0xff182048;
    if (KdcEditorPrepareCourseArt(rom, rom_size)) {
        unsigned rgb = KdcEditorCoursePalette()[0];
        unsigned r = rgb & 31, g = (rgb >> 5) & 31, b = (rgb >> 10) & 31;
        background = 0xff000000u | ((r << 3 | r >> 2) << 16) |
            ((g << 3 | g >> 2) << 8) | (b << 3 | b >> 2);
    }
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            frame[y][x] = background;
            depth_buffer[y][x] = -FLT_MAX;
        }
    DrawVoidGuides(width, height);
    for (unsigned i = 0; i < projected_count; ++i)
        RasterTriangle(&projected[i], width, height);
    DrawObjects(width, height);
    DrawSelection(width, height);
    for (int y = 0; y < height; ++y) {
        uint32_t *row = dst + (size_t)y * scale * stride;
        const uint32_t *source = frame[y];
        if (scale == 1) {
            memcpy(row, source, (size_t)width * sizeof(*row));
        } else {
            for (int x = 0; x < width * scale; ++x) row[x] = source[x / scale];
            for (int i = 1; i < scale; ++i)
                memcpy(row + (size_t)i * stride, row, (size_t)width * scale * sizeof(*row));
        }
    }
}

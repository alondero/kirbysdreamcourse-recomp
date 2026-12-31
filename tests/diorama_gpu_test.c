/* What the GPU makes of docs/diorama.md: a small course of plain colours, without a ROM. */
#include "course_orbit_raster.h"
#include "gl_fixture.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SCALE = 4, WIDTH = 256 * SCALE, HEIGHT = 224 * SCALE, SIDE = 16 };
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while (0)

static uint32_t picture[HEIGHT][WIDTH], other[HEIGHT][WIDTH];
static KdcCourseGrid grid;
static KdcOrbitFace faces[SIDE * SIDE * 16];
static unsigned face_count;
static KdcCourseCamera camera;
static KdcOrbitGpuScene scene;

/* The same scenes for both renderers. The second projects the course itself. */
static const struct Renderer {
    void (*prewarm)(int, int);
    const KdcOrbitGpuAtlas *(*begin)(void);
    unsigned (*compose)(const KdcOrbitGpuScene *);
    unsigned (*depth)(void);
    bool (*read)(unsigned, uint8_t *, size_t, int, int);
} renderers[2] = {
    {KdcOrbitGlPrewarm, KdcOrbitGlBegin, KdcOrbitGlCompose, KdcOrbitGlDepth, KdcOrbitGlReadback},
    {KdcOrbitHwPrewarm, KdcOrbitHwBegin, KdcOrbitHwCompose, KdcOrbitHwDepth, KdcOrbitHwReadback},
}, *renderer = renderers;
static KdcOrbitVertex vertices[3 * SIDE * SIDE * 16];
static unsigned vertex_count;
static uint32_t mesh_colors[KDC_ORBIT_COLORS];

static double Luma(uint32_t c) { return 0.299 * ((c >> 16) & 255) + 0.587 * ((c >> 8) & 255) + 0.114 * (c & 255); }

/* The mean of a small square about a course position. */
static double At(uint32_t (*image)[WIDTH], double x, double y, double z)
{
    const KdcCameraPoint p = KdcCameraProject(&camera, x, y, z, WIDTH, HEIGHT);
    double sum = 0;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx) {
            const int px = (int)p.x + dx, py = (int)p.y + dy;
            CHECK(px >= 0 && py >= 0 && px < WIDTH && py < HEIGHT);
            sum += Luma(image[py][px]);
        }
    return sum / 25;
}

typedef struct Point { double x, y, z; } Point;

/* The planes that ProjectFaces of course_orbit.c makes, for one plain triangle. */
static void Triangle(Point a, Point b, Point c, const double normal[3], unsigned material, uint32_t color)
{
    KdcCourseCamera parallel = camera;
    parallel.fov = 0;
    const double k = KdcCameraPerspective(&camera, HEIGHT);
    double pivot_x, pivot_y;
    KdcCameraPivot(&camera, WIDTH, HEIGHT, &pivot_x, &pivot_y);
    const Point corner[3] = {a, b, c};
    KdcCameraPoint p[3];
    for (unsigned i = 0; i < 3; ++i) {
        KdcOrbitVertex *v = &vertices[vertex_count++];
        *v = (KdcOrbitVertex){.x = (float)corner[i].x, .y = (float)corner[i].y, .z = (float)corner[i].z,
                              .cell = (uint16_t)material};
        for (unsigned n = 0; n < 3; ++n) v->normal[n] = (int8_t)lround(127 * normal[n]);
    }
    mesh_colors[material] = (color & 0xffffff) | material << 24;
    for (unsigned i = 0; i < 3; ++i) {
        p[i] = KdcCameraProject(&parallel, corner[i].x, corner[i].y, corner[i].z, WIDTH, HEIGHT);
        const double q = 1 / (1 - k * p[i].depth);
        p[i].x = pivot_x + (p[i].x - pivot_x) * q;
        p[i].y = pivot_y + (p[i].y - pivot_y) * q;
        p[i].depth *= q;
    }
    const double area = (p[2].x - p[0].x) * (p[1].y - p[0].y) - (p[2].y - p[0].y) * (p[1].x - p[0].x);
    if (fabs(area) < 1e-6) return;
    KdcOrbitFace *f = &faces[face_count];
    *f = (KdcOrbitFace){.color = color, .material = material};
    f->left = (int)fmax(0, floor(fmin(p[0].x, fmin(p[1].x, p[2].x))));
    f->right = (int)fmin(WIDTH - 1, ceil(fmax(p[0].x, fmax(p[1].x, p[2].x))));
    f->top = (int)fmax(0, floor(fmin(p[0].y, fmin(p[1].y, p[2].y))));
    f->bottom = (int)fmin(HEIGHT - 1, ceil(fmax(p[0].y, fmax(p[1].y, p[2].y))));
    if (f->left > f->right || f->top > f->bottom) return;
    for (unsigned i = 0; i < 3; ++i) {
        const KdcCameraPoint s = p[(i + 1) % 3], e = p[(i + 2) % 3];
        const double wx = (e.y - s.y) / area, wy = -(e.x - s.x) / area;
        f->weight[i][0] = wx;
        f->weight[i][1] = wy;
        f->weight[i][2] = (-s.x * (e.y - s.y) + s.y * (e.x - s.x)) / area + 0.5 * (wx + wy);
        f->slope_sign[i] = wx > 0 ? 1 : wx < 0 ? -1 : 0;
        f->inv_slope[i] = wx ? -1 / wx : 0;
        for (unsigned n = 0; n < 3; ++n) f->depth[n] += p[i].depth * f->weight[i][n];
        f->normal[i] = (float)normal[i];
    }
    ++face_count;
}

static void Face3(Point a, Point b, Point c, Point inside, unsigned material, uint32_t color)
{
    const double u[3] = {(b.x - a.x) * KDC_CELL_LENGTH, (b.y - a.y) * KDC_CELL_LENGTH, (b.z - a.z) * KDC_STEP_LENGTH};
    const double v[3] = {(c.x - a.x) * KDC_CELL_LENGTH, (c.y - a.y) * KDC_CELL_LENGTH, (c.z - a.z) * KDC_STEP_LENGTH};
    double n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    double size = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (size < 1e-9) return;
    if (n[0] * (a.x - inside.x) + n[1] * (a.y - inside.y) + n[2] * (a.z - inside.z) < 0) size = -size;
    for (unsigned k = 0; k < 3; ++k) n[k] /= size;
    Triangle(a, b, c, n, material, color);
}

/* Corners in the grid's order. */
static const int kCorner[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
static const int kAcross[4][2] = {{3, 2}, {0, 3}, {1, 0}, {2, 1}};
static const int kBeside[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};

static void Build(void)
{
    face_count = vertex_count = 0;
    for (unsigned y = 0; y < SIDE; ++y)
        for (unsigned x = 0; x < SIDE; ++x) {
            const float *cell = grid.cells[y * SIDE + x];
            const Point middle = {x + 0.5, y + 0.5, cell[4]}, below = {x + 0.5, y + 0.5, -50};
            for (unsigned i = 0; i < 4; ++i) {
                const unsigned n = (i + 1) & 3;
                const Point a = {x + kCorner[i][0], y + kCorner[i][1], cell[i]};
                const Point b = {x + kCorner[n][0], y + kCorner[n][1], cell[n]};
                Face3(a, b, middle, below, (unsigned)cell[5], 0xff808080);
                const int nx = (int)x + kBeside[i][0], ny = (int)y + kBeside[i][1];
                /* The same two corners as the neighbour has them. */
                double foot_a = 0, foot_b = 0;
                if (nx >= 0 && ny >= 0 && nx < SIDE && ny < SIDE) {
                    foot_a = grid.cells[ny * SIDE + nx][kAcross[i][0]];
                    foot_b = grid.cells[ny * SIDE + nx][kAcross[i][1]];
                }
                if (foot_a >= a.z && foot_b >= b.z) continue;
                const Point c = {a.x, a.y, foot_a}, d = {b.x, b.y, foot_b};
                Face3(a, c, d, middle, KDC_MATERIAL_CLIFF, 0xff808080);
                Face3(a, d, b, middle, KDC_MATERIAL_CLIFF, 0xff808080);
            }
        }
}

static void Cell(unsigned x, unsigned y, float a, float b, float c, float d, KdcMaterial material)
{
    float *cell = grid.cells[y * SIDE + x];
    const float all[8] = {a, b, c, d, (a + b + c + d) / 4, (float)material, 1, 0};
    memcpy(cell, all, sizeof(all));
    grid.top = fmaxf(grid.top, fmaxf(fmaxf(a, b), fmaxf(c, d)));
    ++grid.revision;
}

static void Prepare(int mode, bool contact)
{
    static KdcOrbitTexture none;
    static uint32_t colors[128];
    none.colors = colors;
    Build();
    scene = (KdcOrbitGpuScene){
        .width = WIDTH, .height = HEIGHT, .scale = SCALE, .samples = 1, .faces = faces,
        .face_count = face_count, .texture = &none, .backdrop = 0xff203050,
        .perspective = KdcCameraPerspective(&camera, HEIGHT), .grid = &grid,
        .yaw = camera.yaw, .pitch = KdcCameraPitch(&camera),
    };
    KdcCameraPivot(&camera, WIDTH, HEIGHT, &scene.pivot_x, &scene.pivot_y);
    static uint64_t revision;
    scene.mesh = (KdcOrbitMesh){.vertices = vertices, .vertex_count = vertex_count, .revision = ++revision,
                                .colors = mesh_colors};
    KdcCourseCamera flat = camera;
    flat.fov = 0;
    const KdcCameraPoint o = KdcCameraProject(&flat, 0, 0, 0, WIDTH, HEIGHT);
    scene.mesh.origin[0] = (float)(o.x - scene.pivot_x);
    scene.mesh.origin[1] = (float)(o.y - scene.pivot_y);
    scene.mesh.origin[2] = (float)o.depth;
    for (unsigned k = 0; k < 3; ++k) {
        const KdcCameraPoint p = KdcCameraProject(&flat, k == 0, k == 1, k == 2, WIDTH, HEIGHT);
        scene.mesh.axes[k][0] = (float)(p.x - o.x);
        scene.mesh.axes[k][1] = (float)(p.y - o.y);
        scene.mesh.axes[k][2] = (float)(p.depth - o.depth);
    }
    KdcLightFor(mode, contact, 0x6080c0, &scene.light);
    KdcCourseCamera parallel = camera;
    parallel.fov = 0;
    double w[4][3];
    for (unsigned k = 0; k < 4; ++k)
        CHECK(KdcCameraUnproject(&parallel, k == 1, k == 2, k == 3, WIDTH, HEIGHT, &w[k][0], &w[k][1], &w[k][2]));
    for (unsigned k = 0; k < 3; ++k) {
        scene.world_origin[k] = (float)w[0][k];
        for (unsigned axis = 0; axis < 3; ++axis) scene.to_world[axis * 3 + k] = (float)(w[axis + 1][k] - w[0][k]);
    }
}

static void Compose(uint32_t (*out)[WIDTH])
{
    CHECK(renderer->begin());
    const unsigned texture = renderer->compose(&scene);
    CHECK(texture && glGetError() == GL_NO_ERROR);
    CHECK(renderer->read(texture, (uint8_t *)out, sizeof(out[0]), WIDTH, HEIGHT));
}

static void View(double yaw, double fov)
{
    KdcCameraReset(&camera);
    camera.active = true;
    camera.yaw = yaw;
    camera.fov = fov;
    camera.target_x = camera.target_y = 8;
    camera.zoom = SCALE * 0.42;
    camera.target_z = 1;
}

static void Course(void)
{
    memset(&grid, 0, sizeof(grid));
    grid.width = grid.height = SIDE;
    for (unsigned y = 0; y < SIDE; ++y)
        for (unsigned x = 0; x < SIDE; ++x) Cell(x, y, 1, 1, 1, 1, KDC_MATERIAL_GRASS);
    /* A ridge along y: up towards +x, then down. The sun is towards -x. */
    for (unsigned y = 2; y < 6; ++y) {
        Cell(5, y, 1, 2, 2, 1, KDC_MATERIAL_GRASS);
        Cell(6, y, 2, 1, 1, 2, KDC_MATERIAL_GRASS);
    }
    /* A block with cliffs, and a pond. */
    for (unsigned y = 9; y < 11; ++y)
        for (unsigned x = 9; x < 11; ++x) Cell(x, y, 4, 4, 4, 4, KDC_MATERIAL_GRASS);
    for (unsigned y = 9; y < 12; ++y)
        for (unsigned x = 3; x < 6; ++x) Cell(x, y, 1, 1, 1, 1, KDC_MATERIAL_WATER);
}

/* KDC_DIORAMA_PICTURE names a PPM to look at. */
static void Save(void)
{
    const char *name = getenv("KDC_DIORAMA_PICTURE");
    FILE *file = name ? fopen(name, "wb") : NULL;
    if (!file) return;
    fprintf(file, "P6 %d %d 255\n", WIDTH, HEIGHT);
    for (unsigned y = 0; y < HEIGHT; ++y)
        for (unsigned x = 0; x < WIDTH; ++x)
            for (int shift = 16; shift >= 0; shift -= 8) fputc((picture[y][x] >> shift) & 255, file);
    fclose(file);
}

/* A slope towards the sun against one away from it, from above so that both are in full view. */
static double Slopes(int mode, double *flat)
{
    View(0, 0);
    KdcCameraSetPitch(&camera, 1.2);
    Course();
    Prepare(mode, false);
    Compose(picture);
    Save();
    *flat = At(picture, 8, 6.5, 1);
    const double sunny = At(picture, 5.5, 3.5, 1.5), shaded = At(picture, 6.5, 3.5, 1.5);
    fprintf(stderr, "flat %.1f, towards the sun %.1f, away %.1f (%.2f)\n", *flat, sunny, shaded, sunny / shaded);
    CHECK(sunny > *flat && shaded < *flat);
    return sunny / shaded;
}

static void Slope(void)
{
    double flat;
    const double rich = Slopes(KDC_LIGHT_RICH, &flat);
    CHECK(fabs(flat - 128) <= 2);                                      /* open ground keeps its colour */
    CHECK(rich >= 1.10 && rich <= 1.65);
    const double subtle = Slopes(KDC_LIGHT_SUBTLE, &flat);
    CHECK(subtle > 1.03 && subtle < rich);
}

static void Light(double fov)
{
    View(0, fov);
    Course();
    Prepare(KDC_LIGHT_OFF, false);
    scene.grid = NULL;
    Compose(other);
    Prepare(KDC_LIGHT_OFF, false);
    Compose(picture);
    CHECK(!memcmp(picture, other, sizeof(picture)));                   /* off is exactly off */
    CHECK(picture[HEIGHT / 2][WIDTH / 2] == 0xff808080);

    Prepare(KDC_LIGHT_RICH, true);
    Compose(picture);
    /* The block's shadow falls to +x, and its foot is dark even where the sun comes in. */
    const double shadow = At(picture, 11.6, 10, 1), open = At(picture, 14, 10, 1);
    fprintf(stderr, "in the block's shadow %.1f, past it %.1f\n", shadow, open);
    CHECK(shadow < open * 0.85);
    Prepare(KDC_LIGHT_OFF, true);
    Compose(picture);
    /* The -y side of the block is in view. */
    const double foot = At(picture, 10, 8.86, 1), away = At(picture, 10, 7.5, 1);
    fprintf(stderr, "at the foot %.1f, away from it %.1f\n", foot, away);
    CHECK(foot < away * 0.95 && fabs(away - 128) <= 2);
}

static void Water(void)
{
    View(0, 0);
    Course();
    Prepare(KDC_LIGHT_RICH, false);
    scene.seconds = 2;
    Compose(picture);
    Compose(other);
    CHECK(!memcmp(picture, other, sizeof(picture)));
    scene.seconds = 2 + 15 / 60.0;
    Compose(other);
    unsigned moved = 0, elsewhere = 0;
    for (double y = 8.1; y < 13; y += 0.1)
        for (double x = 2.1; x < 7; x += 0.1) {
            const KdcCameraPoint p = KdcCameraProject(&camera, x, y, 1, WIDTH, HEIGHT);
            const bool changed = picture[(int)p.y][(int)p.x] != other[(int)p.y][(int)p.x];
            if (x > 3.1 && x < 5.9 && y > 9.1 && y < 11.9) moved += changed;
            else if (x < 2.9 || x > 6.1 || y < 8.9 || y > 12.1) elsewhere += changed;
        }
    fprintf(stderr, "water: %u of 784 places moved\n", moved);
    CHECK(moved > 200 && !elsewhere);
}

static void Actor(void)
{
    View(0, 25 * KDC_CAMERA_PI / 180);
    Course();
    Prepare(KDC_LIGHT_RICH, false);
    Compose(other);
    const KdcOrbitCaster ball = {7.5f, 13.0f, 1.0f + 8 / 18.475f, 8, 0};
    scene.casters = &ball;
    scene.caster_count = 1;
    Compose(picture);
    /* The shadow of its centre: along the sun to the ground. */
    const double t = 8 / scene.light.sun[2];
    const double x = 7.5 - scene.light.sun[0] * t / KDC_CELL_LENGTH, y = 13 - scene.light.sun[1] * t / KDC_CELL_LENGTH;
    CHECK(At(picture, x, y, 1) < 0.80 * At(other, x, y, 1));
    CHECK(fabs(At(picture, 5.0, 13, 1) - At(other, 5.0, 13, 1)) < 1);
}

static KdcProp Ball(double x, double y, double z)
{
    KdcShapeRange ranges[KDC_SHAPES];
    unsigned count;
    KdcShapeVertices(ranges, &count);
    const double axes[9] = {18, 0, 0, 0, 18, 0, 0, 0, 18}, at[3] = {x, y, z};
    KdcProp p = {.first = ranges[KDC_SHAPE_SPHERE].first, .count = ranges[KDC_SHAPE_SPHERE].count, .opacity = 1,
                 .gloss = 0.5f, .reaches = 1, .round = true, .ramp = true, .colors = {0xff80c0, 0xd04080, 0x902050}};
    KdcPropPlace(&p, axes, at);
    return p;
}

/* docs/models.md: round shapes, what hides them, the way through the cup, and a glow. */
static void Solids(void)
{
    KdcShapeRange ranges[KDC_SHAPES];
    unsigned count;
    const KdcPropVertex *shapes = KdcShapeVertices(ranges, &count);
    View(0, 25 * KDC_CAMERA_PI / 180);
    Course();
    Prepare(KDC_LIGHT_RICH, false);
    Compose(other);
    KdcProp item = Ball(6, 13, 2.2);
    KdcProps props = {.items = &item, .count = 1};
    props.sources[KDC_PROP_SHAPES].vertices = shapes;
    props.sources[KDC_PROP_SHAPES].count = count;
    scene.props = &props;
    Compose(picture);
    /* Across the ball: light on the side of the sun, dark on the other, and smooth between. */
    const KdcCameraPoint p = KdcCameraProject(&camera, 6, 13, 2.2, WIDTH, HEIGHT);
    const double radius = 18 * KdcCameraScaleAt(&camera, p.depth, HEIGHT) * 0.98;
    unsigned inside = 0, shades = 0, outside = 0;
    double steepest = 0;
    static bool seen[256];
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            const double away = hypot(x - p.x, y - p.y);
            const bool changed = picture[y][x] != other[y][x];
            if (away > radius * 1.1 + 2) { outside += changed; continue; }
            if (away > radius * 0.9) continue;
            inside += changed;
            const unsigned luma = (unsigned)Luma(picture[y][x]);
            if (!seen[luma]) { seen[luma] = true; ++shades; }
            if (away < radius * 0.7) steepest = fmax(steepest, fabs(Luma(picture[y][x]) - Luma(picture[y][x + 1])));
        }
    fprintf(stderr, "ball: %u pixels of radius %.1f, %u shades, steepest %.1f, elsewhere %u\n", inside, radius, shades, steepest, outside);
    CHECK(!outside && inside > 0.95 * KDC_CAMERA_PI * pow(radius * 0.9, 2) && shades > 40 && steepest < 12);

    /* Behind the block: hidden, but with a cue it still shows, faintly. */
    item = Ball(10, 11.7, 1.6);
    Compose(picture);
    const KdcCameraPoint behind = KdcCameraProject(&camera, 10, 11.7, 1.6, WIDTH, HEIGHT);
    item = Ball(10, 8.3, 1.6);
    Compose(picture);
    const KdcCameraPoint before = KdcCameraProject(&camera, 10, 8.3, 1.6, WIDTH, HEIGHT);
    const bool first_hidden = picture[(int)before.y][(int)before.x] == other[(int)before.y][(int)before.x];
    item = first_hidden ? Ball(10, 8.3, 1.6) : Ball(10, 11.7, 1.6);
    const KdcCameraPoint spot = first_hidden ? before : behind;
    Compose(picture);
    const uint32_t plain = other[(int)spot.y][(int)spot.x], hidden = picture[(int)spot.y][(int)spot.x];
    item.cue = true;
    Compose(picture);
    const uint32_t cue = picture[(int)spot.y][(int)spot.x];
    fprintf(stderr, "behind the block: ground %06x, hidden %06x, with a cue %06x\n", plain & 0xffffff, hidden & 0xffffff, cue & 0xffffff);
    CHECK(hidden == plain && cue != plain && ((cue >> 16) & 255) > ((plain >> 16) & 255) + 20);

    /* A cup: its floor shows below the ground, nothing past its mouth, and a ball goes down in it. */
    KdcProp cup[2] = {{.kind = KDC_PROP_WELL, .first = ranges[KDC_SHAPE_CUP_WELL].first,
                       .count = ranges[KDC_SHAPE_CUP_WELL].count, .opacity = 1, .colors = {0x4060ff}, .reaches = 1}, Ball(6, 13, 0.2)};
    const double wide[9] = {24, 0, 0, 0, 24, 0, 0, 0, 24}, at[3] = {6, 13, 1.05};
    KdcPropPlace(&cup[0], wide, at);
    props.items = cup;
    View(0, 25 * KDC_CAMERA_PI / 180);
    KdcCameraSetPitch(&camera, 1.2);
    Prepare(KDC_LIGHT_RICH, false);
    Compose(other);
    scene.props = &props;
    Compose(picture);
    const double floor_ = At(picture, 6, 13, 1.05), ground = At(other, 6, 13, 1.05);
    fprintf(stderr, "cup: ground %.1f, down in it %.1f\n", ground, floor_);
    CHECK(floor_ < ground * 0.75 && fabs(At(picture, 6, 13.8, 1) - At(other, 6, 13.8, 1)) < 0.5);
    props.count = 2;
    Compose(picture);
    CHECK(At(picture, 6, 13, 0.2 + 18 / 18.475) > floor_ + 20);         /* its top, under the ground's height */

    /* A glow adds light, and with nothing to draw the picture is as before. */
    KdcProp ring = {.kind = KDC_PROP_GLOW, .first = ranges[KDC_SHAPE_SHADOW].first, .count = ranges[KDC_SHAPE_SHADOW].count,
                    .opacity = 0.5f, .glow = 1, .colors = {0x8080ff}};
    const double above[3] = {6, 13, 1.1};
    KdcPropPlace(&ring, wide, above);
    props.items = &ring;
    props.count = 1;
    Compose(picture);
    CHECK(At(picture, 6, 13, 1.1) > ground + 20);
    props.count = 0;
    Compose(picture);
    CHECK(!memcmp(picture, other, sizeof(picture)));
    fputs("solids ok\n", stderr);
}

static void Sky(void)
{
    static const uint8_t blue[256 * 256] = {0};
    uint32_t colors[32] = {0};
    for (unsigned night = 0; night < 2; ++night) {
        KdcSky sky;
        KdcSkyFromScenery(blue, 1 + night, colors, night ? 0xff101028 : 0xff3050e0, &sky);
        CHECK(sky.stars == (night != 0));
        View(0, 25 * KDC_CAMERA_PI / 180);
        KdcCameraSetPitch(&camera, 0.5);
        Course();
        Prepare(KDC_LIGHT_OFF, false);
        scene.face_count = scene.mesh.vertex_count = 0;
        scene.sky = sky;
        /* All the way around: every step is as small as its neighbours, the last one too. */
        int worst = 0;
        for (unsigned i = 0; i <= 1; ++i) {
            scene.yaw = i * 2 * KDC_CAMERA_PI;
            Compose(i ? other : picture);
        }
        unsigned colors_seen = 0;
        static uint8_t seen[1 << 15];
        memset(seen, 0, sizeof(seen));
        for (unsigned y = 0; y < HEIGHT; ++y)
            for (unsigned x = 0; x < WIDTH; ++x) {
                for (unsigned shift = 0; shift < 24; shift += 8)
                    worst = abs((int)((picture[y][x] >> shift) & 255) - (int)((other[y][x] >> shift) & 255)) > worst ?
                        abs((int)((picture[y][x] >> shift) & 255) - (int)((other[y][x] >> shift) & 255)) : worst;
                const uint32_t c = picture[y][x];
                uint8_t *s = &seen[((c >> 19) & 31) << 10 | ((c >> 11) & 31) << 5 | ((c >> 3) & 31)];
                colors_seen += !*s;
                *s = 1;
            }
        fprintf(stderr, "%s: %d levels between 0 and 360 degrees, %u colours\n", night ? "night" : "day",
                worst, colors_seen);
        CHECK(worst < 4 && colors_seen > 20);
        /* A turn past the seam moves the same picture sideways: compare with atan's mapping. */
        const double turn = 0.05;
        scene.yaw = 2 * KDC_CAMERA_PI - turn;
        Compose(picture);
        double off = 0;
        unsigned places = 0;
        for (unsigned y = 40; y < HEIGHT; y += 16)
            for (unsigned x = 200; x < WIDTH - 200; x += 16) {
                const double aspect = (double)WIDTH / HEIGHT;
                const double angle = atan(((x + 0.5) / WIDTH - 0.5) * aspect * 0.75) + turn;
                const int there = (int)((tan(angle) / (aspect * 0.75) + 0.5) * WIDTH);
                off += fabs(Luma(picture[y][there]) - Luma(other[y][x]));
                ++places;
            }
        CHECK(off / places < 3);
    }
}

static void Particles(void)
{
    View(0, 0);
    Course();
    Prepare(KDC_LIGHT_OFF, false);
    Compose(other);
    const KdcCameraPoint front = KdcCameraProject(&camera, 8, 6.5, 1.6, WIDTH, HEIGHT);
    /* Behind the block as the camera sees it: cells with less depth there. */
    const KdcCameraPoint wall = KdcCameraProject(&camera, 10, 10, 2.5, WIDTH, HEIGHT);
    KdcParticleInstance spots[2] = {
        {(float)front.x, (float)front.y, 20, (float)front.depth + 6, 0, 1, 0.1f, 0xffffffff, KDC_PARTICLE_STAR},
        {(float)wall.x, (float)wall.y, 20, (float)wall.depth - 200, 0, 1, 0.1f, 0xffffffff, KDC_PARTICLE_STAR},
    };
    scene.particles = spots;
    scene.particle_count = 2;
    Compose(picture);
    CHECK(Luma(picture[(int)front.y][(int)front.x]) > Luma(other[(int)front.y][(int)front.x]) + 60);
    CHECK(picture[(int)wall.y][(int)wall.x] == other[(int)wall.y][(int)wall.x]);
    /* Every kind draws, and only within its square. */
    for (unsigned kind = 0; kind < KDC_PARTICLE_KINDS; ++kind) {
        scene.particle_count = 1;
        spots[0].kind = kind;
        Compose(picture);
        unsigned inside = 0, outside = 0;
        for (int y = 0; y < HEIGHT; ++y)
            for (int x = 0; x < WIDTH; ++x) {
                if (picture[y][x] == other[y][x]) continue;
                if (fabs(x - front.x) <= 30 && fabs(y - front.y) <= 30) ++inside; else ++outside;
            }
        CHECK(inside > 40 && !outside);
    }
}

static float FloatAt(unsigned texture, int x, int y)
{
    unsigned fbo;
    float value;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glReadPixels(x, y, 1, 1, GL_RED, GL_FLOAT, &value);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    return value;
}

/* The depth that a display shader reads: right after the light has read it too, and only when it
 * was asked for and the picture was made. */
static void Depth(void)
{
    View(0.3, 30 * KDC_CAMERA_PI / 180);
    Course();
    for (int mode = KDC_LIGHT_OFF; mode <= KDC_LIGHT_RICH; ++mode) {
        Prepare(mode, mode != KDC_LIGHT_OFF);
        Compose(other);
        CHECK(!renderer->depth());
        scene.want_depth = true;
        Compose(picture);
        CHECK(!memcmp(picture, other, sizeof(picture)));
        const unsigned depth = renderer->depth();
        CHECK(depth);
        static const double spots[][3] = {{8, 6.5, 1}, {4.5, 10.5, 1}, {10, 10, 4}, {3, 14, 1}};
        for (unsigned i = 0; i < 4; ++i) {
            const KdcCameraPoint p = KdcCameraProject(&camera, spots[i][0], spots[i][1], spots[i][2], WIDTH, HEIGHT);
            CHECK(fabs(FloatAt(depth, (int)p.x, (int)p.y) - p.depth) < 3);
        }
        CHECK(FloatAt(depth, 2, 2) < -1e30f);
        /* A picture that fails leaves no old depth behind. */
        scene.scale = 0;
        CHECK(!renderer->compose(&scene) && !renderer->depth());
    }
}

/* What the host's presenter set stays set. */
static void State(void)
{
    View(0, 0);
    Course();
    Prepare(KDC_LIGHT_RICH, true);
    CHECK(renderer->begin());
    glViewport(3, 5, 70, 90);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_GREATER);
    glEnable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ZERO, GL_DST_ALPHA, GL_ONE);
    CHECK(renderer->compose(&scene));
    GLint view[4], func, blend[2], unit, fbo;
    GLboolean mask;
    glGetIntegerv(GL_VIEWPORT, view);
    glGetIntegerv(GL_DEPTH_FUNC, &func);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blend[0]);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blend[1]);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &mask);
    CHECK(view[0] == 3 && view[1] == 5 && view[2] == 70 && view[3] == 90 && !mask && func == GL_GREATER);
    CHECK(blend[0] == GL_ONE && blend[1] == GL_DST_ALPHA && unit == GL_TEXTURE0 && !fbo);
    CHECK(glIsEnabled(GL_SCISSOR_TEST) && glIsEnabled(GL_BLEND));
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
}

/* Another grid with the same number is another grid. */
static void Grids(void)
{
    static KdcCourseGrid second;
    View(0, 0);
    Course();
    Prepare(KDC_LIGHT_RICH, true);
    Compose(other);
    second = grid;
    for (unsigned y = 6; y < 8; ++y) for (unsigned i = 0; i < 5; ++i) second.cells[y * SIDE + 6][i] = 6;
    second.top = 6;
    scene.grid = &second;
    Compose(picture);
    CHECK(memcmp(picture, other, sizeof(picture)));
}

/* Every material is lit within reason: none turns black or white, or into no number at all. */
static void Materials(void)
{
    View(0, 30 * KDC_CAMERA_PI / 180);
    for (unsigned material = 0; material <= KDC_MATERIAL_CUP; ++material) {
        Course();
        for (unsigned y = 6; y < 9; ++y) for (unsigned x = 6; x < 9; ++x) Cell(x, y, 1, 1, 1, 1, (KdcMaterial)material);
        Prepare(KDC_LIGHT_RICH, true);
        Compose(picture);
        const double luma = At(picture, 7.5, 7.5, 1);
        fprintf(stderr, "material %u: %.1f\n", material, luma);
        CHECK(luma > 90 && luma < 215);
    }
}

/* "hw" for the second renderer, "es" for it on OpenGL ES, and a number of samples. */
int main(int argc, char **argv)
{
    int samples = 0;
    for (int i = 1; i < argc; ++i) {
        gl_embedded |= !strcmp(argv[i], "es");
        if (gl_embedded || !strcmp(argv[i], "hw")) renderer = &renderers[1];
        if (atoi(argv[i])) samples = atoi(argv[i]);
    }
    KdcOrbitHwSetSamples(samples);
    OpenGlFixture(3, 3);
    WatchGl();
    renderer->prewarm(WIDTH, HEIGHT);
    CHECK(renderer->begin());
    Slope();
    Light(0);
    Light(30 * KDC_CAMERA_PI / 180);
    Water();
    Actor();
    if (renderer == &renderers[1]) Solids();
    Sky();
    Particles();
    Depth();
    State();
    Grids();
    Materials();
    CHECK(!gl_complaints);
    CloseGlFixture();
    puts("diorama ok");
    return 0;
}

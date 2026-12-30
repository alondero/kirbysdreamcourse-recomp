/* The aiming ribbon without a ROM: the guide's arrays, and the pieces and pixels made of them. */
#include "course_trajectory.h"

#include "decomp_scene_memory.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { POINT_X = 0xbb46, POINT_Y = 0xc346, POINT_Z = 0xcb46, WIDTH = 320, HEIGHT = 240 };
#define ELEVATION_STEP 23170.0

static uint8_t ram[0x20000], before[0x20000];
static KdcTrajectory path, other;
static KdcTrajectorySegment pieces[KDC_TRAJECTORY_SEGMENTS];
static uint32_t pixels[WIDTH * HEIGHT];
static float depth[WIDTH * HEIGHT];

static void Put(unsigned a, unsigned v) { ram[a] = (uint8_t)v; ram[a + 1] = (uint8_t)(v >> 8); }
static void Fixed(unsigned fraction, unsigned whole, double v)
{
    const int32_t raw = (int32_t)lround(v * 65536);
    Put(fraction, (uint16_t)raw);
    Put(whole, (uint16_t)(raw >> 16));
}
static void Point(unsigned i, double x, double y, double z, double ground)
{
    Fixed(POINT_X_FRACTION + 2 * i, POINT_X + 2 * i, x);
    Fixed(POINT_Y_FRACTION + 2 * i, POINT_Y + 2 * i, y);
    Fixed(POINT_Z_FRACTION + 2 * i, POINT_Z + 2 * i, z * ELEVATION_STEP / 65536);
    Fixed(POINT_FLOOR_FRACTION + 2 * i, POINT_FLOOR + 2 * i, ground * ELEVATION_STEP / 65536);
}
static void Marker(unsigned i, double x, double y, double z)
{
    Fixed(MARKER_X_FRACTION + 2 * i, MARKER_X + 2 * i, x);
    Fixed(MARKER_Y_FRACTION + 2 * i, MARKER_Y + 2 * i, y);
    Put(MARKER_SCREEN_Y + 2 * i, (uint16_t)(800 - (600 - 16 * (y - x) - 16 * z)));
}
static bool Near(double a, double b) { return fabs(a - b) < 0.001; }

/* Two hops along x: up 3 steps, land at x = 6, then up 1 and land at x = 8. */
static void Hops(void)
{
    memset(ram, 0, sizeof(ram));
    Put(OBJECT_KIND, 0xffff);
    Put(COURSE_ORIGIN_Y, 600);
    Put(COURSE_PIXEL_HEIGHT, 800);
    unsigned n = 0;
    for (unsigned i = 0; i < 15; ++i, ++n) {
        const double x = 2 + i * 0.25, t = (x - 4) / 2;
        Point(n, x, 3, 1 + 3 * (1 - t * t), 1);
    }
    for (unsigned i = 0; i < 7; ++i, ++n) {
        const double x = 6.1 + i * 0.25, t = x - 7;
        Point(n, x, 3, 1 + 1 - t * t, 1);
    }
    Put(POINT_COUNT, n);
    Marker(0, 6, 3, 1);
    Marker(1, 8, 3, 1);
    Put(MARKER_COUNT, 2);
}

static void Guide(void)
{
    Hops();
    memcpy(before, ram, sizeof(ram));
    CHECK(KdcTrajectoryFromGuide(ram, &path));
    CHECK(!memcmp(before, ram, sizeof(ram)));            /* it only reads */
    CHECK(path.count == 24 && path.end == KDC_END_OPEN && !path.cup && !path.predicted);
    CHECK(Near(path.points[8].x, 4) && Near(path.points[8].z, 4) && Near(path.points[8].ground, 1));
    /* Each landing goes where its leg ends. */
    unsigned landings = 0;
    for (unsigned i = 0; i < path.count; ++i) landings += path.points[i].bounce;
    CHECK(landings == 2 && path.points[15].bounce && path.points[23].bounce);
    CHECK(Near(path.points[15].x, 6) && Near(path.points[15].z, 1) && Near(path.points[23].x, 8));
    for (unsigned i = 1; i < path.count; ++i) CHECK(path.points[i].x > path.points[i - 1].x);

    Put(MARKER_ART + 2, 0x8f6b);
    CHECK(KdcTrajectoryFromGuide(ram, &path) && path.end == KDC_END_WATER);
    Put(PAST_EDGE, 1);
    CHECK(KdcTrajectoryFromGuide(ram, &path) && path.end == KDC_END_FALL);
    Put(OBJECT_KIND, 8); Put(OBJECT_X, 9); Put(OBJECT_Y, 3); Put(OBJECT_KIND + 2, 0xffff);
    CHECK(KdcTrajectoryFromGuide(ram, &path) && path.cup && Near(path.cup_x, 9.5) && Near(path.cup_y, 3.5));

    /* A point under the course hangs from nothing, and nonsense draws nothing. */
    Point(3, 2.75, 3, 1, 2);
    CHECK(KdcTrajectoryFromGuide(ram, &path) && path.points[3].ground == path.points[3].z);
    Put(POINT_COUNT, 0); Put(MARKER_COUNT, 0);
    CHECK(!KdcTrajectoryFromGuide(ram, &path));
    Put(POINT_COUNT, 513);
    CHECK(!KdcTrajectoryFromGuide(ram, &path));
    Hops();
    Put(MARKER_COUNT, 4);
    CHECK(!KdcTrajectoryFromGuide(ram, &path));
}

static void Between(void)
{
    Hops();
    CHECK(KdcTrajectoryFromGuide(ram, &path));
    other = path;
    for (unsigned i = 0; i < other.count; ++i) other.points[i].y += 0.5;
    KdcTrajectory half;
    KdcTrajectoryBlend(&path, &other, 0.5, &half);
    CHECK(half.count == path.count && Near(half.points[4].y, 3.25));
    other.count--;                                       /* another shape: no blend */
    KdcTrajectoryBlend(&path, &other, 0.5, &half);
    CHECK(half.count == other.count && Near(half.points[4].y, 3.5));
}

static const KdcCourseCamera camera = {.zoom = 1, .target_x = 5, .target_y = 3, .target_z = 1, .active = true};

static unsigned Draw(float scene)
{
    const unsigned count = KdcTrajectoryBuild(&path, &camera, NULL, WIDTH, HEIGHT, 1, 0, pieces,
                                              KDC_TRAJECTORY_SEGMENTS);
    for (unsigned i = 0; i < WIDTH * HEIGHT; ++i) { pixels[i] = 0xff000000u; depth[i] = scene; }
    /* In bands, as the renderer draws. */
    for (int y = 0; y < HEIGHT; y += 8)
        KdcTrajectoryRows(pieces, count, (uint8_t *)pixels, WIDTH * 4, depth, WIDTH, HEIGHT, y, y + 8);
    return count;
}
static unsigned Lit(void)
{
    unsigned n = 0;
    for (unsigned i = 0; i < WIDTH * HEIGHT; ++i) n += pixels[i] != 0xff000000u;
    return n;
}
static uint32_t At(double x, double y, double z)
{
    const KdcCameraPoint p = KdcCameraProject(&camera, x, y, z, WIDTH, HEIGHT);
    CHECK(p.x >= 0 && p.x < WIDTH && p.y >= 0 && p.y < HEIGHT);
    return pixels[(int)lround(p.y) * WIDTH + (int)lround(p.x)];
}

static void Pixels(void)
{
    Hops();
    CHECK(KdcTrajectoryFromGuide(ram, &path));
    CHECK(Draw(-1e30f) > 40);
    for (unsigned i = 4; i < path.count; ++i) {
        const uint32_t c = At(path.points[i].x, path.points[i].y, path.points[i].z);
        CHECK((c >> 8 & 255) > 140 && (c & 255) > 180);  /* white to cyan along the curve */
    }
    CHECK(At(4, 5, 1) == 0xff000000u);
    /* Nothing hangs below the course: the lowest pieces are the last ring. */
    double lowest = 0;
    const unsigned count = KdcTrajectoryBuild(&path, &camera, NULL, WIDTH, HEIGHT, 1, 0, pieces, KDC_TRAJECTORY_SEGMENTS);
    for (unsigned i = 0; i < count; ++i) lowest = fmax(lowest, fmax(pieces[i].ay, pieces[i].by));
    double limit = 0;
    for (double turn = 0; turn < 6.3; turn += 0.1)
        for (unsigned i = 0; i < path.count; ++i)
            limit = fmax(limit, KdcCameraProject(&camera, path.points[i].x + 0.34 * cos(turn),
                path.points[i].y + 0.34 * sin(turn), path.points[i].ground, WIDTH, HEIGHT).y);
    CHECK(lowest <= limit + 0.5);

    CHECK(Draw(1e30f) > 40 && Lit() == 0);               /* all of it behind a wall */
    /* A wall in front of the left half hides exactly that half. */
    Draw(-1e30f);
    static uint32_t open[WIDTH * HEIGHT];
    memcpy(open, pixels, sizeof(open));
    for (unsigned i = 0; i < WIDTH * HEIGHT; ++i) {
        pixels[i] = 0xff000000u;
        depth[i] = i % WIDTH < WIDTH / 2 ? 1e30f : -1e30f;
    }
    KdcTrajectoryRows(pieces, count, (uint8_t *)pixels, WIDTH * 4, depth, WIDTH, HEIGHT, 0, HEIGHT);
    for (unsigned i = 0; i < WIDTH * HEIGHT; ++i)
        CHECK(pixels[i] == (i % WIDTH < WIDTH / 2 ? 0xff000000u : open[i]));

    /* No more than the room there is, and nothing for nothing. */
    CHECK(KdcTrajectoryBuild(&path, &camera, NULL, WIDTH, HEIGHT, 1, 0, pieces, 7) == 7);
    path.count = 1;
    CHECK(!KdcTrajectoryBuild(&path, &camera, NULL, WIDTH, HEIGHT, 1, 0, pieces, 7));
}

/* A bend is blended once: no pixel is brighter than the line itself. */
static void Bends(void)
{
    memset(&path, 0, sizeof(path));
    const double corner[][2] = {{3, 1}, {5, 3}, {3.4, 4.2}, {6, 4.4}, {6.1, 2}};
    for (unsigned i = 0; i < 5; ++i)
        path.points[path.count++] = (KdcTrajectoryPoint){corner[i][0], corner[i][1], 1, 1, false};
    const unsigned count = KdcTrajectoryBuild(&path, &camera, NULL, WIDTH, HEIGHT, 1, 0, pieces, KDC_TRAJECTORY_SEGMENTS);
    /* The ribbon is the last four pieces. */
    KdcTrajectorySegment *line = &pieces[count - 4];
    for (unsigned i = 0; i < 4; ++i) {
        line[i].a_color = line[i].b_color = 0x80ffffffu;
        line[i].core = line[i].glow = 0;
        line[i].a_half = line[i].b_half = 4;
    }
    memset(pixels, 0, sizeof(pixels));
    for (unsigned i = 0; i < WIDTH * HEIGHT; ++i) depth[i] = -1e30f;
    KdcTrajectoryRows(line, 4, (uint8_t *)pixels, WIDTH * 4, depth, WIDTH, HEIGHT, 0, HEIGHT);
    unsigned full = 0;
    for (unsigned i = 0; i < 2; ++i) {                   /* around the first two bends */
        const KdcCameraPoint p = KdcCameraProject(&camera, corner[i + 1][0], corner[i + 1][1], 1, WIDTH, HEIGHT);
        for (int y = (int)p.y - 5; y <= (int)p.y + 5; ++y)
            for (int x = (int)p.x - 5; x <= (int)p.x + 5; ++x) {
                CHECK((pixels[y * WIDTH + x] & 255) <= 129);
                full += (pixels[y * WIDTH + x] & 255) >= 127;
            }
        CHECK((pixels[(int)lround(p.y) * WIDTH + (int)lround(p.x)] & 255) >= 127);
    }
    CHECK(full > 100);
}

/* The colours say how the shot ends. */
static void Ends(void)
{
    static const struct { KdcTrajectoryEnd end; int red, blue; } ends[] = {
        {KDC_END_REST, -1, 1}, {KDC_END_CUP, 1, -1}, {KDC_END_WATER, 1, -1}, {KDC_END_FALL, 1, -1}};
    for (unsigned i = 0; i < 4; ++i) {
        Hops();
        CHECK(KdcTrajectoryFromGuide(ram, &path));
        path.end = ends[i].end;
        path.cup = true; path.cup_x = 8; path.cup_y = 3; path.cup_z = 1;
        CHECK(Draw(-1e30f));
        const KdcTrajectoryPoint *p = &path.points[path.count - 3];
        const uint32_t c = At(p->x, p->y, p->z);
        const int red = c >> 16 & 255, blue = c & 255;
        CHECK(ends[i].red > 0 ? red > blue + 20 : blue > red);
    }
}

int main(void)
{
    Guide();
    Between();
    Pixels();
    Bends();
    Ends();
    return 0;
}

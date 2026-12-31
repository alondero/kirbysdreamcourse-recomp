/* Light for the course: what the GPU needs to know about its shape, its materials and the sun.
 * See course_effects.h and docs/diorama.md. */
#include "course_effects.h"

#include "decomp_scene_memory.h"

#include <math.h>
#include <string.h>

/* docs/special-floors.md */
KdcMaterial KdcMaterialOfKind(unsigned kind)
{
    if (kind == 0x04) return KDC_MATERIAL_SAND;
    if (kind == 0x05) return KDC_MATERIAL_HAZARD;                        /* spikes */
    if (kind == 0x08) return KDC_MATERIAL_CUP;
    if (kind >= 0x10 && kind <= 0x13) return KDC_MATERIAL_WATER;         /* currents */
    if (kind >= 0x60 && kind <= 0x6f) return KDC_MATERIAL_WATER;
    if (kind >= 0x18 && kind <= 0x1b) return KDC_MATERIAL_HAZARD;        /* boosters glow too */
    if (kind >= 0x20 && kind <= 0x2d) return KDC_MATERIAL_BUMPER;
    return KDC_MATERIAL_GRASS;
}

const KdcCourseGrid *KdcCourseGridUpdate(const KdcCourseGeometry *geometry, unsigned map)
{
    static KdcCourseGrid grid;
    static uint8_t shape[KDC_GRID_CELLS], elevation[KDC_GRID_CELLS], kind[KDC_GRID_CELLS];
    static bool water[KDC_GRID_CELLS];                     /* it was, when the hole began */
    static bool valid;
    static unsigned last_map;
    const unsigned cells = geometry->width * geometry->height;
    if (!cells || cells > KDC_GRID_CELLS) return NULL;
    const uint8_t *ram = geometry->ram;
    const bool same_course = valid && map == last_map && grid.width == geometry->width &&
                             grid.height == geometry->height;
    if (same_course && !memcmp(shape, ram + CELL_SHAPES, cells) &&
        !memcmp(elevation, ram + CELL_ELEVATIONS, cells) &&
        !memcmp(kind, ram + CELL_FLOOR_KINDS, cells)) return &grid;
    if (!same_course) memset(water, 0, sizeof(water));
    grid.width = geometry->width;
    grid.height = geometry->height;
    grid.top = 0;
    static const double corners[5][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}, {0.5, 0.5}};
    for (unsigned i = 0; i < cells; ++i) {
        float *cell = grid.cells[i];
        bool exists = true;
        for (unsigned c = 0; c < 5 && exists; ++c) {
            double z;
            exists = KdcCourseCellHeight(geometry, i % grid.width, i / grid.width,
                                         corners[c][0], corners[c][1], &z);
            if (!exists) break;
            cell[c] = (float)z;
            if (cell[c] > grid.top) grid.top = cell[c];
        }
        if (!exists) for (unsigned c = 0; c < 5; ++c) cell[c] = -1000;
        KdcMaterial material = KdcMaterialOfKind(ram[CELL_FLOOR_KINDS + i]);
        if (material == KDC_MATERIAL_WATER) water[i] = true;
        else if (water[i]) material = KDC_MATERIAL_ICE;    /* Freeze took the water's kind away */
        cell[5] = (float)material;
        cell[6] = exists;
        cell[7] = 0;
    }
    memcpy(shape, ram + CELL_SHAPES, cells);
    memcpy(elevation, ram + CELL_ELEVATIONS, cells);
    memcpy(kind, ram + CELL_FLOOR_KINDS, cells);
    last_map = map;
    valid = true;
    ++grid.revision;
    return &grid;
}

static double GridHeight(const KdcCourseGrid *grid, double x, double y)
{
    const double column = floor(x), row = floor(y);
    if (column < 0 || row < 0 || column >= grid->width || row >= grid->height) return -1000;
    const float *c = grid->cells[(unsigned)row * grid->width + (unsigned)column];
    const double u = x - column - 0.5, v = y - row - 0.5;
    double a, b, out, along;
    if (fabs(v) >= fabs(u)) {
        a = v < 0 ? c[0] : c[3]; b = v < 0 ? c[1] : c[2];
        out = fabs(v); along = u;
    } else {
        a = u < 0 ? c[0] : c[1]; b = u < 0 ? c[3] : c[2];
        out = fabs(u); along = v;
    }
    return c[4] + 2 * out * (0.5 * (a + b) - c[4]) + along * (b - a);
}

double KdcLightReaches(const KdcCourseGrid *grid, const KdcLight *light, double x, double y, double z)
{
    enum { STEPS = 32 };
    const double sx = light->sun[0] / KDC_CELL_LENGTH, sy = light->sun[1] / KDC_CELL_LENGTH,
        sz = light->sun[2] / KDC_STEP_LENGTH;
    if (!(sz > 0)) return 1;
    const double far = fmin((grid->top + 0.2 - z) / sz, 600);
    double lit = 1;
    for (unsigned i = 0; far > 0 && i < STEPS; ++i) {
        const double t = far * (i + 0.6) / STEPS;
        const double gap = (z + sz * t - GridHeight(grid, x + sx * t, y + sy * t)) * KDC_STEP_LENGTH;
        lit = fmin(lit, 0.5 + gap / (5 + 0.16 * t));
        if (lit <= 0) return 0;
    }
    return lit * lit * (3 - 2 * lit);
}

void KdcLightTint(const KdcLight *light, double reaches, float tint[3])
{
    /* Less than the ground loses: an actor must stay easy to see. */
    for (unsigned k = 0; k < 3; ++k)
        tint[k] = (float)(1 - 0.75 * light->contrast * light->sun_color[k] * (1 - reaches));
}

void KdcLightFor(int mode, bool contact_shadows, uint32_t average, KdcLight *light)
{
    *light = (KdcLight){.mode = mode, .contact_shadows = contact_shadows};
    if (mode == KDC_LIGHT_OFF && !contact_shadows) return;
    /* The original artwork is shaded as if lit from -x: slopes that face there are the bright
     * ones. The sun stands in the same place. */
    const double height = 42 * KDC_CAMERA_PI / 180, turn = 0.22;
    light->sun[0] = (float)(-cos(height) * cos(turn));
    light->sun[1] = (float)(cos(height) * sin(turn));
    light->sun[2] = (float)sin(height);
    light->contrast = mode == KDC_LIGHT_RICH ? 1.0f : mode == KDC_LIGHT_SUBTLE ? 0.5f : 0.0f;
    /* The shares of the sun and of the sky on flat ground. Their sum is 1, so ground in the sun
     * keeps the colours that the artists chose. */
    double hue[3], mean = 0;
    for (unsigned k = 0; k < 3; ++k) {
        hue[k] = ((average >> (16 - 8 * k)) & 255) / 255.0;
        mean += hue[k] / 3;
    }
    const double night = fmax(0, fmin(1, (0.30 - mean) / 0.2));
    const double share = 0.42 - 0.06 * night;
    static const double warm[3] = {1.05, 1.0, 0.92}, cool[3] = {0.92, 0.98, 1.10};
    for (unsigned k = 0; k < 3; ++k) {
        const double tint = mean > 0.02 ? fmax(0.75, fmin(1.25, 0.6 + 0.4 * hue[k] / mean)) : 1;
        const double sun = share * (warm[k] + (cool[k] - warm[k]) * night * 0.7);
        light->sun_color[k] = (float)sun;
        light->sky_color[k] = (float)(1 - sun);
        /* From below comes what the course reflects. */
        light->ground_color[k] = (float)((1 - sun) * 0.62 * (0.7 + 0.3 * tint));
    }
}

/* What lies behind the solids of a scene: the game's own picture without its sprites, enlarged as a
 * whole, so that the squares of a floor get straight sides as on a course. docs/stage-actors.md. */
#include "stage_scene.h"

#include "hd_image.h"
#include "hd_scaler.h"
#include "hd_textures.h"
#include "host_parallel.h"

#include <stdlib.h>
#include <string.h>

enum { WIDEST = 800, HIGHEST = 240, BANDS = 16, SCALE = kKdcHdImageScale, HASH = 1024 };

static uint8_t *native, *fresh, *large;
static uint32_t colors[256];
static float luma[256];
static unsigned color_count;
static int kept_width, kept_height;
static bool kept;

typedef struct { int x0, y0, x1, y1; } Area;
typedef struct { Area area; KdcHdImage image; } Rebuild;
typedef struct { uint8_t *to; size_t pitch; } Show;

static void RebuildBand(void *context, unsigned band)
{
    const Rebuild *r = context;
    const int high = r->area.y1 - r->area.y0;
    const int y0 = r->area.y0 + high * (int)band / BANDS, y1 = r->area.y0 + high * ((int)band + 1) / BANDS;
    if (y1 > y0 && !KdcHdImageUpdate(&r->image, r->area.x0, y0, r->area.x1, y1))
        KdcXbrScaleRegion(r->image.src, r->image.width, r->image.height, r->image.src_stride, r->area.x0, y0, r->area.x1, y1,
                          r->image.luma, SCALE, r->image.dst, r->image.dst_stride);
}

static void ShowBand(void *context, unsigned band)
{
    const Show *s = context;
    const int rows = kept_height * SCALE, wide = kept_width * SCALE;
    for (int y = rows * (int)band / BANDS; y < rows * ((int)band + 1) / BANDS; ++y) {
        const uint8_t *from = large + (size_t)y * (size_t)wide;
        uint32_t *to = (uint32_t *)(s->to + (size_t)y * s->pitch);
        for (int x = 0; x < wide; ++x) to[x] = colors[from[x]];
    }
}

/* Numbers for the colors, in the order in which they appear: a cycle of the palette changes none. */
static bool Read(const uint8_t *field, int width, int height)
{
    static uint32_t key[HASH];
    static uint8_t number[HASH];
    memset(number, 0, sizeof(number));
    unsigned count = 0;
    const uint32_t *from = (const uint32_t *)field;
    uint32_t last = ~0u;
    uint8_t at = 0;
    for (int i = 0; i < width * height; ++i) {
        const uint32_t c = from[i] & 0xffffff;
        if (c != last) {
            unsigned slot = (c * 0x9e3779b1u) >> 22;
            while (number[slot] && key[slot] != c) slot = (slot + 1) & (HASH - 1);
            if (!number[slot]) {
                if (count == 255) return false;
                key[slot] = c;
                number[slot] = (uint8_t)++count;
                colors[count] = c | 0xff000000u;
            }
            at = number[slot];
            last = c;
        }
        fresh[i] = at;
    }
    color_count = count;
    return true;
}

bool KdcStageBackdrop(uint8_t *to, size_t pitch, const uint8_t *field, int width, int height, unsigned scale)
{
    if (scale != SCALE || width > WIDEST || height > HIGHEST || width < 1 || height < 1) return false;
    if (!native) {
        native = malloc(WIDEST * HIGHEST);
        fresh = malloc(WIDEST * HIGHEST);
        large = malloc((size_t)WIDEST * HIGHEST * SCALE * SCALE);
        if (!native || !fresh || !large) {
            free(native); free(fresh); free(large);
            native = fresh = large = NULL;
            return false;
        }
    }
    if (!Read(field, width, height)) { kept = false; return false; }
    Area a = {0, 0, width, height};
    if (kept && kept_width == width && kept_height == height) {
        a = (Area){width, height, 0, 0};
        for (int y = 0; y < height; ++y) {
            const uint8_t *now = fresh + y * width, *was = native + y * width;
            if (!memcmp(now, was, (size_t)width)) continue;
            int x0 = 0, x1 = width;
            while (now[x0] == was[x0]) ++x0;
            while (now[x1 - 1] == was[x1 - 1]) --x1;
            if (x0 < a.x0) a.x0 = x0;
            if (x1 > a.x1) a.x1 = x1;
            if (y < a.y0) a.y0 = y;
            a.y1 = y + 1;
        }
    }
    if (a.x1 > a.x0) {
        uint8_t *swap = native;
        native = fresh;
        fresh = swap;
        kept_width = width;
        kept_height = height;
        for (unsigned i = 1; i <= color_count; ++i)
            luma[i] = (0.2126f * (float)(colors[i] >> 16 & 255) + 0.7152f * (float)(colors[i] >> 8 & 255) + 0.0722f * (float)(colors[i] & 255)) / 255;
        Rebuild r = {.image = {native, width, height, width, large, width * SCALE, luma}};
        r.area = (Area){a.x0 > kKdcHdImageReach ? a.x0 - kKdcHdImageReach : 0, a.y0 > kKdcHdImageReach ? a.y0 - kKdcHdImageReach : 0,
                        a.x1 + kKdcHdImageReach < width ? a.x1 + kKdcHdImageReach : width, a.y1 + kKdcHdImageReach < height ? a.y1 + kKdcHdImageReach : height};
        KdcParallelFor(BANDS, RebuildBand, &r);
        kept = true;
    }
    Show s = {to, pitch};
    KdcParallelFor(BANDS, ShowBand, &s);
    return true;
}

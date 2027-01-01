/* The solid introductions and dances: poses, motion and what is painted. With an argument, the ROM,
 * it also looks up his pictures there. */
#include "stage_picture.h"
#include "stage_scene.h"

#include "casual_rules.h"
#include "flow_points.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { WIDTH = 1024, HEIGHT = 896, UNIT = 4, GROUND = 120, KIRBY_TASK = 0x95, ROM_BYTES = 0x100000 };

unsigned KdcRules(void) { return 0; }
bool KdcFlowOnInside(uint32_t pc, KdcFlowHandler with) { (void)pc; (void)with; return true; }
bool KdcFlowOn(uint32_t pc, KdcFlowHandler with) { (void)pc; (void)with; return true; }
const KdcImage *KdcStagePictureImage(uint32_t picture) { (void)picture; return NULL; }

/* Kirby at a height above his shadow. */
static KdcStageShot Shot(KdcStageScene scene, KdcStagePoseKind pose, int x, int height)
{
    static const uint32_t pinks[] = {0x180010, 0xd02050, 0xf870b0, 0xf898c8, 0xf8b0d8, 0xffd8f0, 0xfff0ff};
    KdcStageShot s;
    memset(&s, 0, sizeof(s));
    s.scene = scene;
    s.light = 1;
    s.count = 2;
    for (int i = 0; i < 2; ++i) {
        KdcStageActor *a = &s.actor[i];
        a->from = (KdcSpriteActor){.slot = 4, .x = (int16_t)x, .y = (int16_t)(i ? GROUND - height : GROUND), .type = KIRBY_TASK, .generation = 1};
        a->ordinal = (uint8_t)i;
        a->kind = i ? KDC_STAGE_KIRBY : KDC_STAGE_SHADOW;
        a->box[0] = (float)x - 9; a->box[1] = (float)a->from.y - 9; a->box[2] = (float)x + 9; a->box[3] = (float)a->from.y + 9;
        memcpy(&a->row[1], pinks, sizeof(pinks));
        a->light = pinks[4]; a->shade = pinks[2]; a->vivid = pinks[1];
    }
    s.actor[1].pose.kind = pose;
    return s;
}

static const KdcStageItem *Kirby(const KdcStageFrame *f)
{
    for (unsigned i = 0; i < f->count; ++i) if (f->item[i].kind == KDC_STAGE_KIRBY) return &f->item[i];
    return NULL;
}

/* He falls, lands and stands: he gives, comes back, and ends at rest. */
static void Land(KdcStageFrame *last, float *lowest)
{
    KdcStageFrame f;
    *lowest = 0;
    KdcStageForget();
    for (int t = 0; t < 120; ++t) {
        const int height = t < 20 ? 60 - t * t * 60 / 400 : 0;
        const KdcStageShot s = Shot(KDC_STAGE_CEREMONY, KDC_STAGE_STANDS, 128, height);
        KdcStageStep(&s, &f);
        const KdcStageItem *k = Kirby(&f);
        CHECK(k);
        float length = 0;
        for (int i = 0; i < 4; ++i) length += k->body.turn[i] * k->body.turn[i];
        CHECK(fabsf(length - 1) < 0.01f);
        CHECK(isfinite(k->x) && isfinite(k->y) && fabsf(k->body.stretch) < 0.7f);
        if (t >= 20) *lowest = fminf(*lowest, k->body.stretch);
    }
    *last = f;
}

static void Motion(void)
{
    KdcStageFrame one, other, middle;
    float lowest, again;
    Land(&one, &lowest);
    Land(&other, &again);
    CHECK(lowest < -0.08f);                             /* he gives */
    CHECK(fabsf(Kirby(&one)->body.stretch) < 0.06f);    /* and is round again */
    CHECK(lowest == again && !memcmp(&one.item[0].body, &other.item[0].body, sizeof(one.item[0].body)));
    /* Between two frames he is between the two places; somebody new does not come from elsewhere. */
    KdcStageForget();
    KdcStageShot s = Shot(KDC_STAGE_CEREMONY, KDC_STAGE_STANDS, 100, 0);
    KdcStageStep(&s, &one);
    s = Shot(KDC_STAGE_CEREMONY, KDC_STAGE_STANDS, 104, 0);
    KdcStageStep(&s, &other);
    KdcStageBetween(&one, &other, 0.5, &middle);
    CHECK(fabsf(Kirby(&middle)->x - (Kirby(&one)->x + Kirby(&other)->x) / 2) < 0.01f);
    KdcStageBetween(&one, &other, 1, &middle);
    CHECK(fabsf(Kirby(&middle)->x - Kirby(&other)->x) < 0.01f);
}

/* The whirl of a cup that is left behind does not go over to one in another scene. */
static void Cups(void)
{
    KdcStageFrame fresh, f;
    KdcStageShot cup = Shot(KDC_STAGE_INTRO, KDC_STAGE_STANDS, 100, 0), rim;
    cup.count = 1;
    cup.actor[0].kind = KDC_STAGE_CUP;
    rim = cup;
    rim.actor[0].kind = KDC_STAGE_CUP_RIM;
    KdcStageForget();
    KdcStageStep(&rim, &fresh);
    KdcStageForget();
    for (int i = 0; i < 40; ++i) KdcStageStep(&cup, &f);
    CHECK(f.item[0].turn > fresh.item[0].turn + 0.1f);
    KdcStageForget();
    KdcStageStep(&rim, &f);
    CHECK(f.item[0].turn == fresh.item[0].turn && f.title_age == 1);
}

static unsigned Painted(KdcStageScene scene, int x, float light, int from_row, int to_row)
{
    const KdcStageStyle style = {.character = {0, 0}};
    const KdcUiBox all = {0, 0, WIDTH, HEIGHT};
    KdcStageFrame f;
    KdcUi ui;
    KdcUiPicture out;
    KdcStageForget();
    KdcStageShot s = Shot(scene, KDC_STAGE_STANDS, x, 0);
    s.light = light;
    KdcStageStep(&s, &f);
    KdcUiBegin(&ui, WIDTH, HEIGHT, all, all, 1, 0);
    KdcStagePaint(&ui, &f, &style);
    KdcUiEnd(&out);
    if (!out.pixels) return 0;
    unsigned count = 0;
    for (int y = from_row * UNIT; y < to_row * UNIT; ++y)
        for (int at = 0; at < WIDTH; ++at) count += out.pixels[y * WIDTH + at] >> 24 > 200;
    return count;
}

static void Paint(void)
{
    const unsigned whole = Painted(KDC_STAGE_CEREMONY, 128, 1, 90, 125);
    CHECK(whole > 2500);
    CHECK(!Painted(KDC_STAGE_CEREMONY, 128, 1, 0, 80));
    CHECK(!Painted(KDC_STAGE_CEREMONY, 128, 0, 0, 224));
    /* An introduction has a frame that he goes out of; a stage has none. */
    CHECK(Painted(KDC_STAGE_INTRO, 232, 1, 90, 125) < Painted(KDC_STAGE_CEREMONY, 232, 1, 90, 125) * 3 / 4);
}

/* What stands still is not painted again, whatever its age; and twelve that move do not make one large area. */
typedef struct { uint32_t color; } Patch;
static void PaintPatch(KdcCanvas *c, KdcUiBox b, float unit, const void *context)
{
    (void)unit;
    for (int y = (int)b.y; y < (int)(b.y + b.h); ++y)
        for (int x = (int)b.x; x < (int)(b.x + b.w); ++x)
            if (y >= c->clip_y0 && y < c->clip_y1 && x >= (int)c->clip_x0 && x < (int)c->clip_x1) c->pixels[y * c->stride + x] = ((const Patch *)context)->color;
}

static void Repaints(void)
{
    enum { PATCHES = 12, FRAMES = 60, SIDE = 40 };
    static uint32_t model[WIDTH * HEIGHT];
    const KdcUiBox all = {0, 0, WIDTH, HEIGHT};
    const KdcStageStyle style = {.character = {0, 0}};
    KdcStageFrame f;
    KdcUi ui;
    KdcUiPicture out;
    KdcStageForget();
    KdcStageShot s = Shot(KDC_STAGE_CEREMONY, KDC_STAGE_STANDS, 128, 0);
    s.count = 1;                                        /* his shadow alone */
    for (int i = 0; i < 30; ++i) {
        KdcStageStep(&s, &f);
        KdcUiBegin(&ui, WIDTH, HEIGHT, all, all, 1, 0);
        KdcStagePaint(&ui, &f, &style);
        KdcUiEnd(&out);
    }
    CHECK(!out.changed_count);
    for (int t = 0; t < FRAMES; ++t) {
        memset(model, 0, sizeof(model));
        KdcUiBegin(&ui, WIDTH, HEIGHT, all, all, 1, 0);
        for (int i = 0; i < PATCHES; ++i) {
            /* Across each other's ways as well. */
            const KdcUiBox b = {(float)((i * 211 + t * (3 + i)) % (WIDTH - SIDE)), (float)((i * 97 + t * (i % 5)) % (HEIGHT - SIDE)), SIDE, SIDE};
            const Patch p = {0xff000000u | (uint32_t)(i + 1) * 0x1234};
            KdcUiAdd(&ui, b, PaintPatch, &p, sizeof(p));
            for (int y = (int)b.y; y < (int)b.y + SIDE; ++y) for (int x = (int)b.x; x < (int)b.x + SIDE; ++x) model[y * WIDTH + x] = p.color;
        }
        KdcUiEnd(&out);
        CHECK(!memcmp(out.pixels, model, sizeof(model)));
        long area = 0;
        for (int i = 0; i < out.changed_count; ++i) area += (long)out.changed[i][2] * out.changed[i][3];
        CHECK(out.changed_count <= 8 && (!t || area < (long)WIDTH * HEIGHT / 2));
    }
}

static void Poses(const char *path)
{
    static uint8_t rom[ROM_BYTES];
    static const struct { uint32_t source; KdcStagePoseKind kind; } some[] = {
        {0x93f7d6, KDC_STAGE_BALL}, {0x90f4fc, KDC_STAGE_SQUASHED}, {0x938c00, KDC_STAGE_UFO}, {0x8f8eb9, KDC_STAGE_STONE},
    };
    uint16_t tiles[64] = {0};
    FILE *f = fopen(path, "rb");
    CHECK(f && fread(rom, 1, ROM_BYTES, f) == ROM_BYTES);
    fclose(f);
    for (unsigned i = 0; i < sizeof(some) / sizeof(some[0]); ++i) {
        const size_t at = (size_t)(some[i].source >> 16 & 0x1f) << 15 | (some[i].source & 0x7fff);
        for (unsigned w = 0; w < 64; ++w) tiles[w] = (uint16_t)(rom[at + 2 * w] | rom[at + 2 * w + 1] << 8);
        CHECK(KdcStagePoseOf(rom, ROM_BYTES, tiles, 64, false).kind == some[i].kind);
        tiles[5] ^= 1;                                  /* of another game */
        CHECK(KdcStagePoseOf(rom, ROM_BYTES, tiles, 64, false).kind == KDC_STAGE_NONE);
    }
    CHECK(KdcStagePoseOf(rom, ROM_BYTES, tiles, 63, false).kind == KDC_STAGE_NONE);
}

int main(int argc, char **argv)
{
    if (argc > 1) Poses(argv[1]);
    CHECK(KdcStagePoseOf(NULL, 0, NULL, 0, false).kind == KDC_STAGE_NONE);
    Motion();
    Cups();
    Paint();
    Repaints();
    return 0;
}

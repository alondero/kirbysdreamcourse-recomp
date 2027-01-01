/* What the sprites of a scene are. See stage_scene.h and docs/stage-actors.md. */
#include "stage_scene.h"

#include "course_view.h"
#include "decomp_scene_memory.h"
#include "snes/ppu.h"
#include "stage_picture.h"

#include <stdio.h>
#include <string.h>

/* Layouts by what they show; the rest follow from the type of their task. */
enum {
    LAYOUTS_PLAYER_BACK = 0x8d17, LAYOUTS_AIM = 0x8d19, LAYOUTS_PARASOL = 0x9295, PARASOL_LAYOUT = 0xa144,
    LAYOUTS_WIND = 0x938b, LAYOUTS_SCATTER = 0x9381, LAYOUTS_AWAKES = 0x93bf, LAYOUTS_FLAME = 0x93e9, LAYOUTS_TRAIL = 0x942d,
    LAYOUTS_DIZZY = 0x9445, LAYOUTS_STONE_SPARK = 0x9475, LAYOUTS_CHIP = 0x9485, LAYOUTS_BOLT = 0x948f,
    LAYOUTS_BOLT_BIT = 0x94af, LAYOUTS_IMPACT = 0x94c3, LAYOUTS_SAUCER = 0x94d1, LAYOUTS_WARP = 0xb2c3, LAYOUTS_WARP_SMALL = 0xb2dd,
    LAYOUTS_CHARM = 0xb305, LAYOUTS_WINDOW = 0xb315, LAYOUTS_WINDOW_CHIP = 0xb319, LAYOUTS_SAUCER_CHIP = 0xb337, LAYOUTS_SAUCER_OUT = 0xb341,
    LAYOUTS_STAR = 0xc865, LAYOUTS_STAR_2 = 0xc875, LAYOUTS_CUP_HOLE = 0xcbcb, LAYOUTS_CUP = 0xcbe9, LAYOUTS_CUP_BORN = 0xcbf5,
    LAYOUTS_CUP_STARS = 0xcc05, LAYOUTS_CUP_OPENS = 0xcc17, LAYOUTS_POOF = 0xcc3d, LAYOUTS_STORM_BIT = 0xccdd,
    LAYOUTS_FLASH = 0xf0fd, LAYOUTS_BURST = 0xf101, LAYOUTS_SPLIT = 0xf109,
    SPLIT_GLINTS = 33, CUP_RING_ANIMATION = 0, WINDOW_STAR_LAYOUT = 0xbac4, AIM_ARROW = 0x8f57,
};
enum { TYPE_WHISPY = 0xce, DARK = 40, POSE_WORDS = 64 };

static bool IsShadowLayout(unsigned layout)
{
    return layout == 0x9cf4 || layout == 0x9d5d || layout == 0xecf6 || layout == 0xd2d0;
}

KdcStageKind KdcStageKindOf(const KdcSpriteActor *a, KdcStagePoseKind pose)
{
    if (a->type == KDC_ACTOR_STAGE_TREES) return KDC_STAGE_NOTHING;
    if (IsShadowLayout(a->layout)) return KDC_STAGE_SHADOW;
    switch (a->layouts) {
    case LAYOUTS_PLAYER_BACK: return KDC_STAGE_KIRBY;
    case LAYOUTS_AIM: return a->layout == AIM_ARROW ? KDC_STAGE_PICTURE : KDC_STAGE_DOT;
    case LAYOUTS_PARASOL:
        if (a->layout == PARASOL_LAYOUT) return KDC_STAGE_PARASOL_ONLY;
        if (a->layout == KDC_STAGE_IN_SAUCER || a->layout == KDC_STAGE_THROWN_OUT || a->layout == KDC_STAGE_THROWN_OUT_2) return KDC_STAGE_KIRBY;
        break;
    case LAYOUTS_SCATTER: return a->layout == PARASOL_LAYOUT ? KDC_STAGE_NOTHING : KDC_STAGE_SCATTER;
    case LAYOUTS_WIND: return KDC_STAGE_WIND;
    case LAYOUTS_AWAKES: return KDC_STAGE_AWAKES;
    case LAYOUTS_FLAME: return KDC_STAGE_FLAME;
    case LAYOUTS_TRAIL: case LAYOUTS_STONE_SPARK: return KDC_STAGE_SMOKE;
    case LAYOUTS_DIZZY: return KDC_STAGE_DIZZY;
    case LAYOUTS_CHIP: case LAYOUTS_WARP_SMALL: case LAYOUTS_WINDOW_CHIP: case LAYOUTS_BURST:
        return pose ? KDC_STAGE_KIRBY : KDC_STAGE_CHIP;
    case LAYOUTS_SAUCER_CHIP: return a->animation == 1 || a->animation == 2 ? KDC_STAGE_CHIP : KDC_STAGE_GLINT;
    case LAYOUTS_BOLT: return KDC_STAGE_BOLT;
    case LAYOUTS_BOLT_BIT: case LAYOUTS_STORM_BIT: return KDC_STAGE_GLINT;
    case LAYOUTS_IMPACT: return KDC_STAGE_IMPACT;
    case LAYOUTS_SAUCER: return pose ? KDC_STAGE_KIRBY : KDC_STAGE_SAUCER;
    case LAYOUTS_SAUCER_OUT: return KDC_STAGE_KIRBY;
    case LAYOUTS_WARP: return KDC_STAGE_WARP;
    case LAYOUTS_CHARM: return KDC_STAGE_CHARM;
    case LAYOUTS_WINDOW: return a->layout == WINDOW_STAR_LAYOUT ? KDC_STAGE_WINDOW : KDC_STAGE_NOTHING;
    case LAYOUTS_STAR: case LAYOUTS_STAR_2: return KDC_STAGE_STAR;
    case LAYOUTS_CUP_HOLE: return a->animation == CUP_RING_ANIMATION ? KDC_STAGE_CUP_HOLE : KDC_STAGE_CUP_RIM;
    case LAYOUTS_CUP: return KDC_STAGE_CUP;
    case LAYOUTS_CUP_OPENS: return KDC_STAGE_NOTHING;
    case LAYOUTS_CUP_BORN: return KDC_STAGE_CUP_BORN;
    case LAYOUTS_CUP_STARS: case LAYOUTS_POOF: return KDC_STAGE_POOF;
    case LAYOUTS_FLASH: return KDC_STAGE_FLASH;
    case LAYOUTS_SPLIT:
        if (pose) return KDC_STAGE_KIRBY;
        return a->animation >= SPLIT_GLINTS ? KDC_STAGE_GLINT : KDC_STAGE_CHIP;
    default: break;
    }
    return pose ? KDC_STAGE_KIRBY : KDC_STAGE_PICTURE;
}

typedef struct {
    const Ppu *ppu;
    const uint8_t *rom;
    size_t rom_size;
    const uint16_t *palette;
    KdcStageShot *shot;
    unsigned last;
    bool open;
    KdcStagePieces pieces;
    KdcStageActor actor;
    unsigned first;                 /* the lowest tile of its sprites */
} Gather;

static uint32_t Color(uint16_t c)
{
    const unsigned r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
    return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}
static int Brightness(uint32_t c) { return (int)((c >> 16 & 255) * 3 + (c >> 8 & 255) * 6 + (c & 255)) / 10; }
static int Vividness(uint32_t c)
{
    const int r = (int)(c >> 16 & 255), g = (int)(c >> 8 & 255), b = (int)(c & 255);
    const int most = r > g ? r > b ? r : b : g > b ? g : b, least = r < g ? r < b ? r : b : g < b ? g : b;
    return most - least;
}

/* Where its pixels are and which colors they have. True if all of them are as dark as a shadow. */
static bool Look(const Gather *g, KdcStageActor *a)
{
    const uint16_t *vram = PpuRenderVram(g->ppu);
    unsigned counts[128] = {0}, rows[8] = {0}, all = 0, dark = 0;
    int x0 = 1 << 14, y0 = x0, x1 = -x0, y1 = -x0;
    for (unsigned i = 0; i < g->pieces.count; ++i) {
        const KdcScenePiece *p = &g->pieces.piece[i];
        const int size = p->large ? 16 : 8;
        const unsigned row = 16 * (p->attributes >> 9 & 7);
        const unsigned base = p->attributes & 0x100 ? PPU_objTileAdr2(g->ppu) : PPU_objTileAdr1(g->ppu);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                const int sx = p->attributes & 0x4000 ? size - 1 - x : x, sy = p->attributes & 0x8000 ? size - 1 - y : y;
                const unsigned tile = ((p->attributes & 0xf0) + 16 * (unsigned)(sy >> 3) + (((p->attributes & 15) + (unsigned)(sx >> 3)) & 15)) & 0xff;
                const unsigned at = base + tile * 16 + (unsigned)(sy & 7), low = vram[at & 0x7fff], high = vram[(at + 8) & 0x7fff], bit = 7 - (unsigned)(sx & 7);
                const unsigned c = (low >> bit & 1) | (low >> (bit + 8) & 1) << 1 | (high >> bit & 1) << 2 | (high >> (bit + 8) & 1) << 3;
                if (!c) continue;
                ++counts[row + c];
                ++all;
                const int px = p->x + x, py = p->y + y;
                if (px < x0) x0 = px;
                if (px > x1) x1 = px;
                if (py < y0) y0 = py;
                if (py > y1) y1 = py;
            }
    }
    if (!all) { x0 = a->from.x; x1 = x0 - 1; y0 = a->from.y; y1 = y0 - 1; }
    a->box[0] = (float)x0; a->box[1] = (float)y0; a->box[2] = (float)(x1 + 1); a->box[3] = (float)(y1 + 1);
    unsigned most = 0, second = 0;
    int strongest = 30;
    unsigned dim = 0;
    uint32_t dim_color = 0;
    for (unsigned i = 0; i < 128; ++i) {
        if (!counts[i]) continue;
        const uint32_t color = Color(g->palette[0x80 + i]);
        const int bright = Brightness(color);
        if (bright < DARK) {
            dark += counts[i];
            if (counts[i] > dim) { dim = counts[i]; dim_color = color; }
            continue;
        }
        rows[i >> 4] += counts[i];
        if (Vividness(color) > strongest && counts[i] > 2) { strongest = Vividness(color); a->vivid = color; }
        if (counts[i] > most) { second = most; a->shade = a->light; most = counts[i]; a->light = color; }
        else if (counts[i] > second) { second = counts[i]; a->shade = color; }
    }
    if (!most) a->light = dim_color;
    if (!second) a->shade = a->light;
    /* What he carries can come first and have colors of its own. */
    unsigned own = 0;
    for (unsigned i = 1; i < 8; ++i) if (rows[i] > rows[own]) own = i;
    if (rows[own]) for (unsigned i = 0; i < 16; ++i) a->row[i] = Color(g->palette[0x80 + 16 * own + i]);
    if (!a->vivid) a->vivid = a->light;
    if (Brightness(a->shade) > Brightness(a->light)) { const uint32_t c = a->light; a->light = a->shade; a->shade = c; }
    return all && dark == all;
}

static void Finish(Gather *g)
{
    if (!g->open) return;
    g->open = false;
    KdcStageShot *shot = g->shot;
    if (shot->count == KDC_STAGE_ACTORS) return;
    KdcStageActor *a = &g->actor;
    const unsigned attributes = g->pieces.piece[0].attributes;
    a->flip = attributes >> 14 & 1;
    a->level = attributes >> 12 & 3;
    uint16_t tiles[POSE_WORDS];
    KdcStageTiles(g->ppu, g->first, tiles, POSE_WORDS);
    a->pose = KdcStagePoseOf(g->rom, g->rom_size, tiles, POSE_WORDS, a->flip);
    /* Player 2 has the second of the two places for big pictures, or the second palette. */
    a->player = (attributes >> 9 & 7) == 1 || (g->first & 0x1e0) == 0x1e0;
    a->kind = KdcStageKindOf(&a->from, a->pose.kind);
    for (unsigned i = 0; i < 16; ++i) a->row[i] = Color(g->palette[0x80 + 16 * (attributes >> 9 & 7) + i]);
    const bool dark = Look(g, a);
    if (a->box[2] <= a->box[0]) return;
    if (a->kind == KDC_STAGE_PICTURE) {
        /* The shadows of Gordos, of Kracko and of King Dedede. */
        if (dark && a->box[2] - a->box[0] > 1.6f * (a->box[3] - a->box[1])) a->kind = KDC_STAGE_SHADOW;
        else if (!(a->picture = KdcStagePictureOf(g->ppu, g->palette, &g->pieces, a->from.x, a->from.y))) return;
    }
    for (unsigned i = 0; i < shot->count; ++i)
        if (shot->actor[i].from.slot == a->from.slot) ++a->ordinal;
    shot->actor[shot->count++] = *a;
}

static void Piece(const KdcSpriteActor *actor, unsigned index, const KdcScenePiece *piece, void *context)
{
    Gather *g = context;
    /* Whispy's face is drawn apart from the rest of him; enlarged by itself it would have an edge all around. */
    if (g->open && index != g->last && actor->type == TYPE_WHISPY && actor->slot == g->actor.from.slot) g->last = index;
    if (g->open && index != g->last) Finish(g);
    const unsigned tile = piece->attributes & 0x1ff;
    if (!g->open) {
        memset(&g->actor, 0, sizeof(g->actor));
        g->actor.from = *actor;
        g->open = true;
        g->last = index;
        g->pieces.count = 0;
        g->first = tile;
    }
    if (tile < g->first) g->first = tile;
    if (g->pieces.count < KDC_STAGE_PIECES) g->pieces.piece[g->pieces.count++] = *piece;
}

bool KdcStageCapture(const Ppu *ppu, const uint8_t *ram, const uint16_t *palette, const uint8_t *rom, size_t rom_size, KdcStageShot *out)
{
    out->scene = KDC_STAGE_NO_SCENE;
    out->count = 0;
    out->title[0] = 0;
    const KdcStageScene scene = KdcIsCourseIntro(ppu) ? KDC_STAGE_INTRO : KdcIsCourseDance(ppu) ? KDC_STAGE_CEREMONY : KDC_STAGE_NO_SCENE;
    if (!scene) return false;
    static Gather g;
    memset(&g, 0, sizeof(g));
    g.ppu = ppu;
    g.rom = rom;
    g.rom_size = rom_size;
    g.palette = palette;
    g.shot = out;
    KdcStagePicturesFrame();
    if (!KdcSceneSprites(Piece, &g)) return false;
    Finish(&g);
    for (unsigned i = 0; i < out->count / 2; ++i) {
        const KdcStageActor swap = out->actor[i];
        out->actor[i] = out->actor[out->count - 1 - i];
        out->actor[out->count - 1 - i] = swap;
    }
    out->scene = scene;
    out->light = PPU_forcedBlank(ppu) ? 0 : (float)PPU_brightness(ppu) / 15;
    if (scene == KDC_STAGE_INTRO && !KdcReadWord(ram, TWO_PLAYER))
        snprintf(out->title, sizeof(out->title), "%sCOURSE %u", KdcReadWord(ram, EXTRA_COURSES) ? "EXTRA " : "", (KdcReadWord(ram, COURSE) & 7u) + 1);
    return true;
}

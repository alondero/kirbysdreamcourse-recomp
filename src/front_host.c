/* The title, the course map and the score cards in the running game: when they show, and with whom.
 * front_scenes.h, docs/front-scenes.md. */
#include "front_scenes.h"

#include "character_archetypes.h"
#include "common_rtl.h"
#include "course_3d_props.h"
#include "course_view.h"
#include "hd_pack.h"
#include "kdc_config.h"
#include "practice.h"
#include "regional_scenes.h"
#include "replay.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "stage_scene.h"
#include "widescreen.h"

#include <string.h>

extern Snes *g_snes;
extern int snes_frame_counter;

enum {
    LAYER_CARD = 1, LAYER_SKY = 4,      /* as in TM and TS */
    SETTLED = 240,                      /* frames after which each entrance is over */
    KEEPS_KEY = 120,                    /* frames without a picture, as when the game runs at many times its speed */
    /* The tasks that are drawn on the window instead: docs/score-cards.md, docs/course-map.md. */
    TASK_SCORE_NUMBER = 0x8c, TASK_SCORE_FLASH = 0x8d, TASK_MAP_KIRBY = 0xa2, TASK_MAP_HOP_STAR = 0xa6, TASK_MAP_SHADOW = 0xa8,
};

typedef enum { NO_SCENE, TITLE, CARDS, MAP } Scene;
static Scene scene;
static KdcTitleScene title[2];          /* of the frame before, and of this one */
static KdcScoreCards cards[2];
static KdcCourseMap map[2];
static KdcFrontStyle style;
static int last_frame = -1;
static bool loaded;                     /* the frame after a state was loaded, as in every step of a rewind */

/* What KdcFrontRestore puts back. The beam replays what the game wrote to the registers, so the layers
 * are left out by a mask of the renderer and not there. */
static uint8_t layers;
static uint16_t backdrop;
static bool changed;
/* The sky of the map gets a color of its own, if somebody paints over it. */
static int sky_painted = -1;
static uint16_t key;
static uint32_t key_seen;
static bool keyed;

static const uint8_t *Face(void)
{
    static const uint8_t *from;
    static uint8_t face[KDC_FACE_SIDE * KDC_FACE_SIDE * 4];
    static bool known;
    if (!g_snes || !g_snes->cart) return NULL;
    if (from != g_snes->cart->rom) {
        from = g_snes->cart->rom;
        const uint8_t *picture = KdcFacePicture(from, g_snes->cart->romImageSize);
        known = picture && KdcFaceDecode(picture, face);
    }
    return known ? face : NULL;
}

static uint16_t FreeColor(const Ppu *ppu)
{
    for (uint16_t color = 0x7c1f; color; --color) {
        unsigned i = 0;
        while (i < 256 && (ppu->cgram[i] & 0x7fff) != color) ++i;
        if (i == 256) return color;
    }
    return 0;
}

static Scene Find(const Ppu *ppu, const uint8_t *ram, bool usable, bool moved)
{
    const KdcSettings *settings = KdcSettingsCurrent();
    /* Where the course has solids, so have these. */
    if (!usable || !settings->props_3d || !settings->orbit || !KdcUseUsEnhancements() || KdcPracticeVisible() || PPU_forcedBlank(ppu) ||
        PPU_mode(ppu) != 1) return NO_SCENE;
    const KdcFrontVideo video = {PpuRenderVram(ppu), ppu->cgram, {ppu->bgXsc[0], ppu->bgXsc[1], ppu->bgXsc[2]}, ppu->vScroll[0], (float)PPU_brightness(ppu) / 15};
    if (moved) { title[0] = title[1]; cards[0] = cards[1]; map[0] = map[1]; }
    if (KdcIsTitle(ppu)) return KdcTitleCapture(ram, &video, &title[1]) && KdcTitleLogo(&video) ? TITLE : NO_SCENE;
    if (!KdcIsCourse(ppu) && KdcScoreCardsCapture(ram, &video, &cards[1])) return CARDS;
    return KdcCourseMapCapture(ram, &video, &map[1]) ? MAP : NO_SCENE;
}

bool KdcFrontFrame(Ppu *ppu, const uint8_t *ram, const KdcPlayerLook looks[2], bool usable)
{
    /* A frame that is drawn again has not moved. */
    const bool moved = last_frame != snes_frame_counter;
    last_frame = snes_frame_counter;
    const Scene was = scene;
    KdcTitleScene same_title = title[1];
    KdcScoreCards same_cards = cards[1];
    KdcCourseMap same_map = map[1];
    scene = Find(ppu, ram, usable, moved);
    if (scene != TITLE) title[0].active = title[1].active = false;
    if (scene != CARDS) cards[0].kind = cards[1].kind = KDC_CARD_NONE;
    if (scene != MAP) map[0].active = map[1].active = false;
    if (!scene) { loaded = false; return false; }
    if (was == scene && !moved) { title[1] = same_title; cards[1] = same_cards; map[1] = same_map; }
    else {
        KdcTitleStep(&title[0], &title[1]);
        KdcScoreCardsStep(&cards[0], &cards[1]);
        KdcCourseMapStep(&map[0], &map[1]);
        /* Then nothing makes an entrance, and what moves by itself goes on with the count of frames. */
        if (loaded) {
            title[1].age = map[1].age = (float)(SETTLED + snes_frame_counter);
            title[1].menu_age = SETTLED;
        }
        loaded = false;
    }
    for (unsigned i = 0; i < 2; ++i) {
        style.character[i] = (int)KdcCharacterShown(ram, i);
        KdcCosmeticsShades(i, &looks[i], style.shades[i]);
    }
    style.face = Face();
    style.extra = g_ws_extra;

    layers = g_snes_ppu_dbg_layer_mask;
    backdrop = ppu->cgram[0];
    changed = true;
    keyed = false;
    if (scene == CARDS) {
        g_snes_ppu_dbg_layer_mask &= (uint8_t)~LAYER_CARD;
    } else if (scene == MAP && sky_painted >= 0 && snes_frame_counter - sky_painted < KEEPS_KEY && (ppu->screenEnabled[0] & LAYER_SKY)) {
        key = FreeColor(ppu);
        keyed = true;
        g_snes_ppu_dbg_layer_mask &= (uint8_t)~LAYER_SKY;
        ppu->cgram[0] = key;
    }
    map[1].panel = keyed;
    return scene != TITLE;
}

void KdcFrontRestore(Ppu *ppu)
{
    if (!changed) return;
    changed = false;
    if (keyed)
        key_seen = 0xff000000u | (uint32_t)ppu->brightnessMult[key & 31] << 16 | (uint32_t)ppu->brightnessMult[key >> 5 & 31] << 8 | ppu->brightnessMult[key >> 10 & 31];
    g_snes_ppu_dbg_layer_mask = layers;
    ppu->cgram[0] = backdrop;
}

bool KdcFrontHides(unsigned type)
{
    if (scene == CARDS) return type == TASK_SCORE_NUMBER || type == TASK_SCORE_FLASH;
    return scene == MAP && ((type >= TASK_MAP_KIRBY && type <= TASK_MAP_HOP_STAR) || type == TASK_MAP_SHADOW);
}

void KdcFrontStateLoaded(void)
{
    memset(title, 0, sizeof(title));
    memset(cards, 0, sizeof(cards));
    memset(map, 0, sizeof(map));
    scene = NO_SCENE;
    last_frame = sky_painted = -1;
    loaded = true;
}

/* A pack of pictures has its own. */
bool KdcFrontShows(void) { return (scene == CARDS || scene == MAP) && !KdcHdPackAvailable(); }

bool KdcFrontBackdrop(uint8_t *to, size_t pitch, const uint8_t *field, int width, int height, double alpha, unsigned scale)
{
    if (!KdcFrontShows() || !KdcStageBackdrop(to, pitch, field, width, height, scale)) return false;
    if (scene == MAP) {
        sky_painted = snes_frame_counter;
        if (keyed) KdcCourseMapSky(to, pitch, width * (int)scale, height * (int)scale, key_seen, &map[1], (double)map[1].age + alpha);
    }
    return true;
}

void KdcFrontDraw(const KdcUi *ui)
{
    if (scene != TITLE) KdcTitleGone();
    /* Without the enhancements nobody looks at the frames any more. */
    if (!scene || KdcReplayBrowserOpen() || !KdcUseUsEnhancements()) return;
    static KdcTitleScene a_title;
    static KdcScoreCards a_card;
    static KdcCourseMap a_map;
    switch (scene) {
    case TITLE: KdcTitleBetween(&title[0], &title[1], ui->alpha, &a_title); KdcTitlePaint(ui, &a_title, &style); break;
    case CARDS: KdcScoreCardsBetween(&cards[0], &cards[1], ui->alpha, &a_card); KdcScoreCardsPaint(ui, &a_card, &style); break;
    case MAP: KdcCourseMapBetween(&map[0], &map[1], ui->alpha, &a_map); KdcCourseMapPaint(ui, &a_map, &style); break;
    default: break;
    }
}

void KdcFrontBehind(float *blur, float *dim)
{
    *blur = *dim = 0;
    /* The replay browser is drawn into the picture, and would be blurred with it. */
    if (scene != CARDS || KdcReplayBrowserOpen() || !KdcUseUsEnhancements()) return;
    /* The others have a field of their own. */
    if ((cards[1].kind != KDC_CARD_SOLO && cards[1].kind != KDC_CARD_MATCH) || cards[1].best) return;
    *blur = 0.45f;
    *dim = 0.10f;
}

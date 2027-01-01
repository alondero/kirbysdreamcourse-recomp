/* The solid introductions and dances in the running game: when they show, and with whom. stage_scene.h. */
#include "stage_scene.h"

#include "character_archetypes.h"
#include "common_rtl.h"
#include "course_view.h"
#include "kdc_config.h"
#include "regional_scenes.h"
#include "replay.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "widescreen.h"

#include <string.h>

extern Snes *g_snes;
extern int snes_frame_counter;

static KdcStageShot shot;
static KdcStageFrame before, now;
static KdcStageStyle style;
static int last_frame = -1;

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

bool KdcStageWanted(const Ppu *ppu)
{
    const KdcSettings *settings = KdcSettingsCurrent();
    return settings->props_3d && settings->orbit && KdcUseUsEnhancements() && (KdcIsCourseIntro(ppu) || KdcIsCourseDance(ppu));
}

/* The title is a layer of its own, with nothing else on it. */
static bool WithoutTitle(const Ppu *ppu, unsigned layer, int x, int y, uint16_t *tile, int *px, int *py, void *context)
{
    (void)ppu; (void)x; (void)y; (void)context;
    if (layer != 2) return false;
    *tile = 0;
    *px = *py = 0;
    return true;
}

bool KdcStageFrameBegin(Ppu *ppu, const uint8_t *ram)
{
    if (!KdcStageWanted(ppu) || !g_snes->cart || !KdcStageCapture(ppu, ram, KdcCosmeticsPalette(ppu), g_snes->cart->rom, g_snes->cart->romImageSize, &shot)) {
        if (now.scene) KdcStageForget();
        before.scene = now.scene = KDC_STAGE_NO_SCENE;
        return false;
    }
    /* A frame that is drawn again has not moved. */
    if (last_frame != snes_frame_counter) {
        before = now;
        KdcStageStep(&shot, &now);
        last_frame = snes_frame_counter;
    }
    for (unsigned i = 0; i < 2; ++i) style.character[i] = (int)KdcCharacterShown(ram, i);
    style.face = Face();
    style.extra = g_ws_extra;
    if (shot.title[0]) {
        /* The HUD's hook for each line (widescreen with the HUD at the edges) would take the
         * filter away again. No HUD is shown here. */
        ppu->presentationPrepare = NULL;
        PpuSetBackgroundSample(ppu, WithoutTitle, NULL);
    }
    return true;
}

void KdcStageStateLoaded(void)
{
    KdcStageForget();
    before.scene = now.scene = KDC_STAGE_NO_SCENE;
    last_frame = -1;
}

bool KdcStageShows(void) { return now.scene != KDC_STAGE_NO_SCENE; }

void KdcStageDraw(const KdcUi *ui)
{
    if (!now.scene || KdcReplayBrowserOpen()) return;
    static KdcStageFrame seen;
    KdcStageBetween(&before, &now, ui->alpha, &seen);
    KdcStagePaint(ui, &seen, &style);
}

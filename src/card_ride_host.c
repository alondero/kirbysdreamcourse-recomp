/* The stars of the score card in the running game: when they show, and for whom. card_ride.h. */
#include "card_ride.h"

#include "character_archetypes.h"
#include "common_rtl.h"
#include "course_3d_props.h"
#include "course_view.h"
#include "kdc_config.h"
#include "regional_scenes.h"
#include "replay.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "widescreen.h"

#include <string.h>

extern Snes *g_snes;

static KdcCardRide before, now;
static KdcCardRideStyle style;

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

bool KdcCardRideFrame(const Ppu *ppu, const uint8_t *ram, const KdcPlayerLook looks[2])
{
    before = now;
    memset(&now, 0, sizeof(now));
    /* Where the course has solids, so has the card. */
    const KdcSettings *settings = KdcSettingsCurrent();
    if (!settings->props_3d || !settings->orbit || !KdcUseUsEnhancements() || KdcIsCourse(ppu)) return false;
    KdcCardRideCapture(ram, PPU_forcedBlank(ppu) ? 0 : PPU_brightness(ppu), &now);
    if (!now.active) return false;
    for (unsigned i = 0; i < 2; ++i) {
        style.character[i] = (int)KdcCharacterShown(ram, i);
        KdcCosmeticsShades(i, &looks[i], style.shades[i]);
    }
    style.face = Face();
    style.extra = g_ws_extra;
    return true;
}

void KdcCardRideDraw(const KdcUi *ui)
{
    if (!now.active || KdcReplayBrowserOpen()) return;
    KdcCardRide seen;
    KdcCardRideBetween(&before, &now, ui->alpha, &seen);
    KdcCardRidePaint(ui, &seen, &style);
}

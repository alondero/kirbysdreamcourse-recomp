#include "course_hud.h"
#include "course_view.h"
#include "decomp_scene_memory.h"
#include "snes/ppu.h"
#include <string.h>

/* USA-only presentation. All artwork, digits and visibility are live.
 * No values are written into guest RAM, OAM, VRAM or registers. */
static struct {
    const uint8_t *ram;
    bool enabled, active, hidden, multi, expanded, energy_only, top_strip;
    unsigned portraits;
    uint8_t slots[2][4];
    uint8_t moved[8];               /* slots of sprites that were put at the edge for this line */
    unsigned moved_count;
    int extra, shift[2];
} hud;

static uint16_t Map(const Ppu *ppu, int column, int row)
{
    return PpuRenderVram(ppu)[0x3c00 + row * 32 + column];
}

bool KdcHudActive(const Ppu *ppu)
{
    return ppu && hud.active && ppu->backgroundSample == KdcHudSample;
}

/* Practice's top-center badge is drawn after the whole frame finishes, so
 * query the 2P top-strip latch recorded on the top strip's own scanlines
 * (lines 7..34 prepare drawn rows 8..35) rather than reading end-of-frame
 * registers that later scanlines may have modified. KdcPrepareHud clears the
 * latch at the start of every draw, so the badge always follows the most
 * recent draw (which is the picture that gets presented, including under
 * run-ahead), and a forced-blank draw that skips PrepareLine leaves the
 * latch cleared. */
bool KdcHudTopStripActive(const Ppu *ppu)
{
    return ppu && hud.top_strip;
}

static bool Signature(const Ppu *ppu)
{
    return hud.enabled && hud.ram && hud.extra >= 43 && KdcIsCourse(ppu) &&
        (ppu->renderFlags & kPpuRenderFlags_NewRenderer) &&
        ppu->bgXsc[2] == 0x3c && PPU_bgTileAdr(ppu, 2) == 0x4000 &&
        !PPU_bigTiles(ppu, 2) && !PPU_forcedBlank(ppu) &&
        /* Keep the same placement throughout hole-entry and exit fades.
         * The PPU still applies brightness to the relocated artwork. */
        PPU_mosaicSize(ppu) <= 1 &&
        !PPU_objInterlace(ppu) && PPU_objSize(ppu) == 0 &&
        ppu->hScroll[2] == 0 && ppu->vScroll[2] == 0 &&
        !(ppu->screenWindowed[0] & 4) && !(ppu->cgadsub & 4);
}

/* Four 16px pieces form each fixed conditions portrait. Matching the full
 * quartet (including palette, coordinates and size) avoids classifying a
 * world object from its screen position alone. Graphics inside these tiles
 * are updated by the game as the ability changes. */
static unsigned Portraits(Ppu *ppu)
{
    unsigned found[2] = {0, 0};
    memset(hud.slots, 0, sizeof(hud.slots));
    for (unsigned slot = 0; slot < 128; ++slot) {
        unsigned a = ppu->oam[slot * 2 + 1];
        int x = ppu->oam[slot * 2] & 255;
        int y = ppu->oam[slot * 2] >> 8;
        unsigned high = (ppu->highOam[slot / 4] >> ((slot & 3) * 2)) & 3;
        if (high != 2) continue; /* Positive X, 16px large object in size mode 0. */
        for (unsigned player = 0; player < (hud.multi ? 2u : 1u); ++player) {
            unsigned base = player ? 0x35a8 : 0x33a0;
            if (a < base || a > base + 6 || ((a - base) & 1)) continue;
            unsigned piece = (a - base) / 2;
            int ox = hud.multi ? (player ? 208 : 16) : 20;
            int oy = hud.multi ? 171 : 179;
            if (x != ox + (int)(piece & 1) * 16 ||
                y != oy + (int)(piece >> 1) * 16 || (found[player] & (1u << piece))) continue;
            found[player] |= 1u << piece;
            hud.slots[player][piece] = slot;
        }
    }
    unsigned complete = 0;
    for (unsigned player = 0; player < (hud.multi ? 2u : 1u); ++player)
        if (found[player] == 15) complete |= 1u << player;
    return complete;
}

/* The native panel also masks terrain/objects and admits fixed-color math.
 * Move that backing with the tile panel; otherwise a white hole remains at
 * the old HUD position. BG3 itself never participates in this window. */
static bool Windows(const Ppu *ppu, unsigned layer, int y,
                    int16_t *edges, uint8_t *count, uint8_t *bits)
{
    if (!KdcHudActive(ppu) || !hud.expanded || layer == 2 || layer == 3) return false;
    int inset = hud.extra > 96 ? hud.extra - 96 : 0;
    int left = -hud.extra + inset + 12;
    int right = 256 + hud.extra - inset - 12 - 32;
    int ranges[4], n = 0;
    if (!hud.multi) {
        if (y >= 180 && y < 212) { ranges[n++] = left + 36; ranges[n++] = left + 112; }
        if (y >= 164 && y < 212) { ranges[n++] = right - 80; ranges[n++] = right + 32; }
    } else {
        if (!hud.energy_only && y >= kKdcHudMultiTopY0 + kKdcHudMultiTopPad &&
            y < kKdcHudMultiTopY1 - kKdcHudMultiTopPad) {
            ranges[n++] = kKdcHudMultiTopX0 + kKdcHudMultiTopPad;
            ranges[n++] = kKdcHudMultiTopX1 - kKdcHudMultiTopPad;
        }
        if (y >= 180 && y < 196) {
            ranges[n++] = left + 32; ranges[n++] = left + 112;
            ranges[n++] = right - 80; ranges[n++] = right;
        }
    }
    edges[0] = -ppu->extraLeftCur;
    *count = 1; *bits = 0;
    for (int i = 0; i < n; i += 2) {
        edges[(*count)++] = ranges[i];
        *bits |= 1u << (*count - 1);
        edges[(*count)++] = ranges[i + 1];
    }
    edges[*count] = 256 + ppu->extraRightCur;
    return true;
}

/* Native HUD HDMA window profile measured from the supported USA ROM.
 * Anything else may be a transition/effect: retain the hardware layout. */
static bool SupportedWindow(const Ppu *ppu, int line)
{
    /* This selector enables only window 1. Window 2's unused bounds differ
     * between normal menu entry (255..0) and developer starts (0..0). */
    if (ppu->windowsel != 0x220000 || ppu->wbgobjlog ||
        ppu->cgwsel != 0x10 ||
        ppu->cgadsub != 0x33 || ppu->fixedColor != 0x7fff ||
        ppu->screenWindowed[0] != 0x13 || ppu->screenWindowed[1]) return false;
    int left = 128, right = 127;
    if (hud.expanded) {
        if (!hud.multi && line >= 179 && line < 211) { left = 56; right = 235; }
        if (hud.energy_only) {
            /* The short panel returns during a shot without the score rows.
             * Its backing starts at drawn row 196 and ends at row 212. */
            if (line >= 195 && line < 201) { left = 48; right = 207; }
            if (line == 201) { left = 47; right = 208; }
            if (line == 202) { left = 46; right = 209; }
            if (line >= 203 && line < 212) { left = 44; right = 212; }
        } else if (hud.multi) {
            if (line == 171 || line == 202) { left = 46; right = 209; }
            if (line == 172 || line == 201) { left = 47; right = 208; }
            if (line >= 173 && line < 201) { left = 48; right = 207; }
            if (line >= 203 && line < 213) { left = 44; right = 212; }
        }
    }
    return ppu->window1left == left && ppu->window1right == right;
}

static void PrepareLine(Ppu *ppu, int line, void *context)
{
    (void)context;
    bool on_top = line >= kKdcHudMultiTopY0 - 1 && line < kKdcHudMultiTopY1 - 1;
    /* Only the portraits that were moved here: what KdcHideSprites took away stays away. */
    for (unsigned i = 0; i < hud.moved_count; ++i) ppu->presentationObjShift[hud.moved[i]] = 0;
    hud.moved_count = 0;
    PpuSetBackgroundSample(ppu, NULL, NULL);
    hud.active = false;
    if (!Signature(ppu)) return;
    unsigned mode = KdcReadWord(hud.ram, TWO_PLAYER);
    if (mode > 1) return;
    hud.multi = mode != 0;
    /* The full and energy-only panels have independent live signatures.
     * The game restores the energy rows before the score/name rows return. */
    uint16_t border = Map(ppu, hud.multi ? 4 : 2, hud.multi ? 21 : 22);
    bool full = border == (hud.multi ? 0x34e7 : 0x3519);
    hud.energy_only = hud.multi && !full &&
        Map(ppu, 6, 24) == 0x3916 && Map(ppu, 25, 24) == 0x7516 &&
        Map(ppu, 5, 26) == 0x34fc && Map(ppu, 26, 26) == 0x74fc;
    hud.expanded = full || hud.energy_only;
    if (!SupportedWindow(ppu, line)) return;
    int inset = hud.extra > 96 ? hud.extra - 96 : 0;
    int left = -hud.extra + inset + 12;
    int right = 256 + hud.extra - inset - 12 - 32;
    hud.shift[0] = left - (hud.multi ? 16 : 20);
    hud.shift[1] = right - 208;
    hud.portraits = Portraits(ppu);
    bool hole_scored = hud.multi && KdcReadWord(hud.ram, HOLE_WINNER) != 0xffff;
    hud.active = hud.portraits == (hud.multi ? 3u : 1u) || (hole_scored && hud.portraits != 0);
    if (hud.active) {
        for (unsigned player = 0; player < (hud.multi ? 2u : 1u); ++player) {
            if (!(hud.portraits & (1u << player))) continue;
            for (unsigned i = 0; i < 4; ++i) {
                const unsigned slot = hud.slots[player][i];
                if (ppu->presentationObjShift[slot]) continue;
                ppu->presentationObjShift[slot] = hud.shift[player];
                hud.moved[hud.moved_count++] = (uint8_t)slot;
            }
        }
        PpuSetBackgroundSample(ppu, KdcHudSample, NULL);
        if (on_top && hud.multi && full) hud.top_strip = true;
    }
}

int KdcHudPortraitShift(const Ppu *ppu, int x, int y, uint16_t attributes)
{
    if (!KdcHudActive(ppu)) return 0;
    for (unsigned p = 0; p < (hud.multi ? 2u : 1u); ++p) {
        if (!(hud.portraits & (1u << p))) continue;
        unsigned base = p ? 0x35a8 : 0x33a0;
        unsigned piece = (attributes - base) / 2;
        if (attributes < base || attributes > base + 6 || ((attributes - base) & 1)) continue;
        if (x == (hud.multi ? (p ? 208 : 16) : 20) + (int)(piece & 1) * 16 &&
            y == (hud.multi ? 171 : 179) + (int)(piece >> 1) * 16)
            return hud.shift[p];
    }
    return 0;
}

static uint16_t Clean(int x, int y, int *px, int *py)
{
    bool flip;
    unsigned column = KdcReflectedColumn(x, 0, &flip) & 31;
    *px = x & 7; *py = y & 7;
    return KdcReadWord(hud.ram, KDC_SCENERY_TILES + 2 * (((y >> 3) & 31) * 32 + column)) ^
           (flip ? 0x4000 : 0);
}

/* The straight top border has a transparent interior row. Reuse that
 * row for padding so the native white backing shows through; the blank
 * cell between HOLE and SHOT is solid yellow, not neutral whitespace. */
static void Padding(const Ppu *ppu, int x, uint16_t *tile, int *px, int *py)
{
    *tile = Map(ppu, 3, 22); *px = x & 7; *py = 4;
}

static void SoloCard(const Ppu *ppu, int dx, int y,
                     uint16_t *tile, int *px, int *py)
{
    Padding(ppu, dx, tile, px, py);
    /* A complete independent outer frame, assembled from the original
     * outer corners/rails rather than the counter panel's inner cells. */
    int column = dx < 8 ? 2 : dx >= 112 ? 29 : 3;
    if (y < 168 || y >= 208) {
        *tile = Map(ppu, column == 2 ? 29 : column, y < 168 ? 22 : 26) ^ (column == 2 ? 0x4000 : 0);
        *px = dx & 7; *py = y & 7;
    } else if (column != 3) {
        *tile = Map(ppu, column, 23); *px = dx & 7; *py = y & 7;
    }
    /* Keep the complete name drawing and counters, including the drawing's
     * lower pink border. Stock occupies a separate row after a clear gap. */
    if (dx >= 8 && dx < 112 && y >= 167 && y < 193) {
        int sx = 56 + dx - 8, sy = y + 16;
        *tile = Map(ppu, sx >> 3, sy >> 3); *px = sx & 7; *py = sy & 7;
    }
    if (dx >= 24 && dx < 96 && y >= 200 && y < 208) {
        int sx = 160 + dx - 24;
        *tile = Map(ppu, sx >> 3, 25); *px = sx & 7; *py = y & 7;
    }
}

/* 4px end caps for the split 2P cards. In the USA ROM's BG3 HUD charset,
 * the 4 cap columns of tiles $0E7 (row 21 cols 4/27) and $0FC (row 26
 * cols 5/26) are 100% opaque (2bpp color indices 1 and 2, zero transparent
 * pixels), so the window mask starts 4px inward at the white interior. */
static void MultiCap(const Ppu *ppu, bool right_cap, int dx, int y, int y0, int y1,
                     uint16_t *tile, int *px, int *py)
{
    *px = (right_cap ? 4 : 0) + dx;
    if (y < y0 + 4) {
        /* The short panel erases the score row from the map, but its HUD
         * charset remains resident. Reuse that same outer-corner character. */
        *tile = hud.energy_only ? (right_cap ? 0x74e7 : 0x34e7) :
                                Map(ppu, right_cap ? 27 : 4, 21);
        *py = y - y0;
    } else if (y >= y1 - 4) {
        *tile = Map(ppu, right_cap ? 26 : 5, 26);
        *py = 4 + (y - (y1 - 4));
    } else {
        *tile = Map(ppu, right_cap ? 26 : 5, 26);
        *py = y & 3;
    }
}

/* $83:AD71 builds the live versus star columns; $83:AE8C uploads them to
 * BG3 columns 1/2 and 29/30, rows 1..20. These remain when status hides. */
static int StarPlayer(int x, int y)
{
    if (!hud.multi || y < 8 || y >= 168) return -1;
    if (x >= 8 && x < 24) return 0;
    if (x >= 232 && x < 248) return 1;
    return -1;
}

static int StarSourceX(int x, int y)
{
    for (int player = 0; player < 2; ++player)
        if (StarPlayer(x - hud.shift[player], y) == player)
            return x - hud.shift[player];
    return -1;
}

bool KdcHudSample(const Ppu *ppu, unsigned layer, int x, int y,
                  uint16_t *tile, int *px, int *py, void *context)
{
    (void)context;
    if (layer != 2 || !KdcHudActive(ppu)) return false;
    int star_x = StarSourceX(x, y);
    if (star_x >= 0 || StarPlayer(x, y) >= 0) {
        *tile = Clean(x, y, px, py);
        if (star_x >= 0) {
            uint16_t source = Map(ppu, star_x >> 3, y >> 3);
            uint16_t clean = KdcReadWord(hud.ram,
                KDC_SCENERY_TILES + 2 * ((y >> 3) * 32 + (star_x >> 3)));
            if (source != clean) { *tile = source; *px = star_x & 7; *py = y & 7; }
        }
        return true;
    }
    /* Suppress only the original expanded status band; shot art is separate.
     * Native screen y here is the SNES scanline, including its +1 phase. */
    if (hud.expanded && y >= (hud.multi ? 168 : 176) && y < kKdcHudCardY1)
        *tile = Clean(x, y, px, py);
    if (!hud.expanded) return true;
    int left = (hud.multi ? 16 : 20) + hud.shift[0];
    int right = 208 + hud.shift[1];
    int sx = -1, sy = y;
    if (!hud.multi) {
        /* Original portrait enclosure + energy tiles. Stock is removed from
         * this extension and reattached below the original identity/counters. */
        int dx = x - (left - 4);
        if (y >= 176 && y < kKdcHudCardY1 && dx >= 0 && dx < 120) {
            /* dx == 40 (left + 36, native sx = 56, tile col 7 px 0) is the
             * inner-left edge of the white energy window (y = 180..211). Its
             * top and bottom pixels (y = 180 at row 22 py 4, y = 211 at row 26
             * py 3) carry the 1px purple corner rounding matching dx = 111
             * (tile col 28 px 7), whereas rows 181..210 of tile col 7 hold the
             * player name box border and must sample the energy area at sx = 160. */
            sx = (dx < 40 || (dx == 40 && (y == 180 || y == 211))) ? 16 + dx : 160 + dx - 40;
            if (y >= 200 && y < 208 && dx >= 40 && dx < 112) {
                Padding(ppu, x, tile, px, py);
                return true;
            }
        }
        int edge = 256 + hud.extra - (hud.extra > 96 ? hud.extra - 96 : 0) - 8;
        dx = x - (edge - 120);
        if (dx >= 0 && dx < 120 && y >= kKdcHudCardY0 && y < kKdcHudCardY1) {
            SoloCard(ppu, dx, y, tile, px, py);
            return true;
        }
    } else {
        /* Energy retains the original pink/yellow frame; the original player
         * labels and POINT counters form a centered upper strip. */
        int dx = x - (left + 32);
        if (dx >= 0 && dx < 84 && y >= 176 && y < 200) {
            if (dx >= 80) {
                MultiCap(ppu, true, dx - 80, y, 176, 200, tile, px, py);
                return true;
            }
            sx = 48 + dx; sy = y + 16;
        }
        dx = x - (right - 84);
        if (dx >= 0 && dx < 84 && y >= 176 && y < 200) {
            if (dx < 4) {
                MultiCap(ppu, false, dx, y, 176, 200, tile, px, py);
                return true;
            }
            sx = 128 + dx - 4; sy = y + 16;
        }
        if (!hud.energy_only && x >= kKdcHudMultiTopX0 && x < kKdcHudMultiTopX1 &&
            y >= kKdcHudMultiTopY0 && y < kKdcHudMultiTopY1) {
            if (x < kKdcHudMultiTopX0 + kKdcHudMultiTopPad ||
                x >= kKdcHudMultiTopX1 - kKdcHudMultiTopPad) {
                MultiCap(ppu, x >= kKdcHudMultiTopX1 - kKdcHudMultiTopPad,
                         x < kKdcHudMultiTopX0 + kKdcHudMultiTopPad
                             ? x - kKdcHudMultiTopX0
                             : x - (kKdcHudMultiTopX1 - kKdcHudMultiTopPad),
                         y, kKdcHudMultiTopY0, kKdcHudMultiTopY1, tile, px, py);
                return true;
            }
            if (y >= kKdcHudMultiTopY1 - kKdcHudMultiTopPad) {
                *tile = Map(ppu, 5, 21) ^ 0x8000;
                *px = x & 7; *py = 4 + (y - (kKdcHudMultiTopY1 - kKdcHudMultiTopPad));
                return true;
            }
            sx = x; sy = y + 160;
        }
    }
    if (sx >= 0) {
        uint16_t source = Map(ppu, sx >> 3, sy >> 3);
        uint16_t clean = KdcReadWord(hud.ram, KDC_SCENERY_TILES + 2 * ((sy >> 3) * 32 + (sx >> 3)));
        if (source != clean) { *tile = source; *px = sx & 7; *py = sy & 7; }
    }
    return true;
}

bool KdcHudOverlayPixel(const Ppu *ppu, int x, int y)
{
    if (!KdcHudActive(ppu)) return false;
    bool in_hud = StarSourceX(x, y) >= 0;
    if (hud.expanded) {
        if (hud.multi && !hud.energy_only && y >= kKdcHudMultiTopY0 && y < kKdcHudMultiTopY1 &&
            x >= kKdcHudMultiTopX0 && x < kKdcHudMultiTopX1) {
            if (y >= kKdcHudMultiTopY0 + kKdcHudMultiTopPad &&
                y < kKdcHudMultiTopY1 - kKdcHudMultiTopPad &&
                x >= kKdcHudMultiTopX0 + kKdcHudMultiTopPad &&
                x < kKdcHudMultiTopX1 - kKdcHudMultiTopPad)
                return true;
            in_hud = true;
        } else if (y >= (hud.multi ? 168 : kKdcHudCardY0) && y < kKdcHudCardY1) {
            int left = (hud.multi ? 16 : 20) + hud.shift[0];
            int right = 208 + hud.shift[1];
            if (hud.multi) {
                if (y >= 180 && y < 196 &&
                    ((x >= left + 32 && x < left + 112) || (x >= right - 80 && x < right)))
                    return true;
                in_hud = y >= 176 && y < 200 &&
                    ((x >= left + 32 && x < left + 116) || (x >= right - 84 && x < right));
            } else {
                if ((y >= 180 && y < 212 && x >= left + 36 && x < left + 112) ||
                    (y >= 164 && y < 212 && x >= right - 80 && x < right + 32))
                    return true;
                in_hud = (y >= 176 && x >= left - 4 && x < left + 116) ||
                    (x >= right - 84 && x < right + 36);
            }
        }
    }
    if (!in_hud) {
        if (x < 0 || x >= 256 ||
            StarPlayer(x, y) >= 0 ||
            (hud.expanded && y >= (hud.multi ? 168 : 176) && y < kKdcHudCardY1))
            return false;
        uint16_t tile = Map(ppu, x >> 3, y >> 3);
        uint16_t clean = KdcReadWord(hud.ram,
                                     KDC_SCENERY_TILES + 2 * (((y >> 3) & 31) * 32 + (x >> 3)));
        if (tile == clean) return false;
        int px = (tile & 0x4000) ? ((x & 7) ^ 7) : (x & 7);
        int py = (tile & 0x8000) ? ((y & 7) ^ 7) : (y & 7);
        unsigned bits = PpuRenderVram(ppu)[(0x4000 + (tile & 1023) * 8 + py) & 0x7fff] >> (7 - px);
        return ((bits & 1) | ((bits >> 7) & 2)) != 0;
    }
    int px, py;
    uint16_t clean = Clean(x, y, &px, &py);
    uint16_t tile = x >= 0 && x < 256 ? Map(ppu, x >> 3, y >> 3) : clean;
    KdcHudSample(ppu, 2, x, y, &tile, &px, &py, NULL);
    if (tile != clean) {
        if (tile & 0x4000) px ^= 7;
        if (tile & 0x8000) py ^= 7;
        unsigned bits = PpuRenderVram(ppu)[(0x4000 + (tile & 1023) * 8 + py) & 0x7fff] >> (7 - px);
        if ((bits & 1) | ((bits >> 7) & 2)) return true;
    }
    return false;
}

/* Resets the per-draw static HUD state and top-strip latch before each PPU
 * frame render (including authentic debug renders). */
void KdcPrepareHud(Ppu *ppu, const uint8_t *ram, int extra, bool enabled)
{
    hud.ram = ram; hud.extra = extra; hud.enabled = enabled;
    hud.active = hud.hidden = false; hud.top_strip = false;
    hud.moved_count = 0;
    memset(ppu->presentationObjShift, 0, sizeof(ppu->presentationObjShift));
    ppu->presentationPrepare = enabled && extra ? PrepareLine : NULL;
    ppu->presentationContext = NULL;
    ppu->presentationWindows = enabled && extra ? Windows : NULL;
    PpuSetBackgroundSample(ppu, NULL, NULL);
}

static bool SampleScenery(const Ppu *ppu, unsigned layer, int x, int y,
                          uint16_t *tile, int *px, int *py, void *context)
{
    (void)ppu; (void)context;
    if (layer != 2) return false;
    *tile = Clean(x, y, px, py);
    return true;
}

/* Without the bar its white backing has to go as well. */
static bool NoWindows(const Ppu *ppu, unsigned layer, int y, int16_t *edges, uint8_t *count, uint8_t *bits)
{
    (void)layer;
    if (y < kKdcHudCardY0 || y >= kKdcHudCardY1 || ppu->windowsel != 0x220000 || ppu->fixedColor != 0x7fff) return false;
    edges[0] = -ppu->extraLeftCur;
    edges[1] = 256 + ppu->extraRightCur;
    *count = 1;
    *bits = 0;
    return true;
}

static void PrepareHiddenLine(Ppu *ppu, int line, void *context)
{
    (void)line; (void)context;
    const bool course = KdcIsCourse(ppu) && ppu->bgXsc[2] == 0x3c && ppu->hScroll[2] == 0 && ppu->vScroll[2] == 0;
    PpuSetBackgroundSample(ppu, course ? SampleScenery : NULL, NULL);
}

void KdcHideHud(Ppu *ppu, const uint8_t *ram)
{
    hud.ram = ram;
    hud.active = false;
    hud.hidden = true;
    ppu->presentationPrepare = PrepareHiddenLine;
    ppu->presentationContext = NULL;
    ppu->presentationWindows = NoWindows;
}

bool KdcHudHidden(void) { return hud.hidden; }

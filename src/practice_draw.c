/* Decode the typeface from the user's live title-menu VRAM. No extracted
 * artwork ships with this panel; its geometry is drawn by the host. */
#include "practice.h"
#include "replay.h"
#include "launcher_settings.h"
#include "hole_editor.h"
#include "editor_view.h"
#include "editor_orbit.h"
#include "editor_export.h"
#include "ascii_font.h"
#include "course_pack.h"
#include "hd_textures.h"
#include "hd_pack.h"
#include "course_hud.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "snes/cart.h"
#include "snes_overlay_draw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t font[64][8][8];
static bool font_ready;
extern Snes *g_snes;

void KdcPracticeCaptureFont(const Ppu *ppu)
{
    if (!KdcPracticeCurrentView()->title || PPU_forcedBlank(ppu) ||
        PPU_brightness(ppu) != 15) return;
    const uint16_t *vram = PpuRenderVram(ppu);
    unsigned base = PPU_bgTileAdr(ppu, 2);
    for (unsigned c = 0; c < 64; ++c)
        for (unsigned y = 0; y < 8; ++y)
            for (unsigned x = 0; x < 8; ++x) {
                uint16_t bits = vram[(base + c * 8 + y) & 0x7fff];
                unsigned index = ((bits >> (7 - x)) & 1) | ((bits >> (14 - x)) & 2);
                uint16_t color = ppu->cgram[index];
                unsigned light = (color & 31) + ((color >> 5) & 31) + ((color >> 10) & 31);
                font[c][y][x] = index ? (light > 40 ? 2 : 1) : 0;
            }
    font_ready = true;
}

typedef struct { uint32_t *pixels; int stride, height, left, scale; } Canvas;

static void Box(Canvas *c, int x, int y, int w, int h, uint32_t color)
{
    int s = c->scale ? c->scale : 1;
    snes_ovl_fill_rect(c->pixels, c->stride, c->height, (c->left + x) * s, y * s, w * s, h * s, color);
}

static void RoundedBox(Canvas *c, int x, int y, int w, int h, uint32_t color)
{
    int s = c->scale ? c->scale : 1;
    if (s <= 1) {
        Box(c, x, y, w, h, color);
        return;
    }
    int x0 = (c->left + x) * s, y0 = y * s, sw = w * s, sh = h * s, r = s * 2;
    for (int py = 0; py < sh; ++py) {
        int dy = py < r ? (r - 1 - py) : (py >= sh - r ? py - (sh - r) : 0);
        int inset = 0;
        while (inset < r && (r - 1 - inset) * (r - 1 - inset) + dy * dy > r * r) ++inset;
        snes_ovl_fill_rect(c->pixels, c->stride, c->height, x0 + inset, y0 + py, sw - 2 * inset, 1, color);
    }
}

static unsigned Div255(unsigned v)
{
    v += 128u;
    return (v + (v >> 8)) >> 8;
}

static uint32_t Blend(uint32_t background, uint32_t ink)
{
    const unsigned a = ink >> 24;
    if (a == 255u) return ink;
    if (!a) return background;
    const unsigned inv = 255u - a;
    const unsigned r = Div255(((ink >> 16) & 255u) * a + ((background >> 16) & 255u) * inv);
    const unsigned g = Div255(((ink >> 8) & 255u) * a + ((background >> 8) & 255u) * inv);
    const unsigned b = Div255((ink & 255u) * a + (background & 255u) * inv);
    return 0xff000000u | (r << 16) | (g << 8) | b;
}

static void BlitArt(Canvas *c, int x, int y, const uint32_t pixels[1024])
{
    x=(c->left+x)*4;
    y*=4;
    for (int j=0;j<32;++j) {
        if (y+j<0 || y+j>=c->height) continue;
        uint32_t *row=c->pixels+(size_t)(y+j)*c->stride;
        for (int i=0;i<32;++i) if (x+i>=0 && x+i<c->stride)
            row[x+i]=Blend(row[x+i],pixels[j*32+i]);
    }
}

static void DrawExtraGlyph(Canvas *c, int x, int y, char ch, uint32_t color)
{
    /* Minimal host-drawn fallback for punctuation absent from the guest's
     * title font sheet (apostrophe and ampersand in custom course names). */
    const uint32_t shadow = 0xff161038;
    if (ch == '\'') {
        Box(c, x + 3, y + 1, 3, 4, shadow);
        Box(c, x + 3, y + 1, 2, 3, color);
    } else if (ch == '&') {
        static const uint8_t rows[7] = {0x38, 0x44, 0x38, 0x54, 0x48, 0x44, 0x3a};
        for (int py = 0; py < 7; ++py)
            for (int px = 0; px < 8; ++px)
                if (rows[py] & (0x80u >> px)) {
                    Box(c, x + px + 1, y + py + 1, 1, 1, shadow);
                    Box(c, x + px, y + py, 1, 1, color);
                }
    }
}
static void Text(Canvas *c, int x, int y, const char *s, uint32_t color)
{
    int scale = c->scale ? c->scale : 1;
    if (!font_ready) {
        snes_ovl_draw_text(c->pixels, c->stride, c->height, (c->left + x) * scale, y * scale, s, color, scale);
        return;
    }
    for (; *s; ++s, x += 8) {
        unsigned glyph = KdcPracticeGuestGlyph(*s);
        if (glyph >= 64) {
            DrawExtraGlyph(c, x, y, *s, color);
            continue;
        }
        for (int py = 0; py < 8; ++py)
            for (int px = 0; px < 8; ++px) {
                uint8_t ink = font[glyph][py][px];
                if (ink) Box(c, x + px, y + py, 1, 1, ink == 2 ? color : 0xff161038);
            }
    }
}
/* A 4x7 triangle centred on y, apex pointing left unless right is set. The
 * guest font sheet carries chevrons at tiles 10 and 12, but the picker draws
 * solid triangles so both arrow pairs match the mode row's style. */
static void Triangle(Canvas *c, int x, int y, bool right, uint32_t color)
{
    int s = c->scale ? c->scale : 1;
    if (s == 4) {
        for (int i = 0; i < 16; ++i) {
            int col = right ? (x * 4 + 15 - i) : (x * 4 + i);
            snes_ovl_fill_rect(c->pixels, c->stride, c->height, c->left * 4 + col, y * 4 + 2 - i, 1, i * 2 + 1, color);
        }
        return;
    }
    for (int i = 0; i < 4; ++i) {
        Box(c, right ? x + 3 - i : x + i, y - i, 1, i * 2 + 1, color);
    }
}
static void Center(Canvas *c, int y, const char *text, uint32_t color)
{
    Text(c, (256 - (int)strlen(text) * 8) / 2, y, text, color);
}

/* USA conditions portraits: 849E07 selects two 256-byte DMA strips.
 * Decode directly from the player's verified cartridge, including its palette;
 * no artwork is bundled or written into guest VRAM. */
static unsigned RomByte(unsigned address)
{
    return g_snes->cart->rom[((address >> 16) & 0x7f) * 0x8000 + (address & 0x7fff)];
}
static unsigned RomWord(unsigned address)
{
    return RomByte(address) | (RomByte(address + 1) << 8);
}
/* The game's own 4bpp character, each pixel repeated 4x4. */
static void NearestTile(const PpuHdTileQuery *q, uint32_t pixels[1024])
{
    for (unsigned y = 0; y < 32; ++y)
        for (unsigned x = 0; x < 32; ++x) {
            unsigned row = y / 4, bit = 7 - x / 4;
            unsigned lo = q->words[row], hi = q->words[row + 8];
            unsigned ink = ((lo >> bit) & 1) | ((lo >> (bit + 8)) & 1) << 1 |
                ((hi >> bit) & 1) << 2 | ((hi >> (bit + 8)) & 1) << 3;
            unsigned c = q->colors[ink];
            pixels[y * 32 + x] = !ink ? 0 : 0xff000000u | ((c & 31) * 255 / 31) << 16 |
                ((c >> 5 & 31) * 255 / 31) << 8 | (c >> 10 & 31) * 255 / 31;
        }
}
static void Ability(Canvas *c, int x, int y, unsigned ability)
{
    if (!g_snes || !g_snes->cart || g_snes->cart->romImageSize != 0x100000 ||
        ability >= KDC_PRACTICE_ABILITIES) return;
    unsigned script = 0x840000 | RomWord(0x849e07 + ability * 4);
    if (c->scale==4) {
        static uint32_t tiles[16][1024];
        static int cached=-1;
        static uint64_t cached_pack_revision;
        const uint64_t pack_revision = KdcHdPackRevision();
        if ((int)ability!=cached || pack_revision != cached_pack_revision) {
            PpuHdTileQuery q={.scale=4,.layer=4,.bpp=4};
            for (unsigned k=1;k<16;++k) q.colors[k]=RomWord(0x94a849+k*2);
            for (unsigned i=0;i<16;++i) {
                unsigned strip=script+((i/4)%2)*8;
                unsigned source=RomWord(strip+3)|(RomByte(strip+5)<<16);
                unsigned addr=source+((i/8)*4+i%4)*32;
                for (unsigned k=0;k<16;++k) q.words[k]=RomWord(addr+2*k);
                if (!KdcHdPackTile(&q,tiles[i])) NearestTile(&q,tiles[i]);
            }
            cached=(int)ability;
            cached_pack_revision = pack_revision;
        }
        for (unsigned i=0;i<16;++i) BlitArt(c,x+8*(i%4),y+8*(i/4),tiles[i]);
        return;
    }
    uint32_t pal[16] = {0};
    for (unsigned i = 1; i < 16; ++i) {
        unsigned color = RomWord(0x94a849 + i * 2);
        unsigned r = color & 31, g = (color >> 5) & 31, b = (color >> 10) & 31;
        pal[i] = 0xff000000u | ((r * 255 / 31) << 16) | ((g * 255 / 31) << 8) | (b * 255 / 31);
    }
    for (unsigned py = 0; py < 32; ++py) {
        unsigned strip = script + (py % 16 / 8) * 8;
        unsigned source = RomWord(strip + 3) | (RomByte(strip + 5) << 16);
        for (unsigned px = 0; px < 32; ++px) {
            unsigned tile = (py / 16 * 4 + px / 8) * 32;
            unsigned row = source + tile + (py % 8) * 2;
            unsigned bit = 7 - px % 8;
            unsigned ink = ((RomByte(row) >> bit) & 1) |
                (((RomByte(row + 1) >> bit) & 1) << 1) |
                (((RomByte(row + 16) >> bit) & 1) << 2) |
                (((RomByte(row + 17) >> bit) & 1) << 3);
            if (ink)
                Box(c, x + (int)px, y + (int)py, 1, 1, pal[ink]);
        }
    }
}

static const KdcCoursePack *FindPracticeExternalPack(int mode, bool *two_player)
{
    if (mode < 4 || !KdcCoursePacksMenuEnabled()) return NULL;
    unsigned target = (unsigned)(mode - 4) / 2u;
    if (two_player) *two_player = ((mode - 4) & 1) != 0;
    unsigned seen = 0u, total = KdcCoursePackCount();
    for (unsigned i = 0; i < total; ++i) {
        const KdcCoursePack *p = KdcCoursePackGet(i);
        if (p && p->external) {
            if (seen == target) return p;
            ++seen;
        }
    }
    return NULL;
}

static void DrawEditorPalette(Canvas *c, const KdcPracticeView *v, uint32_t white,
                              uint32_t yellow, uint32_t pink)
{
    const KdcEditorPalette *palette = &kdc_editor_palettes[kdc_editor.category];
    const KdcEditorBrushGroup *group = &palette->groups[v->editor_group];
    enum { VISIBLE = 8 };
    int first = v->row < VISIBLE ? 0 : v->row - VISIBLE + 1;
    if (first + VISIBLE > group->count)
        first = group->count > VISIBLE ? group->count - VISIBLE : 0;
    RoundedBox(c, 9, 40, 238, 155, 0xff302468);
    Box(c, 13, 44, 230, 15, 0xffa84480);
    Text(c, 18, 48, group->name, white);
    if (palette->count > 1) Text(c, 169, 48, "L/R GROUP", yellow);
    for (int i = first; i < group->count && i < first + VISIBLE; ++i) {
        int y = 62 + 14*(i-first);
        if (i == v->row) {
            Box(c, 15, y, 222, 13, 0xff6654ac);
            Triangle(c, 20, y + 6, true, yellow);
        }
        if (kdc_editor.category == EDIT_ENEMIES || kdc_editor.category == EDIT_OBSTACLES) {
            int width, height;
            const uint32_t *pose = KdcEditorObjectPose(group->brushes[i].value, &width, &height);
            if (pose) {
                int size = width > height ? width : height;
                for (int dy = 0; dy < 12; ++dy)
                    for (int dx = 0; dx < 12; ++dx) {
                        int sx = dx*size/12 - (size-width)/2;
                        int sy = dy*size/12 - (size-height)/2;
                        if (sx < 0 || sx >= width || sy < 0 || sy >= height) continue;
                        uint32_t ink = pose[sy*width + sx];
                        if (ink) Box(c, 29+dx, y+dy, 1, 1, ink);
                    }
            }
        }
        Text(c, 43, y+2, group->brushes[i].name, i == v->row ? yellow : white);
    }
    if (group->count > VISIBLE) {
        int thumb = (14*VISIBLE)*VISIBLE/group->count;
        int offset = (14*VISIBLE - thumb)*first/(group->count - VISIBLE);
        Box(c, 239, 62, 3, 14*VISIBLE, 0xff51427d);
        Box(c, 239, 62+offset, 3, thumb, pink);
    }
    Center(c, 182, "A CHOOSE     B BACK", pink);
}

static void PathGlyph(Canvas *c, int x, int y, char ch, uint32_t color)
{
    unsigned glyph = (unsigned char)ch;
    if (glyph < 32 || glyph > 126) glyph = '?';
    const uint8_t *rows = KdcAsciiFont8x8[glyph - 32];
    for (int py = 0; py < 8; ++py)
        for (int px = 0; px < 8; ++px)
            if (rows[py] & (1u << px)) Box(c, x + px, y + py, 1, 1, color);
}

static void PathText(Canvas *c, int x, int y, const char *text, uint32_t color)
{
    for (int i = 0; text[i]; ++i) {
        PathGlyph(c, x + 8*i, y, text[i], color);
    }
}

static void ScrollingPath(Canvas *c, int x, int y, const char *path,
                          unsigned scroll, uint32_t color)
{
    enum { VISIBLE = 24 };
    char window[VISIBLE + 1];
    size_t length = strlen(path);
    if (length <= VISIBLE) {
        snprintf(window, sizeof(window), "%s", path);
    } else {
        size_t span = length + VISIBLE;
        size_t start = (scroll / 4u) % span;
        for (unsigned i = 0; i < VISIBLE; ++i) {
            size_t at = start + i;
            window[i] = at < length ? path[at] : ' ';
        }
        window[VISIBLE] = 0;
    }
    PathText(c, x, y, window, color);
}

static void DrawEditorPanel(Canvas *c, const KdcPracticeView *v, uint32_t white,
                            uint32_t yellow, uint32_t pink)
{
    static const int positions[] = {3, 47, 86, 142, 208, 253};
    static const char *const tabs[] = {"LAND", "TEE", "ENEMY", "HAZARDS", "ERASE"};
    Box(c, 0, 0, 256, 37, 0xff302468);
    Text(c, 5, 4, KdcEditorActiveBrush()->name, white);
    char cell[24];
    snprintf(cell, sizeof(cell), "%02d %02d", kdc_editor.x+1, kdc_editor.y+1);
    Text(c, 213, 4, cell, pink);
    for (int i = 0; i < EDIT_CATEGORY_COUNT; ++i) {
        int x = positions[i], w = positions[i+1] - x - 2;
        bool selected = i == (int)kdc_editor.category;
        RoundedBox(c, x, 16, w, 17, selected ? yellow : 0xff51427d);
        Box(c, x+1, 17, w-2, 15, selected ? 0xffa84480 : 0xff392e5b);
        Text(c, x + (w - (int)strlen(tabs[i])*8)/2, 20, tabs[i], white);
    }
    if (v->screen == KDC_EDITOR_BRUSHES) {
        DrawEditorPalette(c, v, white, yellow, pink);
    } else if (v->screen == KDC_EDITOR_FILES) {
        static unsigned path_scroll;
        ++path_scroll;
        char slot[32], hole_path[1024], ips_path[1024];
        RoundedBox(c, 20, 45, 216, 145, 0xff302468);
        snprintf(slot, sizeof(slot), "< HOLE-%02d.KDCHOLE >", kdc_editor.slot + 1);
        Center(c, 53, slot, yellow);
        Center(c, 78, v->row == 0 ? "> SAVE" : "  SAVE", white);
        Center(c, 94, v->row == 1 ? "> LOAD" : "  LOAD", white);
        Center(c, 110, v->row == 2 ? "> EXPORT 1-8 IPS" : "  EXPORT 1-8 IPS", white);
        char leaf[32];
        snprintf(leaf, sizeof(leaf), "hole-%02d.kdchole", kdc_editor.slot + 1);
        if (!KdcEditorStoragePath(leaf, hole_path, sizeof(hole_path)))
            snprintf(hole_path, sizeof(hole_path), "PATH UNAVAILABLE");
        if (!KdcEditorExportPath(ips_path, sizeof(ips_path)))
            snprintf(ips_path, sizeof(ips_path), "PATH UNAVAILABLE");
        Text(c, 31, 129, "SAVE PATH", pink);
        ScrollingPath(c, 31, 139, hole_path, path_scroll, white);
        Text(c, 31, 153, "IPS PATH", pink);
        ScrollingPath(c, 31, 163, ips_path, path_scroll, white);
        Center(c, 178, "A CONFIRM   B CANCEL", pink);
    } else {
        Box(c, 0, 198, 256, 26, 0xff302468);
        Center(c, 201, v->error ? v->error : "MOVE  L/R TOOL  A PAINT  B BACK",
               v->error ? yellow : white);
        bool palette = kdc_editor_palettes[kdc_editor.category].count > 1 ||
            kdc_editor_palettes[kdc_editor.category].groups[0].count > 1;
        static const int action_x[] = {2, 66, 130, 194};
        static const char *const action_label[] = {"BRUSH", "PLAY", "FILES", "BACK"};
        for (int i = 0; i < 4; ++i) {
            bool enabled = i != 0 || palette;
            uint32_t border = enabled ? pink : 0xff51427d;
            RoundedBox(c, action_x[i], 209, 60, 14, border);
            Box(c, action_x[i]+1, 210, 58, 12, enabled ? 0xff392e5b : 0xff302468);
            const char *label = action_label[i];
            Text(c, action_x[i] + (60 - (int)strlen(label)*8)/2, 212, label,
                 enabled ? white : 0xff776f91);
        }
    }
}


static void DrawPracticeCanvas(Canvas *c)
{
    const KdcPracticeView *v = KdcPracticeCurrentView();
    const uint32_t white = 0xffffffff, yellow = 0xffffe890, pink = 0xffffb8de;
    if (v->screen >= KDC_EDITOR_BOARD) {
        DrawEditorPanel(c, v, white, yellow, pink);
        return;
    }
    if (!v->screen) {
        /* CPU and custom 2P matches do not show the practice badge. */
        int y = g_snes && KdcHudTopStripActive(g_snes->ppu) ? kKdcHudMultiTopY1 + 2 : 3;
        RoundedBox(c, 84, y, 88, 12, 0xff30206a);
        Center(c, y + 2, "PRACTICE", yellow);
        return;
    }
    RoundedBox(c, 14, 22, 230, 184, 0xff161038);
    RoundedBox(c, 12, 20, 230, 184, 0xffffcf68);
    RoundedBox(c, 14, 22, 226, 180, 0xff6654ac);
    for (int y = 24; y < 200; y += 8)
        for (int x = 16; x < 240; x += 8)
            Box(c, x, y, 8, 8, ((x + y) / 8) % 2 ? 0xff302468 : 0xff382c78);
    RoundedBox(c, 24, 30, 208, 22, 0xffa84480);
    const char *banner = v->screen == 3
                             ? (v->cpu ? "1P VS CPU COURSES" : "MORE 2P COURSES")
                             : v->cpu ? "1P VS CPU"
                             : v->custom_match ? "2P MATCH"
                                               : "HOLE PRACTICE";
    Center(c, 37, banner, white);
    if (v->screen == 1) {
        static const char *const names[] = {"1P NORMAL", "1P EXTRA", "2P NORMAL", "2P EXTRA"};
        bool ext_2p = false;
        const KdcCoursePack *ext = FindPracticeExternalPack(v->mode, &ext_2p);
        char mode_label[24];
        if (ext) {
            snprintf(mode_label, sizeof(mode_label), "%s %s",
                     ext->short_name, ext_2p ? "2P" : "1P");
        } else {
            snprintf(mode_label, sizeof(mode_label), "%s",
                     names[v->mode >= 0 && v->mode < 4 ? v->mode : 0]);
        }
        Text(c, 32, 62, "MODE", yellow);
        if (v->row == 0) RoundedBox(c, 88, 59, 136, 14, 0xffa84480);
        Text(c, 108, 62, mode_label, white);
        Triangle(c, 96, 65, false, pink);
        Triangle(c, 208, 65, true, pink);
        if (ext) {
            char hdr[32];
            int ci = (v->course >= 0 && (unsigned)v->course < ext->course_count) ? v->course : 0;
            snprintf(hdr, sizeof(hdr), "COURSE %02d/%02u", ci + 1, ext->course_count);
            Text(c, 32, 82, hdr, yellow);
            RoundedBox(c, 28, 93, 200, 16, v->row == 1 ? 0xffa84480 : 0xff21184a);
            Triangle(c, 34, 100, false, pink);
            Center(c, 97, ext->courses[ci].name, v->row == 1 ? yellow : white);
            Triangle(c, 218, 100, true, pink);
        } else {
            Text(c, 32, 82, "COURSE", yellow);
            int count = v->mode >= 2 ? 4 : 8;
            for (int i = 0; i < count; ++i) {
                int x = 32 + i * 24;
                RoundedBox(c, x - 3, 93, 20, 16, i == v->course ?
                    (v->row == 1 ? 0xffbf508a : 0xff6856aa) : 0xff21184a);
                char number[] = {(char)('1' + i), 0};
                Text(c, x + 3, 97, number, i == v->course ? yellow : white);
            }
        }
        Text(c, 32, 112, "HOLE", yellow);
        for (int i = 0; i < 8; ++i) {
            int x = 32 + i * 24;
            RoundedBox(c, x - 3, 123, 20, 16, i == v->hole ?
                (v->row == 2 ? 0xffbf508a : 0xff6856aa) : 0xff21184a);
            char number[] = {(char)('1' + i), 0};
            Text(c, x + 3, 127, number, i == v->hole ? yellow : white);
        }
        Text(c, 32, 152, "ABILITY", yellow);
        if (v->row == 3) RoundedBox(c, 92, 143, 132, 34, 0xffa84480);
        Ability(c, 96, 144, (unsigned)v->ability);
        Triangle(c, 128, 159, false, pink);
        Text(c, 140, 156, KdcPracticeAbilityName((unsigned)v->ability), white);
        Triangle(c, 216, 159, true, pink);
        if (v->row == 4) RoundedBox(c, 60, 178, 136, 14, 0xffa84480);
        Center(c, 181, "PLAY THIS HOLE", v->row == 4 ? yellow : white);
    } else if (v->screen == 3) {
        const KdcCoursePack *p = KdcCoursePackGet((unsigned)(v->pack >= 0 ? v->pack : 0));
        unsigned ci = (p && v->pack_course >= 0 && (unsigned)v->pack_course < p->course_count)
                          ? (unsigned)v->pack_course : 0u;
        char pack_hdr[32], course_hdr[32];
        snprintf(pack_hdr, sizeof(pack_hdr), "PACK %d/%u",
                 v->pack + 1, KdcCoursePackCount());
        Text(c, 32, 64, pack_hdr, yellow);
        RoundedBox(c, 28, 76, 200, 18, v->row == 0 ? 0xffa84480 : 0xff21184a);
        Triangle(c, 34, 84, false, pink);
        Center(c, 81, p ? p->name : "NONE", v->row == 0 ? yellow : white);
        Triangle(c, 218, 84, true, pink);

        snprintf(course_hdr, sizeof(course_hdr), "COURSE %02u/%02u",
                 ci + 1u, p ? p->course_count : 0u);
        Text(c, 32, 108, course_hdr, yellow);
        RoundedBox(c, 28, 120, 200, 18, v->row == 1 ? 0xffa84480 : 0xff21184a);
        Triangle(c, 34, 128, false, pink);
        Center(c, 125, (p && p->course_count) ? p->courses[ci].name : "NONE",
               v->row == 1 ? yellow : white);
        Triangle(c, 218, 128, true, pink);

        if (v->row == 2) RoundedBox(c, 48, 162, 160, 16, 0xffa84480);
        Center(c, 166, "PLAY THIS COURSE", v->row == 2 ? yellow : white);
    } else {
        static const char *const options[] = {"RESUME", "RESTART HOLE", "CHOOSE A HOLE", "EXIT PRACTICE"};
        static const char *const match[] = {"RESUME", "EXIT MATCH"};
        bool is_match = v->cpu || v->custom_match;
        int rows = is_match ? 2 : 4;
        for (int row = 0; row < rows; ++row) {
            int y = 72 + row * 24;
            if (v->row == row) RoundedBox(c, 40, y - 4, 176, 17, 0xffa84480);
            Center(c, y, is_match ? match[row] : kdc_editor_playing && row == 2 ? "BACK TO EDITOR" : options[row], v->row == row ? yellow : white);
        }
    }
    if (v->screen == 1) {
        RoundedBox(c, 49, 193, 158, 13, v->row == 5 ? 0xffa84480 : 0xff21184a);
        Center(c, 196, "EDIT THIS HOLE", v->row == 5 ? yellow : white);
    } else if (v->screen == 2) {
        Center(c, 195, "X REC  Y GHOST  SEL REPLAYS", pink);
    } else Center(c, 195, v->screen == 3 && v->active
                        ? "A SELECT   B EXIT" : "A SELECT   B BACK", pink);
    if (v->screen == 1 && !v->error) {
        Center(c, 210, KdcReplaysPracticeGhostEnabled()
                           ? "SEL REPLAYS   Y GHOST ON" : "SEL REPLAYS   Y GHOST OFF", pink);
    }
    if (v->error) {
        RoundedBox(c, 8, 207, 240, 13, 0xff302468);
        Center(c, 210, v->error, yellow);
    }
}

static bool DrawEditor(uint8_t *dst, size_t pitch, int width, int height, int scale)
{
    int screen = KdcPracticeCurrentView()->screen;
    if (screen < KDC_EDITOR_BOARD) return false;
    Canvas c = {(uint32_t *)dst, (int)(pitch / 4), height * scale, (width - 256) / 2, scale};
    if (g_snes && g_snes->cart) {
        if (KdcPracticeCurrentView()->editor_orbit)
            KdcEditorOrbitDrawCourse(c.pixels, c.stride, width, height, scale,
                                     g_snes->cart->rom, g_snes->cart->romImageSize);
        else
            KdcEditorDrawCourse(c.pixels, c.stride, width, height, scale,
                                g_snes->cart->rom, g_snes->cart->romImageSize);
    }
    DrawPracticeCanvas(&c);
    return true;
}

void KdcPracticeDraw(uint8_t *dst, size_t pitch, int width, int height)
{
    if (!KdcPracticeVisible() || width < 256 || height < 224 || pitch < (size_t)width * 4) return;
    if (DrawEditor(dst, pitch, width, height, 1)) return;
    Canvas c = {(uint32_t *)dst, (int)(pitch / 4), height, (width - 256) / 2, 1};
    DrawPracticeCanvas(&c);
}

void KdcPracticeDrawHd(uint8_t *dst, size_t pitch, int width, int height, unsigned scale)
{
    if (scale && width >= 256 && height >= 224 && pitch >= (size_t)width*scale*4 &&
        DrawEditor(dst, pitch, width, height, (int)scale)) return;
    if (scale == 4 && KdcHdPackAvailable()) {
        if (!KdcPracticeVisible() || width < 256 || height < 224 || pitch < (size_t)width * scale * 4) return;
        Canvas c = {(uint32_t *)dst, (int)(pitch / 4), height * (int)scale, (width - 256) / 2, (int)scale};
        DrawPracticeCanvas(&c);
        return;
    }
    static uint32_t panel[256 * 224];
    memset(panel, 0, sizeof(panel));
    KdcPracticeDraw((uint8_t *)panel, 256 * 4, 256, 224);
    snes_ovl_blit_panel_rect(dst, (int)pitch, width * (int)scale, height * (int)scale,
                            panel, 256, 224, (width - 256) * (int)scale / 2, 0,
                            256 * (int)scale, 224 * (int)scale);
}

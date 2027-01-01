/* The modern HUD in the running game: when it shows, and for whom. docs/modern-hud.md. */
#include "modern_hud.h"

#include "character_select.h"
#include "course_effects.h"
#include "course_geometry.h"
#include "course_view.h"
#include "cpu_opponent.h"
#include "decomp_scene_memory.h"
#include "kdc_config.h"
#include "launcher_settings.h"
#include "player_cosmetics.h"
#include "practice.h"
#include "regional_scenes.h"
#include "replay.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "window_screens.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern uint8_t g_ram[0x20000];

extern Snes *g_snes;
extern int snes_frame_counter;

static KdcHudSnapshot before, now;
static bool hidden, left;                /* asked to hide; gone with the star */
static float shown_share = 1;           /* how much of it shows after it was hidden */
static uint32_t drawn_at;
static int widgets;
static float last_power[2] = {-1, -1};
static uint8_t map_material[KDC_HUD_MAP_CELLS];
static float map_height[KDC_HUD_MAP_CELLS];
static uint64_t map_revision;
static int map_x, map_y, map_w, map_h;

void KdcModernHudHide(bool hide) { hidden = hide; }

void KdcModernHudReset(void)
{
    memset(&before, 0, sizeof(before));
    memset(&now, 0, sizeof(now));
    last_power[0] = last_power[1] = -1;
}

static void Survey(const uint8_t *ram)
{
    KdcCourseGeometry geometry;
    const KdcCourseGrid *grid = NULL;
    _Static_assert((int)KDC_HUD_MAP_CELLS >= (int)KDC_GRID_CELLS, "the map holds any grid");
    if (g_snes && g_snes->cart && KdcCourseGeometryPlayed(&geometry, ram, 0x20000, g_snes->cart->rom, g_snes->cart->romImageSize))
        grid = KdcCourseGridUpdate(&geometry, KdcReadWord(ram, MAP_ID));
    if (!grid) return; /* while the ball is in the cup, say: the map of this hole stays */
    if (map_w && map_revision == grid->revision) return;
    /* Only the part with ground, so that a small hole does not get lost in the frame. */
    int x0 = (int)grid->width, x1 = -1, y0 = (int)grid->height, y1 = -1;
    float low = 1e9f, high = -1e9f;
    for (int y = 0; y < (int)grid->height; ++y)
        for (int x = 0; x < (int)grid->width; ++x) {
            const float *cell = grid->cells[y * (int)grid->width + x];
            if (cell[6] <= 0) continue;
            low = fminf(low, cell[4]);
            high = fmaxf(high, cell[4]);
            x0 = x < x0 ? x : x0;
            x1 = x > x1 ? x : x1;
            y0 = y < y0 ? y : y0;
            y1 = y > y1 ? y : y1;
        }
    map_revision = grid->revision;
    map_w = x1 >= x0 ? x1 - x0 + 1 : 0;
    map_h = y1 >= y0 ? y1 - y0 + 1 : 0;
    map_x = x0;
    map_y = y0;
    const float range = fmaxf(4, high - low);
    for (int y = 0; y < map_h; ++y)
        for (int x = 0; x < map_w; ++x) {
            const float *cell = grid->cells[(y + y0) * (int)grid->width + x + x0];
            const int i = y * map_w + x;
            map_material[i] = cell[6] > 0 ? (uint8_t)cell[5] : 0xff;
            map_height[i] = cell[6] > 0 ? 0.35f + 0.65f * (cell[4] - low) / range : 0;
        }
}

bool KdcModernHudFrame(const Ppu *ppu, const uint8_t *ram)
{
    before = now;
    memset(&now, 0, sizeof(now));
    const KdcSettings *settings = KdcSettingsCurrent();
    if (settings->hud_style != KDC_HUD_MODERN || !KdcUseUsEnhancements()) return false;
    const bool course = KdcIsCourse(ppu) && !PPU_forcedBlank(ppu) && ppu->bgXsc[2] == 0x3c &&
                        (!KdcPracticeVisible() || KdcPracticeCurrentView()->active);
    const KdcNativePanel native = course ? KdcNativePanelOf(PpuRenderVram(ppu) + 0x3c00, ram) : KDC_NATIVE_WINDOW;
    KdcHudCapture(ram, course, native, PPU_brightness(ppu), &now);
    left = now.active && (now.leaving || (left && KdcReadWord(ram, STAR_GONE)));
    if (!now.active) return false;
    static int hole = -1;
    if (hole != now.course * 8 + now.hole) {
        hole = now.course * 8 + now.hole;
        map_w = map_h = 0;
    }
    if (settings->minimap) Survey(ram);
    /* A shot leaves: remember how hard it was. */
    const int p = now.turn;
    if (before.active && before.power_on && !now.panel && before.turn == p) last_power[p] = before.power / 63;
    if (before.active && (before.hole != now.hole || before.course != now.course)) last_power[0] = last_power[1] = -1;
    return true;
}

static void Name(int player, bool versus, char *out, size_t size)
{
    const unsigned who = KdcCharacterShown(g_ram, (unsigned)player);
    if (!versus) snprintf(out, size, "%s", KdcCharacterName(who));
    else if (player && KdcCpuDifficulty()) {
        static const char *const levels[] = {"", "easy", "medium", "hard"};
        snprintf(out, size, "CPU %s", levels[KdcCpuDifficulty() & 3]);
    } else if (who) snprintf(out, size, "P%d %s", player + 1, KdcCharacterName(who));
    else snprintf(out, size, "Player %d", player + 1);
}

static void Show(const KdcUi *ui)
{
    widgets = 0;
    const KdcSettings *settings = KdcSettingsCurrent();
    const bool shown = now.active && !hidden && settings->hud_style == KDC_HUD_MODERN && !KdcReplayBrowserOpen();
    const float passed = (float)(uint32_t)(ui->milliseconds - drawn_at) / 260;
    drawn_at = ui->milliseconds;
    shown_share = hidden ? 0 : fmaxf(0, fminf(1, shown_share + (left ? -passed : passed)));
    if (!shown || shown_share <= 0) return;
    static KdcHudSnapshot seen;
    KdcHudBetween(&before, &now, ui->alpha, &seen);
    seen.opacity *= shown_share;
    char name[2][32];
    KdcHudStyle style;
    memset(&style, 0, sizeof(style));
    style.numbers = settings->hud_numbers != 0;
    style.recording = KdcReplayIsRecording();
    style.scale = settings->hud_scale;
    if (g_snes && g_snes->cart) {
        style.rom = g_snes->cart->rom;
        style.rom_size = g_snes->cart->romImageSize;
    }
    for (int p = 0; p < 2; ++p) {
        Name(p, seen.versus, name[p], sizeof(name[p]));
        style.name[p] = name[p];
        style.color[p] = KdcCosmeticsAccent((unsigned)p);
        style.character[p] = (int)KdcCharacterShown(g_ram, (unsigned)p);
        style.last_power[p] = last_power[p];
    }
    if (settings->minimap && map_w) {
        for (int p = 0; p < 2; ++p) {
            seen.player[p].x -= (float)map_x;
            seen.player[p].y -= (float)map_y;
        }
        for (int i = 0; i < seen.foes; ++i) {
            seen.foe[i].x -= (float)map_x;
            seen.foe[i].y -= (float)map_y;
        }
        seen.cup_x -= (float)map_x;
        seen.cup_y -= (float)map_y;
        style.map_w = map_w;
        style.map_h = map_h;
        style.map_material = map_material;
        style.map_height = map_height;
        style.map_revision = map_revision;
    }
    KdcHudPaint(ui, &seen, &style);
    widgets = 2 + seen.versus + seen.panel + (style.map_w > 0);
}

/* For tests: a line per drawn frame, "frame widgets". */
static void Log(void)
{
    static FILE *log;
    static int asked;
    if (!asked) {
        asked = 1;
        const char *path = getenv("KDC_HUD_LOG");
        if (path && *path) log = fopen(path, "w");
    }
    if (log) fprintf(log, "%d %d\n", snes_frame_counter, widgets);
}

void KdcModernHudDraw(const KdcUi *ui)
{
    Show(ui);
    Log();
}

bool KdcModernHudActive(void) { return now.active; }

int KdcModernHudWidgets(void) { return widgets; }

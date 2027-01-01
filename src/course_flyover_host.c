/* The flyover in the running game: when it flies, and what ends it. docs/photo-and-flyover.md. */
#include "course_flyover.h"

#include "course_geometry.h"
#include "course_orbit.h"
#include "course_view.h"
#include "decomp_scene_memory.h"
#include "desktop/sdl_compat.h"
#include "flow_points.h"
#include "kdc_config.h"
#include "launcher_settings.h"
#include "modern_hud.h"
#include "netplay.h"
#include "practice.h"
#include "regional_scenes.h"
#include "replay.h"
#include "snes/ppu.h"
#include "snes/snes.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern Snes *g_snes;
extern uint8_t g_ram[0x20000];

enum { BLACK_FRAMES = 16, PATIENCE = 600 };

/* A hole is loaded, the screen fades in, and then it flies. */
static enum { RESTS, WAITS, FLIES } state;
static int waited, frame, skipped;     /* skipped: frames since a button, or -1 */
static uint32_t held_at_start, swallowed;
static bool mouse_waits;
static KdcFlyoverPath path;
static unsigned last_hole = ~0u;       /* a hole that is played again needs no second look */
static int hole_shown, course_shown;

static void Direct(KdcCourseCamera *view, int width, int height, double ahead)
{
    (void)width; (void)height;
    KdcFlyoverView(&path, frame + ahead, skipped < 0 ? -1 : fmax(0, skipped + ahead), view);
}

void KdcFlyoverCancel(void)
{
    if (state == FLIES) KdcOrbitDirect(NULL);
    state = RESTS;
}

void KdcFlyoverReset(void)
{
    KdcFlyoverCancel();
    last_hole = ~0u;
    held_at_start = swallowed = 0;
    mouse_waits = false;
}

bool KdcFlyoverRunning(void) { return state != RESTS; }

static bool Offered(const uint8_t *ram)
{
    /* Not in a demonstration or a lesson, and nobody else may be waiting. */
    const unsigned mode = KdcReadWord(ram, TWO_PLAYER);
    return KdcSettingsCurrent()->flyover && KdcUseUsEnhancements() && KdcOrbitEnabled() && mode < 2 &&
           !KdcReadWord(ram, DEMO_MODE) && !KdcReadWord(ram, LESSON) && !KdcNetplayGated() && !KdcReplayIsPlaying() &&
           (!KdcPracticeVisible() || KdcPracticeCurrentView()->active);
}

static void Loaded(struct CpuState *cpu, uint32_t pc)
{
    (void)cpu; (void)pc;
    const unsigned hole = KdcReadWord(g_ram, COURSE) << 8 | KdcReadWord(g_ram, HOLE);
    const bool again = hole == last_hole;
    KdcFlyoverCancel();
    last_hole = hole;
    if (again || !Offered(g_ram)) return;
    state = WAITS;
    waited = 0;
}

static void Left(struct CpuState *cpu, uint32_t pc)
{
    (void)cpu; (void)pc;
    KdcFlyoverCancel();
    last_hole = ~0u;
}

static void Finished(struct CpuState *cpu, uint32_t pc) { (void)cpu; (void)pc; KdcFlyoverCancel(); }

void KdcFlyoverInitialize(void)
{
    if (!KdcFlowOn(AT(KdcFlowHoleLoaded), Loaded) || !KdcFlowOn(AT(KdcFlowEnterTitle), Left) ||
        !KdcFlowOn(AT(KdcFlowCourseSelect), Left) || !KdcFlowOn(AT(KdcFlowHoleFinished), Finished)) {
        fputs("Unable to register the flyover\n", stderr);
        abort();
    }
}

static double Cells(unsigned fraction, unsigned cell)
{
    return (int16_t)KdcReadWord(g_ram, cell) + KdcReadWord(g_ram, fraction) / 65536.0;
}

/* Once the hole is to be seen. */
static bool Begin(void)
{
    const Ppu *ppu = g_snes ? g_snes->ppu : NULL;
    if (!ppu || !g_snes->cart || !KdcIsCourse(ppu) || PPU_forcedBlank(ppu) || PPU_brightness(ppu) != 15) return false;
    KdcCourseGeometry geometry;
    if (!KdcCourseGeometryPlayed(&geometry, g_ram, sizeof(g_ram), g_snes->cart->rom, g_snes->cart->romImageSize)) return false;
    static KdcHudSnapshot hole;
    KdcHudCapture(g_ram, true, KDC_NATIVE_STATUS, 15, &hole);
    if (!hole.active) return false;
    const unsigned player = KdcReadWord(g_ram, TURN_PLAYER) == 2 ? 2 : 0;
    double ball[3] = {Cells(PLAYER_X_FRACTION + player, PLAYER_X_CELL + player),
                      Cells(PLAYER_Y_FRACTION + player, PLAYER_Y_CELL + player), 0};
    double goal[3], farthest = -1;
    if (!KdcCourseGeometrySample(&geometry, ball[0], ball[1], &ball[2])) return false;
    memcpy(goal, ball, sizeof(goal));
    /* The cup opens where the last enemy was, which is for the player to decide. */
    for (int i = 0; i < hole.foes; ++i) {
        const double x = hole.foe[i].x, y = hole.foe[i].y, away = hypot(x - ball[0], y - ball[1]);
        double z;
        if (away <= farthest || hole.foe[i].star || !KdcCourseGeometrySample(&geometry, x, y, &z)) continue;
        farthest = away;
        goal[0] = x; goal[1] = y; goal[2] = z;
    }
    double z;
    if (hole.open_cup && KdcCourseGeometrySample(&geometry, hole.cup_x, hole.cup_y, &z)) {
        goal[0] = hole.cup_x; goal[1] = hole.cup_y; goal[2] = z;
    }
    path = KdcFlyoverPlan(goal, ball);
    course_shown = hole.course;
    hole_shown = hole.hole;
    return true;
}

bool KdcFlyoverInputs(uint32_t *inputs)
{
    const uint32_t held = *inputs & 0xffffff;
    const bool mouse = SDL_WasInit(SDL_INIT_VIDEO) && (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK) != 0;
    if (state == WAITS) {
        if (++waited > PATIENCE || !Offered(g_ram)) state = RESTS;
        else if (Begin()) {
            state = FLIES;
            frame = 0;
            skipped = -1;
            held_at_start = held;
            mouse_waits = mouse;
            KdcOrbitDirect(Direct);
        }
    } else if (state == FLIES) {
        ++frame;
        held_at_start &= held;
        if (!mouse) mouse_waits = false;
        if (skipped >= 0) ++skipped;
        else if ((held & ~held_at_start) || (mouse && !mouse_waits)) {
            skipped = 0;
            swallowed = held;
            mouse_waits = mouse;
        }
        if (KdcFlyoverOver(frame, skipped)) KdcFlyoverCancel();
    }
    swallowed &= held;
    *inputs &= ~swallowed;
    if (!mouse) mouse_waits = false;
    return state != RESTS || mouse_waits;
}

/* ---- Over the picture ---- */

typedef struct { float opacity; int course, hole; } Caption;

static void PaintCaption(KdcCanvas *c, KdcUiBox b, float unit, const void *context)
{
    const Caption *caption = context;
    const uint32_t ink = (uint32_t)(caption->opacity * 255) << 24;
    /* Readable over any course. */
    KdcCanvasShadow(c, b.x + b.w / 2 - 70 * unit, b.y + 24 * unit, 140 * unit, 40 * unit, 20 * unit, 34 * unit,
                    (uint32_t)(caption->opacity * 170) << 24);
    char text[32];
    snprintf(text, sizeof(text), "Course %d", caption->course);
    KdcUiLabel(c, (KdcUiBox){b.x, b.y, b.w, 26 * unit}, 20 * unit, KDC_UI_CENTER, ink | (KDC_UI_YELLOW & 0xffffff), text);
    snprintf(text, sizeof(text), "Hole %d", caption->hole);
    KdcUiLabel(c, (KdcUiBox){b.x, b.y + 26 * unit, b.w, 58 * unit}, 50 * unit, KDC_UI_CENTER, ink | (KDC_UI_INK & 0xffffff), text);
}

void KdcFlyoverDraw(const KdcUi *ui)
{
    if (state == RESTS) return;
    const double now = state == WAITS ? 0 : frame - 1 + ui->alpha;
    const double black = fmax(0, fmin(1, 1 - now / BLACK_FRAMES));
    if (black > 0) {
        const uint32_t ink = (uint32_t)(black * 255) << 24;
        KdcUiPanel(ui, ui->picture, 0, ink, ink, 0);
    }
    if (state != FLIES) return;
    Caption caption;
    memset(&caption, 0, sizeof(caption));
    double shown = fmin(1, fmin((now - 6) / 14, (KDC_FLYOVER_FRAMES - 8 - now) / 18));
    if (skipped >= 0) shown = fmin(shown, 1 - (skipped + ui->alpha) / 8);
    if (shown <= 0) return;
    caption.opacity = (float)shown;
    caption.course = course_shown;
    caption.hole = hole_shown;
    const float u = ui->unit;
    KdcUiAdd(ui, (KdcUiBox){ui->picture.x, ui->picture.y + ui->picture.h * 0.76f, ui->picture.w, 90 * u},
             PaintCaption, &caption, sizeof(caption));
}

/* What the modern HUD shows, read from work RAM. Nothing is written. docs/modern-hud.md. */
#include "modern_hud.h"

#include "ball_place.h"
#include "course_view.h"
#include "decomp_routines.h"
#include "decomp_scene_memory.h"
#include "decomp_shot_state.h"

#include <math.h>
#include <string.h>

enum {
    PLAYERS = 2, TASKS = 64, TASK_SHOT_PANEL = 0x10, TASK_RIDE_STAR = 0x80, POWER_FULL = 0x3f, SPIN_MIDDLE = 6,
    ROWS = 32, COLUMNS = 32, BAR_ROW = 21, BAR_ROWS = 6, STAR_ROW = 1, STAR_ROWS = 20,
    /* The status bar as decomp_status_numbers.c builds it, and its form for two players' events. */
    STATUS_BAR = 0xe2dc, EVENT_BAR = STATUS_BAR + 0x180,
    /* Numbers in the bar change in work RAM a frame before they change on the screen. A window of
     * the game covers far more. */
    OTHER_CELLS = 24, STRAY_CELLS = 4,
    SOLO_ENERGY = 4, VERSUS_ENERGY = 6,
};

static int Signed(const uint8_t *ram, unsigned address) { return (int16_t)KdcReadWord(ram, address); }

KdcNativePanel KdcNativePanelOf(const uint16_t *map, const uint8_t *ram)
{
    const bool versus = KdcReadWord(ram, TWO_PLAYER) == 1;
    int stray = 0, other = 0, bar = 0;
    for (int row = 0; row < 28; ++row) {
        for (int column = 0; column < COLUMNS; ++column) {
            const int i = row * COLUMNS + column;
            if (map[i] == KdcReadWord(ram, KDC_SCENERY_TILES + 2 * i)) continue;
            const bool star = versus && row >= STAR_ROW && row < STAR_ROW + STAR_ROWS &&
                              (column == 1 || column == 2 || column == 29 || column == 30);
            if (star) continue;
            if (row < BAR_ROW || row >= BAR_ROW + BAR_ROWS) { ++stray; continue; }
            const int cell = 2 * ((row - BAR_ROW) * COLUMNS + column);
            if (map[i] == KdcReadWord(ram, STATUS_BAR + cell) || map[i] == KdcReadWord(ram, EVENT_BAR + cell)) ++bar;
            else ++other;
        }
    }
    if (stray > STRAY_CELLS || other > OTHER_CELLS) return KDC_NATIVE_WINDOW;
    return bar ? KDC_NATIVE_STATUS : KDC_NATIVE_NONE;
}

static int Clamp(int v, int low, int high) { return v < low ? low : v > high ? high : v; }

void KdcHudCapture(const uint8_t *ram, bool course, KdcNativePanel native, int brightness, KdcHudSnapshot *out)
{
    memset(out, 0, sizeof(*out));
    const unsigned mode = KdcReadWord(ram, TWO_PLAYER);
    /* The demo, the lessons and the last battle keep their own screens. */
    if (!course || native == KDC_NATIVE_WINDOW || mode > 1 || KdcReadWord(ram, DEMO_MODE) ||
        KdcReadWord(ram, LESSON) || KdcReadWord(ram, FINAL_BATTLE) || brightness <= 0) return;
    const int hole = Signed(ram, HOLE), number = Signed(ram, COURSE);
    if (hole < 0 || hole > 7 || number < 0 || number > 63) return;
    out->active = true;
    out->opacity = (float)Clamp(brightness, 0, 15) / 15;
    out->versus = mode == 1;
    out->course = number % 8 + 1;
    out->hole = hole + 1;
    out->turn = KdcReadWord(ram, TURN_PLAYER) == 2;
    const int players = out->versus ? 2 : 1, winner = Signed(ram, HOLE_WINNER);
    for (int p = 0; p < players; ++p) {
        KdcHudPlayer *of = &out->player[p];
        const unsigned at = 2 * (unsigned)p;
        of->energy_max = out->versus ? VERSUS_ENERGY : SOLO_ENERGY;
        of->energy = Clamp(Signed(ram, PLAYER_ENERGY + at), 0, of->energy_max);
        of->lives = Clamp(Signed(ram, LIVES), 0, 99);
        of->stars = Clamp(Signed(ram, TOTAL_SCORE + at), 0, 999);
        of->hole_stars = Clamp(Signed(ram, PLAYER_STARS + at) + Signed(ram, GOAL_STARS + at), 0, 99);
        const unsigned ability = KdcReadWord(ram, PLAYER_ABILITY + at);
        of->ability = ability < ABILITY_COUNT_ALL ? ability : 0;
        of->won = winner >= 0 && winner == 2 * p;
        of->hurt = ability >= BURNT && ability <= ICED_IN && winner < 0;
        of->ability_spent = KdcReadWord(ram, PLAYER_ABILITY_SPENT + at) != 0;
        of->turn = out->turn == p;
        of->rolling = of->turn && KdcReadWord(ram, SHOT_STARTED) == 2 && !KdcReadWord(ram, PLAYER_STOPPED + at);
        /* As PortraitUfoCountdown: until the UFO touches something. */
        of->seconds = of->turn && KdcReadWord(ram, PLAYER_EFFECT + at) == UFO &&
                              KdcReadWord(ram, ABILITY_TIME) && !KdcReadWord(ram, UFO_CONTACT)
                          ? Clamp(Signed(ram, ABILITY_COUNT), 0, 600) / 60 : -1;
        double place[3];
        KdcBallPlace(ram, at, place);
        of->x = place[0];
        of->y = place[1];
        of->present = !of->won;
    }
    out->shot = Clamp(Signed(ram, SHOT_NUMBER), 1, 99);
    for (unsigned i = 0; i < 2 * TASKS; i += 2)
        out->leaving |= KdcReadWord(ram, TASK_TYPE + i) == TASK_RIDE_STAR && KdcReadWord(ram, CUP_SCENE_STEP) != 0;

    const unsigned task = KdcReadWord(ram, SPIN_TASK);
    out->panel = task < 2 * TASKS && !(task & 1) && KdcReadWord(ram, TASK_TYPE + task) == TASK_SHOT_PANEL;
    if (out->panel) {
        const int power = Signed(ram, POWER);
        out->power_max = (float)Clamp(Signed(ram, POWER_MAX), 1, POWER_FULL);
        out->power_on = KdcReadWord(ram, SHOT_STARTED) != 0 && power >= 0;
        out->power = (float)Clamp(power, 0, POWER_FULL);
        out->spin_side = (float)(Clamp(Signed(ram, SPIN_SIDE), 0, 12) - SPIN_MIDDLE) / SPIN_MIDDLE;
        out->spin_ahead = (float)(SPIN_MIDDLE - Clamp(Signed(ram, SPIN_AHEAD), 0, 12)) / SPIN_MIDDLE;
        out->spin_chosen = (float)(SPIN_MIDDLE - Clamp(Signed(ram, CHOSEN_SPIN_AHEAD), 0, 12)) / SPIN_MIDDLE;
    }

    for (unsigned i = 0; i < 2 * KDC_HUD_FOES; i += 2) {
        const unsigned object = KdcReadWord(ram, FOE_OBJECTS + i);
        if (object >= 64 || (object & 1)) continue;
        const unsigned its = KdcReadWord(ram, OBJECT_TASK + object);
        if (its >= 2 * TASKS || (its & 1) || Signed(ram, TASK_TYPE + its) < 0) continue;
        KdcHudFoe *foe = &out->foe[out->foes++];
        foe->x = (float)KdcReadWord(ram, OBJECT_X + object) + 0.5f;
        foe->y = (float)KdcReadWord(ram, OBJECT_Y + object) + 0.5f;
        const unsigned update = KdcReadWord(ram, TASK_CALLBACK_PC + its);
        foe->star = update == (uint16_t)AT(FoeStarUpdate) || update == (uint16_t)AT(FoeStarHeldUpdate);
    }
    for (unsigned i = 0; i < 64; i += 2) {
        const unsigned kind = KdcReadWord(ram, OBJECT_KIND + i);
        if (kind == 0xffff) break;
        if (kind != 8) continue;            /* the cup is among the objects once it is open */
        out->open_cup = true;
        out->cup_x = (float)KdcReadWord(ram, OBJECT_X + i) + 0.5f;
        out->cup_y = (float)KdcReadWord(ram, OBJECT_Y + i) + 0.5f;
    }
}

static float Mix(float a, float b, double t) { return (float)(a + (b - a) * t); }

void KdcHudBetween(const KdcHudSnapshot *from, const KdcHudSnapshot *to, double alpha, KdcHudSnapshot *out)
{
    *out = *to;
    if (!(alpha >= 0 && alpha < 1) || !from->active || !to->active || from->hole != to->hole ||
        from->course != to->course) return;
    out->opacity = Mix(from->opacity, to->opacity, alpha);
    if (from->panel && to->panel) {
        if (from->power_on && to->power_on) out->power = Mix(from->power, to->power, alpha);
        out->spin_side = Mix(from->spin_side, to->spin_side, alpha);
        out->spin_ahead = Mix(from->spin_ahead, to->spin_ahead, alpha);
        out->spin_chosen = Mix(from->spin_chosen, to->spin_chosen, alpha);
    }
    for (int p = 0; p < PLAYERS; ++p) {
        /* A ball that was put somewhere else does not travel there. */
        if (hypotf(from->player[p].x - to->player[p].x, from->player[p].y - to->player[p].y) > 1) continue;
        out->player[p].x = Mix(from->player[p].x, to->player[p].x, alpha);
        out->player[p].y = Mix(from->player[p].y, to->player[p].y, alpha);
    }
}

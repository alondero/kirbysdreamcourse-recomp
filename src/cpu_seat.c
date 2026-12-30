/* Player two's hands: see cpu_seat.h and docs/cpu-opponent.md. */
#include "cpu_seat.h"
#include "cpu_opponent.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"
#include "snes_overlay_draw.h"
#include <math.h>
#include <stdlib.h>

#define SETTLE_FRAMES 24u
#define PRESS_GAP 12u                /* always release B between attempts */

enum {
    /* Direct page. */
    LAG = 0x4b,                      /* nonzero while the game computes a frame */
    PAD_HELD = 0x67,                 /* of the player on turn */

    /* Kinds of objects and types of tasks. */
    KIND_CUP = 8, KIND_FOE = 0x40, KIND_FOE_END = 0x58, TASK_FOE = 0x49,
};

const uint32_t kdc_cpu_seat_sites[KDC_CPU_SEAT_SITES] = {
    AT(KdcFlowAimFrame), AT(KdcFlowSpinFrame), AT(KdcFlowSpinButtons),
    AT(KdcFlowPowerFrame), AT(KdcFlowShotCommitted)};

bool KdcCpuOwnTurn(const uint8_t *r)
{
    return KdcCpuWord(r, TWO_PLAYER) == 1 && KdcCpuWord(r, TURN_PLAYER) == 2 &&
           !KdcCpuWord(r, FINAL_BATTLE);
}

/* Registry identity survives the last enemy's conversion into a cup; its
 * task need not remain a collectible task. Only enemies need task/owner checks. */
void KdcCpuCollectTargets(const uint8_t *r, KdcCpuTargets *t)
{
    t->count = 0;
    t->open = false;
    for (unsigned i = 0; i < 64 && t->count < KDC_CPU_TARGETS; i += 2) {
        unsigned entity = KdcCpuWord(r, OBJECT_KIND + i);
        if (entity == 0xffff) break;
        if (entity != KIND_CUP && (entity < KIND_FOE || entity >= KIND_FOE_END)) continue;
        unsigned slot = KdcCpuWord(r, OBJECT_TASK + i);
        if (entity != KIND_CUP && (slot >= 128 || (slot & 1) ||
                                   KdcCpuWord(r, TASK_TYPE + slot) != TASK_FOE)) continue;
        if (entity != KIND_CUP && KdcCpuWord(r, TASK_WORD_A + slot) == 1) continue;
        t->cup[t->count] = entity == KIND_CUP;
        t->open |= entity == KIND_CUP;
        unsigned ability = entity == KIND_CUP ? 0 : KdcCpuWord(r, TASK_ENEMY + slot);
        t->gives_ability[t->count] = entity != KIND_CUP && KdcCpuWord(r, TASK_WORD_A + slot) == 2 &&
                                     ability >= 1 && ability <= 11;
        t->at[t->count++] = (KdcCpuPoint){KdcCpuWord(r, OBJECT_X + i) + 0.5,
            KdcCpuWord(r, OBJECT_Y + i) + 0.5,
            KdcCpuFixed(r, OBJECT_Z_FRACTION + i, OBJECT_Z_LEVEL + i)};
    }
}

/* Live feedback uses the game's current position and velocity. The guest owns activation,
 * consumption, collisions and steering. */
unsigned KdcCpuRulesPad(unsigned difficulty, unsigned flight_frame, const uint8_t *r)
{
    const unsigned ability = KdcCpuWord(r, ABILITY), active = KdcCpuWord(r, ACTIVE_EFFECT);
    KdcCpuTargets targets;
    KdcCpuCollectTargets(r, &targets); /* A hit can open the cup or change ownership mid-shot. */
    double x = KdcCpuFixed(r, X_FRACTION, X_CELL), y = KdcCpuFixed(r, Y_FRACTION, Y_CELL);
    double z = KdcCpuFixed(r, Z_FRACTION, Z_LEVEL);
    double vx = (int16_t)KdcCpuWord(r, VELOCITY_X) / 65536.0;
    double vy = (int16_t)KdcCpuWord(r, VELOCITY_Y) / 65536.0;
    double speed = hypot(vx, vy), nearest = 1e20;
    unsigned target = KDC_CPU_TARGETS;
    for (unsigned t = 0; t < targets.count; ++t) {
        if (targets.open && !targets.cup[t]) continue;
        double d = hypot(targets.at[t].x - x, targets.at[t].y - y);
        if (d < nearest) { nearest = d; target = t; }
    }
    if (target == KDC_CPU_TARGETS) return 0;
    double dx = targets.at[target].x - x, dy = targets.at[target].y - y;
    double forward = speed > 0.0001 ? (dx * vx + dy * vy) / speed : 0;
    double side = speed > 0.0001 ? (vx * dy - vy * dx) / speed : 0;
    bool aligned = forward > 0 && fabs(side) < (difficulty == KDC_CPU_HARD ? 0.25 : 0.45);
    bool airborne = KdcCpuWord(r, AIRBORNE) != 0;
    if (active) {
        /* Wheel and parasol accept Left/Right. Hard reacts every frame;
         * Medium corrects more slowly and tolerates a wider miss. */
        if ((active == 6 || active == 2) &&
            (difficulty == KDC_CPU_HARD || flight_frame % 4 == 0) &&
            fabs(side) > (difficulty == KDC_CPU_HARD ? 0.12 : 0.4))
            return side > 0 ? SNES_PAD_LEFT : SNES_PAD_RIGHT;
        /* UFO's second B ends flight. Drop over the objective instead of
         * flying until its timer expires. */
        return active == 10 && nearest < 0.3 ? SNES_PAD_B : 0;
    }
    if (KdcCpuWord(r, ABILITY_SPENT) & 0x8000) return 0;
    bool activate = false;
    double stopping = speed * speed / (2 * KDC_CPU_DECEL);
    switch (ability) {
    case 1: /* Stone: drop vertically over the objective. */
        activate = airborne && nearest < 0.2 && z > targets.at[target].z;
        break;
    case 4: /* Needle: stop a ground shot before it runs past. */
        activate = !airborne && nearest < 0.25 && stopping > nearest + 0.2;
        break;
    case 2: /* Parasol: brake a descending overshoot, then steer the glide. */
        activate = airborne && (int16_t)KdcCpuWord(r, VELOCITY_Z) < 0 && aligned &&
                   forward < stopping && forward > 0.4;
        break;
    case 3: case 6: /* Fireball / Wheel: extend a short roll toward the target. */
        activate = !airborne && aligned && forward > 1.5 && forward > stopping + 0.75;
        break;
    case 5: case 8: /* Tornado / Hi-Jump: reach a higher target or extend a roll. */
        activate = !airborne && aligned && forward > 1 &&
                   (targets.at[target].z > z + 0.25 ||
                    (difficulty == KDC_CPU_HARD && forward > stopping + 1));
        break;
    case 7: case 9: /* Spark / Freeze: affect nearby collectibles, not the cup. */
        activate = !targets.cup[target] && nearest < 0.9 && fabs(z - targets.at[target].z) < 0.5;
        break;
    case 10: /* UFO: extend a shot that would otherwise stop short. */
        activate = aligned && forward > 1.5 && forward > stopping + 0.75;
        break;
    }
    return activate ? SNES_PAD_B : 0;
}

bool KdcCpuAbilityUsable(const uint8_t *r)
{
    const unsigned ability = KdcCpuWord(r, ABILITY);
    return !KdcCpuWord(r, SINKING) && !KdcCpuWord(r, IN_WATER) && ability && ability <= 10 &&
           (KdcCpuWord(r, ACTIVE_EFFECT) || !(KdcCpuWord(r, FELL_OUT) & 1));
}

unsigned KdcCpuSeatPad(KdcCpuSeat *s, const uint8_t *r)
{
    if (s->phase != KDC_SEAT_FLIGHT || !KdcCpuOwnTurn(r) || KdcCpuWord(r, LIVE_PLAYER) != 2)
        return s->flight_pad = 0;
    /* LAG: the game is late with its last frame. Heavy moments inside a shot drop several;
     * off-screen nothing is ever late. So count the game's frames, not the host's. */
    if (r[LAG]) return s->flight_pad;
    ++s->flight_frames;
    s->flight_pad = 0;
    if (s->cooldown) { --s->cooldown; return 0; }
    if (s->press == KDC_PRESS_NEVER || !KdcCpuAbilityUsable(r)) return 0;
    unsigned pad = 0;
    if (s->press == KDC_PRESS_AT && !KdcCpuWord(r, ACTIVE_EFFECT)) {
        if (s->flight_frames == s->press_frame && !(KdcCpuWord(r, ABILITY_SPENT) & 0x8000))
            pad = SNES_PAD_B;
    } else if (s->difficulty != KDC_CPU_EASY) {
        pad = KdcCpuRulesPad(s->difficulty, s->flight_frames, r);
    }
    if (pad == SNES_PAD_B) s->cooldown = PRESS_GAP;
    return s->flight_pad = pad;
}

/* Turn the aim with the held and tapped Left/Right a person uses: one degree,
 * a pause, then a steady sweep while held, with taps to finish. */
static void Aim(KdcCpuSeat *s, uint8_t *r)
{
    if (!s->applied) {
        KdcCpuPut(r, LOFT, s->shot.loft);
        KdcCpuPut(r, CHOSEN_SPIN_SIDE, s->shot.spin_x);
        KdcCpuPut(r, CHOSEN_SPIN_AHEAD, s->shot.spin_y);
        KdcCpuPut(r, PREVIEW_KIND, s->shot.loft ? 2 : 0);
        KdcCpuPut(r, SHOT_ROLLS, s->shot.loft ? 0 : 1);
        KdcCpuPut(r, PREVIEW_STALE, 1); /* Redraw the guide for the chosen shot type. */
        s->applied = true;
    }
    int diff = ((int)s->shot.angle - (int)(KdcCpuWord(r, AIM_ANGLE) % 360) + 540) % 360 - 180;
    unsigned pad = 0;
    if (diff) {
        unsigned toward = diff > 0 ? 0x0200 : 0x0100; /* Left raises the angle. */
        unsigned distance = (unsigned)abs(diff);
        if (distance >= 4 || (s->last_pad == toward && distance >= 3)) pad = toward;
        else pad = (s->tap++ & 1) ? 0 : toward;
    } else {
        s->phase = KDC_SEAT_SETTLE;
        s->settle = 0;
    }
    s->last_pad = pad;
    KdcCpuPut(r, PAD_HELD, pad);
    KdcCpuPut(r, PAD_PRESSED, 0);
}

void KdcCpuSeatObserve(KdcCpuSeat *s, uint8_t *r, uint32_t pc)
{
    switch (pc & 0x7fffff) {
    case KDC_SITE(KdcFlowAimFrame):
        if (s->phase == KDC_SEAT_THINK) {
            if (++s->thought > s->think_frames && s->planned) {
                s->phase = KDC_SEAT_AIM;
                s->applied = false;
                s->tap = s->last_pad = 0;
            } else {
                KdcCpuPut(r, PAD_HELD, 0);
                KdcCpuPut(r, PAD_PRESSED, 0);
            }
        }
        if (s->phase == KDC_SEAT_AIM) {
            Aim(s, r);
        } else if (s->phase == KDC_SEAT_SETTLE) {
            KdcCpuPut(r, PAD_HELD, 0);
            KdcCpuPut(r, PAD_PRESSED, ++s->settle > SETTLE_FRAMES ? 0x80 : 0);
            if (s->settle > SETTLE_FRAMES) s->phase = KDC_SEAT_SPIN;
        }
        break;
    case KDC_SITE(KdcFlowSpinFrame): { /* Spin selection: the same controls a person uses. */
        if (s->phase != KDC_SEAT_SPIN) break;
        const unsigned x = KdcCpuWord(r, SPIN_SIDE);
        KdcCpuPut(r, PAD_HELD, x < s->shot.spin_x ? 0x100 : x > s->shot.spin_x ? 0x200 : 0);
        KdcCpuPut(r, PAD_PRESSED, 0);
        break;
    }
    case KDC_SITE(KdcFlowSpinButtons): {
        if (s->phase != KDC_SEAT_SPIN) break;
        int y = (int)s->shot.spin_y + s->spin_slip;
        if (y < 0) y = 0;
        if (y > 12) y = 12;
        if (KdcCpuWord(r, SPIN_SIDE) == s->shot.spin_x &&
            KdcCpuWord(r, SPIN_AHEAD) == (unsigned)y) {
            KdcCpuPut(r, PAD_PRESSED, 0x80);
            s->phase = KDC_SEAT_POWER;
        }
        break;
    }
    case KDC_SITE(KdcFlowPowerFrame): {
        if (s->phase != KDC_SEAT_POWER) break;
        const int cap = (int)KdcCpuWord(r, POWER_MAX);
        int target = (int)s->shot.power + s->power_slip;
        if (cap && target > cap) target = cap;
        if (target < 1) target = 1;
        KdcCpuPut(r, PAD_PRESSED, KdcCpuWord(r, POWER) >= (unsigned)target ? 0x80 : 0);
        break;
    }
    case KDC_SITE(KdcFlowShotCommitted):
        s->phase = KDC_SEAT_FLIGHT;
        s->flight_frames = s->cooldown = s->flight_pad = 0;
        break;
    }
}

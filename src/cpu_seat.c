/* Player two's hands: see cpu_seat.h and docs/cpu-opponent.md. */
#include "cpu_seat.h"
#include "cpu_opponent.h"
#include "snes_overlay_draw.h"
#include <math.h>
#include <stdlib.h>

#define SETTLE_FRAMES 24u
#define PRESS_GAP 12u                /* always release B between attempts */

const uint32_t kdc_cpu_seat_sites[KDC_CPU_SEAT_SITES] = {
    0x81a680, 0x81bfa9, 0x81bfb5, 0x81c005, 0x81c04c};

bool KdcCpuOwnTurn(const uint8_t *r)
{ return KdcCpuWord(r, 0x17ff) == 1 && KdcCpuWord(r, 0x1803) == 2 && !KdcCpuWord(r, 0xed07); }

/* Registry identity survives the last enemy's conversion into a cup; its
 * task need not remain a collectible task. Only enemies need task/owner checks. */
void KdcCpuCollectTargets(const uint8_t *r, KdcCpuTargets *t)
{
    t->count = 0;
    t->open = false;
    for (unsigned i = 0; i < 64 && t->count < KDC_CPU_TARGETS; i += 2) {
        unsigned entity = KdcCpuWord(r, 0xb4b8 + i);
        if (entity == 0xffff) break;
        if (entity != 8 && (entity < 0x40 || entity >= 0x58)) continue;
        unsigned slot = KdcCpuWord(r, 0xb4f8 + i);
        if (entity != 8 && (slot >= 128 || (slot & 1) || KdcCpuWord(r, 0x4e1c + slot) != 0x49)) continue;
        if (entity != 8 && KdcCpuWord(r, 0x539c + slot) == 1) continue;
        t->cup[t->count] = entity == 8;
        t->open |= entity == 8;
        unsigned ability = entity == 8 ? 0 : KdcCpuWord(r, 0x531c + slot);
        t->gives_ability[t->count] = entity != 8 && KdcCpuWord(r, 0x539c + slot) == 2 &&
                                     ability >= 1 && ability <= 11;
        t->at[t->count++] = (KdcCpuPoint){KdcCpuWord(r, 0xb538 + i) + 0.5,
            KdcCpuWord(r, 0xb578 + i) + 0.5, KdcCpuFixed(r, 0xb5b8 + i, 0xb5f8 + i)};
    }
}

/* Live feedback uses the game's current position and velocity. The guest owns activation,
 * consumption, collisions and steering. */
unsigned KdcCpuRulesPad(unsigned difficulty, unsigned flight_frame, const uint8_t *r)
{
    const unsigned ability = KdcCpuWord(r, 0xd9c4), active = KdcCpuWord(r, 0xd9c8);
    KdcCpuTargets targets;
    KdcCpuCollectTargets(r, &targets); /* A hit can open the cup or change ownership mid-shot. */
    double x = KdcCpuFixed(r, 0xd9f0, 0xd9f2), y = KdcCpuFixed(r, 0xd9f4, 0xd9f6);
    double z = KdcCpuFixed(r, 0xd9f8, 0xd9fa);
    double vx = (int16_t)KdcCpuWord(r, 0xd9d4) / 65536.0;
    double vy = (int16_t)KdcCpuWord(r, 0xd9d6) / 65536.0;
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
    bool airborne = KdcCpuWord(r, 0xd9ec) != 0;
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
    if (KdcCpuWord(r, 0xd9ca) & 0x8000) return 0;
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
        activate = airborne && (int16_t)KdcCpuWord(r, 0xd9d8) < 0 && aligned &&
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
    const unsigned ability = KdcCpuWord(r, 0xd9c4);
    return !KdcCpuWord(r, 0xda4a) && !KdcCpuWord(r, 0xd9ee) && ability && ability <= 10 &&
           (KdcCpuWord(r, 0xd9c8) || !(KdcCpuWord(r, 0xd9d2) & 1));
}

unsigned KdcCpuSeatPad(KdcCpuSeat *s, const uint8_t *r)
{
    if (s->phase != KDC_SEAT_FLIGHT || !KdcCpuOwnTurn(r) || KdcCpuWord(r, 0x180b) != 2)
        return s->flight_pad = 0;
    /* $4B: the game is late with its last frame. Heavy moments inside a shot drop several;
     * off-screen nothing is ever late. So count the game's frames, not the host's. */
    if (r[0x4b]) return s->flight_pad;
    ++s->flight_frames;
    s->flight_pad = 0;
    if (s->cooldown) { --s->cooldown; return 0; }
    if (s->press == KDC_PRESS_NEVER || !KdcCpuAbilityUsable(r)) return 0;
    unsigned pad = 0;
    if (s->press == KDC_PRESS_AT && !KdcCpuWord(r, 0xd9c8)) {
        if (s->flight_frames == s->press_frame && !(KdcCpuWord(r, 0xd9ca) & 0x8000)) pad = SNES_PAD_B;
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
        KdcCpuPut(r, 0xd9b6, s->shot.loft);
        KdcCpuPut(r, 0xd9b8, s->shot.spin_x);
        KdcCpuPut(r, 0xd9ba, s->shot.spin_y);
        KdcCpuPut(r, 0x6ad6, s->shot.loft ? 2 : 0);
        KdcCpuPut(r, 0x6ad8, s->shot.loft ? 0 : 1);
        KdcCpuPut(r, 0x6ae0, 1); /* Redraw the guide for the chosen shot type. */
        s->applied = true;
    }
    int diff = ((int)s->shot.angle - (int)(KdcCpuWord(r, 0xd9b4) % 360) + 540) % 360 - 180;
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
    KdcCpuPut(r, 0x67, pad);
    KdcCpuPut(r, 0x6b, 0);
}

void KdcCpuSeatObserve(KdcCpuSeat *s, uint8_t *r, uint32_t pc)
{
    switch (pc & 0x7fffff) {
    case 0x01a680:
        if (s->phase == KDC_SEAT_THINK) {
            if (++s->thought > s->think_frames && s->planned) {
                s->phase = KDC_SEAT_AIM;
                s->applied = false;
                s->tap = s->last_pad = 0;
            } else {
                KdcCpuPut(r, 0x67, 0);
                KdcCpuPut(r, 0x6b, 0);
            }
        }
        if (s->phase == KDC_SEAT_AIM) {
            Aim(s, r);
        } else if (s->phase == KDC_SEAT_SETTLE) {
            KdcCpuPut(r, 0x67, 0);
            KdcCpuPut(r, 0x6b, ++s->settle > SETTLE_FRAMES ? 0x80 : 0);
            if (s->settle > SETTLE_FRAMES) s->phase = KDC_SEAT_SPIN;
        }
        break;
    case 0x01bfa9: { /* Spin selection: the same controls a person uses. */
        if (s->phase != KDC_SEAT_SPIN) break;
        const unsigned x = KdcCpuWord(r, 0x6b50);
        KdcCpuPut(r, 0x67, x < s->shot.spin_x ? 0x100 : x > s->shot.spin_x ? 0x200 : 0);
        KdcCpuPut(r, 0x6b, 0);
        break;
    }
    case 0x01bfb5: {
        if (s->phase != KDC_SEAT_SPIN) break;
        int y = (int)s->shot.spin_y + s->spin_slip;
        if (y < 0) y = 0;
        if (y > 12) y = 12;
        if (KdcCpuWord(r, 0x6b50) == s->shot.spin_x && KdcCpuWord(r, 0x6b52) == (unsigned)y) {
            KdcCpuPut(r, 0x6b, 0x80);
            s->phase = KDC_SEAT_POWER;
        }
        break;
    }
    case 0x01c005: {
        if (s->phase != KDC_SEAT_POWER) break;
        const int cap = (int)KdcCpuWord(r, 0x6b3c);
        int target = (int)s->shot.power + s->power_slip;
        if (cap && target > cap) target = cap;
        if (target < 1) target = 1;
        KdcCpuPut(r, 0x6b, KdcCpuWord(r, 0x6b3a) >= (unsigned)target ? 0x80 : 0);
        break;
    }
    case 0x01c04c:
        s->phase = KDC_SEAT_FLIGHT;
        s->flight_frames = s->cooldown = s->flight_pad = 0;
        break;
    }
}

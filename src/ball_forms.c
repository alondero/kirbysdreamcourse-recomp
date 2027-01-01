/* The forms of a ball. See ball_forms.h. */
#include "ball_forms.h"
#include "character_archetypes.h"
#include "decomp_ability_names.h"

#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846

/* ---- Which form ---------------------------------------------------------------------- */

static KdcBallForm OfAbility(unsigned ability)
{
    switch (ability) {
    case STONE: return KDC_FORM_STONE;
    case PARASOL: return KDC_FORM_PARASOL;
    case FIREBALL: return KDC_FORM_FIRE;
    case NEEDLE: return KDC_FORM_NEEDLE;
    case TORNADO: return KDC_FORM_TORNADO;
    case WHEEL: return KDC_FORM_WHEEL;
    case HI_JUMP: return KDC_FORM_JUMP;
    case FREEZE: return KDC_FORM_FREEZE;
    case UFO: return KDC_FORM_UFO;
    case SPARK: return KDC_FORM_SPARK;
    default: return KDC_FORM_PLAIN;
    }
}

KdcBallForm KdcBallFormOf(const KdcBallLook *look, unsigned pose, unsigned ability, bool tired,
                          KdcBallForm before, unsigned frames)
{
    enum { DARK_FRAMES = 13 };          /* a black ball behind a star, before the form shows */
    switch (pose) {
    case POSE_TIRED: return KDC_FORM_TIRED;
    case POSE_ROLLS_UP: return KDC_FORM_LEAPS;
    case POSE_UNROLLS: return KDC_FORM_UNROLLS;
    case POSE_STONE: return KDC_FORM_STONE;
    case POSE_FIREBALL: return KDC_FORM_FIRE;
    case POSE_NEEDLE: return KDC_FORM_NEEDLE;
    case POSE_HI_JUMP: return KDC_FORM_JUMP;
    case POSE_WHEEL: case POSE_WHEEL_AIR: return KDC_FORM_WHEEL;
    case POSE_WHEEL_CRASH: return KDC_FORM_WHEEL_CRASH;
    case POSE_PARASOL: case POSE_PARASOL + 1: case POSE_PARASOL + 2: return KDC_FORM_PARASOL;
    case POSE_TORNADO: case POSE_TORNADO + 1: case POSE_TORNADO + 2: case POSE_TORNADO_ENDS: return KDC_FORM_TORNADO;
    case POSE_FREEZE: return KDC_FORM_FREEZE;
    case POSE_UFO: case POSE_UFO_LEAVES: case POSE_UFO_CRASH: return KDC_FORM_UFO;
    case POSE_HI_JUMP_FALLS: return KDC_FORM_JUMP_FALLS;
    case POSE_BLOWN: case POSE_BLOWN_DOWN: case POSE_WHIRLED: case POSE_KNOCKED:
        return KDC_FORM_TUMBLES;
    case POSE_FROZEN: case POSE_THAWING: case POSE_ICED_IN: return KDC_FORM_ICE;
    case POSE_RUN_OVER: case POSE_FLATTENED: case POSE_FLAT_LAND: return KDC_FORM_FLAT;
    default: break;
    }
    /* He gathers his strength for a high jump from the first frame. */
    if (pose == POSE_ACTIVATING && ability == HI_JUMP) return KDC_FORM_GATHERS;
    if (pose == POSE_ACTIVATING)
        return before == KDC_FORM_PLAIN && frames < DARK_FRAMES ? KDC_FORM_PLAIN : OfAbility(ability);
    /* A spark is his own picture in other colours. */
    if (before == KDC_FORM_SPARK && pose == POSE_READY) return before;
    /* His own picture. */
    if (look->pose != KDC_POSE_OTHER) return tired && look->pose == KDC_POSE_STANDS ? KDC_FORM_TIRED : KDC_FORM_PLAIN;
    /* A stone or a hedgehog that lies where it stopped. */
    return before == KDC_FORM_TIRED || before == KDC_FORM_TUMBLES || before >= KDC_FORM_LEAPS ? KDC_FORM_PLAIN : before;
}

bool KdcBallFormUpright(KdcBallForm form) { return form != KDC_FORM_PLAIN && form != KDC_FORM_RISES; }
bool KdcBallFormHasParts(KdcBallForm form)
{
    return form == KDC_FORM_PARASOL || form == KDC_FORM_UFO || form == KDC_FORM_TORNADO ||
           form == KDC_FORM_LEAPS || form == KDC_FORM_UNROLLS;      /* his arms and feet */
}
bool KdcBallStands(KdcBallForm form)
{
    return form == KDC_FORM_PLAIN || form >= KDC_FORM_LEAPS || form == KDC_FORM_PARASOL || form == KDC_FORM_JUMP || form == KDC_FORM_TIRED ||
           form == KDC_FORM_SPARK || form == KDC_FORM_ICE;
}

/* ---- Colours ------------------------------------------------------------------------- */

static uint32_t Mix(uint32_t a, uint32_t b, double share)
{
    uint32_t out = 0;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        const double from = a >> shift & 255, to = b >> shift & 255;
        out |= (uint32_t)lrint(from + (to - from) * share) << shift;
    }
    return out;
}

static unsigned Light(uint32_t color) { return ((color >> 16 & 255) * 3 + (color >> 8 & 255) * 6 + (color & 255)) / 10; }

/* ---- Putting parts together ---------------------------------------------------------- */

enum { ROLE_HEAD = 1, ROLE_FOOT, ROLE_ARM = 4, ROLE_WORN = 6 };       /* feet and arms: the left one is next */

typedef struct Build {
    KdcBallPart *out;
    unsigned count;
    uint32_t body[KDC_PROP_COLORS], feet[KDC_PROP_COLORS];
    bool dark;                      /* the palette is black: only an outline shows */
} Build;

static uint32_t Paint(const Build *b, uint32_t color) { return b->dark ? 0x060408 : color; }

static KdcBallPart *Part(Build *b, KdcShape shape, double x, double y, double z, double sx, double sy, double sz)
{
    static KdcBallPart spare;
    KdcBallPart *p = b->count < KDC_BALL_PARTS ? &b->out[b->count++] : &spare;
    *p = (KdcBallPart){.shape = shape, .place = {x, y, z}, .axes = {sx, 0, 0, 0, sy, 0, 0, 0, sz}, .opacity = 1, .gloss = 0.5f};
    memcpy(p->colors, b->body, sizeof(p->colors));
    return p;
}

/* Turns a part about its own place: axis 0, 1 or 2. */
static void Lean(KdcBallPart *p, unsigned axis, double angle)
{
    const unsigned u = (axis + 1) % 3, v = (axis + 2) % 3;
    const double c = cos(angle), s = sin(angle);
    for (unsigned k = 0; k < 3; ++k) {
        const double a = p->axes[u * 3 + k], b = p->axes[v * 3 + k];
        p->axes[u * 3 + k] = c * a - s * b;
        p->axes[v * 3 + k] = s * a + c * b;
    }
}

/* The same about the middle of the ball. */
static void Swing(KdcBallPart *p, unsigned axis, double angle)
{
    const unsigned u = (axis + 1) % 3, v = (axis + 2) % 3;
    const double c = cos(angle), s = sin(angle), a = p->place[u], b = p->place[v];
    p->place[u] = c * a - s * b;
    p->place[v] = s * a + c * b;
    Lean(p, axis, angle);
}

static void Flat(KdcBallPart *p, const Build *b, uint32_t first, uint32_t second, uint32_t third)
{
    p->colors[0] = Paint(b, first);
    p->colors[1] = Paint(b, second);
    p->colors[2] = Paint(b, third);
}

static KdcBallPart *Skin(Build *b, double x, double y, double z, double sx, double sy, double sz, bool foot)
{
    KdcBallPart *p = Part(b, KDC_SHAPE_SPHERE, x, y, z, sx, sy, sz);
    if (foot) memcpy(p->colors, b->feet, sizeof(p->colors));
    p->round = p->ramp = true;
    p->gloss = 0.55f;
    return p;
}

/* The round body with its face. */
static KdcBallPart *Head(Build *b, bool asleep)
{
    KdcBallPart *p = Skin(b, 0, 0, 0, 1, 1, 1, false);
    p->face = !b->dark;
    p->asleep = asleep;
    p->gloss = 0.8f;
    p->role = ROLE_HEAD;
    return p;
}

/* Feet stand under the ball, or lie close to it and roll along. Arms go in altogether; `reach`
 * lifts them, from -1 hanging down to 1 straight up. */
static void Limbs(Build *b, double legs, double wave, double reach, double kick)
{
    for (int side = -1; side <= 1; side += 2) {
        Skin(b, side * (0.44 + 0.06 * legs), 0.30 + 0.06 * legs + kick * side, -0.72 - 0.20 * legs,
             0.25 + 0.10 * legs, 0.34 + 0.18 * legs, 0.22 + 0.05 * legs, true)->role = (uint8_t)(ROLE_FOOT + (side < 0));
        if (legs < 0.05) continue;
        const double up = 0.95 * reach * legs;
        KdcBallPart *arm = Skin(b, side * ((0.60 + 0.36 * legs) * cos(up) + 0.16 * fmax(0, up)), 0.16, -0.10 + (up > 0 ? 1.16 : 0.98) * sin(up) + wave * side, 0.30, 0.25, 0.23, false);
        Lean(arm, 1, -side * up);
        arm->role = (uint8_t)(ROLE_ARM + (side < 0));
    }
}

/* ---- What each character wears ------------------------------------------------------- */

static void Wear(Build *b, unsigned character, double legs, unsigned frames, double lean)
{
    const unsigned first = b->count;
    /* Out in full when he stands; close to the head when he rolls. */
    const double out = 0.42 + 0.58 * legs, sway = 0.10 * legs * sin(frames * 0.09);
    if (character == KDC_CHARACTER_KIPPY) {
        for (int side = -1; side <= 1; side += 2) {
            KdcBallPart *spring = Part(b, KDC_SHAPE_SPRING, 0, 0, 0.90, 0.20, 0.20, 0.72 * out);
            Flat(spring, b, 0xd9dfea, 0xd9dfea, 0x8a94ac);
            spring->gloss = 1;
            KdcBallPart *tip = Part(b, KDC_SHAPE_SPHERE, 0, 0, 0.90 + 0.80 * out, 0.21, 0.21, 0.21);
            Flat(tip, b, 0xffd84c, 0xf2a531, 0xb86a18);
            tip->round = tip->ramp = true;
            tip->gloss = 1;
            Swing(spring, 1, side * 0.44 + sway);
            Swing(tip, 1, side * 0.44 + sway * 1.35);
        }
    } else if (character == KDC_CHARACTER_KURVY) {
        KdcBallPart *curl = Part(b, KDC_SHAPE_CURL, 0, 0, 0.93, 0.95 * out, 0.95 * out, 0.95 * out);
        const uint32_t light = Mix(b->body[0], 0xffffff, 0.35);
        Flat(curl, b, light, b->body[0], b->body[1]);
        curl->ramp = true;
        curl->gloss = 0.8f;
        Swing(curl, 1, sway);
    } else if (character == KDC_CHARACTER_KORBY) {
        KdcBallPart *band = Part(b, KDC_SHAPE_BAND, 0, 0, 0.46, 0.915, 0.915, 1);
        Flat(band, b, 0xf03848, 0xc01c34, 0x7a1424);
        band->ramp = true;
        band->gloss = 0.35f;
        Swing(band, 0, 0.16);
        for (int i = 0; i < 2; ++i) {
            const double flap = 0.16 * sin(frames * 0.13 + i * 1.7);
            KdcBallPart *tail = Part(b, KDC_SHAPE_FLAME, i ? 0.10 : -0.10, -0.86, 0.42, 0.17, 0.06, 0.95 - 0.2 * i);
            Flat(tail, b, 0xe64552, 0xb82a3c, 0x7a1424);
            tail->ramp = true;
            tail->gloss = 0.3f;
            Lean(tail, 0, 1.75 + 0.30 * i + flap);
            Lean(tail, 2, (i ? -1 : 1) * 0.35);
        }
    }
    for (unsigned i = first; i < b->count; ++i) {
        b->out[i].role = (uint8_t)(ROLE_WORN + i - first);
        if (lean) Swing(&b->out[i], 0, lean);
    }
}

/* ---- The forms ----------------------------------------------------------------------- */

static void Stone(Build *b)
{
    KdcBallPart *p = Part(b, KDC_SHAPE_ROCK, 0, 0, 0, 1.04, 1.04, 0.98);
    for (unsigned i = 0; i < 3; ++i) p->colors[i] = Paint(b, Mix(b->body[i], 0x8c7f8a, 0.38));
    p->ramp = true;
    p->face = !b->dark;
    p->asleep = true;
    p->gloss = 0.12f;
    /* Pebbles that hold on to it. */
    static const double kLumps[4][4] = {{0.72, 0.28, -0.62, 0.30}, {-0.78, -0.12, -0.55, 0.34}, {0.30, -0.62, 0.66, 0.30}, {-0.42, 0.34, 0.80, 0.20}};
    for (unsigned i = 0; i < 4; ++i) {
        KdcBallPart *lump = Part(b, KDC_SHAPE_ROCK, kLumps[i][0], kLumps[i][1], kLumps[i][2], kLumps[i][3], kLumps[i][3], kLumps[i][3]);
        memcpy(lump->colors, p->colors, sizeof(lump->colors));
        lump->ramp = true;
        lump->gloss = 0.1f;
        Lean(lump, i % 3, 1.1 * i + 0.4);
    }
}

/* From closed to open; `gone` frames after he let go of it. */
static void Parasol(Build *b, double open, double sway, double gone, float opacity)
{
    const double tilt = -0.16 + 0.09 * sway, wide = 0.34 + 1.31 * open, high = 1.45 - 0.35 * open;
    const double rise = 1.02 + gone * 0.13;
    KdcBallPart *rod = Part(b, KDC_SHAPE_ROD, 0.42, 0.42, rise + 0.10, 0.065, 0.065, 1.35);
    Flat(rod, b, 0xf4ecd8, 0xc8b890, 0x7c6c4c);
    KdcBallPart *top = Part(b, KDC_SHAPE_CANOPY, 0.42, 0.42, rise + 0.62, wide, wide, high);
    Flat(top, b, 0x20c048, 0xffffff, 0x0c6428);
    top->gloss = 0.7f;
    KdcBallPart *knob = Part(b, KDC_SHAPE_SPHERE, 0.42, 0.42, rise + 0.70 + high, 0.12, 0.12, 0.12);
    Flat(knob, b, 0xffd84c, 0xf2a531, 0xb86a18);
    knob->round = knob->ramp = true;
    for (unsigned i = 0; i < 3; ++i) {
        KdcBallPart *p = &b->out[b->count - 1 - i];
        p->opacity = opacity;
        Swing(p, 1, tilt + gone * 0.02);
    }
}

static void Fire(Build *b, unsigned frames)
{
    const double t = frames * 0.55;
    KdcBallPart *head = Head(b, false);
    /* The palette burns by itself; what the picture leaves dark glows here. */
    for (unsigned i = 0; i < 3; ++i) head->colors[i] = Paint(b, Mix(b->body[i], i ? i > 1 ? 0xe03a10 : 0xff8a20 : 0xffd860, 0.55));
    head->glow = b->dark ? 0 : 0.22f;
    if (b->dark) return;
    /* Flames that stream behind him: red ones, and yellow ones between them. */
    for (unsigned layer = 0; layer < 2; ++layer)
        for (unsigned i = 0; i < 7; ++i) {
            const double turn = 2 * PI * (i + 0.5 * layer) / 6, away = i < 6 ? 0.56 - 0.12 * layer : 0;
            const double lick = 0.26 * sin(t * (1 + 0.13 * i) + i * 2.1 + layer);
            KdcBallPart *p = Part(b, KDC_SHAPE_FLAME, away * cos(turn), -0.02 + 0.06 * layer, away * sin(turn) + 0.06,
                                  0.50 - 0.10 * layer, 0.50 - 0.10 * layer, (i < 6 ? 1.75 : 2.35) - 0.30 * layer + lick);
            p->colors[0] = layer ? 0xffc02c : 0xff5a10;
            p->colors[1] = layer ? 0xff9a18 : 0xf03c08;
            p->colors[2] = layer ? 0xff7010 : 0xc82404;
            p->ramp = true;
            p->glow = 0.55f;
            p->gloss = 0;
            /* Backwards, and a little up as fire goes. */
            Lean(p, 0, PI / 2 - 0.26 + 0.12 * sin(t + i) + 0.16 * sin(turn));
            Lean(p, 2, -0.30 * cos(turn));
        }
}

/* Lightning stands out all around while the palette flashes; afterwards he is himself. */
static void Spark(Build *b, unsigned frames, unsigned character)
{
    const uint32_t c = b->body[0];
    const bool own = (c >> 16 & 255) > (c >> 8 & 255) + 20 && (c & 255) > (c >> 8 & 255);
    KdcBallPart *head = Head(b, false);
    Limbs(b, 1, 0.04 * sin(frames * 0.9), 0.35, 0);
    Wear(b, character, 1, frames, 0);
    if (own || b->dark) return;
    for (unsigned i = 0; i < 3; ++i) head->colors[i] = Mix(b->body[i], i ? 0x9cc818 : 0xf4ff70, 0.30);
    head->glow = 0.25f;
    for (unsigned i = 0; i < 11; ++i) {
        /* Another set of bolts every third frame. */
        const unsigned beat = frames / 3 * 7 + i * 13;
        const double turn = 2 * PI * i / 11 + 0.5 * sin(beat * 1.7), reach = 0.55 + 0.45 * fabs(sin(beat * 2.3));
        KdcBallPart *p = Part(b, KDC_SHAPE_BOLT, 0, 0, 0.90, 0.34, 0.34, reach);
        Flat(p, b, i % 3 ? 0xfff05a : 0xffffff, 0xe8d020, 0xa0a010);
        p->glow = 0.7f;
        p->gloss = 0;
        Lean(p, 2, beat);
        Swing(p, 1, turn);
        Swing(p, 0, 0.35 * cos(beat));
    }
}

static void Needles(Build *b, unsigned frames)
{
    const double out = 1 + 0.10 * exp(-(double)frames * 0.12) * cos(frames * 0.8);
    Head(b, false);
    KdcBallPart *p = Part(b, KDC_SHAPE_SPIKES, 0, 0, 0, out, out, out);
    Flat(p, b, Mix(b->body[1], b->body[0], 0.3), Mix(b->body[2], 0x601038, 0.45), b->body[2]);
    p->gloss = 0.9f;
}

static void Tornado(Build *b, double spin, unsigned frames, double small)
{
    const double wide = 1.12 * small, tall = 1.55 * small;
    KdcBallPart *p = Part(b, KDC_SHAPE_FUNNEL, 0, 0, -1, wide, wide, tall);
    Flat(p, b, b->body[0], b->body[2], b->body[3]);
    p->gloss = 0.35f;
    p->glow = b->dark ? 0 : 0.10f;
    Lean(p, 2, -spin);
    Lean(p, 1, 0.07 * sin(frames * 0.11));
    if (b->dark) return;
    /* Torn air around it. */
    for (unsigned i = 0; i < 3; ++i) {
        const double high = fmod(i / 3.0 + frames * 0.011, 1), r = (0.55 + 1.15 * high) * small;
        KdcBallPart *ring = Part(b, KDC_SHAPE_RING, 0.12 * sin(spin * 0.4 + i), 0.12 * cos(spin * 0.4 + i), -0.8 + 2.7 * high * small, r, r, r);
        ring->colors[0] = Mix(b->body[3], 0xffffff, 0.6);
        ring->kind = KDC_PROP_GLOW;
        ring->glow = 0.35f;
        ring->opacity = (float)(0.55 * sin(PI * high));
        Lean(ring, 0, 0.16 * sin(spin * 0.3 + i * 2));
    }
}

static void Wheel(Build *b, double spin, double turn)
{
    const unsigned first = b->count;
    KdcBallPart *tyre = Part(b, KDC_SHAPE_WHEEL, 0, 0, 0, 1, 1, 1);
    Flat(tyre, b, b->body[0], b->body[2], b->body[1]);
    tyre->gloss = 0.7f;
    Swing(tyre, 0, -spin);
    for (int side = -1; side <= 1; side += 2) {
        KdcBallPart *hub = Part(b, KDC_SHAPE_STAR, 0, 0.60, 0, 0.52, 0.34, 0.52);
        Flat(hub, b, 0xffe65a, 0xf2b030, 0xb87818);
        hub->ramp = true;
        hub->gloss = 0.9f;
        Lean(hub, 1, side * spin);
        Swing(hub, 2, side * PI / 2);
    }
    for (unsigned i = first; i < b->count; ++i) if (turn) Swing(&b->out[i], 2, turn);
}

static void Freeze(Build *b, double spin, unsigned frames)
{
    KdcBallPart *head = Head(b, false);
    head->gloss = 1;
    if (!b->dark) for (unsigned i = 0; i < 3; ++i) head->colors[i] = Mix(b->body[i], i ? i > 1 ? 0x4888d0 : 0x78c0f0 : 0xb4e6ff, 0.5);
    const uint32_t ice = Paint(b, 0xc4ecff), blue = Paint(b, 0x5ca8e8), deep = Paint(b, 0x2860b8);
    for (unsigned i = 0; i < 9; ++i) {
        const double turn = 2 * PI * i / 9 + spin, size = 0.30 + 0.06 * sin(frames * 0.16 + i * 2.4);
        KdcBallPart *p = Part(b, KDC_SHAPE_SHARD, 0, 0.92, -0.62, size * 0.62, size * 0.62, size * (i & 1 ? 2.1 : 1.5));
        p->colors[0] = ice; p->colors[1] = blue; p->colors[2] = deep;
        p->ramp = true;
        p->gloss = 1;
        p->glow = b->dark ? 0 : 0.10f;
        Lean(p, 0, -(PI / 2 - 0.55));
        Swing(p, 2, turn);
    }
    for (unsigned i = 0; i < 3; ++i) {
        KdcBallPart *p = Part(b, KDC_SHAPE_SHARD, 0, 0, 1.16, 0.17, 0.17, i ? 0.34 : 0.50);
        p->colors[0] = ice; p->colors[1] = blue; p->colors[2] = deep;
        p->ramp = true;
        p->gloss = 1;
        Swing(p, 1, i == 1 ? -0.42 : i == 2 ? 0.42 : 0);
    }
}

static void Ufo(Build *b, double spin, unsigned frames)
{
    const double bob = 0.10 * sin(frames * 0.10);
    KdcBallPart *head = Head(b, false);
    head->place[2] = 0.34 + bob;
    for (unsigned k = 0; k < 9; k += 4) head->axes[k] = 0.86;
    KdcBallPart *disc = Part(b, KDC_SHAPE_SAUCER, 0, 0, -0.12 + bob, 1.78, 1.78, 0.62);
    Flat(disc, b, 0xe02828, 0xffb0b0, 0x801018);
    disc->gloss = 1;
    for (unsigned i = 0; i < 8; ++i) {
        const double turn = 2 * PI * i / 8 + spin;
        KdcBallPart *lamp = Part(b, KDC_SHAPE_SPHERE, 1.42 * cos(turn), 1.42 * sin(turn), -0.03 + bob, 0.13, 0.13, 0.10);
        const bool lit = (frames / 6 + i) % 2;
        Flat(lamp, b, lit ? 0xfff6a8 : 0xf0a030, 0xe08020, 0xa05010);
        lamp->round = lamp->ramp = true;
        lamp->glow = b->dark ? 0 : lit ? 0.6f : 0.1f;
    }
    if (b->dark) return;
    KdcBallPart *beam = Part(b, KDC_SHAPE_SHADOW, 0, 0, -0.42 + bob, 1.15, 1.15, 1);
    beam->colors[0] = 0xfff0a0;
    beam->kind = KDC_PROP_GLOW;
    beam->glow = 0.8f;
    beam->opacity = (float)(0.55 + 0.25 * sin(frames * 0.35));
}

/* Rings in his eyes. */
static void Dizzy(Build *b)
{
    KdcBallPart *head = Head(b, false);
    head->face = false;
    if (b->dark) return;
    for (int side = -1; side <= 1; side += 2)
        for (unsigned i = 0; i < 3; ++i) {
            KdcBallPart *p = Part(b, i ? KDC_SHAPE_RING : KDC_SHAPE_SPHERE, 0, 0.965 + 0.045 * i, 0,
                                  i ? i > 1 ? 0.085 : 0.20 : 0.27, i ? i > 1 ? 0.085 : 0.20 : 0.07, i ? 0.35 : 0.33);
            Flat(p, b, i ? 0x281438 : 0xffffff, i ? 0x281438 : 0xe8e0f0, i ? 0x281438 : 0xc0b0d0);
            p->round = !i;
            p->ramp = true;
            p->gloss = i ? 0.1f : 0.6f;
            if (i) Lean(p, 0, PI / 2);
            Swing(p, 0, 0.16);
            Swing(p, 2, side * 0.33);
        }
    KdcBallPart *mouth = Part(b, KDC_SHAPE_SPHERE, 0, 0.96, -0.30, 0.12, 0.06, 0.09);
    Flat(mouth, b, 0x601028, 0x500820, 0x400418);
    mouth->round = mouth->ramp = true;
}

/* Out of breath: he sinks and swells, his eyes shut whenever he is low, and sweat flies. */
static void Tired(Build *b, unsigned frames, unsigned character)
{
    const double pant = 0.5 - 0.5 * cos(frames * 2 * PI / 44), high = 1 - 0.17 * pant, wide = 1 + 0.07 * pant;
    const unsigned first = b->count;
    Head(b, pant > 0.30);
    for (int side = -1; side <= 1; side += 2) {
        KdcBallPart *arm = Skin(b, side * (0.86 + 0.05 * pant), 0.30, -0.46, 0.25, 0.27, 0.24, false);
        Lean(arm, 1, side * 0.6);
        arm->role = (uint8_t)(ROLE_ARM + (side < 0));
    }
    Wear(b, character, 1 - 0.35 * pant, frames / 2, 0);
    for (unsigned i = first; i < b->count; ++i)
        for (unsigned row = 0; row < 3; ++row) {
            const double by = row == 2 ? high : wide;
            for (unsigned k = 0; k < 3; ++k) b->out[i].axes[row * 3 + k] *= by;
            b->out[i].place[row] = b->out[i].place[row] * by - (row == 2 ? 1 - high : 0);
        }
    for (int side = -1; side <= 1; side += 2)       /* the feet slide forwards */
        Skin(b, side * 0.56, 0.52, -0.86, 0.32, 0.50, 0.28, true)->role = (uint8_t)(ROLE_FOOT + (side < 0));
    if (b->dark) return;
    for (unsigned i = 0; i < 3; ++i) {
        const double age = fmod(frames / 44.0 + i / 3.0, 1), side = i == 1 ? 1 : -1;
        KdcBallPart *drop = Part(b, KDC_SHAPE_FLAME, side * (0.62 + 0.75 * age), 0.30 - 0.25 * i, 0.95 + 1.0 * age - 1.5 * age * age, 0.12, 0.12, 0.24);
        Flat(drop, b, 0xd4f2ff, 0x7cc4f4, 0x3c80c8);
        drop->ramp = true;
        drop->gloss = 1;
        drop->opacity = (float)fmin(1, 3 * (1 - age));
        Lean(drop, 1, side * -0.5);
    }
}

static Build Begin(const uint32_t row[16], KdcBallPart *out)
{
    /* The places that the ball's pictures give the shades of a Kirby. */
    Build b = {.out = out, .body = {row[5], row[4], row[3], row[6], Mix(row[2], row[3], 0.5), row[1], row[2], row[7]}};
    for (unsigned i = 0; i < KDC_PROP_COLORS; ++i) b.body[i] &= 0xffffff;
    memcpy(b.feet, b.body, sizeof(b.feet));
    b.feet[0] = b.body[4];
    b.feet[1] = b.body[6];
    b.feet[2] = Mix(b.body[6], 0x200010, 0.5);
    b.dark = Light(b.body[0]) < 14 && Light(b.body[3]) < 24;
    return b;
}

/* One form by itself. */
static unsigned Form(const KdcBallMotion *ball, const uint32_t row[16], unsigned character, unsigned seat, KdcBallPart out[KDC_BALL_PARTS])
{
    Build b = Begin(row, out);

    const double legs = ball->legs, wave = 0.05 * sin(ball->frames * 0.055);
    const unsigned blink = (ball->frames + seat * 70) % 210;
    const bool closed = ball->asleep || (legs > 0.5 && (blink < 7 || (blink > 13 && blink < 19)));
    switch (ball->form) {
    case KDC_FORM_STONE: Stone(&b); break;
    case KDC_FORM_PARASOL:
        Head(&b, closed);
        Limbs(&b, 1, wave, 0, 0.10 * sin(ball->form_frames * 0.12));
        /* One hand holds it. */
        Skin(&b, 0.46, 0.62, 0.62, 0.26, 0.25, 0.30, false);
        Wear(&b, character, 1, ball->frames, 0);
        Parasol(&b, fmin(1, pow(ball->form_frames / 16.0, 2)), sin(ball->form_frames * 0.09), 0, 1);
        break;
    case KDC_FORM_FIRE: Fire(&b, ball->form_frames); break;
    case KDC_FORM_SPARK: Spark(&b, ball->form_frames, character); break;
    case KDC_FORM_NEEDLE: Needles(&b, ball->form_frames); break;
    case KDC_FORM_TORNADO: Tornado(&b, ball->spin, ball->form_frames, 0.55 + 0.45 * fmin(1, ball->form_frames / 12.0)); break;
    case KDC_FORM_WHEEL: Wheel(&b, ball->spin, 0); break;
    case KDC_FORM_WHEEL_CRASH: Wheel(&b, 0, ball->spin); break;
    case KDC_FORM_FREEZE: Freeze(&b, ball->spin, ball->form_frames); break;
    case KDC_FORM_UFO: Ufo(&b, ball->spin, ball->form_frames); break;
    case KDC_FORM_TIRED: Tired(&b, ball->form_frames, character); break;
    case KDC_FORM_FLAT:
        Head(&b, true);
        Limbs(&b, 0.6, 0, 0, 0);
        Wear(&b, character, 0.3, ball->frames, 0);
        for (unsigned i = 0; i < b.count; ++i)
            for (unsigned r = 0; r < 3; ++r) {
                const double by = r == 2 ? 0.24 : 1.38;
                for (unsigned k = 0; k < 3; ++k) out[i].axes[r * 3 + k] *= by;
                out[i].place[r] = out[i].place[r] * by - (r == 2 ? 0.76 : 0);
            }
        break;
    case KDC_FORM_TUMBLES: case KDC_FORM_DIZZY:
        if (ball->form == KDC_FORM_DIZZY) Dizzy(&b);
        else Head(&b, true);
        Limbs(&b, 1, 0, 0.35 + 0.25 * sin(ball->form_frames * 0.5), 0.14 * sin(ball->form_frames * 0.4));
        Wear(&b, character, 1, ball->frames, 0);
        for (unsigned i = 0; i < b.count; ++i) Swing(&out[i], ball->form == KDC_FORM_DIZZY ? 1 : 0, ball->spin);
        break;
    case KDC_FORM_ICE: {
        Head(&b, false);
        Limbs(&b, 1, 0, 0.2, 0);
        Wear(&b, character, 1, 0, 0);
        KdcBallPart *block = Part(&b, KDC_SHAPE_CUBE, 0, 0, 0.12, 1.22, 1.22, 1.26);
        Flat(block, &b, 0xd8f4ff, 0x9cd4f4, 0x70b0e0);
        block->ramp = true;
        block->gloss = 1;
        block->opacity = 0.42f;
        break;
    }
    default: {
        KdcBallGesture g;
        const bool moves = KdcBallGestureOf(ball->form, ball->time, &g);
        KdcBallPart *head = Head(&b, closed || (moves && g.shut));
        if (head->face) {
            head->smile = (float)g.smile;
            head->joy = g.joy;
        }
        Limbs(&b, moves ? g.legs : legs, wave, moves ? g.reach : ball->form == KDC_FORM_RIDER ? ball->reach : 0, moves ? g.kick : ball->kick);
        /* Rolled up he keeps it close; it swings out as he stands up. */
        Wear(&b, character, moves ? g.legs : legs, ball->frames, 0);
        break;
    }
    }
    /* What he has just let go of. */
    enum { LETS_GO = 18 };
    if (ball->left == KDC_FORM_PARASOL && ball->form != KDC_FORM_PARASOL && ball->form_frames < LETS_GO)
        Parasol(&b, 1, 0, ball->form_frames, 1 - (float)ball->form_frames / LETS_GO);
    return b.count;
}

/* ---- From one to the next ------------------------------------------------------------ */

/* Head and limbs move over from where the other form has them. */
static void Blend(KdcBallPart *parts, unsigned count, const KdcBallPart *from, unsigned from_count, double share)
{
    for (unsigned i = 0; i < count; ++i)
        for (unsigned j = 0; parts[i].role && j < from_count; ++j) {
            if (from[j].role != parts[i].role || from[j].shape != parts[i].shape) continue;
            for (unsigned k = 0; k < 9; ++k) parts[i].axes[k] = from[j].axes[k] + (parts[i].axes[k] - from[j].axes[k]) * share;
            for (unsigned k = 0; k < 3; ++k) parts[i].place[k] = from[j].place[k] + (parts[i].place[k] - from[j].place[k]) * share;
            break;
        }
}

unsigned KdcBallParts(const KdcBallMotion *ball, const uint32_t row[16], unsigned character, unsigned seat,
                      KdcBallPart out[KDC_BALL_PARTS])
{
    enum { MOVES_OVER = 11 };
    const unsigned count = Form(ball, row, character, seat, out);
    if (ball->left == ball->form || ball->time >= MOVES_OVER) return count;
    static KdcBallPart before[KDC_BALL_PARTS];
    KdcBallMotion last = *ball;
    last.form = last.left = ball->left;
    last.time = ball->left_time;
    last.form_frames = (unsigned)fmax(0, ball->left_time);
    last.spin = 0;
    const unsigned had = Form(&last, row, character, seat, before);
    Blend(out, count, before, had, KdcEase(0, MOVES_OVER, ball->time));
    /* What is new grows out of him, a little too far at first. A body that replaces his starts large. */
    const double t = ball->time / MOVES_OVER - 1, grown = 1 + 2.7 * t * t * t + 1.7 * t * t;
    const double least = ball->form == KDC_FORM_STONE || ball->form == KDC_FORM_WHEEL ? 0.8 : 0.25;
    for (unsigned i = 0; i < count; ++i) {
        if (out[i].role || out[i].kind != KDC_PROP_SOLID || ball->form <= KDC_FORM_PLAIN) continue;
        for (unsigned k = 0; k < 9; ++k) out[i].axes[k] *= least + (1 - least) * grown;
        for (unsigned k = 0; k < 3; ++k) out[i].place[k] *= least + (1 - least) * grown;
    }
    return count;
}

unsigned KdcRiderParts(const KdcBallMotion *ball, const uint32_t row[16], unsigned character, unsigned seat,
                       double on, double rush, double inside, KdcBallPart out[KDC_BALL_PARTS])
{
    const unsigned count = Form(ball, row, character, seat, out);
    if (on <= 0) return count;
    static KdcBallPart holds[KDC_BALL_PARTS];
    Build b = Begin(row, holds);
    const double beat = ball->frames * 0.13, blink = ball->frames % 190;
    Head(&b, blink < 7 || (rush > 0.05 && rush < 0.45));
    /* His feet dangle behind. */
    for (int side = -1; side <= 1; side += 2)
        Skin(&b, side * 0.46, -0.62, -0.74 + 0.07 * sin(beat + side), 0.33, 0.46, 0.26, true)->role = (uint8_t)(ROLE_FOOT + (side < 0));
    Wear(&b, character, 1, ball->frames * 2, 0.20 + 0.35 * rush);
    /* His belly on the star, he looks where it goes. */
    for (unsigned i = 0; i < b.count; ++i) {
        Swing(&holds[i], 0, -0.30 + 0.50 * rush + 0.04 * sin(beat * 0.7));
        Swing(&holds[i], 2, 0.42);
        Swing(&holds[i], 1, -0.24 + 0.05 * sin(beat * 0.5));
    }
    /* One hand on the point, the other over the edge. */
    KdcBallPart *hand = Skin(&b, -0.94, 0.74, -0.20, 0.31, 0.25, 0.23, false);
    Lean(hand, 1, 0.35);
    hand->role = ROLE_ARM + 1;
    hand = Skin(&b, 0.06, 0.80, -0.86, 0.25, 0.27, 0.34, false);
    Lean(hand, 0, 0.35);
    hand->role = ROLE_ARM;
    for (unsigned i = 0; i < count; ++i)
        if (out[i].role == ROLE_HEAD && on > 0.5) out[i].asleep = holds[0].asleep;
    Blend(out, count, holds, b.count, 1 - on);
    if (inside <= 0) return count;
    b = Begin(row, holds);
    Head(&b, blink < 7);
    for (int side = -1; side <= 1; side += 2)
        Skin(&b, side * 0.40, -0.75, -0.45, 0.30, 0.40, 0.24, true)->role = (uint8_t)(ROLE_FOOT + (side < 0));
    Wear(&b, character, 0.4, ball->frames * 2, 0.1);
    for (unsigned i = 0; i < b.count; ++i) {
        Swing(&holds[i], 1, 0.10 * sin(beat * 0.9));
        Swing(&holds[i], 2, 0.16 * sin(beat * 0.45));
    }
    /* One hand on the rim, the other waves. */
    hand = Skin(&b, 0.74, 0.66, -0.62, 0.30, 0.26, 0.24, false);
    hand->role = ROLE_ARM;
    hand = Skin(&b, -0.98, 0.72, 0.30, 0.27, 0.25, 0.38, false);
    hand->role = ROLE_ARM + 1;
    Swing(hand, 1, -0.25 + 0.34 * sin(beat * 2.2));
    Blend(out, count, holds, b.count, 1 - inside);
    return count;
}

/* ---- An actor ------------------------------------------------------------------------ */

unsigned KdcActorParts(const KdcActorRig *rig, const uint32_t row[16], unsigned character, KdcActorEyes eyes,
                       unsigned frames, KdcBallPart out[KDC_BALL_PARTS])
{
    Build b = Begin(row, out);
    if (!b.dark) {
        /* Seen from the front the lamp takes the lightest shade nearly everywhere: one nearer to his own pink. */
        b.body[0] = Mix(b.body[0], b.body[1], 0.50);
        b.body[1] = Mix(b.body[1], b.body[2], 0.45);
        b.body[2] = Mix(b.body[2], b.body[6], 0.25);
    }
    const double legs = rig->legs;
    if (eyes == KDC_EYES_DIZZY) Dizzy(&b);
    else Head(&b, eyes == KDC_EYES_SHUT);
    for (int side = -1; side <= 1; side += 2) {
        const unsigned s = side < 0;
        KdcBallPart *foot = Skin(&b, side * (0.44 + 0.06 * legs), 0.30 + 0.06 * legs + rig->foot_fore[s] * legs,
                                 -0.72 - 0.20 * legs + rig->foot_up[s] * legs, 0.25 + 0.10 * legs, 0.34 + 0.18 * legs, 0.22 + 0.05 * legs, true);
        if (rig->foot_tip[s]) Lean(foot, 0, rig->foot_tip[s] * legs);
        if (legs < 0.05) continue;
        /* From his side, by way of a shoulder that gives a little. */
        const double reach = rig->arm[s], up = 0.95 * reach * legs, fore = rig->arm_fore[s] * legs;
        KdcBallPart *arm = Skin(&b, side * ((0.60 + 0.36 * legs) * cos(up) + 0.16 * fmax(0, up)) * (1 - 0.35 * fabs(fore)), 0.16 + 0.75 * fore,
                                -0.10 + (up > 0 ? 1.16 : 0.98) * sin(up), 0.30 + 0.05 * fmax(0, reach), 0.25, 0.23, false);
        Lean(arm, 1, -side * up);
        Lean(arm, 2, side * 0.9 * fore);
    }
    for (unsigned i = 0; i < b.count; ++i)
        if (out[i].face && !b.dark) { out[i].smile = eyes == KDC_EYES_DIZZY ? 0 : rig->smile; out[i].joy = eyes == KDC_EYES_JOY; }
    Wear(&b, character, legs, frames, rig->worn);
    return b.count;
}

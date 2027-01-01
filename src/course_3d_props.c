/* Solid shapes on the course. See course_3d_props.h. */
#include "course_3d_props.h"
#include "course_effects.h"
#include "decomp_scene_memory.h"

#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846

/* ---- Vectors ------------------------------------------------------------------------- */

static double Dot(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static double Length(const double *a) { return sqrt(Dot(a, a)); }

/* The turn `b`, then the turn `a`. */
static void Multiply(const double a[4], const double b[4], double out[4])
{
    const double r[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1],
                         a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                         a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3],
                         a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    const double length = sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]);
    for (unsigned k = 0; k < 4; ++k) out[k] = r[k] / length;
}

static void Turn(const double axis[3], double angle, double out[4])
{
    const double s = sin(angle / 2);
    for (unsigned k = 0; k < 3; ++k) out[k] = axis[k] * s;
    out[3] = cos(angle / 2);
}

/* From `a` towards `b` by the shorter way. */
static void Between(const double a[4], const double b[4], double share, double out[4])
{
    double cosine = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    const double sign = cosine < 0 ? -1 : 1;
    cosine = fmin(1, cosine * sign);
    double from = 1 - share, to = share;
    if (cosine < 0.9995) {
        const double angle = acos(cosine);
        from = sin(from * angle) / sin(angle);
        to = sin(to * angle) / sin(angle);
    }
    double r[4], length = 0;
    for (unsigned k = 0; k < 4; ++k) {
        r[k] = from * a[k] + to * sign * b[k];
        length += r[k] * r[k];
    }
    for (unsigned k = 0; k < 4; ++k) out[k] = r[k] / sqrt(length);
}

static void Rows(const double q[4], double m[9])
{
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    const double r[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w),
                         2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
                         2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)};
    memcpy(m, r, sizeof(r));
}

/* ---- The pictures of the ball -------------------------------------------------------- */

/* Uploads of 24 x 24 pixels to the ball's place in video memory, from bank $87. What is not here
 * is a transformation. */
enum { BALL_BYTES = 0x120, BALL_VRAM = 0x7c00, FACE_PICTURE = 0x8ddbac };
static const struct { uint32_t first; uint8_t count, pose, asleep; float sunk, size; } kPictures[] = {
    {0x8ddbac, 15, KDC_POSE_STANDS, 0, 0, 1},       /* standing and walking, by direction */
    {0x8eafc6, 14, KDC_POSE_STANDS, 0, 0, 1},       /* getting up */
    {0x93c471, 3, KDC_POSE_STANDS, 0, 0, 1},
    {0x93c7d1, 3, KDC_POSE_STANDS, 1, 0, 1},
    {0x90baca, 8, KDC_POSE_ROLLS, 0, 0, 1},         /* spinning */
    {0x90f4fc, 6, KDC_POSE_ROLLS, 0, 0, 1},         /* squashed */
    {0x93f7d6, 2, KDC_POSE_ROLLS, 0, 0, 1},         /* rolling */
    {0x92c69d, 1, KDC_POSE_ROLLS, 0, 0.45f, 1},     /* going under */
    {0x92c7bd, 1, KDC_POSE_ROLLS, 0, 1.2f, 1},
    {0x92c8dd, 2, KDC_POSE_ROLLS, 0, 1.8f, 1},
    {0x92cb1d, 1, KDC_POSE_ROLLS, 0, 0, 1},         /* above the cup and down in it */
    {0x92cc3d, 1, KDC_POSE_ROLLS, 0, 0, 1.15f},
    {0x92cd5d, 1, KDC_POSE_ROLLS, 0, 0, 0.9f},
    {0x92ce7d, 1, KDC_POSE_ROLLS, 0, 0, 0.75f},
};

static size_t RomOffset(uint32_t address) { return (address >> 16 & 0x7f) << 15 | (address & 0x7fff); }

/* While a stroke is prepared the game draws smaller and smaller balls itself. Any filled round
 * without ink or foreign colours is a ball, and its area tells the size. */
static bool Round24(const uint16_t *tiles, float *size)
{
    enum { WHOLE = 148, OUTLINE = 7 };          /* pixels of the rolling ball inside its outline */
    int area = 0, x0 = 24, x1 = -1, y0 = 24, y1 = -1;
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 24; ++x) {
            const uint16_t *t = tiles + (y / 8 * 3 + x / 8) * 16 + y % 8;
            const unsigned bit = 7 - x % 8;
            const unsigned index = (t[0] >> bit & 1) | (t[0] >> (bit + 8) & 1) << 1 |
                                   (t[8] >> bit & 1) << 2 | (t[8] >> (bit + 8) & 1) << 3;
            if (index == 1 || index > OUTLINE) return false;
            if (!index || index == OUTLINE) continue;
            ++area;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
    const int wide = x1 - x0 + 1, tall = y1 - y0 + 1;
    if (area < 12 || abs(wide - tall) > 3 || area * 100 < wide * tall * 60 || area * 100 > wide * tall * 95) return false;
    *size = (float)sqrt((double)area / WHOLE);
    return true;
}

static bool Same(const uint8_t *picture, const uint16_t *tiles, unsigned words)
{
    for (unsigned i = 0; i < words; ++i)
        if (tiles[i] != (picture[2 * i] | picture[2 * i + 1] << 8)) return false;
    return true;
}

KdcBallLook KdcBallLookOf(const uint8_t *rom, size_t rom_size, const uint16_t *vram, unsigned player)
{
    KdcBallLook look = {.pose = KDC_POSE_OTHER, .size = 1};
    if (!rom || rom_size != 0x100000 || !vram || player > 2) return look;
    const uint16_t *tiles = vram + BALL_VRAM + (player ? 0x200 : 0);
    for (unsigned i = 0; i < sizeof(kPictures) / sizeof(kPictures[0]); ++i)
        for (unsigned n = 0; n < kPictures[i].count; ++n)
            if (Same(rom + RomOffset(kPictures[i].first) + n * BALL_BYTES, tiles, BALL_BYTES / 2))
                return (KdcBallLook){(KdcBallPose)kPictures[i].pose, kPictures[i].asleep != 0,
                                     kPictures[i].sunk, kPictures[i].size, KDC_FORM_PLAIN};
    if (Round24(tiles, &look.size)) {
        look.pose = KDC_POSE_ROLLS;
        return look;
    }
    /* Half of a new picture and half of the last one: an upload is under way. */
    for (unsigned tile = 0; tile < 9; ++tile) {
        bool known = false;
        for (unsigned i = 0; i < sizeof(kPictures) / sizeof(kPictures[0]) && !known; ++i)
            for (unsigned n = 0; n < kPictures[i].count && !known; ++n) {
                known = Same(rom + RomOffset(kPictures[i].first) + n * BALL_BYTES + tile * 32, tiles + tile * 16, 16);
                if (known && tile == 4) look.pose = (KdcBallPose)kPictures[i].pose;
            }
        if (!known) return (KdcBallLook){.pose = KDC_POSE_OTHER, .size = 1};
    }
    return look;
}

/* ---- Motion -------------------------------------------------------------------------- */

static double Towards(double value, double goal, double share) { return value + (goal - value) * share; }

double KdcEase(double from, double to, double at)
{
    const double t = fmax(0, fmin(1, (at - from) / (to - from)));
    return t * t * (3 - 2 * t);
}

/* A hop from one frame to another: 0 at both, 1 between them. */
static double Hop(double from, double to, double at)
{
    const double t = (at - from) / (to - from);
    return t > 0 && t < 1 ? 4 * t * (1 - t) : 0;
}

/* A spring that is let go at `from`. */
static double Springs(double from, double at)
{
    return at < from ? 1 : exp(-0.20 * (at - from)) * cos(0.52 * (at - from));
}

/* How he crouches when he lets go: where KDC_FORM_GATHERS ends and KDC_FORM_JUMP begins. */
#define GATHERED_SQUASH (-0.42)
#define GATHERED_REACH (-0.75)

/* The times are those of the pictures: poses 6 and 7 of the ball's script. */
bool KdcBallGestureOf(KdcBallForm form, double t, KdcBallGesture *g)
{
    *g = (KdcBallGesture){.legs = 1};
    switch (form) {
    case KDC_FORM_LEAPS: {
        enum { UP = 3, DOWN = 22, LETS_GO = 38 };
        g->lift = 1.75 * Hop(UP, DOWN, t);
        g->flip = 2 * PI * KdcEase(UP + 3, DOWN - 1, t);
        g->legs = 1 - KdcEase(11, 19, t);
        g->reach = -0.5 * KdcEase(0, 2, t) * (1 - KdcEase(2, 4, t)) + KdcEase(2, 6, t) * (1 - KdcEase(12, 18, t));
        /* He ducks, is drawn out as he leaves, lands flat, and springs round. */
        g->squash = -0.34 * KdcEase(0, 2.5, t) * (1 - KdcEase(2.5, 5, t)) + 0.20 * KdcEase(3, 6, t) * (1 - KdcEase(7, 13, t))
                    + 0.10 * KdcEase(18, 22, t) * (1 - KdcEase(DOWN - 0.5, DOWN + 1, t))
                    - 0.48 * KdcEase(DOWN - 0.5, DOWN + 2.5, t) * (t < LETS_GO ? 1 - 0.18 * KdcEase(DOWN + 3, DOWN + 7, t) : 0.82 * Springs(LETS_GO, t));
        g->shut = (t > 0.5 && t < 3) || (t > DOWN && t < LETS_GO);
        return true;
    }
    case KDC_FORM_UNROLLS: {
        enum { UP = 8, DOWN = 30 };
        g->lift = 1.75 * Hop(UP, DOWN, t);
        g->flip = -2 * PI * KdcEase(UP + 2, DOWN - 4, t);
        g->legs = KdcEase(16, 24, t);
        g->reach = KdcEase(17, 22, t) * (1 - KdcEase(DOWN - 2, DOWN + 5, t));
        g->squash = -0.50 * KdcEase(0, 4, t) * (1 - KdcEase(UP - 1, UP + 1.5, t)) + 0.20 * KdcEase(UP - 0.5, UP + 2, t) * (1 - KdcEase(UP + 3, UP + 9, t))
                    - 0.36 * KdcEase(DOWN - 0.5, DOWN + 2, t) * Springs(DOWN + 4, t);
        g->shut = (t > 1 && t < UP) || (t > DOWN && t < DOWN + 5);
        return true;
    }
    case KDC_FORM_RISES: {
        enum { UP = 4, DOWN = 17 };
        g->lift = 0.80 * Hop(UP, DOWN, t);
        g->legs = KdcEase(UP, 11, t);
        g->reach = 0.8 * KdcEase(5, 9, t) * (1 - KdcEase(DOWN - 4, DOWN + 3, t));
        g->squash = -0.24 * KdcEase(0, 3, t) * (1 - KdcEase(UP - 0.5, UP + 1.5, t)) + 0.12 * KdcEase(UP, UP + 2, t) * (1 - KdcEase(UP + 3, UP + 8, t))
                    - 0.22 * KdcEase(DOWN - 0.5, DOWN + 1.5, t) * Springs(DOWN + 2, t);
        g->shut = t < 9;
        return true;
    }
    /* The high jump. The game stands still for 48 frames before it, while a star flashes around
     * him; then he rises for about a second. Each part begins as the one before it ends. */
    case KDC_FORM_GATHERS: {
        enum { UP = 3, DOWN = 15 };
        g->lift = 0.9 * Hop(UP, DOWN, t);
        g->legs = KdcEase(4, 11, t);
        g->reach = 0.9 * KdcEase(4, 8, t) * (1 - KdcEase(11, 16, t)) + GATHERED_REACH * KdcEase(20, 32, t);
        /* Out of the ball with a hop; then down, deeper and deeper, until he trembles. */
        g->squash = -0.26 * KdcEase(0, 3, t) * (1 - KdcEase(3, 5, t)) + 0.14 * KdcEase(4, 6, t) * (1 - KdcEase(8, 13, t))
                    - 0.28 * KdcEase(DOWN - 0.5, DOWN + 1.5, t) * Springs(DOWN + 2, t)
                    + GATHERED_SQUASH * KdcEase(22, 40, t) + 0.030 * sin(2.6 * t) * KdcEase(28, 36, t) * (1 - KdcEase(44, 47, t));
        g->shut = (t > 1 && t < 4) || (t > DOWN && t < DOWN + 4) || t > 26;
        return true;
    }
    case KDC_FORM_JUMP:
        /* Like a spring, arms up, and once round for joy. */
        g->reach = GATHERED_REACH + (1 - GATHERED_REACH) * KdcEase(0, 3, t);
        g->squash = GATHERED_SQUASH * (1 - KdcEase(0, 2.5, t)) + 0.16 * KdcEase(1, 4, t) * (1 - KdcEase(10, 26, t));
        g->twirl = 2 * PI * KdcEase(8, 32, t);
        g->smile = KdcEase(1, 5, t);
        g->kick = 0.10 * sin(0.45 * t) * KdcEase(30, 40, t);
        g->joy = t > 2 && t < 36;
        return true;
    case KDC_FORM_JUMP_FALLS: {
        /* Head over heels, and then he lets himself fall, waving and kicking. */
        enum { ROUND = 26 };
        const double out = KdcEase(ROUND - 4, ROUND + 4, t);
        g->flip = -2 * PI * KdcEase(1, ROUND, t);
        g->legs = 1 - 0.75 * KdcEase(2, 9, t) * (1 - KdcEase(ROUND - 8, ROUND, t));
        g->reach = 1 - 1.3 * KdcEase(1, 8, t) * (1 - KdcEase(ROUND - 8, ROUND, t)) + out * (-0.30 + 0.25 * sin(0.85 * (t - ROUND)));
        g->kick = 0.16 * out * sin(0.7 * (t - ROUND));
        g->squash = 0.07 * out;
        g->smile = 1 - 0.35 * out;
        g->joy = t < ROUND - 6;
        return true;
    }
    default: return false;
    }
}

/* These are him, and go over into one another without a jolt. */
static bool Himself(KdcBallForm form)
{
    return form == KDC_FORM_PLAIN || form == KDC_FORM_JUMP || form >= KDC_FORM_LEAPS;
}

void KdcBallStep(KdcBallMotion *ball, const double at[3], const KdcBallLook *look, double heading)
{
    static const double up[3] = {0, 0, 1};
    double upright[4];
    Turn(up, heading - PI / 2, upright);
    double way[3], far = 0;
    for (unsigned k = 0; k < 3; ++k) {
        way[k] = at[k] - ball->at[k];
        far = fmax(far, fabs(way[k]));
    }
    /* A new hole, a loaded state, or a ball put back on its place. */
    if (!ball->valid || !(far < 60)) {
        *ball = (KdcBallMotion){.valid = true, .axis = {0, 0, 1}, .legs = look->pose == KDC_POSE_STANDS,
                                .form = look->form, .left = look->form, .form_frames = 1000, .time = 1000, .left_time = 1000, .size = look->size, .sunk = look->sunk, .asleep = look->asleep};
        memcpy(ball->at, at, sizeof(ball->at));
        memcpy(ball->turn, upright, sizeof(ball->turn));
        return;
    }

    /* It rolls as far as it goes, in the air too. */
    const double across = hypot(way[0], way[1]);
    if (across > 1e-6 && look->pose != KDC_POSE_STANDS) {
        const double axis[3] = {-way[1] / across, way[0] / across, 0};
        double step[4];
        Turn(axis, across / KDC_BALL_RADIUS, step);
        Multiply(step, ball->turn, ball->turn);
    }
    if (look->pose == KDC_POSE_STANDS) Between(ball->turn, upright, 0.22, ball->turn);

    /* A sudden change of speed is a blow: the ball gives way along it and springs back. Rolling
     * over slopes changes the speed by less. */
    double blow[3];
    for (unsigned k = 0; k < 3; ++k) blow[k] = way[k] - ball->speed[k];
    const double force = Length(blow);
    const bool was_still = Length(ball->speed) < 0.05;
    if (force > 1.1) {
        for (unsigned k = 0; k < 3; ++k) ball->axis[k] = blow[k] / force;
        /* From rest it is drawn out, against something it is pressed flat. */
        ball->squash_speed += (was_still ? 0.07 : -0.08) * fmin(6, force);
    }
    /* He changes with a jolt. */
    ++ball->form_frames;
    enum { RISES = 40 };
    KdcBallForm form = look->form;
    /* The ball has come to rest, and he gets up. */
    if (form == KDC_FORM_PLAIN && look->pose == KDC_POSE_STANDS &&
        (ball->form == KDC_FORM_RISES ? ball->form_frames < RISES : ball->legs < 0.05 && Himself(ball->form)))
        form = KDC_FORM_RISES;
    if (form != ball->form) {
        const bool jolt = !Himself(form) || !Himself(ball->form);
        ball->left = ball->form;
        ball->left_time = ball->form_frames;
        ball->form = form;
        ball->form_frames = 0;
        ball->spin = 0;
        if (jolt) {
            memcpy(ball->axis, up, sizeof(ball->axis));
            ball->squash_speed += 0.20;
        }
    }
    ball->time = ball->form_frames;
    const double travelled = Length(way) / KDC_BALL_RADIUS;
    switch (ball->form) {
    case KDC_FORM_WHEEL: ball->spin += fmax(0.30, travelled); break;
    case KDC_FORM_WHEEL_CRASH: ball->spin += 0.36; break;
    case KDC_FORM_TORNADO: ball->spin += 0.62; break;
    case KDC_FORM_UFO: ball->spin += 0.05; break;
    case KDC_FORM_FREEZE: ball->spin += 0.045; break;
    case KDC_FORM_TUMBLES: ball->spin += 0.30; break;
    case KDC_FORM_DIZZY: ball->spin += 0.196; break;     /* once round in 32 frames, as the pictures */
    default: break;
    }
    /* A damped spring: about four frames down and two swings. */
    ball->squash_speed += -0.16 * ball->squash - 0.26 * ball->squash_speed;
    ball->squash = fmax(-0.42, fmin(0.32, ball->squash + ball->squash_speed));
    if (fabs(ball->squash) < 5e-4 && fabs(ball->squash_speed) < 5e-4) ball->squash = ball->squash_speed = 0;

    KdcBallGesture gesture;
    if (KdcBallGestureOf(ball->form, ball->time, &gesture)) ball->legs = gesture.legs;
    else ball->legs = Towards(ball->legs, look->pose == KDC_POSE_STANDS, look->pose == KDC_POSE_STANDS ? 0.18 : 0.4);
    ball->sunk = Towards(ball->sunk, look->sunk, 0.3);
    ball->size = Towards(ball->size, look->size, 0.3);
    ball->asleep = look->asleep;
    ++ball->frames;
    memcpy(ball->speed, way, sizeof(way));
    memcpy(ball->at, at, sizeof(ball->at));
}

void KdcBallBlend(const KdcBallMotion *from, const KdcBallMotion *to, double alpha, KdcBallMotion *out)
{
    *out = *to;
    if (!from->valid || !to->valid || !(alpha < 1)) return;
    alpha = fmax(0, alpha);
    for (unsigned k = 0; k < 3; ++k) {
        if (fabs(to->at[k] - from->at[k]) > 60) return;
        out->at[k] = Towards(from->at[k], to->at[k], alpha);
    }
    Between(from->turn, to->turn, alpha, out->turn);
    /* The axis is new with each blow, and the old squash went another way. */
    if (Dot(from->axis, to->axis) > 0.99) out->squash = Towards(from->squash, to->squash, alpha);
    else out->squash = to->squash * alpha;
    out->legs = Towards(from->legs, to->legs, alpha);
    out->time = from->form == to->form ? Towards(from->time, to->time, alpha) : to->time * alpha;
    out->spin = Towards(from->spin, to->spin, alpha);
    out->sunk = Towards(from->sunk, to->sunk, alpha);
    out->size = Towards(from->size, to->size, alpha);
}

void KdcBallMatrix(const KdcBallMotion *ball, bool turn_only, double out[9])
{
    double turn[9];
    Rows(ball->turn, turn);
    if (turn_only) {
        memcpy(out, turn, sizeof(turn));
        return;
    }
    const double give = ball->form == KDC_FORM_STONE ? 0.25 : 1;   /* a stone hardly gives way */
    const double along = exp(give * ball->squash), aside = exp(-give * ball->squash / 2);
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned k = 0; k < 3; ++k) {
            out[row * 3 + k] = 0;
            for (unsigned i = 0; i < 3; ++i)
                out[row * 3 + k] += ((row == i ? aside : 0) + (along - aside) * ball->axis[row] * ball->axis[i]) *
                                    turn[i * 3 + k];
        }
}

/* ---- Shapes -------------------------------------------------------------------------- */

typedef struct Shapes { KdcPropVertex *out; unsigned count, room; } Shapes;

static void Corner(Shapes *s, const double at[3], const double normal[3], uint8_t bright, uint8_t color)
{
    if (s->count == s->room) return;
    const double length = fmax(Length(normal), 1e-9);
    KdcPropVertex *v = &s->out[s->count++];
    *v = (KdcPropVertex){.x = (float)at[0], .y = (float)at[1], .z = (float)at[2], .color = {bright, bright, bright, color}};
    for (unsigned k = 0; k < 3; ++k) v->normal[k] = (int8_t)lrint(127 * normal[k] / length);
}

typedef struct Point { double at[3], normal[3]; uint8_t bright, color; } Point;

static void Triangle(Shapes *s, const Point *a, const Point *b, const Point *c)
{
    const Point *const p[3] = {a, b, c};
    for (unsigned i = 0; i < 3; ++i) Corner(s, p[i]->at, p[i]->normal, p[i]->bright, p[i]->color);
}

static void Quad(Shapes *s, const Point p[4])
{
    Triangle(s, &p[0], &p[1], &p[2]);
    Triangle(s, &p[0], &p[2], &p[3]);
}

static Point OnSphere(double turn, double lift)
{
    const double n[3] = {cos(turn) * cos(lift), sin(turn) * cos(lift), sin(lift)};
    return (Point){{n[0], n[1], n[2]}, {n[0], n[1], n[2]}, 255, 0};
}

static void Sphere(Shapes *s)
{
    enum { AROUND = 64, UP = 40 };
    for (unsigned j = 0; j < UP; ++j)
        for (unsigned i = 0; i < AROUND; ++i) {
            Point p[4];
            for (unsigned c = 0; c < 4; ++c)
                p[c] = OnSphere(2 * PI * (i + (c == 1 || c == 2)) / AROUND, PI * ((double)(j + (c > 1)) / UP - 0.5));
            Quad(s, p);
        }
}

/* A ring around z. With `stripes` two colours alternate. */
static void Ring(Shapes *s, double radius, double thick, double tall, unsigned stripes, uint8_t first, uint8_t last)
{
    enum { AROUND = 96, SECTION = 20 };
    for (unsigned i = 0; i < AROUND; ++i)
        for (unsigned j = 0; j < SECTION; ++j) {
            Point p[4];
            for (unsigned c = 0; c < 4; ++c) {
                const double turn = 2 * PI * (i + (c == 1 || c == 2)) / AROUND, a = 2 * PI * (j + (c > 1)) / SECTION;
                const double out = radius + thick * cos(a);
                p[c] = (Point){{out * cos(turn), out * sin(turn), tall * sin(a)},
                               {cos(turn) * cos(a) * tall, sin(turn) * cos(a) * tall, sin(a) * thick}, 255,
                               (uint8_t)(first + (stripes ? i * stripes / AROUND % (last - first + 1u) : 0))};
            }
            Quad(s, p);
        }
}

/* The hole of the cup, seen from inside: a wall and a floor. */
static void Well(Shapes *s, double depth)
{
    enum { AROUND = 64, DOWN = 6 };
    for (unsigned i = 0; i < AROUND; ++i) {
        for (unsigned j = 0; j < DOWN; ++j) {
            Point p[4];
            for (unsigned c = 0; c < 4; ++c) {
                const double turn = 2 * PI * (i + (c == 1 || c == 2)) / AROUND, down = (double)(j + (c > 1)) / DOWN;
                p[c] = (Point){{cos(turn), sin(turn), -depth * down}, {-cos(turn), -sin(turn), 0},
                               (uint8_t)(255 * pow(1 - 0.86 * down, 1.6)), 0};
            }
            Quad(s, p);
        }
        Point p[3];
        for (unsigned c = 0; c < 3; ++c) {
            const double turn = 2 * PI * (i + (c == 2)) / AROUND, out = c ? 1 : 0;
            p[c] = (Point){{out * cos(turn), out * sin(turn), -depth}, {0, 0, 1}, (uint8_t)(c ? 11 : 26), 0};
        }
        Triangle(s, &p[0], &p[1], &p[2]);
    }
}

/* A flat round. With `soft` it fades towards its edge. */
static void Round(Shapes *s, bool soft)
{
    enum { AROUND = 48, OUT = 8 };
    for (unsigned i = 0; i < AROUND; ++i)
        for (unsigned j = 0; j < OUT; ++j) {
            Point p[4];
            for (unsigned c = 0; c < 4; ++c) {
                const double turn = 2 * PI * (i + (c == 1 || c == 2)) / AROUND, out = (double)(j + (c > 1)) / OUT;
                const double fade = soft ? pow(1 - out * out, 1.5) : 1;
                p[c] = (Point){{out * cos(turn), out * sin(turn), 0}, {0, 0, 1}, (uint8_t)lrint(255 * fade), 0};
            }
            Quad(s, p);
        }
}

/* Five points around y, each with a ridge, and edges that are a little round. */
static void Star(Shapes *s)
{
    enum { POINTS = 10 };
    static const double inner = 0.50, deep = 0.40, edge = 0.10;
    for (int side = -1; side <= 1; side += 2)
        for (unsigned i = 0; i < POINTS; ++i) {
            const double a = PI / 2 + PI * i / 5, b = PI / 2 + PI * (i + 1) / 5;
            const double ra = i & 1 ? inner : 1, rb = i & 1 ? 1 : inner;
            Point p[3] = {{{0, side * deep, 0}, {0}, 255, 0},
                          {{ra * cos(a), side * edge, ra * sin(a)}, {0}, 255, 0},
                          {{rb * cos(b), side * edge, rb * sin(b)}, {0}, 255, 0}};
            double u[3], v[3];
            for (unsigned k = 0; k < 3; ++k) { u[k] = p[1].at[k] - p[0].at[k]; v[k] = p[2].at[k] - p[0].at[k]; }
            double n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
            if (n[1] * side < 0) for (unsigned k = 0; k < 3; ++k) n[k] = -n[k];
            const double length = Length(n);
            /* Facets that lean a little towards the outside look cushioned. */
            for (unsigned c = 0; c < 3; ++c)
                for (unsigned k = 0; k < 3; ++k)
                    p[c].normal[k] = n[k] / length + 0.45 * (k == 1 ? (c ? 0 : side) : p[c].at[k]);
            Triangle(s, &p[0], &p[1], &p[2]);
            if (side > 0) {
                Point q[4] = {p[1], p[2], p[2], p[1]};
                q[2].at[1] = q[3].at[1] = -edge;
                const double middle = (a + b) / 2;
                for (unsigned c = 0; c < 4; ++c) {
                    const double way[3] = {cos(middle), 0, sin(middle)};
                    memcpy(q[c].normal, way, sizeof(way));
                }
                Quad(s, q);
            }
        }
}

/* ---- Shapes of the forms */

#define Count(list) (sizeof(list) / sizeof((list)[0]))

/* Half an outline from below to the top, turned about z: how far out, how high, which colour and
 * how bright. Two points in one place make an edge. */
typedef struct Outline { double out, high; uint8_t color, bright; } Outline;
typedef double (*Wave)(double turn, double high);

static Point OnOutline(const Outline *line, unsigned lines, unsigned i, unsigned part, double turn, Wave wave)
{
    /* The direction is that of the two pieces that meet here, unless they make an edge. */
    const Outline *a = &line[part], *b = &line[part + 1], *at = i ? b : a;
    double out = b->out - a->out, high = b->high - a->high;
    double length = fmax(hypot(out, high), 1e-9), n[2] = {high / length, -out / length};
    const int other = i ? (int)part + 1 : (int)part - 1;
    if (other >= 0 && other + 1 < (int)lines) {
        const double o = line[other + 1].out - line[other].out, h = line[other + 1].high - line[other].high;
        length = hypot(o, h);
        if (length > 1e-9 && (h * n[0] - o * n[1]) / length > 0.5) {
            n[0] += h / length;
            n[1] -= o / length;
        }
    }
    const double wide = at->out * (wave ? wave(turn, at->high) : 1);
    return (Point){{wide * cos(turn), wide * sin(turn), at->high}, {n[0] * cos(turn), n[0] * sin(turn), n[1]}, at->bright, a->color};
}

static void Turned(Shapes *s, const Outline *line, unsigned lines, unsigned around, Wave wave)
{
    for (unsigned part = 0; part + 1 < lines; ++part) {
        if (line[part].out == line[part + 1].out && line[part].high == line[part + 1].high) continue;
        for (unsigned i = 0; i < around; ++i) {
            Point p[4];
            for (unsigned c = 0; c < 4; ++c)
                p[c] = OnOutline(line, lines, c > 1, part, 2 * PI * (i + (c == 1 || c == 2)) / around, wave);
            Quad(s, p);
        }
    }
}

static const Outline kRod[] = {{0, 0, 0, 255}, {0.7, 0.01, 0, 255}, {1, 0.04, 0, 255}, {1, 0.96, 0, 255}, {0.7, 0.99, 0, 255}, {0, 1, 0, 255}};
static const Outline kSaucer[] = {
    {0, -0.62, 2, 255}, {0.40, -0.58, 2, 255}, {0.40, -0.58, 0, 210}, {0.78, -0.34, 0, 225}, {0.95, -0.12, 0, 255},
    {1.00, 0.00, 1, 255}, {0.97, 0.09, 1, 255}, {0.92, 0.14, 0, 255}, {0.72, 0.30, 0, 255}, {0.52, 0.42, 1, 255},
    {0.47, 0.46, 1, 255}, {0.44, 0.44, 0, 255}, {0, 0.44, 0, 255}};
/* A drop with a long point; its light goes out towards the tip. */
static const Outline kFlame[] = {
    {0, 0, 0, 255}, {0.38, 0.03, 0, 255}, {0.72, 0.11, 0, 255}, {0.92, 0.22, 0, 250}, {0.98, 0.33, 0, 235}, {0.90, 0.46, 0, 210},
    {0.70, 0.60, 0, 180}, {0.46, 0.73, 0, 150}, {0.25, 0.85, 0, 120}, {0.09, 0.95, 0, 100}, {0, 1, 0, 90}};

static double Hash(unsigned a, unsigned b)
{
    unsigned h = a * 374761393u + b * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffff) / 65535.0;
}

/* Hewn: every facet has one direction. */
static void Rock(Shapes *s)
{
    enum { AROUND = 14, UP = 9 };
    for (unsigned j = 0; j < UP; ++j)
        for (unsigned i = 0; i < AROUND; ++i) {
            Point p[4];
            for (unsigned c = 0; c < 4; ++c) {
                const unsigned x = (i + (c == 1 || c == 2)) % AROUND, y = j + (c > 1);
                const bool pole = y == 0 || y == UP;
                const double turn = 2 * PI * (x + (y & 1) * 0.5 + (pole ? 0 : 0.5 * Hash(x, y + 50))) / AROUND;
                p[c] = OnSphere(turn, PI * ((double)y / UP - 0.5));
                const double out = 0.90 + (pole ? 0.06 : 0.16 * Hash(x + 7, y));
                for (unsigned k = 0; k < 3; ++k) p[c].at[k] *= out;
            }
            for (unsigned half = 0; half < 2; ++half) {
                Point t[3] = {p[0], p[1 + half], p[2 + half]};
                double u[3], v[3];
                for (unsigned k = 0; k < 3; ++k) { u[k] = t[1].at[k] - t[0].at[k]; v[k] = t[2].at[k] - t[0].at[k]; }
                double n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
                if (Length(n) < 1e-9) continue;
                if (Dot(n, t[0].at) < 0) for (unsigned k = 0; k < 3; ++k) n[k] = -n[k];
                const uint8_t bright = (uint8_t)(214 + 41 * Hash(i * 2 + half, j + 90));
                for (unsigned c = 0; c < 3; ++c) { memcpy(t[c].normal, n, sizeof(n)); t[c].bright = bright; }
                Triangle(s, &t[0], &t[1], &t[2]);
            }
        }
}

/* A cone from a place on the ball outwards, in two colours. */
static void Cone(Shapes *s, const double way[3], double from, double to, double wide)
{
    enum { AROUND = 8 };
    const double aside[3] = {fabs(way[2]) < 0.9 ? 0 : 1, 0, fabs(way[2]) < 0.9 ? 1 : 0};
    double u[3] = {way[1] * aside[2] - way[2] * aside[1], way[2] * aside[0] - way[0] * aside[2], way[0] * aside[1] - way[1] * aside[0]};
    const double length = Length(u);
    for (unsigned k = 0; k < 3; ++k) u[k] /= length;
    const double v[3] = {way[1] * u[2] - way[2] * u[1], way[2] * u[0] - way[0] * u[2], way[0] * u[1] - way[1] * u[0]};
    static const double kShare[3] = {0, 0.55, 1};
    for (unsigned part = 0; part < 2; ++part)
        for (unsigned i = 0; i < AROUND; ++i) {
            Point p[4];
            for (unsigned c = 0; c < 4; ++c) {
                const double turn = 2 * PI * (i + (c == 1 || c == 2)) / AROUND, share = kShare[part + (c > 1)];
                p[c] = (Point){.bright = 255, .color = (uint8_t)part};
                for (unsigned k = 0; k < 3; ++k) {
                    const double out = u[k] * cos(turn) + v[k] * sin(turn);
                    p[c].at[k] = way[k] * (from + (to - from) * share) + out * wide * (1 - share);
                    p[c].normal[k] = out + way[k] * wide / (to - from);
                }
            }
            Quad(s, p);
        }
}

/* All over the ball but not across the face, longer at the top and the back. */
static void Spikes(Shapes *s)
{
    enum { SPIKES = 96 };
    for (unsigned i = 0; i < SPIKES; ++i) {
        const double z = 1 - 2 * (i + 0.5) / SPIKES, turn = i * 2.399963229728653, out = sqrt(1 - z * z);
        const double way[3] = {out * cos(turn), out * sin(turn), z};
        if (way[1] > 0.70 && z > -0.62 && z < 0.52) continue;
        if (z < -0.86) continue;
        Cone(s, way, 0.86, 1.72 + 0.28 * Hash(i, 3) + 0.22 * z - 0.12 * way[1], 0.135);
    }
}

/* Eight panels between ribs, with a rim that swings up between them, and the same from inside. */
static void Canopy(Shapes *s)
{
    enum { PANELS = 8, ACROSS = 8, UP = 10 };
    for (unsigned inside = 0; inside < 2; ++inside)
        for (unsigned panel = 0; panel < PANELS; ++panel)
            for (unsigned i = 0; i < ACROSS; ++i)
                for (unsigned j = 0; j < UP; ++j) {
                    Point p[4];
                    for (unsigned c = 0; c < 4; ++c) {
                        const double share = (double)(i + (c == 1 || c == 2)) / ACROSS, up = (double)(j + (c > 1)) / UP;
                        const double turn = 2 * PI * (panel + share) / PANELS, lift = PI / 2 * up;
                        const double between = sin(PI * share), size = inside ? 0.97 : 1;
                        const double out = cos(lift) * (1 - 0.055 * between * cos(lift)), high = sin(lift) + 0.11 * between * pow(cos(lift), 3);
                        const double sign = inside ? -1 : 1;
                        p[c] = (Point){{size * out * cos(turn), size * out * sin(turn), size * high},
                                       {sign * cos(turn) * cos(lift), sign * sin(turn) * cos(lift), sign * (sin(lift) + 0.05)},
                                       (uint8_t)(inside ? 150 : 255 - 36 * (1 - between) * (up < 0.98)), (uint8_t)(panel & 1)};
                    }
                    Quad(s, p);
                }
}

/* A twisted funnel, open at the top; bands of two colours run up it. */
static void Funnel(Shapes *s)
{
    enum { AROUND = 48, UP = 30 };
    for (unsigned inside = 0; inside < 2; ++inside)
        for (unsigned j = 0; j < UP; ++j)
            for (unsigned i = 0; i < AROUND; ++i) {
                Point p[4];
                for (unsigned c = 0; c < 4; ++c) {
                    const double turn = 2 * PI * (i + (c == 1 || c == 2)) / AROUND, up = (double)(j + (c > 1)) / UP;
                    const double fold = sin(turn * 2 - up * 17), size = inside ? 0.92 : 1;
                    const double out = (0.24 + 0.98 * pow(up, 1.35)) * (1 + 0.085 * fold) * size;
                    const double middle[2] = {0.09 * sin(up * 7), 0.09 * cos(up * 7) - 0.09};
                    const double sign = inside ? -1 : 1;
                    p[c] = (Point){{out * cos(turn) + middle[0], out * sin(turn) + middle[1], 2 * up},
                                   {sign * cos(turn), sign * sin(turn), sign * (-0.55 - 0.75 * cos(turn * 2 - up * 17))},
                                   (uint8_t)(inside ? 120 : 255), 0};
                }
                const double band = sin((i + 0.5) / AROUND * 4 * PI - (j + 0.5) / UP * 17);
                const uint8_t color = band > 0.62 ? 2 : band < -0.35 ? 1 : 0;
                for (unsigned c = 0; c < 4; ++c) p[c].color = color;
                Quad(s, p);
            }
}

/* A round tyre about x, with a tread and a white ring on each side. */
static void Tyre(Shapes *s)
{
    static const Outline kTyre[] = {
        {0, -0.52, 1, 255}, {0.52, -0.52, 1, 255}, {0.58, -0.60, 1, 255}, {0.66, -0.62, 0, 255}, {0.80, -0.58, 0, 255}, {0.92, -0.46, 0, 255},
        {0.98, -0.30, 0, 255}, {1, -0.13, 0, 255}, {1, -0.13, 1, 255}, {0.965, -0.10, 1, 235}, {0.965, 0.10, 1, 235}, {1, 0.13, 0, 255}, {1, 0.13, 0, 255},
        {0.98, 0.30, 0, 255}, {0.92, 0.46, 0, 255}, {0.80, 0.58, 0, 255}, {0.66, 0.62, 1, 255}, {0.58, 0.60, 1, 255}, {0.52, 0.52, 1, 255}, {0, 0.52, 1, 255}};
    const unsigned first = s->count;
    Turned(s, kTyre, Count(kTyre), 48, NULL);
    for (unsigned i = first; i < s->count; ++i) {
        KdcPropVertex *v = &s->out[i];
        const float x = v->x, y = v->y, z = v->z;
        const int8_t n[3] = {v->normal[0], v->normal[1], v->normal[2]};
        v->x = z; v->y = x; v->z = y;
        v->normal[0] = n[2]; v->normal[1] = n[0]; v->normal[2] = n[1];
    }
}

/* Six sides to a point, and a short one below. */
static void Shard(Shapes *s)
{
    enum { SIDES = 6 };
    for (unsigned i = 0; i < SIDES; ++i) {
        const double a = 2 * PI * i / SIDES, b = 2 * PI * (i + 1) / SIDES, m = (a + b) / 2;
        const double ring[2][3] = {{cos(a), sin(a), 0}, {cos(b), sin(b), 0}};
        const uint8_t bright = (uint8_t)(i & 1 ? 255 : 226);
        Point low[3] = {{{0, 0, -0.35}, {cos(m), sin(m), -1.6}, 200, 0}, {{0}, {cos(m), sin(m), -1.6}, 200, 0}, {{0}, {cos(m), sin(m), -1.6}, 200, 0}};
        Point side[4], tip[3];
        for (unsigned c = 0; c < 2; ++c) {
            memcpy(low[c + 1].at, ring[c], sizeof(low[0].at));
            side[c] = (Point){{0.98 * ring[c][0], 0.98 * ring[c][1], 0}, {cos(m), sin(m), 0.18}, bright, 0};
            side[3 - c] = (Point){{0.82 * ring[c][0], 0.82 * ring[c][1], 0.62}, {cos(m), sin(m), 0.18}, bright, 0};
            tip[c] = (Point){{0.82 * ring[c][0], 0.82 * ring[c][1], 0.62}, {cos(m), sin(m), 1.5}, 255, 0};
        }
        tip[2] = (Point){{0, 0, 1}, {cos(m), sin(m), 1.5}, 255, 0};
        Triangle(s, &low[0], &low[1], &low[2]);
        Quad(s, side);
        Triangle(s, &tip[0], &tip[1], &tip[2]);
    }
}

/* A block with round edges. */
static void Cube(Shapes *s)
{
    enum { SIDE = 10 };
    const double edge = 0.24;
    for (unsigned face = 0; face < 6; ++face)
        for (unsigned i = 0; i < SIDE; ++i)
            for (unsigned j = 0; j < SIDE; ++j) {
                Point p[4];
                for (unsigned c = 0; c < 4; ++c) {
                    const unsigned axis = face / 2;
                    double at[3], core[3], way[3];
                    at[axis] = face & 1 ? 1 : -1;
                    /* Close together at the edges, where it bends. */
                    at[(axis + 1) % 3] = sin(PI / 2 * (2.0 * (i + (c == 1 || c == 2)) / SIDE - 1));
                    at[(axis + 2) % 3] = sin(PI / 2 * (2.0 * (j + (c > 1)) / SIDE - 1));
                    for (unsigned k = 0; k < 3; ++k) {
                        core[k] = fmax(edge - 1, fmin(1 - edge, at[k]));
                        way[k] = at[k] - core[k];
                    }
                    const double length = Length(way);
                    p[c] = (Point){.bright = 255};
                    for (unsigned k = 0; k < 3; ++k) {
                        p[c].at[k] = core[k] + edge * way[k] / length;
                        p[c].normal[k] = way[k] / length;
                    }
                }
                Quad(s, p);
            }
}

typedef void (*Path)(double share, double at[3]);

/* Four turns that get no narrower. */
static void OnSpring(double t, double at[3])
{
    at[0] = 0.75 * cos(t * 8 * PI);
    at[1] = 0.75 * sin(t * 8 * PI);
    at[2] = t;
}

/* Up, and then round once and a half inwards. */
static void OnCurl(double t, double at[3])
{
    const double stem = 0.24;
    at[1] = 0;
    if (t < stem) { at[0] = 0; at[2] = t / stem * 0.62; return; }
    const double way = (t - stem) / (1 - stem), turn = way * 3.1 * PI, r = 0.44 * (1 - 0.72 * way);
    at[0] = 0.44 - r * cos(turn) - 0.44 * 0.55 * way;
    at[2] = 0.62 + r * sin(turn);
}

/* A round wire along a path. A path that is stretched when it is drawn stretches its wire too. */
static void Tube(Shapes *s, Path path, unsigned steps, unsigned around, double thick, double thin)
{
    for (unsigned i = 0; i < steps; ++i) {
        Point p[2][24];
        assert(around <= sizeof(p[0]) / sizeof(p[0][0]));
        for (unsigned end = 0; end < 2; ++end) {
            const double t = (double)(i + end) / steps, thickness = thick + (thin - thick) * t;
            double at[3], before[3], after[3], along[3];
            path(t, at);
            path(fmax(0, t - 1e-3), before);
            path(fmin(1, t + 1e-3), after);
            for (unsigned k = 0; k < 3; ++k) along[k] = after[k] - before[k];
            const double length = Length(along);
            for (unsigned k = 0; k < 3; ++k) along[k] /= length;
            /* y is never along a path of these for long; it keeps the wire from twisting. */
            double u[3] = {-along[2], 0, along[0]};
            double wide = Length(u);
            if (wide < 0.05) { u[0] = 1; u[2] = 0; wide = 1; }
            for (unsigned k = 0; k < 3; ++k) u[k] /= wide;
            const double v[3] = {along[1] * u[2] - along[2] * u[1], along[2] * u[0] - along[0] * u[2], along[0] * u[1] - along[1] * u[0]};
            for (unsigned j = 0; j < around; ++j) {
                const double a = 2 * PI * j / around;
                Point *q = &p[end][j];
                *q = (Point){.bright = 255};
                for (unsigned k = 0; k < 3; ++k) {
                    q->normal[k] = u[k] * cos(a) + v[k] * sin(a);
                    q->at[k] = at[k] + thickness * q->normal[k];
                }
            }
        }
        for (unsigned j = 0; j < around; ++j) {
            const Point q[4] = {p[0][j], p[0][(j + 1) % around], p[1][(j + 1) % around], p[1][j]};
            Quad(s, q);
        }
    }
}

/* Cloth around a head: a strip that follows the ball's curve, with a hem. */
static void Band(Shapes *s)
{
    static const Outline kBand[] = {{0.985, -0.17, 0, 200}, {1.045, -0.15, 0, 235}, {1.075, -0.02, 0, 255}, {1.02, 0.13, 0, 255}, {0.94, 0.17, 0, 215}};
    Turned(s, kBand, Count(kBand), 64, NULL);
}

/* Lightning: a flat zigzag with some depth, from 0 to 1. */
static void Bolt(Shapes *s)
{
    static const double kLine[7][3] = {     /* left, right and height */
        {-0.30, 0.30, 0}, {-0.05, 0.50, 0.36}, {-0.50, 0.14, 0.34}, {-0.42, 0.10, 0.42}, {0.02, 0.36, 0.70}, {-0.26, 0.06, 0.68}, {0.06, 0.06, 1}};
    const double depth = 0.10;
    for (unsigned i = 0; i + 1 < 7; ++i) {
        const double *a = kLine[i], *b = kLine[i + 1];
        for (int side = -1; side <= 1; side += 2) {
            const double y = side * depth;
            const Point front[4] = {{{a[0], y, a[2]}, {0, side, 0}, 255, 0}, {{a[1], y, a[2]}, {0, side, 0}, 255, 0},
                                    {{b[1], y, b[2]}, {0, side, 0}, 255, 0}, {{b[0], y, b[2]}, {0, side, 0}, 255, 0}};
            Quad(s, front);
            const unsigned k = side > 0;
            const Point rim[4] = {{{a[k], -depth, a[2]}, {side, 0, 0}, 220, 0}, {{a[k], depth, a[2]}, {side, 0, 0}, 220, 0},
                                  {{b[k], depth, b[2]}, {side, 0, 0}, 220, 0}, {{b[k], -depth, b[2]}, {side, 0, 0}, 220, 0}};
            Quad(s, rim);
        }
    }
}

const KdcPropVertex *KdcShapeVertices(KdcShapeRange ranges[KDC_SHAPES], unsigned *count)
{
    enum { ROOM = 160000 };
    static KdcPropVertex vertices[ROOM];
    static KdcShapeRange made[KDC_SHAPES];
    static Shapes s;
    if (!s.out) {
        s = (Shapes){vertices, 0, ROOM};
        for (unsigned i = 0; i < KDC_SHAPES; ++i) {
            made[i].first = s.count;
            switch ((KdcShape)i) {
            case KDC_SHAPE_SPHERE: Sphere(&s); break;
            case KDC_SHAPE_STAR: Star(&s); break;
            case KDC_SHAPE_CUP_RING: Ring(&s, 1.50, 0.42, 0.30, 12, 0, 1); break;
            case KDC_SHAPE_CUP_LIP: Ring(&s, 1.06, 0.13, 0.24, 0, 2, 2); break;
            case KDC_SHAPE_CUP_WELL: Well(&s, 2.3); break;
            case KDC_SHAPE_CUP_MOUTH: Round(&s, false); break;
            case KDC_SHAPE_RING: Ring(&s, 1, 0.05, 0.05, 0, 0, 0); break;
            case KDC_SHAPE_ROCK: Rock(&s); break;
            case KDC_SHAPE_SPIKES: Spikes(&s); break;
            case KDC_SHAPE_CANOPY: Canopy(&s); break;
            case KDC_SHAPE_ROD: Turned(&s, kRod, Count(kRod), 16, NULL); break;
            case KDC_SHAPE_FUNNEL: Funnel(&s); break;
            case KDC_SHAPE_SAUCER: Turned(&s, kSaucer, Count(kSaucer), 64, NULL); break;
            case KDC_SHAPE_WHEEL: Tyre(&s); break;
            case KDC_SHAPE_FLAME: Turned(&s, kFlame, Count(kFlame), 24, NULL); break;
            case KDC_SHAPE_SHARD: Shard(&s); break;
            case KDC_SHAPE_CUBE: Cube(&s); break;
            case KDC_SHAPE_SPRING: Tube(&s, OnSpring, 72, 10, 0.24, 0.24); break;
            case KDC_SHAPE_CURL: Tube(&s, OnCurl, 56, 12, 0.15, 0.08); break;
            case KDC_SHAPE_BAND: Band(&s); break;
            case KDC_SHAPE_BOLT: Bolt(&s); break;
            case KDC_SHAPE_CUP_RAINBOW: Ring(&s, 1.50, 0.42, 0.30, 16, 0, 3); break;
            default: Round(&s, true); break;
            }
            made[i].count = s.count - made[i].first;
        }
    }
    memcpy(ranges, made, sizeof(made));
    *count = s.count;
    return vertices;
}

/* ---- Bumpers and warps --------------------------------------------------------------- */

bool KdcRailKind(unsigned kind) { return kind >= 0x28 && kind <= 0x2d; }
bool KdcWarpKind(unsigned kind) { return kind >= 0xb0 && kind <= 0xb9; }

/* The two sides of its cell that a rail joins, as the picture on the ground does. */
static const double kRailEnds[6][2][2] = {
    {{0.5, 0}, {0.5, 1}}, {{0, 0.5}, {1, 0.5}},
    {{0, 0.5}, {0.5, 0}}, {{0, 0.5}, {0.5, 1}}, {{0.5, 1}, {1, 0.5}}, {{0.5, 0}, {1, 0.5}},
};

static void PointOnRail(const double from[3], const double along[3], const double side[3], const double top[3],
                        double way, double angle, double swell, double back, Point *out)
{
    /* Native pixels, as the ball's radius is. */
    static const double WIDE = 3.0, TALL = 3.9;
    for (unsigned k = 0; k < 3; ++k) {
        const double n = side[k] * cos(angle) / WIDE + top[k] * sin(angle) / TALL;
        out->at[k] = from[k] + along[k] * (way + back * WIDE) + swell * (side[k] * WIDE * cos(angle) + top[k] * TALL * sin(angle));
        out->normal[k] = n * swell + along[k] * back / WIDE;
    }
}

static void Rail(Shapes *s, const double a[3], const double b[3])
{
    enum { SECTION = 14, END = 5 };
    double along[3], side[3], top[3];
    for (unsigned k = 0; k < 3; ++k) along[k] = b[k] - a[k];
    const double length = Length(along);
    if (length < 1) return;
    for (unsigned k = 0; k < 3; ++k) along[k] /= length;
    const double flat = hypot(along[0], along[1]);
    if (flat < 1e-6) return;                 /* upright: no floor to lie on */
    side[0] = -along[1] / flat; side[1] = along[0] / flat; side[2] = 0;
    top[0] = along[1] * side[2] - along[2] * side[1];
    top[1] = along[2] * side[0] - along[0] * side[2];
    top[2] = along[0] * side[1] - along[1] * side[0];
    if (top[2] < 0) for (unsigned k = 0; k < 3; ++k) top[k] = -top[k];
    const unsigned before = s->count;
    /* The bar, and a round end that fits into the next one's. */
    for (unsigned ring = 0; ring < 1 + 2 * END; ++ring)
        for (unsigned j = 0; j < SECTION; ++j) {
            Point p[4];
            for (unsigned c = 0; c < 4; ++c) {
                const double angle = PI * ((j + (c > 1)) / (double)SECTION * 1.2 - 0.1);
                const unsigned next = c == 1 || c == 2;
                if (!ring) {
                    PointOnRail(a, along, side, top, next ? length : 0, angle, 1, 0, &p[c]);
                } else {
                    const bool far = ring > END;
                    const double bend = PI / 2 * ((ring - 1) % END + next) / END;
                    PointOnRail(a, along, side, top, far ? length : 0, angle, cos(bend), far ? sin(bend) : -sin(bend), &p[c]);
                }
            }
            Quad(s, p);
        }
    for (unsigned i = before; i < s->count; ++i) {
        KdcPropVertex *v = &s->out[i];
        v->color[0] = v->color[1] = v->color[2] = 255;
        v->color[3] = 0;
        v->x /= (float)KDC_CELL_LENGTH; v->y /= (float)KDC_CELL_LENGTH; v->z /= (float)KDC_STEP_LENGTH;
    }
}

const KdcPropVertex *KdcRails(const KdcCourseGeometry *geometry, unsigned *count, uint64_t *revision)
{
    static KdcPropVertex *vertices;
    static Shapes s;
    static uint64_t made, print;
    const unsigned cells = geometry->width * geometry->height;
    *count = 0;
    *revision = made;
    if (!cells || cells > KDC_GRID_CELLS) return NULL;
    const uint8_t *ram = geometry->ram;
    uint64_t now = 14695981039346656037u;
    bool any = false;
    for (unsigned i = 0; i < cells; ++i) {
        const uint8_t kind = ram[CELL_FLOOR_KINDS + i];
        const uint32_t words[4] = {kind, ram[CELL_SHAPES + i], ram[CELL_ELEVATIONS + i], geometry->width};
        for (unsigned k = 0; k < 4; ++k) now = (now ^ words[k]) * 1099511628211u;
        any |= KdcRailKind(kind);
    }
    if (!any) return NULL;
    if (!vertices && !(vertices = malloc(KDC_RAIL_VERTICES * sizeof(*vertices)))) return NULL;
    if (now != print || !made) {
        s = (Shapes){vertices, 0, KDC_RAIL_VERTICES};
        for (unsigned i = 0; i < cells; ++i) {
            const uint8_t kind = ram[CELL_FLOOR_KINDS + i];
            if (!KdcRailKind(kind)) continue;
            const unsigned x = i % geometry->width, y = i / geometry->width;
            const double (*ends)[2] = kRailEnds[kind - 0x28];
            /* A straight one bends with the ground in the middle of its cell. */
            const unsigned parts = kind < 0x2a ? 2 : 1;
            double at[3][3];
            bool sound = true;
            for (unsigned p = 0; p <= parts && sound; ++p) {
                const double share = (double)p / parts;
                const double u = ends[0][0] + (ends[1][0] - ends[0][0]) * share;
                const double v = ends[0][1] + (ends[1][1] - ends[0][1]) * share;
                double z;
                sound = KdcCourseCellHeight(geometry, x, y, u, v, &z);
                at[p][0] = (x + u) * KDC_CELL_LENGTH;
                at[p][1] = (y + v) * KDC_CELL_LENGTH;
                at[p][2] = z * KDC_STEP_LENGTH;
            }
            for (unsigned p = 0; p < parts && sound; ++p) Rail(&s, at[p], at[p + 1]);
        }
        print = now;
        ++made;
    }
    *count = s.count;
    *revision = made;
    return s.count ? vertices : NULL;
}

/* ---- The face ------------------------------------------------------------------------ */

enum { INK = 1, PICTURE_SIDE = 24 };

const uint8_t *KdcFacePicture(const uint8_t *rom, size_t rom_size)
{
    return rom && rom_size == 0x100000 ? rom + RomOffset(FACE_PICTURE) : NULL;
}

static double Soft(double inside, double width) { return fmax(0, fmin(1, 0.5 + inside / width)); }

/* 1 inside the ellipse, softened by about a texel. */
static double Ellipse(double x, double y, const double box[4])
{
    const double u = (x - box[0]) / box[2], v = (y - box[1]) / box[3], r = sqrt(u * u + v * v);
    return Soft((1 - r) * fmin(box[2], box[3]), 2.4 / KDC_FACE_SIDE);
}

bool KdcFaceDecode(const uint8_t tiles[0x120], uint8_t out[KDC_FACE_SIDE * KDC_FACE_SIDE * 4])
{
    bool ink[PICTURE_SIDE][PICTURE_SIDE] = {{false}};
    for (unsigned y = 0; y < PICTURE_SIDE; ++y)
        for (unsigned x = 0; x < PICTURE_SIDE; ++x) {
            const uint8_t *t = tiles + (y / 8 * 3 + x / 8) * 32 + y % 8 * 2;
            const unsigned bit = 7 - x % 8;
            const unsigned index = (t[0] >> bit & 1) | (t[1] >> bit & 1) << 1 | (t[16] >> bit & 1) << 2 | (t[17] >> bit & 1) << 3;
            ink[y][x] = index == INK;
        }
    /* Each connected spot becomes an ellipse of its size: middle and half sizes in pixels. */
    double spots[8][4];
    unsigned count = 0;
    double left = PICTURE_SIDE, right = 0, top = PICTURE_SIDE;
    for (unsigned y = 0; y < PICTURE_SIDE; ++y)
        for (unsigned x = 0; x < PICTURE_SIDE; ++x) {
            if (!ink[y][x]) continue;
            unsigned stack[PICTURE_SIDE * PICTURE_SIDE], used = 0, x0 = x, x1 = x, y1 = y;
            stack[used++] = y * PICTURE_SIDE + x;
            ink[y][x] = false;
            while (used) {
                const unsigned at = stack[--used], px = at % PICTURE_SIDE, py = at / PICTURE_SIDE;
                if (px < x0) x0 = px;
                if (px > x1) x1 = px;
                if (py > y1) y1 = py;
                for (unsigned n = 0; n < 9; ++n) {
                    const unsigned nx = px + n % 3 - 1, ny = py + n / 3 - 1;
                    if (nx < PICTURE_SIDE && ny < PICTURE_SIDE && ink[ny][nx]) {
                        ink[ny][nx] = false;
                        stack[used++] = ny * PICTURE_SIDE + nx;
                    }
                }
            }
            if (count == 8) return false;
            double *spot = spots[count++];
            spot[0] = (x0 + x1 + 1) / 2.0; spot[1] = (y + y1 + 1) / 2.0;
            spot[2] = (x1 - x0 + 1) / 2.0; spot[3] = (y1 - y + 1) / 2.0;
            left = fmin(left, x0); right = fmax(right, x1 + 1.0); top = fmin(top, y);
        }
    if (count < 2) return false;
    /* On the ball. The picture squeezes a face into a few pixels; here there is room for it, so it
     * is opened sideways about its middle. */
    const double middle = (left + right) / 2;
    enum { EYES = 2 };
    double eyes[EYES][4] = {{0}}, mouth[4] = {0};
    unsigned found = 0;
    for (unsigned i = 0; i < count; ++i) {
        double spot[4] = {(spots[i][0] - middle) / KDC_BALL_RADIUS * 2.0, (13.4 - spots[i][1]) / KDC_BALL_RADIUS,
                          fmax(0.075, spots[i][2] / KDC_BALL_RADIUS * 1.75), spots[i][3] / KDC_BALL_RADIUS * 1.05};
        const bool tall = spots[i][3] > spots[i][2];
        if (tall && found < EYES) memcpy(eyes[found++], spot, sizeof(spot));
        else if (!mouth[2]) {
            spot[1] -= 0.03; spot[2] *= 0.85; spot[3] = fmax(spot[3], 0.075);
            memcpy(mouth, spot, sizeof(spot));
        }
    }
    if (found != EYES) return false;
    for (unsigned y = 0; y < KDC_FACE_SIDE; ++y)
        for (unsigned x = 0; x < KDC_FACE_SIDE; ++x) {
            const double u = (x + 0.5) * 2 / KDC_FACE_SIDE - 1, v = 1 - (y + 0.5) * 2 / KDC_FACE_SIDE;
            double drawn = 0, shut = 0, blush = 0, glint = 0;
            for (unsigned e = 0; e < EYES; ++e) {
                const double *eye = eyes[e];
                drawn = fmax(drawn, Ellipse(u, v, eye));
                const double shine[4] = {eye[0], eye[1] + eye[3] * 0.48, eye[2] * 0.56, eye[3] * 0.32};
                glint = fmax(glint, Ellipse(u, v, shine));
                /* Closed: an arc that sags. */
                const double w = eye[2] * 1.9, off = (u - eye[0]) / w;
                if (fabs(off) < 1.2)
                    shut = fmax(shut, Soft(0.028 - fabs(v - (eye[1] - eye[3] * 0.35 + 0.07 * off * off)), 0.02) *
                                      Soft((1 - fabs(off)) * w, 0.03));
                const double outside = eye[0] < 0 ? -1 : 1;
                const double du = (u - eye[0] - outside * 0.21) / 0.15, dv = (v - eye[1] + eye[3] * 0.85) / 0.085;
                blush = fmax(blush, fmax(0, 1 - (du * du + dv * dv)));
            }
            if (mouth[2]) {
                const double lips = Ellipse(u, v, mouth);
                drawn = fmax(drawn, lips);
                shut = fmax(shut, lips);
            }
            uint8_t *texel = out + (y * KDC_FACE_SIDE + x) * 4;
            texel[0] = (uint8_t)lrint(255 * drawn);
            texel[1] = (uint8_t)lrint(255 * blush);
            texel[2] = (uint8_t)lrint(255 * glint);
            texel[3] = (uint8_t)lrint(255 * shut);
        }
    return true;
}

/* ---- Places -------------------------------------------------------------------------- */

void KdcPropPlace(KdcProp *prop, const double axes[9], const double origin[3])
{
    static const double metric[3] = {KDC_CELL_LENGTH, KDC_CELL_LENGTH, KDC_STEP_LENGTH};
    for (unsigned row = 0; row < 3; ++row) {
        for (unsigned k = 0; k < 3; ++k) prop->at[row * 4 + k] = (float)(axes[row * 3 + k] / metric[row]);
        prop->at[row * 4 + 3] = (float)origin[row];
    }
    /* Directions go by the cofactors, which also hold for a shape that is stretched. */
    double size = 0;
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned k = 0; k < 3; ++k) {
            const double *a = axes + (row + 1) % 3 * 3, *b = axes + (row + 2) % 3 * 3;
            const double cofactor = a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3];
            prop->normal[row * 3 + k] = (float)cofactor;
            size = fmax(size, fabs(cofactor));
        }
    for (unsigned k = 0; k < 9; ++k) prop->normal[k] /= (float)fmax(size, 1e-9);
}

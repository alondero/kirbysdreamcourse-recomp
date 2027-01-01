/* The motion, the shapes and the pictures of src/course_3d_props.c, without a GPU or a ROM. */
#include "ball_forms.h"
#include "course_3d_props.h"
#include "course_effects.h"
#include "decomp_ability_names.h"
#include "decomp_scene_memory.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const KdcBallLook kRolls = {KDC_POSE_ROLLS, false, 0, 1, KDC_FORM_PLAIN},
                         kStands = {KDC_POSE_STANDS, false, 0, 1, KDC_FORM_PLAIN};

static double Unit(const KdcBallMotion *b)
{
    return fabs(sqrt(b->turn[0] * b->turn[0] + b->turn[1] * b->turn[1] + b->turn[2] * b->turn[2] + b->turn[3] * b->turn[3]) - 1);
}

/* The angle between two attitudes. */
static double Angle(const double a[4], const double b[4])
{
    return 2 * acos(fmin(1, fabs(a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3])));
}

static double Volume(const double m[9])
{
    return m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
}

/* How long the shape is along a direction of the course. */
static double Along(const KdcBallMotion *b, double x, double y, double z)
{
    double m[9], sum = 0;
    KdcBallMatrix(b, false, m);
    for (unsigned k = 0; k < 3; ++k) sum += pow(x * m[k] + y * m[3 + k] + z * m[6 + k], 2);
    return sqrt(sum);
}

static void Rolling(void)
{
    KdcBallMotion ball = {0}, last;
    double at[3] = {100, 100, 18};
    KdcBallStep(&ball, at, &kRolls, 0.7);
    unsigned steps = 0;
    for (unsigned i = 0; i < 20000; ++i) {
        const double way[2] = {3 * cos(i * 0.013), 3 * sin(i * 0.0071)};
        last = ball;
        at[0] += way[0];
        at[1] += way[1];
        KdcBallStep(&ball, at, &kRolls, 0.7);
        assert(Unit(&ball) < 1e-6);
        assert(fabs(Angle(last.turn, ball.turn) - hypot(way[0], way[1]) / KDC_BALL_RADIUS) < 1e-6);
        ++steps;
    }
    /* The top of a ball that rolls towards +x goes towards +x. */
    memset(&ball, 0, sizeof(ball));
    double from[3] = {0, 0, 0}, to[3] = {1, 0, 0}, before[9], after[9];
    KdcBallStep(&ball, from, &kRolls, 0);
    KdcBallMatrix(&ball, true, before);
    KdcBallStep(&ball, to, &kRolls, 0);
    KdcBallMatrix(&ball, true, after);
    assert(after[2] > before[2] + 0.05);       /* its own z, up at first */
    /* In flight it goes on turning, and between two frames it is between them. */
    last = ball;
    double up[3] = {2, 0.5, 6};
    KdcBallStep(&ball, up, &kRolls, 0);
    assert(Angle(last.turn, ball.turn) > 0.1);
    KdcBallMotion half;
    KdcBallBlend(&last, &ball, 0.5, &half);
    assert(Unit(&half) < 1e-6 && fabs(Angle(last.turn, half.turn) - Angle(last.turn, ball.turn) / 2) < 1e-6);
    KdcBallBlend(&last, &ball, 1, &half);
    assert(!memcmp(&half, &ball, sizeof(ball)));
    printf("rolled %u frames\n", steps);
}

static void Squash(void)
{
    KdcBallMotion ball = {0};
    double at[3] = {0, 0, 200}, fall = 0, flattest = 1;
    KdcBallStep(&ball, at, &kRolls, 0);
    while (at[2] > 0) {
        fall += 0.3;
        at[2] = fmax(0, at[2] - fall);
        KdcBallStep(&ball, at, &kRolls, 0);
    }
    unsigned frames = 0;
    for (; frames < 90; ++frames) {
        double m[9];
        KdcBallMatrix(&ball, false, m);
        assert(fabs(Volume(m) - 1) < 1e-9);
        flattest = fmin(flattest, Along(&ball, 0, 0, 1));
        KdcBallStep(&ball, at, &kRolls, 0);
    }
    printf("landed: flattest %.3f\n", flattest);
    assert(flattest < 0.85 && flattest > 0.5);
    /* At rest it is exactly round. */
    assert(ball.squash == 0 && Along(&ball, 0, 0, 1) - 1 < 1e-12 && fabs(Along(&ball, 1, 0, 0) - 1) < 1e-12);

    /* A wall across x: flat along x, wide across it. */
    for (unsigned i = 0; i < 80; ++i) { at[0] += 4; KdcBallStep(&ball, at, &kRolls, 0); }
    assert(ball.squash == 0);
    at[0] -= 4;
    KdcBallStep(&ball, at, &kRolls, 0);
    assert(Along(&ball, 1, 0, 0) < 0.97 && Along(&ball, 0, 1, 0) > 1.01 && fabs(Along(&ball, 0, 1, 0) - Along(&ball, 0, 0, 1)) < 1e-9);

    /* Struck from rest it is drawn out along its way. */
    memset(&ball, 0, sizeof(ball));
    memset(at, 0, sizeof(at));
    KdcBallStep(&ball, at, &kRolls, 0);
    KdcBallStep(&ball, at, &kRolls, 0);
    at[1] += 5;
    KdcBallStep(&ball, at, &kRolls, 0);
    assert(Along(&ball, 0, 1, 0) > 1.03);
    /* No blow leaves the limits, and a slope is no blow. */
    for (unsigned i = 0; i < 400; ++i) {
        at[0] += i & 1 ? 50 : -50;
        KdcBallStep(&ball, at, &kRolls, 0);
        assert(ball.squash >= -0.42 && ball.squash <= 0.32 && Unit(&ball) < 1e-6);
    }
    memset(&ball, 0, sizeof(ball));
    for (unsigned i = 0; i < 100; ++i) {
        at[0] = 0.04 * i * i / 2;
        KdcBallStep(&ball, at, &kRolls, 0);
        assert(ball.squash == 0);
    }
}

static void Standing(void)
{
    KdcBallMotion ball = {0};
    double at[3] = {0, 0, 0}, m[9];
    KdcBallStep(&ball, at, &kRolls, 0);
    for (unsigned i = 0; i < 37; ++i) { at[0] += 2; at[1] += 1; KdcBallStep(&ball, at, &kRolls, 0); }
    const double heading = 1.1;
    for (unsigned i = 0; i < 90; ++i) KdcBallStep(&ball, at, &kStands, heading);
    KdcBallMatrix(&ball, false, m);
    assert(fabs(m[8] - 1) < 1e-3 && fabs(m[1] - cos(heading)) < 1e-3 && fabs(m[4] - sin(heading)) < 1e-3);
    assert(ball.legs > 0.99);
    /* A new form counts its frames from the change and gives him a jolt. */
    KdcBallLook stone = kStands;
    stone.form = KDC_FORM_STONE;
    KdcBallStep(&ball, at, &stone, 0);
    assert(ball.form == KDC_FORM_STONE && ball.left == KDC_FORM_PLAIN && ball.form_frames == 0 && ball.squash != 0);
    for (unsigned i = 0; i < 8; ++i) KdcBallStep(&ball, at, &stone, 0);
    assert(ball.form_frames == 8);
    /* A ball that is put elsewhere does not roll there. */
    at[0] += 500;
    KdcBallStep(&ball, at, &kRolls, 0);
    assert(ball.squash == 0 && ball.speed[0] == 0 && ball.form == KDC_FORM_PLAIN && ball.left == KDC_FORM_PLAIN);
}

static void Shapes(void)
{
    KdcShapeRange ranges[KDC_SHAPES];
    unsigned count, total = 0;
    const KdcPropVertex *v = KdcShapeVertices(ranges, &count);
    for (unsigned i = 0; i < KDC_SHAPES; ++i) {
        assert(ranges[i].first == total && ranges[i].count && ranges[i].count % 3 == 0);
        total += ranges[i].count;
    }
    assert(total == count);
    for (unsigned i = 0; i < count; ++i) {
        const double n = sqrt(v[i].normal[0] * v[i].normal[0] + v[i].normal[1] * v[i].normal[1] + v[i].normal[2] * v[i].normal[2]);
        assert(isfinite(v[i].x) && fabs(n - 127) < 2 && fabsf(v[i].x) < 2.5f && fabsf(v[i].y) < 2.5f && fabsf(v[i].z) < 2.5f);
    }
    const KdcShapeRange ball = ranges[KDC_SHAPE_SPHERE];
    for (unsigned i = ball.first; i < ball.first + ball.count; ++i)
        assert(fabs(v[i].x * v[i].x + v[i].y * v[i].y + v[i].z * v[i].z - 1) < 1e-5);
}

static void Pixel(uint8_t tiles[0x120], unsigned x, unsigned y, unsigned index)
{
    uint8_t *t = tiles + (y / 8 * 3 + x / 8) * 32 + y % 8 * 2;
    static const unsigned kPlane[4] = {0, 1, 16, 17};
    for (unsigned p = 0; p < 4; ++p) {
        t[kPlane[p]] &= (uint8_t)~(0x80 >> x % 8);
        if (index >> p & 1) t[kPlane[p]] |= 0x80 >> x % 8;
    }
}

static void Pictures(void)
{
    /* A made-up face: two eyes and a mouth. */
    uint8_t tiles[0x120] = {0};
    static uint8_t face[KDC_FACE_SIDE * KDC_FACE_SIDE * 4];
    assert(!KdcFaceDecode(tiles, face));
    for (unsigned y = 8; y < 12; ++y) { Pixel(tiles, 10, y, 1); Pixel(tiles, 13, y, 1); }
    Pixel(tiles, 12, 15, 1);
    assert(KdcFaceDecode(tiles, face));
    double left = 0, right = 0, low = 0;
    for (unsigned y = 0; y < KDC_FACE_SIDE; ++y)
        for (unsigned x = 0; x < KDC_FACE_SIDE; ++x) {
            const double ink = face[(y * KDC_FACE_SIDE + x) * 4] / 255.0;
            if (y > KDC_FACE_SIDE * 9 / 16) low += ink;
            else *(x < KDC_FACE_SIDE / 2 ? &left : &right) += ink;
        }
    fprintf(stderr, "face: left %.0f, right %.0f, below %.0f\n", left, right, low);
    assert(left > 40 && right > 40 && fabs(left - right) < 0.05 * left && low > 10);

    /* The balls that the game draws itself: by their size, and not with ink or as something long. */
    static uint8_t rom[0x100000];
    static uint16_t vram[0x8000];
    memset(rom, 0x55, sizeof(rom));
    for (unsigned radius = 3; radius <= 10; ++radius) {
        memset(tiles, 0, sizeof(tiles));
        for (unsigned y = 0; y < 24; ++y)
            for (unsigned x = 0; x < 24; ++x)
                if (hypot(x - 11.5, y - 11.5) < radius) Pixel(tiles, x, y, 5);
        for (unsigned i = 0; i < 144; ++i) vram[0x7c00 + i] = (uint16_t)(tiles[2 * i] | tiles[2 * i + 1] << 8);
        const KdcBallLook look = KdcBallLookOf(rom, sizeof(rom), vram, 0);
        assert(look.pose == KDC_POSE_ROLLS && fabs(look.size - radius / 6.87) < 0.12);
        assert(KdcBallLookOf(rom, sizeof(rom), vram, 2).pose == KDC_POSE_OTHER);
    }
    vram[0x7c40] = 0x00ff;
    vram[0x7c48] = 0;                           /* a row of ink */
    assert(KdcBallLookOf(rom, sizeof(rom), vram, 0).pose == KDC_POSE_OTHER);
    assert(KdcBallLookOf(rom, 0x80000, vram, 0).pose == KDC_POSE_OTHER);
    assert(KdcBallLookOf(NULL, 0, vram, 0).pose == KDC_POSE_OTHER);
}

static void Places(void)
{
    /* A stretched shape: directions stay upright on it. */
    const double axes[9] = {4, 0, 0, 0, 1, 0, 0, 0, 2}, origin[3] = {3, 5, 7};
    KdcProp prop = {0};
    KdcPropPlace(&prop, axes, origin);
    assert(fabs(prop.at[0] * KDC_CELL_LENGTH - 4) < 1e-5 && fabs(prop.at[10] * KDC_STEP_LENGTH - 2) < 1e-5);
    assert(prop.at[3] == 3 && prop.at[7] == 5 && prop.at[11] == 7);
    const double surface[3] = {prop.normal[0], prop.normal[4], prop.normal[8]}, slide[3] = {4, -1, 0};
    assert(fabs(surface[0] * slide[0] + surface[1] * slide[1]) < 1e-6 && surface[2] > 0);
}

/* Whatever the game shows, there is a solid for it. */
static void Forms(void)
{
    static const KdcBallForm of[ABILITY_COUNT_ALL] = {
        KDC_FORM_PLAIN, KDC_FORM_STONE, KDC_FORM_PARASOL, KDC_FORM_FIRE, KDC_FORM_NEEDLE, KDC_FORM_TORNADO,
        KDC_FORM_WHEEL, KDC_FORM_SPARK, KDC_FORM_JUMP, KDC_FORM_FREEZE, KDC_FORM_UFO};
    const KdcBallLook strange = {.size = 1};
    for (unsigned ability = STONE; ability < ABILITY_COUNT_ALL; ++ability) {
        /* First the ball in front of the star, then the form, which stays while its picture does.
         * For a high jump he gathers his strength all the while. */
        const bool jumps = ability == HI_JUMP;
        assert(KdcBallFormOf(&kRolls, POSE_ACTIVATING, ability, false, KDC_FORM_PLAIN, 0) == (jumps ? KDC_FORM_GATHERS : KDC_FORM_PLAIN));
        KdcBallForm form = KdcBallFormOf(&strange, POSE_ACTIVATING, ability, false, KDC_FORM_PLAIN, 20);
        assert(form == (jumps ? KDC_FORM_GATHERS : of[ability]));
        if (jumps) {
            assert(KdcBallFormOf(&strange, POSE_HI_JUMP, ability, false, form, 48) == KDC_FORM_JUMP);
            assert(KdcBallFormOf(&strange, POSE_HI_JUMP_FALLS, ability, false, KDC_FORM_JUMP, 60) == KDC_FORM_JUMP_FALLS);
            continue;
        }
        assert(KdcBallFormOf(&strange, POSE_ACTIVATING, ability, false, form, 5) == form);
        assert(KdcBallFormOf(&strange, POSE_READY, ability, false, form, 5) == form);
        assert(KdcBallFormOf(&kRolls, POSE_ROLLING, ability, false, form, 5) == KDC_FORM_PLAIN);
    }
    assert(KdcBallFormOf(&kStands, POSE_READY, SPARK, false, KDC_FORM_SPARK, 9) == KDC_FORM_SPARK);
    assert(KdcBallFormOf(&kStands, POSE_TIRED, NO_EFFECT, false, KDC_FORM_PLAIN, 0) == KDC_FORM_TIRED);
    assert(KdcBallFormOf(&kStands, POSE_READY, NO_EFFECT, true, KDC_FORM_PLAIN, 0) == KDC_FORM_TIRED);
    assert(KdcBallFormOf(&kRolls, POSE_ROLLING, NO_EFFECT, true, KDC_FORM_PLAIN, 0) == KDC_FORM_PLAIN);

    uint32_t row[16], dark[16] = {0};
    for (unsigned i = 0; i < 16; ++i) row[i] = 0xfff080a0u + i;
    KdcShapeRange ranges[KDC_SHAPES];
    unsigned corners, most = 0;
    KdcShapeVertices(ranges, &corners);
    for (unsigned form = 0; form < KDC_FORMS; ++form)
        for (unsigned character = 0; character < 4; ++character)
            for (unsigned black = 0; black < 2; ++black)
                for (unsigned frame = 0; frame < 240; frame += 7) {
                    KdcBallPart parts[KDC_BALL_PARTS];
                    const KdcBallMotion ball = {.valid = true, .turn = {1, 0, 0, 0}, .axis = {0, 0, 1}, .legs = 1, .size = 1,
                        .form = (KdcBallForm)form, .left = KDC_FORM_PARASOL, .frames = frame, .form_frames = frame, .spin = frame * 0.3};
                    const unsigned count = KdcBallParts(&ball, black ? dark : row, character, 0, parts);
                    assert(count && count < KDC_BALL_PARTS);        /* never cut short */
                    if (count > most) most = count;
                    bool faces = false;
                    for (unsigned i = 0; i < count; ++i) {
                        const KdcBallPart *p = &parts[i];
                        assert(p->shape < KDC_SHAPES && ranges[p->shape].count && p->opacity >= 0 && p->opacity <= 1);
                        assert(isfinite(Volume(p->axes)) && fabs(Volume(p->axes)) > 1e-7);
                        for (unsigned k = 0; k < 3; ++k) assert(fabs(p->place[k]) < 6);
                        faces |= p->face;
                        /* The game blacks its palette out while he changes. */
                        if (black && p->kind == KDC_PROP_SOLID)
                            for (unsigned k = 0; k < 3; ++k) assert((p->colors[k] >> 8 & 255) < 40);
                    }
                    assert(!black || !faces);
                }
    printf("forms: at most %u parts, %u corners in all\n", most, corners);
}

static double Around(double a, double b) { return fabs(remainder(a - b, 2 * 3.14159265358979)); }

/* The high jump: crouched, up like a spring, and down. Each part begins as the one before ends. */
static void HighJump(void)
{
    static const struct { KdcBallForm form; double lasts; } kParts[] = {
        {KDC_FORM_GATHERS, 48}, {KDC_FORM_JUMP, 60}, {KDC_FORM_JUMP_FALLS, 80}};
    KdcBallGesture g, last = {0};
    double lowest = 0, widest = 0;
    for (unsigned i = 0; i < 3; ++i)
        for (double t = 0; t <= kParts[i].lasts; t += 0.5) {
            assert(KdcBallGestureOf(kParts[i].form, t, &g));
            assert(g.lift >= 0 && g.legs >= 0 && g.legs <= 1 && fabs(g.squash) < 1 && fabs(g.reach) <= 1.05 && g.smile >= 0 && g.smile <= 1);
            assert(fabs(g.lift - last.lift) < 0.4 && fabs(g.squash - last.squash) < 0.2 && fabs(g.reach - last.reach) < 0.5);
            assert(fabs(g.legs - last.legs) < 0.2 && fabs(g.kick - last.kick) < 0.1 && fabs(g.smile - last.smile) < 0.3);
            assert(Around(g.flip, last.flip) < 0.3 && Around(g.twirl, last.twirl) < 0.3);
            assert(!(g.shut && g.joy));
            if (i == 0) lowest = fmin(lowest, g.squash);
            widest = fmax(widest, g.smile);
            last = g;
        }
    assert(lowest < -0.4 && widest == 1);
}

/* He leaps into the ball and out of it, and no part jumps on the way. */
static void Movements(void)
{
    static const struct { KdcBallForm form; double legs, lasts, turns; } kMoves[] = {
        {KDC_FORM_LEAPS, 0, 90, 1}, {KDC_FORM_UNROLLS, 1, 90, 1}, {KDC_FORM_RISES, 1, 90, 0}};
    for (unsigned i = 0; i < sizeof(kMoves) / sizeof(*kMoves); ++i) {
        KdcBallGesture g, last;
        double highest = 0;
        assert(KdcBallGestureOf(kMoves[i].form, 0, &last));
        assert(fabs(last.lift) < 0.05 && fabs(sin(last.flip)) < 0.05);
        for (double t = 0.5; t <= kMoves[i].lasts; t += 0.5) {
            assert(KdcBallGestureOf(kMoves[i].form, t, &g));
            assert(g.lift >= 0 && g.legs >= 0 && g.legs <= 1 && fabs(g.squash) < 1);
            assert(fabs(g.lift - last.lift) < 0.6 && fabs(g.squash - last.squash) < 0.35);
            assert(fabs(remainder(g.flip - last.flip, 2 * 3.14159265358979)) < 0.5);
            if (g.lift > highest) highest = g.lift;
            last = g;
        }
        assert(highest > 0.3 && fabs(g.lift) < 1e-6 && fabs(g.squash) < 0.02 && fabs(g.legs - kMoves[i].legs) < 0.02);
        assert(fabs(fabs(g.flip) - 2 * 3.14159265358979 * kMoves[i].turns) < 1e-6);
        assert(KdcBallFormHasParts(kMoves[i].form) || kMoves[i].form == KDC_FORM_RISES);    /* the original's limbs are hidden */
    }
    KdcBallGesture none;
    assert(!KdcBallGestureOf(KDC_FORM_PLAIN, 3, &none) && none.lift == 0 && none.flip == 0);
    assert(KdcBallFormOf(&kStands, POSE_ROLLS_UP, NO_EFFECT, false, KDC_FORM_PLAIN, 0) == KDC_FORM_LEAPS);
    assert(KdcBallFormOf(&kStands, POSE_UNROLLS, NO_EFFECT, false, KDC_FORM_LEAPS, 9) == KDC_FORM_UNROLLS);

    /* From one form to the next: what both have starts where it was. */
    uint32_t row[16];
    for (unsigned i = 0; i < 16; ++i) row[i] = 0xfff080a0u + i;
    for (unsigned form = 0; form < KDC_FORMS; ++form) {
        KdcBallPart was[KDC_BALL_PARTS], now[KDC_BALL_PARTS];
        KdcBallMotion ball = {.valid = true, .turn = {0, 0, 0, 1}, .axis = {0, 0, 1}, .legs = 1, .size = 1,
                              .form = KDC_FORM_PLAIN, .left = KDC_FORM_PLAIN, .time = 1000, .frames = 50, .form_frames = 50};
        const unsigned had = KdcBallParts(&ball, row, 0, 0, was);
        ball.form = (KdcBallForm)form;
        ball.left_time = 1000;
        ball.time = ball.form_frames = 0;
        const unsigned has = KdcBallParts(&ball, row, 0, 0, now);
        for (unsigned i = 0; i < has; ++i)
            for (unsigned k = 0; now[i].role && k < had; ++k)
                if (was[k].role == now[i].role && was[k].shape == now[i].shape)
                    for (unsigned m = 0; m < 3; ++m) assert(fabs(was[k].place[m] - now[i].place[m]) < 1e-6);
    }

    /* On the star, and in the window of the large one. */
    for (unsigned character = 0; character < 4; ++character)
        for (unsigned step = 0; step <= 40; ++step) {
            static KdcBallPart before[KDC_BALL_PARTS];
            KdcBallPart parts[KDC_BALL_PARTS];
            const double on = fmin(1, step / 10.0), inside = fmax(0, ((double)step - 20) / 20);
            const KdcBallMotion ball = {.valid = true, .form = KDC_FORM_RIDER, .left = KDC_FORM_RIDER, .time = 1000, .size = 1,
                                        .frames = 20, .form_frames = 20, .legs = 1, .reach = 1};
            const unsigned count = KdcRiderParts(&ball, row, character, 0, on, 0, inside, parts);
            assert(count && count < KDC_BALL_PARTS);
            for (unsigned i = 0; i < count; ++i) {
                assert(isfinite(Volume(parts[i].axes)));
                for (unsigned k = 0; k < 3; ++k) assert(!step || fabs(parts[i].place[k] - before[i].place[k]) < 0.45);
            }
            memcpy(before, parts, sizeof(before));
        }
}

int main(void)
{
    Rolling();
    Squash();
    Standing();
    Shapes();
    Pictures();
    Places();
    Forms();
    HighJump();
    Movements();
    puts("props ok");
    return 0;
}

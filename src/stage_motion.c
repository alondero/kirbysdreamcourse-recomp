/* How the solids of a scene move. See stage_scene.h and docs/stage-actors.md.
 *
 * The game moves a picture and changes it a few times in a second. Here each picture is only a
 * goal: springs take the body, its limbs and its height there, so that it swings through, settles,
 * and gives on a landing. Places and times stay those of the game. */
#include "stage_scene.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265f
#define RADIUS 9.0f                         /* native pixels, of a ball */
#define BALL_UP 7.5f                        /* from the place of his task to the middle of a ball */
#define GROUND_TILT 0.53f                   /* a pixel away on the floor is this high on the screen */
enum { MOVES = 64, ORDINALS = 16, RIG = sizeof(KdcActorRig) / sizeof(float), FOE_RIGHT = 32, FAR = 24,
       TYPE_LOGO = 0xc4, RIM_COLOR = 11, STUCK_RESTS = 9, LANDED_ON_HEAD = 9 };
#define CUP_SIZE 12.4f                      /* native pixels, of its hole */

_Static_assert(offsetof(KdcActorRig, worn) == (RIG - 1) * sizeof(float), "a rig is nothing but numbers that move alike");

typedef struct { float x, y, z, w; } Quat;

typedef struct {
    bool used, seen;
    uint32_t generation, id;
    KdcStageKind kind;
    KdcStagePoseKind pose;
    unsigned frames, pose_frames, form_frames, animation_frames;
    uint16_t animation, n;
    float x, y, vx, vy;                     /* the place of the task, and its way in a frame */
    float ground_x, ground_y, height, rise;     /* of his shadow; above it, and how that changes */
    Quat turn;
    float whirl[3];                         /* radians in a frame */
    float stretch, stretch_speed;
    float rig[RIG], rig_speed[RIG];
    float stride, walks;                    /* of his steps: where in it, and how much he does it */
    float yaw, spin, rate, goal, open, open_speed;
    float from_x, from_y;                   /* where it began */
    KdcBallForm form;
    uint32_t row[16];                       /* his colors, without the black ones of a flash */
    float flash;
} Move;

static Move moves[MOVES][ORDINALS];
static uint32_t last_id;
static unsigned title_frames;
static KdcStageScene last_scene;
static float cup_spin, cup_rate;            /* of the one that turned last */

void KdcStageForget(void)
{
    memset(moves, 0, sizeof(moves));
    title_frames = 0;
    cup_spin = cup_rate = 0;
    last_scene = KDC_STAGE_NO_SCENE;
}

/* ---- Turning ------------------------------------------------------------------------- */

static Quat Times(Quat a, Quat b)
{
    return (Quat){a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                  a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
static Quat Unit(Quat q)
{
    const float n = 1 / sqrtf(fmaxf(1e-12f, q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w));
    return (Quat){q.x * n, q.y * n, q.z * n, q.w * n};
}
static Quat About(float x, float y, float z, float angle)
{
    const float s = sinf(angle / 2);
    return (Quat){x * s, y * s, z * s, cosf(angle / 2)};
}
/* He looks `yaw` to the viewer's right, has gone `over` forwards, and leans `roll` to his left. */
static Quat Facing(float yaw, float over, float roll)
{
    const float h = sqrtf(0.5f);
    return Times(Times(About(0, 1, 0, yaw), (Quat){0, h, h, 0}), Times(About(0, 1, 0, -roll), About(1, 0, 0, -over)));
}

/* A turn swings towards its goal by the shorter way. */
static void Swing(Move *m, Quat goal, float stiff, float damp)
{
    const Quat back = {-m->turn.x, -m->turn.y, -m->turn.z, m->turn.w};
    Quat d = Times(goal, back);
    if (d.w < 0) d = (Quat){-d.x, -d.y, -d.z, -d.w};
    const float s = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z), angle = 2 * atan2f(s, d.w), k = s > 1e-5f ? angle / s : 2;
    const float way[3] = {d.x * k, d.y * k, d.z * k};
    for (unsigned i = 0; i < 3; ++i) m->whirl[i] += stiff * way[i] - damp * m->whirl[i];
}
static void Whirl(Move *m)
{
    const float speed = sqrtf(m->whirl[0] * m->whirl[0] + m->whirl[1] * m->whirl[1] + m->whirl[2] * m->whirl[2]);
    if (speed < 1e-5f) return;
    m->turn = Unit(Times(About(m->whirl[0] / speed, m->whirl[1] / speed, m->whirl[2] / speed, speed), m->turn));
}

/* ---- Poses --------------------------------------------------------------------------- */

typedef struct Goal {
    float over, roll;               /* radians */
    float stretch;
    KdcActorRig rig;
    KdcActorEyes eyes;
    KdcBallForm form;
    bool rolls;                     /* he turns by the way he goes */
} Goal;

static float Wave(float frames, float period) { return sinf(frames * 2 * PI / period); }

static Goal GoalOf(const Move *m, const KdcStagePose *pose)
{
    const float t = (float)m->pose_frames, n = (float)pose->n;
    Goal g = {.rig = {.legs = 1, .arm = {-0.35f, -0.35f}}, .form = KDC_FORM_PLAIN};
    KdcActorRig *r = &g.rig;
    switch (pose->kind) {
    case KDC_STAGE_BALL: r->legs = 0; g.rolls = true; break;
    case KDC_STAGE_SQUASHED: r->legs = 0; g.stretch = -0.48f; break;
    case KDC_STAGE_HURT:
        r->legs = 0.9f; g.rolls = true; g.eyes = KDC_EYES_DIZZY;
        r->arm[0] = 0.45f + 0.35f * Wave(t, 9); r->arm[1] = 0.45f - 0.35f * Wave(t, 9);
        r->foot_fore[0] = 0.25f * Wave(t, 11); r->foot_fore[1] = -r->foot_fore[0];
        break;
    case KDC_STAGE_STANDS: case KDC_STAGE_STEPS: case KDC_STAGE_WALKS:
        /* He breathes. */
        g.stretch = 0.022f * Wave((float)m->frames, 74);
        break;
    case KDC_STAGE_FLIPS:
        if (!pose->n) { r->arm[0] = r->arm[1] = 0.85f; r->smile = 0.9f; g.stretch = 0.10f; r->foot_tip[0] = r->foot_tip[1] = -0.35f; }
        else if (pose->n < 6) {
            /* Rolled up tight, and opening in time to come down on his feet. */
            const float opens = pose->n == 5 ? fminf(1, t / 10) : 0;
            g.over = pose->n * PI / 3 + opens * 0.9f;
            r->legs = 0.45f + 0.5f * opens;
            r->arm[0] = r->arm[1] = 0.1f + 0.45f * opens;
            r->arm_fore[0] = r->arm_fore[1] = 0.45f * (1 - opens);
            r->foot_fore[0] = r->foot_fore[1] = 0.22f * (1 - opens);
            r->smile = 0.5f * opens;
        } else { g.stretch = -0.26f; r->arm[0] = r->arm[1] = -0.10f; r->arm_fore[0] = r->arm_fore[1] = 0.15f; g.over = 0.16f; }
        break;
    case KDC_STAGE_CHEERS: {
        /* One hand up, tilted over, and bouncing with the music for as long as he is asked to. */
        const float beat = fabsf(Wave(t, 64));
        g.roll = 0.24f + 0.05f * Wave(t, 64);
        r->arm[0] = -0.15f; r->arm[1] = 0.95f + 0.16f * Wave(t, 16) * expf(-t * 0.02f);
        r->smile = 1;
        if (t > 20 && ((unsigned)t / 32) % 3 == 1) g.eyes = KDC_EYES_JOY;
        r->foot_up[1] = 0.10f; r->foot_tip[1] = 0.35f;
        g.stretch = t > 14 ? 0.055f * (beat - 0.5f) : 0;
        break;
    }
    case KDC_STAGE_LEANS: g.over = -0.34f; r->arm[0] = -0.1f; r->arm[1] = 0.9f; r->foot_tip[0] = r->foot_tip[1] = 0.25f; break;
    case KDC_STAGE_DUCKS: g.stretch = -0.24f; r->arm[0] = r->arm[1] = -0.25f; g.over = 0.14f; break;
    case KDC_STAGE_STRETCHES: g.stretch = 0.20f; r->arm[0] = r->arm[1] = 1; r->smile = 0.8f; r->foot_tip[0] = r->foot_tip[1] = -0.5f; break;
    case KDC_STAGE_CROUCHES: g.stretch = -0.22f; g.over = 0.12f; r->arm[0] = r->arm[1] = -0.15f; r->arm_fore[0] = r->arm_fore[1] = -0.3f; break;
    case KDC_STAGE_ARMS_UP:
        r->arm[0] = 0.92f + 0.05f * Wave(t, 12); r->arm[1] = 0.92f - 0.05f * Wave(t, 12);
        r->smile = 1; g.stretch = 0.08f; g.eyes = KDC_EYES_JOY;
        break;
    case KDC_STAGE_SWAYS:
        g.roll = pose->n ? -0.26f : 0.26f;
        r->arm[pose->n ? 1 : 0] = -0.2f; r->arm[pose->n ? 0 : 1] = 0.8f;
        r->smile = 0.8f;
        break;
    case KDC_STAGE_TWIRLS:
        r->arm[0] = r->arm[1] = 0.28f; r->smile = 0.8f; g.stretch = 0.07f;
        r->foot_up[1] = 0.22f; r->foot_tip[0] = -0.3f;
        break;
    case KDC_STAGE_STARES:
        g.eyes = KDC_EYES_DIZZY; g.roll = n * PI / 4;
        r->arm[0] = 0.55f + 0.3f * Wave(t, 8); r->arm[1] = 0.55f - 0.3f * Wave(t, 8);
        break;
    case KDC_STAGE_DAZED:
        g.eyes = KDC_EYES_DIZZY; r->arm[0] = 0.2f; r->arm[1] = 0.2f; g.roll = 0.16f * Wave((float)m->frames, 22);
        break;
    case KDC_STAGE_WAVES:
        /* Somebody up there is to see it: both arms, and on his toes. */
        r->arm[0] = r->arm[1] = pose->n ? 0.95f : 0.05f;
        r->smile = 0.9f; g.stretch = pose->n ? 0.14f : -0.12f;
        r->foot_tip[0] = r->foot_tip[1] = pose->n ? -0.4f : 0;
        break;
    case KDC_STAGE_LIES: g.over = PI / 2 * 0.9f; r->arm[0] = r->arm[1] = 0.25f; g.eyes = KDC_EYES_SHUT; g.stretch = 0.02f * Wave(t, 50); break;
    case KDC_STAGE_GETS_UP: g.over = 0.75f; r->arm[0] = r->arm[1] = -0.3f; r->arm_fore[0] = r->arm_fore[1] = 0.6f; g.eyes = KDC_EYES_SHUT; break;
    case KDC_STAGE_REACHES: g.over = 0.14f; r->arm[0] = r->arm[1] = 0.1f; r->arm_fore[0] = r->arm_fore[1] = 1; break;
    case KDC_STAGE_TIRED: g.form = KDC_FORM_TIRED; break;
    case KDC_STAGE_FLATTENED: g.form = KDC_FORM_FLAT; break;
    case KDC_STAGE_TUMBLES: g.over = -2 * PI / 3 * n; r->arm[0] = r->arm[1] = 0.8f; r->smile = 0.6f; break;
    case KDC_STAGE_RIDES: g.form = KDC_FORM_RIDER; break;
    case KDC_STAGE_STUCK: {
        const float kicks = pose->n == STUCK_RESTS ? 0.16f : 1;
        /* His head is in the ground, and his feet paddle. */
        g.over = PI - 0.30f + 0.10f * kicks * Wave(t, 13); g.roll = 0.10f * kicks * Wave(t, 21);
        r->arm[0] = -0.5f - 0.25f * Wave(t, 15); r->arm[1] = -0.5f + 0.25f * Wave(t, 15);
        r->foot_fore[0] = 0.34f * kicks * Wave(t, 12); r->foot_fore[1] = -r->foot_fore[0];
        r->foot_tip[0] = 0.5f * kicks * Wave(t, 12); r->foot_tip[1] = -r->foot_tip[0];
        break;
    }
    case KDC_STAGE_PARASOL:
        r->arm[0] = r->arm[1] = 0.84f; r->arm_fore[0] = 0.15f; r->arm_fore[1] = 0.15f;
        g.roll = pose->n ? 0.20f * Wave((float)m->frames, 84) : 0;
        r->foot_fore[0] = 0.10f * Wave((float)m->frames, 42); r->foot_fore[1] = -r->foot_fore[0];
        r->foot_tip[0] = r->foot_tip[1] = -0.25f;
        r->smile = 0.5f;
        break;
    case KDC_STAGE_UFO: g.form = KDC_FORM_UFO; break;
    case KDC_STAGE_TORNADO: g.form = KDC_FORM_TORNADO; break;
    case KDC_STAGE_FIRE: g.form = KDC_FORM_FIRE; break;
    case KDC_STAGE_BURNS: case KDC_STAGE_SHOCKED:
        g.form = KDC_FORM_SPARK; g.eyes = KDC_EYES_DIZZY;
        break;
    case KDC_STAGE_NEEDLES: g.form = KDC_FORM_NEEDLE; break;
    case KDC_STAGE_STONE: g.form = KDC_FORM_STONE; break;
    case KDC_STAGE_WHEEL: g.form = KDC_FORM_WHEEL; break;
    default: break;
    }
    return g;
}

/* ---- One Kirby ------------------------------------------------------------------------ */

static bool Strides(KdcStagePoseKind kind) { return kind == KDC_STAGE_STANDS || kind == KDC_STAGE_STEPS || kind == KDC_STAGE_WALKS; }

/* The shadow under him tells how high he is. The game gives the two no link. */
static const KdcStageActor *ShadowOf(const KdcStageShot *shot, const KdcStageActor *a)
{
    const KdcStageActor *best = NULL;
    float least = 9;
    for (unsigned i = 0; i < shot->count; ++i) {
        const KdcStageActor *s = &shot->actor[i];
        if (s->kind != KDC_STAGE_SHADOW || s->from.x < a->from.x - 8 || s->from.x > a->from.x + 8 || s->from.y < a->from.y - 6) continue;
        if (s->box[2] - s->box[0] > 20) continue;
        const float away = fabsf((float)(s->from.x - a->from.x)) + 0.02f * (float)(s->from.y - a->from.y);
        if (away < least) { least = away; best = s; }
    }
    return best;
}

static void StepKirby(const KdcStageShot *shot, const KdcStageActor *a, Move *m, KdcStageItem *out)
{
    const bool born = !m->frames;
    KdcStagePose pose = a->pose;
    if (!pose.kind) {
        /* He goes off to the next hole with his back to us; or he comes out of the cup in a saucer. */
        const bool thrown = a->from.layout == KDC_STAGE_THROWN_OUT || a->from.layout == KDC_STAGE_THROWN_OUT_2;
        pose.kind = a->from.layouts == 0xb341 || a->from.layout == KDC_STAGE_IN_SAUCER ? KDC_STAGE_UFO : thrown ? KDC_STAGE_STARES : KDC_STAGE_STANDS;
        pose.yaw = pose.kind == KDC_STAGE_STANDS ? 1.75f : 0;
    }
    const KdcStageActor *shadow = ShadowOf(shot, a);
    /* The loser of a match has come down on his head: the game keeps a picture of a somersault for that. */
    if (pose.kind == KDC_STAGE_FLIPS && pose.n == 2 && shadow && m->frames && m->vy == 0 && shadow->from.y - a->from.y < LANDED_ON_HEAD) pose.kind = KDC_STAGE_STUCK, pose.n = STUCK_RESTS, pose.yaw = pose.yaw < 0 ? -2.36f : 2.36f;
    const KdcStagePoseKind before = m->pose;
    if (born || pose.kind != m->pose || pose.n != m->n) {
        if (pose.kind != m->pose) m->pose_frames = 0;
        else if (pose.kind == KDC_STAGE_FLIPS) m->pose_frames = 0;
    }
    m->pose = pose.kind;
    m->n = pose.n;
    const float ground_x = shadow ? shadow->from.x : a->from.x, ground_y = shadow ? shadow->from.y - 2 : a->from.y;
    const float height = shadow ? fmaxf(0, ground_y - a->from.y) : 0;
    const bool jump_cut = born || fabsf(m->vx) + fabsf(m->vy) > FAR;
    const float over_x = jump_cut || fabsf(ground_x - m->ground_x) > FAR ? 0 : ground_x - m->ground_x;
    const float over_y = jump_cut || fabsf(ground_y - m->ground_y) > FAR ? 0 : (ground_y - m->ground_y) / GROUND_TILT;
    const float rise = jump_cut || !shadow ? 0 : height - m->height, rose = m->rise;
    m->ground_x = ground_x; m->ground_y = ground_y; m->height = height; m->rise = rise;
    const bool grounded = height < 1.5f;

    const Goal g = GoalOf(m, &pose);
    if (g.form != m->form) { m->form = g.form; m->form_frames = 0; m->stretch_speed += born ? 0 : 0.14f; }

    /* Turning. */
    const float speed = sqrtf(over_x * over_x + over_y * over_y);
    Quat goal = Facing(pose.yaw, g.over, g.roll);
    if (g.form == KDC_FORM_FIRE) {
        /* He flies where he goes, a little to the viewer. */
        const float yaw = atan2f(m->vx, fmaxf(0.4f * fabsf(m->vx), 0.3f)), dive = atan2f(m->vy, fmaxf(0.5f, fabsf(m->vx)));
        goal = Facing(fabsf(m->vx) + fabsf(m->vy) < 0.2f ? pose.yaw : yaw, dive, 0);
    } else if (g.form == KDC_FORM_UFO) goal = Facing(0, 0.06f, 0.11f * m->vx);
    else if (g.form == KDC_FORM_WHEEL) goal = Facing(speed > 0.3f ? atan2f(over_x, over_y) : pose.yaw, 0, 0);
    else if (g.form == KDC_FORM_STONE || g.form == KDC_FORM_TORNADO || g.form == KDC_FORM_SPARK) goal = Facing(0, 0, g.form == KDC_FORM_SPARK ? 0.08f * Wave((float)m->frames, 5) : 0);
    else if (g.form == KDC_FORM_RIDER) goal = Facing(0, 0, 0);
    if (born) { m->turn = goal; memset(m->whirl, 0, sizeof(m->whirl)); }
    if ((g.rolls || g.form == KDC_FORM_NEEDLE) && speed + fabsf(rise) > 0.12f) {
        /* Rolling, by the ground he covers; through the air he goes on as he left it. */
        const float roll[3] = {over_y / RADIUS, 0, -over_x / RADIUS}, grip = grounded ? 0.55f : speed > 0.3f ? 0.12f : 0.02f;
        for (unsigned k = 0; k < 3; ++k) m->whirl[k] += (roll[k] - m->whirl[k]) * grip;
    } else if (g.rolls) Swing(m, goal, 0.05f, 0.34f);
    else Swing(m, goal, pose.kind == KDC_STAGE_CHEERS ? 0.16f : 0.26f, pose.kind == KDC_STAGE_CHEERS ? 0.42f : 0.66f);
    Whirl(m);

    /* His height: long in flight, flat where he lands, and then it swings out. */
    float length = g.stretch;
    if (!grounded) length += fminf(0.14f, 0.030f * fabsf(rise));
    if (rose < -0.8f && grounded && m->pose_frames + m->frames) m->stretch_speed -= fminf(0.13f, 0.040f * -rose);
    if (before == KDC_STAGE_BALL && pose.kind != KDC_STAGE_BALL && !born) m->stretch_speed += 0.07f;
    if (before != pose.kind && pose.kind == KDC_STAGE_BALL && !born) m->stretch_speed -= 0.06f;
    m->stretch_speed += 0.30f * (length - m->stretch) - 0.36f * m->stretch_speed;
    m->stretch += m->stretch_speed;
    m->stretch = fmaxf(-0.42f, fminf(0.30f, m->stretch));
    if (born) { m->stretch = g.stretch; m->stretch_speed = 0; }

    /* Steps, as long as the way he goes. */
    KdcActorRig rig = g.rig;
    const bool strides = Strides(pose.kind) && grounded;
    const float pace = strides ? fminf(1, speed / 0.7f) : 0, marks = strides && pose.kind != KDC_STAGE_STANDS && speed < 0.15f ? 0.5f : 0;
    m->walks += (fmaxf(pace, marks) - m->walks) * 0.30f;
    m->stride += marks > pace ? 0.30f : fminf(0.62f, speed * 2 * PI / 15);
    float bob = 0;
    if (Strides(pose.kind)) {
        const float w = m->walks, s = sinf(m->stride), c = cosf(m->stride);
        for (unsigned i = 0; i < 2; ++i) {
            const float side = i ? -1 : 1;
            rig.foot_fore[i] = 0.40f * side * s * w;
            rig.foot_up[i] = 0.26f * fmaxf(0, side * c) * w;
            rig.foot_tip[i] = (-0.50f * fmaxf(0, -side * s) + 0.35f * fmaxf(0, side * s)) * w;
            rig.arm_fore[i] = -0.55f * side * s * w;
            rig.arm[i] += 0.12f * w;
        }
        bob = (0.10f * fabsf(s) - 0.04f) * w;
        rig.legs = 1;
    }
    /* What hangs loose stays behind: up as he falls, down as he rises. */
    const float drag = grounded ? 0 : fmaxf(-0.5f, fminf(0.5f, -0.13f * rise));
    if (g.form == KDC_FORM_PLAIN && pose.kind != KDC_STAGE_PARASOL) { rig.arm[0] += drag; rig.arm[1] += drag; }
    rig.worn = fmaxf(-0.5f, fminf(0.5f, 0.10f * speed - 0.12f * m->stretch_speed * 4 + 0.3f * m->whirl[1]));
    float want[RIG];
    memcpy(want, &rig, sizeof(want));
    for (unsigned k = 0; k < RIG; ++k) {
        const bool walks = Strides(pose.kind) && m->walks > 0.3f;
        m->rig_speed[k] += (walks ? 0.55f : 0.30f) * (want[k] - m->rig[k]) - (walks ? 0.95f : 0.56f) * m->rig_speed[k];
        m->rig[k] += m->rig_speed[k];
        if (born) { m->rig[k] = want[k]; m->rig_speed[k] = 0; }
    }
    m->spin += g.form == KDC_FORM_WHEEL ? fmaxf(0.10f, speed) / RADIUS * 1.15f : g.form == KDC_FORM_TORNADO ? 0.46f : 0.05f;

    /* Where the game blackens him for a moment, he lights up. */
    const uint32_t skin = a->row[5] | a->row[4];
    const bool flashes = (skin >> 16 & 255) < 40 && (skin >> 8 & 255) < 40 && (skin & 255) < 40 && m->row[5];
    if (!flashes) memcpy(m->row, a->row, sizeof(m->row));
    m->flash = flashes ? 1 : m->flash * 0.72f;
    memcpy(out->row, m->row, sizeof(out->row));
    out->rock = m->flash;
    out->form = (uint16_t)g.form;
    out->frames = (uint16_t)m->form_frames;
    out->grounded = grounded;
    out->look = (uint8_t)pose.kind;
    const unsigned blink = (m->frames + 70u * a->player) % 190;
    out->eyes = (uint8_t)(g.eyes == KDC_EYES_OPEN && Strides(pose.kind) && (blink < 6 || (blink > 12 && blink < 17)) ? KDC_EYES_SHUT : g.eyes);
    out->body.turn[0] = m->turn.x; out->body.turn[1] = m->turn.y; out->body.turn[2] = m->turn.z; out->body.turn[3] = m->turn.w;
    out->body.stretch = m->stretch;
    memcpy(&out->body.rig, m->rig, sizeof(m->rig));
    out->body.rig.legs = fmaxf(0, fminf(1.1f, out->body.rig.legs));
    out->body.rig.smile = fmaxf(0, fminf(1, out->body.rig.smile));
    out->spin = m->spin;
    /* Into a cup: the game draws the floor over him from then on. */
    bool sinks = false;
    for (const KdcStageActor *cup = a + 1; cup < shot->actor + shot->count; ++cup)
        if (cup->kind == KDC_STAGE_CUP && fabsf((float)(cup->from.x + FOE_RIGHT - a->from.x)) < 18 && abs(cup->from.y - a->from.y) < 40) {
            sinks = true;
            out->hole_x = (float)cup->from.x + FOE_RIGHT;
            out->hole_y = cup->from.y;
            out->hole_r = CUP_SIZE;
        }
    /* A saucer is wider than the hole: it unfolds when it is out. */
    const float whole = sinks && g.form == KDC_FORM_UFO ? 0.70f : 1;
    m->goal = born ? whole : m->goal + (whole - m->goal) * 0.22f;
    out->size = RADIUS * m->goal;
    /* From the floor to his middle: a ball lies on it, and his feet lift him. */
    const float legs = fminf(1, m->rig[0]), flat = fminf(0, m->stretch);
    const bool upright = g.form != KDC_FORM_PLAIN || !g.rolls;
    out->y -= BALL_UP + (upright ? 1.4f * legs : 0) + bob * RADIUS - RADIUS * 0.95f * (1 - expf(flat)) * (grounded ? 1 : 0.3f);
    if (pose.kind == KDC_STAGE_STUCK && height < LANDED_ON_HEAD) out->y += height + 1;
    out->open = height;
}

/* ---- All the others ------------------------------------------------------------------ */

static float Spring(float *at, float *speed, float goal, float stiff, float damp)
{
    *speed += stiff * (goal - *at) - damp * *speed;
    return *at += *speed;
}

static void StepStar(Move *m, KdcStageItem *out)
{
    /* Eight pictures for half a turn. Between two of them it goes on at the same pace. */
    const float step = PI / 8;
    const unsigned now = out->look;
    if (!m->frames) { m->goal = m->spin = (float)now * step; m->rate = 0.10f; m->n = (uint16_t)now; m->animation_frames = 0; }
    ++m->animation_frames;
    if (now != m->n) {
        const int ahead = (int)((now - m->n) & 7), way = ahead > 4 ? ahead - 8 : ahead;
        m->goal += (float)way * step;
        const float rate = (float)way * step / (float)m->animation_frames;
        m->rate += (rate - m->rate) * (fabsf(rate) > fabsf(m->rate) ? 1 : 0.5f);
        m->n = (uint16_t)now;
        m->animation_frames = 0;
    }
    if (m->animation_frames > 24) m->rate *= 0.9f;
    m->spin += m->rate + (m->goal - m->spin) * 0.06f;
    Spring(&m->open, &m->open_speed, 1, 0.16f, 0.34f);
    out->turn = m->spin;
    out->open = m->open;
    out->y += -12.5f + 1.5f * Wave((float)m->frames + 3.1f * out->x, 92);
    out->x += FOE_RIGHT;
    out->size = 9.5f;
}

/* The colors of a rim go round in four places of its row: white and blue, or all of a rainbow. */
static bool PlayedOut(const uint32_t row[16])
{
    for (unsigned i = RIM_COLOR; i < RIM_COLOR + 4; ++i) if ((row[i] >> 16 & 255) > (row[i] & 255) + 60) return true;
    return false;
}
static bool IsRimOf(const KdcStageActor *rim, const KdcStageActor *cup)
{
    return rim->kind == KDC_STAGE_CUP_RIM && abs(rim->from.x - cup->from.x) < 4 && abs(rim->from.y - cup->from.y) < 8;
}

static void StepCup(Move *m, KdcStageItem *out)
{
    /* Somebody has holed out: it gives him a whirl. */
    if (out->rainbow && !m->n) { m->rate = 0.30f; m->open_speed += 0.10f; }
    m->n = out->rainbow;
    m->rate += ((out->rainbow ? 0.055f : 0.012f) - m->rate) * 0.045f;
    m->spin += m->rate;
    cup_spin = m->spin;
    cup_rate = m->rate;
    out->open = fmaxf(0, m->open);
    out->turn = m->spin;
    out->x += FOE_RIGHT;
    out->size = CUP_SIZE;
    out->vivid = 0x1838d8;
}

static void StepItem(const KdcStageShot *shot, const KdcStageActor *a, Move *m, KdcStageItem *out)
{
    const float middle_x = (a->box[0] + a->box[2]) / 2, middle_y = (a->box[1] + a->box[3]) / 2;
    const float t = (float)m->frames;
    out->look = (uint8_t)a->from.animation;
    switch (a->kind) {
    case KDC_STAGE_KIRBY: StepKirby(shot, a, m, out); break;
    case KDC_STAGE_SHADOW: {
        out->x = middle_x;
        out->y = middle_y;
        out->size = (a->box[2] - a->box[0]) / 2;
        /* Smaller and softer under somebody high up. */
        float height = 0;
        for (unsigned i = 0; i < shot->count; ++i) {
            const KdcStageActor *k = &shot->actor[i];
            if (k->kind == KDC_STAGE_KIRBY && ShadowOf(shot, k) == a) height = fmaxf(0, (float)(a->from.y - 2 - k->from.y));
        }
        m->rate += ((m->frames ? height : m->rate) - m->rate) * (m->frames ? 0.5f : 1);
        out->open = height;
        out->alpha = 0.62f / (1 + height * 0.014f);
        out->size *= (a->box[2] - a->box[0] < 20 ? 1.18f : 1.05f) * (1 + height * 0.0022f);
        break;
    }
    case KDC_STAGE_STAR: StepStar(m, out); break;
    case KDC_STAGE_CHIP:
        out->x = middle_x;
        out->y = middle_y;
        if (!m->frames) { m->rate = (m->id & 1 ? 1.0f : -1.0f) * (0.13f + 0.02f * (float)(m->id % 5)); m->spin = (float)(m->id % 7); }
        m->spin += m->rate;
        m->open += (1 - m->open) * 0.35f;
        out->turn = 0.9f * sinf(m->spin * 0.9f);
        out->rock = m->spin;
        /* By the largest of its pictures, so that it does not pump. */
        m->goal = fmaxf(m->goal, fmaxf(a->box[2] - a->box[0], a->box[3] - a->box[1]) / 2);
        out->size = m->goal * 1.05f * m->open;
        break;
    case KDC_STAGE_GLINT:
        out->x = middle_x;
        out->y = middle_y;
        m->goal = fmaxf(m->goal, fmaxf(a->box[2] - a->box[0], a->box[3] - a->box[1]) / 2);
        out->size = m->goal * (1.15f + 0.35f * Wave(t, 9));
        out->rock = 0.25f * Wave(t, 23);
        break;
    case KDC_STAGE_CUP:
        /* It springs open under the whirl. */
        if (m->frames > 14) Spring(&m->open, &m->open_speed, 1, 0.13f, 0.27f);
        if (m->frames == 14) m->rate = 0.42f;
        for (unsigned i = 0; i < shot->count; ++i) if (IsRimOf(&shot->actor[i], a)) out->rainbow = PlayedOut(shot->actor[i].row);
        StepCup(m, out);
        break;
    case KDC_STAGE_CUP_RIM:
        for (unsigned i = 0; i < shot->count; ++i) if (shot->actor[i].kind == KDC_STAGE_CUP && IsRimOf(a, &shot->actor[i])) out->kind = KDC_STAGE_NOTHING;
        if (out->kind == KDC_STAGE_NOTHING) { m->pose_frames = 0; break; }
        /* It goes on turning where the other task has left it. */
        if (m->pose_frames <= 1) { m->spin = cup_spin; m->rate = cup_rate; m->n = PlayedOut(a->row); }
        m->open = 1;
        out->kind = KDC_STAGE_CUP;
        out->rainbow = PlayedOut(a->row);
        StepCup(m, out);
        break;
    case KDC_STAGE_SAUCER:
        /* With him in it he is drawn with it. */
        for (unsigned i = 0; i < shot->count; ++i)
            if (shot->actor[i].from.layout == KDC_STAGE_IN_SAUCER && abs(shot->actor[i].from.x - a->from.x) < 12 && abs(shot->actor[i].from.y - a->from.y) < 12) out->kind = KDC_STAGE_NOTHING;
        out->size = RADIUS;
        out->y -= 8;
        m->spin += 0.10f;
        out->spin = m->spin;
        m->rate += (fmaxf(-0.5f, fminf(0.5f, 0.09f * m->vx)) - m->rate) * 0.25f;
        out->rock = m->rate;
        out->age = t;
        break;
    case KDC_STAGE_CUP_HOLE:
        if (m->frames > 14) Spring(&m->open, &m->open_speed, 1, 0.13f, 0.27f);
        out->open = fmaxf(0, m->open);
        out->x += FOE_RIGHT;
        out->size = CUP_SIZE;
        break;
    case KDC_STAGE_CUP_BORN:
        out->x += FOE_RIGHT;
        out->size = 8;
        out->turn = t * 0.5f;
        break;
    case KDC_STAGE_POOF:
        if (!m->frames) { m->from_x = a->from.x + FOE_RIGHT; m->from_y = a->from.y - 9.0f; }
        out->x = m->from_x;
        out->y = m->from_y;
        out->age = t;
        break;
    case KDC_STAGE_AWAKES: case KDC_STAGE_IMPACT: case KDC_STAGE_FLASH: case KDC_STAGE_BOLT: case KDC_STAGE_WIND: case KDC_STAGE_DOT: case KDC_STAGE_SCATTER:
        out->x = a->kind == KDC_STAGE_AWAKES || a->kind == KDC_STAGE_SCATTER ? a->from.x : middle_x;
        out->y = a->kind == KDC_STAGE_AWAKES ? a->from.y - 7.0f : a->kind == KDC_STAGE_SCATTER ? a->from.y - 20.0f : middle_y;
        out->size = fmaxf(a->box[2] - a->box[0], a->box[3] - a->box[1]) / 2;
        out->age = t;
        out->rock = (float)(m->id * 37 % 63) * 0.1f;
        break;
    case KDC_STAGE_SMOKE: case KDC_STAGE_FLAME:
        out->x = middle_x;
        out->y = middle_y;
        out->size = a->kind == KDC_STAGE_SMOKE ? 4.6f : 9;
        out->age = t;
        out->rock = (float)(m->id * 37 % 63) * 0.1f;
        break;
    case KDC_STAGE_DIZZY: out->age = t; out->spin = t * 0.135f; break;
    case KDC_STAGE_PARASOL_ONLY: {
        const bool opens = a->from.animation != 0;
        Spring(&m->open, &m->open_speed, opens ? 1 : 0.12f, 0.16f, 0.30f);
        out->open = fmaxf(0, m->open);
        /* It leans with him and is a little late. */
        m->spin += m->rate += (0.20f * Wave(t, 84) * (opens ? 1 : 0) - m->spin) * 0.06f - 0.3f * m->rate;
        out->rock = m->spin;
        out->size = RADIUS;
        break;
    }
    case KDC_STAGE_CHARM: {
        /* A ball of light that leaps: flat, long, round, flat, and then a star. */
        static const float kHigh[8] = {-0.16f, 0.42f, 0.08f, -0.42f, 0.05f, 0.10f, 0.30f, 0};
        Spring(&m->open, &m->open_speed, kHigh[a->from.animation & 7], 0.45f, 0.55f);
        out->open = m->open;
        out->x = middle_x;
        out->y = middle_y;
        out->size = 9.5f;
        out->age = t;
        break;
    }
    case KDC_STAGE_WARP:
        Spring(&m->open, &m->open_speed, 1, 0.20f, 0.34f);
        out->x = middle_x;
        out->y = middle_y;
        out->open = fmaxf(0.1f, m->open);
        out->size = 17;
        m->spin += 0.9f * expf(-t * 0.10f);
        out->turn = m->spin + 0.25f * Wave(t, 70);
        out->rock = -0.05f * m->vx;
        break;
    case KDC_STAGE_WINDOW:
        out->x = middle_x;
        out->y = a->box[1] + 31;
        out->size = 31;
        /* Who looks out of it is drawn by the same task. */
        for (unsigned i = 0; i < shot->count; ++i)
            if (shot->actor[i].from.slot == a->from.slot && shot->actor[i].kind == KDC_STAGE_NOTHING) {
                memcpy(out->row, shot->actor[i].row, sizeof(out->row));
                out->player = shot->actor[i].player;
            }
        out->turn = 0.16f * Wave(t, 75);
        out->rock = 0.07f * Wave(t, 90);
        out->age = t;
        break;
    default:
        /* Pictures give when the game changes them, as if they drew a breath. */
        if (!m->frames) m->open = 0;
        if (a->from.layout != m->n && m->frames && m->animation_frames > 20) { m->open_speed += 0.035f; }
        m->animation_frames = a->from.layout != m->n ? 0 : m->animation_frames + 1;
        m->n = a->from.layout;
        Spring(&m->open, &m->open_speed, 0, 0.25f, 0.24f);
        out->open = m->open;
        out->age = a->box[3];
        out->size = 1;
        break;
    }
}

void KdcStageStep(const KdcStageShot *shot, KdcStageFrame *out)
{
    if (shot->scene != last_scene) KdcStageForget();
    last_scene = shot->scene;
    out->scene = shot->scene;
    out->light = shot->light;
    out->tint = shot->tint;
    memcpy(out->title, shot->title, sizeof(out->title));
    if (shot->light > 0) ++title_frames;
    out->title_age = (float)title_frames;
    out->count = 0;
    for (unsigned i = 0; i < MOVES; ++i) for (unsigned k = 0; k < ORDINALS; ++k) moves[i][k].seen = false;
    for (unsigned i = 0; i < shot->count; ++i) {
        const KdcStageActor *a = &shot->actor[i];
        if (a->kind == KDC_STAGE_NOTHING || a->from.slot < 0 || a->from.slot / 2 >= MOVES || a->ordinal >= ORDINALS) continue;
        Move *m = &moves[a->from.slot / 2][a->ordinal];
        /* Another kind in the same place is another thing; but a Kirby is the same one in any pose. */
        if (!m->used || m->generation != a->from.generation || m->kind != a->kind) {
            memset(m, 0, sizeof(*m));
            m->used = true;
            m->generation = a->from.generation;
            m->kind = a->kind;
            m->id = ++last_id;
            m->x = a->from.x;
            m->y = a->from.y;
        }
        m->seen = true;
        m->vx = a->from.x - m->x;
        m->vy = a->from.y - m->y;
        if (fabsf(m->vx) + fabsf(m->vy) > FAR) { m->id = ++last_id; m->frames = 0; }
        m->x = a->from.x;
        m->y = a->from.y;
        KdcStageItem *item = &out->item[out->count++];
        memset(item, 0, sizeof(*item));
        item->id = m->id;
        item->kind = (uint16_t)a->kind;
        item->player = a->player;
        item->x = a->from.x;
        item->y = a->from.y;
        item->alpha = 1;
        item->frames = (uint16_t)m->frames;
        memcpy(item->row, a->row, sizeof(item->row));
        item->light = a->light;
        item->shade = a->shade;
        item->vivid = a->vivid;
        item->picture = a->picture;
        item->free = shot->scene != KDC_STAGE_INTRO || (a->kind == KDC_STAGE_PICTURE && a->level == 3 && a->from.type == TYPE_LOGO);
        StepItem(shot, a, m, item);
        ++m->frames;
        ++m->pose_frames;
        ++m->form_frames;
    }
    for (unsigned i = 0; i < MOVES; ++i) for (unsigned k = 0; k < ORDINALS; ++k) if (!moves[i][k].seen) moves[i][k].used = false;
}

/* ---- Between two frames --------------------------------------------------------------- */

static float Mix(float a, float b, float t) { return a + (b - a) * t; }

void KdcStageBetween(const KdcStageFrame *from, const KdcStageFrame *to, double alpha, KdcStageFrame *out)
{
    const float t = (float)alpha;
    *out = *to;
    if (!to->scene || from->scene != to->scene) return;
    out->light = Mix(from->light, to->light, t);
    out->title_age = Mix(from->title_age, to->title_age, t);
    for (unsigned i = 0; i < to->count; ++i) {
        const KdcStageItem *b = &to->item[i], *a = NULL;
        for (unsigned k = 0; k < from->count && !a; ++k) if (from->item[k].id == b->id) a = &from->item[k];
        if (!a) continue;
        KdcStageItem *s = &out->item[i];
        s->x = Mix(a->x, b->x, t);
        s->y = Mix(a->y, b->y, t);
        s->size = Mix(a->size, b->size, t);
        s->turn = Mix(a->turn, b->turn, t);
        s->rock = Mix(a->rock, b->rock, t);
        s->open = Mix(a->open, b->open, t);
        s->alpha = Mix(a->alpha, b->alpha, t);
        s->age = Mix(a->age, b->age, t);
        s->spin = Mix(a->spin, b->spin, t);
        if (b->kind != KDC_STAGE_KIRBY) continue;
        s->body.stretch = Mix(a->body.stretch, b->body.stretch, t);
        const float *p = a->body.turn, *q = b->body.turn;
        const float way = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3] < 0 ? -1 : 1;
        const Quat turn = Unit((Quat){Mix(p[0] * way, q[0], t), Mix(p[1] * way, q[1], t), Mix(p[2] * way, q[2], t), Mix(p[3] * way, q[3], t)});
        s->body.turn[0] = turn.x; s->body.turn[1] = turn.y; s->body.turn[2] = turn.z; s->body.turn[3] = turn.w;
        float u[RIG], v[RIG];
        memcpy(u, &a->body.rig, sizeof(u));
        memcpy(v, &b->body.rig, sizeof(v));
        for (unsigned k = 0; k < RIG; ++k) v[k] = Mix(u[k], v[k], t);
        memcpy(&s->body.rig, v, sizeof(v));
    }
}

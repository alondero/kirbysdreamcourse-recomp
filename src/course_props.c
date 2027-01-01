/* Sprites and floors as solid shapes. See course_props.h. */
#include "course_props.h"
#include "course_orbit_raster.h"
#include "ball_forms.h"
#include "ball_place.h"
#include "course_view.h"
#include "decomp_ability_names.h"
#include "decomp_scene_memory.h"
#include "snes/ppu.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846

enum {
    TASKS = 64, SEATS = 2,
    TASK_FOE = 0x49, TASK_CUP = 0x4a, STAR_LEVEL = TASK_WORD_F, STAR_WITHOUT_OWNER = 2,
    BALL_TILE = 0x1c0, SHADOW_TILE = 0x188,     /* the second player's are 0x20 and more after these */
    FOE_KINDS = 24, TIRED_BELOW = 3,
    /* The parts of an ability that the game draws beside the ball; its form has them. */
    TASK_TORNADO_A = 0x21, TASK_TORNADO_B = 0x22, TASK_UFO = 0x31, TASK_UFO_LIGHT = 0x32,
    TASK_PARASOL_OPENS = 0x33, TASK_PARASOL_LOOSE = 0x34,
    /* A player who comes on his star, who leaves on it, and who loses a life. */
    TASK_READY_FIGURE = 0x68, TASK_READY_STAR = 0x69, TASK_RIDE_STAR = 0x80, TASK_RIDE_FIGURE = 0x81,
    TASK_SHIP_FLAME = 0x85, TASK_LAST_BREATH = 0xbe, SCENE_LAST_HOLE = 2,
    TASK_ABILITY_STAR = 0x15, TASK_JUMP_STAR = 0x23,    /* flashes around him; falls behind him */
    /* The way back after a fall, docs/fall-return.md: who carries him, and he. */
    TASK_RETURN_CARRIER = 0xaa, TASK_RETURN_KIRBY = 0xac, TASK_RETURN_DIZZY = 0xad,
    LAYOUT_HANGS = 0xbdd5, LAYOUT_TWO_HANGS = 0xbdf3, RETURN_X = 0x80, RETURN_Y = 0x70,
    BURSTS = 60,                                        /* the star that arrives, in its own frames */
};
static const double kMetric[3] = {KDC_CELL_LENGTH, KDC_CELL_LENGTH, KDC_STEP_LENGTH};

static KdcBallMotion balls[SEATS][2];               /* the last frame and this one */
static double ball_heading[SEATS], view_heading;    /* where the viewer stands */
static struct { unsigned pose, frames; } posed[SEATS];
static unsigned characters[SEATS];
static struct { bool star; double turn, before; unsigned type, age; } tasks[TASKS];
static struct { double x, y, now_x, now_y; } carried[TASKS];         /* where a task was on the screen, and is */
static double cup_open[2], cup_speed;
static struct { double at[3]; unsigned age; bool here; } leapt[SEATS];  /* where a high jump began */
static struct { uint32_t row[16]; bool known; } lit[SEATS];             /* the ball's palette when it was last not black */
/* He comes back: his task, his feet on the screen in the last frame and this one, and the frames since he was let go. */
static struct { bool here, hangs, into_cup; unsigned task, seat, free; double x[2], y[2]; } back;
static unsigned rush_frames;                        /* since the star shot off with its rider */

static KdcProp items[KDC_PROPS];
static KdcProps props = {.items = items};
static const uint8_t *face_rom;
static bool face_known;
static uint8_t face[KDC_FACE_SIDE * KDC_FACE_SIDE * 4];

/* What throws a shadow, and which shapes it lights. */
typedef struct Actor { double at[3], radius, height; unsigned first, count; } Actor;
static Actor actors[KDC_ORBIT_CASTERS];
static unsigned actor_count;

static const KdcModelPack *pack;
static KdcPropVertex *pack_vertices;
static unsigned pack_first[KDC_MODELS];

/* ---- Models of a pack ---------------------------------------------------------------- */

void KdcPropsSetPack(const KdcModelPack *wanted)
{
    static uint64_t revision;
    free(pack_vertices);
    pack_vertices = NULL;
    pack = NULL;
    props.sources[KDC_PROP_PACK].vertices = NULL;
    props.sources[KDC_PROP_PACK].count = 0;
    if (!wanted) return;
    size_t total = 0;
    const KdcModel *model;
    for (unsigned i = 0; (model = KdcModelPackModel(wanted, i)) != NULL; ++i) total += model->vertex_count;
    pack_vertices = malloc(total * sizeof(*pack_vertices));
    if (!pack_vertices) return;
    total = 0;
    for (unsigned i = 0; (model = KdcModelPackModel(wanted, i)) != NULL; ++i) {
        pack_first[i] = (unsigned)total;
        memcpy(pack_vertices + total, model->vertices, model->vertex_count * sizeof(*pack_vertices));
        total += model->vertex_count;
    }
    pack = wanted;
    props.sources[KDC_PROP_PACK].vertices = pack_vertices;
    props.sources[KDC_PROP_PACK].count = (unsigned)total;
    props.sources[KDC_PROP_PACK].revision = ++revision;
}

void KdcPropsDress(unsigned first, unsigned second)
{
    characters[0] = first;
    characters[1] = second;
}

static KdcProp *Add(void)
{
    if (props.count == KDC_PROPS) return NULL;
    KdcProp *p = &items[props.count++];
    *p = (KdcProp){.opacity = 1, .gloss = 0.5f, .reaches = 1};
    return p;
}

static void Shaped(KdcProp *p, KdcShape shape)
{
    KdcShapeRange ranges[KDC_SHAPES];
    unsigned count;
    props.sources[KDC_PROP_SHAPES].vertices = KdcShapeVertices(ranges, &count);
    props.sources[KDC_PROP_SHAPES].count = count;
    p->source = KDC_PROP_SHAPES;
    p->first = ranges[shape].first;
    p->count = ranges[shape].count;
}

/* The parts of a model. `axes` turns the course's directions, and `origin` is in native pixels. */
static bool AddModel(const KdcModelBinding *b, const double axes[9], const double origin[3], double seconds,
                     float opacity, bool cue)
{
    const KdcModel *model = b ? b->model : NULL;
    if (!model || props.count + model->part_count > KDC_PROPS) return false;
    static float nodes[KDC_MODEL_NODES][12];
    KdcModelPose(model, seconds, nodes);
    const double c = cos(b->turn), s = sin(b->turn), size = b->scale * KDC_CELL_LENGTH;
    /* A file has y up and its front along z; here z is up. */
    const double own[9] = {c, 0, s, s, 0, -c, 0, 1, 0};
    double base[9];
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned k = 0; k < 3; ++k)
            base[row * 3 + k] = size * (axes[row * 3] * own[k] + axes[row * 3 + 1] * own[3 + k] + axes[row * 3 + 2] * own[6 + k]);
    for (unsigned i = 0; i < model->part_count; ++i) {
        const float *n = nodes[model->parts[i].node];
        double turned[9], at[3];
        for (unsigned row = 0; row < 3; ++row) {
            at[row] = origin[row];
            for (unsigned k = 0; k < 3; ++k) {
                turned[row * 3 + k] = 0;
                for (unsigned m = 0; m < 3; ++m) turned[row * 3 + k] += base[row * 3 + m] * n[m * 4 + k];
                at[row] += base[row * 3 + k] * n[k * 4 + 3];
            }
            at[row] /= kMetric[row];
        }
        KdcProp *p = Add();
        p->source = KDC_PROP_PACK;
        p->first = pack_first[b->index] + model->parts[i].first;
        p->count = model->parts[i].count;
        p->opacity = opacity;
        p->cue = cue;
        p->gloss = 0.3f;
        KdcPropPlace(p, turned, at);
    }
    return true;
}

/* ---- One frame ----------------------------------------------------------------------- */

void KdcPropsReset(void)
{
    memset(balls, 0, sizeof(balls));
    memset(tasks, 0, sizeof(tasks));
    memset(posed, 0, sizeof(posed));
    cup_open[0] = cup_open[1] = cup_speed = 0;
    rush_frames = 0;
    memset(leapt, 0, sizeof(leapt));
    memset(lit, 0, sizeof(lit));
    memset(&back, 0, sizeof(back));
    props.count = actor_count = 0;
}

/* The end of his way back stands on the ball's place, which is in the middle of the screen. */
static void StepBack(const uint8_t *ram)
{
    unsigned slot = 0;
    while (slot < 2 * TASKS && KdcReadWord(ram, TASK_TYPE + slot) != TASK_RETURN_KIRBY) slot += 2;
    const unsigned layout = slot < 2 * TASKS ? KdcReadWord(ram, TASK_ANIMATION + slot) : 0;
    const bool was = back.here;
    back.here = layout != 0;            /* without one he waits, or is in the cup */
    if (!back.here) return;
    back.task = slot / 2;
    back.seat = KdcReadWord(ram, RETURN_PLAYER) == 2;
    back.hangs = layout == LAYOUT_HANGS || layout == LAYOUT_TWO_HANGS;
    back.into_cup = !back.hangs && KdcReadWord(ram, TASK_WORD_A + slot);
    back.free = back.hangs || !was ? 0 : back.free + 1;
    /* His picture hangs below the carrier's place. He is let go a little beside it, and goes there softly. */
    const double late = back.hangs ? 0 : 1 - KdcEase(0, 12, back.free);
    const double x = (int16_t)KdcReadWord(ram, TASK_SCREEN_X + slot) + (back.hangs ? -5 : 5 * late);
    const double y = (int16_t)KdcReadWord(ram, TASK_SCREEN_Y + slot) + (back.hangs ? 22 : 12 * late);
    back.x[0] = was ? back.x[1] : x;
    back.y[0] = was ? back.y[1] : y;
    back.x[1] = x;
    back.y[1] = y;
}

void KdcPropsStep(const Ppu *ppu, const uint8_t *ram, const uint8_t *rom, size_t rom_size, double idle)
{
    const unsigned turn_player = KdcReadWord(ram, TURN_PLAYER);
    const bool two = KdcReadWord(ram, TWO_PLAYER) == 1;
    view_heading = idle;
    StepBack(ram);
    for (unsigned seat = 0; seat < SEATS; ++seat) {
        const unsigned player = seat * 2;
        KdcBallMotion *ball = balls[seat];
        if (seat && !two) { ball[0].valid = ball[1].valid = false; break; }
        double at[3];
        KdcBallPlace(ram, player, at);
        at[0] *= KDC_CELL_LENGTH; at[1] *= KDC_CELL_LENGTH; at[2] *= KDC_STEP_LENGTH;
        KdcBallLook look = KdcBallLookOf(rom, rom_size, PpuRenderVram(ppu), player);
        /* While it is this player's turn it looks where the shot will go. */
        const bool aims = player == turn_player && !KdcReadWord(ram, SHOT_STARTED);
        const unsigned pose = KdcReadWord(ram, PLAYER_POSE + player);
        posed[seat].frames = pose == posed[seat].pose ? posed[seat].frames + 1 : 0;
        posed[seat].pose = pose;
        look.form = KdcBallFormOf(&look, pose, KdcReadWord(ram, PLAYER_ABILITY + player),
                                  aims && KdcReadWord(ram, PLAYER_ENERGY + player) < TIRED_BELOW,
                                  ball[1].valid ? ball[1].form : KDC_FORM_PLAIN, posed[seat].frames);
        if (KdcBallFormUpright(look.form)) {
            look.pose = KDC_POSE_STANDS;
            if (look.form != KDC_FORM_LEAPS) look.size = 1;     /* a stroke presses the ball together */
            look.sunk = 0;
        }
        if (back.here && seat == back.seat) look = (KdcBallLook){.pose = KDC_POSE_STANDS, .size = 1};
        double goal = aims ? KdcReadWord(ram, AIM_ANGLE) * PI / 180 : idle;
        const double way[2] = {at[0] - ball[1].at[0], at[1] - ball[1].at[1]};
        if (pose == POSE_TIRED) goal = idle;    /* he lets everybody see it */
        /* On the move he looks where he goes. While the game stands still for an ability, and straight
         * up in the air, he goes on looking there; at rest he turns to the viewer. */
        else if (!aims && ball[1].valid) {
            const double speed = hypot(way[0], way[1]);
            if (speed > 0.1 && speed < 60) goal = atan2(way[1], way[0]);
            else if (pose == POSE_ACTIVATING || (look.form != KDC_FORM_PLAIN && look.form != KDC_FORM_TIRED)) goal = ball_heading[seat];
        }
        ball_heading[seat] = remainder(ball_heading[seat] + 0.3 * remainder(goal - ball_heading[seat], 2 * PI), 2 * PI);
        ball[0] = ball[1];
        KdcBallStep(&ball[1], at, &look, ball_heading[seat]);
        if (ball[1].form == KDC_FORM_JUMP && !ball[1].form_frames) {
            leapt[seat].here = true;
            leapt[seat].age = 0;
            memcpy(leapt[seat].at, ball[0].at, sizeof(leapt[seat].at));
        } else ++leapt[seat].age;
    }
    /* Stars turn as fast as the game says, and more and more slowly. */
    static const double kSpin[7] = {0.42, 0.33, 0.25, 0.18, 0.13, 0.09, 0.06};
    bool leaves = false;
    for (unsigned i = 0; i < TASKS; ++i) {
        const unsigned slot = 2 * i, level = KdcReadWord(ram, STAR_LEVEL + slot);
        const bool star = KdcReadWord(ram, TASK_TYPE + slot) == TASK_FOE &&
                          KdcReadWord(ram, TASK_CLONE_NUMBER + slot) < STAR_WITHOUT_OWNER;
        tasks[i].before = tasks[i].turn;
        if (star) tasks[i].turn += (KdcReadWord(ram, TASK_CLONE_PARENT + slot) == 1 ? 1 : -1) * kSpin[level < 7 ? level : 6];
        else tasks[i].turn = tasks[i].before = 0;
        tasks[i].star = star;
        const unsigned type = KdcReadWord(ram, TASK_TYPE + slot);
        tasks[i].age = type == tasks[i].type ? tasks[i].age + 1 : 0;
        tasks[i].type = type;
        carried[i].x = carried[i].now_x;
        carried[i].y = carried[i].now_y;
        carried[i].now_x = (int16_t)KdcReadWord(ram, TASK_SCREEN_X + slot);
        carried[i].now_y = (int16_t)KdcReadWord(ram, TASK_SCREEN_Y + slot);
        leaves = leaves || type == TASK_RIDE_STAR;
    }
    /* The score card leaves the count behind, which the star that arrives after it must not take for its own. */
    const unsigned steps = KdcReadWord(ram, CUP_SCENE_KIND) == SCENE_LAST_HOLE ? 2 : 1;
    rush_frames = leaves && KdcReadWord(ram, CUP_SCENE_STEP) >= steps ? rush_frames + 1 : 0;
    /* The cup springs open. */
    cup_open[0] = cup_open[1];
    if (KdcReadWord(ram, CUP_SCENE_B)) {
        cup_speed += 0.09 * (1 - cup_open[1]) - 0.30 * cup_speed;
        cup_open[1] += cup_speed;
    } else cup_open[1] = cup_speed = 0;
}

/* ---- Colours ------------------------------------------------------------------------- */

static int Vividness(uint32_t color)
{
    const int r = color >> 16 & 255, g = color >> 8 & 255, b = color & 255;
    const int most = r > g ? r > b ? r : b : g > b ? g : b, least = r < g ? r < b ? r : b : g < b ? g : b;
    return most - least;
}

static int Brightness(uint32_t color)
{
    return (int)((color >> 16 & 255) * 3 + (color >> 8 & 255) * 6 + (color & 255)) / 10;
}

/* How often each of its palette's colours is in the picture of a sprite. */
static void CountColors(const KdcPropsView *v, const KdcOrbitSprite *s, unsigned counts[16])
{
    static const uint8_t kSizes[8][2] = {{8, 16}, {8, 32}, {8, 64}, {16, 32}, {16, 64}, {32, 64}, {16, 32}, {16, 32}};
    const unsigned grid = kSizes[PPU_objSize(v->ppu)][s->large ? 1 : 0] / 8u;
    const unsigned base = s->attributes & 0x100 ? PPU_objTileAdr2(v->ppu) : PPU_objTileAdr1(v->ppu);
    for (unsigned cell = 0; cell < grid * grid; ++cell) {
        const unsigned tile = (((s->attributes & 255) >> 4) + cell / grid) << 4 | (((s->attributes & 15) + cell % grid) & 15);
        const uint16_t *t = v->vram + ((base + (tile & 255) * 16) & 0x7fff);
        for (unsigned i = 0; i < 64; ++i) {
            const unsigned low = t[i / 8], high = t[8 + i / 8], bit = i % 8;
            ++counts[(low >> bit & 1) | (low >> (bit + 8) & 1) << 1 | (high >> bit & 1) << 2 | (high >> (bit + 8) & 1) << 3];
        }
    }
}

static uint32_t Mixed(uint32_t a, uint32_t b)
{
    return ((a >> 1) & 0x7f7f7f) + ((b >> 1) & 0x7f7f7f);
}

/* How often each palette index is in the ground's artwork near a place. */
static void CountGround(const KdcPropsView *v, double x, double y, double z, int wide, int tall, unsigned counts[128])
{
    const KdcTerrain *t = v->terrain;
    double px, py;
    KdcCourseGeometryProject(v->geometry, x, y, z, &px, &py);
    const int left = (int)lround(px) - t->left, top = (int)lround(py) - t->top;
    for (int row = top - tall; row <= top + tall; ++row)
        for (int column = left - wide; column <= left + wide; ++column)
            if (row >= 0 && column >= 0 && row < t->height && column < t->width)
                ++counts[t->native[(size_t)row * t->width + column] & 127];
}

/* The most vivid of the colours that are there. */
static uint32_t MostVivid(const KdcTerrain *t, const unsigned counts[128])
{
    uint32_t best = 0xb0b0b0;
    int most = -1;
    for (unsigned i = 1; i < 128; ++i) {
        const uint32_t color = t->colors[i] & 0xffffff;
        const int vivid = Vividness(color) + Brightness(color) / 4;
        if (counts[i] && vivid > most) { most = vivid; best = color; }
    }
    return best;
}

/* ---- Places -------------------------------------------------------------------------- */

/* Axes that lie on the ground there, and its height in steps. */
static bool OnGround(const KdcCourseGeometry *g, double x, double y, double axes[9], double *z)
{
    if (!KdcCourseGeometrySample(g, x, y, z)) return false;
    double slope[2] = {0, 0};
    for (unsigned k = 0; k < 2; ++k) {
        double a = *z, b = *z;
        const double reach = 0.18;
        const bool ahead = KdcCourseGeometrySample(g, x + (k ? 0 : reach), y + (k ? reach : 0), &a);
        const bool behind = KdcCourseGeometrySample(g, x - (k ? 0 : reach), y - (k ? reach : 0), &b);
        /* Not up a wall. */
        if (ahead && behind && fabs(a - b) < 1) slope[k] = (a - b) * KDC_STEP_LENGTH / (2 * reach * KDC_CELL_LENGTH);
    }
    const double nx = -slope[0], ny = -slope[1], length = sqrt(nx * nx + ny * ny + 1);
    const double n[3] = {nx / length, ny / length, 1 / length}, flat = hypot(1, slope[0]);
    const double u[3] = {1 / flat, 0, slope[0] / flat};
    const double v[3] = {n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0]};
    for (unsigned row = 0; row < 3; ++row) {
        axes[row * 3] = u[row];
        axes[row * 3 + 1] = v[row];
        axes[row * 3 + 2] = n[row];
    }
    return true;
}

static void Scaled(const double axes[9], double x, double y, double z, double out[9])
{
    for (unsigned row = 0; row < 3; ++row) {
        out[row * 3] = axes[row * 3] * x;
        out[row * 3 + 1] = axes[row * 3 + 1] * y;
        out[row * 3 + 2] = axes[row * 3 + 2] * z;
    }
}

/* `up` native pixels from the ground along its own upright. */
static void Above(const double axes[9], double x, double y, double z, double up, double out[3])
{
    out[0] = x + axes[2] * up / kMetric[0];
    out[1] = y + axes[5] * up / kMetric[1];
    out[2] = z + axes[8] * up / kMetric[2];
}

/* A soft round shade straight below something. */
static void AddShade(const KdcPropsView *v, double x, double y, double z, double radius, double strength)
{
    double axes[9], ground, own[9], at[3];
    if (!OnGround(v->geometry, x, y, axes, &ground) || z < ground - 0.4) return;
    const double height = fmax(0, z - ground) * KDC_STEP_LENGTH;
    KdcProp *p = Add();
    if (!p) return;
    Shaped(p, KDC_SHAPE_SHADOW);
    p->kind = KDC_PROP_GLOW;
    p->colors[0] = 0x0a0618;
    p->opacity = (float)(strength / (1 + height / 70));
    const double size = radius * (1 + height / 160);
    Scaled(axes, size, size, 1, own);
    Above(axes, x, y, ground, 0.7, at);
    KdcPropPlace(p, own, at);
}

static void AddActor(double x, double y, double z, double radius, double height, unsigned first)
{
    if (actor_count == KDC_ORBIT_CASTERS) return;
    actors[actor_count++] = (Actor){{x, y, z + radius / KDC_STEP_LENGTH}, radius, height, first, props.count - first};
}

/* ---- The ball ------------------------------------------------------------------------ */

/* `middle` is the centre of the ball in native pixels. */
static void AddParts(const KdcBallPart *parts, unsigned count, const double body[9], const double middle[3], bool cue)
{
    for (unsigned i = 0; i < count; ++i) {
        const KdcBallPart *part = &parts[i];
        KdcProp *p = Add();
        if (!p) return;
        double axes[9], at[3];
        for (unsigned r = 0; r < 3; ++r) {
            at[r] = middle[r];
            for (unsigned k = 0; k < 3; ++k) {
                axes[r * 3 + k] = 0;
                for (unsigned m = 0; m < 3; ++m) axes[r * 3 + k] += KDC_BALL_RADIUS * body[r * 3 + m] * part->axes[m * 3 + k];
                at[r] += KDC_BALL_RADIUS * body[r * 3 + k] * part->place[k];
            }
            at[r] /= kMetric[r];
        }
        Shaped(p, part->shape);
        p->kind = part->kind;
        memcpy(p->colors, part->colors, sizeof(p->colors));
        p->opacity = part->opacity;
        p->glow = part->glow;
        p->gloss = part->gloss;
        p->round = part->round;
        p->ramp = part->ramp;
        p->face = part->face;
        p->asleep = part->asleep;
        p->smile = part->smile;
        p->joy = part->joy;
        p->cue = cue && part->face;
        KdcPropPlace(p, axes, at);
    }
}

/* What a movement does to a body: the flip over his own side, then the squash along the upright. */
static void Gesture(const KdcBallGesture *g, double body[9])
{
    if (g->twirl)
        for (unsigned r = 0; r < 3; ++r) {
            const double ct = cos(g->twirl), nt = sin(g->twirl), x = body[r * 3], y = body[r * 3 + 1];
            body[r * 3] = ct * x + nt * y;
            body[r * 3 + 1] = ct * y - nt * x;
        }
    const double c = cos(g->flip), n = sin(g->flip), tall = exp(g->squash), wide = exp(-g->squash / 2);
    for (unsigned r = 0; r < 3; ++r) {
        const double y = body[r * 3 + 1], z = body[r * 3 + 2], by = r == 2 ? tall : wide;
        body[r * 3] *= by;
        body[r * 3 + 1] = by * (c * y + n * z);
        body[r * 3 + 2] = by * (c * z - n * y);
    }
}

/* A pack's ball in place of his own shape; `body` as for AddParts. */
static bool AddPackBall(const KdcPropsView *v, unsigned seat, const double body[9], const double middle[3], bool cue)
{
    const KdcModelBinding *model = KdcModelPackFind(pack, KDC_MODEL_BALL, seat);
    if (!model) return false;
    KdcModelBinding facing = *model;
    facing.turn += (float)PI;                   /* a file looks along its z, a ball along its y */
    return AddModel(&facing, body, middle, v->seconds, 1, cue);
}

/* ---- Before an ability --------------------------------------------------------------- */

/* The game stands still for 48 frames. Its flat star flashes gold and white before him, four frames
 * each, and his palette is black behind it. Here he flashes himself, and the star is behind him. */
enum { POWER_FRAMES = 48, POWER_BEAT = 8 };

static uint32_t Towards(uint32_t from, uint32_t to, double share)
{
    uint32_t out = 0;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        const double a = from >> shift & 255, b = to >> shift & 255;
        out |= (uint32_t)lrint(a + (b - a) * share) << shift;
    }
    return out;
}

static uint32_t PowerColor(double age) { return fmod(age, 2 * POWER_BEAT) < POWER_BEAT ? 0xffd030 : 0xffffff; }

/* The shapes from `first` on light up. */
static void Flash(unsigned first, uint32_t color, double share)
{
    for (unsigned i = first; i < props.count; ++i) {
        KdcProp *p = &items[i];
        if (p->kind != KDC_PROP_SOLID || share <= 0) continue;
        for (unsigned k = 0; k < KDC_PROP_COLORS; ++k)
            if (k != 5) p->colors[k] = Towards(p->colors[k], color, share);      /* 5 is the ink of his face */
        p->glow += (float)(0.30 * share);
    }
}

static KdcProp *AddLittleStar(const double right[3], const double face[3], const double up[3], const double at[3], double size, double roll, uint32_t color)
{
    KdcProp *p = size > 0.2 ? Add() : NULL;
    if (!p) return NULL;
    double axes[9], place[3];
    for (unsigned k = 0; k < 3; ++k) {
        axes[k * 3] = size * (cos(roll) * right[k] + sin(roll) * up[k]);
        axes[k * 3 + 1] = size * face[k];
        axes[k * 3 + 2] = size * (cos(roll) * up[k] - sin(roll) * right[k]);
        place[k] = at[k] / kMetric[k];
    }
    Shaped(p, KDC_SHAPE_STAR);
    p->colors[0] = color;
    p->colors[1] = Towards(color, 0xff9418, 0.35);
    p->colors[2] = Towards(color, 0xe86810, 0.55);
    p->ramp = true;
    p->gloss = 1;
    p->glow = 0.35f;
    KdcPropPlace(p, axes, place);
    return p;
}

/* The axes of a flat thing that faces the viewer. */
static void FacesViewer(const KdcPropsView *v, double right[3], double face[3], double up[3])
{
    const double c = cos(view_heading), n = sin(view_heading), cp = cos(v->pitch), sp = sin(v->pitch);
    const double x[3] = {n, -c, 0}, y[3] = {c * cp, n * cp, sp}, z[3] = {-c * sp, -n * sp, cp};
    memcpy(right, x, sizeof(x));
    memcpy(face, y, sizeof(y));
    memcpy(up, z, sizeof(z));
}

/* `middle` of him in native pixels. */
static void AddPower(const KdcPropsView *v, const double middle[3], double age)
{
    double right[3], face[3], up[3], at[3];
    FacesViewer(v, right, face, up);
    const double there = KdcEase(0, 7, age) * (1 - KdcEase(POWER_FRAMES - 5, POWER_FRAMES, age));
    /* A large star turns behind him and swells with every flash. */
    const double beat = 0.5 - 0.5 * cos(2 * PI * age / POWER_BEAT);
    for (unsigned k = 0; k < 3; ++k) at[k] = middle[k] - 12 * face[k] + 5 * up[k];
    AddLittleStar(right, face, up, at, there * (18 + 3.5 * beat + 0.06 * age), 0.11 * age, PowerColor(age));
    /* Little ones circle around him and are drawn in. */
    for (unsigned i = 0; i < 6; ++i) {
        const double in = fmod(age / 24 + i / 6.0, 1), turn = 2 * PI * i / 6 * 5 + 0.20 * age, far = 30 - 19 * in;
        at[0] = middle[0] + far * cos(turn);
        at[1] = middle[1] + far * sin(turn);
        at[2] = middle[2] - 7 + 20 * in;
        AddLittleStar(right, face, up, at, there * 4.4 * sin(PI * fmin(1, in * 1.1 + 0.05)), 0.3 * age + i, i & 1 ? 0xffffff : 0xffe04a);
    }
}

/* Two rings open on the ground or in the air where he leapt. */
static void AddLeap(const KdcPropsView *v, unsigned seat)
{
    enum { LASTS = 20 };
    const double age = leapt[seat].age + v->alpha;
    if (!leapt[seat].here || age >= LASTS) return;
    for (unsigned i = 0; i < 2; ++i) {
        const double t = (age - 4 * i) / (LASTS - 4);
        if (t <= 0 || t >= 1) continue;
        KdcProp *p = Add();
        if (!p) return;
        const double size = 8 + 26 * (1 - (1 - t) * (1 - t)) - 7 * i;
        const double axes[9] = {size, 0, 0, 0, size, 0, 0, 0, size};
        const double at[3] = {leapt[seat].at[0] / kMetric[0], leapt[seat].at[1] / kMetric[1], (leapt[seat].at[2] + 2) / kMetric[2]};
        Shaped(p, KDC_SHAPE_RING);
        p->kind = KDC_PROP_GLOW;
        p->colors[0] = i ? 0xffe27a : 0xffffff;
        p->glow = 0.5f;
        p->opacity = (float)(0.95 * (1 - t));
        KdcPropPlace(p, axes, at);
    }
}

static void AddBall(const KdcPropsView *v, unsigned seat, const KdcOrbitSprite *sprite, const KdcBallMotion *ball)
{
    double body[9];
    KdcBallMatrix(ball, false, body);
    KdcBallGesture gesture;
    const bool moves = KdcBallGestureOf(ball->form, ball->time, &gesture);
    if (moves) Gesture(&gesture, body);
    const double legs = moves ? gesture.legs : ball->legs, high = sprite->z + gesture.lift * KDC_BALL_RADIUS / KDC_STEP_LENGTH, breath = 1 + 0.014 * legs * sin(ball->frames * 0.055);
    for (unsigned k = 0; k < 9; ++k) body[k] *= ball->size;
    for (unsigned k = 0; k < 3; ++k) body[6 + k] *= breath;
    /* However it is squashed, its lowest point stays on the ground. */
    const double low = KDC_BALL_RADIUS * sqrt(body[6] * body[6] + body[7] * body[7] + body[8] * body[8]);
    const double middle[3] = {sprite->x * kMetric[0], sprite->y * kMetric[1],
        high * kMetric[2] + low + (KdcBallStands(ball->form) ? 0.13 * legs : 0) * KDC_BALL_RADIUS - ball->sunk * KDC_BALL_RADIUS};
    const unsigned first = props.count;
    /* Not for a ball that goes down in the cup or falls off the course. */
    double slope[9], ground;
    const bool cue = ball->sunk < 0.1 && OnGround(v->geometry, sprite->x, sprite->y, slope, &ground) &&
                     sprite->z > ground - 0.12;
    /* A pack's ball is a round one; the abilities stay as they are. */
    const bool jumps = ball->form == KDC_FORM_GATHERS || ball->form == KDC_FORM_JUMP || ball->form == KDC_FORM_JUMP_FALLS;
    const bool own = ball->form == KDC_FORM_PLAIN || ball->form == KDC_FORM_TIRED || (moves && !jumps);
    const bool power = posed[seat].pose == POSE_ACTIVATING && posed[seat].frames < POWER_FRAMES;
    const double power_age = posed[seat].frames + v->alpha;
    /* The flashes take the place of the black palette. */
    const uint32_t *row = v->obj_colors + 16 * (sprite->attributes >> 9 & 7);
    if (Brightness(row[5]) >= 14 || Brightness(row[6]) >= 24) {
        memcpy(lit[seat].row, row, sizeof(lit[seat].row));
        lit[seat].known = true;
    } else if (power && lit[seat].known) row = lit[seat].row;
    if (!own || !AddPackBall(v, seat, body, middle, cue)) {
        static KdcBallPart parts[KDC_BALL_PARTS];
        AddParts(parts, KdcBallParts(ball, row, characters[seat], seat, parts), body, middle, cue);
    }
    if (power) {
        /* Stronger and stronger. */
        Flash(first, PowerColor(power_age), (0.5 - 0.5 * cos(2 * PI * power_age / POWER_BEAT)) * (0.35 + 0.40 * power_age / POWER_FRAMES));
        AddPower(v, middle, power_age);
    } else if (ball->form == KDC_FORM_JUMP) Flash(first, 0xffffff, 0.75 * (1 - KdcEase(0, 9, ball->time)));
    AddLeap(v, seat);
    AddShade(v, sprite->x, sprite->y, high, 1.25 * KDC_BALL_RADIUS * ball->size, 0.62);
    AddActor(sprite->x, sprite->y, high, KDC_BALL_RADIUS * ball->size, 0, first);
}

/* Somebody who is no ball for now: the task moves him across the picture, so his place is as far
 * beside and above his anchor as it says, but not in the ground. */
static void FigurePlace(const KdcOrbitSprite *s, double lowest, double out[3])
{
    const double aside = s->motion_x / KDC_CELL_LENGTH, right = view_heading + PI / 2;
    out[0] = s->x + aside * cos(right);
    out[1] = s->y + aside * sin(right);
    out[2] = fmax(s->z - s->motion_y / 16, s->z + lowest / KDC_STEP_LENGTH);
}

/* ---- Everything ---------------------------------------------------------------------- */

/* A star's two most common light colours, the lighter one first. */
static void StarColors(const unsigned counts[16], const uint32_t *palette, uint32_t out[KDC_PROP_COLORS])
{
    uint32_t base = 0, shade = 0;
    unsigned most = 0, second = 0;
    for (unsigned i = 1; i < 16; ++i) {
        if (Brightness(palette[i]) < 90 || counts[i] <= second) continue;
        second = counts[i];
        shade = palette[i] & 0xffffff;
        if (second > most) {
            const unsigned count = most;
            const uint32_t color = base;
            most = second; base = shade;
            second = count; shade = color;
        }
    }
    if (!most) base = 0xffe060;
    if (!second) shade = Mixed(base, 0x804040);
    if (Brightness(shade) > Brightness(base)) { const uint32_t color = base; base = shade; shade = color; }
    out[0] = base;
    out[1] = shade;
    out[2] = Mixed(shade, base >> 1 & 0x7f7f7f);
}

static unsigned RowOf(const KdcOrbitSprite *s) { return 16 * (s->attributes >> 9 & 7); }

/* Somebody who whirls round where he lost a life. */
static void AddFigure(const KdcPropsView *v, unsigned task, const KdcOrbitSprite *s, KdcBallForm form)
{
    const double age = tasks[task].age + v->alpha, nowhere[3] = {0, 0, 0};
    KdcBallMotion as = {0};
    KdcBallStep(&as, nowhere, &(KdcBallLook){KDC_POSE_STANDS, false, 0, 1, form}, view_heading);
    as.frames = as.form_frames = (unsigned)age;
    as.time = age;
    as.left = KDC_FORM_PLAIN;
    as.left_time = 1000;
    as.spin = form == KDC_FORM_DIZZY ? age * 2 * PI / 32 : 0;
    double body[9], at[3];
    KdcBallMatrix(&as, false, body);
    FigurePlace(s, form == KDC_FORM_DIZZY ? -1e3 : KDC_BALL_RADIUS, at);
    for (unsigned k = 0; k < 3; ++k) at[k] *= kMetric[k];
    const unsigned first = props.count, seat = KdcReadWord(v->ram, TURN_PLAYER) == 2;
    static KdcBallPart parts[KDC_BALL_PARTS];
    AddParts(parts, KdcBallParts(&as, v->obj_colors + RowOf(s), characters[seat], seat, parts), body, at, false);
    AddActor(at[0] / kMetric[0], at[1] / kMetric[1], at[2] / kMetric[2] - 0.5, KDC_BALL_RADIUS, 0, first);
}

/* ---- The ride on a star -------------------------------------------------------------- */

/* docs/star-ride.md. Both scenes have a star that faces the viewer and a figure that lies over its
 * left shoulder, its lower half behind the star. The game moves them both; how they get on and off
 * is made here, in the frames that the game takes for it. */
enum {
    SHIP_SIZE = 31,                                     /* of the star after the last hole, native pixels */
    TAKES_BREATH = 40, GETS_IN = 15,                    /* of its rider's frames; frames from when it swells */
    OUT_OF_CUP = 32, FACES_US = 60,                     /* the star that leaves: it jumps out, whirls, and stands */
    GETS_ON = 17,                                       /* frames of the figure from the cup to the star */
    JUMPS_OFF = 40, CURLS_UP = 55, LANDS = 95, STANDS_UP = 105,     /* the figure that arrives */
};

typedef struct Ride { double right[3], face[3], up[3], size, drop; } Ride;

/* After the last hole the star swells into a little ship: how long ago, or less than nothing. */
static double Swollen(const KdcPropsView *v)
{
    for (unsigned i = 0; i < TASKS; ++i) if (tasks[i].type == TASK_SHIP_FLAME) return tasks[i].age + v->alpha;
    return -1;
}

/* The axes of the star: across it to the viewer's left, out of its face, and up. */
static Ride RideOf(const KdcPropsView *v, bool arrives, double star_age, double figure_age, double rush)
{
    const double slow = exp(-fmax(0, figure_age - GETS_ON) * 0.10), lands = figure_age < GETS_ON || arrives ? 0 : sin((figure_age - GETS_ON) * 0.42) * slow;
    /* It rocks as it goes, gives way under him, and turns its point where it flies. */
    double rock = 0.055 * sin(star_age * 0.11) + 0.16 * lands + (arrives ? 0.16 : 0);
    double turn = 0.10 * sin(star_age * 0.075), back = 0.46 - 0.30 * rush, size = KDC_RIDE_SIZE;
    if (!arrives) {
        const double left = 1 - KdcEase(OUT_OF_CUP, FACES_US + 4, star_age);
        turn += 6 * PI * left * left;
        size *= (0.45 + 0.55 * KdcEase(OUT_OF_CUP, OUT_OF_CUP + 10, star_age)) *
                (1 + 0.28 * exp(-pow((star_age - FACES_US - 3) / 4, 2)));
        const double ship = Swollen(v);
        if (ship >= 0) {
            /* One whirl, in which he gets in. Ready to go, it trembles. */
            const double ease = 1 - KdcEase(0, GETS_IN + 2, ship);
            size = KDC_RIDE_SIZE + (SHIP_SIZE - KDC_RIDE_SIZE) * (1 - exp(-ship * 0.20) * cos(ship * 0.42)) - 2 * exp(-ship * 0.5);
            turn = turn * 0.7 + 2 * PI * ease * ease;
            back = 0.30 - 0.14 * rush;
            rock = 0.03 * sin(star_age * 0.11) + 0.16 * lands + 0.018 * sin(star_age * 2.3) * KdcEase(50, 70, ship);
        } else if (KdcReadWord(v->ram, CUP_SCENE_KIND) == SCENE_LAST_HOLE) {
            size *= 1 - 0.13 * KdcEase(TAKES_BREATH, TAKES_BREATH + 8, figure_age);
        }
    } else if (figure_age > JUMPS_OFF) {
        /* Left alone it whirls faster and faster, and bursts. */
        const double t = figure_age - JUMPS_OFF;
        turn += 0.07 * fmax(0, t - 4) * fmax(0, t - 4);
        size *= (1 + 0.22 * KdcEase(0, 9, t)) * (1 - KdcEase(14, 20, t));
        rock = rock * (1 - KdcEase(0, 6, t));
    }
    const double heading = view_heading + turn, c = cos(heading), n = sin(heading), cb = cos(back), sb = sin(back);
    const double right[3] = {n, -c, 0}, face[3] = {c * cb, n * cb, sb}, up[3] = {-c * sb, -n * sb, cb};
    Ride r = {.size = size, .drop = 2.6 * lands + (arrives ? 7 * KdcEase(0, 6, figure_age - JUMPS_OFF) : 0)};
    for (unsigned k = 0; k < 3; ++k) {
        r.right[k] = cos(rock) * right[k] + sin(rock) * up[k];
        r.up[k] = cos(rock) * up[k] - sin(rock) * right[k];
        r.face[k] = face[k];
    }
    return r;
}

static double Rush(double alpha) { return rush_frames ? KdcEase(0, 14, rush_frames - 1 + alpha) : 0; }

/* A piece of the ship, by the star's axes and its size: `to` is where its own z points, out of the
 * face (1) or up (2). */
static KdcProp *ShipPart(const Ride *r, const double at[3], KdcShape shape, unsigned to, double out, double up, double wide, double tall)
{
    KdcProp *p = Add();
    if (!p) return NULL;
    double axes[9], place[3];
    const double *x = to == 1 ? r->up : r->right, *y = to == 1 ? r->right : r->face, *z = to == 1 ? r->face : r->up;
    for (unsigned k = 0; k < 3; ++k) {
        axes[k * 3] = x[k] * wide * r->size;
        axes[k * 3 + 1] = y[k] * wide * r->size;
        axes[k * 3 + 2] = z[k] * tall * r->size;
        place[k] = at[k] + (r->face[k] * out + r->up[k] * up) * r->size / kMetric[k];
    }
    Shaped(p, shape);
    p->gloss = 1;
    KdcPropPlace(p, axes, place);
    return p;
}

/* What makes a ship of the star: a window in its face, and an engine below. */
static void AddShip(const Ride *r, const double at[3], double grown)
{
    if (grown <= 0) return;
    KdcProp *p = ShipPart(r, at, KDC_SHAPE_SPHERE, 1, 0.37, 0, 0.345 * grown, 0.06);
    if (p) { p->round = true; p->colors[0] = 0x241a38; p->colors[1] = 0x171026; p->colors[2] = 0x0c0816; p->ramp = true; }
    p = ShipPart(r, at, KDC_SHAPE_CUP_LIP, 1, 0.34, 0, 0.335 * grown, 0.45);
    if (p) {
        for (unsigned i = 0; i < 3; ++i) p->colors[i] = 0xfff0cc;
        p->glow = 0.3f;
    }
    static const struct { double up, wide, tall; uint32_t lit, dark; } kEngine[3] =
        {{-0.53, 0.20, 0.13, 0x3fb4ff, 0x1463c8}, {-0.63, 0.31, 0.11, 0x2a8cf0, 0x0d47a0}, {-0.73, 0.19, 0.09, 0x8fe0ff, 0x2a8cf0}};
    for (unsigned i = 0; i < 3; ++i) {
        p = ShipPart(r, at, KDC_SHAPE_SPHERE, 2, 0, kEngine[i].up * grown, kEngine[i].wide * grown, kEngine[i].tall * grown);
        if (!p) return;
        p->round = p->ramp = true;
        p->colors[0] = kEngine[i].lit;
        p->colors[1] = kEngine[i].dark;
        p->colors[2] = Mixed(kEngine[i].dark, 0x081840);
    }
}

/* The big star that brings a player and takes him away. `figure`: the task of its rider, or TASKS. */
static void AddRide(const KdcPropsView *v, unsigned task, const KdcOrbitSprite *s, unsigned figure, const unsigned counts[16], const uint32_t *palette)
{
    const double age = tasks[task].age + v->alpha, rush = Rush(v->alpha);
    const double ship = Swollen(v);
    const Ride r = RideOf(v, tasks[task].type == TASK_READY_STAR, age, figure < TASKS ? tasks[figure].age + v->alpha : 0, rush);
    if (r.size < 0.5) return;
    KdcProp *p = Add();
    if (!p) return;
    double axes[9], at[3];
    FigurePlace(s, ship >= 0 ? 0.55 * SHIP_SIZE : 0.75 * KDC_RIDE_SIZE, at);
    at[2] -= r.drop / KDC_STEP_LENGTH;
    /* Drawn out as it shoots off. */
    const double tall = 1 + 0.16 * rush * exp(-(double)rush_frames / 30);
    for (unsigned k = 0; k < 3; ++k) {
        axes[k * 3] = r.right[k] * r.size / sqrt(tall);
        axes[k * 3 + 1] = r.face[k] * r.size;
        axes[k * 3 + 2] = r.up[k] * r.size * tall;
    }
    Shaped(p, KDC_SHAPE_STAR);
    StarColors(counts, palette, p->colors);
    p->colors[2] = p->colors[1];        /* only its outline is orange */
    p->colors[1] = Mixed(p->colors[0], p->colors[1]);
    p->ramp = true;
    p->glow = (float)(0.16 + (ship >= 0 ? 0.55 * exp(-ship * 0.12) : 0));
    p->gloss = 1;
    KdcPropPlace(p, axes, at);
    if (ship >= 0) AddShip(&r, at, KdcEase(1, 7, ship));
}

static void AddRider(const KdcPropsView *v, unsigned task, const KdcOrbitSprite *s, unsigned star)
{
    const double age = tasks[task].age + v->alpha, rush = Rush(v->alpha);
    const bool arrives = tasks[task].type == TASK_READY_FIGURE;
    const double star_age = star < TASKS ? tasks[star].age + v->alpha : age;
    /* How much he holds on. */
    const double on = arrives ? 1 - KdcEase(JUMPS_OFF - 1, JUMPS_OFF + 9, age) : KdcEase(GETS_ON - 6, GETS_ON + 3, age);
    KdcBallGesture g = {.legs = 1};
    if (!arrives) {
        /* Out of the cup in one leap, head over heels, and down on the star with both arms. */
        g.flip = -2 * PI * KdcEase(1, GETS_ON - 3, age);
        g.reach = KdcEase(0, 4, age);
        g.legs = KdcEase(1, 9, age);
        g.squash = 0.22 * (1 - KdcEase(3, 10, age)) - 0.30 * KdcEase(GETS_ON - 1, GETS_ON + 2, age) * exp(-fmax(0, age - GETS_ON - 2) * 0.16) * cos(fmax(0, age - GETS_ON - 2) * 0.45);
    } else if (age > JUMPS_OFF - 5) {
        /* He ducks, leaps with his arms up, rolls up in two turns, lands flat, and stands up. */
        const double t = age - LANDS;
        g.flip = 4 * PI * KdcEase(JUMPS_OFF + 8, LANDS - 4, age);
        g.reach = KdcEase(JUMPS_OFF - 1, JUMPS_OFF + 4, age) * (1 - KdcEase(CURLS_UP - 3, CURLS_UP + 8, age)) + 0.7 * KdcEase(STANDS_UP + 2, STANDS_UP + 7, age) * (1 - KdcEase(STANDS_UP + 9, STANDS_UP + 18, age));
        g.legs = age < LANDS ? 1 - KdcEase(CURLS_UP - 2, CURLS_UP + 10, age) : KdcEase(STANDS_UP, STANDS_UP + 8, age);
        g.squash = -0.20 * KdcEase(JUMPS_OFF - 5, JUMPS_OFF - 1, age) * (1 - KdcEase(JUMPS_OFF - 0.5, JUMPS_OFF + 1.5, age)) +
                   0.22 * KdcEase(JUMPS_OFF, JUMPS_OFF + 2, age) * (1 - KdcEase(JUMPS_OFF + 4, JUMPS_OFF + 14, age)) -
                   0.48 * KdcEase(-0.5, 2, t) * (age < STANDS_UP ? 1 : exp(-0.20 * (age - STANDS_UP)) * cos(0.50 * (age - STANDS_UP)));
        g.lift = 0.7 * 4 * fmax(0, (age - STANDS_UP - 2) / 12 * (1 - (age - STANDS_UP - 2) / 12));
        g.shut = age > LANDS && age < STANDS_UP + 3;
    }
    const double ship = arrives ? -1 : Swollen(v), in = KdcEase(0, GETS_IN, ship);
    const Ride r = RideOf(v, arrives, star_age, arrives ? fmin(age, JUMPS_OFF) : age, rush);
    /* Free, he looks at the viewer; at the end, where the real ball will look. */
    const unsigned seat = KdcReadWord(v->ram, TURN_PLAYER) == 2;
    double heading = view_heading;
    if (arrives) heading += KdcEase(STANDS_UP + 4, STANDS_UP + 18, age) * remainder(ball_heading[seat] - view_heading, 2 * PI);
    const double c = cos(heading), n = sin(heading);
    double body[9] = {n, c, 0, -c, n, 0, 0, 0, 1};
    Gesture(&g, body);
    double held[9];
    for (unsigned k = 0; k < 3; ++k) { held[k * 3] = r.right[k]; held[k * 3 + 1] = r.face[k]; held[k * 3 + 2] = r.up[k]; }
    Gesture(&(KdcBallGesture){.squash = on >= 1 ? g.squash : g.squash * on}, held);
    /* From one to the other he keeps his size. */
    for (unsigned k = 0; k < 3; ++k) {
        const double from = sqrt(body[k] * body[k] + body[3 + k] * body[3 + k] + body[6 + k] * body[6 + k]);
        const double to = sqrt(held[k] * held[k] + held[3 + k] * held[3 + k] + held[6 + k] * held[6 + k]);
        for (unsigned r = k; r < 9; r += 3) body[r] += (held[r] - body[r]) * on;
        const double now = sqrt(body[k] * body[k] + body[3 + k] * body[3 + k] + body[6 + k] * body[6 + k]);
        for (unsigned r = k; r < 9 && now > 1e-6; r += 3) body[r] *= (from + (to - from) * on) / now;
    }
    double at[3];
    FigurePlace(s, ship >= 0 ? 0.55 * SHIP_SIZE : KDC_BALL_RADIUS, at);
    for (unsigned k = 0; k < 3; ++k) at[k] *= kMetric[k];
    /* Where he lies on the star, and the way there. */
    static const double kLies[3] = {KDC_RIDER_ACROSS, KDC_RIDER_OUT, KDC_RIDER_UP};
    const double slides = 0.03 * sin(age * 0.09);
    for (unsigned k = 0; k < 3; ++k)
        at[k] += on * (ship < 0 ? KDC_RIDE_SIZE * (r.right[k] * kLies[0] + r.face[k] * kLies[1] + r.up[k] * (kLies[2] + slides - 0.10 * rush)) :
            /* Over the top and into the window. */
            r.size * (r.right[k] * kLies[0] * (1 - in) + r.face[k] * (kLies[1] * (1 - in) + 0.37 * in + 0.5 * sin(PI * in)) +
                      r.up[k] * (kLies[2] * (1 - in) - 0.02 * in + 0.35 * sin(PI * in))));
    at[2] -= on * r.drop;
    if (!arrives) {
        const double free = 1 - on, rises = KdcEase(0, 8, age);
        at[2] += free * (rises * 1.15 - 0.55 * (1 - rises)) * KDC_RIDE_SIZE;
        for (unsigned k = 0; k < 2; ++k) at[k] -= (1 - rises) * 0.35 * KDC_RIDE_SIZE * (k ? sin(view_heading) : cos(view_heading));
    } else if (on < 1) {
        at[2] += (1 - on) * (g.lift * KDC_BALL_RADIUS + 0.13 * g.legs * KDC_BALL_RADIUS);
        if (age > LANDS) at[2] -= (1 - exp(g.squash)) * KDC_BALL_RADIUS;
    }
    KdcBallMotion as = {.valid = true, .form = KDC_FORM_RIDER, .left = KDC_FORM_RIDER, .time = 1000, .size = 1, .frames = (unsigned)age,
                        .form_frames = (unsigned)age, .legs = g.legs, .asleep = g.shut, .reach = g.reach};
    const double small = arrives ? 1 : 0.55 + 0.45 * KdcEase(0, 6, age);
    for (unsigned k = 0; k < 9; ++k) body[k] *= small;
    const unsigned first = props.count;
    static KdcBallPart parts[KDC_BALL_PARTS];
    AddParts(parts, KdcRiderParts(&as, v->obj_colors + RowOf(s), characters[seat], seat, on, rush, in, parts), body, at, false);
    if (arrives && age > JUMPS_OFF) AddShade(v, at[0] / kMetric[0], at[1] / kMetric[1], at[2] / kMetric[2] - 0.5, 1.25 * KDC_BALL_RADIUS, 0.62 * (1 - on));
    AddActor(at[0] / kMetric[0], at[1] / kMetric[1], at[2] / kMetric[2] - 0.5, KDC_BALL_RADIUS, 0, first);
}

/* ---- Back after a fall --------------------------------------------------------------- */

/* A place on the screen of the original, by where the ball will stand. */
static void BackPlace(double x, double y, double out[3])
{
    const double *ball = balls[back.seat][1].at, right = view_heading + PI / 2;
    out[0] = ball[0] / kMetric[0] + (x - RETURN_X) / KDC_CELL_LENGTH * cos(right);
    out[1] = ball[1] / kMetric[1] + (x - RETURN_X) / KDC_CELL_LENGTH * sin(right);
    out[2] = ball[2] / kMetric[2] + (RETURN_Y - y) / 16;
}

/* High up nothing of the course is before him; from here on hills may be, as in the original. */
static bool BackAhead(void) { return back.hangs || back.free < 44; }

/* The player who fell, at the carrier, in the air, and on his feet again. The frames are those of
 * $85:ECB2. */
static void AddBack(const KdcPropsView *v)
{
    enum { HEADFIRST = 46, HITS = 71, LANDS = 93, STANDS = 108 };
    const double t = back.hangs ? 0 : fmax(0, back.free - 1 + v->alpha), age = tasks[back.task].age + v->alpha;
    KdcBallGesture g = {.legs = 1};
    double sway = 0, wobble = 0;
    if (back.hangs) {
        /* Both hands up, and he swings and paddles. */
        g.reach = 1;
        g.squash = 0.07;
        g.kick = 0.17 * sin(0.38 * age);
        sway = 0.20 * sin(0.13 * age);
    } else {
        /* Two turns in the air and head first down; he bounces off it, lands on his feet, and shakes himself. */
        g.flip = 4 * PI * KdcEase(0, 42, t) + PI * (KdcEase(36, HEADFIRST + 4, t) + KdcEase(HITS, LANDS - 2, t));
        g.legs = 1 - 0.65 * KdcEase(4, 12, t) * (1 - KdcEase(34, HEADFIRST, t));
        g.reach = 1 - 1.2 * KdcEase(0, 9, t) + 0.5 * KdcEase(36, HEADFIRST, t) * (1 - KdcEase(LANDS - 4, LANDS, t)) + 0.18 * sin(0.9 * t) * KdcEase(40, 48, t) * (1 - KdcEase(HITS - 3, HITS, t));
        g.reach += 0.2 * KdcEase(LANDS, STANDS, t);
        g.squash = 0.07 * (1 - KdcEase(0, 6, t)) + 0.12 * KdcEase(50, 66, t) * (1 - KdcEase(HITS - 1, HITS + 1, t))
                   - 0.38 * KdcEase(HITS - 0.5, HITS + 1.5, t) * (1 - KdcEase(HITS + 3, HITS + 7, t))
                   - 0.46 * KdcEase(LANDS - 0.5, LANDS + 2, t) * (t < STANDS ? 1 : exp(-0.20 * (t - STANDS)) * cos(0.50 * (t - STANDS)));
        g.shut = (t > HEADFIRST + 4 && t < HITS + 8) || (t > LANDS && t < STANDS + 3);
        g.kick = 0.14 * sin(0.8 * t) * KdcEase(HEADFIRST, HEADFIRST + 6, t) * (1 - KdcEase(HITS - 2, HITS, t));
        if (t > STANDS) wobble = 0.42 * sin(0.85 * (t - STANDS)) * exp(-0.13 * (t - STANDS));
    }
    const double heading = view_heading + wobble, c = cos(heading), n = sin(heading);
    double body[9] = {n, c, 0, -c, n, 0, 0, 0, 1};
    Gesture(&g, body);
    /* He swings about the way to the viewer, from his hands. */
    double right[3], face[3], up[3];
    FacesViewer(v, right, face, up);
    if (sway)
        for (unsigned k = 0; k < 3; ++k) {
            const double across = right[0] * body[k] + right[1] * body[3 + k], high = body[6 + k];
            const double more = (cos(sway) - 1) * across + sin(sway) * high;
            body[6 + k] = cos(sway) * high - sin(sway) * across;
            body[k] += more * right[0];
            body[3 + k] += more * right[1];
        }
    double at[3], middle[3];
    BackPlace(back.x[0] + (back.x[1] - back.x[0]) * v->alpha, back.y[0] + (back.y[1] - back.y[0]) * v->alpha, at);
    const bool ahead = BackAhead();
    const double floor = balls[back.seat][1].at[2] / kMetric[2];
    if (!ahead && !back.into_cup) at[2] = fmax(at[2], floor);
    for (unsigned k = 0; k < 3; ++k) middle[k] = at[k] * kMetric[k];
    for (unsigned k = 0; k < 2; ++k) middle[k] += sway * 16 * right[k];
    middle[2] += KDC_BALL_RADIUS * (sqrt(body[6] * body[6] + body[7] * body[7] + body[8] * body[8]) + 0.13 * g.legs);
    const KdcBallMotion as = {.valid = true, .form = KDC_FORM_RIDER, .left = KDC_FORM_RIDER, .time = 1000, .size = 1,
                              .frames = (unsigned)age, .form_frames = (unsigned)age, .legs = g.legs, .asleep = g.shut,
                              .reach = g.reach, .kick = g.kick};
    const unsigned first = props.count;
    if (!AddPackBall(v, back.seat, body, middle, false)) {
        static KdcBallPart parts[KDC_BALL_PARTS];
        AddParts(parts, KdcBallParts(&as, v->obj_colors + 16 * back.seat, characters[back.seat], back.seat, parts), body, middle, false);
    }
    for (unsigned i = first; i < props.count; ++i) items[i].ahead = ahead;
    if (back.hangs) return;
    if (!back.into_cup) AddShade(v, at[0], at[1], at[2], 1.25 * KDC_BALL_RADIUS, 0.62 * KdcEase(4, 40, t));
    if (!ahead) AddActor(at[0], at[1], at[2], KDC_BALL_RADIUS, 0, first);
}

/* A star that a high jump leaves behind: $85:85AF gives it three pictures, each smaller. */
static void AddJumpStar(const KdcPropsView *v, unsigned task, const KdcOrbitSprite *s)
{
    double right[3], face[3], up[3], at[3];
    FacesViewer(v, right, face, up);
    FigurePlace(s, 3, at);
    for (unsigned k = 0; k < 3; ++k) at[k] *= kMetric[k];
    const unsigned picture = KdcReadWord(v->ram, TASK_ANIMATION + 2 * task);
    AddLittleStar(right, face, up, at, 2.6 + 1.5 * (picture < 3 ? picture : 2), 7 * v->seconds + task, task & 1 ? 0xffe04a : 0xfff6b0);
}

static void AddStar(const KdcPropsView *v, const KdcOrbitSprite *s, unsigned task, const unsigned counts[16],
                    const uint32_t *palette)
{
    const double turn = tasks[task].before + (tasks[task].turn - tasks[task].before) * v->alpha;
    const double c = cos(turn), n = sin(turn), size = 11.5;
    const double axes[9] = {c * size, -n * size, 0, n * size, c * size, 0, 0, 0, size};
    const double bob = 1.6 * sin(v->seconds * 2.4 + task);
    const double at[3] = {s->x, s->y, s->z + (15 + bob) / KDC_STEP_LENGTH};
    const unsigned first = props.count;
    const double pixels[3] = {at[0] * kMetric[0], at[1] * kMetric[1], at[2] * kMetric[2]};
    const double turned[9] = {c, -n, 0, n, c, 0, 0, 0, 1};
    if (!AddModel(KdcModelPackFind(pack, KDC_MODEL_STAR, 0), turned, pixels, v->seconds, 1, false)) {
        KdcProp *p = Add();
        if (!p) return;
        Shaped(p, KDC_SHAPE_STAR);
        StarColors(counts, palette, p->colors);
        p->ramp = true;
        p->glow = 0.06f;
        p->gloss = 1;
        KdcPropPlace(p, axes, at);
    }
    AddShade(v, s->x, s->y, s->z, 9, 0.5);
    AddActor(s->x, s->y, s->z, 6, 14, first);
}

static void AddCup(const KdcPropsView *v, const KdcOrbitSprite *s, const unsigned counts[16], const uint32_t *palette)
{
    const double open = cup_open[0] + (cup_open[1] - cup_open[0]) * v->alpha;
    uint32_t vivid = 0x1030d0, bright = 0xffffff;
    int most = 0, light = 0;
    for (unsigned i = 1; i < 16; ++i) {
        if (counts[i] < 12) continue;
        if (Vividness(palette[i]) > most) { most = Vividness(palette[i]); vivid = palette[i] & 0xffffff; }
        if (Brightness(palette[i]) > light) { light = Brightness(palette[i]); bright = palette[i] & 0xffffff; }
    }
    double ground[9], z;
    if (open < 0.02 || !OnGround(v->geometry, s->x, s->y, ground, &z)) return;
    const double size = 11.5 * open, spin = v->seconds * 0.35;
    double turned[9], axes[9], at[3];
    for (unsigned row = 0; row < 3; ++row) {
        turned[row * 3] = ground[row * 3] * cos(spin) + ground[row * 3 + 1] * sin(spin);
        turned[row * 3 + 1] = ground[row * 3 + 1] * cos(spin) - ground[row * 3] * sin(spin);
        turned[row * 3 + 2] = ground[row * 3 + 2];
    }
    static const KdcShape kParts[] = {KDC_SHAPE_CUP_WELL, KDC_SHAPE_CUP_RING, KDC_SHAPE_CUP_LIP};
    for (unsigned i = 0; i < 3; ++i) {
        KdcProp *p = Add();
        if (!p) return;
        Shaped(p, kParts[i]);
        p->kind = i ? KDC_PROP_SOLID : KDC_PROP_WELL;
        p->colors[0] = i ? vivid : Mixed(bright, vivid);
        p->colors[1] = p->colors[2] = bright;
        p->gloss = 0.9f;
        p->glow = i == 1 ? (float)(0.05 + 0.05 * sin(v->seconds * 3)) : 0;
        Scaled(i == 1 ? turned : ground, size, size, size, axes);
        Above(ground, s->x, s->y, z, i ? 0.4 : 0.9, at);
        KdcPropPlace(p, axes, at);
    }
}

/* Rails and warp rings, from the floor itself. The palette cycles, so what is kept of a rail is which
 * palette entries only rails have, and not a colour. */
static void AddFloors(const KdcPropsView *v)
{
    static unsigned rail_entries[128];
    static uint64_t print;
    const KdcCourseGeometry *g = v->geometry;
    const unsigned cells = g->width * g->height;
    if (!cells || cells > KDC_GRID_CELLS || !v->terrain || !v->terrain->native) return;
    uint64_t now = v->terrain->texture_revision ^ 14695981039346656037u;
    for (unsigned i = 0; i < cells; ++i)
        now = (now ^ (g->ram[CELL_FLOOR_KINDS + i] | (uint32_t)g->ram[CELL_ELEVATIONS + i] << 8)) * 1099511628211u;
    const bool choose = now != print;
    unsigned elsewhere[128] = {0};
    if (choose) memset(rail_entries, 0, sizeof(rail_entries));
    print = now;
    for (unsigned i = 0; i < cells; ++i) {
        const unsigned kind = g->ram[CELL_FLOOR_KINDS + i];
        const double x = i % g->width + 0.5, y = i / g->width + 0.5;
        double axes[9], z;
        if ((!choose && !KdcWarpKind(kind)) || !OnGround(g, x, y, axes, &z)) continue;
        if (KdcRailKind(kind)) {
            const double aside = kind == 0x2a || kind == 0x2b ? -0.25 : kind == 0x2c || kind == 0x2d ? 0.25 : 0;
            const double down = kind == 0x2a || kind == 0x2d ? -0.25 : kind == 0x2b || kind == 0x2c ? 0.25 : 0;
            CountGround(v, x + aside, y + down, z, 2, 6, rail_entries);
            continue;
        }
        if (!KdcWarpKind(kind)) {
            CountGround(v, x, y, z, 8, 4, elsewhere);
            continue;
        }
        unsigned here[128] = {0};
        CountGround(v, x, y, z, 10, 4, here);
        const uint32_t color = MostVivid(v->terrain, here);
        for (unsigned ring = 0; ring < 3; ++ring) {
            KdcProp *p = Add();
            if (!p) return;
            const double age = fmod(v->seconds * 0.45 + ring / 3.0 + i * 0.37, 1), size = 21 - 6 * age;
            double own[9], at[3];
            Shaped(p, KDC_SHAPE_RING);
            p->kind = KDC_PROP_GLOW;
            p->colors[0] = Mixed(color, Mixed(color, Mixed(color, 0xffffff)));
            p->glow = 0.25f;
            p->opacity = (float)(0.95 * sin(PI * fmin(1, age * 1.15 + 0.08)));
            Scaled(axes, size, size, size * 1.3, own);
            Above(axes, x, y, z, 1.5 + 20 * age, at);
            KdcPropPlace(p, own, at);
        }
    }
    if (choose) {
        unsigned most = 0;
        for (unsigned i = 1; i < 128; ++i) {
            if (elsewhere[i]) rail_entries[i] = 0;
            if (rail_entries[i] > most) most = rail_entries[i];
        }
        for (unsigned i = 0; i < 128; ++i) if (rail_entries[i] * 6 < most) rail_entries[i] = 0;
    }
    unsigned count;
    uint64_t revision;
    const KdcPropVertex *rails = KdcRails(g, &count, &revision);
    props.sources[KDC_PROP_RAILS].vertices = rails;
    props.sources[KDC_PROP_RAILS].count = rails ? count : 0;
    props.sources[KDC_PROP_RAILS].revision = revision;
    KdcProp *p = rails ? Add() : NULL;
    if (!p) return;
    p->source = KDC_PROP_RAILS;
    p->count = count;
    p->gloss = 0.9f;
    p->colors[0] = MostVivid(v->terrain, rail_entries);
    static const double kSame[9] = {KDC_CELL_LENGTH, 0, 0, 0, KDC_CELL_LENGTH, 0, 0, 0, KDC_STEP_LENGTH}, kNowhere[3] = {0};
    KdcPropPlace(p, kSame, kNowhere);
    /* Its directions are the course's already. */
    memset(p->normal, 0, sizeof(p->normal));
    p->normal[0] = p->normal[4] = p->normal[8] = 1;
}

unsigned KdcPropsTake(KdcOrbitSprite *sprites, unsigned count, const KdcPropsView *view)
{
    props.count = actor_count = 0;
    if (view->rom != face_rom) {
        face_rom = view->rom;
        const uint8_t *picture = KdcFacePicture(view->rom, view->rom_size);
        face_known = picture && KdcFaceDecode(picture, face);
    }
    props.face = face_known ? face : NULL;
    AddFloors(view);

    KdcBallMotion shown[SEATS] = {{0}};
    for (unsigned seat = 0; seat < SEATS; ++seat)
        if (balls[seat][1].valid) KdcBallBlend(&balls[seat][0], &balls[seat][1], view->alpha, &shown[seat]);
    const KdcOrbitSprite *of_ball[SEATS] = {NULL}, *of_task[TASKS] = {NULL};
    static KdcOrbitSprite kept_ball[SEATS], kept_task[TASKS];
    unsigned counts[TASKS][16] = {{0}}, kept = 0;
    enum { NOT_ONE, STAR, CUP, MODEL, RIDER, RIDE, DIZZY, JUMP_STAR, GONE };
    uint8_t part[TASKS] = {0};
    const KdcModelBinding *models[TASKS] = {NULL};
    for (unsigned i = 0; i < TASKS; ++i) {
        const unsigned type = KdcReadWord(view->ram, TASK_TYPE + 2 * i), kind = KdcReadWord(view->ram, FOE_KIND + 2 * i);
        if (tasks[i].star) part[i] = STAR;
        else if (type == TASK_CUP) part[i] = CUP;
        else if (type == TASK_SHIP_FLAME) part[i] = GONE;
        else if (type == TASK_READY_FIGURE || type == TASK_RIDE_FIGURE) part[i] = RIDER;
        else if (type == TASK_RIDE_STAR || (type == TASK_READY_STAR && tasks[i].age < BURSTS)) part[i] = RIDE;
        else if (type == TASK_LAST_BREATH && !KdcReadWord(view->ram, TASK_CLONE_NUMBER + 2 * i)) part[i] = DIZZY;
        else if (balls[0][1].valid && (type == TASK_TORNADO_A || type == TASK_TORNADO_B || type == TASK_UFO ||
                 type == TASK_UFO_LIGHT || type == TASK_PARASOL_OPENS || type == TASK_PARASOL_LOOSE)) part[i] = GONE;
        else if (type == TASK_FOE ? kind < FOE_KINDS : type < 128) {
            models[i] = type == TASK_FOE ? KdcModelPackFind(pack, KDC_MODEL_FOE, kind) : KdcModelPackFind(pack, KDC_MODEL_TASK, type);
            if (models[i]) part[i] = MODEL;
            else if (type == TASK_JUMP_STAR) part[i] = JUMP_STAR;
            else if (type == TASK_ABILITY_STAR && balls[0][1].valid) part[i] = GONE;
        }
    }
    unsigned ride = TASKS, rider = TASKS;
    for (unsigned i = 0; i < TASKS; ++i) {
        if (part[i] == RIDE) ride = i;
        if (part[i] == RIDER) rider = i;
    }
    for (unsigned i = 0; i < count; ++i) {
        KdcOrbitSprite *s = &sprites[i];
        const unsigned tile = s->attributes & 0x1ff;
        bool take = false;
        if (back.here && balls[back.seat][1].valid) {
            const unsigned slot = (unsigned)(s->motion_id & 0xffffffffu) - 0x10000u, page = BALL_TILE + back.seat * 0x20;
            const unsigned type = !s->world && s->motion_id && slot < 2 * TASKS ? KdcReadWord(view->ram, TASK_TYPE + slot) : 0;
            /* All pictures of him, which the ball's own task draws at last. */
            take = type == TASK_RETURN_KIRBY || (!s->ground && tile >= page && tile < page + 0x20);
            if (!take && type >= TASK_RETURN_CARRIER && type <= TASK_RETURN_DIZZY) {
                /* Who carries him goes with him in the course, however the camera stands. */
                const double x = (int16_t)KdcReadWord(view->ram, TASK_SCREEN_X + slot), y = (int16_t)KdcReadWord(view->ram, TASK_SCREEN_Y + slot);
                const unsigned task = slot / 2;
                const double part_way = tasks[task].age ? 1 - view->alpha : 0;
                double at[3];
                BackPlace(x - part_way * (x - carried[task].x), y - part_way * (y - carried[task].y), at);
                s->x = at[0]; s->y = at[1]; s->z = at[2];
                s->offset_x -= x;
                s->offset_y -= y;
                s->world = s->ahead = true;
                s->unresolved = false;
                sprites[kept++] = *s;
                continue;
            }
        }
        /* What the picture of a form has beside the ball is next to it in the ball's own tiles. */
        for (unsigned seat = 0; seat < SEATS; ++seat) {
            const KdcBallMotion *ball = &shown[seat];
            const unsigned page = BALL_TILE + seat * 0x20;
            enum { LINGERS = 40 };
            take |= ball->valid && tile > page + 8 && tile < page + 0x20 &&
                    (KdcBallFormHasParts(ball->form) || (KdcBallFormHasParts(ball->left) && ball->form_frames < LINGERS));
        }
        if (s->world && !take) {
            const unsigned slot = (unsigned)(s->motion_id & 0xffffffffu) - 0x10000u;
            const bool of_part = slot < 2 * TASKS && part[slot / 2];    /* figures borrow the ball's tiles */
            for (unsigned seat = 0; seat < SEATS && !of_part; ++seat) {
                const unsigned page = seat * 0x20;
                const KdcBallMotion *ball = &shown[seat];
                if (!ball->valid) continue;
                if (!s->ground && tile >= BALL_TILE + page && tile <= BALL_TILE + page + 8) {
                    if (!of_ball[seat]) { kept_ball[seat] = *s; of_ball[seat] = &kept_ball[seat]; }
                    take = true;
                } else if (s->motion_id == 0x100u + 2 * seat) take = true;
            }
            if (of_part) {
                const unsigned task = slot / 2;
                const bool cup = part[task] == CUP;
                if (cup ? s->ground && cup_open[1] > 0 : part[task] == STAR || !s->ground) {
                    if (!of_task[task]) { kept_task[task] = *s; of_task[task] = &kept_task[task]; }
                    if (s->attributes >> 9 != kept_task[task].attributes >> 9) ++counts[task][0];
                    else CountColors(view, s, counts[task]);
                    take = true;
                }
            }
        }
        if (!take) sprites[kept++] = *s;
    }
    for (unsigned i = 0; i < TASKS; ++i) {
        const KdcOrbitSprite *s = of_task[i];
        if (!s) continue;
        const uint32_t *palette = view->obj_colors + 16 * (s->attributes >> 9 & 7);
        if (part[i] == STAR) AddStar(view, s, i, counts[i], palette);
        else if (part[i] == CUP) AddCup(view, s, counts[i], palette);
        else if (part[i] == RIDE) AddRide(view, i, s, rider, counts[i], palette);
        else if (part[i] == RIDER) AddRider(view, i, s, ride);
        else if (part[i] == DIZZY) AddFigure(view, i, s, KDC_FORM_DIZZY);
        else if (part[i] == JUMP_STAR) AddJumpStar(view, i, s);
        else if (part[i] == GONE) continue;
        else {
            static const double kSame[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
            const double at[3] = {s->x * kMetric[0], s->y * kMetric[1], s->z * kMetric[2]};
            const unsigned first = props.count;
            if (AddModel(models[i], kSame, at, view->seconds, 1, false)) AddActor(s->x, s->y, s->z, 10, 8, first);
        }
    }
    for (unsigned seat = 0; seat < SEATS; ++seat)
        if (of_ball[seat]) AddBall(view, seat, of_ball[seat], &shown[seat]);
    if (back.here && balls[back.seat][1].valid) AddBack(view);
    return kept;
}

unsigned KdcPropsLight(const KdcCourseGrid *grid, const KdcLight *light, KdcOrbitCaster *casters, unsigned count)
{
    for (unsigned i = 0; i < actor_count; ++i) {
        const Actor *a = &actors[i];
        const float reaches = (float)KdcLightReaches(grid, light, a->at[0], a->at[1], a->at[2]);
        for (unsigned k = 0; k < a->count; ++k) items[a->first + k].reaches = reaches;
        if (count < KDC_ORBIT_CASTERS)
            casters[count++] = (KdcOrbitCaster){(float)a->at[0], (float)a->at[1], (float)a->at[2],
                                                (float)a->radius, (float)a->height};
    }
    return count;
}

const KdcProps *KdcPropsList(void) { return &props; }

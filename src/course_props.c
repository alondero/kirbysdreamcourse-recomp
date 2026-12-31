/* Sprites and floors as solid shapes. See course_props.h. */
#include "course_props.h"
#include "course_orbit_raster.h"
#include "course_view.h"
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
    FOE_KINDS = 24,
};
static const double kMetric[3] = {KDC_CELL_LENGTH, KDC_CELL_LENGTH, KDC_STEP_LENGTH};

static KdcBallMotion balls[SEATS][2];               /* the last frame and this one */
static double ball_heading[SEATS];
static struct { bool star; double turn, before; } tasks[TASKS];
static double cup_open[2], cup_speed;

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
    cup_open[0] = cup_open[1] = cup_speed = 0;
    props.count = actor_count = 0;
}

static double Fixed(const uint8_t *ram, unsigned low, unsigned high)
{
    return (int16_t)KdcReadWord(ram, high) + KdcReadWord(ram, low) / 65536.0;
}

void KdcPropsStep(const Ppu *ppu, const uint8_t *ram, const uint8_t *rom, size_t rom_size, double idle)
{
    const unsigned turn_player = KdcReadWord(ram, TURN_PLAYER);
    const bool two = KdcReadWord(ram, TWO_PLAYER) == 1;
    for (unsigned seat = 0; seat < SEATS; ++seat) {
        const unsigned player = seat * 2;
        KdcBallMotion *ball = balls[seat];
        if (seat && !two) { ball[0].valid = ball[1].valid = false; break; }
        const double at[3] = {
            Fixed(ram, PLAYER_X_FRACTION + player, PLAYER_X_CELL + player) * KDC_CELL_LENGTH,
            Fixed(ram, PLAYER_Y_FRACTION + player, PLAYER_Y_CELL + player) * KDC_CELL_LENGTH,
            Fixed(ram, PLAYER_Z_FRACTION + player, PLAYER_Z_LEVEL + player) * (65536 / 23170.0) * KDC_STEP_LENGTH};
        const KdcBallLook look = KdcBallLookOf(rom, rom_size, PpuRenderVram(ppu), player);
        /* While it is this player's turn it looks where the shot will go. */
        const bool aims = player == turn_player && !KdcReadWord(ram, SHOT_STARTED);
        const double goal = aims ? KdcReadWord(ram, AIM_ANGLE) * PI / 180 : idle;
        ball_heading[seat] = remainder(ball_heading[seat] + 0.3 * remainder(goal - ball_heading[seat], 2 * PI), 2 * PI);
        ball[0] = ball[1];
        KdcBallStep(&ball[1], at, &look, ball_heading[seat]);
    }
    /* Stars turn as fast as the game says, and more and more slowly. */
    static const double kSpin[7] = {0.42, 0.33, 0.25, 0.18, 0.13, 0.09, 0.06};
    for (unsigned i = 0; i < TASKS; ++i) {
        const unsigned slot = 2 * i, level = KdcReadWord(ram, STAR_LEVEL + slot);
        const bool star = KdcReadWord(ram, TASK_TYPE + slot) == TASK_FOE &&
                          KdcReadWord(ram, TASK_CLONE_NUMBER + slot) < STAR_WITHOUT_OWNER;
        tasks[i].before = tasks[i].turn;
        if (star) tasks[i].turn += (KdcReadWord(ram, TASK_CLONE_PARENT + slot) == 1 ? 1 : -1) * kSpin[level < 7 ? level : 6];
        else tasks[i].turn = tasks[i].before = 0;
        tasks[i].star = star;
    }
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

static KdcProp *AddPart(const double body[9], const double middle[3], const double place[3], const double size[3],
                        const uint32_t colors[KDC_PROP_COLORS], uint32_t color, float opacity)
{
    KdcProp *p = Add();
    if (!p) return NULL;
    double axes[9], at[3];
    Scaled(body, size[0] * KDC_BALL_RADIUS, size[1] * KDC_BALL_RADIUS, size[2] * KDC_BALL_RADIUS, axes);
    for (unsigned row = 0; row < 3; ++row)
        at[row] = (middle[row] + KDC_BALL_RADIUS * (body[row * 3] * place[0] + body[row * 3 + 1] * place[1] +
                                                    body[row * 3 + 2] * place[2])) / kMetric[row];
    Shaped(p, KDC_SHAPE_SPHERE);
    memcpy(p->colors, colors, KDC_PROP_COLORS * sizeof(*colors));
    p->colors[0] = color;
    p->round = p->ramp = true;
    p->gloss = 0.55f;
    p->opacity = opacity;
    KdcPropPlace(p, axes, at);
    return p;
}

static void AddBall(const KdcPropsView *v, unsigned seat, const KdcOrbitSprite *sprite, const KdcBallMotion *ball)
{
    const uint32_t *row = v->obj_colors + 16 * (sprite->attributes >> 9 & 7);
    /* The places that the ball's pictures give the shades of a Kirby. */
    uint32_t colors[KDC_PROP_COLORS] = {row[5], row[4], row[3], row[6], Mixed(row[2], row[3]), row[1], row[2], row[7]};
    uint32_t feet[KDC_PROP_COLORS];
    for (unsigned i = 0; i < KDC_PROP_COLORS; ++i) colors[i] &= 0xffffff;
    memcpy(feet, colors, sizeof(feet));
    feet[1] = colors[6];
    feet[2] = Mixed(colors[6], 0x200010);

    double body[9];
    KdcBallMatrix(ball, false, body);
    const double legs = ball->legs, breath = 1 + 0.014 * legs * sin(ball->frames * 0.055);
    for (unsigned k = 0; k < 9; ++k) body[k] *= ball->size;
    for (unsigned k = 0; k < 3; ++k) body[6 + k] *= breath;
    /* However it is squashed, its lowest point stays on the ground. */
    const double low = KDC_BALL_RADIUS * sqrt(body[6] * body[6] + body[7] * body[7] + body[8] * body[8]);
    const double middle[3] = {sprite->x * kMetric[0], sprite->y * kMetric[1],
        sprite->z * kMetric[2] + low + (0.13 * legs - ball->sunk) * KDC_BALL_RADIUS};
    const unsigned first = props.count;
    const float opacity = (float)ball->solid;
    /* Not for a ball that goes down in the cup or falls off the course. */
    double slope[9], ground;
    const bool cue = opacity >= 1 && ball->sunk < 0.1 && OnGround(v->geometry, sprite->x, sprite->y, slope, &ground) &&
                     sprite->z > ground - 0.12;
    const KdcModelBinding *model = KdcModelPackFind(pack, KDC_MODEL_BALL, seat);
    KdcModelBinding facing = {0};
    if (model) {
        facing = *model;
        facing.turn += (float)PI;               /* a file looks along its z, a ball along its y */
    }
    if (!model || !AddModel(&facing, body, middle, v->seconds, opacity, cue)) {
        static const double kMiddle[3] = {0, 0, 0}, kWhole[3] = {1, 1, 1};
        KdcProp *p = AddPart(body, middle, kMiddle, kWhole, colors, colors[0], opacity);
        if (p) {
            p->face = true;
            const unsigned blink = (ball->frames + seat * 70) % 210;
            p->asleep = ball->asleep || (legs > 0.5 && (blink < 7 || (blink > 13 && blink < 19)));
            p->gloss = 0.8f;
            p->cue = cue;
        }
        /* Feet stand under the ball, or lie close to it and roll along. Arms go in altogether. */
        for (int side = -1; side <= 1; side += 2) {
            const double foot[3] = {side * (0.44 + 0.06 * legs), 0.30 + 0.06 * legs, -0.72 - 0.20 * legs};
            const double foot_size[3] = {0.25 + 0.10 * legs, 0.34 + 0.18 * legs, 0.22 + 0.05 * legs};
            AddPart(body, middle, foot, foot_size, feet, colors[4], opacity);
            if (legs < 0.05) continue;
            const double wave = 0.05 * sin(ball->frames * 0.055 + side);
            const double arm[3] = {side * (0.60 + 0.36 * legs), 0.16, -0.10 + wave};
            const double arm_size[3] = {0.30, 0.25, 0.23};
            AddPart(body, middle, arm, arm_size, colors, colors[0], opacity);
        }
    }
    AddShade(v, sprite->x, sprite->y, sprite->z, 1.25 * KDC_BALL_RADIUS * ball->size, 0.62 * opacity);
    AddActor(sprite->x, sprite->y, sprite->z, KDC_BALL_RADIUS * ball->size, 0, first);
}

/* ---- Everything ---------------------------------------------------------------------- */

static void AddStar(const KdcPropsView *v, const KdcOrbitSprite *s, unsigned task, const unsigned counts[16],
                    const uint32_t *palette)
{
    /* Its two most common light colours, the lighter one first. */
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
        p->colors[0] = base;
        p->colors[1] = shade;
        p->colors[2] = Mixed(shade, base >> 1 & 0x7f7f7f);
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
    enum { NOT_ONE, STAR, CUP, MODEL };
    uint8_t part[TASKS] = {0};
    const KdcModelBinding *models[TASKS] = {NULL};
    for (unsigned i = 0; i < TASKS; ++i) {
        const unsigned type = KdcReadWord(view->ram, TASK_TYPE + 2 * i), kind = KdcReadWord(view->ram, FOE_KIND + 2 * i);
        if (tasks[i].star) part[i] = STAR;
        else if (type == TASK_CUP) part[i] = CUP;
        else if (type == TASK_FOE ? kind < FOE_KINDS : type < 128) {
            models[i] = type == TASK_FOE ? KdcModelPackFind(pack, KDC_MODEL_FOE, kind) : KdcModelPackFind(pack, KDC_MODEL_TASK, type);
            if (models[i]) part[i] = MODEL;
        }
    }
    for (unsigned i = 0; i < count; ++i) {
        const KdcOrbitSprite *s = &sprites[i];
        const unsigned tile = s->attributes & 0x1ff;
        bool take = false;
        if (s->world) {
            for (unsigned seat = 0; seat < SEATS; ++seat) {
                const unsigned page = seat * 0x20;
                const KdcBallMotion *ball = &shown[seat];
                if (!ball->valid || !(ball->solid > 0)) continue;
                if (!s->ground && tile >= BALL_TILE + page && tile <= BALL_TILE + page + 8) {
                    if (!of_ball[seat]) { kept_ball[seat] = *s; of_ball[seat] = &kept_ball[seat]; }
                    take = ball->solid >= 1;
                } else if (s->ground && s->motion_id == 0x100u + 2 * seat) take = ball->solid >= 1;
            }
            const unsigned slot = (unsigned)(s->motion_id & 0xffffffffu) - 0x10000u;
            if (slot < 2 * TASKS && part[slot / 2]) {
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
        else {
            static const double kSame[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
            const double at[3] = {s->x * kMetric[0], s->y * kMetric[1], s->z * kMetric[2]};
            const unsigned first = props.count;
            if (AddModel(models[i], kSame, at, view->seconds, 1, false)) AddActor(s->x, s->y, s->z, 10, 8, first);
        }
    }
    for (unsigned seat = 0; seat < SEATS; ++seat)
        if (of_ball[seat]) AddBall(view, seat, of_ball[seat], &shown[seat]);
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

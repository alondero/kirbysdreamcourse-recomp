/* See card_ride.h. */
#include "card_ride.h"

#include "ball_figure.h"
#include "course_view.h"
#include "decomp_scene_memory.h"

#include <math.h>
#include <string.h>

enum {
    TASK_CARD_STAR = 0x88, TASK_STAR_SPARK = 0x84, SCENE_SCORE_CARD = 1, TASKS = 64,
    STARTS_AT = 0xff, WINNER_SPEED = 0xfffd,            /* of decomp_star_ride.c */
    PICTURE_WIDTH = 256, PICTURE_HEIGHT = 224, REACHES = 44,
    SPARK_SIZE = 7, RIDE_SIZE = 19,                     /* native pixels to a point */
};
/* The middle of the star in its picture, from the place of its task. */
#define STAR_DOWN 11.5f

void KdcCardRideCapture(const uint8_t *ram, int brightness, KdcCardRide *out)
{
    memset(out, 0, sizeof(*out));
    if (KdcReadWord(ram, CUP_SCENE_KIND) != SCENE_SCORE_CARD) return;
    out->light = (float)brightness / 15;
    unsigned sparks = 0;
    for (unsigned slot = 0; slot < 2 * TASKS; slot += 2) {
        const unsigned type = KdcReadWord(ram, TASK_TYPE + slot);
        const float x = (int16_t)KdcReadWord(ram, TASK_SCREEN_X + slot), y = (int16_t)KdcReadWord(ram, TASK_SCREEN_Y + slot);
        if (type == TASK_CARD_STAR) {
            const bool winner = KdcReadWord(ram, TASK_VELOCITY_Y + slot) == WINNER_SPEED;
            out->star[KdcReadWord(ram, TASK_CLONE_NUMBER + slot) != 0] =
                (KdcCardStar){y < PICTURE_HEIGHT + REACHES && y > -REACHES, x, y + STAR_DOWN, (STARTS_AT - y) / (winner ? 2.5f : 1.5f)};
            out->active = true;
        } else if (type == TASK_STAR_SPARK && sparks < KDC_CARD_SPARKS && y < PICTURE_HEIGHT + 16 && y > -16) {
            out->spark[sparks++] = (KdcCardStar){true, x, y, (float)slot * 9 - y};
        }
    }
}

static KdcCardStar Between(const KdcCardStar *a, const KdcCardStar *b, float t)
{
    KdcCardStar s = *b;
    /* One that was made or reused in this frame has not moved yet. */
    if (!a->shown || !b->shown || fabsf(a->y - b->y) > 12 || fabsf(a->x - b->x) > 12) return s;
    s.x = a->x + (b->x - a->x) * t;
    s.y = a->y + (b->y - a->y) * t;
    s.age = a->age + (b->age - a->age) * t;
    return s;
}

void KdcCardRideBetween(const KdcCardRide *from, const KdcCardRide *to, double alpha, KdcCardRide *out)
{
    const float t = (float)alpha;
    *out = *to;
    if (!from->active || !to->active) return;
    out->light = from->light + (to->light - from->light) * t;
    for (unsigned i = 0; i < 2; ++i) out->star[i] = Between(&from->star[i], &to->star[i], t);
    for (unsigned i = 0; i < KDC_CARD_SPARKS; ++i) out->spark[i] = Between(&from->spark[i], &to->spark[i], t);
}

typedef struct { float x, y, size, turn, rock, glow, light; } SparkContext;
typedef struct { float x, y, size; KdcRideFigure figure; } RideContext;

static void PaintSpark(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    (void)b; (void)u;
    const SparkContext *k = context;
    KdcSolidStarDraw(c, k->x, k->y, k->size, k->turn, k->rock, k->glow, k->light);
}

static void PaintRide(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    (void)b; (void)u;
    const RideContext *k = context;
    KdcRideDraw(c, k->x, k->y, k->size, &k->figure);
}

/* Nothing of it lies beside the game's picture. */
static bool Within(const KdcUiBox *p, float x, float y, float reach, KdcUiBox *out)
{
    const float x0 = fmaxf(p->x, x - reach), x1 = fminf(p->x + p->w, x + reach);
    const float y0 = fmaxf(p->y, y - reach), y1 = fminf(p->y + p->h, y + reach);
    *out = (KdcUiBox){x0, y0, x1 - x0, y1 - y0};
    return x1 > x0 && y1 > y0;
}

void KdcCardRidePaint(const KdcUi *ui, const KdcCardRide *ride, const KdcCardRideStyle *style)
{
    if (!ride->active || ride->light <= 0) return;
    const KdcUiBox *p = &ui->picture;
    const float across = p->w / (float)(PICTURE_WIDTH + 2 * style->extra), down = p->h / PICTURE_HEIGHT;
    KdcUiBox box;
    for (unsigned i = 0; i < KDC_CARD_SPARKS; ++i) {
        const KdcCardStar *s = &ride->spark[i];
        if (!s->shown) continue;
        SparkContext k;
        memset(&k, 0, sizeof(k));
        k.x = p->x + (s->x + (float)style->extra) * across;
        k.y = p->y + s->y * down;
        k.size = SPARK_SIZE * down;
        k.turn = s->age * 0.07f;
        k.rock = 0.35f * sinf(s->age * 0.05f);
        k.glow = 0.22f;
        k.light = ride->light;
        if (Within(p, k.x, k.y, 1.2f * k.size, &box)) KdcUiAdd(ui, box, PaintSpark, &k, sizeof(k));
    }
    for (unsigned i = 0; i < 2; ++i) {
        const KdcCardStar *s = &ride->star[i];
        if (!s->shown) continue;
        const float age = s->age, phase = age + 40 * (float)i, inwards = s->x < PICTURE_WIDTH / 2 ? 1 : -1;
        RideContext k;
        memset(&k, 0, sizeof(k));
        k.size = RIDE_SIZE * down;
        k.x = p->x + (s->x + (float)style->extra + 2.2f * sinf(phase * 0.065f)) * across;
        k.y = p->y + s->y * down;
        KdcRideFigure *f = &k.figure;
        f->character = style->character[i];
        memcpy(f->shades, style->shades[i], sizeof(f->shades));
        f->frames = (unsigned)fmaxf(0, phase);
        /* It sways from side to side, and turns to the card that its rider passes. */
        f->turn = inwards * 0.16f + 0.20f * sinf(phase * 0.075f);
        f->rock = -0.05f + 0.085f * cosf(phase * 0.065f);
        /* He bobs with it, and is pulled back as it comes up. */
        f->squash = 0.06f * sinf(phase * 0.20f) - 0.16f * expf(-fmaxf(0, age - 12) * 0.07f) * cosf(fmaxf(0, age - 12) * 0.30f);
        f->slides = 0.03f * sinf(phase * 0.09f);
        f->glow = 0.18f + 0.08f * sinf(age * 0.45f);
        f->light = ride->light;
        f->face = style->face;
        if (Within(p, k.x, k.y, 2.15f * k.size, &box)) KdcUiAdd(ui, box, PaintRide, &k, sizeof(k));
    }
}

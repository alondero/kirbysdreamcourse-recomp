/* The stars of the score card: what is read of the game's memory, and what is painted from it. With
 * an argument it writes a picture of all characters there, as a PPM. */
#include "card_ride.h"

#include "character_archetypes.h"
#include "casual_rules.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { STAR = 0x88, FIGURE = 0x89, SPARK = 0x84, WIDTH = 1280, HEIGHT = 720 };

unsigned KdcRules(void) { return 0; }
bool KdcFlowOnInside(uint32_t pc, KdcFlowHandler with) { (void)pc; (void)with; return true; }
bool KdcFlowOn(uint32_t pc, KdcFlowHandler with) { (void)pc; (void)with; return true; }

static uint8_t ram[0x20000];
static KdcUiPicture picture;

static void Word(unsigned at, unsigned value)
{
    ram[at] = (uint8_t)value;
    ram[at + 1] = (uint8_t)(value >> 8);
}

static void Task(unsigned i, unsigned type, unsigned player, int x, int y)
{
    Word(TASK_TYPE + 2 * i, type);
    Word(TASK_CLONE_NUMBER + 2 * i, player);
    Word(TASK_SCREEN_X + 2 * i, (unsigned)x & 0xffff);
    Word(TASK_SCREEN_Y + 2 * i, (unsigned)y & 0xffff);
    Word(TASK_VELOCITY_Y + 2 * i, player ? 0xfffe : 0xfffd);
}

static KdcUi Ui(uint32_t now)
{
    KdcUi ui;
    const KdcUiBox all = {0, 0, WIDTH, HEIGHT}, middle = {160, 0, 960, HEIGHT};
    KdcUiBegin(&ui, WIDTH, HEIGHT, all, middle, 1, now);
    return ui;
}

static void Read(void)
{
    KdcCardRide r;
    Task(4, STAR, 0, 32, 177);
    Task(5, FIGURE, 0, 32, 177);
    Task(6, STAR, 1, 224, 255);
    Task(7, SPARK, 0, 40, 200);
    Task(8, SPARK, 0, 40, -900);
    Word(CUP_SCENE_KIND, 0);                            /* the sparks at a cup are the same tasks */
    KdcCardRideCapture(ram, 15, &r);
    CHECK(!r.active);
    Word(CUP_SCENE_KIND, 1);
    KdcCardRideCapture(ram, 15, &r);
    CHECK(r.active && r.light == 1 && r.star[0].shown && r.star[1].shown);
    CHECK(r.star[0].x == 32 && fabsf(r.star[0].age - 78 / 2.5f) < 0.01f && r.star[1].age == 0);
    CHECK(r.spark[7].shown && !r.spark[8].shown);

    /* Between two frames they are between their places, and one that starts again is not. */
    KdcCardRide next, between;
    Task(4, STAR, 0, 32, 174);
    Task(7, SPARK, 0, 90, 30);
    KdcCardRideCapture(ram, 5, &next);
    KdcCardRideBetween(&r, &next, 0.5, &between);
    CHECK(fabsf(between.star[0].y - (r.star[0].y - 1.5f)) < 0.01f && fabsf(between.light - 2 / 3.0f) < 0.01f);
    CHECK(between.spark[7].x == 90 && between.spark[7].y == 30);
    /* Far above the picture there is nothing to paint. */
    Task(4, STAR, 0, 32, -60);
    KdcCardRideCapture(ram, 15, &r);
    CHECK(r.active && !r.star[0].shown);
}

static unsigned Painted(int x0, int x1, uint64_t *light)
{
    unsigned count = 0;
    *light = 0;
    for (int y = 0; y < picture.height; ++y)
        for (int x = x0; x < x1; ++x) {
            const uint32_t c = picture.pixels[y * picture.width + x];
            if (c >> 24) ++count;
            *light += (c >> 16 & 255) + (c >> 8 & 255) + (c & 255);
        }
    return count;
}

static void Paint(const char *out)
{
    static uint32_t sheet[HEIGHT][WIDTH];
    KdcCardRideStyle style;
    memset(&style, 0, sizeof(style));
    const KdcPlayerLook look = {0};
    uint64_t bright, half, side;
    for (unsigned who = 0; who < KDC_CHARACTER_COUNT; ++who) {
        KdcPlayerLook looks[2] = {look, look};
        looks[0].color = looks[1].color = KDC_COLOR_ORIGINAL;
        KdcCardRide r;
        memset(&r, 0, sizeof(r));
        r.active = true;
        r.light = 1;
        r.star[0] = (KdcCardStar){true, 32, 110, 60};
        r.spark[0] = (KdcCardStar){true, 60, 190, 20};
        style.character[0] = (int)who;
        KdcCosmeticsShades(0, &looks[0], style.shades[0]);
        KdcUi ui = Ui(1000 + 100 * who);
        KdcCardRidePaint(&ui, &r, &style);
        CHECK(KdcUiEnd(&picture));
        /* About as large as the sprite, on the left of the picture and nowhere else. */
        const unsigned at = Painted(160, 480, &bright);
        CHECK(at > 7000 && at < 24000);
        CHECK(Painted(0, 160, &side) == 0 && Painted(480, WIDTH, &side) == 0);
        for (int y = 0; y < HEIGHT; ++y)
            for (int x = 0; x < 250; ++x) sheet[y][x + 250 * (int)who] = picture.pixels[y * picture.width + x + 160];
        /* It goes dark with the game's picture, but does not get thinner. */
        r.light = 0.5f;
        ui = Ui(1050 + 100 * who);
        KdcCardRidePaint(&ui, &r, &style);
        CHECK(KdcUiEnd(&picture));
        CHECK(Painted(160, 480, &half) == at && half > bright * 45 / 100 && half < bright * 55 / 100);
    }
    if (!out) return;
    FILE *f = fopen(out, "wb");
    CHECK(f);
    fprintf(f, "P6\n%d %d\n255\n", WIDTH, HEIGHT);
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            const uint32_t c = sheet[y][x], rest = 255 - (c >> 24);
            fputc((int)((c >> 16 & 255) + 40 * rest / 255), f);
            fputc((int)((c >> 8 & 255) + 60 * rest / 255), f);
            fputc((int)((c & 255) + 130 * rest / 255), f);
        }
    CHECK(fclose(f) == 0);
}

int main(int argc, char **argv)
{
    Read();
    Paint(argc > 1 ? argv[1] : NULL);
    puts("card ride: ok");
    return 0;
}

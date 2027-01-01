/* The modern HUD without a ROM: what it reads, where it stands at every window, and how it moves. */
#include "course_view.h"
#include "decomp_ability_names.h"
#include "decomp_routines.h"
#include "decomp_scene_memory.h"
#include "modern_hud.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static uint8_t ram[0x20000], kept[0x20000];
static uint16_t map[32 * 32];
static uint8_t material[12 * 9];
static float height[12 * 9];

static void Put(unsigned a, unsigned v) { ram[a] = (uint8_t)v; ram[a + 1] = (uint8_t)(v >> 8); }

static void Hole(bool versus)
{
    memset(ram, 0, sizeof(ram));
    for (int i = 0; i < 32 * 32; ++i) {
        map[i] = (uint16_t)(0x1000 + i);
        Put(KDC_SCENERY_TILES + 2 * (unsigned)i, map[i]);
    }
    Put(TWO_PLAYER, versus);
    Put(COURSE, 2); Put(HOLE, 4);
    Put(SHOT_NUMBER, 7); Put(HOLE_WINNER, 0xffff);
    Put(PLAYER_ENERGY, 3); Put(PLAYER_2_ENERGY, 5); Put(LIVES, 2);
    Put(TOTAL_SCORE, 12); Put(TOTAL_SCORE_PLAYER_2, 9);
    Put(PLAYER_STARS, 1); Put(GOAL_STARS, 1);
    Put(PLAYER_ABILITY, 7); Put(PLAYER_2_ABILITY, 14); Put(PLAYER_ABILITY_SPENT, 1);
    Put(PLAYER_X_CELL, 6); Put(PLAYER_X_FRACTION, 0x8000); Put(PLAYER_Y_CELL, 3);
    Put(POWER_MAX, 63); Put(SPIN_SIDE, 6); Put(SPIN_AHEAD, 6); Put(CHOSEN_SPIN_AHEAD, 6);
    Put(SPIN_TASK, 0xffff);
    for (unsigned i = 0; i < 32; i += 2) Put(FOE_OBJECTS + i, 0xffff);
    for (unsigned i = 0; i < 3; ++i) {
        Put(FOE_OBJECTS + 2 * i, 4 + 2 * i);
        Put(OBJECT_KIND + 4 + 2 * i, 0x4c);
        Put(OBJECT_TASK + 4 + 2 * i, 10 + 2 * i);
        Put(OBJECT_X + 4 + 2 * i, 5 + i);
        Put(OBJECT_Y + 4 + 2 * i, 2);
        Put(TASK_TYPE + 10 + 2 * i, 0x49);
    }
    Put(OBJECT_KIND, 2); Put(OBJECT_KIND + 2, 2); Put(OBJECT_KIND + 10, 0xffff);
}

static KdcHudSnapshot Capture(void)
{
    KdcHudSnapshot s;
    memcpy(kept, ram, sizeof(ram));
    KdcHudCapture(ram, true, KdcNativePanelOf(map, ram), 15, &s);
    CHECK(!memcmp(kept, ram, sizeof(ram)));
    return s;
}

static void Panel(int power, int started)
{
    Put(SPIN_TASK, 40); Put(TASK_TYPE + 40, 0x10); Put(SHOT_STARTED, (unsigned)started); Put(POWER, (unsigned)power);
}

static void Reading(void)
{
    Hole(false);
    KdcHudSnapshot s = Capture();
    CHECK(s.active && !s.versus && !s.panel && s.course == 3 && s.hole == 5 && s.shot == 7 && s.opacity == 1);
    CHECK(s.player[0].energy == 3 && s.player[0].energy_max == 4 && s.player[0].lives == 2);
    CHECK(s.player[0].ability == 7 && s.player[0].ability_spent && !s.player[0].hurt);
    CHECK(fabsf(s.player[0].x - 6.5f) < 1e-5f && s.player[0].y == 3 && s.foes == 3 && !s.open_cup);
    CHECK(s.foe[1].x == 6.5f && s.foe[1].y == 2.5f && !s.foe[1].star);
    Put(TASK_CALLBACK_PC + 12, (uint16_t)AT_FoeStarUpdate);
    Put(OBJECT_KIND + 10, 8); Put(OBJECT_X + 10, 9); Put(OBJECT_Y + 10, 7); Put(OBJECT_KIND + 12, 0xffff);
    s = Capture();
    CHECK(s.foe[1].star && !s.foe[0].star && s.open_cup && s.cup_x == 9.5f && s.cup_y == 7.5f);

    Hole(true);
    Put(TURN_PLAYER, 2);
    s = Capture();
    CHECK(s.versus && s.turn == 1 && s.shot == 7 && s.player[1].turn && !s.player[0].turn);
    CHECK(s.player[0].stars == 12 && s.player[1].stars == 9 && s.player[0].hole_stars == 2);
    CHECK(s.player[1].energy == 5 && s.player[1].energy_max == 6 && s.player[1].hurt && !s.player[1].ability);

    /* The UFO's seconds, only while it flies and has touched nothing. */
    Hole(false);
    Put(PLAYER_EFFECT, UFO); Put(ABILITY_COUNT, 600);
    CHECK(Capture().player[0].seconds == -1);    /* still being announced */
    Put(ABILITY_TIME, 615);
    CHECK(Capture().player[0].seconds == 10);
    Put(ABILITY_COUNT, 59);
    CHECK(Capture().player[0].seconds == 0);
    Put(ABILITY_COUNT, 0xffff);
    CHECK(Capture().player[0].seconds == 0);
    Put(ABILITY_COUNT, 300); Put(UFO_CONTACT, 1);
    CHECK(Capture().player[0].seconds == -1);
    Put(UFO_CONTACT, 0); Put(PLAYER_EFFECT, STONE);
    CHECK(Capture().player[0].seconds == -1);

    Hole(true);
    Put(TURN_PLAYER, 2);
    Put(HOLE_WINNER, 2); /* what stands in the ability then is not a reaction */
    s = Capture();
    CHECK(s.player[1].won && !s.player[0].won && !s.player[1].hurt && !s.player[1].present);

    /* What keeps its own screen. */
    static const unsigned away[] = {DEMO_MODE, LESSON, FINAL_BATTLE};
    for (int i = 0; i < 3; ++i) {
        Hole(false);
        Put(away[i], 1);
        CHECK(!Capture().active);
    }
    Hole(false);
    KdcHudCapture(ram, false, KDC_NATIVE_NONE, 15, &s);
    CHECK(!s.active);
    KdcHudCapture(ram, true, KDC_NATIVE_NONE, 0, &s);
    CHECK(!s.active);
    KdcHudCapture(ram, true, KDC_NATIVE_NONE, 6, &s);
    CHECK(s.active && s.opacity > 0.3f && s.opacity < 0.5f);
}

static void NativePanels(void)
{
    Hole(false);
    CHECK(KdcNativePanelOf(map, ram) == KDC_NATIVE_NONE);
    /* The status bar as the game built it, and a number that changed a frame early. */
    for (int i = 0; i < 6 * 32; ++i) {
        Put(0xe2dc + 2 * (unsigned)i, 0x3400 + (unsigned)i);
        if (i % 32 > 1 && i % 32 < 30) map[21 * 32 + i] = (uint16_t)(0x3400 + i);
    }
    CHECK(KdcNativePanelOf(map, ram) == KDC_NATIVE_STATUS && Capture().active);
    for (int i = 0; i < 4; ++i) map[23 * 32 + 10 + i] = 0x77;
    CHECK(KdcNativePanelOf(map, ram) == KDC_NATIVE_STATUS);
    /* The pause menu stands in the same rows with cells of its own. */
    for (int i = 0; i < 6 * 32; ++i) if (i % 32 > 1 && i % 32 < 30) map[21 * 32 + i] = 0x2045;
    CHECK(KdcNativePanelOf(map, ram) == KDC_NATIVE_WINDOW && !Capture().active);
    /* Anything of size higher up. */
    Hole(false);
    for (int i = 0; i < 8; ++i) map[9 * 32 + 12 + i] = 0x55;
    CHECK(KdcNativePanelOf(map, ram) == KDC_NATIVE_WINDOW);
    /* The columns of stars belong to a match only. */
    Hole(true);
    for (int row = 1; row < 21; ++row) map[row * 32 + 1] = map[row * 32 + 30] = 0x66;
    CHECK(KdcNativePanelOf(map, ram) == KDC_NATIVE_NONE && Capture().active);
    Put(TWO_PLAYER, 0);
    CHECK(KdcNativePanelOf(map, ram) == KDC_NATIVE_WINDOW);
}

static void Between(void)
{
    Hole(false);
    Panel(20, 1);
    const KdcHudSnapshot a = Capture();
    Put(POWER, 22); Put(SPIN_SIDE, 12); Put(PLAYER_X_CELL, 7);
    KdcHudSnapshot b = Capture(), s;
    CHECK(a.panel && a.power_on && a.power == 20 && b.spin_side == 1 && a.spin_side == 0);
    KdcHudBetween(&a, &b, 0, &s);
    CHECK(s.power == 20 && s.spin_side == 0 && fabsf(s.player[0].x - 6.5f) < 1e-5f);
    KdcHudBetween(&a, &b, 0.5, &s);
    CHECK(fabsf(s.power - 21) < 1e-5f && fabsf(s.spin_side - 0.5f) < 1e-5f && fabsf(s.player[0].x - 7) < 1e-5f);
    KdcHudBetween(&a, &b, 1, &s);
    CHECK(s.power == 22 && s.spin_side == 1);
    b.player[0].x = 11; /* put back to the tee: no travelling */
    KdcHudBetween(&a, &b, 0.5, &s);
    CHECK(s.player[0].x == 11);
    b.hole = 6;
    KdcHudBetween(&a, &b, 0.5, &s);
    CHECK(s.power == 22);
    /* While the panel slides in there is no power yet. */
    Panel(-1, 1);
    CHECK(Capture().panel && !Capture().power_on);
    Panel(0, 0);
    CHECK(Capture().panel && !Capture().power_on);
}

/* ---- Drawing ---- */

static KdcHudStyle style;
static KdcUiPicture picture;
static uint32_t now;

static KdcUi Draw(const KdcHudSnapshot *s, int w, int h, KdcUiBox safe, KdcUiBox shown)
{
    KdcUi ui;
    KdcUiBegin(&ui, w, h, safe, shown, 1, now += 16);
    KdcHudPaint(&ui, s, &style);
    CHECK(KdcUiEnd(&picture) == s->active);
    return ui;
}

static void Places(void)
{
    static const struct { const char *name; int w, h; KdcUiBox safe, picture; } windows[] = {
        {"4:3", 960, 720, {0, 0, 960, 720}, {0, 0, 960, 720}},
        {"16:9", 1280, 720, {0, 0, 1280, 720}, {0, 0, 1280, 720}},
        {"16:9 with a 4:3 picture", 1920, 1080, {0, 0, 1920, 1080}, {240, 0, 1440, 1080}},
        {"16:10 Deck", 1280, 800, {0, 0, 1280, 800}, {0, 40, 1280, 720}},
        {"21:9", 3440, 1440, {0, 0, 3440, 1440}, {0, 0, 3440, 1440}},
        {"32:9", 5120, 1440, {0, 0, 5120, 1440}, {0, 0, 5120, 1440}},
        {"4K", 3840, 2160, {0, 0, 3840, 2160}, {0, 0, 3840, 2160}},
        {"phone, landscape", 2400, 1080, {110, 0, 2180, 1040}, {110, 0, 2180, 1040}},
        {"phone, portrait", 1080, 2400, {0, 96, 1080, 2240}, {0, 700, 1080, 810}},
        {"small", 512, 448, {0, 0, 512, 448}, {0, 0, 512, 448}},
    };
    static const int scales[] = {75, 100, 125, 150};
    for (size_t i = 0; i < sizeof(windows) / sizeof(windows[0]); ++i)
        for (int k = 0; k < 4; ++k)
            for (int versus = 0; versus < 2; ++versus) {
                Hole(versus != 0);
                Panel(30, 1);
                const KdcHudSnapshot s = Capture();
                style.scale = scales[k];
                const KdcUi ui = Draw(&s, windows[i].w, windows[i].h, windows[i].safe, windows[i].picture);
                KdcHudLayout l;
                KdcHudArrange(&s, &ui, style.scale, style.map_w, style.map_h, &l);
                KdcUiBox boxes[16];
                const int count = KdcUiBoxes(boxes, 16);
                CHECK(count == 4 + versus);
                const float to = (float)ui.width / (float)windows[i].w;
                const KdcUiBox in = {fmaxf(windows[i].safe.x, windows[i].picture.x) * to, fmaxf(windows[i].safe.y, windows[i].picture.y) * to,
                                     fminf(windows[i].safe.w, windows[i].picture.w) * to, fminf(windows[i].safe.h, windows[i].picture.h) * to};
                float sum = 0;
                for (int a = 0; a < count; ++a) {
                    const KdcUiBox p = boxes[a];
                    if (p.x < in.x - 1 || p.y < in.y - 1 || p.x + p.w > in.x + in.w + 1 || p.y + p.h > in.y + in.h + 1) {
                        fprintf(stderr, "%s at %d%%: part %d is outside: %g %g %g %g\n", windows[i].name, scales[k], a, p.x, p.y, p.w, p.h);
                        exit(1);
                    }
                    sum += p.w * p.h;
                    for (int b = 0; b < a; ++b) {
                        const KdcUiBox q = boxes[b];
                        if (p.x < q.x + q.w && q.x < p.x + p.w && p.y < q.y + q.h && q.y < p.y + p.h) {
                            fprintf(stderr, "%s at %d%%: parts %d and %d overlap\n", windows[i].name, scales[k], a, b);
                            exit(1);
                        }
                    }
                }
                CHECK(sum < 0.18f * in.w * in.h);
                CHECK(l.unit > 0.4f * ui.unit * (float)scales[k] / 100);
            }
    style.scale = 100;
}

/* Where the filling of the meter ends: the rightmost column that is white over its whole height. */
static double Edge(const KdcUi *ui, const KdcHudSnapshot *s)
{
    KdcHudLayout l;
    KdcHudArrange(s, ui, style.scale, style.map_w, style.map_h, &l);
    const KdcUiBox b = l.box[KDC_HUD_METER];
    const int y = (int)(b.y + 38 * l.unit);
    double weight = 0, sum = 0;
    for (int x = (int)(b.x + 86 * l.unit); x < (int)(b.x + b.w - 8 * l.unit); ++x) {
        const uint32_t p = picture.pixels[y * picture.width + x];
        const double white = (double)(p & 255) / 255 > 0.45 ? (double)(p & 255) / 255 : 0;
        weight += white;
        sum += white * x;
    }
    CHECK(weight > 0);
    return sum / weight;
}

static void Meter(void)
{
    Hole(false);
    Panel(10, 1);
    const KdcHudSnapshot a = Capture();
    Put(POWER, 11);
    const KdcHudSnapshot b = Capture();
    double last = -1;
    for (int step = 0; step <= 8; ++step) {
        KdcHudSnapshot s;
        KdcHudBetween(&a, &b, step / 8.0, &s);
        const KdcUi ui = Draw(&s, 1920, 1080, (KdcUiBox){0, 0, 1920, 1080}, (KdcUiBox){0, 0, 1920, 1080});
        const double at = Edge(&ui, &s);
        CHECK(at > last);
        CHECK(step == 0 || at - last < 3);
        last = at;
        if (step == 4) CHECK(picture.changed_count == 1 && picture.changed[0][2] < 700); /* the meter alone */
    }
    /* Still: nothing is painted. */
    Draw(&b, 1920, 1080, (KdcUiBox){0, 0, 1920, 1080}, (KdcUiBox){0, 0, 1920, 1080});
    Draw(&b, 1920, 1080, (KdcUiBox){0, 0, 1920, 1080}, (KdcUiBox){0, 0, 1920, 1080});
    CHECK(picture.changed_count == 0);
    /* And gone when the game's own screens come. */
    KdcHudSnapshot none = {0};
    Draw(&none, 1920, 1080, (KdcUiBox){0, 0, 1920, 1080}, (KdcUiBox){0, 0, 1920, 1080});
    KdcUiBox boxes[4];
    CHECK(KdcUiBoxes(boxes, 4) == 0);
}

int main(void)
{
    style = (KdcHudStyle){.numbers = true, .scale = 100, .name = {"Player 1", "CPU medium"}, .color = {0xf08ab0, 0xf0c840},
                          .character = {0, 1}, .map_w = 12, .map_h = 9, .map_material = material, .map_height = height,
                          .map_revision = 1, .last_power = {0.6f, -1}};
    for (int i = 0; i < 12 * 9; ++i) {
        material[i] = i % 11 == 0 ? 0xff : (uint8_t)(i % 7);
        height[i] = (float)(i % 5) / 5;
    }
    Reading();
    NativePanels();
    Between();
    Places();
    Meter();
    puts("modern HUD passed");
    return 0;
}

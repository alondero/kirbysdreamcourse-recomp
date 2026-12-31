/* Modern aiming without the game: headings from a stick and a pointer, and the turning, against
 * the game's own rules (KdcAimPass is $81:B555; tests/test_modern_feel_runtime.py has the game). */
#include "aim_controller.h"
#include "editor_pointer.h"
#include "kdc_config.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static const double pi = 3.14159265358979323846;

static double Off(double a, double b) { return fabs(remainder(a - b, 360)); }

/* Where a step from the ball along a heading goes on the screen, as an angle, y down. */
static double OnScreen(const KdcCourseCamera *camera, double heading)
{
    const double x = camera->target_x + cos(heading * pi / 180), y = camera->target_y + sin(heading * pi / 180);
    const KdcCameraPoint from = KdcCameraProject(camera, camera->target_x, camera->target_y, camera->target_z, 256, 224);
    const KdcCameraPoint to = KdcCameraProject(camera, x, y, camera->target_z, 256, 224);
    return atan2(to.y - from.y, to.x - from.x) * 180 / pi;
}

static void Stick(void)
{
    /* The original view: right on the screen is 45 degrees, up 135, left 225, down 315; a
     * camera turned by a quarter adds a quarter. */
    static const int yaws[] = {0, 45, 90, 180, 270};
    for (unsigned i = 0; i < 5; ++i) {
        const KdcCourseCamera camera = {.yaw = yaws[i] * pi / 180, .zoom = 1, .target_x = 7, .target_y = -3, .target_z = 2};
        for (int direction = 0; direction < 8; ++direction) {
            const double screen = direction * pi / 4;
            double heading;
            CHECK(KdcAimFromStick(&camera, cos(screen), sin(screen), 0.25, &heading));
            CHECK(heading >= 0 && heading < 360);
            CHECK(Off(OnScreen(&camera, lround(heading)), direction * 45) <= 2.1);      /* a course degree is up to two there */
            /* By hand: the screen is 32 (x + y) wide and 16 (x - y) deep, turned. */
            const double right = cos(screen), deep = 2 * sin(screen), c = cos(camera.yaw), s = sin(camera.yaw);
            const double a = c * right + s * deep, b = -s * right + c * deep;
            CHECK(Off(heading, atan2(a - b, a + b) * 180 / pi) <= 1);
            if (!(direction & 1) && !(yaws[i] % 90)) {
                static const int plain[] = {45, 315, 225, 135};
                CHECK(Off(heading, plain[direction / 2] + yaws[i]) <= 1);
            }
        }
        double heading = -1;
        CHECK(!KdcAimFromStick(&camera, 0.24, 0, 0.25, &heading) && !KdcAimFromStick(&camera, 0.17, -0.17, 0.25, &heading));
        CHECK(!KdcAimFromStick(&camera, 0, 0, 0, &heading) && !KdcAimFromStick(&camera, NAN, 1, 0.25, &heading) && heading == -1);
        CHECK(KdcAimFromStick(&camera, 0.26, 0, 0.25, &heading));
    }
}

static void Pointer(void)
{
    static const double zooms[] = {0.5, 1, 2};
    static const int widths[] = {256, 342, 682};
    for (unsigned z = 0; z < 3; ++z) for (unsigned w = 0; w < 3; ++w) for (int yaw = 0; yaw < 360; yaw += 45)
        for (int at = 0; at < 360; at += 5) {
            const double ball[3] = {9.25, 4.5, 3};
            const KdcCourseCamera camera = {.yaw = yaw * pi / 180, .zoom = zooms[z], .target_x = 9.25, .target_y = 4.5,
                .target_z = 2.5, .lead_x = 1.5, .lead_y = -0.75, .shake_x = 1};
            const double x = ball[0] + 2.5 * cos(at * pi / 180), y = ball[1] + 2.5 * sin(at * pi / 180);
            const KdcCameraPoint point = KdcCameraProject(&camera, x, y, ball[2], widths[w], 224);
            double heading;
            CHECK(KdcAimFromPointer(&camera, point.x, point.y, widths[w], 224, ball, &heading));
            CHECK(Off(heading, at) < 1e-6);
            const KdcCameraPoint self = KdcCameraProject(&camera, ball[0], ball[1], ball[2], widths[w], 224);
            CHECK(!KdcAimFromPointer(&camera, self.x + 3, self.y - 3, widths[w], 224, ball, &heading));
        }
}

static void Turning(void)
{
    CHECK(KdcAimArc(350, 10) == 20 && KdcAimArc(10, 350) == -20 && KdcAimArc(0, 180) == -180 && KdcAimArc(1, 180) == 179);
    unsigned total = 0, most = 0;
    for (int from = 0; from < 360; ++from) for (int to = 0; to < 360; ++to) {
        KdcAimState state = {from, 0, 0};
        unsigned frames = 0;
        for (unsigned rest = 0; rest < 3;) {
            const unsigned held = KdcAimSteer(&state, to, false);
            CHECK((held & (KDC_PAD_LEFT | KDC_PAD_RIGHT)) != (KDC_PAD_LEFT | KDC_PAD_RIGHT) && !(held & ~KDC_PAD_TURN));
            frames += KdcAimPass(&state, held) ? 1 + KDC_AIM_BUSY : 1;
            rest = state.angle == to && !held ? rest + 1 : 0;
            CHECK(frames < 90);
        }
        frames -= 3;
        total += frames;
        if (frames > most) most = frames;
    }
    printf("a turn takes %.1f frames, at most %u\n", total / (360.0 * 360), most);
    CHECK(most <= 60 && total / (360 * 360) < 38);
    /* The short way over the seam. */
    KdcAimState seam = {356, 0, 0};
    CHECK(KdcAimSteer(&seam, 2, true) == KDC_PAD_LEFT);
    seam.angle = 2;
    CHECK(KdcAimSteer(&seam, 356, true) == KDC_PAD_RIGHT);
}

/* The game, answering `lag` frames late. */
typedef struct Game {
    KdcAimState state;
    unsigned busy, lag, now, sent[64], loft, shots;
} Game;
static KdcAimController aim;
static KdcAimModel model;
static KdcAimOptions options = {KDC_MOUSE_POINT, KDC_WHEEL_LOFT};
static KdcAimPhase phase = KDC_AIM_TURN;

static unsigned Frame(Game *game, const KdcAimSample *sample, unsigned pad)
{
    KdcAimContext context = {.phase = phase, .state = game->state, .settled = true, .loft = (int)game->loft,
        .have_view = true, .view = {.zoom = 1}, .width = 256, .height = 224};
    if (game->lag) KdcAimModelRead(&model, &context);
    const unsigned out = KdcAimControl(&aim, &options, &context, sample, pad);
    if (game->lag) KdcAimModelWrite(&model, out);
    game->sent[game->now % 64] = out;
    const unsigned seen = game->now >= game->lag ? game->sent[(game->now - game->lag) % 64] : 0;
    ++game->now;
    if (game->busy) { --game->busy; return out; }
    const unsigned pressed = seen & ~game->state.held;
    if (pressed & KDC_PAD_A) ++game->shots;
    if ((pressed & KDC_PAD_UP) && game->loft < 2) ++game->loft;
    if ((pressed & KDC_PAD_DOWN) && game->loft) --game->loft;
    if (KdcAimPass(&game->state, seen)) game->busy = KDC_AIM_BUSY;
    return out;
}
static Game Start(unsigned lag, int angle)
{
    aim = (KdcAimController){0};
    model = (KdcAimModel){0};
    phase = KDC_AIM_TURN;
    return (Game){.state = {angle, 0, 0}, .lag = lag, .loft = 1};
}

static void Controller(void)
{
    for (unsigned lag = 0; lag <= 12; lag += 4) {
        const unsigned time = 60 + 2 * lag;
        Game game = Start(lag, 10);
        KdcAimSample sample = {.stick_x = -1, .dead_zone = 0.25, .stick_buttons = KDC_PAD_LEFT};
        /* The stick's own direction does not reach the game, and a flick is enough. */
        for (unsigned i = 0; i < 6; ++i) CHECK((Frame(&game, &sample, KDC_PAD_LEFT) & KDC_PAD_LEFT) == 0 || i);
        sample.stick_x = 0; sample.stick_buttons = 0;
        for (unsigned i = 0; i < time; ++i) Frame(&game, &sample, 0);
        CHECK(game.state.angle == 225);
        for (unsigned i = 0; i < 60; ++i) CHECK(!Frame(&game, &sample, 0));

        /* A sweep all around: it follows, and arrives. */
        for (unsigned i = 0; i <= 240; ++i) {
            sample.stick_x = cos(i * pi / 60); sample.stick_y = sin(i * pi / 60);
            Frame(&game, &sample, 0);
        }
        sample.stick_x = 1; sample.stick_y = 0;
        for (unsigned i = 0; i < 2 * time + 60; ++i) Frame(&game, &sample, 0);
        CHECK(game.state.angle == 45);

        /* The pad goes first, at once, and the stick's old target is gone. */
        sample.stick_x = 0;
        for (unsigned i = 0; i < 30 + lag; ++i) Frame(&game, &sample, 0);
        CHECK(Frame(&game, &sample, KDC_PAD_RIGHT) == KDC_PAD_RIGHT);
        for (unsigned i = 0; i < 60; ++i) CHECK(!Frame(&game, &sample, 0));
        CHECK(game.state.angle == 44);

        /* A click aims first and shoots then; once. */
        game = Start(lag, 0);
        sample = (KdcAimSample){.mouse = true, .mouse_x = 128, .mouse_y = 112};
        Frame(&game, &sample, 0);
        sample.mouse_x = 28;
        sample.mouse_buttons = KDC_AIM_MOUSE_LEFT;
        Frame(&game, &sample, 0);
        sample.mouse_buttons = 0;
        while (!game.shots) { Frame(&game, &sample, 0); CHECK(game.now < 200); }
        CHECK(game.state.angle == 225);
        for (unsigned i = 0; i < 80; ++i) Frame(&game, &sample, 0);
        CHECK(game.shots == 1);

        /* The wheel: notches up and down, never past the ends. */
        game = Start(lag, 0);
        sample = (KdcAimSample){.wheel = 3};
        Frame(&game, &sample, 0);
        sample.wheel = 0;
        for (unsigned i = 0; i < 60; ++i) Frame(&game, &sample, 0);
        CHECK(game.loft == 2 && !game.state.angle);
    }
}

static void Fine(void)
{
    /* Held for 80 frames: a degree every eight, half of the four that the game's single
     * steps take, and it stops with the stick. */
    unsigned turned[2];
    for (int fine = 0; fine < 2; ++fine) {
        Game game = Start(0, 0);
        KdcAimSample sample = {.stick_x = -1, .dead_zone = 0.25, .fine = fine};
        for (unsigned i = 0; i < 80; ++i) Frame(&game, &sample, 0);
        turned[fine] = (unsigned)abs(KdcAimArc(0, game.state.angle));
        sample.stick_x = 0;
        const int angle = game.state.angle;
        for (unsigned i = 0; i < 40; ++i) Frame(&game, &sample, 0);
        CHECK(!fine || game.state.angle == angle);
    }
    CHECK(turned[0] == 135 && turned[1] == 10);
    /* With the other hand on the trigger, one degree at a time from anywhere. */
    KdcAimState state = {0, 0, 0};
    unsigned steps = 0;
    while (state.angle != 20) { KdcAimPass(&state, KdcAimSteer(&state, 20, true)); CHECK(++steps < 60); }
    CHECK(steps == 39);
}

static void MouseModes(void)
{
    /* Slingshot: pull to the lower left, let go: the shot goes to the upper right. */
    options.mouse = KDC_MOUSE_SLINGSHOT;
    Game game = Start(0, 0);
    KdcAimSample sample = {.mouse = true, .mouse_x = 50, .mouse_y = 60};
    for (unsigned i = 0; i < 5; ++i) { sample.mouse_x += 9; CHECK(!Frame(&game, &sample, 0)); }  /* a hover does nothing */
    sample.mouse_buttons = KDC_AIM_MOUSE_LEFT;
    Frame(&game, &sample, 0);
    sample.mouse_x -= 40;
    for (unsigned i = 0; i < 60; ++i) Frame(&game, &sample, 0);
    CHECK(game.state.angle == 45 && !game.shots);
    sample.mouse_buttons = 0;
    for (unsigned i = 0; i < 20; ++i) Frame(&game, &sample, 0);
    CHECK(game.shots == 1);

    /* Off: no click, no wheel, no aim. */
    options.mouse = KDC_MOUSE_OFF;
    game = Start(0, 0);
    sample = (KdcAimSample){.mouse = true, .mouse_x = 10, .mouse_y = 10, .wheel = 1, .mouse_buttons = KDC_AIM_MOUSE_LEFT};
    for (unsigned i = 0; i < 30; ++i) { sample.mouse_x += 5; CHECK(!Frame(&game, &sample, 0)); }

    /* Later phases: the left button stops a meter in the same frame, and one click is one press. */
    options.mouse = KDC_MOUSE_POINT;
    game = Start(0, 0);
    phase = KDC_AIM_POWER;
    sample = (KdcAimSample){.mouse = true};
    Frame(&game, &sample, 0);
    sample.mouse_buttons = KDC_AIM_MOUSE_LEFT;
    CHECK(Frame(&game, &sample, 0) == KDC_PAD_A);
    unsigned held = 1;
    for (unsigned i = 0; i < 30; ++i) held += Frame(&game, &sample, 0) == KDC_PAD_A;
    CHECK(held == 3 && game.shots == 1);
    /* The spin mark: the wheel moves it, the right button goes back unless it was a drag. */
    phase = KDC_AIM_SPIN;
    sample = (KdcAimSample){.mouse = true, .wheel = -1};
    CHECK(Frame(&game, &sample, 0) == KDC_PAD_LEFT);
    sample.wheel = 0;
    for (unsigned i = 0; i < 10; ++i) Frame(&game, &sample, 0);
    for (int drag = 0; drag < 2; ++drag) {
        unsigned back = 0;
        double dragged = 0;
        sample.mouse_buttons = KDC_AIM_MOUSE_RIGHT;
        for (unsigned i = 0; i < 6; ++i) {
            back |= Frame(&game, &sample, 0);
            dragged += aim.drag_x;
            if (drag) sample.mouse_x += 6;
        }
        sample.mouse_buttons = 0;
        for (unsigned i = 0; i < 8; ++i) back |= Frame(&game, &sample, 0);
        CHECK(back == (drag ? 0 : KDC_PAD_B) && dragged == (drag ? 30 : 0));
    }
    /* A button held since before the turn, or over a retry, is no click; the next press is. */
    game = Start(0, 0);
    sample = (KdcAimSample){.mouse = true, .mouse_x = 200, .mouse_y = 112, .mouse_buttons = KDC_AIM_MOUSE_LEFT};
    for (unsigned i = 0; i < 90; ++i) Frame(&game, &sample, 0);
    CHECK(!game.shots);
    sample.mouse_buttons = 0;
    for (unsigned i = 0; i < 20; ++i) Frame(&game, &sample, 0);
    CHECK(!game.shots);
    sample.mouse_buttons = KDC_AIM_MOUSE_LEFT;
    for (unsigned i = 0; i < 90; ++i) Frame(&game, &sample, 0);
    CHECK(game.shots == 1);
    /* Anywhere else the pad is the pad. */
    phase = KDC_AIM_NONE;
    sample = (KdcAimSample){.mouse = true, .mouse_buttons = KDC_AIM_MOUSE_LEFT, .stick_x = 1, .stick_buttons = KDC_PAD_RIGHT};
    CHECK(Frame(&game, &sample, KDC_PAD_RIGHT | KDC_PAD_START) == (KDC_PAD_RIGHT | KDC_PAD_START));
}

/* The picture in a window with borders of 100 pixels at its sides. */
static KdcAimSample Window(KdcPointerPress *press, float x, float y, unsigned down)
{
    const SnesDisplayViewport viewport = {.x = 100, .y = 0, .width = 512, .height = 448};
    float px = 0, py = 0;
    const bool counts = KdcPointerFollow(press, x, y, 256, 224, &viewport, down, &px, &py);
    return (KdcAimSample){.mouse = counts, .mouse_x = px, .mouse_y = py, .mouse_buttons = press->held};
}

static void Borders(void)
{
    /* A sling pulled over the border goes on pulling, and shoots when it is let go. */
    options.mouse = KDC_MOUSE_SLINGSHOT;
    KdcPointerPress press = {0};
    Game game = Start(0, 0);
    KdcAimSample sample = Window(&press, 180, 200, 0);
    for (unsigned i = 0; i < 5; ++i) Frame(&game, &sample, 0);
    sample = Window(&press, 180, 200, KDC_AIM_MOUSE_LEFT);
    Frame(&game, &sample, 0);
    for (unsigned i = 0; i < 60; ++i) {
        sample = Window(&press, 60, 200, KDC_AIM_MOUSE_LEFT);
        CHECK(sample.mouse && sample.mouse_x == -20 && sample.mouse_buttons);
        Frame(&game, &sample, 0);
    }
    CHECK(game.state.angle == 45 && !game.shots);
    for (unsigned i = 0; i < 20; ++i) { sample = Window(&press, 60, 200, 0); Frame(&game, &sample, 0); }
    CHECK(game.shots == 1);

    /* A press on the border is none, there or once it comes into the picture. */
    options.mouse = KDC_MOUSE_POINT;
    game = Start(0, 0);
    press = (KdcPointerPress){0};
    sample = Window(&press, 50, 200, 0);
    Frame(&game, &sample, 0);
    for (unsigned i = 0; i < 60; ++i) {
        sample = Window(&press, 50.0f + 4 * i, 200, KDC_AIM_MOUSE_LEFT);
        CHECK(!sample.mouse_buttons && sample.mouse == (50 + 4 * i >= 100));
        Frame(&game, &sample, 0);
    }
    CHECK(!game.shots);

    /* Turning the camera over the border and back is one drag, not a double click. */
    press = (KdcPointerPress){0};
    double dragged = 0;
    for (unsigned i = 0; i < 24; ++i) {
        sample = Window(&press, 160.0f + 20 * fabsf(i - 12.0f) - 120, 200, KDC_AIM_MOUSE_RIGHT);
        Frame(&game, &sample, 0);
        dragged += fabs(aim.drag_x);
        CHECK(!aim.reset_view && sample.mouse_buttons == KDC_AIM_MOUSE_RIGHT);
    }
    CHECK(dragged > 200);
}

int main(void)
{
    Borders();
    Stick();
    Pointer();
    Turning();
    Controller();
    Fine();
    MouseModes();
    return 0;
}

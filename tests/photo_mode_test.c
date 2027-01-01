/* Photo mode without the game: every way to operate it, and that it gives the view back. */
#include "photo_mode.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static uint32_t now = 1000;
static int width = 1280, height = 720, taken, closed;
static KdcUiPicture picture;
static KdcUiBox boxes[16];
static int box_count;
static float unit;
static void Took(void) { ++taken; }
static void Closed(void) { ++closed; }

static KdcCourseCamera Seen(void)
{
    KdcCourseCamera view;
    memset(&view, 0, sizeof(view));
    KdcCameraReset(&view);
    view.yaw = 0.8;
    view.target_x = 12;
    view.target_y = 9;
    KdcPhotoApply(KdcPhotoCurrentView(), &view, 342, 224);
    return view;
}

static void Draw(void)
{
    KdcUi ui;
    float blur, dim;
    const KdcUiBox all = {0, 0, (float)width, (float)height};
    KdcUiBegin(&ui, width, height, all, all, 1, now);
    unit = ui.unit;
    KdcScreensDraw(&ui, &blur, &dim);
    CHECK(blur == 0 && dim == 0);
    (void)KdcUiEnd(&picture);
    box_count = KdcUiBoxes(boxes, 16);
    for (int i = 0; i < box_count && i < 16; ++i)
        CHECK(boxes[i].x >= -1 && boxes[i].y >= -1 && boxes[i].x + boxes[i].w <= (float)width + 1 && boxes[i].y + boxes[i].h <= (float)height + 1);
}

static KdcUiInput Input(void)
{
    KdcUiInput in;
    memset(&in, 0, sizeof(in));
    in.milliseconds = now += 50;
    in.seconds = 0.05f;
    return in;
}
static void Tick(KdcUiInput in)
{
    (void)Seen();
    KdcScreensTick(&in);
    if (KdcScreenCurrent()) Draw();
}
static void Press(uint32_t button)
{
    KdcUiInput in = Input();
    in.pressed[0] = in.held[0] = in.any = button;
    Tick(in);
}
static void Wait(void) { for (int i = 0; i < 30; ++i) Tick(Input()); }
static void Open(bool lens)
{
    const KdcPhotoGame game = {.lens = lens, .light = lens, .take = Took, .closed = Closed};
    KdcPhotoConnect(&game);
    taken = closed = 0;
    KdcScreenOpen(&kKdcPhotoMode);
    Draw();
}
#define VIEW (*KdcPhotoCurrentView())

int main(void)
{
    static const int windows[][2] = {{1280, 720}, {960, 720}, {3440, 1440}, {640, 480}, {720, 1280}};
    for (unsigned w = 0; w < 5; ++w) {
        width = windows[w][0];
        height = windows[w][1];
        Open(true);
        KdcCourseCamera start = Seen(), view;
        CHECK(start.yaw == 0.8 && start.zoom == 1 && start.target_x == 12 && start.tilt == 0);

        /* The sticks and the triggers. */
        KdcUiInput in = Input();
        in.right_x = 1; in.right_y = -1;
        Tick(in); Wait();
        CHECK(VIEW.yaw != 0 && VIEW.tilt > 0);
        in = Input(); in.raise = 1; Tick(in); Wait();
        CHECK(VIEW.zoom > 1);
        in = Input(); in.left_x = 1; Tick(in); Wait();
        CHECK(hypot(VIEW.pan_x, VIEW.pan_y) > 0.1);
        Press(KDC_UI_OTHER); Wait();
        view = Seen();
        CHECK(!memcmp(&view, &start, sizeof(view)));

        /* What is under a finger that pans stays under it. */
        double x0, y0, depth;
        CHECK(KdcCameraUnprojectPlane(&start, 171, 112, 0, 342, 224, &x0, &y0, &depth));
        in = Input();
        in.drag_right = in.down = true;
        in.drag_x = 90 * (float)height / 720;
        in.drag_y = 40 * (float)height / 720;
        Tick(in); Wait();
        view = Seen();
        const KdcCameraPoint p = KdcCameraProject(&view, x0, y0, 0, 342, 224);
        CHECK(fabs(p.x - (171 + 90 * 224.0 / 720)) < 0.5 && fabs(p.y - (112 + 40 * 224.0 / 720)) < 0.5);
        in = Input(); in.wheel = -2; Tick(in); Wait();
        CHECK(VIEW.zoom < 1);

        /* The list, by buttons. It opens at the button for a photo. */
        CHECK(KdcPhotoCurrentState().row == 5);
        Press(KDC_UI_CONFIRM);
        CHECK(taken == 1);
        for (int i = 0; i < 2; ++i) Press(KDC_UI_DOWN);
        CHECK(KdcPhotoCurrentState().row == 0);
        Press(KDC_UI_GO_RIGHT);
        CHECK(VIEW.fov == 20);
        Press(KDC_UI_GO_LEFT);
        CHECK(VIEW.fov == 0);
        Press(KDC_UI_DOWN);
        for (int i = 0; i < 12; ++i) Press(KDC_UI_GO_RIGHT);
        CHECK(VIEW.blur == 100);
        Press(KDC_UI_DOWN); Press(KDC_UI_GO_LEFT);
        CHECK(VIEW.focus == -10);
        Press(KDC_UI_DOWN);
        for (int i = 0; i < 13; ++i) Press(KDC_UI_GO_RIGHT);
        CHECK(VIEW.sun == -165);                       /* all the way round */
        Press(KDC_UI_DOWN); Press(KDC_UI_GO_RIGHT); Press(KDC_UI_GO_RIGHT);
        CHECK(VIEW.size == 2 && kKdcPhotoSizes[2].scale * 224 >= 2160);

        /* By pointer: a slider, and the button. */
        KdcUiBox row[8];
        int rows = 0;
        for (int i = 0; i < box_count; ++i)
            if (fabsf(boxes[i].h - 34 * unit) < 1 && rows < 8) row[rows++] = boxes[i];
        CHECK(rows == 7);
        in = Input();
        in.pointer = in.click = in.down = true;
        in.x = row[1].x + 82 * unit + (row[1].w - 160 * unit) * 0.3f;
        in.y = row[1].y + 10 * unit;
        Tick(in);
        CHECK(VIEW.blur == 30);
        in = Input();
        in.pointer = in.click = in.down = true;
        in.x = row[5].x + row[5].w / 2;
        in.y = row[5].y + 10 * unit;
        Tick(in);
        CHECK(taken == 2);

        /* Without the list the directions turn the camera, and nothing is in the picture. */
        Press(KDC_UI_EXTRA);
        for (int i = 0; i < 10; ++i) Tick(Input());
        CHECK(!KdcPhotoCurrentState().panel && box_count == 0);
        const double yaw = VIEW.yaw;
        Press(KDC_UI_GO_LEFT); Wait();
        CHECK(VIEW.yaw > yaw);
        Press(KDC_UI_BACK);
        CHECK(!KdcScreenCurrent() && closed == 1);

        /* Drawn by the CPU: no lens. The camera is as free. */
        Open(false);
        Press(KDC_UI_DOWN); Press(KDC_UI_DOWN); Press(KDC_UI_DOWN); Press(KDC_UI_GO_RIGHT);
        CHECK(VIEW.blur == 0);
        Press(KDC_UI_MENU);
        CHECK(closed == 1);
    }
    puts("photo mode passed");
    return 0;
}

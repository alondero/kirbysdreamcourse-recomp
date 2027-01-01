/* The screen of photo mode, without the game: tests run it alone. docs/photo-and-flyover.md. */
#include "photo_mode.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

const KdcPhotoSize kKdcPhotoSizes[KDC_PHOTO_SIZES] = {
    {"Window", 4, 1}, {"Full HD, smoothed", 10, 2}, {"4K", 10, 1},
};

typedef enum { ROW_FOV, ROW_BLUR, ROW_FOCUS, ROW_SUN, ROW_SIZE, ROW_TAKE, ROW_RESET, ROWS } Row;
static const struct { const char *name; int low, high, step; } kRows[ROWS] = {
    [ROW_FOV] = {"Lens", 0, 45, 5}, [ROW_BLUR] = {"Blur", 0, 100, 10}, [ROW_FOCUS] = {"Focus", -100, 100, 10},
    [ROW_SUN] = {"Sun", -180, 180, 15}, [ROW_SIZE] = {"Size", 0, KDC_PHOTO_SIZES - 1, 1},
    [ROW_TAKE] = {"Take photo", 0, 0, 0}, [ROW_RESET] = {"Reset the view", 0, 0, 0},
};

static KdcPhotoGame game;
static KdcPhotoView view, wanted;      /* the camera glides to what is wanted */
static int row, dragging = -1;
static bool panel, turning, taking;
static KdcCourseCamera seen;           /* as it was last drawn, in rows of the game */
static int seen_columns = 256, seen_rows = 224;
static float seen_height = 720;        /* of the picture in the window */
static uint32_t now, flash_at;
static bool flashed;
static KdcUiBox panel_box, row_boxes[ROWS], value_boxes[ROWS];

void KdcPhotoConnect(const KdcPhotoGame *with) { game = *with; }
const KdcPhotoView *KdcPhotoCurrentView(void) { return &view; }
KdcPhotoState KdcPhotoCurrentState(void) { return (KdcPhotoState){row, ROWS, panel}; }

static int *Value(KdcPhotoView *of, Row r)
{
    switch (r) {
    case ROW_FOV: return &of->fov;
    case ROW_BLUR: return &of->blur;
    case ROW_FOCUS: return &of->focus;
    case ROW_SUN: return &of->sun;
    case ROW_SIZE: return &of->size;
    default: return NULL;
    }
}

static bool Possible(Row r)
{
    switch (r) {
    case ROW_FOV: case ROW_BLUR: case ROW_SIZE: return game.lens;
    case ROW_FOCUS: return game.lens && wanted.blur;
    case ROW_SUN: return game.lens && game.light;
    default: return true;
    }
}

static void Reset(void)
{
    const int size = wanted.size;
    memset(&wanted, 0, sizeof(wanted));
    wanted.zoom = 1;
    wanted.fov = game.fov;
    wanted.size = game.lens ? size : 0;
}

void KdcPhotoApply(const KdcPhotoView *photo, KdcCourseCamera *to, int width, int height)
{
    to->target_x += photo->pan_x;
    to->target_y += photo->pan_y;
    to->yaw += photo->yaw;
    to->zoom = fmax(0.25, fmin(8, to->zoom * photo->zoom));
    if (photo->tilt) KdcCameraSetPitch(to, KdcCameraPitch(to) + photo->tilt);
    to->fov = photo->fov * KDC_CAMERA_PI / 180;
    seen = *to;
    seen_columns = width;
    seen_rows = height;
}

/* So many pixels of the window to the right and down, on the ground in the middle. */
static void Pan(double right, double down)
{
    const double scale = seen_rows / seen_height;
    double x0, y0, x1, y1, depth;
    if (!KdcCameraUnprojectPlane(&seen, seen_columns / 2.0, seen_rows / 2.0, seen.target_z, seen_columns, seen_rows, &x0, &y0, &depth) ||
        !KdcCameraUnprojectPlane(&seen, seen_columns / 2.0 + right * scale, seen_rows / 2.0 + down * scale, seen.target_z,
                                 seen_columns, seen_rows, &x1, &y1, &depth)) return;
    wanted.pan_x = fmax(-40, fmin(40, wanted.pan_x + x1 - x0));
    wanted.pan_y = fmax(-40, fmin(40, wanted.pan_y + y1 - y0));
}

static void Turn(double yaw, double tilt)
{
    wanted.yaw += yaw;
    wanted.tilt = fmax(-0.6, fmin(1.2, wanted.tilt + tilt));
}

static void Zoom(double times) { wanted.zoom = fmax(0.3, fmin(6, wanted.zoom * times)); }

static void Change(Row r, int steps)
{
    int *value = Value(&wanted, r);
    if (!value || !Possible(r)) return;
    const int before = *value;
    *value += steps * kRows[r].step;
    if (r == ROW_SUN) {
        if (*value > 180) *value -= 360;
        if (*value < -180) *value += 360;
    }
    /* A lens is either flat or at least 20 degrees wide. */
    if (r == ROW_FOV && *value > 0 && *value < 20) *value = before < *value ? 20 : 0;
    if (*value < kRows[r].low) *value = kRows[r].low;
    if (*value > kRows[r].high) *value = kRows[r].high;
}

static void Take(void)
{
    if (taking) return;
    taking = true;
    if (game.take) game.take();
    flash_at = now;
    flashed = true;
}

static void Press(Row r)
{
    if (r == ROW_TAKE) Take();
    else if (r == ROW_RESET) Reset();
    else Change(r, 1);
}

static bool Glide(double *value, double goal, double share)
{
    if (*value == goal) return false;
    *value += (goal - *value) * share;
    if (fabs(goal - *value) < 1e-4) *value = goal;
    return true;
}

static void Open(void)
{
    row = ROW_TAKE;
    panel = true;
    turning = taking = flashed = false;
    dragging = -1;
    Reset();
    view = wanted;
    if (game.changed) game.changed();
}

static void Close(void) { if (game.closed) game.closed(); }

static void Pointer(const KdcUiInput *in)
{
    const bool over = panel && KdcUiInside(panel_box, in->x, in->y);
    if (in->click) {
        turning = !over;
        dragging = -1;
        for (int r = 0; r < ROWS && over; ++r) {
            if (!KdcUiInside(row_boxes[r], in->x, in->y)) continue;
            row = r;
            if (kRows[r].high > 2) dragging = Possible((Row)r) ? r : -1;
            else Press((Row)r);
        }
    } else if (over && in->moved && !in->down) {
        for (int r = 0; r < ROWS; ++r) if (KdcUiInside(row_boxes[r], in->x, in->y)) row = r;
    }
    if (!in->down) turning = false, dragging = -1;
    if (dragging >= 0 && value_boxes[dragging].w > 0) {
        const float share = (in->x - value_boxes[dragging].x) / value_boxes[dragging].w;
        const int low = kRows[dragging].low, high = kRows[dragging].high, step = kRows[dragging].step;
        int *value = Value(&wanted, (Row)dragging);
        const int at = low + (int)lround(share * (high - low) / step) * step;
        *value = at < low ? low : at > high ? high : at;
        if (dragging == ROW_FOV && *value && *value < 20) *value = *value < 10 ? 0 : 20;
        return;
    }
    if (in->drag_right) Pan(-in->drag_x, -in->drag_y);
    else if (turning) Turn(in->drag_x / seen_height * -2.6, in->drag_y / seen_height * 1.6);
    if (in->wheel) Zoom(pow(1.12, in->wheel));
}

static void Tick(const KdcUiInput *in)
{
    now = in->milliseconds;
    taking = false;
    const uint32_t pressed = in->pressed[0] | in->pressed[1], held = in->held[0] | in->held[1];
    if (pressed & (KDC_UI_BACK | KDC_UI_MENU)) { KdcScreenClose(); return; }
    if (pressed & KDC_UI_EXTRA) panel = !panel;
    if (pressed & KDC_UI_OTHER) Reset();
    Pointer(in);

    const double dt = in->seconds;
    if (panel) {
        if (pressed & KDC_UI_UP) row = (row + ROWS - 1) % ROWS;
        if (pressed & KDC_UI_DOWN) row = (row + 1) % ROWS;
        if (pressed & KDC_UI_GO_LEFT) Change((Row)row, -1);
        if (pressed & KDC_UI_GO_RIGHT) Change((Row)row, 1);
        if (pressed & KDC_UI_CONFIRM) Press((Row)row);
    } else {
        /* Without the list, the directions turn the camera. */
        const double side = ((held & KDC_UI_GO_RIGHT) != 0) - ((held & KDC_UI_GO_LEFT) != 0);
        const double up = ((held & KDC_UI_UP) != 0) - ((held & KDC_UI_DOWN) != 0);
        Turn(-side * 1.6 * dt, up * 0.9 * dt);
        if (pressed & KDC_UI_CONFIRM) Take();
    }
    Turn(-in->right_x * 1.9 * dt, -in->right_y * 1.1 * dt);
    if (in->left_x || in->left_y) Pan(in->left_x * seen_height * 0.7 * dt, in->left_y * seen_height * 0.7 * dt);
    const double closer = in->raise - in->lower + ((held & KDC_UI_NEXT) != 0) - ((held & KDC_UI_PREVIOUS) != 0);
    if (closer) Zoom(exp(closer * 1.3 * dt));

    const double share = 1 - exp(-16 * dt);
    bool moved = Glide(&view.yaw, wanted.yaw, share);
    moved |= Glide(&view.tilt, wanted.tilt, share);
    moved |= Glide(&view.zoom, wanted.zoom, share);
    moved |= Glide(&view.pan_x, wanted.pan_x, share);
    moved |= Glide(&view.pan_y, wanted.pan_y, share);
    for (int r = 0; r < ROW_TAKE; ++r) {
        int *shown = Value(&view, (Row)r), value = *Value(&wanted, (Row)r);
        moved |= *shown != value;
        *shown = value;
    }
    if (moved && game.changed) game.changed();
}

/* ---- Drawing ---- */

typedef struct { char name[20], value[20]; bool chosen, possible, button; float share, middle; } RowContext;

static void Round(KdcCanvas *c, float x, float y, float w, float h, float radius, uint32_t color)
{
    if (w > 0) KdcCanvasRect(c, x, y, w, h, radius, color, color);
}

static void PaintRow(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const RowContext *r = context;
    if (r->chosen) {
        Round(c, b.x, b.y, b.w, b.h, 9 * u, r->button ? KDC_UI_PINK : 0x38ffffffu);
    } else if (r->button) Round(c, b.x, b.y, b.w, b.h, 9 * u, 0x1effffffu);
    const uint32_t ink = !r->possible ? 0x80000000u | (KDC_UI_INK_DIM & 0xffffff) : KDC_UI_INK;
    if (r->button) {
        KdcUiLabel(c, (KdcUiBox){b.x, b.y, b.w, b.h}, 17 * u, KDC_UI_CENTER, r->chosen ? 0xff2a1420u : ink, r->name);
        return;
    }
    KdcUiLabel(c, (KdcUiBox){b.x + 12 * u, b.y, 70 * u, b.h}, 17 * u, KDC_UI_LEFT, ink, r->name);
    if (r->share >= 0) {
        const float x = b.x + 82 * u, w = b.w - 160 * u, y = b.y + b.h / 2;
        Round(c, x, y - 2 * u, w, 4 * u, 2 * u, 0x40ffffffu);
        const float from = x + w * r->middle, to = x + w * r->share;
        if (r->possible) {
            Round(c, fminf(from, to), y - 2 * u, fabsf(to - from), 4 * u, 2 * u, KDC_UI_PINK);
            KdcCanvasEllipse(c, to, y, 7 * u, 7 * u, 0, KDC_UI_INK, KDC_UI_INK);
        }
        KdcUiLabel(c, (KdcUiBox){b.x + b.w - 74 * u, b.y, 62 * u, b.h}, 15 * u, KDC_UI_RIGHT, ink, r->value);
    } else {
        KdcUiLabel(c, (KdcUiBox){b.x + 82 * u, b.y, b.w - 94 * u, b.h}, 15 * u, KDC_UI_RIGHT, ink, r->value);
    }
}

static void Words(Row r, char *text, size_t size)
{
    const int value = r < ROW_TAKE ? *Value(&wanted, r) : 0;
    switch (r) {
    case ROW_FOV: snprintf(text, size, value ? "%d" : "Flat", value); break;
    case ROW_BLUR: snprintf(text, size, value ? "%d%%" : "Off", value); break;
    case ROW_FOCUS: snprintf(text, size, value ? "%s %d" : "Middle", value < 0 ? "Far" : "Near", value < 0 ? -value : value); break;
    case ROW_SUN: snprintf(text, size, "%d", value); break;
    case ROW_SIZE: snprintf(text, size, "%s", kKdcPhotoSizes[value].name); break;
    default: text[0] = '\0';
    }
}

static void Draw(const KdcUi *ui)
{
    const float u = ui->unit;
    seen_height = ui->picture.h > 0 ? ui->picture.h : ui->height > 0 ? (float)ui->height : 1;
    if (flashed) {
        const float t = (float)(uint32_t)(ui->milliseconds - flash_at) / 260;
        if (t >= 1) flashed = false;
        else {
            const uint32_t white = (uint32_t)((1 - t) * 200) << 24 | 0xffffff;
            KdcUiPanel(ui, ui->picture, 0, white, white, 0);
        }
    }
    if (!panel) return;
    const float w = fminf(330 * u, ui->safe.w - 32 * u), line = 38 * u, h = 58 * u + ROWS * line + 12 * u;
    const KdcUiBox b = {ui->safe.x + ui->safe.w - w - 20 * u, ui->safe.y + 20 * u, w, h};
    panel_box = b;
    KdcUiPanel(ui, b, 16 * u, KDC_UI_GLASS, KDC_UI_GLASS_2, KDC_UI_EDGE);
    KdcUiText(ui, (KdcUiBox){b.x + 18 * u, b.y + 10 * u, w - 36 * u, 40 * u}, 23 * u, KDC_UI_LEFT, KDC_UI_YELLOW, "Photo mode");
    for (int r = 0; r < ROWS; ++r) {
        RowContext context;
        memset(&context, 0, sizeof(context));
        snprintf(context.name, sizeof(context.name), "%s", kRows[r].name);
        Words((Row)r, context.value, sizeof(context.value));
        context.chosen = row == r;
        context.possible = Possible((Row)r);
        context.button = r >= ROW_TAKE;
        const float span = (float)(kRows[r].high - kRows[r].low);
        context.share = !context.button && r != ROW_SIZE ? (*Value(&wanted, (Row)r) - kRows[r].low) / span : -1;
        context.middle = kRows[r].low < 0 ? 0.5f : 0;
        row_boxes[r] = (KdcUiBox){b.x + 10 * u, b.y + 54 * u + r * line, w - 20 * u, line - 4 * u};
        value_boxes[r] = context.share >= 0 ? (KdcUiBox){row_boxes[r].x + 82 * u, row_boxes[r].y, row_boxes[r].w - 160 * u, line} : (KdcUiBox){0, 0, 0, 0};
        KdcUiAdd(ui, row_boxes[r], PaintRow, &context, sizeof(context));
    }
    const KdcHint hints[] = {{KDC_GLYPH_CONFIRM, "Choose"}, {KDC_GLYPH_EXTRA, "Hide"}, {KDC_GLYPH_OTHER, "Reset"},
                             {KDC_GLYPH_BACK, "Leave"}, {0, NULL}};
    const KdcUiBox bar = {b.x, ui->safe.y + ui->safe.h - 58 * u, w, 40 * u};
    KdcUiPanel(ui, bar, 12 * u, KDC_UI_GLASS, KDC_UI_GLASS_2, KDC_UI_EDGE);
    KdcUiHints(ui, (KdcUiBox){bar.x + 8 * u, bar.y + 6 * u, w - 16 * u, 28 * u}, 14 * u, hints);
}

static void Backdrop(float *blur, float *dim) { *blur = *dim = 0; }

const KdcScreen kKdcPhotoMode = {.open = Open, .tick = Tick, .draw = Draw, .close = Close, .backdrop = Backdrop};

#include "ingame_overlay.h"

#include "launcher_settings.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

typedef enum { ROW_ACTION, ROW_SETTING, ROW_HOST } RowKind;
typedef enum {
    ACT_RESUME, ACT_RETRY, ACT_PHOTO, ACT_REPLAYS, ACT_CAREER, ACT_DAILY, ACT_COMMUNITY, ACT_STATES, ACT_REWIND, ACT_LAUNCHER, ACT_TITLE,
    ACT_QUIT, HOST_VOLUME, HOST_FULLSCREEN, HOST_SHADER
} What;
typedef struct {
    RowKind kind;
    What what;
    const char *feature, *option; /* of launcher_settings.c */
    const char *label, *help;     /* instead of the launcher's */
} Row;

#define SETTING(feature, option, label, help) {ROW_SETTING, 0, feature, option, label, help}

static const Row kQuick[] = {
    {ROW_ACTION, ACT_RESUME, NULL, NULL, "Resume", "Back to the course."},
    {ROW_ACTION, ACT_RETRY, NULL, NULL, "Retry hole", "Start this hole again from its tee."},
    {ROW_ACTION, ACT_PHOTO, NULL, NULL, "Photo mode", "Fly the camera around the frozen moment and save a picture."},
    {ROW_ACTION, ACT_REPLAYS, NULL, NULL, "Replays", "Watch, share and export recorded holes."},
    {ROW_ACTION, ACT_CAREER, NULL, NULL, "Career", "Your best results, medals and more."},
    {ROW_ACTION, ACT_DAILY, NULL, NULL, "Daily challenge", "One hole a day, the same for everybody."},
    {ROW_ACTION, ACT_COMMUNITY, NULL, NULL, "Community courses", "Find and download courses that players made."},
    {ROW_ACTION, ACT_STATES, NULL, NULL, "Save states", "Save or load the whole game."},
    {ROW_ACTION, ACT_REWIND, NULL, NULL, "Rewind", "Pick an earlier moment and go on from there."},
    {ROW_ACTION, ACT_LAUNCHER, NULL, NULL, "Full launcher and netplay",
     "Everything else: netplay, controllers, files and all settings."},
    {ROW_ACTION, ACT_TITLE, NULL, NULL, "Back to the title screen", "Restarts the game. Progress in this course is lost."},
    {ROW_ACTION, ACT_QUIT, NULL, NULL, "Quit game", "Closes the game. Progress in this course is lost."},
};
static const Row kVisuals[] = {
    SETTING("preset", "preset", NULL, "Classic 1994 is the original presentation. Modern turns on today's."),
    SETTING("hud-style", NULL, NULL, NULL),
    SETTING("hud-style", "scale", NULL, NULL),
    SETTING("hud-style", "minimap", NULL, NULL),
    SETTING("hud-style", "numbers", NULL, NULL),
    SETTING("widescreen", NULL, NULL, "Show more of the course at the sides."),
    SETTING("widescreen", "aspect", NULL, NULL),
    SETTING("hd_textures", NULL, NULL, NULL),
    SETTING("lighting", NULL, NULL, "A sun over the course. Needs HD textures, the orbit camera and OpenGL."),
    SETTING("contact-shadows", NULL, NULL, NULL),
    SETTING("sky", NULL, NULL, NULL),
    SETTING("particles", NULL, NULL, NULL),
    SETTING("ball-trail", NULL, NULL, NULL),
    SETTING("trajectory-ribbon", NULL, NULL, NULL),
    SETTING("orbit", "perspective", "Camera perspective", NULL),
    SETTING("high-refresh", NULL, NULL, "Draw between the game's ticks, at your display's rate."),
    {ROW_HOST, HOST_SHADER, NULL, NULL, "Display shader", "A finish over the whole picture. Needs OpenGL."},
    {ROW_HOST, HOST_FULLSCREEN, NULL, NULL, "Full screen", "Alt+Enter does the same."},
};
static const Row kAudio[] = {
    {ROW_HOST, HOST_VOLUME, NULL, NULL, "Master volume", "Everything you hear."},
    SETTING("volumes", NULL, "Mix music and effects", "Lets the two sliders below count."),
    SETTING("volumes", "music", "Music", "The songs alone."),
    SETTING("volumes", "effects", "Effects", "Bounces, hits and menus."),
    SETTING("spatial-effects", NULL, NULL, NULL),
    SETTING("soundtrack", NULL, NULL, "Play your own music files in place of the original songs."),
    SETTING("rumble", NULL, NULL, NULL),
    SETTING("screen-shake", NULL, NULL, NULL),
};
static const Row kPlay[] = {
    SETTING("modern-aim", NULL, NULL, "Point the stick or the mouse where the ball should go."),
    SETTING("modern-aim", "mouse", "Mouse aiming", NULL),
    SETTING("modern-aim", "wheel", NULL, "What the wheel does while you aim."),
    SETTING("orbit", NULL, NULL, "Turn the course with the right stick, or by dragging."),
    SETTING("orbit", "right-stick", NULL, NULL),
    SETTING("orbit", "sensitivity", NULL, NULL),
    SETTING("orbit", "follow-shot", NULL, NULL),
    SETTING("hole-flyover", NULL, NULL, NULL),
    SETTING("faster-transitions", NULL, NULL, "Run the results between holes at up to 3x speed."),
    SETTING("quick-retry", NULL, NULL, "Allows Retry hole here, in the pause window and on a key."),
    SETTING("casual-mode", NULL, NULL, "One player: no Game Over. A save of its own. From the title screen on."),
    SETTING("hold-ability", NULL, NULL, "Hold L or R while hitting a foe to keep your ability. From the next hole on."),
    SETTING("true-physics", NULL, NULL, "Draw the whole way of the shot. Replays say that it was on."),
    SETTING("characters", NULL, NULL, "Choose who plays at the start of a game. A save of its own."),
};

#define ROWS(list) list, (int)(sizeof(list) / sizeof(list[0]))
static const struct { const char *name; const Row *rows; int count; } kTabs[] = {
    {"Game", ROWS(kQuick)}, {"Picture", ROWS(kVisuals)}, {"Sound", ROWS(kAudio)}, {"Play", ROWS(kPlay)},
};
enum { TABS = 4, ROWS_MAX = 24 };

static KdcOverlayGame game;
static int tab, row[TABS], first[TABS]; /* the chosen row and the topmost one in view, of those that exist */
static What asked;                 /* an action that wants a second press */
static bool asking, dirty;
static uint32_t asked_at;
static int dragging = -1;          /* a slider under the pointer */
static bool touching, swiped;      /* a finger on the rows, and whether it has scrolled them */
static float touch_y, row_step;    /* where it came down, and the height of a row */
static int touch_first;            /* the topmost row then */
/* Where the last picture had things, for the pointer. */
static KdcUiBox tab_boxes[TABS], row_boxes[ROWS_MAX], value_boxes[ROWS_MAX];
static int row_box_first, row_box_count, visible_rows = 8;

void KdcOverlayConnect(const KdcOverlayGame *with) { game = *with; }

static bool Exists(const Row *r)
{
    KdcSettingRow setting;
    switch (r->kind) {
    case ROW_SETTING: return KdcSettingRead(r->feature, r->option, false, &setting);
    case ROW_HOST:
        return r->what == HOST_VOLUME ? game.volume != NULL : r->what == HOST_FULLSCREEN ? game.fullscreen != NULL :
               game.shaders && game.shaders() > 1;
    case ROW_ACTION:
        switch (r->what) {
        case ACT_RETRY: return game.retry != NULL;
        case ACT_PHOTO: return game.photo != NULL;
        case ACT_REPLAYS: return game.replays != NULL;
        case ACT_CAREER: return game.career != NULL;
        case ACT_DAILY: return game.daily != NULL;
        case ACT_COMMUNITY: return game.community != NULL;
        case ACT_STATES: return game.states != NULL;
        case ACT_REWIND: return game.rewind != NULL;
        case ACT_LAUNCHER: return game.launcher != NULL;
        case ACT_TITLE: return game.title != NULL;
        case ACT_QUIT: return game.quit != NULL;
        default: return true;
        }
    }
    return false;
}

static int Rows(int of)
{
    int count = 0;
    for (int i = 0; i < kTabs[of].count; ++i) count += Exists(&kTabs[of].rows[i]);
    return count;
}

static const Row *At(int of, int index)
{
    for (int i = 0; i < kTabs[of].count; ++i)
        if (Exists(&kTabs[of].rows[i]) && index-- == 0) return &kTabs[of].rows[i];
    return NULL;
}

static const char *WhyNot(const Row *r)
{
    if (r->kind != ROW_ACTION) return NULL;
    if (r->what == ACT_RETRY) return game.retry_why_not ? game.retry_why_not() : NULL;
    if (r->what == ACT_PHOTO) return game.photo_why_not ? game.photo_why_not() : NULL;
    if (r->what == ACT_DAILY) return game.daily_why_not ? game.daily_why_not() : NULL;
    if (r->what == ACT_COMMUNITY) return game.community_why_not ? game.community_why_not() : NULL;
    if (r->what == ACT_REPLAYS) return game.replays_why_not ? game.replays_why_not() : NULL;
    return NULL;
}

static bool Widescreen(void) { return game.widescreen && game.widescreen(); }

/* What a row shows. An action has no value: count 0. */
static KdcSettingRow Read(const Row *r)
{
    KdcSettingRow out = {.label = r->label, .description = r->help};
    if (r->kind == ROW_SETTING) {
        (void)KdcSettingRead(r->feature, r->option, Widescreen(), &out);
        if (r->label) out.label = r->label;
        if (r->help) out.description = r->help;
    } else if (r->kind == ROW_HOST && r->what == HOST_VOLUME) {
        out.number = true;
        out.index = game.volume();
        out.count = 101;
        snprintf(out.value, sizeof(out.value), "%d%%", out.index);
    } else if (r->kind == ROW_HOST && r->what == HOST_FULLSCREEN) {
        out.index = game.fullscreen();
        out.count = 2;
        snprintf(out.value, sizeof(out.value), "%s", out.index ? "On" : "Off");
    } else if (r->kind == ROW_HOST) {
        out.index = game.shader();
        out.count = game.shaders();
        snprintf(out.value, sizeof(out.value), "%s", game.shader_name(out.index));
    }
    return out;
}

static void Set(const Row *r, int index)
{
    if (r->kind == ROW_SETTING) {
        bool wide = Widescreen();
        const bool was = wide;
        if (!KdcSettingWrite(r->feature, r->option, index, &wide)) return;
        if (wide != was && game.set_widescreen) game.set_widescreen(wide);
    } else if (r->what == HOST_VOLUME) game.set_volume(index);
    else if (r->what == HOST_FULLSCREEN) game.set_fullscreen(index != 0);
    else if (r->what == HOST_SHADER) game.set_shader(index);
    dirty = true;
    if (game.changed) game.changed();
}

/* One step; a choice goes round, a number stops at its ends. */
static void Step(const Row *r, int way)
{
    const KdcSettingRow v = Read(r);
    if (v.count < 2) return;
    int next;
    if (v.number) {
        next = (v.index + (way > 0 ? 5 : -1)) / 5 * 5;
        next = next < 0 ? 0 : next > v.count - 1 ? v.count - 1 : next;
        if (v.index == 0 && way < 0) next = 0;
    } else {
        next = (v.index + way + v.count) % v.count;
    }
    if (next != v.index) Set(r, next);
}

static void Do(What what)
{
    static const struct { What what; size_t field; } kActions[] = {
        {ACT_RETRY, offsetof(KdcOverlayGame, retry)}, {ACT_PHOTO, offsetof(KdcOverlayGame, photo)},
        {ACT_REPLAYS, offsetof(KdcOverlayGame, replays)}, {ACT_CAREER, offsetof(KdcOverlayGame, career)}, {ACT_DAILY, offsetof(KdcOverlayGame, daily)},
        {ACT_COMMUNITY, offsetof(KdcOverlayGame, community)}, {ACT_STATES, offsetof(KdcOverlayGame, states)},
        {ACT_REWIND, offsetof(KdcOverlayGame, rewind)}, {ACT_LAUNCHER, offsetof(KdcOverlayGame, launcher)},
        {ACT_TITLE, offsetof(KdcOverlayGame, title)}, {ACT_QUIT, offsetof(KdcOverlayGame, quit)},
    };
    KdcScreenClose();
    for (size_t i = 0; i < sizeof(kActions) / sizeof(kActions[0]); ++i) {
        if (kActions[i].what != what) continue;
        void (*act)(void);
        memcpy(&act, (const char *)&game + kActions[i].field, sizeof(act));
        if (act) act();
    }
}

static void Activate(const Row *r, uint32_t now)
{
    if (r->kind != ROW_ACTION) {
        if (!Read(r).number) Step(r, 1);
        return;
    }
    if (WhyNot(r)) return;
    if ((r->what == ACT_TITLE || r->what == ACT_QUIT) && !(asking && asked == r->what)) {
        asking = true;
        asked = r->what;
        asked_at = now;
        return;
    }
    Do(r->what);
}

static void Choose(int index)
{
    const int rows = Rows(tab);
    if (index < 0) index = 0;
    if (index >= rows) index = rows - 1;
    if (index != row[tab]) asking = false;
    row[tab] = index;
    if (first[tab] > index) first[tab] = index;
    if (first[tab] < index - visible_rows + 1) first[tab] = index - visible_rows + 1;
    if (first[tab] > rows - visible_rows) first[tab] = rows > visible_rows ? rows - visible_rows : 0;
}

/* The chosen row stays in view. */
static void Scroll(int to)
{
    const int most = Rows(tab) - visible_rows;
    to = to > most ? most : to;
    to = to < 0 ? 0 : to;
    if (to != first[tab]) asking = false;
    first[tab] = to;
    if (row[tab] < to) row[tab] = to;
    if (row[tab] > to + visible_rows - 1) row[tab] = to + visible_rows - 1;
}

static void Tab(int to)
{
    tab = (to + TABS) % TABS;
    asking = touching = false;
    dragging = -1;
    row_box_count = 0;
    Choose(row[tab]);
}

static void Slide(int index, float x)
{
    const int at = index - row_box_first;    /* a smaller window can scroll it away */
    if (at < 0 || at >= row_box_count) return;
    const KdcUiBox b = value_boxes[at];
    const Row *r = At(tab, index);
    if (!r || b.w <= 0) return;
    const float t = fminf(1, fmaxf(0, (x - b.x) / b.w));
    const int count = Read(r).count - 1, to = (int)lroundf(t * (float)count);
    if (to != Read(r).index) Set(r, to);
}

static void Open(void)
{
    dirty = asking = touching = false;
    dragging = -1;
    row_box_count = 0;
    tab = 0;
    row[0] = 0;
    Choose(0);
}

static void Close(void)
{
    if (dirty && game.save) game.save();
    dirty = false;
}

static void Click(int i, const KdcUiInput *in)
{
    const int index = row_box_first + i;
    const Row *r = At(tab, index);
    if (!r) return;
    const KdcSettingRow v = Read(r);
    if (r->kind == ROW_ACTION) Activate(r, in->milliseconds);
    else if (v.number) {
        dragging = index;
        Slide(index, in->x);
    } else Step(r, KdcUiInside(value_boxes[i], in->x, in->y) &&
                   in->x < value_boxes[i].x + value_boxes[i].w * 0.5f ? -1 : 1);
}

/* A finger scrolls the rows by moving, so it chooses only when it leaves. Sliders follow it at once. */
static void Touch(const KdcUiInput *in)
{
    int at = -1;
    for (int i = 0; i < row_box_count; ++i) if (KdcUiInside(row_boxes[i], in->x, in->y)) at = i;
    if (in->click) {
        touching = at >= 0;
        swiped = false;
        touch_y = in->y;
        touch_first = first[tab];
        if (at < 0) return;
        Choose(row_box_first + at);
        const Row *r = At(tab, row_box_first + at);
        if (r && r->kind != ROW_ACTION && Read(r).number && KdcUiInside(value_boxes[at], in->x, in->y)) {
            touching = false;
            Click(at, in);
        }
        return;
    }
    if (!touching) return;
    if (in->down) {
        const int rows = row_step > 0 ? (int)lroundf((touch_y - in->y) / row_step) : 0;
        if (rows) swiped = true;
        if (swiped) Scroll(touch_first + rows);
        return;
    }
    touching = false;
    if (swiped || at < 0 || row_box_first + at != row[tab]) return;
    const Row *r = At(tab, row[tab]);
    if (r && (r->kind == ROW_ACTION || !Read(r).number)) Click(at, in);
}

static void Tick(const KdcUiInput *in)
{
    if (asking && in->milliseconds - asked_at > 4000) asking = false;
    if (in->any & (KDC_UI_MENU | KDC_UI_BACK)) {
        if (asking) asking = false;
        else {
            KdcScreenClose();
            return;
        }
    }
    if (in->any & KDC_UI_PREVIOUS) Tab(tab - 1);
    if (in->any & KDC_UI_NEXT) Tab(tab + 1);
    const int rows = Rows(tab);
    if (in->any & KDC_UI_UP) Choose(row[tab] ? row[tab] - 1 : rows - 1);
    if (in->any & KDC_UI_DOWN) Choose(row[tab] + 1 < rows ? row[tab] + 1 : 0);
    const Row *r = At(tab, row[tab]);
    if (r && r->kind != ROW_ACTION && (in->any & (KDC_UI_GO_LEFT | KDC_UI_GO_RIGHT)))
        Step(r, in->any & KDC_UI_GO_RIGHT ? 1 : -1);
    if (r && (in->any & KDC_UI_CONFIRM)) {
        Activate(r, in->milliseconds);
        if (!KdcScreenCurrent()) return;
    }
    if (in->wheel != 0 && rows > visible_rows) {
        Scroll(first[tab] - (in->wheel > 0 ? 1 : -1));
        return;
    }
    if (!in->pointer) {
        touching = false;
        return;
    }
    if (!in->down) dragging = -1;
    if (dragging >= 0) {
        Slide(dragging, in->x);
        return;
    }
    if (in->click)
        for (int i = 0; i < TABS; ++i)
            if (KdcUiInside(tab_boxes[i], in->x, in->y)) {
                Tab(i);
                return;
            }
    if (in->touch) {
        Touch(in);
        return;
    }
    for (int i = 0; i < row_box_count; ++i) {
        if (!KdcUiInside(row_boxes[i], in->x, in->y)) continue;
        const int index = row_box_first + i;
        if ((in->moved || in->click) && index != row[tab]) Choose(index);
        if (in->click) Click(i, in);
        break;
    }
}

/* ---- Drawing ---------------------------------------------------------------------------- */

typedef struct {
    int action, number, enabled, selected, warm, index, count;
    char label[64], value[48];
} RowContext;

static void PaintRow(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const RowContext *r = context;
    const float pad = 16 * u, size = 19 * u;
    if (r->selected) {
        const uint32_t top = r->warm ? 0xffe0525e : 0xffff86ad, bottom = r->warm ? 0xffb83a4c : 0xffe9608f;
        KdcCanvasRect(c, b.x, b.y, b.w, b.h, 11 * u, top, bottom);
        KdcCanvasFrame(c, b.x, b.y, b.w, b.h, 11 * u, fmaxf(1, 1.5f * u), 0x60ffffff);
    }
    const uint32_t ink = !r->enabled ? 0x80c9c3dau : KDC_UI_INK;
    if (r->action) {
        KdcUiLabel(c, (KdcUiBox){b.x + pad, b.y, b.w - 2 * pad, b.h}, size, KDC_UI_LEFT, ink, r->label);
        return;
    }
    const float half = b.w * 0.46f, x = b.x + b.w - half - 8 * u, y = b.y + b.h * 0.5f;
    KdcUiLabel(c, (KdcUiBox){b.x + pad, b.y, b.w - half - pad - 16 * u, b.h}, size, KDC_UI_LEFT, ink, r->label);
    if (r->number) {
        const float t = r->count > 1 ? (float)r->index / (float)(r->count - 1) : 0;
        const float bar = half - 62 * u, h = 8 * u;
        KdcCanvasRect(c, x, y - h * 0.5f, bar, h, h, 0x60000000, 0x60000000);
        if (t > 0) KdcCanvasRect(c, x, y - h * 0.5f, fmaxf(h, bar * t), h, h, KDC_UI_YELLOW, 0xffffb02e);
        KdcCanvasRect(c, x + bar * t - 9 * u, y - 9 * u, 18 * u, 18 * u, 9 * u, 0xffffffff, 0xffe8e2f2);
        KdcUiLabel(c, (KdcUiBox){x + bar + 12 * u, b.y, 50 * u, b.h}, 17 * u, KDC_UI_RIGHT, ink, r->value);
        return;
    }
    const uint32_t arrow = r->selected ? 0xffffffffu : 0x70c9c3dau;
    const float s = 5.5f * u;
    KdcCanvasTriangle(c, x + 6 * u, y, x + 6 * u + s * 1.3f, y - s, x + 6 * u + s * 1.3f, y + s, arrow);
    const float right = x + half - 6 * u;
    KdcCanvasTriangle(c, right, y, right - s * 1.3f, y - s, right - s * 1.3f, y + s, arrow);
    KdcUiLabel(c, (KdcUiBox){x + 22 * u, b.y, half - 44 * u, b.h}, 18 * u, KDC_UI_CENTER,
               r->selected ? KDC_UI_INK : KDC_UI_YELLOW, r->value);
    if (r->count > 2 && r->count < 12) { /* where this value is among them */
        const float dot = 4 * u, gap = 4 * u, wide = (float)r->count * (dot + gap) - gap;
        for (int i = 0; i < r->count; ++i)
            KdcCanvasRect(c, x + (half - wide) * 0.5f + (float)i * (dot + gap), b.y + b.h - 7 * u, dot, dot * 0.7f, dot,
                          i == r->index ? 0xffffffffu : 0x50ffffffu, i == r->index ? 0xffffffffu : 0x50ffffffu);
    }
}

typedef struct { int selected; char name[16]; } TabContext;

static void PaintTab(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const TabContext *t = context;
    if (t->selected) KdcCanvasRect(c, b.x, b.y, b.w, b.h, 10 * u, 0x38ffffff, 0x20ffffff);
    KdcUiLabel(c, b, 18 * u, KDC_UI_CENTER, t->selected ? KDC_UI_INK : KDC_UI_INK_SOFT, t->name);
    if (t->selected)
        KdcCanvasRect(c, b.x + b.w * 0.3f, b.y + b.h - 4 * u, b.w * 0.4f, 3 * u, 2 * u, KDC_UI_PINK, KDC_UI_PINK);
}

typedef struct { char text[200]; } HelpContext;

/* Up to three lines, broken between words. */
static void PaintHelp(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const float size = 16 * u;
    const char *text = ((const HelpContext *)context)->text;
    for (int line = 0; line < 3 && *text; ++line) {
        char part[200] = "";
        size_t fits = 0;
        for (size_t end = 0; ; ++end) {
            if (text[end] && text[end] != ' ') continue;
            memcpy(part, text, end);
            part[end] = '\0';
            if (KdcCanvasTextWidth(part, size) > b.w && fits) break;
            fits = end;
            if (!text[end]) break;
        }
        memcpy(part, text, fits);
        part[fits] = '\0';
        KdcCanvasText(c, b.x, b.y + (float)line * 21 * u, size, part, KDC_UI_INK_SOFT);
        text += fits;
        while (*text == ' ') ++text;
    }
}

static void Draw(const KdcUi *window)
{
    /* On a telephone held upright the menu takes the whole width: rows for fingers. */
    KdcUi larger = *window;
    larger.unit = fmaxf(window->unit, fminf(window->safe.w / 492, window->safe.h / 720));
    const KdcUi *ui = &larger;
    const float u = ui->unit, margin = 20 * u;
    const float w = fminf(452 * u, ui->safe.w - 2 * margin), h = ui->safe.h - 2 * margin;
    const KdcUiBox p = {ui->safe.x + margin, ui->safe.y + margin, w, h};
    KdcUiPanel(ui, p, 22 * u, 0xe0282145, 0xe0151128, KDC_UI_EDGE);
    const float x = p.x + 18 * u, inner = w - 36 * u;
    KdcUiText(ui, (KdcUiBox){x + 4 * u, p.y + 14 * u, inner * 0.6f, 34 * u}, 30 * u, KDC_UI_LEFT, KDC_UI_INK, "Paused");
    char where[64] = "";
    const bool restarts = game.restarts && game.restarts();
    if (restarts) snprintf(where, sizeof(where), "Restarts here to show it");
    else if (game.where) game.where(where, sizeof(where));
    if (*where)
        KdcUiText(ui, (KdcUiBox){x + inner * 0.42f, p.y + 18 * u, inner * 0.58f - 4 * u, 30 * u}, 16 * u, KDC_UI_RIGHT,
                  restarts ? KDC_UI_YELLOW : KDC_UI_INK_SOFT, where);

    float y = p.y + 58 * u;
    for (int i = 0; i < TABS; ++i) {
        TabContext context;
        memset(&context, 0, sizeof(context));
        context.selected = i == tab;
        strncpy(context.name, kTabs[i].name, sizeof(context.name) - 1);
        tab_boxes[i] = (KdcUiBox){x + inner * (float)i / TABS + 2 * u, y, inner / TABS - 4 * u, 36 * u};
        KdcUiAdd(ui, tab_boxes[i], PaintTab, &context, sizeof(context));
    }
    y += 46 * u;
    const float footer = 118 * u, step = 40 * u;
    row_step = step;
    const int rows = Rows(tab);
    visible_rows = (int)((p.y + p.h - footer - y) / step);
    if (visible_rows < 1) visible_rows = 1;
    if (visible_rows > ROWS_MAX) visible_rows = ROWS_MAX;
    Choose(row[tab]);
    row_box_first = first[tab];
    row_box_count = 0;
    KdcSettingRow chosen = {0};
    const char *why = NULL;
    for (int i = first[tab]; i < rows && i < first[tab] + visible_rows; ++i, y += step) {
        const Row *r = At(tab, i);
        const KdcSettingRow v = Read(r);
        RowContext context;
        memset(&context, 0, sizeof(context));
        context.action = r->kind == ROW_ACTION;
        context.number = v.number;
        context.enabled = !WhyNot(r);
        context.selected = i == row[tab];
        context.index = v.index;
        context.count = v.count;
        const bool sure = asking && r->kind == ROW_ACTION && asked == r->what;
        context.warm = sure;
        snprintf(context.label, sizeof(context.label), "%s%s", v.label, sure ? ": press again" : "");
        snprintf(context.value, sizeof(context.value), "%s", v.value);
        const KdcUiBox b = {x, y, inner, step - 4 * u};
        const float half = b.w * 0.46f;
        row_boxes[row_box_count] = b;
        value_boxes[row_box_count++] = (KdcUiBox){b.x + b.w - half - 8 * u, b.y, v.number ? half - 62 * u : half, b.h};
        KdcUiAdd(ui, b, PaintRow, &context, sizeof(context));
        if (i == row[tab]) {
            chosen = v;
            why = WhyNot(r);
        }
    }
    if (rows > visible_rows) {
        const float track = (float)visible_rows * step - 4 * u, top = y - (float)visible_rows * step;
        const float size = track * (float)visible_rows / (float)rows;
        KdcUiPanel(ui, (KdcUiBox){p.x + p.w - 11 * u, top + (track - size) * (float)first[tab] / (float)(rows - visible_rows),
                                  5 * u, size}, 3 * u, 0x80ffffff, 0x80ffffff, 0);
    }
    const float bottom = p.y + p.h - footer;
    KdcUiPanel(ui, (KdcUiBox){x, bottom + 4 * u, inner, fmaxf(1, u)}, 0, 0x30ffffff, 0x30ffffff, 0);
    HelpContext help;
    memset(&help, 0, sizeof(help));
    snprintf(help.text, sizeof(help.text), "%s", why ? why : chosen.description ? chosen.description : "");
    KdcUiAdd(ui, (KdcUiBox){x + 4 * u, bottom + 14 * u, inner - 8 * u, 66 * u}, PaintHelp, &help, sizeof(help));
    const KdcHint hints[] = {{KDC_GLYPH_TABS, "Page"},
                             {chosen.count > 1 ? KDC_GLYPH_MOVE : KDC_GLYPH_CONFIRM, chosen.count > 1 ? "Change" : "Select"},
                             {KDC_GLYPH_BACK, "Resume"}, {KDC_GLYPH_NONE, NULL}};
    KdcUiHints(ui, (KdcUiBox){x, p.y + p.h - 38 * u, inner, 28 * u}, 24 * u, hints);
}

/* The page about the picture leaves the picture as it is. */
static void Backdrop(float *blur, float *dim)
{
    *blur = tab == 1 ? 0 : 1;
    *dim = tab == 1 ? 0 : 0.3f;
}

const KdcScreen kKdcOverlay = {Open, Tick, Draw, Close, Backdrop};

KdcOverlayView KdcOverlayCurrentView(void)
{
    KdcOverlayView view = {.tab = tab, .tabs = TABS, .row = row[tab], .rows = Rows(tab)};
    const Row *r = At(tab, row[tab]);
    if (!r) return view;
    const KdcSettingRow v = Read(r);
    view.label = v.label;
    view.enabled = !WhyNot(r);
    snprintf(view.value, sizeof(view.value), "%s", v.value);
    return view;
}

#include "look_offer.h"

#include <math.h>
#include <string.h>

enum { MODERN, KEEP, CHOICES,
       SETTLE_MS = 600 };  /* a button pressed to skip the titles is no answer */

static void (*answered)(bool modern);
static int chosen;
static bool started;
static uint32_t opened_at;
static KdcUiBox boxes[CHOICES];

void KdcLookOfferConnect(void (*answer)(bool modern)) { answered = answer; }

static void Open(void)
{
    chosen = MODERN;
    started = false;
    memset(boxes, 0, sizeof(boxes));
}

static void Answer(int choice)
{
    KdcScreenClose();
    if (answered) answered(choice == MODERN);
}

static void Tick(const KdcUiInput *in)
{
    if (!started) {
        started = true;
        opened_at = in->milliseconds;
    }
    if (in->milliseconds - opened_at < SETTLE_MS) return;
    if (in->any & KDC_UI_BACK) {
        Answer(KEEP);
        return;
    }
    if (in->any & (KDC_UI_UP | KDC_UI_DOWN)) chosen = !chosen;
    if (in->any & (KDC_UI_CONFIRM | KDC_UI_MENU)) {
        Answer(chosen);
        return;
    }
    if (!in->pointer) return;
    for (int i = 0; i < CHOICES; ++i) {
        if (!KdcUiInside(boxes[i], in->x, in->y)) continue;
        if (in->moved || in->click) chosen = i;
        if (in->click) Answer(i);
        return;
    }
}

static void Draw(const KdcUi *ui)
{
    static const char *const text[] = {
        "Solid 3D shapes, sunlight, shadows and a sky all around,",
        "with a wide picture, smooth motion and a camera you can turn.",
        "The rules, your saves and your assists stay as they are.",
    };
    static const char *const names[CHOICES] = {"Show me the new look", "Keep my settings"};
    enum { LINES = sizeof(text) / sizeof(text[0]) };
    const float u = ui->unit, pad = 30 * u;
    const float w = fminf(640 * u, ui->safe.w - 32 * u), h = 332 * u;
    const float left = ui->safe.x + (ui->safe.w - w) * 0.5f, top = ui->safe.y + (ui->safe.h - h) * 0.5f;
    KdcUiPanel(ui, (KdcUiBox){left, top, w, h}, 22 * u, 0xf0282145, 0xf0151128, KDC_UI_EDGE);
    const float x = left + pad, inner = w - 2 * pad;
    float y = top + 24 * u;
    KdcUiText(ui, (KdcUiBox){x, y, inner, 38 * u}, 30 * u, KDC_UI_CENTER, KDC_UI_INK, "Dream Course has a new look");
    y += 50 * u;
    for (int i = 0; i < LINES; ++i, y += 25 * u)
        KdcUiText(ui, (KdcUiBox){x, y, inner, 24 * u}, 18 * u, KDC_UI_CENTER, KDC_UI_INK_SOFT, text[i]);
    y += 16 * u;
    for (int i = 0; i < CHOICES; ++i, y += 52 * u) {
        const bool on = i == chosen;
        boxes[i] = (KdcUiBox){x, y, inner, 44 * u};
        KdcUiPanel(ui, boxes[i], 12 * u, on ? 0xffff86ad : 0x30ffffff, on ? 0xffe9608f : 0x20ffffff,
                   on ? 0x60ffffff : 0);
        KdcUiText(ui, boxes[i], 20 * u, KDC_UI_CENTER, KDC_UI_INK, names[i]);
    }
    KdcUiText(ui, (KdcUiBox){x, y + 2 * u, inner, 22 * u}, 15 * u, KDC_UI_CENTER, KDC_UI_INK_DIM,
              "Every option can be changed later on the menu's Picture page.");
    const KdcHint hints[] = {{KDC_GLYPH_MOVE, "Move"}, {KDC_GLYPH_CONFIRM, "Choose"},
                             {KDC_GLYPH_BACK, "Keep my settings"}, {KDC_GLYPH_NONE, NULL}};
    KdcUiHintBar(ui, ui->safe.x + ui->safe.w * 0.5f, ui->safe.y + ui->safe.h - 20 * u, hints);
}

const KdcScreen kKdcLookOffer = {.open = Open, .tick = Tick, .draw = Draw};

/* See aim_controller.h and docs/modern-aiming.md. */
#include "aim_controller.h"

#include "kdc_config.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    KEEP_FRAMES = 24,              /* how long a held turn stays ready after the last change */
    FINE_FRAMES = 8,               /* for one degree: half the game's own rate of single steps */
    PULSE_FRAMES = 3, REST_FRAMES = 3,
    MOST_WAITED = 90,              /* a click acts even if the aim has not arrived */
    MOST_NOTCHES = 6,
    MOVED = 3, PULLED = 8,         /* pixels */
};
static const double same_heading = 1.5;    /* degrees: a stick at rest trembles */

static void Aim(KdcAimController *aim, double heading, KdcAimBy by)
{
    if (aim->have_target && aim->by == by &&
        fabs(remainder(heading - aim->target, KDC_AIM_CIRCLE)) < (by == KDC_AIM_BY_STICK ? same_heading : 0.75))
        return;
    aim->target = (int)lround(heading) % KDC_AIM_CIRCLE;
    aim->have_target = true;
    aim->by = by;
    aim->since_change = 0;
}

static void LetGo(KdcAimController *aim, const KdcAimSample *sample)
{
    aim->by = KDC_AIM_BY_PAD;
    aim->have_target = false;
    aim->rest_x = sample->mouse_x;
    aim->rest_y = sample->mouse_y;
}

static void Pulse(KdcAimController *aim, unsigned button)
{
    aim->pulse = button;
    aim->pulse_frames = PULSE_FRAMES;
    aim->rest_frames = REST_FRAMES;
}

/* The mouse aims: at the pointer, or away from a pull. */
static void MouseAim(KdcAimController *aim, const KdcAimOptions *options, const KdcAimContext *context,
                     const KdcAimSample *sample)
{
    double x = sample->mouse_x, y = sample->mouse_y, heading;
    if (options->mouse == KDC_MOUSE_SLINGSHOT) {
        if (!(sample->mouse_buttons & KDC_AIM_MOUSE_LEFT) ||
            hypot(x - aim->press_x, y - aim->press_y) < PULLED) return;
        const KdcCameraPoint ball = KdcCameraProject(&context->view, context->ball[0], context->ball[1],
                                                     context->ball[2], context->width, context->height);
        aim->pulling = true;
        x = ball.x + aim->press_x - x;
        y = ball.y + aim->press_y - y;
    } else if (aim->by != KDC_AIM_BY_MOUSE && hypot(x - aim->rest_x, y - aim->rest_y) < MOVED) {
        return;
    }
    if (KdcAimFromPointer(&context->view, x, y, context->width, context->height, context->ball, &heading))
        Aim(aim, heading, KDC_AIM_BY_MOUSE);
}

static unsigned Turn(KdcAimController *aim, const KdcAimOptions *options, const KdcAimContext *context,
                     const KdcAimSample *sample, unsigned pad, unsigned pressed, unsigned released)
{
    /* The stick points; it is not a pad here. Anything on the pad itself goes first. */
    pad &= ~sample->stick_buttons;
    if (pad & ~(unsigned)KDC_PAD_A) {
        LetGo(aim, sample);
        aim->confirm = false;
        aim->notches = 0;
        return pad;
    }
    double heading;
    const bool mouse = options->mouse != KDC_MOUSE_OFF && sample->mouse && context->have_view;
    if (context->have_view &&
        KdcAimFromStick(&context->view, sample->stick_x, sample->stick_y, sample->dead_zone, &heading)) {
        Aim(aim, heading, KDC_AIM_BY_STICK);
        aim->rest_x = sample->mouse_x;
        aim->rest_y = sample->mouse_y;
    } else {
        /* Fine steps last as long as the stick is held. */
        if (aim->by == KDC_AIM_BY_STICK && sample->fine) aim->have_target = false;
        if (mouse && !aim->confirm) MouseAim(aim, options, context, sample);
    }
    if (options->mouse == KDC_MOUSE_SLINGSHOT ? released & KDC_AIM_MOUSE_LEFT : pressed & KDC_AIM_MOUSE_LEFT) {
        aim->confirm = true;
        aim->waited = 0;
        aim->pulling = false;
    }

    const unsigned held = context->state.held;
    if (aim->loft_sent && (held & (KDC_PAD_UP | KDC_PAD_DOWN))) {
        aim->loft_sent = false;
        aim->notches += aim->notches > 0 ? -1 : 1;
    }
    if ((aim->notches > 0 && context->loft >= 2) || (aim->notches < 0 && context->loft <= 0)) aim->notches = 0;
    if (aim->notches) {
        if (held & KDC_PAD_TURN) return pad;                /* from rest, or it repeats */
        aim->loft_sent = true;
        return pad | (aim->notches > 0 ? KDC_PAD_UP : KDC_PAD_DOWN);
    }

    unsigned buttons = 0;
    if (aim->have_target) {
        buttons = KdcAimSteer(&context->state, aim->target, sample->fine);
        if (sample->fine && buttons) {
            if (aim->since_step < FINE_FRAMES) buttons = 0;
            else aim->since_step = 0;
        }
        const unsigned ready = held & (KDC_PAD_L | KDC_PAD_R);
        if (!buttons && !sample->fine && !aim->confirm && context->state.repeat >= KDC_AIM_CHARGED &&
            aim->since_change < KEEP_FRAMES)
            buttons = ready;
    }
    if (aim->confirm && !buttons && context->settled &&
        (!aim->have_target || context->state.angle == aim->target || ++aim->waited > MOST_WAITED)) {
        aim->confirm = false;
        Pulse(aim, KDC_PAD_A);
        aim->pulse_frames = 2 * PULSE_FRAMES;               /* the guide may still be computed */
    }
    return pad | buttons;
}

static void Camera(KdcAimController *aim, const KdcAimOptions *options, const KdcAimSample *sample,
                   unsigned pressed)
{
    enum { DOUBLE_CLICK = 24 };
    aim->drag_x = aim->drag_y = 0;
    aim->zoom = 0;
    aim->reset_view = false;
    if (options->mouse == KDC_MOUSE_OFF) return;
    if (options->wheel == KDC_WHEEL_ZOOM) aim->zoom = sample->wheel;
    if (aim->since_right < DOUBLE_CLICK) ++aim->since_right;
    /* A middle click, or a double click of the right button: back to the original view. */
    aim->reset_view = (pressed & KDC_AIM_MOUSE_MIDDLE) != 0;
    if (!(sample->mouse_buttons & KDC_AIM_MOUSE_RIGHT)) return;
    if (pressed & KDC_AIM_MOUSE_RIGHT) {
        aim->reset_view |= !aim->dragged && aim->right_known && aim->since_right < DOUBLE_CLICK;
        aim->since_right = 0;
        aim->right_known = true;
        aim->dragged = false;
    }
    else if (aim->dragged || hypot(sample->mouse_x - aim->press_x, sample->mouse_y - aim->press_y) >= MOVED) {
        aim->dragged = true;
        aim->drag_x = sample->mouse_x - aim->last_x;
        aim->drag_y = sample->mouse_y - aim->last_y;
    }
}

unsigned KdcAimControl(KdcAimController *aim, const KdcAimOptions *options,
                       const KdcAimContext *context, const KdcAimSample *sample, unsigned pad)
{
    KdcAimSample now = *sample;
    if (options->mouse == KDC_MOUSE_OFF) { now.mouse_buttons = 0; now.wheel = 0; now.mouse = false; }
    /* A button that is already down when a turn begins, or after a retry, is no click. */
    const bool begins = aim->phase == KDC_AIM_NONE && context->phase != KDC_AIM_NONE;
    const unsigned pressed = begins ? 0 : now.mouse_buttons & ~aim->mouse_buttons;
    const unsigned released = aim->mouse_buttons & ~now.mouse_buttons;
    if (!aim->mouse_known && now.mouse) {
        aim->rest_x = aim->last_x = now.mouse_x;
        aim->rest_y = aim->last_y = now.mouse_y;
        aim->mouse_known = true;
    }
    if (pressed) { aim->press_x = now.mouse_x; aim->press_y = now.mouse_y; }
    Camera(aim, options, &now, pressed);
    aim->mouse_buttons = now.mouse_buttons;
    if (now.mouse) { aim->last_x = now.mouse_x; aim->last_y = now.mouse_y; }

    if (context->phase != aim->phase) {
        aim->phase = context->phase;
        LetGo(aim, &now);
        aim->confirm = aim->pulling = aim->loft_sent = false;
        aim->notches = 0;
        aim->pulse_frames = aim->rest_frames = 0;
    }
    if (aim->phase == KDC_AIM_NONE) return pad;
    if (context->busy) { LetGo(aim, &now); aim->confirm = false; aim->notches = 0; return pad; }
    if (aim->since_change < KEEP_FRAMES) ++aim->since_change;
    if (aim->since_step < FINE_FRAMES) ++aim->since_step;
    if (options->wheel == KDC_WHEEL_LOFT && now.wheel) {
        aim->notches += now.wheel;
        if (abs(aim->notches) > MOST_NOTCHES) aim->notches = aim->notches > 0 ? MOST_NOTCHES : -MOST_NOTCHES;
    }

    if (aim->phase == KDC_AIM_TURN) {
        if (!aim->pulse_frames) pad = Turn(aim, options, context, &now, pad, pressed, released);
        else pad &= ~now.stick_buttons;
    } else {
        if (pressed & KDC_AIM_MOUSE_LEFT) Pulse(aim, KDC_PAD_A);
        else if (aim->phase == KDC_AIM_SPIN && (released & KDC_AIM_MOUSE_RIGHT) && !aim->dragged)
            Pulse(aim, KDC_PAD_B);                          /* back to the aim */
        else if (aim->phase == KDC_AIM_SPIN && aim->notches && !aim->pulse_frames && !aim->rest_frames) {
            Pulse(aim, aim->notches > 0 ? KDC_PAD_RIGHT : KDC_PAD_LEFT);
            aim->notches += aim->notches > 0 ? -1 : 1;
        }
    }
    if (aim->pulse_frames) { --aim->pulse_frames; pad |= aim->pulse; }
    else if (aim->rest_frames) --aim->rest_frames;
    return pad;
}

void KdcAimModelRead(KdcAimModel *model, KdcAimContext *context)
{
    if (context->phase != KDC_AIM_TURN || context->busy) { model->known = false; return; }
    if (!model->known || model->idle >= KDC_AIM_LATEST) {
        *model = (KdcAimModel){.state = context->state, .known = true, .idle = KDC_AIM_LATEST};
        model->state.held = 0;
    }
    context->state = model->state;
    context->settled = model->idle >= KDC_AIM_LATEST;
}

void KdcAimModelWrite(KdcAimModel *model, unsigned pad)
{
    if (!model->known) return;
    if (pad & KDC_PAD_TURN) model->idle = 0;
    else if (model->idle < KDC_AIM_LATEST) ++model->idle;
    if (model->busy) --model->busy;
    else if (KdcAimPass(&model->state, pad)) model->busy = KDC_AIM_BUSY;
}

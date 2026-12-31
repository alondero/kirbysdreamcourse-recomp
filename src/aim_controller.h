#ifndef KDC_AIM_CONTROLLER_H
#define KDC_AIM_CONTROLLER_H

/* From a stick, a trigger and a mouse to the buttons of the original pad, while a player aims,
 * chooses spin and stops the power meter. Pure, like aim_steer.h, which does the turning. */

#include "aim_steer.h"

typedef enum { KDC_AIM_NONE, KDC_AIM_TURN, KDC_AIM_SPIN, KDC_AIM_POWER } KdcAimPhase;
enum { KDC_AIM_MOUSE_LEFT = 1, KDC_AIM_MOUSE_RIGHT = 2, KDC_AIM_MOUSE_MIDDLE = 4 };

/* What the player does, once a frame. */
typedef struct KdcAimSample {
    double stick_x, stick_y;       /* -1 to 1, y down */
    double dead_zone;
    unsigned stick_buttons;        /* directions on the pad that come from this stick only */
    bool fine;                     /* the trigger, or Shift */
    bool mouse;                    /* it is over the picture, or dragging */
    double mouse_x, mouse_y;       /* pixels of the picture */
    unsigned mouse_buttons;        /* down now or since the last sample */
    int wheel;                     /* notches since then, up positive */
} KdcAimSample;

/* What the game is at. */
typedef struct KdcAimContext {
    KdcAimPhase phase;
    bool busy;                     /* its menu, spin window or free view has the pad */
    KdcAimState state;
    bool settled;                  /* `state` includes every button sent */
    int loft;                      /* 0 to 2 upward: first flight, roll, lofted */
    bool have_view;
    KdcCourseCamera view;
    double ball[3];
    int width, height;
} KdcAimContext;

typedef struct KdcAimOptions {
    int mouse, wheel;              /* KDC_MOUSE_*, KDC_WHEEL_* */
} KdcAimOptions;

typedef enum { KDC_AIM_BY_PAD, KDC_AIM_BY_STICK, KDC_AIM_BY_MOUSE } KdcAimBy;

typedef struct KdcAimController {
    KdcAimPhase phase;
    KdcAimBy by;
    bool have_target, confirm, pulling, loft_sent;
    int target;
    unsigned since_change, since_step, waited;
    int notches;                   /* of the wheel, not yet turned into buttons */
    unsigned pulse, pulse_frames, rest_frames;
    unsigned mouse_buttons;
    double rest_x, rest_y;         /* where the mouse lay when something else took over */
    double press_x, press_y, last_x, last_y;
    bool mouse_known, dragged, right_known;
    /* For the camera: what the right button and the wheel ask of it this frame. */
    double drag_x, drag_y;
    int zoom;
    unsigned since_right;          /* frames since the last right click, for a double click */
    bool reset_view;
} KdcAimController;

/* pad: the buttons of the player on turn. Returns those to give the game. */
unsigned KdcAimControl(KdcAimController *aim, const KdcAimOptions *options,
                       const KdcAimContext *context, const KdcAimSample *sample, unsigned pad);

/* Netplay: the game answers some frames late. This plays its part until it has caught up. */
typedef struct KdcAimModel {
    KdcAimState state;
    unsigned busy, idle;
    bool known;
} KdcAimModel;
enum { KDC_AIM_LATEST = 24 };      /* frames: more than any input delay */
/* Before KdcAimControl: puts the model into the context. */
void KdcAimModelRead(KdcAimModel *model, KdcAimContext *context);
/* After it. */
void KdcAimModelWrite(KdcAimModel *model, unsigned pad);
#endif

#ifndef KDC_PHOTO_MODE_H
#define KDC_PHOTO_MODE_H

#include "course_camera.h"
#include "window_screens.h"

#include <stdbool.h>
#include <stdint.h>

/* A free camera over the frozen game, and pictures of what it sees. docs/photo-and-flyover.md. */
extern const KdcScreen kKdcPhotoMode;

typedef struct {
    double yaw, tilt;              /* radians away from the player's view */
    double zoom;                   /* times the player's zoom */
    double pan_x, pan_y;           /* cells away from its middle */
    int fov;                       /* degrees; 0 draws without perspective */
    int blur;                      /* percent: how much is blurred that is out of focus */
    int focus;                     /* percent: what is sharp, nearer or farther than the middle */
    int sun;                       /* degrees */
    int size;                      /* of kKdcPhotoSizes */
} KdcPhotoView;

typedef struct { const char *name; int scale, reduce; } KdcPhotoSize;
enum { KDC_PHOTO_SIZES = 3 };
/* Drawn at `scale` times the 224 rows of the game, then reduced by averaging. */
extern const KdcPhotoSize kKdcPhotoSizes[KDC_PHOTO_SIZES];

/* What photo mode needs from the game. */
typedef struct {
    bool lens;                     /* the GPU draws: perspective, blur, light and large pictures */
    bool light;                    /* there is a sun to turn */
    int fov;                       /* what the course is drawn with now */
    void (*changed)(void);         /* the view is another one */
    void (*take)(void);            /* a picture of this view, with the next frame that is drawn */
    void (*closed)(void);
} KdcPhotoGame;
void KdcPhotoConnect(const KdcPhotoGame *game);

const KdcPhotoView *KdcPhotoCurrentView(void);
/* The player's view as photo mode has it, for a picture of this size. */
void KdcPhotoApply(const KdcPhotoView *photo, KdcCourseCamera *view, int width, int height);

/* For tests. */
typedef struct { int row, rows; bool panel; } KdcPhotoState;
KdcPhotoState KdcPhotoCurrentState(void);

/* ---- In the game (photo_mode_host.c) ---- */
void KdcPhotoOpen(void);
const char *KdcPhotoWhyNot(void);      /* NULL when it can be opened */
bool KdcPhotoOpened(void);
/* Once per simulated frame: KDC_PHOTO_SHOT_FRAME, for tests. */
void KdcPhotoFrame(int frame);
/* Photo mode wants the course's depth. */
bool KdcPhotoWantsDepth(void);
/* From the hooks that draw a frame. `gpu`: OpenGL is current. */
void KdcPhotoDrawn(const uint8_t *field, int width, int height, bool gpu);
/* The picture with what is out of focus blurred, or the same one. */
unsigned KdcPhotoLens(unsigned picture, unsigned depth, int width, int height);

#endif

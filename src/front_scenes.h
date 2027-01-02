#ifndef KDC_FRONT_SCENES_H
#define KDC_FRONT_SCENES_H

/* The title, the course map and the score cards, drawn for the window in place of their pixels:
 * docs/front-scenes.md. Each scene has a capture, which reads the game and its video memory and never
 * writes them, a step for what moves, and a paint function. */

#include "ball_forms.h"
#include "editor_canvas.h"
#include "player_cosmetics.h"
#include "window_ui.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct Ppu;

/* What a capture sees of the video hardware. */
typedef struct KdcFrontVideo {
    const uint16_t *vram;           /* 0x8000 words */
    const uint16_t *colors;         /* 256 */
    uint8_t map[3];                 /* BG1SC, BG2SC, BG3SC */
    uint16_t scroll_y;              /* of background 1 */
    float light;                    /* 0 to 1, with the fades of the game */
} KdcFrontVideo;

typedef struct KdcFrontStyle {
    int character[2];
    uint16_t shades[2][KDC_SHADES];
    const uint8_t *face;            /* as in KdcFigure */
    int extra;                      /* columns of the picture on each side of the 256 */
} KdcFrontStyle;

/* ---- Common tools (front_tools.c) ---- */

/* A name that a member has drawn: one bit for each pixel, the leftmost first. */
enum { KDC_DRAWING_WIDTH = 32, KDC_DRAWING_HEIGHT = 24 };
typedef struct KdcDrawing { uint32_t row[KDC_DRAWING_HEIGHT]; } KdcDrawing;
/* From four by three characters of `planes` bit planes; `ink` is the color number of what is drawn. */
void KdcDrawingRead(const uint16_t *vram, unsigned tiles, unsigned planes, unsigned ink, KdcDrawing *out);
bool KdcDrawingEmpty(const KdcDrawing *drawing);
uint32_t KdcFrontLit(uint32_t color, float light);
/* Written with a round pen: white on a dark slate as the members do it, or dark on white paper if the sheet is filled. */
void KdcDrawingPaint(KdcCanvas *c, const KdcDrawing *drawing, KdcUiBox box, float radius, float light);

/* Letters with a rim around them and a shadow below. */
void KdcFrontLetters(KdcCanvas *c, float x, float y, float size, float rim, const char *text, uint32_t top, uint32_t around);
float KdcFrontLettersCentered(KdcCanvas *c, float x, float y, float size, float rim, const char *text, uint32_t top, uint32_t around);
/* 0 at the start, a little over 1, then 1: how something springs into place. `t` in shares of its time. */
float KdcFrontPop(float t);
float KdcFrontSmooth(float from, float to, float at);
/* Pixels of the window for a place on the native screen. */
typedef struct KdcFrontPlace { float left, top, across, down, unit; } KdcFrontPlace;
KdcFrontPlace KdcFrontPlaceOf(const KdcUi *ui, int extra);
/* Adds a widget that shows only within the picture of the game. */
void KdcFrontAdd(const KdcUi *ui, KdcUiBox box, KdcUiPaint *paint, const void *context, size_t size);
/* A solid star. Sizes in pixels. */
void KdcFrontStar(const KdcUi *ui, float x, float y, float size, float turn, float rock, float glow, float light);

/* Something large that is painted once and then copied, as what lies under moving things has to be painted
 * again with them. A still has to be static. */
typedef struct KdcFrontStill { uint32_t *pixels; int width, height; uint32_t number; uint64_t key; } KdcFrontStill;
/* True if it has to be painted, on `c`: it is new, or has another size or key. */
bool KdcFrontStillBegin(KdcFrontStill *still, int width, int height, uint64_t key, KdcCanvas *c);
void KdcFrontStillAdd(const KdcUi *ui, const KdcFrontStill *still, float x, float y);
/* Reduced or moved by parts of a pixel; x, y: its middle. */
void KdcFrontStillAddScaled(const KdcUi *ui, const KdcFrontStill *still, float x, float y, float scale);
void KdcFrontStillFree(KdcFrontStill *still);

/* Kirby, or who plays in his place. x, y: the middle of his body. */
typedef struct KdcFrontKirby {
    float x, y, radius, turn, lean, stretch, light;         /* turn to his left, lean to the right, in radians; stretch: logarithm of his height */
    KdcActorRig rig;
    KdcActorEyes eyes;
    unsigned frames, player;
} KdcFrontKirby;
void KdcFrontKirbyAdd(const KdcUi *ui, const KdcFrontKirby *kirby, const KdcFrontStyle *style);

/* ---- The score cards (front_card.c) ---- */

enum { KDC_CARD_HOLES = 8, KDC_CARD_CELLS = KDC_CARD_HOLES + 1, KDC_CARD_SIDES = 2 };
typedef enum { KDC_CARD_NONE, KDC_CARD_SOLO, KDC_CARD_RESULT, KDC_CARD_MATCH, KDC_CARD_MATCH_RESULT, KDC_CARD_RANKING } KdcCardKind;
typedef struct KdcCardCell {
    bool shown, one;                /* there is a number; a hole in one */
    int16_t value;
    float age;                      /* frames since it appeared */
} KdcCardCell;
typedef struct KdcScoreCards {
    KdcCardKind kind;
    bool best;                      /* the best record of the course stands on the left */
    float light, below;             /* native pixels below its place, while it slides in */
    unsigned course;                /* as COURSE */
    /* One player: [0] his, [1] the record. A match: by player. The ninth cell is the total. */
    KdcCardCell cell[KDC_CARD_SIDES][KDC_CARD_CELLS];
    KdcDrawing drawing[KDC_CARD_SIDES];
} KdcScoreCards;

/* False if there is no card on the screen. */
bool KdcScoreCardsCapture(const uint8_t *ram, const KdcFrontVideo *video, KdcScoreCards *out);
/* One frame of the game: the ages go on from `before`. */
void KdcScoreCardsStep(const KdcScoreCards *before, KdcScoreCards *now);
void KdcScoreCardsBetween(const KdcScoreCards *from, const KdcScoreCards *to, double alpha, KdcScoreCards *out);
void KdcScoreCardsPaint(const KdcUi *ui, const KdcScoreCards *cards, const KdcFrontStyle *style);

/* ---- The title and its menu (front_title.c) ---- */

enum { KDC_MENU_ROWS = 12, KDC_MENU_LETTERS = 32 };
typedef struct KdcMenuRow { uint8_t line, column; char text[KDC_MENU_LETTERS + 1]; } KdcMenuRow;
typedef struct KdcTitleScene {
    bool active, menu;
    float light;
    float age;                      /* frames since it came on */
    float menu_share;               /* 0 without the menu, 1 with it in its place */
    float menu_age;                 /* frames since its text last changed */
    unsigned count;
    int chosen;                     /* the row beside the pointer, or -1 */
    float pointer;                  /* native line of the pointer, smoothed */
    KdcMenuRow row[KDC_MENU_ROWS];
} KdcTitleScene;

/* False if this is not the title as the USA game shows it, or its menu has something that is not text. */
bool KdcTitleCapture(const uint8_t *ram, const KdcFrontVideo *video, KdcTitleScene *out);
void KdcTitleStep(const KdcTitleScene *before, KdcTitleScene *now);
void KdcTitleBetween(const KdcTitleScene *from, const KdcTitleScene *to, double alpha, KdcTitleScene *out);
/* The lettering of the cartridge, enlarged; taken anew when video memory has another one. */
bool KdcTitleLogo(const KdcFrontVideo *video);
/* Once it is gone: gives back what it keeps for painting. */
void KdcTitleGone(void);
void KdcTitlePaint(const KdcUi *ui, const KdcTitleScene *title, const KdcFrontStyle *style);

/* ---- The course map (front_map.c) ---- */

enum { KDC_MAP_COURSES = 8, KDC_MAP_LAST_COURSE = 8, KDC_MAP_STARS = 64 };
typedef enum { KDC_MAP_HIDDEN, KDC_MAP_ON_STAR, KDC_MAP_ON_FOOT, KDC_MAP_FLAT } KdcMapPose;
typedef struct KdcMapStar {
    bool shown;
    uint8_t kind;                   /* 0 of a trail, 1 of a hop */
    float x, y, age;
} KdcMapStar;
typedef struct KdcCourseMap {
    bool active, extra, panel;
    float light;
    unsigned course, furthest;      /* 0 to 8 */
    int lives;
    uint8_t medal[KDC_MAP_COURSES]; /* 0 none */
    KdcDrawing drawing;
    float scroll_x, scroll_y;
    /* Kirby. */
    KdcMapPose pose;
    bool shadow;
    float x, y, age, pose_age, turn, squash, course_age;
    float burst_x, burst_y, burst;  /* frames since it went off, or below 0 */
    KdcMapStar star[KDC_MAP_STARS]; /* by the slot of their task */
} KdcCourseMap;

bool KdcCourseMapCapture(const uint8_t *ram, const KdcFrontVideo *video, KdcCourseMap *out);
void KdcCourseMapStep(const KdcCourseMap *before, KdcCourseMap *now);
void KdcCourseMapBetween(const KdcCourseMap *from, const KdcCourseMap *to, double alpha, KdcCourseMap *out);
void KdcCourseMapPaint(const KdcUi *ui, const KdcCourseMap *map, const KdcFrontStyle *style);
/* The sky under the island: paints every pixel of `to` that has the color `key`. */
void KdcCourseMapSky(uint8_t *to, size_t pitch, int width, int height, uint32_t key, const KdcCourseMap *map, double frames);

/* ---- The game's side (front_host.c) ---- */

/* Before a frame is drawn: what is shown on the window instead is taken out of the native picture,
 * until KdcFrontRestore. True: the sprites of KdcFrontHides are to be left out. */
bool KdcFrontFrame(struct Ppu *ppu, const uint8_t *ram, const KdcPlayerLook looks[2], bool usable);
void KdcFrontRestore(struct Ppu *ppu);
/* A sprite of this task is drawn on the window instead. */
bool KdcFrontHides(unsigned task_type);
void KdcFrontStateLoaded(void);
/* A scene with a picture to enlarge. */
bool KdcFrontShows(void);
bool KdcFrontBackdrop(uint8_t *to, size_t pitch, const uint8_t *field, int width, int height, double alpha, unsigned scale);
void KdcFrontDraw(const KdcUi *ui);
/* How much the picture behind is out of focus and darkened, 0 to 1. */
void KdcFrontBehind(float *blur, float *dim);

#endif

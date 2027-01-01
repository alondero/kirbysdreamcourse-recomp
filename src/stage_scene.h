#ifndef KDC_STAGE_SCENE_H
#define KDC_STAGE_SCENE_H

/* The course introductions and the award ceremony as scenes of solids, over the window in place of
 * their sprites: docs/stage-actors.md. What the game draws (stage_capture.c) moves what we draw
 * (stage_motion.c), and that is painted (stage_paint.c). Reads the game and never writes it. */

#include "ball_forms.h"
#include "course_sprites.h"
#include "player_cosmetics.h"
#include "stage_pose.h"
#include "window_ui.h"

#include <stdbool.h>
#include <stdint.h>

struct Ppu;

/* ---- What the game draws ---- */

/* What a group of its sprites is. */
typedef enum KdcStageKind {
    KDC_STAGE_PICTURE,              /* stays a picture, enlarged as on a course */
    KDC_STAGE_KIRBY, KDC_STAGE_SHADOW,
    KDC_STAGE_STAR,                 /* one that turns where a foe was */
    KDC_STAGE_CHIP,                 /* a small star that flies */
    KDC_STAGE_GLINT,                /* one with four points */
    KDC_STAGE_POOF,                 /* stars that burst out of something */
    KDC_STAGE_AWAKES,               /* the large star of an ability, with little ones */
    KDC_STAGE_SCATTER,              /* what is left of a parasol */
    KDC_STAGE_CUP, KDC_STAGE_CUP_HOLE, KDC_STAGE_CUP_BORN,
    KDC_STAGE_CHARM,                /* a player on the way to becoming a star */
    KDC_STAGE_WARP, KDC_STAGE_WINDOW,       /* a large star; the one with a player in its window */
    KDC_STAGE_SMOKE, KDC_STAGE_FLAME, KDC_STAGE_IMPACT, KDC_STAGE_BOLT, KDC_STAGE_WIND,
    KDC_STAGE_DIZZY,                /* what circles over a head */
    KDC_STAGE_PARASOL_ONLY, KDC_STAGE_DOT, KDC_STAGE_FLASH,
    KDC_STAGE_CUP_RIM,              /* its live colors, and all of it once nobody can fall in */
    KDC_STAGE_SAUCER,               /* without him */
    KDC_STAGE_NOTHING,              /* a part of something that is drawn as a whole elsewhere */
    KDC_STAGE_KINDS
} KdcStageKind;

typedef struct KdcStageActor {
    KdcSpriteActor from;
    uint8_t ordinal;                /* among the draw requests of its task */
    KdcStageKind kind;
    KdcStagePose pose;
    bool flip;
    uint8_t player;
    float box[4];                   /* of its pixels on the screen: left, top, right, bottom */
    uint32_t row[16];               /* its live colors */
    uint32_t light, shade, vivid;   /* the most frequent bright one, the next, and the strongest */
    uint32_t picture;               /* KdcStagePictureImage */
    uint8_t level;                  /* the priority of its sprites: a layer may lie over it */
} KdcStageActor;

enum { KDC_STAGE_ACTORS = 96 };
typedef enum { KDC_STAGE_NO_SCENE, KDC_STAGE_INTRO, KDC_STAGE_CEREMONY } KdcStageScene;
typedef struct KdcStageShot {
    KdcStageScene scene;
    float light;                    /* 0 to 1, with the fades of the game */
    char title[24];
    uint32_t tint;                  /* of the floor */
    unsigned count;                 /* those behind first */
    KdcStageActor actor[KDC_STAGE_ACTORS];
} KdcStageShot;

/* False if the scene is none of these, or its sprites are not known. */
bool KdcStageCapture(const struct Ppu *ppu, const uint8_t *ram, const uint16_t *palette, const uint8_t *rom, size_t rom_size, KdcStageShot *out);
/* Layouts of a Kirby who rides a saucer, and who has dropped out of it. */
enum { KDC_STAGE_IN_SAUCER = 0x9825, KDC_STAGE_THROWN_OUT = 0x983d, KDC_STAGE_THROWN_OUT_2 = 0x9845 };
/* What a draw request is, by its type, its layouts and its layout. */
KdcStageKind KdcStageKindOf(const KdcSpriteActor *actor, KdcStagePoseKind pose);

/* ---- What is drawn ---- */

/* How somebody stands at one moment. */
typedef struct KdcStageBody {
    float turn[4];                  /* x, y, z, w: his own axes to right, up and to the viewer */
    float stretch;                  /* the logarithm of his height */
    KdcActorRig rig;
} KdcStageBody;

typedef struct KdcStageItem {
    uint32_t id;                    /* the same for as long as it lives */
    uint16_t kind, form;            /* KdcStageKind; KdcBallForm */
    uint8_t eyes, player, grounded, look;
    uint16_t frames;                /* of its life */
    float x, y, size;               /* native pixels */
    float turn, rock, open, alpha;  /* their meaning depends on the kind */
    float age, spin;
    KdcStageBody body;
    uint32_t row[16];
    uint32_t light, shade, vivid, picture;
    float hole_x, hole_y, hole_r;   /* he goes down into it; 0: into none */
    uint8_t free, rainbow;          /* not cut off by the frame of an introduction; the colors of a cup that is played out */
} KdcStageItem;

typedef struct KdcStageFrame {
    KdcStageScene scene;
    float light;
    float title_age;
    char title[24];
    uint32_t tint;
    unsigned count;
    KdcStageItem item[KDC_STAGE_ACTORS];
} KdcStageFrame;

/* One frame of the game. What moves keeps its swing from call to call. */
void KdcStageStep(const KdcStageShot *shot, KdcStageFrame *out);
void KdcStageForget(void);
void KdcStageBetween(const KdcStageFrame *from, const KdcStageFrame *to, double alpha, KdcStageFrame *out);

typedef struct KdcStageStyle {
    int character[2];
    const uint8_t *face;            /* as in KdcFigure */
    int extra;                      /* columns of the picture on each side of the 256 */
} KdcStageStyle;
void KdcStagePaint(const KdcUi *ui, const KdcStageFrame *frame, const KdcStageStyle *style);

/* ---- The game's side (stage_host.c) ---- */
/* The scene would be drawn with solids, if its sprites are known. */
bool KdcStageWanted(const struct Ppu *ppu);
/* Before a frame is drawn. True: its sprites are to be left out. */
bool KdcStageFrameBegin(struct Ppu *ppu, const uint8_t *ram);
/* Another state took the place of the running game. */
void KdcStageStateLoaded(void);
void KdcStageDraw(const KdcUi *ui);
bool KdcStageShows(void);
/* Its floor and what lies behind it, `scale` times as large. False if it cannot. */
bool KdcStageBackdrop(uint8_t *to, size_t pitch, const uint8_t *field, int width, int height, unsigned scale);

#endif

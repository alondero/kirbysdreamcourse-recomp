#ifndef KDC_COURSE_3D_PROPS_H
#define KDC_COURSE_3D_PROPS_H

/* Solid shapes in place of the flat pictures on the course: the ball, stars, the cup, bumper rails
 * and warp rings. docs/models.md. The shapes are made here by arithmetic; colours and faces come
 * from the game's own live palettes and pictures. Nothing here writes the game's memory. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "course_geometry.h"
#include "model_pack.h"

/* ---- How a ball moves ---------------------------------------------------------------- */

/* Native pixels. */
#define KDC_BALL_RADIUS 9.0

typedef enum KdcBallPose {
    KDC_POSE_OTHER,                 /* a transformation: `form` says which */
    KDC_POSE_STANDS,                /* upright, with feet */
    KDC_POSE_ROLLS                  /* a plain ball */
} KdcBallPose;

/* What a ball is: ball_forms.h puts each together. */
typedef enum KdcBallForm {
    KDC_FORM_PLAIN, KDC_FORM_STONE, KDC_FORM_PARASOL, KDC_FORM_FIRE, KDC_FORM_NEEDLE, KDC_FORM_TORNADO,
    KDC_FORM_WHEEL, KDC_FORM_WHEEL_CRASH, KDC_FORM_JUMP, KDC_FORM_FREEZE, KDC_FORM_UFO, KDC_FORM_SPARK,
    KDC_FORM_TIRED, KDC_FORM_FLAT, KDC_FORM_TUMBLES, KDC_FORM_DIZZY, KDC_FORM_ICE, KDC_FORM_RIDER,
    /* His own shape on the move: into the ball before a shot, out of it again, and up after one. */
    KDC_FORM_LEAPS, KDC_FORM_UNROLLS, KDC_FORM_RISES,
    /* Around the high jump (KDC_FORM_JUMP): he gathers his strength, and comes down again. */
    KDC_FORM_GATHERS, KDC_FORM_JUMP_FALLS, KDC_FORMS
} KdcBallForm;

typedef struct KdcBallLook {
    KdcBallPose pose;
    bool asleep;                    /* the eyes are closed */
    float sunk;                     /* radii below the surface, in water */
    float size;
    KdcBallForm form;
} KdcBallLook;
/* What the picture of a player's ball in video memory shows. player: 0 or 2. */
KdcBallLook KdcBallLookOf(const uint8_t *rom, size_t rom_size, const uint16_t *vram, unsigned player);

typedef struct KdcBallMotion {
    bool valid;
    double at[3];                   /* of its lowest point, in native pixels on all axes, z up */
    double speed[3];                /* in a frame */
    double turn[4];                 /* x, y, z, w: from its own axes (y forwards, z up) to the course's */
    double axis[3];                 /* of the squash, on the course */
    double squash, squash_speed;    /* the logarithm of its length along that axis */
    double legs;                    /* 0 rolled up, 1 standing */
    double sunk, size;
    unsigned frames;                /* for blinking and breathing */
    bool asleep;
    KdcBallForm form, left;         /* and the one before */
    unsigned form_frames;           /* since it changed */
    double time, left_time;         /* the same with its parts, and how long the one before lasted */
    double spin;                    /* of a wheel, a tornado, a fall */
    double reach, kick;             /* of the arms and the feet, for a rider: KdcBallGesture */
} KdcBallMotion;

/* A movement that the forms make by themselves: docs/models.md. */
typedef struct KdcBallGesture {
    double lift;                    /* radii above its place */
    double squash;                  /* the logarithm of its height */
    double flip;                    /* radians backwards over his head */
    double twirl;                   /* radians about his own upright */
    double legs, reach;             /* rolled up to standing; arms hanging to straight up */
    double kick;                    /* radii that one foot is ahead of its place, and the other behind */
    double smile;                   /* 0 is the small mouth of his picture, 1 a wide laugh */
    bool shut, joy;                 /* the eyes: closed, or closed with laughing */
} KdcBallGesture;
/* False for a form without one; `out` is then at rest. */
bool KdcBallGestureOf(KdcBallForm form, double time, KdcBallGesture *out);
/* Round in `frames`, and a soft start and end. */
double KdcEase(double from, double to, double at);

/* One frame of the game. `heading` in radians: where it looks when it stands. */
void KdcBallStep(KdcBallMotion *ball, const double at[3], const KdcBallLook *look, double heading);
void KdcBallBlend(const KdcBallMotion *from, const KdcBallMotion *to, double alpha, KdcBallMotion *out);
/* Three by three, in rows: the ball's own axes to the course's, squashed. `turn_only` leaves the
 * squash out. The three lengths always multiply to 1. */
void KdcBallMatrix(const KdcBallMotion *ball, bool turn_only, double out[9]);

/* ---- Shapes -------------------------------------------------------------------------- */

typedef enum KdcShape {
    KDC_SHAPE_SPHERE, KDC_SHAPE_STAR, KDC_SHAPE_CUP_RING, KDC_SHAPE_CUP_LIP, KDC_SHAPE_CUP_WELL,
    KDC_SHAPE_CUP_MOUTH, KDC_SHAPE_RING, KDC_SHAPE_SHADOW,
    /* For the forms of the ball. Those that stand on something reach from 0 to 1 along z. */
    KDC_SHAPE_ROCK, KDC_SHAPE_SPIKES, KDC_SHAPE_CANOPY, KDC_SHAPE_ROD, KDC_SHAPE_FUNNEL, KDC_SHAPE_SAUCER,
    KDC_SHAPE_WHEEL, KDC_SHAPE_FLAME, KDC_SHAPE_SHARD, KDC_SHAPE_CUBE, KDC_SHAPE_SPRING, KDC_SHAPE_CURL,
    KDC_SHAPE_BAND, KDC_SHAPE_BOLT, KDC_SHAPE_CUP_RAINBOW, KDC_SHAPES
} KdcShape;
typedef struct KdcShapeRange { unsigned first, count; } KdcShapeRange;
/* All of them in one list, made once; triangles of three corners. A shape spans about -1 to 1. */
const KdcPropVertex *KdcShapeVertices(KdcShapeRange ranges[KDC_SHAPES], unsigned *count);

enum { KDC_RAIL_VERTICES = 260000 };
/* The bumpers of a course, in cells and elevation steps, or NULL without any. `revision` changes with the shape. */
const KdcPropVertex *KdcRails(const KdcCourseGeometry *geometry, unsigned *count, uint64_t *revision);
bool KdcRailKind(unsigned floor_kind);
bool KdcWarpKind(unsigned floor_kind);

/* ---- The face ------------------------------------------------------------------------ */

enum { KDC_FACE_SIDE = 128 };
/* The eyes and the mouth of the game's 24 x 24 picture that looks at the viewer, as smooth
 * shapes: red is ink, green a blush, blue a glint, alpha the closed eyes. The square spans -1 to 1
 * across the ball. False if the picture has no face. */
bool KdcFaceDecode(const uint8_t tiles[0x120], uint8_t out[KDC_FACE_SIDE * KDC_FACE_SIDE * 4]);
/* That picture in the verified ROM, or NULL. */
const uint8_t *KdcFacePicture(const uint8_t *rom, size_t rom_size);

/* ---- What the renderer draws --------------------------------------------------------- */

typedef enum KdcPropKind {
    KDC_PROP_SOLID,
    KDC_PROP_GLOW,                  /* blended over the course, and hidden by it */
    KDC_PROP_WELL                   /* seen through the shape KDC_SHAPE_CUP_MOUTH */
} KdcPropKind;
typedef enum KdcPropSource { KDC_PROP_SHAPES, KDC_PROP_RAILS, KDC_PROP_PACK, KDC_PROP_SOURCES } KdcPropSource;

enum { KDC_PROPS = 384, KDC_PROP_COLORS = 8 };
typedef struct KdcProp {
    KdcPropKind kind;
    KdcPropSource source;
    unsigned first, count;          /* vertices of that source */
    float at[12];                   /* rows of three by four: its own axes to cells and steps */
    float normal[9];                /* rows: its own directions to the course's, equal axes */
    uint32_t colors[KDC_PROP_COLORS];   /* 0xRRGGBB: lit, shaded, deep, highlight, feet, ink, others */
    float opacity, glow, gloss;
    float reaches;                  /* of the sun, 0 to 1 */
    bool round;                     /* its own position is its direction */
    bool ramp;                      /* the second and third colours are its shaded ones */
    bool face, asleep;
    float smile;                    /* of the face: KdcBallGesture */
    bool joy;
    bool cue;                       /* shown faintly where the course hides it */
    bool ahead;                     /* in front of the whole course */
} KdcProp;

typedef struct KdcProps {
    const KdcProp *items;
    unsigned count;
    struct { const KdcPropVertex *vertices; unsigned count; uint64_t revision; } sources[KDC_PROP_SOURCES];
    const uint8_t *face;            /* KdcFaceDecode, or NULL */
} KdcProps;

/* Fills a prop's places from its own axes (rows of three by three, native pixels), and where its
 * origin lies, in cells and steps. */
void KdcPropPlace(KdcProp *prop, const double axes[9], const double origin[3]);

#endif

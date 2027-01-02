#ifndef KDC_COURSE_SPRITES_H
#define KDC_COURSE_SPRITES_H

#include <stdint.h>
#include <stdbool.h>
#include "course_sprite_view.h"

struct CpuState;
struct Ppu;

/* Observers never write guest state or perform bus reads. The cfg registers
 * the same instruction sites for generated code as Initialize does for LLE. */
void KdcObserveSprites(const struct CpuState *cpu, uint32_t pc);
void KdcObserveProjection(const struct CpuState *cpu, uint32_t pc);
void KdcInitializeSprites(void);
void KdcResetSprites(struct Ppu *ppu);
void KdcPrepareSprites(struct Ppu *ppu, const uint8_t *ram, int extra);
void KdcReportSprites(int frame);
/* Leave out the shot panel, the number over the ball and the portraits (`hud`), and the stars with
 * their riders on the score card (`ride`), or `all`, in the native picture
 * and for KdcVisitOrbitSprites, until told otherwise. Call after KdcPrepareHud. */
void KdcHideSprites(struct Ppu *ppu, bool hud, bool ride, bool all);
/* Besides these, all sprites of the tasks that `hides` names, or NULL. Call it first. */
void KdcHideSpriteTasks(bool (*hides)(unsigned type));

/* One draw request of a task, as the game made it for the sprites that are on the screen now. */
typedef struct KdcSpriteActor {
    int16_t slot;                   /* of its task, in steps of two, or -1 */
    int16_t x, y;                   /* on the screen */
    uint16_t type, clone, animation, layouts, layout;
    uint16_t word[4];               /* TASK_WORD_A, TASK_WORD_B, TASK_DRIFT_X, TASK_DRIFT_Y */
    uint8_t bucket;
    uint32_t generation;            /* goes up when its slot is used again */
} KdcSpriteActor;
typedef struct KdcScenePiece { int16_t x, y; uint16_t attributes; bool large; } KdcScenePiece;
typedef void (*KdcSceneSpriteVisitor)(const KdcSpriteActor *actor, unsigned index, const KdcScenePiece *piece, void *context);
/* The task of the trees on the stage of the dances. A curtain of the background comes down in front of them,
 * so they stay in the native picture when `all` others are hidden. */
enum { KDC_ACTOR_STAGE_TREES = 0x90 };
/* All sprites on the screen of a scene without a course, those in front first, hidden or not.
 * False if the list is not to be trusted. */
bool KdcSceneSprites(KdcSceneSpriteVisitor visitor, void *context);

/* Piece graphics retain their original OBJ attributes. World pieces are
 * camera-facing billboards at cell coordinates, with elevation in 16-pixel
 * terrain steps. Screen pieces use native-screen offsets. Unresolved pieces
 * remain visible, but are explicitly distinguished from known HUD pieces. */
typedef struct KdcOrbitSprite {
    double x, y, z;
    double offset_x, offset_y;
    uint16_t attributes;
    uint8_t large, bucket;
    bool world, unresolved, ground;
    bool ahead;                     /* of the world, but in front of the whole course */
    uint32_t source_pc;
    /* Zero means unverified continuity. Allocation generations distinguish
     * task reuse; piece identity follows the layout address, not OBJ order. */
    uint64_t motion_id;
    uint32_t piece_id;
    /* Whole draw-request displacement from the world anchor, separate from
     * individual animation-piece offsets. Survives a change of layout. */
    double motion_x, motion_y;
    KdcSpriteView view;
    /* Optional immutable ROM tiles, in row-major order for an 8/16px piece.
     * Zero retains the original VRAM texel source. */
    uint32_t view_tiles[4];
    int8_t view_order; /* Transformed attachment: +1 before body, -1 after. */
} KdcOrbitSprite;
typedef void (*KdcOrbitSpriteVisitor)(const KdcOrbitSprite *sprite, void *context);
void KdcVisitOrbitSprites(const struct Ppu *ppu, const uint8_t *ram,
                         KdcOrbitSpriteVisitor visitor, void *context);

#endif

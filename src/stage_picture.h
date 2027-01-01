#ifndef KDC_STAGE_PICTURE_H
#define KDC_STAGE_PICTURE_H

/* The sprites of one actor put together, and enlarged as on a course: for what stays a picture among the
 * solids of a scene. docs/stage-actors.md. */

#include "course_sprites.h"
#include "editor_canvas.h"

enum { KDC_STAGE_PIECES = 64 };
typedef struct KdcStagePieces {
    unsigned count;                 /* those in front first */
    KdcScenePiece piece[KDC_STAGE_PIECES];
} KdcStagePieces;

/* A number for what these sprites show, or 0 without any pixels. x, y: the place on the screen that
 * becomes the anchor of the picture. palette: as KdcCosmeticsPalette. It stays valid for at least the next two frames. */
uint32_t KdcStagePictureOf(const struct Ppu *ppu, const uint16_t palette[256], const KdcStagePieces *pieces, int x, int y);
/* Words of video memory from a character of the sprites on, 0 to 0x1ff. */
void KdcStageTiles(const struct Ppu *ppu, unsigned tile, uint16_t *out, unsigned words);
/* KdcImage of four texels to a native pixel, or NULL if it is gone. */
const KdcImage *KdcStagePictureImage(uint32_t picture);
/* Once a frame, before any is asked for. */
void KdcStagePicturesFrame(void);

#endif

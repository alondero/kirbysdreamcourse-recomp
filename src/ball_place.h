#ifndef KDC_BALL_PLACE_H
#define KDC_BALL_PLACE_H

#include "course_view.h"
#include "decomp_scene_memory.h"

/* Where a ball is shown, `out` in cells and terrain steps.
 *
 * That is the player's record, which physics saves once a frame. During a warp physics waits:
 * until the warp is over the record keeps the way in, while the live ball ($82:AA85) has already
 * the way out. The ball first vanishes, for ten frames; when $82:AAC7 hides it, that routine makes
 * the old place of its picture the new one. */
static inline void KdcBallPlace(const uint8_t *ram, unsigned player, double out[3])
{
    const bool there = KdcReadWord(ram, WARPING) && KdcReadWord(ram, LIVE_PLAYER) == player &&
        KdcReadWord(ram, BALL_PICTURE_X) == KdcReadWord(ram, OLD_PICTURE_X) &&
        KdcReadWord(ram, BALL_PICTURE_X_FRACTION) == KdcReadWord(ram, OLD_PICTURE_X_FRACTION) &&
        KdcReadWord(ram, BALL_PICTURE_Y) == KdcReadWord(ram, OLD_PICTURE_Y) &&
        KdcReadWord(ram, BALL_PICTURE_Y_FRACTION) == KdcReadWord(ram, OLD_PICTURE_Y_FRACTION);
    const unsigned live[3] = {X_FRACTION, Y_FRACTION, Z_FRACTION};
    const unsigned record[3] = {PLAYER_X_FRACTION, PLAYER_Y_FRACTION, PLAYER_Z_FRACTION};
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned low = there ? live[i] : record[i] + player, high = low + (there ? 2 : 4);
        const double value = (int16_t)KdcReadWord(ram, high) * 65536.0 + KdcReadWord(ram, low);
        out[i] = value / (i == 2 ? 23170.0 : 65536.0);   /* a step is $5A82: course_geometry.c */
    }
}

#endif

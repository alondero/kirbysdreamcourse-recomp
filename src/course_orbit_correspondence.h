#ifndef KDC_COURSE_ORBIT_CORRESPONDENCE_H
#define KDC_COURSE_ORBIT_CORRESPONDENCE_H

#include "course_sprites.h"

enum { kKdcOrbitSpriteCapacity = 4096 };

/* Called on the host thread at the simulation boundary. Counts are bounded
 * by kKdcOrbitSpriteCapacity; each output has current_count entries. */
void KdcOrbitMatchSprites(const KdcOrbitSprite *previous, unsigned previous_count,
                          const KdcOrbitSprite *current, unsigned current_count,
                          int *previous_anchor, int *previous_piece);

#endif

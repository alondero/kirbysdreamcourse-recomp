#ifndef KDC_COURSE_PROPS_H
#define KDC_COURSE_PROPS_H

/* Which sprites and floors become solid shapes, from read-only copies of the game's memory. The
 * shapes are course_3d_props.h, the models of a player's pack model_pack.h. docs/models.md. */

#include "course_3d_props.h"
#include "course_effects.h"
#include "course_sprites.h"
#include "course_terrain.h"

struct KdcOrbitCaster;
struct Ppu;

/* The player's models, or NULL. The caller keeps it until it sets another. */
void KdcPropsSetPack(const KdcModelPack *pack);

void KdcPropsReset(void);
/* One frame of the game. `idle`: the way to the viewer, in radians, where a ball looks that waits. */
void KdcPropsStep(const struct Ppu *ppu, const uint8_t *ram, const uint8_t *rom, size_t rom_size, double idle);

/* Who the two balls are (character_archetypes.h), for what they wear. */
void KdcPropsDress(unsigned first, unsigned second);

typedef struct KdcPropsView {
    const struct Ppu *ppu;
    const uint8_t *ram, *rom;
    size_t rom_size;
    const uint16_t *vram;
    const uint32_t *obj_colors;     /* 0xffRRGGBB of the eight sprite palettes */
    const KdcTerrain *terrain;      /* may be NULL */
    const KdcCourseGeometry *geometry;
    double alpha;                   /* between the last two frames */
    double seconds;
    double pitch;                   /* of the viewer above the horizon, in radians */
} KdcPropsView;
/* Takes the sprites that solid shapes replace out of the list and returns how many are left. */
unsigned KdcPropsTake(KdcOrbitSprite *sprites, unsigned count, const KdcPropsView *view);
/* After the light is known. Adds what keeps the sun away and returns the new count. */
unsigned KdcPropsLight(const KdcCourseGrid *grid, const KdcLight *light, struct KdcOrbitCaster *casters,
                       unsigned count);
const KdcProps *KdcPropsList(void);

#endif

#ifndef KDC_COURSE_EFFECTS_H
#define KDC_COURSE_EFFECTS_H

/* What the course view adds to the original picture: light, shadow, sky, particles and ball
 * trails. docs/diorama.md. All of it is drawn from read-only copies of the game's memory. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "course_camera.h"
#include "course_geometry.h"

struct KdcScenery;

enum { KDC_LIGHT_OFF, KDC_LIGHT_SUBTLE, KDC_LIGHT_RICH };
enum { KDC_TRAIL_OFF, KDC_TRAIL_SUBTLE, KDC_TRAIL_VIBRANT, KDC_TRAIL_ABILITY };

typedef struct KdcCourseEffects {
    int lighting;                  /* KDC_LIGHT_* */
    bool contact_shadows;
    bool sky;                      /* the 360-degree sky instead of the game's wallpaper */
    bool particles;
    int trail;                     /* KDC_TRAIL_* */
    bool props;                    /* solid shapes: course_props.h */
    bool depth;                    /* a display shader wants the course's depth */
} KdcCourseEffects;

/* World units: cells across and elevation steps up. On the screen of the original view a cell's
 * edge is 32*sqrt(2) long and a step 16/cos(30 degrees) high. */
#define KDC_CELL_LENGTH 45.254834
#define KDC_STEP_LENGTH 18.475209

/* ---- Light (course_lighting.c) ------------------------------------------------------- */

typedef enum KdcMaterial {
    KDC_MATERIAL_GRASS, KDC_MATERIAL_SAND, KDC_MATERIAL_ICE, KDC_MATERIAL_WATER,
    KDC_MATERIAL_HAZARD, KDC_MATERIAL_BUMPER, KDC_MATERIAL_CUP,
    KDC_MATERIAL_CLIFF,            /* every wall; never in the grid */
} KdcMaterial;

enum { KDC_GRID_CELLS = 0x800, KDC_GRID_FLOATS = 8 };
/* Per cell: the heights of its corners (0,0) (1,0) (1,1) (0,1) and centre, its material, and
 * whether it exists. */
typedef struct KdcCourseGrid {
    float cells[KDC_GRID_CELLS][KDC_GRID_FLOATS];
    unsigned width, height;
    float top;                     /* the highest point */
    uint64_t revision;
} KdcCourseGrid;
KdcMaterial KdcMaterialOfKind(unsigned floor_kind);
/* The course as it is now. The grid keeps its revision while nothing changed. */
const KdcCourseGrid *KdcCourseGridUpdate(const KdcCourseGeometry *geometry, unsigned map);

typedef struct KdcLight {
    int mode;                      /* KDC_LIGHT_* */
    bool contact_shadows;
    float sun[3];                  /* towards it, unit length, all axes in the same unit */
    float sun_color[3];            /* flat ground in the sun has light 1: these are shares of it */
    float sky_color[3], ground_color[3];
    float contrast;                /* 1 for Rich */
} KdcLight;
/* `average` is the mean colour of the scenery, 0xRRGGBB: it tints what the sun does not reach. */
void KdcLightFor(int mode, bool contact_shadows, uint32_t average, KdcLight *light);
/* How much of the sun reaches a point above the course, 0 to 1. The same march as the GPU's. */
double KdcLightReaches(const KdcCourseGrid *grid, const KdcLight *light, double x, double y, double z);
/* What an actor there is multiplied with. In the sun it is exactly 1. */
void KdcLightTint(const KdcLight *light, double reaches, float tint[3]);

/* ---- Sky (course_skybox.c) ----------------------------------------------------------- */

typedef struct KdcSky {
    bool enabled, stars;           /* by night there are stars instead of clouds */
    float near_color[3], far_color[3], patch_color[3], cloud_color[3], haze_color[3];
    uint32_t average;              /* 0xRRGGBB */
} KdcSky;
/* The palette of the course's own scenery: 256 x 256 indices and their live colours. */
void KdcSkyFromScenery(const uint8_t *texels, uint64_t revision, const uint32_t colors[32],
                       uint32_t backdrop, KdcSky *sky);

/* ---- Particles (course_particles.c) -------------------------------------------------- */

typedef enum KdcParticleKind {
    KDC_PARTICLE_SPARK, KDC_PARTICLE_PUFF, KDC_PARTICLE_RING, KDC_PARTICLE_STAR,
    KDC_PARTICLE_CONFETTI, KDC_PARTICLE_DROP, KDC_PARTICLE_KINDS
} KdcParticleKind;
enum { KDC_PARTICLES = 1024 };

typedef struct KdcBurst {
    KdcParticleKind kind;
    unsigned count;
    double x, y, z;                /* cells and elevation steps */
    double spread;                 /* how far apart they start, in cells */
    double speed, lift;            /* cells and steps in a frame */
    double size;                   /* native pixels across */
    unsigned life;                 /* frames */
    const uint32_t *colors;        /* 0xAARRGGBB */
    unsigned color_count;
} KdcBurst;
void KdcParticlesReset(void);      /* none left, and the same course from here every time */
void KdcParticlesEmit(const KdcBurst *burst);
/* One frame. `geometry` (may be NULL) is what they bounce on. */
void KdcParticlesStep(const KdcCourseGeometry *geometry);
unsigned KdcParticlesAlive(void);

/* For the GPU: a square on the screen. */
typedef struct KdcParticleInstance {
    float x, y, half, depth;
    float turn, squash, age;       /* radians; height over width; 0 new to 1 gone */
    uint32_t color, kind;
} KdcParticleInstance;
enum { KDC_PARTICLE_WORDS = 9 };
/* `alpha` between the last two frames. `scale` is output pixels per native one. */
unsigned KdcParticlesDraw(double alpha, const KdcCourseCamera *camera, int width, int height,
                          int scale, KdcParticleInstance *out, unsigned capacity);

/* ---- Trails (course_trails.c) -------------------------------------------------------- */

enum { KDC_TRAIL_FRAMES = 25 };
struct KdcTrajectorySegment;
void KdcTrailsReset(void);
/* Where a ball is this frame, its ability, and whether it moves by itself. */
void KdcTrailsStep(unsigned seat, double x, double y, double z, unsigned ability, bool moving,
                   uint32_t color);
/* `clear`: native pixels from the ball where no ribbon is drawn. */
unsigned KdcTrailsDraw(int style, double clear, double alpha, double frame, const KdcCourseCamera *camera, int width,
                       int height, int scale, struct KdcTrajectorySegment *out, unsigned capacity);

#endif

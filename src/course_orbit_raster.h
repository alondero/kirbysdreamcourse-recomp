#ifndef KDC_COURSE_ORBIT_RASTER_H
#define KDC_COURSE_ORBIT_RASTER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "course_3d_props.h"
#include "course_effects.h"
#include "course_trajectory.h"

/* A projected terrain triangle. Barycentric weights, depth and texture
 * coordinates are all a*x + b*y + c at the centre of output pixel (x,y). */
enum {
    kKdcOrbitTextureTop,
    kKdcOrbitTextureWall,
    kKdcOrbitTextureWallBack
};

typedef struct KdcOrbitFace {
    int left, right, top, bottom;
    double weight[3][3], inv_slope[3];
    int8_t slope_sign[3];
    double depth[3], u[3], v[3];
    /* Affine viewing depth in the original projection, used to decide whether
     * this surface owns the flattened atlas texel it samples. */
    double source_depth[3];
    /* How far source_depth may lie behind an atlas texel's owner before the
     * texel belongs to another surface. */
    double depth_tolerance;
    /* Original projected position where the cliff strips repeat. */
    double wall_origin[2];
    /* Affine original-atlas v coordinate of the lower edge of wall faces;
     * far below the atlas when the edge is not level and has no foot art. */
    double wall_bottom[3];
    double sharp_u, sharp_v;
    uint32_t color;
    bool textured;
    unsigned texture_mode;
    unsigned wall_side; /* which cliff strip: 0 faces left, 1 faces right */
    float normal[3];    /* unit length, where a cell and a step have their true lengths */
    unsigned material;  /* KdcMaterial */
} KdcOrbitFace;

typedef struct KdcOrbitTexture {
    const uint8_t *texels;
    int stride, width, height;
    int scale, left, top;
    const uint32_t *colors;
    uint64_t revision;
    int dirty_y0, dirty_y1; /* in texel rows */
} KdcOrbitTexture;

typedef struct KdcOrbitGpuPiece {
    int x0, x1, y0, y1;
    int size, samples;
    unsigned attributes;
    bool masked;
    unsigned cell_offset; /* into KdcOrbitGpuScene.piece_cells */
    double native_x, native_y;
    double offset_x, offset_y;
    double sprite_z;
    double inverse[4][3], plane[3][2], step;
    double point_y, point_depth, left, top, scale;
    double near_scale;               /* w at the anchor; 1 in parallel projection */
    double down, up;                 /* depth per native pixel below and above the anchor */
    bool silhouette;
    float tint[3], rim;              /* light on a body, when the scene has light */
} KdcOrbitGpuPiece;

/* The course as triangles that do not depend on the camera, for a renderer that projects them
 * itself. Three vertices make a triangle, and all three say the same of it from `tolerance` on. */
typedef struct KdcOrbitVertex {
    float x, y, z;                   /* cells, cells, elevation steps */
    float u, v;                      /* original projected position */
    float source_depth, wall_bottom; /* as in KdcOrbitFace, the latter as a v */
    float tolerance;
    int8_t normal[4];                /* 127 is 1 */
    uint16_t cell;                   /* KDC_ORBIT_WALL_COLOR for walls */
    uint8_t texture_mode, wall_side;
} KdcOrbitVertex;
enum { KDC_ORBIT_WALL_COLOR = 0x800, KDC_ORBIT_COLORS = 0x840 };
typedef struct KdcOrbitMesh {
    const KdcOrbitVertex *vertices;
    unsigned vertex_count;
    uint64_t revision;
    float wall_origin[2];
    bool wall_art;                   /* the backs of walls have artwork too */
    /* The plain colour of each cell and of the walls, 0xMMRRGGBB with the KdcMaterial. */
    const uint32_t *colors;
    /* Where parallel projection puts (0,0,0), and what a cell along x and y and a step up add:
     * output pixels from the pivot across and down, and depth. */
    float origin[3], axes[3][3];
} KdcOrbitMesh;

/* An actor that keeps the sun from the course: an upright capsule. */
enum { KDC_ORBIT_CASTERS = 32 };
typedef struct KdcOrbitCaster {
    float x, y, z, radius;           /* cells, cells, steps, native pixels */
    float height;                    /* between the centres of its ends, in native pixels */
} KdcOrbitCaster;

typedef struct KdcOrbitGpuRect {
    int x0, x1, y0, y1;
} KdcOrbitGpuRect;

/* Persistent 32x32 HD tile atlas + per-frame 8x8 native scratch slots. */
typedef struct KdcOrbitGpuAtlas {
    uint64_t epoch;
    unsigned (*add_hd_tile)(const uint32_t *pixels32x32);
    unsigned (*add_native_tile)(const uint32_t *pixels8x8);
    bool projects;                   /* draws the scene's mesh and needs no faces */
} KdcOrbitGpuAtlas;

typedef struct KdcOrbitGpuScene {
    int width, height, scale;
    /* Perspective: positions are pivot + (parallel position - pivot) / w with w = 1 - k*depth, and
     * the planes of a face hold attribute/w. 0 for parallel projection. */
    double perspective, pivot_x, pivot_y;
    const KdcOrbitFace *faces;
    unsigned face_count;
    KdcOrbitMesh mesh;
    const KdcOrbitTexture *texture;
    int samples;
    bool smooth;
    /* Terrain mask for OBJ priority masking (same revision as terrain). */
    const uint8_t *terrain_mask;
    int terrain_left, terrain_top, terrain_width, terrain_height;
    int terrain_dirty_y0, terrain_dirty_y1;
    uint64_t terrain_mask_revision;
    /* Maximum original-projection depth for each native terrain texel, or NULL
     * when geometric texel ownership is unavailable. */
    const float *terrain_owner_depth;
    int terrain_owner_width, terrain_owner_height;
    uint64_t terrain_owner_revision;
    /* Reusable original cliff-strip art for newly exposed wall backs. */
    const uint8_t *wall_art;
    int wall_art_width, wall_art_height;
    uint64_t wall_art_revision;
    /* Background / scenery. */
    uint32_t backdrop;
    bool has_scenery;
    const uint8_t *scenery_texels;
    bool scenery_hd;
    uint64_t scenery_revision;
    const uint32_t *scenery_colors;
    uint16_t scenery_hscroll, scenery_vscroll;
    /* Sprites in draw order. */
    const KdcOrbitGpuPiece *decals, *bodies, *screen;
    unsigned decal_count, body_count, screen_count;
    const uint32_t *piece_cells;
    unsigned piece_cell_count;
    /* The aiming guide, over the course and under the HUD. */
    const KdcTrajectorySegment *trajectory;
    unsigned trajectory_count;
    /* HUD passes. */
    bool hd_hud;
    const KdcOrbitGpuRect *window_rects;
    unsigned window_rect_count;
    uint32_t window_color;
    /* Pre-screen native BG3 HUD (when !hd_hud). 0 = skip, else 0xffRRGGBB. */
    const uint32_t *pre_hud;
    int pre_hud_y0, pre_hud_y1;
    /* Post-screen HD BG3 HUD (when hd_hud). 0 = skip, bit31=0 => solid,
     * bit31=1 => atlas tile descriptor. */
    const uint32_t *post_hd_hud;
    int post_hd_hud_y0, post_hd_hud_y1;
    /* Post-screen native field restore (when !hd_hud). */
    const uint32_t *restore_pixels;
    const uint8_t *restore_mask;
    int restore_y0, restore_y1;
    /* docs/diorama.md. A screen position and depth in parallel projection are at the course
     * position to_world * (x, y, depth) + world_origin; to_world holds three columns. */
    KdcLight light;
    const KdcCourseGrid *grid;       /* with light only */
    float to_world[9], world_origin[3];
    const KdcOrbitCaster *casters;
    unsigned caster_count;
    KdcSky sky;
    double yaw, pitch, target_x, target_y, seconds;
    const KdcParticleInstance *particles;
    unsigned particle_count;
    const KdcProps *props;           /* solid shapes; only a renderer with `projects` draws them */
    bool want_depth;                 /* bodies and the interface write the depth texture as well */
} KdcOrbitGpuScene;

typedef const KdcOrbitGpuAtlas *KdcOrbitGpuBeginFn(void);
typedef unsigned KdcOrbitGpuComposeFn(const KdcOrbitGpuScene *scene);

/* Registers the desktop OpenGL orbit compositor without coupling course_orbit.c
 * to OpenGL in standalone fixtures or Android builds. */
void KdcOrbitSetGpuCompositor(KdcOrbitGpuBeginFn *begin, KdcOrbitGpuComposeFn *compose);

/* Pre-compiles OpenGL orbit shaders and allocates FBO once the context is active. */
void KdcOrbitGlPrewarm(int width, int height);
/* Returns NULL if OpenGL orbit composition is unavailable. */
const KdcOrbitGpuAtlas *KdcOrbitGlBegin(void);
/* Composes the complete orbit frame on OpenGL and returns its RGBA8 texture,
 * or 0 on error (caller should fall back to CPU). */
unsigned KdcOrbitGlCompose(const KdcOrbitGpuScene *scene);
/* The depth of the last composed frame, R32F: larger is nearer, -FLT_MAX nothing of the course,
 * 1e30 and more the interface. With want_depth only. */
unsigned KdcOrbitGlDepth(void);
/* Reads back a completed GPU orbit texture for differential tests. */
bool KdcOrbitGlReadback(unsigned texture, uint8_t *pixels, size_t pitch,
                        int width, int height);
/* Opens the GPU timer of KDC_ORBIT_GL_TIME; the caller ends the query if this is true. */
bool KdcOrbitTimeCourse(void);

/* The same on the GPU's own rasterizer, course_orbit_hw.c: OpenGL 3.3 or OpenGL ES 3.0. */
void KdcOrbitHwPrewarm(int width, int height);
const KdcOrbitGpuAtlas *KdcOrbitHwBegin(void);
unsigned KdcOrbitHwCompose(const KdcOrbitGpuScene *scene);
unsigned KdcOrbitHwDepth(void);
bool KdcOrbitHwReadback(unsigned texture, uint8_t *pixels, size_t pitch, int width, int height);
/* Samples for each pixel of an edge: 0, 2 or 4, or fewer where the GPU has no more. */
void KdcOrbitHwSetSamples(int samples);

#endif

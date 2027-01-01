#include "course_orbit.h"
#include "player_cosmetics.h"
#include "course_orbit_correspondence.h"
#include "course_orbit_raster.h"
#include "course_camera.h"
#include "course_geometry.h"
#include "ball_place.h"
#include "course_view.h"
#include "course_sprites.h"
#include "course_hud.h"
#include "course_terrain.h"
#include "course_effects.h"
#include "course_props.h"
#include "course_trajectory.h"
#include "decomp_scene_memory.h"
#include "hd_textures.h"
#include "hd_pack.h"
#include "host_parallel.h"
#include "snes/ppu.h"
#include "snes/snes.h"
#include "snes/cart.h"
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

extern Snes *g_snes;
extern uint8_t g_ram[0x20000];

enum {
    GUIDE_MOTION = 0x20000,          /* motion_id of the guide's points and markers */
    RIBBON_CYCLE = 72,               /* frames between two highlights of the ribbon */
    CENTERING_FRAMES = 20,
};
enum { TASK_BALL_STANCE = 0x1a };    /* type of the task that draws the ball before a shot */

static KdcCourseCamera camera = {.zoom = 1};
static KdcCameraRig rig;
/* The lens: the field of view asked for, and whether the last picture came from the GPU, which
 * alone draws in perspective. */
static double field_of_view;
static bool gpu_presents;
/* The close view of a ball that rolls up to the open cup: 0 away to 1. */
static bool shot_camera;
static double shot_near;
static double shot_pitch;          /* that the camera leans in to */
static bool shot_close;
static unsigned shot_rest, shot_player;
static double shot_x, shot_y;
static unsigned map_id = ~0u;
static double focus_height;
static bool focus_ready;
static bool native_raster_skipped;
static unsigned focus_player = ~0u;
static bool high_refresh;
static bool orbit_controls = true;
static bool composed;
static unsigned composed_scale;
static int composed_width, composed_height;
static KdcCourseGeometry prepared_geometry;
static bool prepared_geometry_valid;
static bool native_terrain_warmed;
/* The composed view has replaced the PPU's picture since the last reset. */
static bool entry_presented;

typedef struct Presentation {
    KdcCourseCamera camera;
    KdcOrbitSprite sprites[kKdcOrbitSpriteCapacity];
    KdcTrajectory trajectory;        /* no points: no ribbon */
    unsigned count, frame, map, player;
    int width, height;
    bool valid;
} Presentation;

static Presentation previous, current;
static int previous_piece[kKdcOrbitSpriteCapacity], previous_anchor[kKdcOrbitSpriteCapacity];
static bool continuous;
static bool ribbon;
static unsigned ribbon_tick;
static KdcOrbitPrediction *prediction;
static KdcOrbitShake *shaking;
/* The ball in the middle, while the mouse aims: 0 the original framing to 1. */
static bool can_center, centered;
static double centering;
/* When the ball is suddenly elsewhere - a warp, the other player's turn, back after a fall - the
 * view stays where it was, then flies there. */
enum { GLIDE_WARP_WAIT = 38, GLIDE_FRAMES = 48 };
typedef struct {
    bool start, known;
    unsigned frame, wait;              /* 0: no glide; a ball vanishes before it is elsewhere */
    double from[4];                    /* pivot and look-ahead where it began */
    double ball[2], shown[4];          /* last frame's ball and view */
} Glide;
static Glide glide;
static void GlideStep(unsigned player);
static void CupVisitStep(void);
static double cup_visit;
static KdcCourseEffects effects;
static KdcOrbitDirector *director;
static bool woken;                     /* the camera was at rest before the director */
static double speed = 1, sun_turn;
static unsigned effect_frame;
static double focus_depth, focus_scale;

void KdcOrbitConfigure(bool enabled, bool controls)
{
    if (enabled != high_refresh || controls != orbit_controls) {
        KdcOrbitReset();
        high_refresh = enabled;
        orbit_controls = controls;
    }
}

void KdcOrbitConfigureRibbon(bool enabled, KdcOrbitPrediction *predict)
{
    if (enabled != ribbon) KdcOrbitReset();
    ribbon = enabled;
    prediction = predict;
}

/* Something presents the course even with the camera at rest. */
static bool AlwaysComposes(void)
{
    return director || high_refresh || ribbon || shaking || can_center || field_of_view > 0 || shot_camera ||
        effects.lighting || effects.contact_shadows || effects.sky || effects.particles ||
        effects.trail || effects.depth || effects.props;
}

void KdcOrbitConfigureSpeed(double times) { speed = times; }
void KdcOrbitTurnSun(double angle) { sun_turn = angle; }
void KdcOrbitDirect(KdcOrbitDirector *direct)
{
    /* Back to rest, unless the player has turned the camera meanwhile. */
    if (!direct && woken && camera.yaw == 0 && camera.tilt == 0 && camera.zoom == 1) KdcOrbitReset();
    if (!direct) woken = false;
    director = direct;
}

/* What the presented view has over the captured one. */
static void Shake(KdcCourseCamera *view, double alpha);
static void Present(KdcCourseCamera *view, int width, int height, double alpha)
{
    if (director) director(view, width, height, isfinite(alpha) && alpha < 1 ? fmax(0, alpha) - 1 : 0);
    else Shake(view, alpha);
}

void KdcOrbitConfigureCamera(double fov, bool follow_shot)
{
    fov = fov > 0 ? fmax(KDC_CAMERA_FOV_MIN, fmin(KDC_CAMERA_FOV_MAX, fov)) : 0;
    if ((fov > 0) != (field_of_view > 0) || follow_shot != shot_camera) KdcOrbitReset();
    field_of_view = fov;
    shot_camera = follow_shot;
}

void KdcOrbitConfigureEffects(const KdcCourseEffects *wanted)
{
    const bool composed_before = AlwaysComposes();
    effects = *wanted;
    if (!effects.particles) KdcParticlesReset();
    if (!effects.trail) KdcTrailsReset();
    if (!effects.props) KdcPropsReset();
    if (AlwaysComposes() != composed_before) KdcOrbitReset();
}

void KdcOrbitFocus(double *depth, double *scale)
{
    *depth = focus_depth;
    *scale = focus_scale;
}

void KdcOrbitConfigureCentering(bool possible, bool now)
{
    if (possible != can_center) KdcOrbitReset();
    can_center = possible;
    centered = possible && now;
}
void KdcOrbitConfigureShake(KdcOrbitShake *shake)
{
    if (!shake != !shaking) KdcOrbitReset();
    shaking = shake;
}

/* The presented view only: neither the camera's own state nor the capture has the shake. */
static void Shake(KdcCourseCamera *view, double alpha)
{
    if (!shaking) return;
    shaking(isfinite(alpha) && alpha < 1 ? fmax(0, alpha) - 1 : 0, &view->shake_x, &view->shake_y);
}

/* One frame is prepared on the host thread, then drawn as independent
 * horizontal bands on the worker pool. Everything a band reads is fixed
 * before the first one starts; a band writes only its own rows. */

enum { kBandRows = 8, kMaxBands = 32 }; /* native rows per band: one BG3 character row */
typedef KdcOrbitTexture Texture;
typedef KdcOrbitFace Face;

struct Art;

/* A sprite piece with everything derived from the camera resolved. */
typedef struct Piece {
    const KdcOrbitSprite *sprite;
    int size, samples;
    int x0, x1, y0, y1;       /* output bounds, exclusive ends */
    double left, top, scale;  /* billboard placement */
    KdcCameraPoint point;
    double native[2];         /* original projected anchor, for OBJ masks */
    bool masked;
    /* Ground decals: output pixel and depth to original projected position. */
    double inverse[4][3], plane[3][2], step;
    double near_scale;         /* 1/zoom of the anchor: its w, 1 in parallel projection */
    double down, up;           /* depth per native pixel below and above the anchor */
    struct Art *const *art;   /* enlarged cache entry per 8x8 cell, or NULL */
    unsigned base;             /* OBJ character base in VRAM words */
    const uint32_t *colors;    /* the piece's 16 palette colours */
    bool silhouette;           /* verified player body/attachment occlusion cue */
} Piece;

typedef struct Render {
    uint8_t *pixels;
    size_t pitch;
    int width, height;
    int scale;
    float *depth;
    Ppu *ppu;
    const uint16_t *vram;
    KdcCourseGeometry geometry;
    KdcCourseCamera camera;
    bool hd;
    bool hd_hud;
    const KdcTerrain *terrain;
    Texture texture;
    bool smooth;   /* antialiased texture sampling */
    int samples;   /* per axis, when one pixel spans several texels */
    const Face *faces;
    unsigned face_count;
    const uint32_t *band_faces;
    const unsigned *band_offset;
    unsigned band_count;
    const KdcScenery *scenery; /* NULL without the course scenery signature */
    bool finale; /* BG3 is all wallpaper: no HUD */
    uint32_t backdrop;
    const uint8_t *field;
    const Piece *decals, *bodies, *screen;
    unsigned decal_count, body_count, screen_count;
    const uint16_t *colors;     /* the palette to draw with */
    uint32_t obj_colors[128];
    const KdcTrajectorySegment *trajectory;
    unsigned trajectory_count;
    const KdcCourseGrid *grid; /* with light only */
} Render;

static float *depth_buffer;
static size_t depth_capacity, depth_touched;
static bool depth_hd;
static KdcOrbitSprite sprite_buffer[kKdcOrbitSpriteCapacity];
static unsigned sprite_count;

static void ReleaseArt(void);

static void ReleaseDepth(void)
{
    free(depth_buffer);
    depth_buffer = NULL;
    depth_capacity = depth_touched = 0;
    depth_hd = false;
}

static bool ReserveDepth(int width, int height, unsigned scale)
{
    const size_t count = (size_t)width * height * scale * scale;
    if (count <= depth_capacity) return true;
    ReleaseDepth();
    depth_buffer = malloc(count * sizeof(*depth_buffer));
    if (!depth_buffer) return false;
    depth_capacity = count;
    depth_hd = scale > 1;
    return true;
}

enum { kAttachmentBuckets = 10 };

static bool PlayerPiece(const KdcOrbitSprite *sprite)
{
    unsigned player = sprite->view.player;
    return sprite->world && !sprite->ground && sprite->bucket < kAttachmentBuckets &&
        (player == 0 || player == 2) && (sprite->view_tiles[0] || sprite->view_order) &&
        (sprite->motion_id == 0x100u + player || sprite->motion_id == 0x300u + player);
}

/* Anchors in these identity ranges are the verified ball and its held-object
 * attachment. Ground shadows share the ball identity but remain decals. */
static bool PlayerOcclusionPiece(const KdcOrbitSprite *sprite)
{
    const uint64_t id = sprite->motion_id;
    return sprite->world && !sprite->ground &&
        (id == 0x100u || id == 0x102u || id == 0x300u || id == 0x302u);
}

static void OrderAttachments(void)
{
    typedef struct AttachmentGroup {
        unsigned first, last; /* Sprite slots are one-based; zero ends the list. */
        int order;
    } AttachmentGroup;
    static unsigned next_slot[kKdcOrbitSpriteCapacity];
    static KdcOrbitSprite ordered_sprites[kKdcOrbitSpriteCapacity];
    AttachmentGroup groups[2][kAttachmentBuckets] = {0};

    /* Lower OBJ order wins a depth tie. Reorder only the verified player's
     * pieces within their existing slots and bucket; unrelated sprites keep
     * their positions and the depth test still handles nearer objects. */
    for (unsigned i = 0; i < sprite_count; ++i) {
        const KdcOrbitSprite *sprite = &sprite_buffer[i];
        if (!PlayerPiece(sprite)) continue;
        AttachmentGroup *group = &groups[sprite->view.player / 2][sprite->bucket];
        if (group->last) next_slot[group->last - 1] = i + 1;
        else group->first = i + 1;
        group->last = i + 1;
        next_slot[i] = 0;
        if (sprite->view_order) group->order = sprite->view_order;
    }
    for (unsigned player = 0; player < 2; ++player) {
        for (unsigned bucket = 0; bucket < kAttachmentBuckets; ++bucket) {
            const AttachmentGroup *group = &groups[player][bucket];
            if (!group->order) continue;
            unsigned count = 0;
            for (unsigned pass = 0; pass < 2; ++pass) {
                bool attachment = (pass == 0) == (group->order > 0);
                for (unsigned slot = group->first; slot; slot = next_slot[slot - 1]) {
                    const KdcOrbitSprite *sprite = &sprite_buffer[slot - 1];
                    if (sprite->view.attachment == attachment) ordered_sprites[count++] = *sprite;
                }
            }
            unsigned next = 0;
            for (unsigned slot = group->first; slot; slot = next_slot[slot - 1])
                sprite_buffer[slot - 1] = ordered_sprites[next++];
        }
    }
}

void KdcOrbitReset(void)
{
    ReleaseArt();
    ReleaseDepth();
    KdcSceneryClearPrewarm();
    KdcParticlesReset();
    KdcTrailsReset();
    native_terrain_warmed = entry_presented = false;
    KdcCameraReset(&camera);
    rig = (KdcCameraRig){0};
    shot_near = shot_pitch = 0;
    shot_close = false;
    shot_player = ~0u;
    map_id = ~0u;
    glide = (Glide){0};
    cup_visit = 0;
    focus_height = 0;
    focus_ready = false;
    focus_player = ~0u;
    native_raster_skipped = false;
    composed = false;
    composed_scale = 0;
    composed_width = composed_height = 0;
    prepared_geometry_valid = false;
    current.valid = previous.valid = continuous = false;
}

/* Where the ball is shown: axis 0 and 1 in cells, 2 in terrain steps. */
static double BallCoordinate(unsigned player, unsigned axis)
{
    double at[3];
    KdcBallPlace(g_ram, player, at);
    return at[axis];
}

static double BallHeight(unsigned player) { return BallCoordinate(player, 2); }

/* The cup in cells and terrain steps, as KdcBallPlace gives a ball. */
static void CupPlace(double at[3])
{
    at[0] = (int16_t)KdcReadWord(g_ram, CUP_X_CELL) + KdcReadWord(g_ram, CUP_X_FRACTION) / 65536.0;
    at[1] = (int16_t)KdcReadWord(g_ram, CUP_Y_CELL) + KdcReadWord(g_ram, CUP_Y_FRACTION) / 65536.0;
    at[2] = ((int16_t)KdcReadWord(g_ram, CUP_Z_LEVEL) * 65536.0 + KdcReadWord(g_ram, CUP_Z_FRACTION)) /
        23170.0;                           /* a step is $5A82: ball_place.h */
}

void KdcOrbitDrag(double x, double y, int width, int height, int notches)
{
    if (!(camera.zoom > 0) || (!x && !y && !notches)) return;
    rig.move = KDC_MOVE_NONE;              /* a hand on the camera takes over */
    KdcCameraDrag(&camera, x * speed, width, notches);
    KdcCameraDragTilt(&camera, y * speed, height);
}

void KdcOrbitPinch(double ratio)
{
    if (!(camera.zoom > 0) || ratio == 1) return;
    rig.move = KDC_MOVE_NONE;
    KdcCameraPinch(&camera, ratio);
}

void KdcOrbitMove(KdcCameraMove move)
{
    if (camera.zoom > 0 && (move != KDC_MOVE_HOME || camera.active)) KdcCameraRigStart(&rig, &camera, move);
}

void KdcOrbitTilt(int axis)
{
    const double before = camera.tilt;
    KdcCameraTilt(&camera, axis, speed / 60.0988);
    if (camera.tilt != before) rig.move = KDC_MOVE_NONE;
}

void KdcOrbitSetPitch(double pitch)
{
    camera.active = true;
    KdcCameraSetPitch(&camera, pitch);
}

static bool GroundAt(void *context, double x, double y, double *height)
{
    return KdcCourseGeometrySample(context, x, y, height);
}

/* Up to 1.4 times closer. */
static double ShotZoom(double near) { return fmin(4, camera.zoom * (1 + 0.4 * near)); }

/* A little lower than the player's camera, or as high as it takes to see the ball over the walls
 * and hills before it. */
static double ShotPitch(double x, double y, double z)
{
    enum { HEIGHT = 224 };
    const double low = KdcCameraPitch(&camera) - 7 * KDC_CAMERA_PI / 180;
    KdcCourseCamera view = camera;
    view.zoom = ShotZoom(1);
    view.target_x = x;
    view.target_y = y;
    view.target_z = focus_height;
    if (field_of_view > 0 && gpu_presents) view.fov = field_of_view;
    KdcCourseGeometry geometry;
    if (!g_snes->cart || !KdcCourseGeometryPlayed(&geometry, g_ram, sizeof(g_ram),
            g_snes->cart->rom, g_snes->cart->romImageSize)) return low;
    return KdcCameraClearPitch(&view, x, y, z + 0.5, low, HEIGHT, GroundAt, &geometry);
}

/* The camera leans in while a rolling ball is about to reach the open cup, and holds until the
 * ball has rested a moment. It reads the course and leaves the player's own camera alone. */
static void FollowShot(unsigned player)
{
    enum { REST_FRAMES = 40 };
    const double x = BallCoordinate(player, 0);
    const double y = BallCoordinate(player, 1);
    const double speed = player == shot_player ? hypot(x - shot_x, y - shot_y) : 0;
    double cup[3];
    CupPlace(cup);
    const double away = hypot(x - cup[0], y - cup[1]);
    if (player != shot_player) { shot_close = false; shot_rest = 0; }
    shot_player = player;
    shot_x = x;
    shot_y = y;
    shot_rest = speed > 0.0005 ? 0 : shot_rest + 1;
    const bool open = KdcReadWord(g_ram, CUP_OPEN) != 0;
    if (!shot_camera || !open || away > 3.5 || shot_rest > REST_FRAMES) shot_close = false;
    else if (away < 2.5 && speed > 0.0005 && speed < 0.075) shot_close = true;
    shot_near += ((shot_close ? 1 : 0) - shot_near) * (shot_close ? 0.045 : 0.08);
    if (shot_near < 0.001 && !shot_close) shot_near = 0;
    if (shot_near > 0) {
        /* A ball that rolls behind a hill, and a player who turns the camera, change the pitch at
         * once; the picture follows gently, also on the way back out. */
        const double pitch = ShotPitch(x, y, BallHeight(player));
        shot_pitch = shot_close && shot_near < 0.05 ? pitch : shot_pitch + (pitch - shot_pitch) * 0.08;
    }
}

void KdcOrbitInput(int horizontal, int vertical, bool reset)
{
    prepared_geometry_valid = false;
    ribbon_tick = (ribbon_tick + 1) % RIBBON_CYCLE;
    centering = fmax(0, fmin(1, centering + (centered ? 1.0 : -1.0) / CENTERING_FRAMES));
    if (!g_snes || !g_snes->ppu || !KdcHasCourseTerrain(g_snes->ppu, g_ram)) {
        KdcOrbitReset();
        return;
    }
    unsigned next_map = KdcReadWord(g_ram, MAP_ID);
    if (next_map != map_id) {
        KdcOrbitReset();
        map_id = next_map;
    }
    const double seconds = 1.0 / 60.0988;
    bool was_active = camera.active;
    const KdcCourseCamera before = camera;
    KdcCameraStep(&camera, horizontal, vertical, reset, seconds * speed);
    if (reset || camera.yaw != before.yaw || camera.zoom != before.zoom) rig.move = KDC_MOVE_NONE;
    if (KdcCameraRigStep(&rig, &camera, seconds)) KdcCameraReset(&camera);
    if (reset) current.valid = previous.valid = continuous = false;
    if (AlwaysComposes()) camera.active = true;
    if (reset || (!was_active && camera.active)) focus_ready = false;
    unsigned player = KdcReadWord(g_ram, TURN_PLAYER);
    if (player == 0 || player == 2) FollowShot(player);
    CupVisitStep();
    if (!camera.active || (player != 0 && player != 2)) return;
    unsigned proxy = KdcReadWord(g_ram, METER_TASK);
    bool ball_ready = (int16_t)KdcReadWord(g_ram, ACTOR_SCRIPT + player) >= 0;
    bool proxy_ready = proxy < 128 && !(proxy & 1) &&
                       KdcReadWord(g_ram, TASK_TYPE + proxy) == TASK_BALL_STANCE;
    /* Course PPU registers appear before the hole loader has initialized
     * the ball. Do not adopt its temporary zero-height pivot. */
    if (!ball_ready && !proxy_ready) return;
    /* Orbit at the ground beneath the player, not the zero-height plane
     * far below an elevated course or the tee's height after a shot to
     * another level. Ground (not ball) height keeps bounces from shaking
     * the course; easing hides cliff steps. Over void, keep the last. */
    double z = BallHeight(player), ground;
    KdcCourseGeometry geometry;
    if (g_snes->cart && KdcCourseGeometryPlayed(&geometry, g_ram, sizeof(g_ram),
            g_snes->cart->rom, g_snes->cart->romImageSize) &&
        KdcCourseGeometrySample(&geometry, BallCoordinate(player, 0),
                                BallCoordinate(player, 1), &ground))
        z = ground;
    else if (focus_ready && player == focus_player)
        z = focus_height;
    if (!(z >= -2 && z <= 200)) return;
    if (!focus_ready || player != focus_player)
        focus_height = z;
    else
        focus_height += (z - focus_height) * (1 - exp(-seconds / 0.1));
    focus_ready = true;
    focus_player = player;
    GlideStep(player);
}

static uint32_t Color(unsigned rgb15)
{
    unsigned r = rgb15 & 31, g = (rgb15 >> 5) & 31, b = (rgb15 >> 10) & 31;
    return 0xff000000u | ((r << 3 | r >> 2) << 16) |
           ((g << 3 | g >> 2) << 8) | (b << 3 | b >> 2);
}

static unsigned TilePixel(const uint16_t *vram, unsigned tile,
                           unsigned base, int x, int y, unsigned bpp)
{
    if (tile & 0x4000) x = 7 - x;
    if (tile & 0x8000) y = 7 - y;
    unsigned address = (base + (tile & 1023) * (bpp * 4) + y) & 0x7fff;
    uint32_t plane = vram[address];
    if (bpp == 4) plane |= (uint32_t)vram[(address + 8) & 0x7fff] << 16;
    plane >>= 7 - x;
    return (plane & 1) | ((plane >> 7) & 2) |
           ((plane >> 14) & 4) | ((plane >> 21) & 8);
}

/* Share the PPU's palette-locked tile source with the composed view. The
 * source is stable during a draw; revalidate content once per draw so VRAM
 * uploads, animation and palette cycling cannot leave stale replacements. */
enum { kArtCacheCount = 4096, kArtSide = 8 * kKdcHdScale };
struct Art {
    unsigned address, palette, bpp;
    uint64_t generation;
    uint64_t atlas_epoch;
    unsigned atlas_slot;
    bool rom, valid;
    PpuHdTileQuery query;
    uint32_t *pixels;
    uint64_t pack_revision;
};
static uint64_t art_generation;
static struct Art *art_cache;

static void ReleaseArt(void)
{
    if (!art_cache) return;
    for (unsigned i = 0; i < kArtCacheCount; ++i) free(art_cache[i].pixels);
    free(art_cache);
    art_cache = NULL;
}

static struct Art *HdArtTileFind(const Render *render, unsigned address, bool rom,
                                 unsigned palette, unsigned bpp)
{
    if (!art_cache) {
        art_cache = calloc(kArtCacheCount, sizeof(*art_cache));
        if (!art_cache) return NULL;
    }
    unsigned hash = address ^ (palette << 17) ^ (rom ? 0x55555555u : 0) ^ (bpp << 25);
    hash ^= hash >> 16; hash *= 0x7feb352du; hash ^= hash >> 15;
    unsigned bucket = (hash & (kArtCacheCount / 4 - 1)) * 4;
    struct Art *entry = NULL, *available = NULL;
    bool same = false;
    for (unsigned i = 0; i < 4; ++i) {
        struct Art *candidate = &art_cache[bucket + i];
        if (candidate->valid && candidate->address == address && candidate->rom == rom &&
            candidate->palette == palette && candidate->bpp == bpp) {
            entry = candidate; same = true; break;
        }
        if (!available && (!candidate->valid || candidate->generation != art_generation))
            available = candidate;
    }
    if (!entry) entry = available;
    /* Never evict artwork used by this draw: a full bucket must not trigger
     * an expensive rescale on every alternating source pixel. */
    if (!entry) return NULL;
    if (!entry->pixels) {
        entry->pixels = malloc(kArtSide * kArtSide * sizeof(*entry->pixels));
        if (!entry->pixels) return NULL;
    }
    if (!same || entry->generation != art_generation) {
        PpuHdTileQuery q = {.bpp = bpp, .layer = bpp == 2 ? 2 : 4, .scale = kKdcHdScale,
                            .address = rom ? 0 : (uint16_t)address};
        for (unsigned i = 0; i < bpp * 4; ++i)
            q.words[i] = rom ? g_snes->cart->rom[address + 2 * i] |
                (uint16_t)g_snes->cart->rom[address + 2 * i + 1] << 8 :
                PpuRenderVram(render->ppu)[(address + i) & 0x7fff];
        for (unsigned i = 1; i < (1u << bpp); ++i) q.colors[i] = render->colors[palette + i];
        const uint64_t pack_revision = KdcHdPackAvailable() ? KdcHdPackRevision() : 0;
        if (!same || pack_revision != entry->pack_revision || memcmp(&q, &entry->query, sizeof(q))) {
            if (!pack_revision || !KdcHdPackTile(&q, entry->pixels)) {
                uint8_t indices[kArtSide * kArtSide];
                if (!KdcHdSmoothTile(&q, indices, NULL))
                    KdcHdNearestTile(&q, indices, NULL);
                uint32_t colors[16] = {0};
                for (unsigned k = 1; k < (1u << bpp); ++k) colors[k] = Color(q.colors[k]);
                for (unsigned k = 0; k < kArtSide * kArtSide; ++k) entry->pixels[k] = colors[indices[k]];
            }
            entry->pack_revision = pack_revision;
            entry->query = q;
            entry->atlas_epoch = 0;
            entry->atlas_slot = 0;
        }
        entry->address = address; entry->palette = palette; entry->bpp = bpp;
        entry->rom = rom; entry->valid = true; entry->generation = art_generation;
    }
    return entry;
}

static inline const uint32_t *HdArtTileLookup(const Render *render, unsigned address,
                                              bool rom, unsigned palette, unsigned bpp)
{
    const struct Art *entry = HdArtTileFind(render, address, rom, palette, bpp);
    return entry ? entry->pixels : NULL;
}


/* floor() for coordinates far inside this bias, without a library call. */
static inline int Floor(double value)
{
    return (int)(value + 1048576.0) - 1048576;
}

/* Texel footprint per output pixel, rounded: near 1x (above about 0.67x)
 * pixel art stays point-sampled and sharp; at most a 4x4 grid. */
static int Samples(double scale)
{
    return scale > 0 ? (int)fmax(1, fmin(4, floor(1 / scale + 0.5))) : 1;
}

static double Edge(KdcCameraPoint a, KdcCameraPoint b, double x, double y)
{
    return (x - a.x) * (b.y - a.y) - (y - a.y) * (b.x - a.x);
}

/* The composed terrain colour at an original projected position, or 0. */
static uint32_t SourceColor(const KdcTerrain *terrain, double u, double v, bool wall_only)
{
    if (!terrain) return 0;
    const int x = Floor(u) - terrain->left, y = Floor(v) - terrain->top;
    if (x < 0 || y < 0 || x >= terrain->width || y >= terrain->height) return 0;
    const size_t at = (size_t)y * terrain->width + x;
    if (wall_only && terrain->mask && !(terrain->mask[at] & kKdcTerrainWallArt)) return 0;
    return terrain->colors[terrain->native[at]];
}

/* The course as world-space triangles with original projected texture
 * coordinates. It depends only on the collision planes, so it is rebuilt
 * when they change, not for every camera position. */
typedef struct MeshVertex { double x, y, z, u, v, wall_bottom, source_depth; } MeshVertex;
enum { kMeshTop, kMeshWallArt, kMeshWallFlat };
typedef struct MeshTriangle {
    MeshVertex vertex[3];
    unsigned cell;
    int kind;
    unsigned side;
    double depth_tolerance;
    float normal[3];
} MeshTriangle;

static struct Mesh {
    bool valid;
    uint8_t shape[0x800], elevation[0x800];
    unsigned width, height, building_width;
    int origin_x, origin_y;
    MeshTriangle *triangles;
    unsigned count, capacity;
    /* Texture positions sampled for colours: each cell's centre, and the
     * original cliff artwork whose palette colours newly exposed backs. */
    double (*centers)[3]; /* u, v and source depth. */
    double (*walls)[2];
    unsigned *color_cell; /* Whose centre gives a cell its plain colour. */
    unsigned wall_count;
    KdcOrbitVertex *vertices;    /* the same triangles for the GPU */
    uint64_t revision;
    Face *faces;
    uint32_t *band_faces;
    unsigned band_capacity;
    unsigned band_offset[kMaxBands + 1];
    /* Maximum original-projection depth per native atlas texel. */
    float *owner_depth;
    /* The same of the texel and its neighbours to the right, below and across. */
    float *owner_nearest;
    size_t owner_capacity;
    int owner_width, owner_height, owner_left, owner_top;
    bool owner_valid;
    uint64_t owner_revision;
} mesh;

/* The least tolerance: what flat ground needs. */
static const double kOwnerDepthTolerance = 1.5;

static double SourceDepth(double x, double y, double z)
{
    /* The native view is the orbit projection at yaw zero, without its screen
     * origin: forward cell depth plus the height contribution. Larger values
     * are nearer the original camera. */
    return 32 * (x - y) + 8 * z;
}

/* The owner map is rasterized at native texel centres while mesh samples are
 * continuous, up to 3/4 texel apart. Allow the depth this surface gains over
 * that distance; the slopes facing the original camera gain several times
 * what flat ground does. A cliff of one step hides surfaces 40 units behind
 * it, so half of that still rejects them. */
static double DepthTolerance(const MeshVertex *a, const MeshVertex *b, const MeshVertex *c)
{
    const double bu = b->u - a->u, bv = b->v - a->v, bd = b->source_depth - a->source_depth;
    const double cu = c->u - a->u, cv = c->v - a->v, cd = c->source_depth - a->source_depth;
    const double area = bu * cv - bv * cu;
    if (fabs(area) < 0.000001) return kOwnerDepthTolerance;
    const double slope = (fabs(bd * cv - bv * cd) + fabs(bu * cd - bd * cu)) / fabs(area);
    return fmin(20, fmax(kOwnerDepthTolerance, 0.75 * slope));
}

static unsigned FaceTexture(int kind)
{
    return kind == kMeshTop ? kKdcOrbitTextureTop :
        kind == kMeshWallArt ? kKdcOrbitTextureWall : kKdcOrbitTextureWallBack;
}

static bool MeshPush(MeshVertex a, MeshVertex b, MeshVertex c, unsigned cell, int kind, unsigned side)
{
    /* Equal-height neighbours give walls of no height. */
    const double ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z;
    const double vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
    const double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
    if (nx * nx + ny * ny + nz * nz < 1e-18) return true;
    /* The same where a cell and a step have their true lengths, pointing out of the course. */
    double normal[3] = {nx * KDC_STEP_LENGTH, ny * KDC_STEP_LENGTH, nz * KDC_CELL_LENGTH};
    const double out = kind == kMeshTop ? normal[2] :
        normal[0] * (a.x + b.x + c.x - 3 * (cell % mesh.building_width + 0.5)) +
        normal[1] * (a.y + b.y + c.y - 3 * (cell / mesh.building_width + 0.5));
    const double size = sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]) *
        (out < 0 ? -1 : 1);
    if (mesh.count == mesh.capacity) {
        const unsigned capacity = mesh.capacity ? mesh.capacity * 2 : 1024;
        MeshTriangle *triangles = realloc(mesh.triangles, capacity * sizeof(*triangles));
        if (!triangles) return false;
        mesh.triangles = triangles;
        Face *faces = realloc(mesh.faces, 2 * capacity * sizeof(*faces)); /* clipped in two */
        if (!faces) return false;
        mesh.faces = faces;
        KdcOrbitVertex *grown = realloc(mesh.vertices, 3 * capacity * sizeof(*grown));
        if (!grown) return false;
        mesh.vertices = grown;
        mesh.capacity = capacity;
    }
    const MeshTriangle *made = &mesh.triangles[mesh.count];
    mesh.triangles[mesh.count] = (MeshTriangle){
        {a, b, c}, cell, kind, side, DepthTolerance(&a, &b, &c),
        {(float)(normal[0] / size), (float)(normal[1] / size), (float)(normal[2] / size)}};
    for (unsigned i = 0; i < 3; ++i) {
        const MeshVertex *v = &made->vertex[i];
        KdcOrbitVertex *out = &mesh.vertices[3 * mesh.count + i];
        *out = (KdcOrbitVertex){
            .x = (float)v->x, .y = (float)v->y, .z = (float)v->z, .u = (float)v->u, .v = (float)v->v,
            .source_depth = (float)v->source_depth, .wall_bottom = (float)v->wall_bottom,
            .tolerance = (float)made->depth_tolerance,
            .cell = (uint16_t)(kind == kMeshTop ? cell : KDC_ORBIT_WALL_COLOR),
            .texture_mode = (uint8_t)FaceTexture(kind), .wall_side = (uint8_t)side,
        };
        for (unsigned k = 0; k < 3; ++k) out->normal[k] = (int8_t)lround(made->normal[k] * 127);
    }
    ++mesh.count;
    return true;
}

static bool MeshMatches(const KdcCourseGeometry *geometry)
{
    const size_t cells = (size_t)geometry->width * geometry->height;
    return mesh.valid && mesh.width == geometry->width && mesh.height == geometry->height &&
        mesh.origin_x == geometry->origin_x && mesh.origin_y == geometry->origin_y &&
        !memcmp(mesh.shape, geometry->ram + CELL_SHAPES, cells) &&
        !memcmp(mesh.elevation, g_ram + CELL_ELEVATIONS, cells);
}

static bool MeshUpdate(const KdcCourseGeometry *geometry)
{
    const size_t cells = (size_t)geometry->width * geometry->height;
    if (MeshMatches(geometry))
        return true;
    mesh.valid = false;
    mesh.owner_valid = false;
    mesh.count = mesh.wall_count = 0;
    mesh.building_width = geometry->width;
    double (*centers)[3] = realloc(mesh.centers, cells * sizeof(*centers));
    if (!centers) return false;
    mesh.centers = centers;
    unsigned *color_cell = realloc(mesh.color_cell, cells * sizeof(*color_cell));
    if (!color_cell) return false;
    mesh.color_cell = color_cell;
    double (*walls)[2] = realloc(mesh.walls, cells * 2 * sizeof(*walls));
    if (!walls) return false;
    mesh.walls = walls;
    /* Outer and void-facing cliffs end at elevation zero, where the
     * original projected cliff artwork ends (measured against native 1-1). */
    const double base_height = 0;
    static const double corners[5][2] = {{0,0},{1,0},{1,1},{0,1},{0.5,0.5}};
    static const int neighbor_x[4] = {0,1,0,-1};
    static const int neighbor_y[4] = {-1,0,1,0};
    /* The original atlas only depicts the two camera-facing cliff sides.
     * Reuse their live palette for newly exposed backs; never bake artwork
     * or invent a per-course material index from the collision flags. */
    for (unsigned y = 0; y < geometry->height; ++y) {
        for (unsigned x = 0; x < geometry->width; ++x) {
            for (unsigned edge = 0; edge < 2; ++edge) {
                double u = edge ? 1 : 0.5, v = edge ? 0.5 : 0, z, neighbor;
                if (!KdcCourseCellHeight(geometry, x, y, u, v, &z)) continue;
                int nx = (int)x + neighbor_x[edge], ny = (int)y + neighbor_y[edge];
                if (nx >= 0 && ny >= 0 && KdcCourseCellHeight(geometry,
                    nx, ny, x + u - nx, y + v - ny, &neighbor)) continue;
                if (z <= base_height) continue;
                KdcCourseGeometryProject(geometry, x + u, y + v, (z + base_height) * 0.5,
                    &mesh.walls[mesh.wall_count][0], &mesh.walls[mesh.wall_count][1]);
                ++mesh.wall_count;
            }
        }
    }
    for (unsigned y = 0; y < geometry->height; ++y) {
        for (unsigned x = 0; x < geometry->width; ++x) {
            const unsigned cell = y * geometry->width + x;
            MeshVertex vertices[5];
            bool valid = true;
            for (unsigned i = 0; i < 5; ++i) {
                MeshVertex *v = &vertices[i];
                v->x = x + corners[i][0]; v->y = y + corners[i][1];
                if (!KdcCourseCellHeight(geometry, x, y,
                    corners[i][0], corners[i][1], &v->z)) { valid = false; break; }
                KdcCourseGeometryProject(geometry, v->x, v->y, v->z, &v->u, &v->v);
                v->source_depth = SourceDepth(v->x, v->y, v->z);
                v->wall_bottom = 0;
            }
            mesh.centers[cell][0] = mesh.centers[cell][1] = 0;
            mesh.centers[cell][2] = -FLT_MAX;
            if (!valid) continue;
            mesh.centers[cell][0] = vertices[4].u;
            mesh.centers[cell][1] = vertices[4].v;
            mesh.centers[cell][2] = vertices[4].source_depth;
            for (unsigned i = 0; i < 4; ++i) {
                unsigned next = (i + 1) & 3;
                if (!MeshPush(vertices[i], vertices[next], vertices[4], cell, kMeshTop, 0)) return false;
                /* Adjacent cells may meet at different heights. Build the
                 * vertical exposed face rather than stretching the top. */
                MeshVertex upper_a = vertices[i], upper_b = vertices[next];
                MeshVertex lower_a = vertices[i], lower_b = vertices[next];
                int nx = (int)x + neighbor_x[i], ny = (int)y + neighbor_y[i];
                double za = base_height, zb = base_height;
                if (nx >= 0 && ny >= 0) {
                    (void)KdcCourseCellHeight(geometry, nx, ny,
                        lower_a.x - nx, lower_a.y - ny, &za);
                    (void)KdcCourseCellHeight(geometry, nx, ny,
                        lower_b.x - nx, lower_b.y - ny, &zb);
                }
                lower_a.z = fmin(lower_a.z, za); lower_b.z = fmin(lower_b.z, zb);
                lower_a.source_depth = SourceDepth(lower_a.x, lower_a.y, lower_a.z);
                lower_b.source_depth = SourceDepth(lower_b.x, lower_b.y, lower_b.z);
                KdcCourseGeometryProject(geometry, lower_a.x, lower_a.y, lower_a.z,
                                         &lower_a.u, &lower_a.v);
                KdcCourseGeometryProject(geometry, lower_b.x, lower_b.y, lower_b.z,
                                         &lower_b.u, &lower_b.v);
                /* Foot art belongs only on a level lower edge. */
                const bool level = fabs(lower_a.z - lower_b.z) < 0.001;
                upper_a.wall_bottom = lower_a.wall_bottom = level ? lower_a.v : 1e6;
                upper_b.wall_bottom = lower_b.wall_bottom = level ? lower_b.v : 1e6;
                const int kind = i < 2 ? kMeshWallArt : kMeshWallFlat;
                if (!MeshPush(upper_a, lower_a, lower_b, cell, kind, i & 1) ||
                    !MeshPush(upper_a, lower_b, upper_b, cell, kind, i & 1)) return false;
            }
        }
    }
    const unsigned max_band_refs = mesh.count * kMaxBands;
    if (max_band_refs > mesh.band_capacity) {
        const unsigned capacity = max_band_refs > 1024 ? max_band_refs : 1024;
        uint32_t *band_faces = realloc(mesh.band_faces, capacity * sizeof(*band_faces));
        if (!band_faces) return false;
        mesh.band_faces = band_faces;
        mesh.band_capacity = capacity;
    }
    mesh.width = geometry->width; mesh.height = geometry->height;
    mesh.origin_x = geometry->origin_x; mesh.origin_y = geometry->origin_y;
    memcpy(mesh.shape, geometry->ram + CELL_SHAPES, cells);
    memcpy(mesh.elevation, g_ram + CELL_ELEVATIONS, cells);
    mesh.valid = true;
    ++mesh.revision;
    return true;
}

static double OwnerEdge(double ax, double ay, double bx, double by, double x, double y)
{
    return (x - ax) * (by - ay) - (y - ay) * (bx - ax);
}

static bool CenterVisible(const KdcTerrain *terrain, unsigned cell)
{
    const double *center = mesh.centers[cell];
    const int x = Floor(center[0]) - terrain->left, y = Floor(center[1]) - terrain->top;
    return center[2] != -FLT_MAX && x >= 0 && y >= 0 &&
        x < terrain->width && y < terrain->height &&
        center[2] + 3 >= mesh.owner_depth[(size_t)y * terrain->width + x];
}

/* A cell whose own artwork the original view never shows is one plain
 * colour. Its centre in the image belongs to whatever covers it, often a
 * cliff, so take the colour of the nearest visible square of the same
 * checker parity instead. The line around the course crosses some centres; there
 * the artwork beside the centre is another colour. */
static bool CenterShowsGround(const KdcTerrain *terrain, unsigned cell)
{
    if (!CenterVisible(terrain, cell)) return false;
    static const int beside[4][2] = {{-12, 0}, {12, 0}, {0, -6}, {0, 6}};
    const double u = mesh.centers[cell][0], v = mesh.centers[cell][1];
    const uint32_t color = SourceColor(terrain, u, v, false);
    unsigned same = 0;
    for (unsigned i = 0; i < 4; ++i)
        same += SourceColor(terrain, u + beside[i][0], v + beside[i][1], false) == color;
    return same >= 2;
}

static void ColorCells(const KdcTerrain *terrain)
{
    const unsigned width = mesh.width, count = width * mesh.height;
    for (unsigned cell = 0; cell < count; ++cell) {
        mesh.color_cell[cell] = cell;
        if (mesh.centers[cell][2] == -FLT_MAX || CenterShowsGround(terrain, cell)) continue;
        unsigned best = ~0u;
        for (unsigned other = 0; other < count; ++other) {
            const int dx = (int)(other % width) - (int)(cell % width);
            const int dy = (int)(other / width) - (int)(cell / width);
            const unsigned distance = (unsigned)(dx * dx + dy * dy);
            if (((dx + dy) & 1) || distance >= best || !CenterShowsGround(terrain, other)) continue;
            best = distance;
            mesh.color_cell[cell] = other;
        }
    }
}

/* Rasterize the collision mesh once in the original isometric projection.
 * The flattened terrain atlas is that projection's final image, so a texel is
 * attributable to a surface only when no nearer mesh surface covers the same
 * original pixel. */
static bool OwnerUpdate(const KdcTerrain *terrain)
{
    if (!terrain || terrain->width <= 0 || terrain->height <= 0) {
        mesh.owner_valid = false;
        return true;
    }
    if (mesh.owner_valid && mesh.owner_width == terrain->width &&
        mesh.owner_height == terrain->height && mesh.owner_left == terrain->left &&
        mesh.owner_top == terrain->top)
        return true;
    const size_t count = (size_t)terrain->width * terrain->height;
    if (count > mesh.owner_capacity) {
        float *grown = realloc(mesh.owner_depth, count * sizeof(*grown));
        if (!grown) {
            mesh.owner_valid = false;
            return false;
        }
        mesh.owner_depth = grown;
        grown = realloc(mesh.owner_nearest, count * sizeof(*grown));
        if (!grown) {
            mesh.owner_valid = false;
            return false;
        }
        mesh.owner_nearest = grown;
        mesh.owner_capacity = count;
    }
    for (size_t i = 0; i < count; ++i) mesh.owner_depth[i] = -FLT_MAX;
    for (unsigned i = 0; i < mesh.count; ++i) {
        const MeshTriangle *triangle = &mesh.triangles[i];
        double x[3], y[3], depth[3];
        for (unsigned k = 0; k < 3; ++k) {
            x[k] = triangle->vertex[k].u - terrain->left;
            y[k] = triangle->vertex[k].v - terrain->top;
            depth[k] = triangle->vertex[k].source_depth;
        }
        const int left = (int)fmax(0, floor(fmin(x[0], fmin(x[1], x[2]))));
        const int right = (int)fmin(terrain->width - 1, ceil(fmax(x[0], fmax(x[1], x[2]))));
        const int top = (int)fmax(0, floor(fmin(y[0], fmin(y[1], y[2]))));
        const int bottom = (int)fmin(terrain->height - 1, ceil(fmax(y[0], fmax(y[1], y[2]))));
        if (left > right || top > bottom) continue;
        const double area = OwnerEdge(x[0], y[0], x[1], y[1], x[2], y[2]);
        if (fabs(area) < 0.000001) continue;
        for (int py = top; py <= bottom; ++py) {
            for (int px = left; px <= right; ++px) {
                const double sx = px + 0.5, sy = py + 0.5;
                const double w0 = OwnerEdge(x[1], y[1], x[2], y[2], sx, sy) / area;
                const double w1 = OwnerEdge(x[2], y[2], x[0], y[0], sx, sy) / area;
                const double w2 = 1 - w0 - w1;
                if (w0 < -0.000001 || w1 < -0.000001 || w2 < -0.000001) continue;
                const double d = w0 * depth[0] + w1 * depth[1] + w2 * depth[2];
                const size_t at = (size_t)py * terrain->width + px;
                if (d > mesh.owner_depth[at]) mesh.owner_depth[at] = (float)d;
            }
        }
    }
    for (int y = 0; y < terrain->height; ++y) {
        const float *row = mesh.owner_depth + (size_t)y * terrain->width;
        const float *below = y + 1 < terrain->height ? row + terrain->width : row;
        float *nearest = mesh.owner_nearest + (size_t)y * terrain->width;
        for (int x = 0; x < terrain->width; ++x) {
            const int right = x + 1 < terrain->width ? x + 1 : x;
            const float here = row[x] > below[x] ? row[x] : below[x];
            const float there = row[right] > below[right] ? row[right] : below[right];
            nearest[x] = here > there ? here : there;
        }
    }
    mesh.owner_width = terrain->width;
    mesh.owner_height = terrain->height;
    mesh.owner_left = terrain->left;
    mesh.owner_top = terrain->top;
    ColorCells(terrain);
    mesh.owner_valid = true;
    ++mesh.owner_revision;
    return true;
}

/* The owner map as a sampler of the terrain texture reads it. The texture covers the same area
 * at 1 or kKdcTerrainScale texels for each of the map's, so a texel finds its owner by a shift. */
typedef struct Owners { const float *depth, *nearest; size_t width; unsigned shift; } Owners;

static Owners TextureOwners(const Texture *t)
{
    _Static_assert(kKdcTerrainScale == 4, "the shift below");
    return (Owners){mesh.owner_valid ? mesh.owner_depth : NULL, mesh.owner_valid ? mesh.owner_nearest : NULL,
                    (size_t)mesh.owner_width, t->scale == kKdcTerrainScale ? 2 : 0};
}

/* (x, y) lies in the texture. */
static inline bool SampleOwned(const Owners *owners, int x, int y, double source_depth, double tolerance)
{
    /* Outside the mesh projection, where the map holds -FLT_MAX, there is no
     * positive evidence of an occluder. Keep the sample so authored outlines
     * and shadows are not stripped merely because the reconstructed mesh is
     * approximate. */
    return !owners->depth || source_depth + tolerance >=
        owners->depth[(size_t)(y >> owners->shift) * owners->width + (size_t)(x >> owners->shift)];
}

/* SampleOwned for (x, y) and its neighbours to the right, below and across at once. Most such
 * blocks lie in one place of the map; the ground gains more than its tolerance from one row to the
 * next, so the nearest of several places counts only where the block reaches them. */
static inline bool BlockOwned(const Owners *owners, int x, int y, double source_depth, double tolerance)
{
    if (!owners->depth) return true;
    const int last = (1 << owners->shift) - 1;
    const float *depth = (x & last) == last || (y & last) == last ? owners->nearest : owners->depth;
    return depth && source_depth + tolerance >=
        depth[(size_t)(y >> owners->shift) * owners->width + (size_t)(x >> owners->shift)];
}

/* A corner on its way to the screen. */
typedef struct Corner { KdcCameraPoint at; double value[5]; } Corner;

/* The part of a triangle in front of the near limit: 0, 3 or 4 corners. */
static unsigned ClipNear(const Corner in[3], double k, Corner out[4])
{
    unsigned count = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const Corner *a = &in[i], *b = &in[(i + 1) % 3];
        const double wa = 1 - k * a->at.depth - KDC_CAMERA_NEAR, wb = 1 - k * b->at.depth - KDC_CAMERA_NEAR;
        if (wa >= 0) out[count++] = *a;
        if ((wa >= 0) == (wb >= 0)) continue;
        const double t = wa / (wa - wb);
        Corner *c = &out[count++];
        c->at.x = a->at.x + (b->at.x - a->at.x) * t;
        c->at.y = a->at.y + (b->at.y - a->at.y) * t;
        c->at.depth = a->at.depth + (b->at.depth - a->at.depth) * t;
        for (unsigned n = 0; n < 5; ++n) c->value[n] = a->value[n] + (b->value[n] - a->value[n]) * t;
    }
    return count;
}

/* The plain colours: where a surface has no artwork of its own. */
static uint32_t WallColor(const KdcTerrain *terrain)
{
    unsigned r = 0, g = 0, b = 0, samples = 0;
    for (unsigned i = 0; i < mesh.wall_count; ++i) {
        const uint32_t color = SourceColor(terrain, mesh.walls[i][0], mesh.walls[i][1], true);
        if (!color) continue;
        r += (color >> 16) & 255; g += (color >> 8) & 255; b += color & 255; ++samples;
    }
    return samples ? 0xff000000u | (r / samples << 16) | (g / samples << 8) | (b / samples) : 0xff5a5348;
}

static uint32_t TopColor(const KdcTerrain *terrain, unsigned cell)
{
    const double *center = mesh.centers[mesh.color_cell[cell]];
    const uint32_t color = SourceColor(terrain, center[0], center[1], false);
    return color ? color : 0xff739a52;
}

static unsigned TopMaterial(const Render *render, unsigned cell)
{
    return render->grid ? (unsigned)render->grid->cells[cell][5] : KDC_MATERIAL_GRASS;
}

/* The mesh for a renderer that projects it itself. */
static bool ProjectMesh(Render *render, KdcOrbitMesh *out)
{
    static uint32_t colors[KDC_ORBIT_COLORS];
    if (!MeshUpdate(&render->geometry) || !OwnerUpdate(render->terrain)) return false;
    const unsigned cells = mesh.width * mesh.height;
    for (unsigned cell = 0; cell < cells && cell < KDC_ORBIT_WALL_COLOR; ++cell)
        if (mesh.centers[cell][2] != -FLT_MAX)
            colors[cell] = (TopColor(render->terrain, cell) & 0xffffff) | TopMaterial(render, cell) << 24;
    colors[KDC_ORBIT_WALL_COLOR] = (WallColor(render->terrain) & 0xffffff) | (unsigned)KDC_MATERIAL_CLIFF << 24;
    KdcCourseCamera parallel = render->camera;
    parallel.fov = 0;
    double pivot_x, pivot_y;
    KdcCameraPivot(&render->camera, render->width, render->height, &pivot_x, &pivot_y);
    const KdcCameraPoint o = KdcCameraProject(&parallel, 0, 0, 0, render->width, render->height);
    *out = (KdcOrbitMesh){
        .vertices = mesh.vertices, .vertex_count = 3 * mesh.count, .revision = mesh.revision,
        .wall_origin = {(float)mesh.origin_x, (float)mesh.origin_y},
        .wall_art = render->terrain && render->terrain->wall_native, .colors = colors,
        .origin = {(float)(o.x - pivot_x), (float)(o.y - pivot_y), (float)o.depth},
    };
    for (unsigned k = 0; k < 3; ++k) {
        const KdcCameraPoint p = KdcCameraProject(&parallel, k == 0, k == 1, k == 2, render->width, render->height);
        out->axes[k][0] = (float)(p.x - o.x);
        out->axes[k][1] = (float)(p.y - o.y);
        out->axes[k][2] = (float)(p.depth - o.depth);
    }
    return true;
}

/* Project the mesh for this camera. Before the division by depth the projection is affine, so
 * three multiplications replace trigonometry per vertex. */
static bool ProjectFaces(Render *render, bool build_bands)
{
    if (!MeshUpdate(&render->geometry)) return false;
    const int width = render->width, height = render->height;
    KdcCourseCamera parallel = render->camera;
    parallel.fov = 0;
    const KdcCameraPoint o = KdcCameraProject(&parallel, 0, 0, 0, width, height);
    const KdcCameraPoint px = KdcCameraProject(&parallel, 1, 0, 0, width, height);
    const KdcCameraPoint py = KdcCameraProject(&parallel, 0, 1, 0, width, height);
    const KdcCameraPoint pz = KdcCameraProject(&parallel, 0, 0, 1, width, height);
    /* Perspective divides positions by w = 1 - k*depth, and then the planes hold attribute/w,
     * which is linear on the screen, instead of the attribute. */
    const double k_depth = KdcCameraPerspective(&render->camera, height);
    double pivot_x, pivot_y;
    KdcCameraPivot(&render->camera, width, height, &pivot_x, &pivot_y);
    const Texture *texture = &render->texture;
    if (!OwnerUpdate(render->terrain)) return false;

    const uint32_t wall_color = WallColor(render->terrain);

    unsigned count = 0, last_cell = ~0u;
    uint32_t top_color = 0;
    for (unsigned i = 0; i < mesh.count; ++i) {
        const MeshTriangle *triangle = &mesh.triangles[i];
        Corner corners[4], whole[3];
        for (unsigned k = 0; k < 3; ++k) {
            const MeshVertex *v = &triangle->vertex[k];
            KdcCameraPoint *p = &whole[k].at;
            p->x = o.x + (px.x - o.x) * v->x + (py.x - o.x) * v->y + (pz.x - o.x) * v->z;
            p->y = o.y + (px.y - o.y) * v->x + (py.y - o.y) * v->y + (pz.y - o.y) * v->z;
            p->depth = o.depth + (px.depth - o.depth) * v->x + (py.depth - o.depth) * v->y +
                       (pz.depth - o.depth) * v->z;
            whole[k].value[0] = p->depth;
            whole[k].value[1] = (v->u - texture->left) * texture->scale;
            whole[k].value[2] = (v->v - texture->top) * texture->scale;
            whole[k].value[3] = v->source_depth;
            whole[k].value[4] = (v->wall_bottom - texture->top) * texture->scale;
        }
        unsigned corner_count = 3;
        if (k_depth > 0) {
            corner_count = ClipNear(whole, k_depth, corners);
            for (unsigned k = 0; k < corner_count; ++k) {
                Corner *c = &corners[k];
                const double q = 1 / (1 - k_depth * c->at.depth);
                c->at.x = pivot_x + (c->at.x - pivot_x) * q;
                c->at.y = pivot_y + (c->at.y - pivot_y) * q;
                for (unsigned n = 0; n < 5; ++n) c->value[n] *= q;
            }
        } else {
            memcpy(corners, whole, sizeof(whole));
        }
        for (unsigned part = 0; part + 2 < corner_count; ++part) {
        const Corner *corner[3] = {&corners[0], &corners[part + 1], &corners[part + 2]};
        const KdcCameraPoint p[3] = {corner[0]->at, corner[1]->at, corner[2]->at};
        const double area = Edge(p[0], p[1], p[2].x, p[2].y);
        if (fabs(area) < 0.000001) continue;
        Face *face = &mesh.faces[count];
        face->left = (int)fmax(0, floor(fmin(p[0].x, fmin(p[1].x, p[2].x))));
        face->right = (int)fmin(width - 1, ceil(fmax(p[0].x, fmax(p[1].x, p[2].x))));
        face->top = (int)fmax(0, floor(fmin(p[0].y, fmin(p[1].y, p[2].y))));
        face->bottom = (int)fmin(height - 1, ceil(fmax(p[0].y, fmax(p[1].y, p[2].y))));
        if (face->left > face->right || face->top > face->bottom) continue;
        /* weight[k] is the barycentric weight of vertex k at a pixel centre. */
        const double inv_area = 1.0 / area;
        for (unsigned k = 0; k < 2; ++k) {
            const KdcCameraPoint a = p[(k + 1) % 3], c = p[(k + 2) % 3];
            const double wx = (c.y - a.y) * inv_area, wy = -(c.x - a.x) * inv_area;
            face->weight[k][0] = wx;
            face->weight[k][1] = wy;
            face->weight[k][2] = (-a.x * (c.y - a.y) + a.y * (c.x - a.x)) * inv_area + 0.5 * (wx + wy);
        }
        for (unsigned k = 0; k < 3; ++k)
            face->weight[2][k] = (k == 2) - face->weight[0][k] - face->weight[1][k];
        for (unsigned k = 0; k < 3; ++k) {
            const double slope = face->weight[k][0];
            if (slope > 0) { face->slope_sign[k] = 1; face->inv_slope[k] = -1.0 / slope; }
            else if (slope < 0) { face->slope_sign[k] = -1; face->inv_slope[k] = -1.0 / slope; }
            else { face->slope_sign[k] = 0; face->inv_slope[k] = 0.0; }
        }
        double *plane[5] = {face->depth, face->u, face->v, face->source_depth, face->wall_bottom};
        for (unsigned n = 0; n < 5; ++n)
            for (unsigned k = 0; k < 3; ++k)
                plane[n][k] = corner[0]->value[n] * face->weight[0][k] + corner[1]->value[n] * face->weight[1][k] +
                              corner[2]->value[n] * face->weight[2][k];
        face->depth_tolerance = triangle->depth_tolerance;
        face->wall_side = triangle->side;
        memcpy(face->normal, triangle->normal, sizeof(face->normal));
        face->material = triangle->kind != kMeshTop ? KDC_MATERIAL_CLIFF :
            TopMaterial(render, triangle->cell);
        face->wall_origin[0] = mesh.origin_x;
        face->wall_origin[1] = mesh.origin_y;
        double sharp_u = 1.0 / hypot(face->u[0], face->u[1]);
        double sharp_v = 1.0 / hypot(face->v[0], face->v[1]);
        if (!(sharp_u > 1)) sharp_u = 1;
        if (!(sharp_v > 1)) sharp_v = 1;
        if (!(sharp_u < 64)) sharp_u = 64;
        if (!(sharp_v < 64)) sharp_v = 64;
        face->sharp_u = sharp_u;
        face->sharp_v = sharp_v;
        if (triangle->kind == kMeshTop) {
            if (triangle->cell != last_cell) {
                last_cell = triangle->cell;
                top_color = TopColor(render->terrain, last_cell);
            }
            face->color = top_color;
        } else {
            face->color = wall_color;
        }
        face->texture_mode = FaceTexture(triangle->kind);
        face->textured = texture->texels &&
            (face->texture_mode != kKdcOrbitTextureWallBack ||
             (render->terrain && render->terrain->wall_native));
        ++count;
        }
    }
    render->faces = mesh.faces;
    render->face_count = count;
    if (!build_bands) {
        render->band_faces = NULL;
        render->band_offset = NULL;
        render->band_count = 0;
        return true;
    }
    const int band_h = kBandRows * render->scale;
    const unsigned bands = (unsigned)((height + band_h - 1) / band_h);
    unsigned band_counts[kMaxBands] = {0};
    unsigned total_refs = 0;
    for (unsigned i = 0; i < count; ++i) {
        unsigned b0 = (unsigned)(mesh.faces[i].top / band_h);
        unsigned b1 = (unsigned)(mesh.faces[i].bottom / band_h);
        if (b1 >= bands) b1 = bands - 1;
        for (unsigned b = b0; b <= b1; ++b) { ++band_counts[b]; ++total_refs; }
    }
    if (total_refs > mesh.band_capacity) {
        const unsigned capacity = total_refs > 1024 ? total_refs * 2 : 1024;
        uint32_t *grown = realloc(mesh.band_faces, capacity * sizeof(*grown));
        if (!grown) return false;
        mesh.band_faces = grown;
        mesh.band_capacity = capacity;
    }
    unsigned cursor[kMaxBands];
    mesh.band_offset[0] = 0;
    for (unsigned b = 0; b < bands; ++b) {
        cursor[b] = mesh.band_offset[b];
        mesh.band_offset[b + 1] = mesh.band_offset[b] + band_counts[b];
    }
    for (unsigned i = 0; i < count; ++i) {
        unsigned b0 = (unsigned)(mesh.faces[i].top / band_h);
        unsigned b1 = (unsigned)(mesh.faces[i].bottom / band_h);
        if (b1 >= bands) b1 = bands - 1;
        for (unsigned b = b0; b <= b1; ++b) mesh.band_faces[cursor[b]++] = i;
    }
    render->band_faces = mesh.band_faces;
    render->band_offset = mesh.band_offset;
    render->band_count = bands;
    return true;
}

static inline uint32_t Mix(uint32_t a, uint32_t b, unsigned weight)
{
    const uint32_t rb = ((a & 0xff00ff) * (256 - weight) + (b & 0xff00ff) * weight) >> 8 & 0xff00ff;
    const uint32_t g = ((a & 0x00ff00) * (256 - weight) + (b & 0x00ff00) * weight) >> 8 & 0x00ff00;
    return 0xff000000u | rb | g;
}

/* floor() for a value of int's range, without a library call and, unlike Floor, exact just
 * below an integer. */
static inline double WholeBelow(double value)
{
    const double whole = (double)(int)value;
    return whole > value ? whole - 1 : whole;
}

/* A period is a power of two, and its inverse exact. */
static inline double PositiveMod(double value, double period, double inverse)
{
    return value - period * WholeBelow(value * inverse);
}

/* What the texels of one face have in common. */
typedef struct Surface {
    const Face *face;
    const Texture *texture;
    Owners owners;
    /* The cliff strips, NULL for a face that has none. */
    const uint8_t *strip;
    int strip_stride, strip_height;
    unsigned strip_scale;
    double texel;               /* original pixels per texel: a power of two */
} Surface;

static Surface FaceSurface(const Render *render, const Face *face)
{
    Surface s = {.face = face, .texture = &render->texture, .owners = TextureOwners(&render->texture),
                 .texel = render->texture.scale > 0 ? 1.0 / render->texture.scale : 1};
    if (face->texture_mode == kKdcOrbitTextureTop || !render->terrain || !render->terrain->wall_native)
        return s;
    const bool enlarged = render->texture.scale == kKdcTerrainScale && render->terrain->wall_hd;
    s.strip = enlarged ? render->terrain->wall_hd : render->terrain->wall_native;
    s.strip_scale = enlarged ? kKdcTerrainScale : 1;
    s.strip_stride = kKdcTerrainWallWidth * (int)s.strip_scale;
    s.strip_height = kKdcTerrainWallHeight * (int)s.strip_scale;
    return s;
}

/* Where an original projected position falls in the cliff strips. Both strips
 * repeat every 32 by 16 pixels along their own slant. Starting half a period
 * in keeps the neighbours a blend needs inside the image. */
static inline void WallStripCoords(const Surface *s, double u, double v,
                                   double bottom, double *x, double *y)
{
    const Face *face = s->face;
    const double ax = u * s->texel + s->texture->left - face->wall_origin[0];
    const double ay = v * s->texel + s->texture->top - face->wall_origin[1];
    /* The foot is one parallelogram per cell: it starts at the height of the
     * lower edge's upper end. */
    const double along = PositiveMod(ax, 32, 1.0 / 32) / 2;
    const double foot = ay - (bottom * s->texel + s->texture->top - face->wall_origin[1] -
                              (face->wall_side ? 16 - along : along));
    *x = (64 * face->wall_side + 16 + PositiveMod(ax - 16, 32, 1.0 / 32)) * s->strip_scale;
    *y = (foot >= 0 ? 32 + (foot < 15 ? foot : 15) : 8 + PositiveMod(ay - 8, 16, 1.0 / 16)) * s->strip_scale;
}

static inline uint32_t WallStripColor(const Surface *s, int x, int y)
{
    if (x < 0 || y < 0 || x >= s->strip_stride || y >= s->strip_height) return s->face->color;
    const unsigned index = s->strip[(size_t)y * s->strip_stride + x];
    const uint32_t color = index ? s->texture->colors[index] : 0;
    return color ? color : s->face->color;
}

/* The lower edge of a wall as an atlas v, at an output pixel. */
static inline double WallBottom(const Face *face, int px, int py)
{
    return face->wall_bottom[0] * px + face->wall_bottom[1] * py + face->wall_bottom[2];
}

/* What a face shows where the original view has nothing of it. */
static inline uint32_t Fallback(const Surface *s, double u, double v, int px, int py)
{
    if (!s->strip) return s->face->color;
    double sx, sy;
    WallStripCoords(s, u, v, WallBottom(s->face, px, py), &sx, &sy);
    return WallStripColor(s, Floor(sx), Floor(sy));
}

static inline unsigned SharpWeight(double fraction, double sharp)
{
    double f = (fraction - 0.5) * sharp + 0.5;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    return (unsigned)(f * 256 + 0.5);
}

static uint32_t FallbackSmooth(const Surface *s, double u, double v, int px, int py)
{
    if (!s->strip) return s->face->color;
    double sx, sy;
    WallStripCoords(s, u, v, WallBottom(s->face, px, py), &sx, &sy);
    const double a = sx - 0.5, b = sy - 0.5;
    const int tx = Floor(a), ty = Floor(b);
    if (tx < 0 || ty < 0 || tx + 1 >= s->strip_stride || ty + 1 >= s->strip_height)
        return WallStripColor(s, Floor(sx), Floor(sy));
    const unsigned wx = SharpWeight(a - tx, s->face->sharp_u);
    const unsigned wy = SharpWeight(b - ty, s->face->sharp_v);
    return Mix(Mix(WallStripColor(s, tx, ty), WallStripColor(s, tx + 1, ty), wx),
               Mix(WallStripColor(s, tx, ty + 1), WallStripColor(s, tx + 1, ty + 1), wx), wy);
}

/* Walls show the original pixels wherever the original view showed that wall,
 * and the strip those pixels were drawn from everywhere else. */
static inline uint32_t Texel(const Surface *s, double u, double v, int px, int py, double source_depth)
{
    const Texture *t = s->texture;
    const int x = Floor(u), y = Floor(v);
    if (s->face->texture_mode != kKdcOrbitTextureWallBack &&
        (unsigned)x < (unsigned)t->width && (unsigned)y < (unsigned)t->height) {
        const unsigned index = t->texels[(size_t)y * t->stride + x];
        const uint32_t color = index ? t->colors[index] : 0;
        if (color && SampleOwned(&s->owners, x, y, source_depth, s->face->depth_tolerance)) return color;
    }
    return Fallback(s, u, v, px, py);
}

/* The four texels around a position, blended; each is the fallback where it belongs to another
 * surface or is empty. */
static inline uint32_t TexelSmooth(const Surface *s, double u, double v, int px, int py, double source_depth)
{
    const Texture *t = s->texture;
    const Face *face = s->face;
    if (face->texture_mode == kKdcOrbitTextureWallBack) return FallbackSmooth(s, u, v, px, py);
    const double a = u - 0.5, b = v - 0.5;
    const int tx = Floor(a), ty = Floor(b);
    if ((unsigned)tx >= (unsigned)(t->width - 1) || (unsigned)ty >= (unsigned)(t->height - 1))
        return Texel(s, u, v, px, py, source_depth);
    const size_t stride = (size_t)t->stride;
    const uint8_t *texel = t->texels + (size_t)ty * stride + tx;
    const unsigned index[4] = {texel[0], texel[1], texel[stride], texel[stride + 1]};
    uint32_t color[4];
    unsigned missing = 0;
    if (BlockOwned(&s->owners, tx, ty, source_depth, face->depth_tolerance)) {
        if (index[0] && index[0] == index[1] && index[0] == index[2] && index[0] == index[3] &&
            t->colors[index[0]]) return t->colors[index[0]];
        for (int k = 0; k < 4; ++k) {
            color[k] = index[k] ? t->colors[index[k]] : 0;
            missing |= (unsigned)!color[k] << k;
        }
    } else
    for (int k = 0; k < 4; ++k) {
        color[k] = index[k] && SampleOwned(&s->owners, tx + (k & 1), ty + (k >> 1), source_depth,
                                           face->depth_tolerance) ? t->colors[index[k]] : 0;
        missing |= (unsigned)!color[k] << k;
    }
    if (missing) {
        const uint32_t fallback = FallbackSmooth(s, u, v, px, py);
        if (missing == 15) return fallback;
        for (int k = 0; k < 4; ++k) if (!color[k]) color[k] = fallback;
    }
    if (color[0] == color[1] && color[0] == color[2] && color[0] == color[3]) return color[0];
    const unsigned wx = SharpWeight(a - tx, face->sharp_u), wy = SharpWeight(b - ty, face->sharp_v);
    return Mix(Mix(color[0], color[1], wx), Mix(color[2], color[3], wx), wy);
}

/* The pixel centres of row y inside all three edges of a face, which may be none. */
static inline bool FaceSpan(const Face *face, int y, int *first, int *last)
{
    double low = face->left, high = face->right;
    for (unsigned k = 0; k < 3; ++k) {
        const double base = face->weight[k][1] * y + face->weight[k][2] + 0.000001;
        if (face->slope_sign[k] > 0) {
            const double edge = base * face->inv_slope[k];
            if (edge > low) low = edge;
        } else if (face->slope_sign[k] < 0) {
            const double edge = base * face->inv_slope[k];
            if (edge < high) high = edge;
        } else if (base < 0) {
            return false;
        }
    }
    if (!(low <= high + 1)) return false;
    int x0 = (int)-WholeBelow(-(low - 1e-9)), x1 = (int)WholeBelow(high + 1e-9);
    if (x0 < face->left) x0 = face->left;
    if (x1 > face->right) x1 = face->right;
    *first = x0;
    *last = x1;
    return x0 <= x1;
}

enum { kMaxWidth = (256 + 2 * kPpuExtraLeftRight) * kKdcHdScale, kBandFaces = 0xffff };

/* Which face each pixel of a band shows: its place in the band's list, plus one. Only pixels
 * that some face covers are written. */
typedef struct BandOwners { uint16_t face[kBandRows * kKdcHdScale][kMaxWidth]; } BandOwners;

/* Shade the pixels of a row that show this face. The planes are stepped across the whole span, also
 * past hidden pixels: where a span starts is part of how its sums round. */
static void ShadeSpan(const Render *render, const Surface *s, const uint16_t *shown, uint16_t id,
                      int y, int x0, int x1)
{
    const Face *face = s->face;
    uint32_t *row = (uint32_t *)(render->pixels + (size_t)y * render->pitch);
    if (!face->textured) {
        for (int x = x0; x <= x1; ++x) if (shown[x] == id) row[x] = face->color;
        return;
    }
    while (x1 >= x0 && shown[x1] != id) --x1;
    double u = face->u[0] * x0 + face->u[1] * y + face->u[2];
    double v = face->v[0] * x0 + face->v[1] * y + face->v[2];
    double source_depth = face->source_depth[0] * x0 + face->source_depth[1] * y + face->source_depth[2];
    const double u_step = face->u[0], v_step = face->v[0], source_step = face->source_depth[0];
    const int samples = render->samples;
#define KDC_EACH_SHOWN \
    for (int x = x0; x <= x1; ++x, u += u_step, v += v_step, source_depth += source_step) \
        if (shown[x] == id)
    if (samples > 1) {
        /* Zoomed out, one output pixel spans several source texels.
         * Average a grid across its footprint instead of
         * point-sampling one, which makes fine checkerboards
         * shimmer. The texture is affine in screen space. */
        const unsigned n = (unsigned)(samples * samples);
        const unsigned inverse = 65536 / n + 1;     /* exact for a sum of 16 bytes */
        double across[4][3], down[4][3];
        for (int k = 0; k < samples; ++k) {
            const double d = (k + 0.5) / samples - 0.5;
            across[k][0] = d * face->u[0];
            across[k][1] = d * face->v[0];
            across[k][2] = d * face->source_depth[0];
            down[k][0] = d * face->u[1];
            down[k][1] = d * face->v[1];
            down[k][2] = d * face->source_depth[1];
        }
        KDC_EACH_SHOWN {
            unsigned red_blue = 0, green = 0;
            for (int j = 0; j < samples; ++j)
                for (int k = 0; k < samples; ++k) {
                    const uint32_t sample = Texel(s, u + across[k][0] + down[j][0], v + across[k][1] + down[j][1],
                                                  x, y, source_depth + across[k][2] + down[j][2]);
                    red_blue += sample & 0xff00ff;
                    green += sample >> 8 & 255;
                }
            row[x] = 0xff000000u | ((red_blue >> 16) * inverse >> 16) << 16 |
                (green * inverse >> 16) << 8 | (red_blue & 0xffff) * inverse >> 16;
        }
    } else if (render->smooth) {
        KDC_EACH_SHOWN row[x] = TexelSmooth(s, u, v, x, y, source_depth);
    } else {
        KDC_EACH_SHOWN row[x] = Texel(s, u, v, x, y, source_depth);
    }
#undef KDC_EACH_SHOWN
}

/* Rasterize the faces binned into this band, covering rows [y0,y1): depth first, then only the
 * face that each pixel ends up showing is shaded. */
static void TerrainRows(const Render *render, unsigned band, int y0, int y1)
{
    BandOwners shown;
    const unsigned end = band < render->band_count ? render->band_offset[band + 1] : 0;
    const unsigned band_start = band < render->band_count ? render->band_offset[band] : 0;
    for (unsigned begin = band_start; begin < end; begin += kBandFaces) {
        const unsigned count = end - begin < kBandFaces ? end - begin : kBandFaces;
        /* A pixel that this part of a long list does not change must not match its numbers. Within
         * one part, each pixel of a span is written by the time it is read. */
        if (end - band_start > kBandFaces) memset(&shown, 0, sizeof(shown));
        for (unsigned i = 0; i < count; ++i) {
            const Face *face = &render->faces[render->band_faces[begin + i]];
            const int bottom = face->bottom < y1 - 1 ? face->bottom : y1 - 1;
            for (int y = face->top > y0 ? face->top : y0; y <= bottom; ++y) {
                int x0, x1;
                if (!FaceSpan(face, y, &x0, &x1)) continue;
                float *depth_row = render->depth + (size_t)y * render->width;
                uint16_t *row = shown.face[y - y0];
                const double step = face->depth[0];
                double depth = face->depth[0] * x0 + face->depth[1] * y + face->depth[2];
                for (int x = x0; x <= x1; ++x, depth += step) {
                    if (depth < depth_row[x]) continue;
                    depth_row[x] = (float)depth;
                    row[x] = (uint16_t)(i + 1);
                }
            }
        }
        for (unsigned i = 0; i < count; ++i) {
            const Face *face = &render->faces[render->band_faces[begin + i]];
            const Surface surface = FaceSurface(render, face);
            const int bottom = face->bottom < y1 - 1 ? face->bottom : y1 - 1;
            for (int y = face->top > y0 ? face->top : y0; y <= bottom; ++y) {
                int x0, x1;
                if (FaceSpan(face, y, &x0, &x1))
                    ShadeSpan(render, &surface, shown.face[y - y0], (uint16_t)(i + 1), y, x0, x1);
            }
        }
    }
}

static bool SceneryLayout(const Ppu *ppu)
{
    /* The same course scenery signature as the native wide margins. */
    return ppu->bgXsc[2] == 0x3c && PPU_bgTileAdr(ppu, 2) == 0x4000 && !PPU_bigTiles(ppu, 2);
}

static void ClearDepthRows(const Render *render, int y0, int y1)
{
    for (int y = y0; y < y1; ++y) {
        float *depth = render->depth + (size_t)y * render->width;
        for (int x = 0; x < render->width; ++x) depth[x] = -FLT_MAX;
    }
}

/* Fill backdrop and clean scenery only where terrain did not write depth,
 * avoiding full-screen overdraw of scenery pixels hidden beneath the course. */
static void BackgroundRows(const Render *render, int row0, int row1)
{
    const int scale = render->scale, native_width = render->width / scale;
    const int extra = (native_width - 256) / 2;
    const KdcScenery *scenery = render->scenery;
    const uint16_t scroll = render->ppu->hScroll[2];
    const uint32_t backdrop = render->backdrop;
    if (!scenery) {
        for (int y = row0 * scale; y < row1 * scale; ++y) {
            uint32_t *line = (uint32_t *)(render->pixels + (size_t)y * render->pitch);
            const float *depth = render->depth + (size_t)y * render->width;
            for (int x = 0; x < render->width; ++x)
                if (depth[x] == -FLT_MAX) line[x] = backdrop;
        }
        return;
    }
    struct BgRun { int x_base, px_count; uint16_t col; uint8_t first, run, flip; } runs[128];
    unsigned run_count = 0;
    for (int x = 0; x < native_width && run_count < 128;) {
        const int screen_x = x - extra;
        const int first = (screen_x + (scroll & 7)) & 7;
        int run = 8 - first;
        if (run > native_width - x) run = native_width - x;
        bool flip;
        const unsigned column = KdcReflectedColumn(screen_x, scroll, &flip) & 31;
        runs[run_count++] = (struct BgRun){
            .x_base = x * scale, .px_count = run * scale,
            .col = (uint16_t)column, .first = (uint8_t)first,
            .run = (uint8_t)run, .flip = (uint8_t)flip,
        };
        x += run;
    }
    const bool enlarged = scenery->hd && scale > 1;
    const uint32_t *colors = scenery->colors;
    for (int row = row0; row < row1; ++row) {
        uint8_t *out_base = render->pixels + (size_t)row * scale * render->pitch;
        const unsigned v = (unsigned)(row + render->ppu->vScroll[2] + 1) & 255;
        if (enlarged && scale == kKdcTerrainScale) {
            for (int sy = 0; sy < kKdcTerrainScale; ++sy) {
                const float *depth_line = render->depth + (size_t)(row * kKdcTerrainScale + sy) * render->width;
                uint32_t *pixel_line = (uint32_t *)(out_base + (size_t)sy * render->pitch);
                const uint8_t *src_line = scenery->hd + (size_t)(v * 4 + (unsigned)sy) * 1024;
                for (unsigned ri = 0; ri < run_count; ++ri) {
                    const struct BgRun *r = &runs[ri];
                    const float *depth = depth_line + r->x_base;
                    uint32_t *line = pixel_line + r->x_base;
                    const uint8_t *source = src_line + r->col * 32;
                    const int px_count = r->px_count;
                    if (!r->flip) {
                        const uint8_t *s = source + r->first * 4;
                        for (int i = 0; i < px_count; ++i) {
                            if (depth[i] != -FLT_MAX) continue;
                            const unsigned idx = s[i];
                            line[i] = idx ? colors[idx] : backdrop;
                        }
                    } else {
                        const uint8_t *s = source + (31 - r->first * 4);
                        for (int i = 0; i < px_count; ++i) {
                            if (depth[i] != -FLT_MAX) continue;
                            const unsigned idx = s[-i];
                            line[i] = idx ? colors[idx] : backdrop;
                        }
                    }
                }
            }
            continue;
        }
        for (unsigned ri = 0; ri < run_count; ++ri) {
            const struct BgRun *r = &runs[ri];
            for (int sy = 0; sy < scale; ++sy) {
                const float *depth = render->depth + (size_t)(row * scale + sy) * render->width + r->x_base;
                uint32_t *line = (uint32_t *)(out_base + (size_t)sy * render->pitch) + r->x_base;
                if (enlarged) {
                    const uint8_t *source = scenery->hd +
                        (size_t)(v * 4 + (unsigned)((2 * sy + 1) * 4 / (2 * scale))) * 1024 + r->col * 32;
                    for (int i = 0; i < r->px_count; ++i) {
                        if (depth[i] != -FLT_MAX) continue;
                        const int tx = (r->first + i / scale) * 4 + (2 * (i % scale) + 1) * 4 / (2 * scale);
                        const unsigned index = source[r->flip ? 31 - tx : tx];
                        line[i] = index ? colors[index] : backdrop;
                    }
                } else {
                    const uint8_t *source = scenery->native + (size_t)v * 256 + r->col * 8;
                    for (int i = 0; i < r->run; ++i) {
                        bool any_empty = false;
                        for (int sx = 0; sx < scale; ++sx)
                            if (depth[i * scale + sx] == -FLT_MAX) { any_empty = true; break; }
                        if (!any_empty) continue;
                        const unsigned index = source[r->flip ? 7 - (r->first + i) : r->first + i];
                        const uint32_t color = index ? colors[index] : backdrop;
                        for (int sx = 0; sx < scale; ++sx)
                            if (depth[i * scale + sx] == -FLT_MAX) line[i * scale + sx] = color;
                    }
                }
            }
        }
    }
}

/* The HUD panel the game composites into BG3 over the clean scenery, for
 * native rows [row0,row1). It stays at native resolution. */
static void HudRows(const Render *render, int row0, int row1)
{
    if (render->finale || KdcHudHidden() || !render->scenery || KdcHudActive(render->ppu)) return;
    const int scale = render->scale, native_width = render->width / scale;
    const int extra = (native_width - 256) / 2;
    const uint16_t scroll = render->ppu->hScroll[2];
    for (int row = row0; row < row1; ++row) {
        const unsigned v = (unsigned)(row + render->ppu->vScroll[2] + 1) & 255;
        for (int screen_x = 0; screen_x < 256; ++screen_x) {
            const unsigned u = (unsigned)(screen_x + scroll) & 255;
            const unsigned index = (v / 8) * 32 + u / 8;
            const unsigned tile = render->vram[0x3c00 + index];
            if (tile == KdcReadWord(g_ram, KDC_SCENERY_TILES + 2 * index)) {
                screen_x += 7 - (int)(u & 7); /* the rest of this clean tile */
                continue;
            }
            const unsigned pixel = TilePixel(render->vram, tile, 0x4000, u & 7, v & 7, 2);
            if (!pixel) continue;
            const uint32_t color = Color(render->ppu->cgram[((tile >> 10) & 7) * 4 + pixel]);
            for (int sy = 0; sy < scale; ++sy) {
                uint32_t *line = (uint32_t *)(render->pixels + (size_t)(row * scale + sy) * render->pitch) +
                                 (screen_x + extra) * scale;
                for (int sx = 0; sx < scale; ++sx) line[sx] = color;
            }
        }
    }
}

static void CopyField(const Render *render, int row, int x0, int x1)
{
    const int scale = render->scale, native_width = render->width / scale;
    const uint32_t *field = (const uint32_t *)(const void *)render->field + (size_t)row * native_width;
    for (int sy = 0; sy < scale; ++sy) {
        uint32_t *line = (uint32_t *)(render->pixels + (size_t)(row * scale + sy) * render->pitch);
        for (int x = x0; x <= x1; ++x)
            for (int sx = 0; sx < scale; ++sx) line[x * scale + sx] = field[x];
    }
}

static void FillHudSpan(const Render *render, int row, int x0, int x1, uint32_t color)
{
    const int scale = render->scale, native_width = render->width / scale;
    if (x0 < 0) x0 = 0;
    if (x1 >= native_width) x1 = native_width - 1;
    if (x0 > x1) return;
    for (int sy = 0; sy < scale; ++sy) {
        uint32_t *line = (uint32_t *)(render->pixels + (size_t)(row * scale + sy) * render->pitch);
        for (int x = x0 * scale; x < (x1 + 1) * scale; ++x)
            line[x] = color;
    }
}

static void HudWindowRows(const Render *render, int row0, int row1)
{
    if (render->finale || KdcHudHidden()) return;
    if (render->ppu->bgXsc[2] != 0x3c || PPU_bgTileAdr(render->ppu, 2) != 0x4000) return;
    const int scale = render->scale, native_width = render->width / scale;
    const int extra = (native_width - 256) / 2;
    const uint32_t backing = Color(render->ppu->fixedColor);
    if (KdcHudActive(render->ppu) && render->ppu->presentationWindows) {
        for (int row = row0; row < row1; ++row) {
            int16_t edges[8] = {0};
            uint8_t count = 0, bits = 0;
            if (!render->ppu->presentationWindows(render->ppu, 0, row + 1, edges, &count, &bits))
                continue;
            for (unsigned i = 0; i < count; ++i)
                if ((bits >> i) & 1u)
                    FillHudSpan(render, row, edges[i] + extra, edges[i + 1] - 1 + extra, backing);
        }
        return;
    }
    if (render->ppu->windowsel != 0x220000 || render->ppu->fixedColor != 0x7fff) return;
    const bool multi = KdcReadWord(g_ram, TWO_PLAYER) == 1;
    const unsigned top_v = multi ? (render->vram[0x3c00 + 21 * 32 + 4] == 0x34e7 ? 172u : 196u) : 180u;
    for (int row = row0; row < row1; ++row) {
        const unsigned v = (unsigned)(row + render->ppu->vScroll[2] + 1) & 255;
        if (multi && v >= 8 && v < 168) continue;
        int left, right;
        if (v < top_v || v >= 212u ||
            !KdcHudSpan(render->vram + 0x3c00, g_ram, v, (uint16_t)render->ppu->hScroll[2], &left, &right))
            continue;
        int win_l = (multi ? left + 4 : 56) + extra;
        int win_r = right - 4 + extra;
        FillHudSpan(render, row, win_l, win_r, backing);
    }
}

static struct Art *hud_art_table[8192];
static uint64_t hud_art_stamp[8192];
static uint64_t hud_art_gen;

static void WarmHudTile(const Render *render, uint16_t tile)
{
    const unsigned key = (((tile >> 10) & 7u) << 10) | (tile & 0x3ffu);
    if (hud_art_stamp[key] == hud_art_gen) return;
    hud_art_stamp[key] = hud_art_gen;
    hud_art_table[key] = HdArtTileFind(render, (0x4000u + (tile & 0x3ffu) * 8u) & 0x7fffu,
                                       false, ((tile >> 10) & 7u) * 4u, 2);
}

static void PrepareHudArt(const Render *render)
{
    if (!render->hd_hud || render->finale) return;
    if (!render->scenery && !KdcHudActive(render->ppu)) return;
    if (render->ppu->bgXsc[2] != 0x3c || PPU_bgTileAdr(render->ppu, 2) != 0x4000) return;
    ++hud_art_gen;
    for (unsigned i = 0; i < 1024; ++i) {
        const uint16_t tile = render->vram[0x3c00 + i];
        if (tile != KdcReadWord(g_ram, KDC_SCENERY_TILES + 2 * i)) WarmHudTile(render, tile);
    }
    /* Relocated HUD frame tiles that KdcHudSample may read directly. */
    static const uint8_t fixed_cells[][2] = {
        {3, 22}, {2, 22}, {29, 22}, {29, 26}, {2, 23}, {29, 23},
        {4, 21}, {27, 21}, {5, 26}, {26, 26}, {5, 21},
    };
    for (unsigned i = 0; i < sizeof(fixed_cells) / sizeof(fixed_cells[0]); ++i)
        WarmHudTile(render, render->vram[0x3c00 + fixed_cells[i][1] * 32 + fixed_cells[i][0]]);
    WarmHudTile(render, 0x34e7);
    WarmHudTile(render, 0x74e7);
}

static inline uint32_t FastUiBlend(uint32_t background, uint32_t ink)
{
    const unsigned a = ink >> 24;
    if (a == 255u) return ink;
    if (!a) return background;
    const unsigned inv = 255u - a;
    unsigned r = ((ink >> 16) & 255u) * a + ((background >> 16) & 255u) * inv + 128u;
    unsigned g = ((ink >> 8) & 255u) * a + ((background >> 8) & 255u) * inv + 128u;
    unsigned b = (ink & 255u) * a + (background & 255u) * inv + 128u;
    r = (r + (r >> 8)) >> 8;
    g = (g + (g >> 8)) >> 8;
    b = (b + (b >> 8)) >> 8;
    return 0xff000000u | (r << 16) | (g << 8) | b;
}

static void HudBg3HdRows(const Render *render, int row0, int row1)
{
    if (render->finale || KdcHudHidden()) return;
    if (!render->scenery && !KdcHudActive(render->ppu)) return;
    if (render->ppu->bgXsc[2] != 0x3c || PPU_bgTileAdr(render->ppu, 2) != 0x4000) return;
    const int scale = render->scale, native_width = render->width / scale;
    const int extra = (native_width - 256) / 2;
    const uint16_t scroll = render->ppu->hScroll[2];
    const bool edge_hud = KdcHudActive(render->ppu);
    const bool multi = KdcReadWord(g_ram, TWO_PLAYER) == 1;
    const int inset = extra > 96 ? extra - 96 : 0;
    const int hud_left = -extra + inset + 12;
    const int hud_right = 256 + extra - inset - 12 - 32;
    const int star_shift0 = hud_left - (multi ? 16 : 20);
    const int star_shift1 = hud_right - 208;
    for (int row = row0; row < row1; ++row) {
        const unsigned v = (unsigned)(row + render->ppu->vScroll[2] + 1) & 255;
        const int y_line = row + 1;
        /* In edge_hud mode, widescreen margins outside the card/star rows are
         * always clean scenery and never contain HUD tiles. */
        const bool in_cards = y_line >= kKdcHudCardY0 && y_line < kKdcHudCardY1;
        const bool in_stars = multi && y_line >= 8 && y_line < 168;
        const bool in_top_strip = multi && y_line >= kKdcHudMultiTopY0 && y_line < kKdcHudMultiTopY1;
        const bool margin_has_hud = edge_hud && (in_cards || in_stars);
        const int x_begin = (edge_hud && !margin_has_hud && extra > 0) ? extra : 0;
        const int x_end = (edge_hud && !margin_has_hud && extra > 0) ? extra + 256 : native_width;
        for (int x = x_begin; x < x_end; ++x) {
            const int screen_x = x - extra;
            uint16_t tile;
            int px, py;
            if (edge_hud) {
                /* On 2P star rows (outside cards/top-strip), only the four
                 * 16px star columns are relocated; every other pixel outside
                 * [0,256) is clean, and clean 8px tiles inside [0,256) skip. */
                bool relocated_x = in_cards ||
                    (in_top_strip && screen_x >= kKdcHudMultiTopX0 && screen_x < kKdcHudMultiTopX1) ||
                    (in_stars && ((screen_x >= 8 && screen_x < 24) ||
                                  (screen_x >= 232 && screen_x < 248) ||
                                  (screen_x >= 8 + star_shift0 && screen_x < 24 + star_shift0) ||
                                  (screen_x >= 232 + star_shift1 && screen_x < 248 + star_shift1)));
                if (in_cards && !in_top_strip) {
                    /* Outside [0,256), only the left/right card boxes can be non-clean. */
                    const bool in_card_x = multi
                        ? ((screen_x >= hud_left + 32 && screen_x < hud_left + 116) ||
                           (screen_x >= hud_right - 84 && screen_x < hud_right))
                        : ((screen_x >= hud_left - 4 && screen_x < hud_left + 116) ||
                           (screen_x >= hud_right - 84 && screen_x < hud_right + 36));
                    if (!in_card_x && (screen_x < 0 || screen_x >= 256)) continue;
                    if (!in_card_x && y_line >= (multi ? 168 : 176)) continue; /* suppressed original band */
                }
                if (!relocated_x) {
                    if (screen_x < 0 || screen_x >= 256) continue;
                    const unsigned index = (((unsigned)y_line >> 3) & 31u) * 32u + ((unsigned)screen_x >> 3);
                    tile = render->vram[0x3c00 + index];
                    if (tile == KdcReadWord(g_ram, KDC_SCENERY_TILES + 2 * index)) {
                        x += 7 - (screen_x & 7);
                        continue;
                    }
                    px = screen_x & 7;
                    py = y_line & 7;
                } else {
                    bool flip;
                    unsigned col_c = KdcReflectedColumn(screen_x, 0, &flip) & 31;
                    uint16_t clean = KdcReadWord(g_ram,
                        KDC_SCENERY_TILES + 2 * ((((row + 1) >> 3) & 31) * 32 + col_c)) ^
                                     (flip ? 0x4000 : 0);
                    tile = (screen_x >= 0 && screen_x < 256) ?
                        render->vram[0x3c00 + (((row + 1) >> 3) & 31) * 32 + (screen_x >> 3)] : clean;
                    px = screen_x & 7;
                    py = y_line & 7;
                    KdcHudSample(render->ppu, 2, screen_x, y_line, &tile, &px, &py, NULL);
                    if (tile == clean) continue;
                }
            } else {
                if (screen_x < 0 || screen_x >= 256) continue;
                const unsigned u = (unsigned)(screen_x + scroll) & 255;
                const unsigned index = (v / 8) * 32 + u / 8;
                tile = render->vram[0x3c00 + index];
                if (tile == KdcReadWord(g_ram, KDC_SCENERY_TILES + 2 * index)) {
                    x += 7 - (int)(u & 7);
                    continue;
                }
                px = (int)(u & 7);
                py = (int)(v & 7);
            }
            const unsigned key = (((tile >> 10) & 7u) << 10) | (tile & 0x3ffu);
            const struct Art *entry = hud_art_stamp[key] == hud_art_gen ? hud_art_table[key] : NULL;
            const uint32_t *art = entry ? entry->pixels : NULL;
            if (!art) {
                const unsigned pixel = TilePixel(render->vram, tile, 0x4000, px & 7, py & 7, 2);
                if (!pixel) continue;
                const uint32_t color = Color(render->ppu->cgram[((tile >> 10) & 7) * 4 + pixel]);
                for (int sy = 0; sy < scale; ++sy) {
                    uint32_t *line = (uint32_t *)(render->pixels + (size_t)(row * scale + sy) * render->pitch) +
                                     x * scale;
                    for (int sx = 0; sx < scale; ++sx) line[sx] = color;
                }
                continue;
            }
            const bool hflip = (tile & 0x4000) != 0;
            const bool vflip = (tile & 0x8000) != 0;
            const int col = hflip ? (7 - (px & 7)) : (px & 7);
            const int r = vflip ? (7 - (py & 7)) : (py & 7);
            if (scale == kKdcHdScale) {
                const int base_x = col * kKdcHdScale;
                const int base_y = r * kKdcHdScale;
                for (int sy = 0; sy < kKdcHdScale; ++sy) {
                    uint32_t *line = (uint32_t *)(render->pixels + (size_t)(row * kKdcHdScale + sy) * render->pitch) +
                                     x * kKdcHdScale;
                    const int ty = base_y + (vflip ? (kKdcHdScale - 1 - sy) : sy);
                    const uint32_t *art_row = art + ty * (8 * kKdcHdScale) + base_x;
                    if (!hflip) {
                        for (int sx = 0; sx < kKdcHdScale; ++sx)
                            line[sx] = FastUiBlend(line[sx], art_row[sx]);
                    } else {
                        for (int sx = 0; sx < kKdcHdScale; ++sx)
                            line[sx] = FastUiBlend(line[sx], art_row[kKdcHdScale - 1 - sx]);
                    }
                }
            } else {
                for (int sy = 0; sy < scale; ++sy) {
                    uint32_t *line = (uint32_t *)(render->pixels + (size_t)(row * scale + sy) * render->pitch) +
                                     x * scale;
                    const int sub_y = vflip ? (scale - 1 - sy) : sy;
                    const int ty = (r * scale + sub_y) * kKdcHdScale / scale;
                    for (int sx = 0; sx < scale; ++sx) {
                        const int sub_x = hflip ? (scale - 1 - sx) : sx;
                        const int tx = (col * scale + sub_x) * kKdcHdScale / scale;
                        line[sx] = FastUiBlend(line[sx], art[ty * (8 * kKdcHdScale) + tx]);
                    }
                }
            }
        }
    }
}

/* HUD pixels keep the native PPU's result, with its colour math and
 * portrait composition, for native rows [row0,row1). */
static void RestoreRows(const Render *render, int row0, int row1)
{
    if (render->finale || KdcHudHidden() || !render->field || render->ppu->bgXsc[2] != 0x3c ||
        PPU_bgTileAdr(render->ppu, 2) != 0x4000) return;
    const int native_width = render->width / render->scale;
    const int extra = (native_width - 256) / 2;
    if (KdcHudActive(render->ppu)) {
        for (int row = row0; row < row1; ++row)
            for (int x = 0; x < native_width; ++x)
                if (KdcHudOverlayPixel(render->ppu, x - extra, row + 1)) CopyField(render, row, x, x);
        return;
    }
    /* Preserve the complete occupied horizontal span on each HUD row,
     * including transparent interiors that use the native PPU's color
     * math and object portraits. */
    for (int row = row0; row < row1; ++row) {
        const unsigned v = (unsigned)(row + render->ppu->vScroll[2] + 1) & 255;
        /* Versus star counters occupy opposite edges above the status panel.
         * Holding B removes its portraits, disabling HUD relocation. Joining
         * both counters into one span then restores a strip of native course
         * between them. These rows have no panel backing: keep only live BG3
         * ink, including when the HUD option is off or the view is narrow. */
        if (KdcReadWord(g_ram, TWO_PLAYER) == 1 && v >= 8 && v < 168) {
            for (int x = 0; x < 256; ++x) {
                unsigned u = (x + render->ppu->hScroll[2]) & 255;
                unsigned index = (v / 8) * 32 + u / 8;
                unsigned tile = render->vram[0x3c00 + index];
                if (tile != KdcReadWord(g_ram, KDC_SCENERY_TILES + 2 * index) &&
                    TilePixel(render->vram, tile, 0x4000, u & 7, v & 7, 2))
                    CopyField(render, row, x + extra, x + extra);
            }
            continue;
        }
        int left, right;
        if (!KdcHudSpan(render->vram + 0x3c00, g_ram, v, (uint16_t)render->ppu->hScroll[2],
                        &left, &right)) continue;
        left += extra;
        right += extra;
        if (left < 0) left = 0;
        if (right >= native_width) right = native_width - 1;
        CopyField(render, row, left, right);
    }
}

static void CollectSprite(const KdcOrbitSprite *sprite, void *context)
{
    (void)context;
    if (sprite_count < sizeof(sprite_buffer) / sizeof(sprite_buffer[0]))
        sprite_buffer[sprite_count++] = *sprite;
}

static int SpriteSize(const Ppu *ppu, const KdcOrbitSprite *sprite)
{
    static const uint8_t sizes[8][2] = {
        {8,16}, {8,32}, {8,64}, {16,32}, {16,64}, {32,64}, {16,32}, {16,32}
    };
    return sizes[PPU_objSize(ppu)][sprite->large != 0];
}

/* Mode 1 OBJ priority against the course planes: priority 0/1 objects lie
 * behind every opaque BG1/BG2 pixel, priority 2 behind high-priority tiles
 * and priority 3 in front. The game uses this to mask artwork, such as the
 * cup's interior showing only through the hole in the floor tiles. */
static bool NativeMasked(const Render *render, unsigned priority, double x, double y)
{
    const KdcTerrain *terrain = render->terrain;
    if (priority >= 3 || x < 0 || y < 0 || !terrain) return false;
    const int px = (int)x - terrain->left, py = (int)y - terrain->top;
    if (px < 0 || py < 0 || px >= terrain->width || py >= terrain->height) return false;
    return terrain->mask[(size_t)py * terrain->width + px] &
           (priority < 2 ? kKdcTerrainOpaque : kKdcTerrainPriority);
}

/* Original OBJ color at an unflipped piece position; 0 when transparent or
 * masked. */
static uint32_t PieceColor(const Render *render, const Piece *piece,
                           double source_x, double source_y)
{
    const KdcOrbitSprite *sprite = piece->sprite;
    const int size = piece->size;
    if (!(source_x >= 0 && source_x < size && source_y >= 0 && source_y < size)) return 0;
    int sx = (int)source_x, sy = (int)source_y;
    unsigned attr = sprite->attributes;
    if (piece->masked && NativeMasked(render, (attr >> 12) & 3,
            piece->native[0] + sprite->offset_x + sx, piece->native[1] + sprite->offset_y + sy))
        return 0;
    if (attr & 0x4000) sx = size - 1 - sx;
    if (attr & 0x8000) sy = size - 1 - sy;
    const struct Art *entry = piece->art ? piece->art[(sy >> 3) * (size / 8) + (sx >> 3)] : NULL;
    const uint32_t *art = entry ? entry->pixels : NULL;
    unsigned pixel;
    if (art) {
        /* The enlarged character, at the continuous flipped position. */
        const unsigned tx = ((unsigned)(source_x * kKdcHdScale)) & (8 * kKdcHdScale - 1);
        const unsigned ty = ((unsigned)(source_y * kKdcHdScale)) & (8 * kKdcHdScale - 1);
        const unsigned fx = (attr & 0x4000) ? (8 * kKdcHdScale - 1 - tx) : tx;
        const unsigned fy = (attr & 0x8000) ? (8 * kKdcHdScale - 1 - ty) : ty;
        return art[fy * (8 * kKdcHdScale) + fx];
    } else {
        unsigned view_tile = size <= 16 ? sprite->view_tiles[(sy >> 3) * (size / 8) + (sx >> 3)] : 0;
        if (view_tile && view_tile + 32 <= g_snes->cart->romImageSize) {
            const uint8_t *data = g_snes->cart->rom + view_tile + (sy & 7) * 2;
            unsigned shift = 7 - (sx & 7);
            pixel = ((data[0] >> shift) & 1) | (((data[1] >> shift) & 1) << 1) |
                    (((data[16] >> shift) & 1) << 2) | (((data[17] >> shift) & 1) << 3);
        } else {
            unsigned tile = ((((attr & 255) >> 4) + (sy >> 3)) << 4) |
                            (((attr & 15) + (sx >> 3)) & 15);
            pixel = TilePixel(render->vram, tile, piece->base, sx & 7, sy & 7, 4);
        }
    }
    return pixel ? piece->colors[pixel] : 0;
}

/* Zoomed out, average the source texels under a pixel; it is drawn when at
 * least half of them are opaque. Otherwise this is a point sample. */
static uint32_t Filtered(const Render *render, const Piece *piece,
                         double x, double y, double step)
{
    const int samples = piece->samples;
    if (samples == 1) return PieceColor(render, piece, x, y);
    unsigned r = 0, g = 0, b = 0, opaque = 0;
    for (int j = 0; j < samples; ++j) {
        for (int i = 0; i < samples; ++i) {
            uint32_t c = PieceColor(render, piece,
                x + (i + 0.5 - samples * 0.5) * step, y + (j + 0.5 - samples * 0.5) * step);
            if (!c) continue;
            r += (c >> 16) & 255; g += (c >> 8) & 255; b += c & 255; ++opaque;
        }
    }
    if (opaque * 2 < (unsigned)(samples * samples)) return 0;
    return 0xff000000u | (r / opaque) << 16 | (g / opaque) << 8 | b / opaque;
}

/* Ground artwork (tee, shadows, guide ground marks) was drawn in the
 * original projection. Paint it onto the visible terrain exactly as the
 * native camera would have projected it there, like the terrain artwork
 * itself: it turns with the course and follows slopes instead of standing
 * as a billboard that terrain can cut through. Terrain depth is retained,
 * so later bodies stand in front, and nearer occluders hide the decal. */
static void DecalRows(const Render *render, const Piece *piece, int band0, int band1)
{
    const KdcOrbitSprite *sprite = piece->sprite;
    const double tolerance = 1.5; /* elevation steps from the anchor plane */
    const int y0 = piece->y0 > band0 ? piece->y0 : band0;
    const int y1 = piece->y1 < band1 ? piece->y1 : band1;
    const double (*m)[3] = piece->inverse;
    const double ox = piece->native[0] + sprite->offset_x;
    const double oy = piece->native[1] + sprite->offset_y;
    for (int y = y0; y < y1; ++y) {
        uint32_t *row = (uint32_t *)(render->pixels + (size_t)y * render->pitch);
        const float *depth_row = render->depth + (size_t)y * render->width;
        const double py = y + 0.5;
        const double x0_c = piece->x0 + 0.5;
        double plane_sx = piece->plane[0][0] + piece->plane[1][0] * x0_c + piece->plane[2][0] * py - ox;
        double plane_sy = piece->plane[0][1] + piece->plane[1][1] * x0_c + piece->plane[2][1] * py - oy;
        double inv_z  = m[0][2] + m[1][2] * x0_c + m[2][2] * py;
        double inv_sx = m[0][0] + m[1][0] * x0_c + m[2][0] * py - ox;
        double inv_sy = m[0][1] + m[1][1] * x0_c + m[2][1] * py - oy;
        for (int x = piece->x0; x < piece->x1; ++x,
             plane_sx += piece->plane[1][0], plane_sy += piece->plane[1][1],
             inv_z += m[1][2], inv_sx += m[1][0], inv_sy += m[1][1]) {
            const float depth = depth_row[x];
            double sx, sy;
            if (depth == -FLT_MAX) {
                /* Over the void (a ball leaving the course) keep the plane. */
                sx = plane_sx;
                sy = plane_sy;
            } else {
                const double z = inv_z + m[3][2] * depth;
                if (fabs(z - sprite->z) > tolerance) continue;
                sx = inv_sx + m[3][0] * depth;
                sy = inv_sy + m[3][1] * depth;
            }
            const uint32_t color = Filtered(render, piece, sx, sy, piece->step);
            if (color) row[x] = color;
        }
    }
}

/* An upright billboard (world), or a screen-anchored piece. */
static void BodyRows(const Render *render, const Piece *piece, bool world, int band0, int band1)
{
    const double inv_scale = 1.0 / piece->scale;
    const double step_f = inv_scale / piece->samples;
    const int y0 = piece->y0 > band0 ? piece->y0 : band0;
    const int y1 = piece->y1 < band1 ? piece->y1 : band1;
    for (int y = y0; y < y1; ++y) {
        uint32_t *row = (uint32_t *)(render->pixels + (size_t)y * render->pitch);
        float *depth_row = render->depth + (size_t)y * render->width;
        /* Upright billboard above its anchor. Rows the original image
         * draws below the anchor (hole, shadows, feet) lie in front of
         * it on the ground plane instead of being buried beneath it. */
        const double below = (y + 0.5 - piece->point.y) * inv_scale;
        const double depth = piece->point.depth + (below >= 0 ? piece->down * below : -piece->up * below) + 0.25 + 4.0;
        const double sy_src = (y + 0.5 - piece->top) * inv_scale;
        double sx_src = (piece->x0 + 0.5 - piece->left) * inv_scale;
        for (int x = piece->x0; x < piece->x1; ++x, sx_src += inv_scale) {
            const uint32_t color = Filtered(render, piece, sx_src, sy_src, step_f);
            if (!color) continue;
            /* Compare at buffer precision: equal depths keep OBJ order. */
            if (world && (float)depth < depth_row[x]) continue;
            row[x] = world ? color : FastUiBlend(row[x], color);
            if (world) depth_row[x] = (float)depth;
        }
    }
}

static inline uint32_t SilhouetteColor(uint32_t color)
{
    const unsigned r = (((color >> 16) & 255) + 255) >> 1;
    const unsigned g = (((color >> 8) & 255) + 255) >> 1;
    const unsigned b = ((color & 255) + 255) >> 1;
    return 0xff000000u | r << 16 | g << 8 | b;
}

/* After terrain and all bodies have resolved depth, redraw only the hidden
 * half of verified player pieces. The checker cue keeps Kirby locatable
 * without pretending that the occluder is transparent. */
static void SilhouetteRows(const Render *render, const Piece *piece, int band0, int band1)
{
    const double inv_scale = 1.0 / piece->scale;
    const double step_f = inv_scale / piece->samples;
    const int y0 = piece->y0 > band0 ? piece->y0 : band0;
    const int y1 = piece->y1 < band1 ? piece->y1 : band1;
    for (int y = y0; y < y1; ++y) {
        uint32_t *row = (uint32_t *)(render->pixels + (size_t)y * render->pitch);
        const float *depth_row = render->depth + (size_t)y * render->width;
        const double below = (y + 0.5 - piece->point.y) * inv_scale;
        const double depth = piece->point.depth + (below >= 0 ? piece->down * below : -piece->up * below) + 0.25 + 4.0;
        const double sy_src = (y + 0.5 - piece->top) * inv_scale;
        double sx_src = (piece->x0 + 0.5 - piece->left) * inv_scale;
        for (int x = piece->x0; x < piece->x1; ++x, sx_src += inv_scale) {
            if (!((x + y) & 1) || !((float)depth < depth_row[x])) continue;
            const uint32_t color = Filtered(render, piece, sx_src, sy_src, step_f);
            if (color) row[x] = SilhouetteColor(color);
        }
    }
}

/* Whether the original screen-space priority mask still applies to a piece.
 * The game also lowers a body's OBJ priority when terrain hides it from the
 * original camera: $82:F4FD gives the ball class 1 or 2 behind a wall and off
 * the course. That mask belongs to the original viewpoint, so once the view
 * has turned the depth buffer decides instead. Decals, priority-0 artwork and
 * anything below the floor (a ball sinking into the cup) keep the mask: it is
 * part of the artwork there. */
static bool KeepsNativeMask(const Render *render, const KdcOrbitSprite *sprite, bool player)
{
    const unsigned priority = (sprite->attributes >> 12) & 3;
    if (sprite->ground || priority == 0 || (priority == 1 && !player) ||
        (fabs(remainder(render->camera.yaw, 6.283185307179586)) < 1e-6 && render->camera.tilt == 0 &&
         render->camera.fov == 0)) return true;
    double floor_height;
    return KdcCourseGeometrySample(&render->geometry, sprite->x, sprite->y, &floor_height) &&
           sprite->z < floor_height - 0.125;
}

static Piece piece_buffer[sizeof(sprite_buffer) / sizeof(sprite_buffer[0])];
static struct Art *art_cells[16384];

/* Resolve the camera-dependent placement and artwork of every piece once,
 * in drawing order: decals, upright bodies, then screen pieces. */
static void PreparePieces(Render *render)
{
    unsigned count = 0, cells_used = 0;
    const bool enlarge = render->hd && render->scale > 1;
    const KdcCameraLean lean = KdcCameraLeanOf(&render->camera);
    KdcCourseCamera parallel = render->camera;
    parallel.fov = 0;
    const double k_depth = KdcCameraPerspective(&render->camera, render->height);
    for (unsigned i = 0; i < 128; ++i) render->obj_colors[i] = Color(render->colors[128 + i]);
    for (unsigned pass = 0; pass < 3; ++pass) {
        const Piece *first = &piece_buffer[count];
        for (unsigned i = sprite_count; i > 0; --i) {
            const KdcOrbitSprite *sprite = &sprite_buffer[i - 1];
            const unsigned kind = !sprite->world || sprite->ahead ? 2 : sprite->ground ? 0 : 1;
            if (kind != pass) continue;
            Piece *piece = &piece_buffer[count];
            *piece = (Piece){.sprite = sprite, .size = SpriteSize(render->ppu, sprite),
                .samples = 1, .step = 1, .near_scale = 1,
                .down = lean.up / lean.down, .up = fmin(4, lean.down / lean.up),
                .silhouette = PlayerOcclusionPiece(sprite)};
            const int size = piece->size;
            const unsigned attr = sprite->attributes;
            piece->base = attr & 0x100 ? PPU_objTileAdr2(render->ppu) : PPU_objTileAdr1(render->ppu);
            piece->colors = render->obj_colors + 16 * ((attr >> 9) & 7);
            if (sprite->world) {
                KdcCourseGeometryProject(&render->geometry, sprite->x, sprite->y, sprite->z,
                                         &piece->native[0], &piece->native[1]);
                piece->masked = KeepsNativeMask(render, sprite, piece->silhouette);
                piece->near_scale = 1 - k_depth * KdcCameraProject(&render->camera, sprite->x, sprite->y,
                    sprite->z, render->width, render->height).depth;
                if (piece->near_scale < KDC_CAMERA_NEAR) continue;
            }
            if (kind == 0) {
                /* Screen bounds of the piece on the anchor plane, widened for slopes. */
                double left = DBL_MAX, right = -DBL_MAX, top = DBL_MAX, bottom = -DBL_MAX;
                for (unsigned corner = 0; corner < 4; ++corner) {
                    double dx = sprite->offset_x + (corner & 1 ? size : 0);
                    double dy = sprite->offset_y + (corner & 2 ? size : 0);
                    KdcCameraPoint p = KdcCameraProject(&render->camera,
                        sprite->x + (dx / 32 + dy / 16) / 2, sprite->y + (dx / 32 - dy / 16) / 2,
                        sprite->z, render->width, render->height);
                    left = fmin(left, p.x); right = fmax(right, p.x);
                    top = fmin(top, p.y); bottom = fmax(bottom, p.y);
                }
                const double tolerance = 1.5;
                double margin = 16 * tolerance * lean.up * render->camera.zoom / piece->near_scale + 1;
                piece->x0 = (int)fmax(0, floor(left - 1));
                piece->x1 = (int)fmin(render->width, ceil(right + 1));
                piece->y0 = (int)fmax(0, floor(top - margin));
                piece->y1 = (int)fmin(render->height, ceil(bottom + margin));
                /* Source pixels spanned by one output pixel on a horizontal plane. Both
                 * projections are affine, so this is the same at every pixel and height. */
                piece->samples = Samples(render->camera.zoom / piece->near_scale);
                bool valid = true;
                if (piece->samples > 1) {
                    double p[3][2], unused;
                    for (unsigned k = 0; k < 3 && valid; ++k) {
                        double wx, wy;
                        valid = KdcCameraUnprojectPlane(&parallel, 0.5 + (k == 1), 0.5 + (k == 2),
                                sprite->z, render->width, render->height, &wx, &wy, &unused);
                        if (valid) KdcCourseGeometryProject(&render->geometry, wx, wy, sprite->z,
                                                            &p[k][0], &p[k][1]);
                    }
                    if (valid) piece->step = fmax(hypot(p[1][0] - p[0][0], p[1][1] - p[0][1]),
                                                  hypot(p[2][0] - p[0][0], p[2][1] - p[0][1])) *
                                                  piece->near_scale / piece->samples;
                }
                /* Inverse orthographic projection is affine in screen X/Y and depth.
                 * Precompute it once instead of repeating trigonometry at every pixel. */
                for (unsigned k = 0; k < 4 && valid; ++k) {
                    double wx, wy, wz;
                    valid = KdcCameraUnproject(&parallel, k == 1, k == 2, k == 3,
                            render->width, render->height, &wx, &wy, &wz);
                    if (!valid) break;
                    KdcCourseGeometryProject(&render->geometry, wx, wy, wz,
                                             &piece->inverse[k][0], &piece->inverse[k][1]);
                    piece->inverse[k][2] = wz;
                }
                for (unsigned k = 0; k < 3 && valid; ++k) {
                    double wx, wy, unused;
                    valid = KdcCameraUnprojectPlane(&parallel, k == 1, k == 2, sprite->z,
                            render->width, render->height, &wx, &wy, &unused);
                    if (valid) KdcCourseGeometryProject(&render->geometry, wx, wy, sprite->z,
                                                        &piece->plane[k][0], &piece->plane[k][1]);
                }
                if (!valid) continue;
                for (unsigned k = 1; k < 4; ++k)
                    for (unsigned j = 0; j < 3; ++j) piece->inverse[k][j] -= piece->inverse[0][j];
                for (unsigned k = 1; k < 3; ++k)
                    for (unsigned j = 0; j < 2; ++j) piece->plane[k][j] -= piece->plane[0][j];
            } else {
                const bool world = sprite->world;
                double scale = world ? render->camera.zoom / piece->near_scale : render->scale;
                double z = sprite->z, surface;
                /* Guest heights are fixed point; the mesh is continuous. Treat an
                 * anchor within a quarter step below the surface as resting on it. */
                if (world && KdcCourseGeometrySample(&render->geometry, sprite->x, sprite->y, &surface) &&
                    surface > z && surface - z <= 0.25) z = surface;
                piece->point = world ? KdcCameraProject(&render->camera,
                    sprite->x, sprite->y, z, render->width, render->height) :
                    (KdcCameraPoint){((int)(render->width / render->scale) - 256) / 2.0 * render->scale,
                                     0, 0};
                double left = piece->point.x + sprite->offset_x * scale;
                if (!world) left += (double)render->scale * KdcHudPortraitShift(render->ppu,
                    sprite->offset_x, sprite->offset_y, sprite->attributes);
                double top = piece->point.y + sprite->offset_y * scale;
                piece->samples = world ? Samples(scale) : 1;
                piece->left = left; piece->top = top; piece->scale = scale;
                piece->x0 = (int)fmax(0, floor(left));
                piece->x1 = (int)fmin(render->width, ceil(left + size * scale));
                piece->y0 = (int)fmax(0, floor(top));
                piece->y1 = (int)fmin(render->height, ceil(top + size * scale));
            }
            if (piece->x0 >= piece->x1 || piece->y0 >= piece->y1) continue;
            const unsigned cells = (unsigned)((size / 8) * (size / 8));
            if (enlarge && (sprite->world || KdcHdPackAvailable()) &&
                cells_used + cells <= sizeof(art_cells) / sizeof(art_cells[0])) {
                /* Cells are indexed in the character's own (flipped) space. */
                for (unsigned cell = 0; cell < cells; ++cell) {
                    const unsigned cx = cell % (unsigned)(size / 8), cy = cell / (unsigned)(size / 8);
                    const unsigned tile = ((((attr & 255) >> 4) + cy) << 4) | (((attr & 15) + cx) & 15);
                    const unsigned view_tile = size <= 16 ? sprite->view_tiles[cell] : 0;
                    const bool from_rom = view_tile && view_tile + 32 <= g_snes->cart->romImageSize;
                    art_cells[cells_used + cell] = HdArtTileFind(render,
                        from_rom ? view_tile : (piece->base + tile * 16) & 0x7fff, from_rom,
                        0x80 + 16 * ((attr >> 9) & 7), 4);
                }
                piece->art = &art_cells[cells_used];
                cells_used += cells;
            }
            ++count;
        }
        const unsigned added = (unsigned)(&piece_buffer[count] - first);
        if (pass == 0) { render->decals = first; render->decal_count = added; }
        else if (pass == 1) { render->bodies = first; render->body_count = added; }
        else { render->screen = first; render->screen_count = added; }
    }
}

static void GlideStep(unsigned player)
{
    const double at[2] = {BallCoordinate(player, 0), BallCoordinate(player, 1)};
    if (!focus_ready || !g_snes->ppu || PPU_forcedBlank(g_snes->ppu) || PPU_brightness(g_snes->ppu) != 15) {
        glide.known = glide.start = false;     /* unseen: simply be there */
        glide.frame = 0;
    } else {
        if (glide.frame && ++glide.frame > glide.wait + GLIDE_FRAMES) glide.frame = 0;
        if (glide.known && hypot(at[0] - glide.ball[0], at[1] - glide.ball[1]) > 2) glide.start = true;
    }
    glide.ball[0] = at[0]; glide.ball[1] = at[1];
}

static void GlideApply(KdcCourseCamera *view)
{
    if (glide.start && glide.known) {
        glide.start = false;
        memcpy(glide.from, glide.shown, sizeof(glide.from));
        glide.frame = 1;
        glide.wait = KdcReadWord(g_ram, WARPING) ? GLIDE_WARP_WAIT : 0;
    }
    /* Pivot and look-ahead apart: in perspective only their sum is not the same view. */
    double *const parts[4] = {&view->target_x, &view->target_y, &view->lead_x, &view->lead_y};
    double t = glide.frame ? ((double)glide.frame - glide.wait) / GLIDE_FRAMES : 1;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    t = t * t * t * (t * (t * 6 - 15) + 10);
    for (unsigned i = 0; i < 4; ++i) {
        if (t < 1) *parts[i] = glide.from[i] + (*parts[i] - glide.from[i]) * t;
        glide.shown[i] = *parts[i];
    }
    glide.known = true;
}

/* When the last foe becomes the cup, the game scrolls there and back while the ball waits
 * ($82:8B5C to $82:8C4E). That is a way across the course, not a look ahead of the ball, so it
 * must not shrink as the camera turns, leans or comes closer. 0 at the ball, 1 at the cup. */
static void CupVisitStep(void)
{
    enum { VISIT_FRAMES = 24 };
    double goal = 0;
    if (KdcReadWord(g_ram, SCENE_HOLD_C)) {
        KdcCourseGeometry geometry;
        if (!g_snes->cart || !KdcCourseGeometryPlayed(&geometry, g_ram, sizeof(g_ram),
                g_snes->cart->rom, g_snes->cart->romImageSize)) return;
        double cup[3];
        CupPlace(cup);
        /* In the game's own pixels: where its camera set out, is now, and arrives. CAMERA_Y runs
         * opposite to the scroll; $81:BA8A puts the goal in the middle. */
        const double from_x = (int16_t)KdcReadWord(g_ram, SAVED_CENTER_X);
        const double from_y = (int16_t)KdcReadWord(g_ram, SAVED_CENTER_Y);
        const double to_x = geometry.origin_x + 32 * (cup[0] + cup[1]) - 128;
        const double to_y = (int16_t)KdcReadWord(g_ram, COURSE_PIXEL_HEIGHT) -
            (geometry.origin_y + 16 * (cup[0] - cup[1] - cup[2]) - 112);
        const double way = hypot(to_x - from_x, to_y - from_y);
        const double left = hypot(to_x - (int16_t)KdcReadWord(g_ram, CAMERA_X),
                                  to_y - (int16_t)KdcReadWord(g_ram, CAMERA_Y));
        goal = way > 1 ? fmax(0, fmin(1, 1 - left / way)) : 1;
    }
    cup_visit += fmax(-1.0 / VISIT_FRAMES, fmin(1.0 / VISIT_FRAMES, goal - cup_visit));
}

/* A star carries the player off from the cup, $84:A8CA. */
static bool StarLeaves(void)
{
    enum { TASK_RIDE_AWAY = 0x80, SCENE_CUP = 0, SCENE_LAST_HOLE = 2 };
    const unsigned scene = KdcReadWord(g_ram, CUP_SCENE_KIND);
    if (scene != SCENE_CUP && scene != SCENE_LAST_HOLE) return false;
    for (unsigned slot = 0; slot < 128; slot += 2)
        if (KdcReadWord(g_ram, TASK_TYPE + slot) == TASK_RIDE_AWAY) return true;
    return false;
}

static KdcCourseCamera ViewCamera(Render *render)
{
    int width = render->width, height = render->height;
    KdcCourseCamera view = camera;
    double cx = KdcCourseScroll(render->ppu->hScroll[0], KdcReadWord(g_ram, SCREEN_LEFT)) + 128;
    /* Visible SNES scanlines begin at one, while the output rows begin at
     * zero. Preserve that phase for terrain and billboard origins. */
    double cy = KdcCourseScroll(render->ppu->vScroll[0], KdcReadWord(g_ram, SCREEN_TOP)) + 113;
    /* The game follows that star by scrolling up. That is height here, not a way across the
     * ground, which would lead beyond the course and under it; and the star outruns the view. */
    static bool leaving;
    static double left_x, left_y;
    double lift = 0;
    static unsigned left_map;
    /* The view stays up there after the star has gone, until the game's own comes back. */
    if (leaving && (KdcReadWord(g_ram, MAP_ID) != left_map || cy >= left_y - 1)) leaving = StarLeaves();
    if (leaving || StarLeaves()) {
        if (!leaving) { leaving = true; left_x = cx; left_y = cy; left_map = KdcReadWord(g_ram, MAP_ID); }
        const double most = 7;
        lift = most * (1 - exp(-fmax(0, left_y - cy) / 16 / most));
        cx = left_x;
        cy = left_y;
    }
    double horizontal = (cx - render->geometry.origin_x) / 32;
    double vertical = (cy - render->geometry.origin_y) / 16;
    /* The native view center, on the plane beneath the player, or on the way to the cup's. */
    double plane = focus_height;
    if (cup_visit > 0) {
        double cup[3];
        CupPlace(cup);
        plane += (cup[2] - focus_height) * cup_visit;
    }
    double center_x = (horizontal + vertical + plane) / 2;
    double center_y = (horizontal - vertical - plane) / 2;
    /* $81:A6E7 uses $6AAE to mark manual course view. It stays set
     * during the return to the saved follow target ($6AAA/$6AAC), until
     * $81:A760 finishes recentering. Separate this displacement from the
     * automatic look-ahead: fading the entire native offset with yaw made
     * the original Y + D-pad pan stop working after a quarter turn.
     * $81:BA8A follows (target_x - 128, target_y + 112) in $38AC/$38AE;
     * the latter's vertical axis is opposite to PPU scroll. Include the
     * live raster phase, since WRAM can already describe the next frame. */
    bool panning = KdcReadWord(g_ram, LOOKING) != 0;
    double pan_x = 0, pan_y = 0;
    if (panning) {
        double dx = cx - (int16_t)KdcReadWord(g_ram, FIRST_MARKER_SCREEN_X);
        double dy = cy - 113 - (int16_t)KdcReadWord(g_ram, SCREEN_TOP) +
            (int16_t)KdcReadWord(g_ram, FIRST_MARKER_SCREEN_Y) + 112 -
            (int16_t)KdcReadWord(g_ram, CAMERA_Y);
        pan_x = dx / 64 + dy / 32;
        pan_y = dx / 64 - dy / 32;
        center_x -= pan_x;
        center_y -= pan_y;
    }
    /* Pivot on the player's ground point. The original look-ahead from it
     * to the view center is not magnified when zooming in, so the player
     * stays in view; zoomed out it shrinks with the course, which stays
     * centered. It fades out as the camera turns from the original angle,
     * where its screen-space intent no longer applies: from a quarter turn
     * onwards the player is centered. At 1x and the original angle this is
     * exactly the native framing. A camera that leans loses it likewise. */
    double ball_x = BallCoordinate(focus_player, 0);
    double ball_y = BallCoordinate(focus_player, 1);
    if (field_of_view > 0 && gpu_presents) view.fov = field_of_view;
    if (shot_near > 0) {
        /* Closer, and a little lower where that shows the ball. */
        const double near = shot_near * shot_near * (3 - 2 * shot_near);
        view.zoom = ShotZoom(near);
        KdcCameraSetPitch(&view, KdcCameraPitch(&view) + (shot_pitch - KdcCameraPitch(&view)) * near);
    }
    double lead = fmax(0, cos(view.yaw)) * fmin(1, view.zoom) * fmax(0, 1 - fabs(view.tilt) / 0.6) *
        (1 - centering * centering * (3 - 2 * centering));
    /* On the visit to the cup the pivot leaves the ball for the middle of the game's view, which
     * is the cup in the end. Unturned, the sum of both is the native framing throughout. */
    const double visit_x = (center_x - ball_x) * cup_visit, visit_y = (center_y - ball_y) * cup_visit;
    view.target_x = ball_x + pan_x + visit_x;
    view.target_y = ball_y + pan_y + visit_y;
    view.target_z = plane + lift;
    view.lead_x = (center_x - ball_x - visit_x) * lead;
    view.lead_y = (center_y - ball_y - visit_y) * lead;
    if (!panning) GlideApply(&view);
    /* The ground pivot keeps bounces from shaking the course, but zoomed
     * in a high ball would leave the frame. Shift the pivot height only as
     * far as needed to keep the ball and a 16-pixel sprite above it on
     * screen; raising it one step moves the view 16 pixels per zoom down. */
    KdcCameraPoint ball = KdcCameraProject(&view, ball_x, ball_y,
        BallHeight(focus_player), width, height);
    double top = 8 + 16 * view.zoom, bottom = height - 8.0;
    const double rise = 16 * KdcCameraScaleAt(&view, ball.depth, height) * fmax(0.25, KdcCameraLeanOf(&view).up);
    const double keep = panning ? 0 : 1 - cup_visit;
    if (ball.y < top)
        /* Never past the ball itself: in perspective a ball near the eye is any number of
         * pixels away. */
        view.target_z += keep * fmin((top - ball.y) / rise, fmax(0, BallHeight(focus_player) - focus_height));
    else if (ball.y > bottom)
        view.target_z -= keep * fmin((ball.y - bottom) / rise, fmax(0, focus_height - BallHeight(focus_player)));
    return view;
}

static bool NativeView(void)
{
    return camera.yaw == 0 && camera.zoom == 1 && camera.tilt == 0 && field_of_view == 0;
}

/* A fade darkens the view that is there: without this the other view would show for as long as
 * it lasts. At rest both are the same, and an entry leaves the time to the enlargement. */
static bool Lit(const Ppu *ppu)
{
    const int brightness = PPU_brightness(ppu);
    return brightness == 15 || (brightness > 0 && (entry_presented || !NativeView()));
}

double KdcOrbitDarkness(void)
{
    return KdcOrbitComposing() ? 1 - PPU_brightness(g_snes->ppu) / 15.0 : 0;
}

static bool Ready(void)
{
    return camera.active && focus_ready && g_snes && g_snes->ppu && g_snes->cart &&
        KdcHasCourseTerrain(g_snes->ppu, g_ram) && !PPU_forcedBlank(g_snes->ppu) &&
        Lit(g_snes->ppu) && PPU_mosaicSize(g_snes->ppu) <= 1;
}

bool KdcOrbitWatch(unsigned frame, int width, int height)
{
    woken |= !camera.active;
    if (!camera.active || !focus_ready) KdcOrbitInput(0, 0, false);
    camera.active = true;
    if (!Ready()) return false;
    if (high_refresh && (!current.valid || current.width != width || current.height != height))
        KdcOrbitCapture(frame, width, height);
    return true;
}

/* The fade can be too short to enlarge a large map on few workers, and a
 * loaded state has none. Until the enlargement is complete, leave the PPU's
 * HD picture up: with the camera at rest it is the same view. The host offers
 * a declined present to the GPU, HD and 1x draws in turn, so this only reads
 * state; KdcOrbitCapture advances the enlargement. */
static bool HoldingEntry(void)
{
    return high_refresh && !entry_presented && KdcHdEnabled() && KdcTerrainEnlarging() &&
        NativeView();
}

static bool CanCompose(int width, int height)
{
    return Ready() && !HoldingEntry() && width >= 1 && width <= kPpuBufWidth && height >= 1 && height <= 240;
}

void KdcOrbitPrewarm(int width, int height, bool cpu_depth)
{
    if (!KdcHdEnabled()) {
        ReleaseArt();
        if (depth_hd) ReleaseDepth();
        KdcSceneryClearPrewarm();
        return;
    }
    if (!orbit_controls || high_refresh || camera.active || !g_snes || !g_snes->ppu ||
        width < 1 || width > kPpuBufWidth || height < 1 || height > 240) return;
    const Ppu *ppu = g_snes->ppu;
    if (!KdcHasCourseTerrain(ppu, g_ram) || PPU_forcedBlank(ppu) || PPU_brightness(ppu) != 15) return;
    /* Build the native image first. Leave HD terrain enlargement to its
     * existing progressive updates, with the same first-draw palette. */
    if (!native_terrain_warmed) {
        native_terrain_warmed = KdcTerrainPrewarmNative(ppu, g_ram);
        return;
    }
    if (KdcIsCourse(ppu) && SceneryLayout(ppu)) KdcSceneryPrewarm(ppu, g_ram);
    if (cpu_depth && ReserveDepth(width, height, kKdcHdScale) && depth_touched < depth_capacity) {
        /* Spread the first writes to this scratch surface over idle frames. */
        size_t count = depth_capacity - depth_touched;
        if (count > 128 * 1024) count = 128 * 1024;
        memset(depth_buffer + depth_touched, 0, count * sizeof(*depth_buffer));
        depth_touched += count;
    }
}

bool KdcOrbitComposing(void)
{
    return composed && Ready();
}

bool KdcOrbitCanSkipNativeRaster(int width, int height)
{
    prepared_geometry_valid = false;
    if (!composed || composed_scale <= 1 || composed_width != width || composed_height != height)
        return false;
    if (!KdcHdEnabled() || !KdcHdPackAvailable() || !CanCompose(width, height))
        return false;
    if (high_refresh && (!current.valid || current.width != width || current.height != height ||
        KdcReadWord(g_ram, MAP_ID) != map_id || KdcReadWord(g_ram, TURN_PLAYER) != focus_player))
        return false;
    KdcCourseGeometry geometry;
    if (!KdcCourseGeometryPlayed(&geometry, g_ram, sizeof(g_ram),
                               g_snes->cart->rom, g_snes->cart->romImageSize))
        return false;
    /* A skipped frame must have all the scratch storage its CPU fallback
     * needs, including the mesh for this geometry. */
    if (!MeshMatches(&geometry) || mesh.band_capacity < mesh.count * kMaxBands ||
        !ReserveDepth(width, height, kKdcHdScale))
        return false;
    prepared_geometry = geometry;
    prepared_geometry_valid = true;
    return true;
}

void KdcOrbitNoteNativeRasterSkipped(bool skipped)
{
    native_raster_skipped = skipped;
}

static void ReportPresentation(void)
{
    static bool checked;
    static FILE *log;
    if (!checked) {
        checked = true;
        const char *path = getenv("KDC_PRESENTATION_LOG");
        if (path && *path) {
            log = fopen(path, "w");
            if (log) fputs("frame,continuous,pieces,world,identified,matched\n", log);
        }
    }
    if (!log) return;
    unsigned world = 0, identified = 0, matched = 0;
    for (unsigned i = 0; i < current.count; ++i) {
        world += current.sprites[i].world;
        identified += current.sprites[i].world && current.sprites[i].motion_id != 0;
        matched += continuous && previous_anchor[i] >= 0;
    }
    fprintf(log, "%u,%u,%u,%u,%u,%u\n", current.frame, continuous,
            current.count, world, identified, matched);
}

/* The game draws its guide only while the player aims; whatever it submits then, in view or
 * not, is in the sprite list. The ribbon takes the place of those sprites. */
static void TakeTrajectory(KdcTrajectory *out)
{
    out->count = 0;
    if (!ribbon && !director) return;
    unsigned kept = 0;
    bool aiming = false;
    for (unsigned i = 0; i < sprite_count; ++i)
        aiming |= sprite_buffer[i].motion_id >> 13 == GUIDE_MOTION >> 13;
    if (!director && !(prediction && prediction(out)) && (!aiming || !KdcTrajectoryFromGuide(g_ram, out))) {
        out->count = 0;
        return;
    }
    for (unsigned i = 0; i < sprite_count; ++i)
        if (sprite_buffer[i].motion_id >> 13 != GUIDE_MOTION >> 13)
            sprite_buffer[kept++] = sprite_buffer[i];
    sprite_count = kept;
}

bool KdcOrbitAimView(int width, int height, bool center, KdcCourseCamera *view, double ball[3])
{
    if (!g_snes || !g_snes->ppu || !g_snes->cart || width < 1 || height < 1 ||
        !KdcHasCourseTerrain(g_snes->ppu, g_ram)) return false;
    const unsigned player = KdcReadWord(g_ram, TURN_PLAYER);
    Render render = {.width = width, .height = height, .ppu = g_snes->ppu, .colors = KdcCosmeticsPalette(g_snes->ppu)};
    if (player > 2 || (player & 1) ||
        !KdcCourseGeometryPlayed(&render.geometry, g_ram, sizeof(g_ram), g_snes->cart->rom,
                               g_snes->cart->romImageSize)) return false;
    ball[0] = BallCoordinate(player, 0);
    ball[1] = BallCoordinate(player, 1);
    ball[2] = BallHeight(player);
    /* A camera that never moved is not kept up to date: the original view, about the ball. */
    const KdcCourseCamera moved = camera;
    const unsigned followed = focus_player;
    const double height_followed = focus_height;
    if (!camera.active) KdcCameraReset(&camera);
    if (!camera.active || !focus_ready || focus_player != player) {
        focus_player = player;
        focus_height = ball[2];
    }
    const double framing = centering;
    if (center) centering = 1;
    const Glide gliding = glide;
    glide.known = glide.start = false; /* where it will be, not how it gets there */
    glide.frame = 0;
    *view = ViewCamera(&render);
    glide = gliding;
    centering = framing;
    camera = moved;
    focus_player = followed;
    focus_height = height_followed;
    return true;
}

void KdcOrbitStepEffects(void)
{
    ++effect_frame;
    if (effects.props && Ready())
        /* Where the viewer stands: down the screen. */
        KdcPropsStep(g_snes->ppu, g_ram, g_snes->cart->rom, g_snes->cart->romImageSize, -0.7853981633974483 - camera.yaw);
    if ((!effects.particles && !effects.trail) || !Ready()) return;
    KdcCourseGeometry geometry;
    if (!KdcCourseGeometryPlayed(&geometry, g_ram, sizeof(g_ram), g_snes->cart->rom,
                               g_snes->cart->romImageSize)) return;
    if (effects.particles) KdcParticlesStep(&geometry);
    if (!effects.trail) return;
    static double last[2][3];
    for (unsigned seat = 0; seat < 2; ++seat) {
        const unsigned player = seat * 2;
        if (seat && KdcReadWord(g_ram, TWO_PLAYER) != 1) break;
        const double at[3] = {BallCoordinate(player, 0),
                              BallCoordinate(player, 1), BallHeight(player)};
        const double way = hypot(at[0] - last[seat][0], at[1] - last[seat][1]) + fabs(at[2] - last[seat][2]) * 0.4;
        const bool moving = KdcReadWord(g_ram, SHOT_STARTED) && way > 0.004;
        KdcTrailsStep(seat, at[0], at[1], at[2] + 0.45, KdcReadWord(g_ram, PLAYER_ABILITY + player),
                      moving, 0xff000000u | KdcCosmeticsAccent(seat));
        memcpy(last[seat], at, sizeof(at));
    }
}

void KdcOrbitCapture(unsigned frame, int width, int height)
{
    if (!high_refresh) return;
    previous = current;
    current.valid = continuous = false;
    /* Smooth presentation takes over from the PPU's HD picture as soon as a
     * hole has faded in. Enlarge the terrain from the first visible frame, one
     * step per captured frame, so the course does not drop to its native
     * texture at the hand-off. */
    if (!entry_presented && KdcHdEnabled() && g_snes && g_snes->ppu &&
        KdcHasCourseTerrain(g_snes->ppu, g_ram) && !PPU_forcedBlank(g_snes->ppu))
        KdcTerrainUpdate(g_snes->ppu, g_ram, true);
    if (!Ready() || width < 1 || width > kPpuBufWidth || height < 1 || height > 240) return;
    if (KdcReadWord(g_ram, MAP_ID) != map_id ||
        KdcReadWord(g_ram, TURN_PLAYER) != focus_player) return;
    Render render = {.width = width, .height = height, .ppu = g_snes->ppu, .colors = KdcCosmeticsPalette(g_snes->ppu)};
    if (prepared_geometry_valid) {
        render.geometry = prepared_geometry;
    } else if (!KdcCourseGeometryPlayed(&render.geometry, g_ram, sizeof(g_ram),
            g_snes->cart->rom, g_snes->cart->romImageSize)) {
        return;
    }
    current.camera = ViewCamera(&render);
    current.frame = frame;
    current.map = KdcReadWord(g_ram, MAP_ID);
    current.player = KdcReadWord(g_ram, TURN_PLAYER);
    current.width = width; current.height = height;
    sprite_count = 0;
    KdcVisitOrbitSprites(render.ppu, g_ram, CollectSprite, NULL);
    TakeTrajectory(&current.trajectory);
    current.count = sprite_count;
    memcpy(current.sprites, sprite_buffer, sprite_count * sizeof(*sprite_buffer));
    current.valid = true;
    continuous = previous.valid && frame == previous.frame + 1 &&
        current.map == previous.map && current.player == previous.player &&
        width == previous.width && height == previous.height &&
        fabs(current.camera.target_x - previous.camera.target_x) <= 4 &&
        fabs(current.camera.target_y - previous.camera.target_y) <= 4 &&
        fabs(current.camera.target_z - previous.camera.target_z) <= 32 &&
        fabs(current.camera.lead_x - previous.camera.lead_x) <= 2 &&
        fabs(current.camera.lead_y - previous.camera.lead_y) <= 2 &&
        fabs(remainder(current.camera.yaw - previous.camera.yaw, 6.283185307179586)) < 0.2 &&
        fabs(current.camera.tilt - previous.camera.tilt) < 0.2 &&
        (current.camera.fov > 0) == (previous.camera.fov > 0) &&
        fabs(current.camera.zoom - previous.camera.zoom) < 0.5;
    if (!continuous) { ReportPresentation(); return; }
    KdcOrbitMatchSprites(previous.sprites, previous.count, current.sprites, current.count,
                        previous_anchor, previous_piece);
    ReportPresentation();
}

static KdcTrajectory trajectory;
static KdcTrajectorySegment trajectory_segments[KDC_TRAJECTORY_SEGMENTS];

static double Blend(double a, double b, double alpha) { return a + (b - a) * alpha; }

static void BlendCameras(KdcCourseCamera *out, const KdcCourseCamera *a, const KdcCourseCamera *b,
                         double alpha)
{
    out->yaw = a->yaw + remainder(b->yaw - a->yaw, 6.283185307179586) * alpha;
    out->zoom = Blend(a->zoom, b->zoom, alpha);
    out->tilt = Blend(a->tilt, b->tilt, alpha);
    out->fov = Blend(a->fov, b->fov, alpha);
    out->target_x = Blend(a->target_x, b->target_x, alpha);
    out->target_y = Blend(a->target_y, b->target_y, alpha);
    out->target_z = Blend(a->target_z, b->target_z, alpha);
    out->lead_x = Blend(a->lead_x, b->lead_x, alpha);
    out->lead_y = Blend(a->lead_y, b->lead_y, alpha);
}

static void Interpolate(Render *render, double alpha)
{
    render->camera = current.camera;
    sprite_count = current.count;
    memcpy(sprite_buffer, current.sprites, sprite_count * sizeof(*sprite_buffer));
    KdcTrajectoryBlend(&previous.trajectory, &current.trajectory, continuous ? alpha : 1, &trajectory);
    if (!continuous || !isfinite(alpha) || alpha >= 1) return;
    alpha = fmax(0, alpha);
    BlendCameras(&render->camera, &previous.camera, &current.camera, alpha);
    for (unsigned i = 0; i < sprite_count; ++i) {
        KdcOrbitSprite *s = &sprite_buffer[i];
        if (previous_anchor[i] < 0) continue;
        const KdcOrbitSprite *p = &previous.sprites[previous_anchor[i]];
        s->x = Blend(p->x, s->x, alpha); s->y = Blend(p->y, s->y, alpha);
        s->z = Blend(p->z, s->z, alpha);
        if (previous_piece[i] < 0) {
            /* Actor motion remains smooth when its animation changes to a
             * different layout; the new artwork's local offsets stay exact. */
            s->offset_x += Blend(p->motion_x, s->motion_x, alpha) - s->motion_x;
            s->offset_y += Blend(p->motion_y, s->motion_y, alpha) - s->motion_y;
            continue;
        }
        p = &previous.sprites[previous_piece[i]];
        s->offset_x = Blend(p->offset_x, s->offset_x, alpha);
        s->offset_y = Blend(p->offset_y, s->offset_y, alpha);
    }
}

static void ReportDraw(double alpha)
{
    static bool checked;
    static FILE *log;
    if (!checked) {
        checked = true;
        const char *path = getenv("KDC_PRESENTATION_DRAW_LOG");
        if (path && *path) {
            log = fopen(path, "w");
            if (log) fputs("frame,alpha,interpolated_objects\n", log);
        }
    }
    if (!log) return;
    unsigned moved = 0;
    for (unsigned i = 0; i < sprite_count; ++i) {
        const KdcOrbitSprite *a = &current.sprites[i], *b = &sprite_buffer[i];
        moved += a->x != b->x || a->y != b->y || a->z != b->z ||
                 a->offset_x != b->offset_x || a->offset_y != b->offset_y;
    }
    fprintf(log, "%u,%.6f,%u\n", current.frame, alpha, moved);
}


static double Milliseconds(void);
/* For KDC_ORBIT_PROFILE: to build the ribbon, and to blend each band of it. */
static double ribbon_ms, ribbon_band_ms[kMaxBands];
static bool Profiling(void)
{
    static int enabled = -1;
    if (enabled < 0) {
        const char *value = getenv("KDC_ORBIT_PROFILE");
        enabled = value && *value && *value != '0';
    }
    return enabled;
}

static void DrawBand(void *context, unsigned index)
{
    const Render *render = context;
    const int native_height = render->height / render->scale;
    const int row0 = (int)index * kBandRows;
    const int row1 = row0 + kBandRows < native_height ? row0 + kBandRows : native_height;
    const int y0 = row0 * render->scale, y1 = row1 * render->scale;
    ClearDepthRows(render, y0, y1);
    TerrainRows(render, index, y0, y1);
    BackgroundRows(render, row0, row1);
    for (unsigned i = 0; i < render->decal_count; ++i) DecalRows(render, &render->decals[i], y0, y1);
    for (unsigned i = 0; i < render->body_count; ++i) BodyRows(render, &render->bodies[i], true, y0, y1);
    for (unsigned i = 0; i < render->body_count; ++i)
        if (render->bodies[i].silhouette) SilhouetteRows(render, &render->bodies[i], y0, y1);
    if (render->trajectory_count) {
        const double started = Profiling() ? Milliseconds() : 0;
        KdcTrajectoryRows(render->trajectory, render->trajectory_count, render->pixels, render->pitch,
                          render->depth, render->width, render->height, y0, y1);
        if (Profiling()) ribbon_band_ms[index] = Milliseconds() - started;
    }
    if (render->hd_hud) {
        HudWindowRows(render, row0, row1);
        for (unsigned i = 0; i < render->screen_count; ++i) BodyRows(render, &render->screen[i], false, y0, y1);
        HudBg3HdRows(render, row0, row1);
    } else {
        HudRows(render, row0, row1);
        for (unsigned i = 0; i < render->screen_count; ++i) BodyRows(render, &render->screen[i], false, y0, y1);
        RestoreRows(render, row0, row1);
    }
}

static double Milliseconds(void)
{
    struct timespec now;
#ifdef __ANDROID__
    clock_gettime(CLOCK_MONOTONIC, &now);
#else
    timespec_get(&now, TIME_UTC);
#endif
    return now.tv_sec * 1000.0 + now.tv_nsec / 1000000.0;
}

/* KDC_ORBIT_PROFILE=1 reports preparation, drawing and terrain work on the
 * first present, on slow presents, and as a summary every 300 presents. */
enum { kSlowPresent = 8 };
static int Ascending(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static void ReportProfile(double prepared, double drawn)
{
    static double prepare_total, draw_total, ribbons[300];
    static unsigned frames;
    static bool reported_entry;
    static KdcTerrainStats before, previous;
    if (!Profiling()) return;
    for (unsigned i = 0; i < kMaxBands; ++i) ribbon_ms += ribbon_band_ms[i] / KdcParallelThreads();
    memset(ribbon_band_ms, 0, sizeof(ribbon_band_ms));
    ribbons[frames] = ribbon_ms;
    KdcTerrainStats now;
    KdcTerrainGetStats(&now);
    if (!reported_entry || prepared + drawn > kSlowPresent)
        fprintf(stderr, "[orbit] %s present: prepare_ms=%.3f draw_ms=%.3f terrain_rebuilds=%llu "
                "composed_tiles=%llu scaled_tiles=%llu scenery_builds=%llu scenery_enlargements=%llu "
                "scenery_cache_hits=%llu scenery_prewarm_tiles=%llu\n", reported_entry ? "slow" : "first", prepared, drawn,
                (unsigned long long)(now.rebuilds - previous.rebuilds),
                (unsigned long long)(now.composed_tiles - previous.composed_tiles),
                (unsigned long long)(now.scaled_tiles - previous.scaled_tiles),
                (unsigned long long)(now.scenery_builds - previous.scenery_builds),
                (unsigned long long)(now.scenery_enlargements - previous.scenery_enlargements),
                (unsigned long long)(now.scenery_cache_hits - previous.scenery_cache_hits),
                (unsigned long long)(now.scenery_prewarm_tiles - previous.scenery_prewarm_tiles));
    reported_entry = true;
    previous = now;
    prepare_total += prepared;
    draw_total += drawn;
    if (++frames < 300) return;
    fprintf(stderr, "[orbit] frames=%u prepare_ms=%.3f draw_ms=%.3f threads=%u faces=%u "
            "terrain_rebuilds=%llu composed_tiles=%llu scaled_tiles=%llu scenery_enlargements=%llu "
            "scenery_cache_hits=%llu\n", frames,
            prepare_total / frames, draw_total / frames, KdcParallelThreads(), mesh.count,
            (unsigned long long)(now.rebuilds - before.rebuilds),
            (unsigned long long)(now.composed_tiles - before.composed_tiles),
            (unsigned long long)(now.scaled_tiles - before.scaled_tiles),
            (unsigned long long)(now.scenery_enlargements - before.scenery_enlargements),
            (unsigned long long)(now.scenery_cache_hits - before.scenery_cache_hits));
    qsort(ribbons, 300, sizeof(ribbons[0]), Ascending);
    fprintf(stderr, "[orbit] ribbon median_ms=%.3f max_ms=%.3f\n", ribbons[150], ribbons[299]);
    before = now;
    prepare_total = draw_total = 0;
    frames = 0;
}

/* With `mesh_out`, the course is left for the GPU to project. */
static bool PrepareRender(Render *render, uint8_t *dst, size_t pitch, const uint8_t *field,
                          int width, int height, double alpha, unsigned scale, bool build_bands,
                          KdcOrbitMesh *mesh_out)
{
    const bool have_prepared = prepared_geometry_valid;
    prepared_geometry_valid = false;
    if (!scale || (build_bands && scale > kKdcHdScale) || !CanCompose(width, height) ||
        (build_bands && !ReserveDepth(width, height, scale))) return false;
    *render = (Render){.pixels = dst, .pitch = pitch, .width = width, .height = height,
                       .depth = depth_buffer, .ppu = g_snes->ppu, .colors = KdcCosmeticsPalette(g_snes->ppu), .hd = KdcHdEnabled(), .scale = (int)scale,
                       .vram = PpuRenderVram(g_snes->ppu), .field = field};
    if (have_prepared) {
        render->geometry = prepared_geometry;
    } else if (!KdcCourseGeometryPlayed(&render->geometry, g_ram, sizeof(g_ram),
        g_snes->cart->rom, g_snes->cart->romImageSize)) {
        return false;
    }
    render->camera = ViewCamera(render);
    if (high_refresh) {
        if (!current.valid || current.width != width || current.height != height) return false;
        Interpolate(render, alpha);
        if (director) {                /* captured before it, perhaps: no guide in its picture */
            unsigned kept = 0;
            for (unsigned i = 0; i < sprite_count; ++i)
                if (sprite_buffer[i].motion_id >> 13 != GUIDE_MOTION >> 13) sprite_buffer[kept++] = sprite_buffer[i];
            sprite_count = kept;
            trajectory.count = 0;
        }
        ReportDraw(alpha);
    } else {
        sprite_count = 0;
        KdcVisitOrbitSprites(render->ppu, g_ram, CollectSprite, NULL);
        TakeTrajectory(&trajectory);
    }
    Present(&render->camera, width, height, high_refresh ? alpha : 1);
    if (build_bands) render->camera.fov = 0;       /* the CPU draws in parallel projection */
    /* Select artwork after interpolation, so the view uses the camera of
     * this presentation while the animation metadata remains frame-latched. */
    for (unsigned i = 0; i < sprite_count; ++i) {
        KdcOrbitSprite *sprite = &sprite_buffer[i];
        if (sprite->world && !sprite->ground && sprite->view.family) {
            unsigned base = sprite->attributes & 0x100 ?
                PPU_objTileAdr2(render->ppu) : PPU_objTileAdr1(render->ppu);
            if (base + (sprite->attributes & 255) * 16 !=
                0x6000u + (sprite->attributes & 0x1ffu) * 16) continue;
            KdcApplySpriteView(g_snes->cart->rom, g_snes->cart->romImageSize,
                render->vram, sprite->view, render->camera.yaw,
                SpriteSize(render->ppu, sprite), sprite);
        }
    }
    /* Scale only the presentation transform, after native-space camera
     * framing and interpolation. Lead offsets are intentionally unzoomed. */
    render->width *= (int)scale;
    render->height *= (int)scale;
    render->camera.zoom *= scale;
    render->camera.lead_x *= scale;
    render->camera.lead_y *= scale;
    render->camera.shake_x *= scale;
    render->camera.shake_y *= scale;
    OrderAttachments();
    ++art_generation;

    /* The terrain texture is rebuilt only where its inputs changed. Above
     * one output pixel per source pixel the enlarged level adds detail;
     * at or below it the source image already has more than is shown. */
    render->terrain = KdcTerrainUpdate(render->ppu, g_ram, render->hd);
    if (render->terrain) {
        const KdcTerrain *terrain = render->terrain;
        const bool enlarged = terrain->hd && render->camera.zoom > 1.000001;
        render->texture = (Texture){
            .texels = enlarged ? terrain->hd : terrain->native,
            .scale = enlarged ? kKdcTerrainScale : 1,
            .left = terrain->left, .top = terrain->top, .colors = terrain->colors,
            .revision = terrain->texture_revision,
            .dirty_y0 = terrain->dirty_y0 * (enlarged ? kKdcTerrainScale : 1),
            .dirty_y1 = terrain->dirty_y1 * (enlarged ? kKdcTerrainScale : 1),
        };
        render->texture.width = terrain->width * render->texture.scale;
        render->texture.height = terrain->height * render->texture.scale;
        render->texture.stride = render->texture.width;
        render->smooth = enlarged;
    }
    /* A low view squeezes the course vertically. */
    render->samples = render->smooth ? 1 :
        Samples(render->camera.zoom * fmin(1, 2 * KdcCameraLeanOf(&render->camera).down));
    render->backdrop = Color(render->ppu->cgram[0]);
    render->finale = KdcIsSoloFinale(render->ppu, g_ram);
    if (SceneryLayout(render->ppu))
        render->scenery = render->finale ?
            KdcWallpaperUpdate(render->ppu, render->hd && scale > 1) :
            KdcSceneryUpdate(render->ppu, g_ram, render->hd && scale > 1);
    render->hd_hud = render->hd && KdcHdPackAvailable() && (scale > 1 || native_raster_skipped);
    if (!build_bands && (effects.lighting || effects.contact_shadows))
        render->grid = KdcCourseGridUpdate(&render->geometry, KdcReadWord(g_ram, MAP_ID));
    if (mesh_out ? !ProjectMesh(render, mesh_out) : !ProjectFaces(render, build_bands)) return false;
    render->trajectory = trajectory_segments;
    if (effects.trail) {
        const double within = high_refresh && isfinite(alpha) && alpha < 1 ? fmax(0, alpha) : 1;
        render->trajectory_count = KdcTrailsDraw(effects.trail,
            mesh_out && effects.props ? 1.2 * KDC_BALL_RADIUS : 0, continuous || within == 1 ? within : 1,
            effect_frame + within - 1, &render->camera, render->width, render->height, render->scale,
            trajectory_segments, KDC_TRAJECTORY_SEGMENTS / 4);
    }
    if (mesh_out && effects.props) {
        /* Solid shapes: only the GPU's rasterizer draws them. */
        const double within = high_refresh && isfinite(alpha) && alpha < 1 ? fmax(0, alpha) : 1;
        for (unsigned i = 0; i < 128; ++i) render->obj_colors[i] = Color(render->colors[128 + i]);
        sprite_count = KdcPropsTake(sprite_buffer, sprite_count, &(KdcPropsView){
            .ppu = render->ppu, .ram = g_ram, .rom = g_snes->cart->rom, .rom_size = g_snes->cart->romImageSize,
            .vram = render->vram, .obj_colors = render->obj_colors, .terrain = render->terrain,
            .geometry = &render->geometry, .alpha = continuous || within == 1 ? within : 1,
            .seconds = (effect_frame + within - 1) / 60.0, .pitch = KdcCameraPitch(&render->camera)});
    }
    const double before_ribbon = Milliseconds();
    if (trajectory.count)
        render->trajectory_count += KdcTrajectoryBuild(&trajectory, &render->camera,
            &render->geometry, render->width, render->height, render->scale,
            (ribbon_tick + (high_refresh && alpha >= 0 && alpha < 1 ? alpha : 1)) / RIBBON_CYCLE,
            trajectory_segments + render->trajectory_count,
            KDC_TRAJECTORY_SEGMENTS - render->trajectory_count);
    ribbon_ms = Milliseconds() - before_ribbon;
    PreparePieces(render);
    PrepareHudArt(render);
    return true;
}

static int Draw(uint8_t *dst, size_t pitch, const uint8_t *field,
                int width, int height, double alpha, unsigned scale)
{
    if (!dst || pitch < (size_t)width * scale * 4) return 0;
    const double started = Milliseconds();
    Render render;
    if (!PrepareRender(&render, dst, pitch, field, width, height, alpha, scale, true, NULL))
        return 0;
    const double prepared = Milliseconds();
    KdcParallelFor((unsigned)((height + kBandRows - 1) / kBandRows), DrawBand, &render);
    const size_t drawn_pixels = (size_t)render.width * render.height;
    if (depth_touched < drawn_pixels) depth_touched = drawn_pixels;
    ReportProfile(prepared - started, Milliseconds() - prepared);
    return 1;
}

static int RecordDraw(int drawn, int width, int height, unsigned scale)
{
    composed = drawn != 0;
    if (drawn) gpu_presents = false;       /* KdcOrbitDrawHdGpu says otherwise */
    if (composed) {
        entry_presented = true;
        composed_scale = scale;
        composed_width = width;
        composed_height = height;
    } else {
        composed_scale = 0;
        composed_width = composed_height = 0;
    }
    return composed;
}

static KdcOrbitGpuBeginFn *gpu_orbit_begin;
static KdcOrbitGpuComposeFn *gpu_orbit_compose;

void KdcOrbitSetGpuCompositor(KdcOrbitGpuBeginFn *begin, KdcOrbitGpuComposeFn *compose)
{
    gpu_orbit_begin = begin;
    gpu_orbit_compose = compose;
}

#ifndef __ANDROID__
static unsigned ResolveArtSlot(struct Art *entry, const KdcOrbitGpuAtlas *atlas)
{
    if (entry->atlas_epoch != atlas->epoch) {
        entry->atlas_slot = atlas->add_hd_tile(entry->pixels);
        entry->atlas_epoch = atlas->epoch;
    }
    return entry->atlas_slot;
}

static bool AppendGpuPieces(const Render *render, const KdcOrbitGpuAtlas *atlas,
                            const Piece *src, unsigned count,
                            KdcOrbitGpuPiece *dst, uint32_t *cells,
                            unsigned *cell_cursor, unsigned max_cells)
{
    for (unsigned i = 0; i < count; ++i) {
        const Piece *p = &src[i];
        const unsigned grid = (unsigned)(p->size / 8);
        const unsigned cell_count = grid * grid;
        if (*cell_cursor + cell_count > max_cells) return false;
        const unsigned cell_offset = *cell_cursor;
        *cell_cursor += cell_count;
        const unsigned attr = p->sprite->attributes;
        for (unsigned cell = 0; cell < cell_count; ++cell) {
            struct Art *entry = p->art ? p->art[cell] : NULL;
            if (entry) {
                const unsigned slot = ResolveArtSlot(entry, atlas);
                if (!slot) return false;
                cells[cell_offset + cell] = slot << 1;
            } else {
                const unsigned cx = cell % grid, cy = cell / grid;
                const unsigned tile = ((((attr & 255) >> 4) + cy) << 4) |
                                      (((attr & 15) + cx) & 15);
                const unsigned view_tile = p->size <= 16 ? p->sprite->view_tiles[cell] : 0;
                const bool from_rom = view_tile && view_tile + 32 <= g_snes->cart->romImageSize;
                uint32_t tmp[64];
                bool any = false;
                for (unsigned py = 0; py < 8; ++py) {
                    for (unsigned px = 0; px < 8; ++px) {
                        unsigned pixel;
                        if (from_rom) {
                            const uint8_t *data = g_snes->cart->rom + view_tile + py * 2;
                            const unsigned shift = 7 - px;
                            pixel = ((data[0] >> shift) & 1) | (((data[1] >> shift) & 1) << 1) |
                                    (((data[16] >> shift) & 1) << 2) | (((data[17] >> shift) & 1) << 3);
                        } else {
                            pixel = TilePixel(render->vram, tile, p->base, (int)px, (int)py, 4);
                        }
                        const uint32_t c = pixel ? p->colors[pixel] : 0;
                        tmp[py * 8 + px] = c;
                        any |= c != 0;
                    }
                }
                if (!any) {
                    cells[cell_offset + cell] = 0;
                } else {
                    const unsigned slot = atlas->add_native_tile(tmp);
                    if (!slot) return false;
                    cells[cell_offset + cell] = (slot << 1) | 1u;
                }
            }
        }
        KdcOrbitGpuPiece *g = &dst[i];
        *g = (KdcOrbitGpuPiece){
            .x0 = p->x0, .x1 = p->x1, .y0 = p->y0, .y1 = p->y1,
            .size = p->size, .samples = p->samples,
            .attributes = attr, .masked = p->masked,
            .cell_offset = cell_offset,
            .native_x = p->native[0], .native_y = p->native[1],
            .offset_x = p->sprite->offset_x, .offset_y = p->sprite->offset_y,
            .sprite_z = p->sprite->z,
            .step = p->step,
            .point_y = p->point.y, .point_depth = p->point.depth,
            .left = p->left, .top = p->top, .scale = p->scale,
            .near_scale = p->near_scale, .down = p->down, .up = p->up,
            .silhouette = p->silhouette,
        };
        memcpy(g->inverse, p->inverse, sizeof(g->inverse));
        memcpy(g->plane, p->plane, sizeof(g->plane));
    }
    return true;
}

static void PushWindowRect(KdcOrbitGpuRect *rects, unsigned *count, unsigned max_rects,
                           int row, int x0, int x1, int native_width, int scale)
{
    if (x0 < 0) x0 = 0;
    if (x1 >= native_width) x1 = native_width - 1;
    if (x0 > x1) return;
    const int rx0 = x0 * scale, rx1 = (x1 + 1) * scale;
    const int ry0 = row * scale, ry1 = (row + 1) * scale;
    if (*count) {
        KdcOrbitGpuRect *prev = &rects[*count - 1];
        if (prev->x0 == rx0 && prev->x1 == rx1 && prev->y1 == ry0) {
            prev->y1 = ry1;
            return;
        }
    }
    if (*count < max_rects)
        rects[(*count)++] = (KdcOrbitGpuRect){rx0, rx1, ry0, ry1};
}

static bool BuildGpuHud(const Render *render, const KdcOrbitGpuAtlas *atlas,
                        KdcOrbitGpuScene *scene)
{
    static KdcOrbitGpuRect win_rects[1024];
    static uint32_t pre_buf[kPpuBufWidth * 240];
    static uint32_t post_hd_buf[kPpuBufWidth * 240];
    static uint32_t restore_buf[kPpuBufWidth * 240];
    static uint8_t restore_mask[kPpuBufWidth * 240];
    if (render->finale || KdcHudHidden()) return true;
    const int scale = render->scale;
    const int native_w = render->width / scale;
    const int native_h = render->height / scale;
    const int extra = (native_w - 256) / 2;

    if (render->hd_hud) {
        /* 1. Window backing rects (HudWindowRows). */
        unsigned rect_count = 0;
        if (render->ppu->bgXsc[2] == 0x3c && PPU_bgTileAdr(render->ppu, 2) == 0x4000) {
            scene->window_color = Color(render->ppu->fixedColor);
            if (KdcHudActive(render->ppu) && render->ppu->presentationWindows) {
                for (int row = 0; row < native_h; ++row) {
                    int16_t edges[8] = {0};
                    uint8_t count = 0, bits = 0;
                    if (!render->ppu->presentationWindows(render->ppu, 0, row + 1, edges, &count, &bits))
                        continue;
                    for (unsigned i = 0; i < count; ++i)
                        if ((bits >> i) & 1u)
                            PushWindowRect(win_rects, &rect_count, 1024, row,
                                           edges[i] + extra, edges[i + 1] - 1 + extra,
                                           native_w, scale);
                }
            } else if (render->ppu->windowsel == 0x220000 && render->ppu->fixedColor == 0x7fff) {
                const bool multi = KdcReadWord(g_ram, TWO_PLAYER) == 1;
                const unsigned top_v = multi ? (render->vram[0x3c00 + 21 * 32 + 4] == 0x34e7 ? 172u : 196u) : 180u;
                for (int row = 0; row < native_h; ++row) {
                    const unsigned v = (unsigned)(row + render->ppu->vScroll[2] + 1) & 255;
                    if (multi && v >= 8 && v < 168) continue;
                    int left, right;
                    if (v < top_v || v >= 212u ||
                        !KdcHudSpan(render->vram + 0x3c00, g_ram, v, (uint16_t)render->ppu->hScroll[2], &left, &right))
                        continue;
                    PushWindowRect(win_rects, &rect_count, 1024, row,
                                   (multi ? left + 4 : 56) + extra, right - 4 + extra,
                                   native_w, scale);
                }
            }
        }
        scene->window_rects = win_rects;
        scene->window_rect_count = rect_count;

        /* 2. HD BG3 HUD map (HudBg3HdRows). */
        if ((render->scenery || KdcHudActive(render->ppu)) &&
            render->ppu->bgXsc[2] == 0x3c && PPU_bgTileAdr(render->ppu, 2) == 0x4000) {
            const uint16_t scroll = render->ppu->hScroll[2];
            const bool edge_hud = KdcHudActive(render->ppu);
            const bool multi = KdcReadWord(g_ram, TWO_PLAYER) == 1;
            const int inset = extra > 96 ? extra - 96 : 0;
            const int hud_left = -extra + inset + 12;
            const int hud_right = 256 + extra - inset - 12 - 32;
            const int star_shift0 = hud_left - (multi ? 16 : 20);
            const int star_shift1 = hud_right - 208;
            int y0 = native_h, y1 = 0;
            uint8_t touched[240] = {0};
            for (int row = 0; row < native_h; ++row) {
                const unsigned v = (unsigned)(row + render->ppu->vScroll[2] + 1) & 255;
                const int y_line = row + 1;
                const bool in_cards = y_line >= kKdcHudCardY0 && y_line < kKdcHudCardY1;
                const bool in_stars = multi && y_line >= 8 && y_line < 168;
                const bool in_top_strip = multi && y_line >= kKdcHudMultiTopY0 && y_line < kKdcHudMultiTopY1;
                const bool margin_has_hud = edge_hud && (in_cards || in_stars);
                const int x_begin = (edge_hud && !margin_has_hud && extra > 0) ? extra : 0;
                const int x_end = (edge_hud && !margin_has_hud && extra > 0) ? extra + 256 : native_w;
                uint32_t *dst_row = post_hd_buf + (size_t)row * native_w;
                for (int x = x_begin; x < x_end; ++x) {
                    const int screen_x = x - extra;
                    uint16_t tile;
                    int px, py;
                    if (edge_hud) {
                        bool relocated_x = in_cards ||
                            (in_top_strip && screen_x >= kKdcHudMultiTopX0 && screen_x < kKdcHudMultiTopX1) ||
                            (in_stars && ((screen_x >= 8 && screen_x < 24) ||
                                          (screen_x >= 232 && screen_x < 248) ||
                                          (screen_x >= 8 + star_shift0 && screen_x < 24 + star_shift0) ||
                                          (screen_x >= 232 + star_shift1 && screen_x < 248 + star_shift1)));
                        if (in_cards && !in_top_strip) {
                            const bool in_card_x = multi
                                ? ((screen_x >= hud_left + 32 && screen_x < hud_left + 116) ||
                                   (screen_x >= hud_right - 84 && screen_x < hud_right))
                                : ((screen_x >= hud_left - 4 && screen_x < hud_left + 116) ||
                                   (screen_x >= hud_right - 84 && screen_x < hud_right + 36));
                            if (!in_card_x && (screen_x < 0 || screen_x >= 256)) continue;
                            if (!in_card_x && y_line >= (multi ? 168 : 176)) continue;
                        }
                        if (!relocated_x) {
                            if (screen_x < 0 || screen_x >= 256) continue;
                            const unsigned index = (((unsigned)y_line >> 3) & 31u) * 32u + ((unsigned)screen_x >> 3);
                            tile = render->vram[0x3c00 + index];
                            if (tile == KdcReadWord(g_ram, KDC_SCENERY_TILES + 2 * index)) {
                                x += 7 - (screen_x & 7);
                                continue;
                            }
                            px = screen_x & 7;
                            py = y_line & 7;
                        } else {
                            bool flip;
                            unsigned col_c = KdcReflectedColumn(screen_x, 0, &flip) & 31;
                            uint16_t clean = KdcReadWord(g_ram,
                                KDC_SCENERY_TILES + 2 * ((((row + 1) >> 3) & 31) * 32 + col_c)) ^
                                             (flip ? 0x4000 : 0);
                            tile = (screen_x >= 0 && screen_x < 256) ?
                                render->vram[0x3c00 + (((row + 1) >> 3) & 31) * 32 + (screen_x >> 3)] : clean;
                            px = screen_x & 7;
                            py = y_line & 7;
                            KdcHudSample(render->ppu, 2, screen_x, y_line, &tile, &px, &py, NULL);
                            if (tile == clean) continue;
                        }
                    } else {
                        if (screen_x < 0 || screen_x >= 256) continue;
                        const unsigned u = (unsigned)(screen_x + scroll) & 255;
                        const unsigned index = (v / 8) * 32 + u / 8;
                        tile = render->vram[0x3c00 + index];
                        if (tile == KdcReadWord(g_ram, KDC_SCENERY_TILES + 2 * index)) {
                            x += 7 - (int)(u & 7);
                            continue;
                        }
                        px = (int)(u & 7);
                        py = (int)(v & 7);
                    }
                    const unsigned key = (((tile >> 10) & 7u) << 10) | (tile & 0x3ffu);
                    struct Art *entry = hud_art_stamp[key] == hud_art_gen ? hud_art_table[key] : NULL;
                    uint32_t encoded;
                    if (!entry) {
                        const unsigned pixel = TilePixel(render->vram, tile, 0x4000, px & 7, py & 7, 2);
                        if (!pixel) continue;
                        encoded = 0x01000000u |
                            (Color(render->ppu->cgram[((tile >> 10) & 7) * 4 + pixel]) & 0xffffffu);
                    } else {
                        const unsigned slot = ResolveArtSlot(entry, atlas);
                        if (!slot) return false;
                        encoded = 0x80000000u | (slot << 8) |
                            ((tile & 0x8000u) ? 128u : 0u) |
                            ((tile & 0x4000u) ? 64u : 0u) |
                            (((unsigned)py & 7u) << 3) | ((unsigned)px & 7u);
                    }
                    if (!touched[row]) {
                        memset(dst_row, 0, (size_t)native_w * sizeof(*dst_row));
                        touched[row] = 1;
                        if (row < y0) y0 = row;
                        if (row + 1 > y1) y1 = row + 1;
                    }
                    dst_row[x] = encoded;
                }
            }
            if (y0 < y1) {
                for (int r = y0; r < y1; ++r)
                    if (!touched[r])
                        memset(post_hd_buf + (size_t)r * native_w, 0, (size_t)native_w * sizeof(uint32_t));
                scene->post_hd_hud = post_hd_buf + (size_t)y0 * native_w;
                scene->post_hd_hud_y0 = y0;
                scene->post_hd_hud_y1 = y1;
            }
        }
        return true;
    }

    /* Non-HD HUD: 1. Pre-screen native BG3 HUD (HudRows). */
    if (render->scenery && !KdcHudActive(render->ppu)) {
        const uint16_t scroll = render->ppu->hScroll[2];
        int y0 = native_h, y1 = 0;
        uint8_t touched[240] = {0};
        for (int row = 0; row < native_h; ++row) {
            const unsigned v = (unsigned)(row + render->ppu->vScroll[2] + 1) & 255;
            uint32_t *dst_row = pre_buf + (size_t)row * native_w;
            for (int screen_x = 0; screen_x < 256; ++screen_x) {
                const unsigned u = (unsigned)(screen_x + scroll) & 255;
                const unsigned index = (v / 8) * 32 + u / 8;
                const unsigned tile = render->vram[0x3c00 + index];
                if (tile == KdcReadWord(g_ram, KDC_SCENERY_TILES + 2 * index)) {
                    screen_x += 7 - (int)(u & 7);
                    continue;
                }
                const unsigned pixel = TilePixel(render->vram, tile, 0x4000, (int)(u & 7), (int)(v & 7), 2);
                if (!pixel) continue;
                if (!touched[row]) {
                    memset(dst_row, 0, (size_t)native_w * sizeof(*dst_row));
                    touched[row] = 1;
                    if (row < y0) y0 = row;
                    if (row + 1 > y1) y1 = row + 1;
                }
                dst_row[screen_x + extra] = Color(render->ppu->cgram[((tile >> 10) & 7) * 4 + pixel]);
            }
        }
        if (y0 < y1) {
            for (int r = y0; r < y1; ++r)
                if (!touched[r])
                    memset(pre_buf + (size_t)r * native_w, 0, (size_t)native_w * sizeof(uint32_t));
            scene->pre_hud = pre_buf + (size_t)y0 * native_w;
            scene->pre_hud_y0 = y0;
            scene->pre_hud_y1 = y1;
        }
    }

    /* Non-HD HUD: 2. Post-screen native field restore (RestoreRows). */
    if (render->field && render->ppu->bgXsc[2] == 0x3c &&
        PPU_bgTileAdr(render->ppu, 2) == 0x4000) {
        const uint32_t *field = (const uint32_t *)(const void *)render->field;
        int y0 = native_h, y1 = 0;
        uint8_t touched[240] = {0};
        if (KdcHudActive(render->ppu)) {
            for (int row = 0; row < native_h; ++row) {
                uint32_t *dst_row = restore_buf + (size_t)row * native_w;
                uint8_t *m_row = restore_mask + (size_t)row * native_w;
                const uint32_t *f_row = field + (size_t)row * native_w;
                for (int x = 0; x < native_w; ++x) {
                    if (!KdcHudOverlayPixel(render->ppu, x - extra, row + 1)) continue;
                    if (!touched[row]) {
                        memset(m_row, 0, (size_t)native_w);
                        touched[row] = 1;
                        if (row < y0) y0 = row;
                        if (row + 1 > y1) y1 = row + 1;
                    }
                    m_row[x] = 1;
                    dst_row[x] = f_row[x];
                }
            }
        } else {
            const bool multi = KdcReadWord(g_ram, TWO_PLAYER) == 1;
            for (int row = 0; row < native_h; ++row) {
                const unsigned v = (unsigned)(row + render->ppu->vScroll[2] + 1) & 255;
                uint32_t *dst_row = restore_buf + (size_t)row * native_w;
                uint8_t *m_row = restore_mask + (size_t)row * native_w;
                const uint32_t *f_row = field + (size_t)row * native_w;
                if (multi && v >= 8 && v < 168) {
                    for (int x = 0; x < 256; ++x) {
                        unsigned u = (x + render->ppu->hScroll[2]) & 255;
                        unsigned index = (v / 8) * 32 + u / 8;
                        unsigned tile = render->vram[0x3c00 + index];
                        if (tile != KdcReadWord(g_ram, KDC_SCENERY_TILES + 2 * index) &&
                            TilePixel(render->vram, tile, 0x4000, (int)(u & 7), (int)(v & 7), 2)) {
                            if (!touched[row]) {
                                memset(m_row, 0, (size_t)native_w);
                                touched[row] = 1;
                                if (row < y0) y0 = row;
                                if (row + 1 > y1) y1 = row + 1;
                            }
                            m_row[x + extra] = 1;
                            dst_row[x + extra] = f_row[x + extra];
                        }
                    }
                    continue;
                }
                int left, right;
                if (!KdcHudSpan(render->vram + 0x3c00, g_ram, v, (uint16_t)render->ppu->hScroll[2],
                                &left, &right)) continue;
                left += extra;
                right += extra;
                if (left < 0) left = 0;
                if (right >= native_w) right = native_w - 1;
                if (left > right) continue;
                memset(m_row, 0, (size_t)native_w);
                memset(m_row + left, 1, (size_t)(right - left + 1));
                memcpy(dst_row + left, f_row + left, (size_t)(right - left + 1) * sizeof(uint32_t));
                touched[row] = 1;
                if (row < y0) y0 = row;
                if (row + 1 > y1) y1 = row + 1;
            }
        }
        if (y0 < y1) {
            for (int r = y0; r < y1; ++r)
                if (!touched[r])
                    memset(restore_mask + (size_t)r * native_w, 0, (size_t)native_w);
            scene->restore_pixels = restore_buf + (size_t)y0 * native_w;
            scene->restore_mask = restore_mask + (size_t)y0 * native_w;
            scene->restore_y0 = y0;
            scene->restore_y1 = y1;
        }
    }
    return true;
}

/* The actors that keep the sun from the course, from the pieces that make them up. */
static unsigned FindCasters(const Render *render, KdcOrbitCaster casters[KDC_ORBIT_CASTERS])
{
    typedef struct Body { double x, y, z, left, right, top; } Body;
    Body bodies[KDC_ORBIT_CASTERS];
    unsigned count = 0;
    for (unsigned i = 0; i < render->body_count; ++i) {
        const Piece *piece = &render->bodies[i];
        const KdcOrbitSprite *s = piece->sprite;
        /* Not the aiming guide, nor numbers that float above an actor. */
        if (s->motion_id >> 13 == GUIDE_MOTION >> 13 || s->offset_y + piece->size < -10) continue;
        unsigned at = 0;
        while (at < count && (fabs(bodies[at].x - s->x) > 0.02 || fabs(bodies[at].y - s->y) > 0.02 ||
                              fabs(bodies[at].z - s->z) > 0.1)) ++at;
        if (at == KDC_ORBIT_CASTERS) continue;
        if (at == count) bodies[count++] = (Body){s->x, s->y, s->z, DBL_MAX, -DBL_MAX, 0};
        Body *body = &bodies[at];
        body->left = fmin(body->left, s->offset_x);
        body->right = fmax(body->right, s->offset_x + piece->size);
        body->top = fmax(body->top, -s->offset_y);
    }
    for (unsigned i = 0; i < count; ++i) {
        const Body *body = &bodies[i];
        /* Artwork seldom fills its tiles, and one that is wide is not as deep. */
        const double tall = fmax(6, body->top - 2) * 1.1;
        const double radius = fmin(fmin(0.36 * (body->right - body->left), 0.5 * tall), 20);
        casters[i] = (KdcOrbitCaster){
            .x = (float)body->x, .y = (float)body->y, .z = (float)(body->z + radius / KDC_STEP_LENGTH),
            .radius = (float)radius, .height = (float)fmax(0, tall - 2 * radius),
        };
    }
    return count;
}

/* The light, the sky and the particles of this presentation. */
static void AddEffects(const Render *render, double alpha, KdcOrbitGpuScene *scene,
                       KdcOrbitGpuPiece *bodies)
{
    static KdcOrbitCaster casters[KDC_ORBIT_CASTERS];
    static KdcParticleInstance particles[KDC_PARTICLES];
    const double within = high_refresh && isfinite(alpha) && alpha < 1 ? fmax(0, alpha) : 1;
    scene->seconds = (effect_frame + within - 1) / 60.0;
    scene->yaw = render->camera.yaw;
    scene->pitch = KdcCameraPitch(&render->camera);
    scene->target_x = render->camera.target_x;
    scene->target_y = render->camera.target_y;
    scene->want_depth = effects.depth;
    KdcSky sky = {0};
    if (effects.sky || render->grid)
        KdcSkyFromScenery(render->scenery ? render->scenery->native : NULL,
                          render->scenery ? render->scenery->texture_revision : 0,
                          render->scenery ? render->scenery->colors : NULL, render->backdrop, &sky);
    /* The finale's wallpaper is a picture that belongs to the fight. */
    if (effects.sky && !render->finale) scene->sky = sky;
    if (effects.particles)
        scene->particle_count = KdcParticlesDraw(within, &render->camera, render->width, render->height,
                                                 render->scale, particles, KDC_PARTICLES);
    scene->particles = particles;
    if (!render->grid) return;
    KdcCourseCamera parallel = render->camera;
    parallel.fov = 0;
    double world[4][3];
    for (unsigned k = 0; k < 4; ++k)
        if (!KdcCameraUnproject(&parallel, k == 1, k == 2, k == 3, render->width, render->height,
                                &world[k][0], &world[k][1], &world[k][2])) return;
    for (unsigned k = 0; k < 3; ++k) {
        scene->world_origin[k] = (float)world[0][k];
        for (unsigned axis = 0; axis < 3; ++axis)
            scene->to_world[axis * 3 + k] = (float)(world[axis + 1][k] - world[0][k]);
    }
    scene->grid = render->grid;
    KdcLightFor(effects.lighting, effects.contact_shadows, sky.average, &scene->light);
    if (sun_turn) {
        const float x = scene->light.sun[0], y = scene->light.sun[1];
        scene->light.sun[0] = (float)(x * cos(sun_turn) - y * sin(sun_turn));
        scene->light.sun[1] = (float)(x * sin(sun_turn) + y * cos(sun_turn));
    }
    if (effects.lighting == KDC_LIGHT_OFF) return;
    scene->casters = casters;
    scene->caster_count = FindCasters(render, casters);
    if (scene->props) scene->caster_count = KdcPropsLight(render->grid, &scene->light, casters, scene->caster_count);
    for (unsigned i = 0; i < render->body_count; ++i) {
        const KdcOrbitSprite *s = render->bodies[i].sprite;
        const double reaches = KdcLightReaches(render->grid, &scene->light, s->x, s->y, s->z + 0.5);
        KdcLightTint(&scene->light, reaches, bodies[i].tint);
        bodies[i].rim = (float)(0.30 * scene->light.contrast * reaches);
    }
}

unsigned KdcOrbitDrawHdGpu(const uint8_t *field, int width, int height,
                           double alpha, unsigned scale)
{
    static KdcOrbitGpuPiece gpu_pieces[sizeof(sprite_buffer) / sizeof(sprite_buffer[0])];
    static uint32_t gpu_cells[16384];
    if (scale <= 1 || scale > KDC_ORBIT_PHOTO_SCALE || !gpu_orbit_begin || !gpu_orbit_compose ||
        !CanCompose(width, height))
        return 0;
    const KdcOrbitGpuAtlas *atlas = gpu_orbit_begin();
    if (!atlas || (scale > kKdcHdScale && !atlas->projects)) return 0;
    const double started = Milliseconds();
    Render render;
    KdcOrbitMesh projected = {0};
    if (!PrepareRender(&render, NULL, 0, field, width, height, alpha, scale, false,
                       atlas->projects ? &projected : NULL))
        return 0;

    unsigned cell_cursor = 0;
    const unsigned max_cells = (unsigned)(sizeof(gpu_cells) / sizeof(gpu_cells[0]));
    KdcOrbitGpuPiece *decals = gpu_pieces;
    KdcOrbitGpuPiece *bodies = decals + render.decal_count;
    KdcOrbitGpuPiece *screen = bodies + render.body_count;
    if (!AppendGpuPieces(&render, atlas, render.decals, render.decal_count,
                         decals, gpu_cells, &cell_cursor, max_cells) ||
        !AppendGpuPieces(&render, atlas, render.bodies, render.body_count,
                         bodies, gpu_cells, &cell_cursor, max_cells) ||
        !AppendGpuPieces(&render, atlas, render.screen, render.screen_count,
                         screen, gpu_cells, &cell_cursor, max_cells))
        return 0;

    const bool wall_enlarged = render.terrain && render.texture.scale == kKdcTerrainScale &&
        render.terrain->wall_hd;
    KdcOrbitGpuScene scene = {
        .width = render.width, .height = render.height, .scale = render.scale,
        .faces = render.faces, .face_count = render.face_count, .mesh = projected,
        .texture = &render.texture,
        .samples = render.samples, .smooth = render.smooth,
        .terrain_mask = render.terrain ? render.terrain->mask : NULL,
        .terrain_left = render.terrain ? render.terrain->left : 0,
        .terrain_top = render.terrain ? render.terrain->top : 0,
        .terrain_width = render.terrain ? render.terrain->width : 0,
        .terrain_height = render.terrain ? render.terrain->height : 0,
        .terrain_dirty_y0 = render.terrain ? render.terrain->dirty_y0 : 0,
        .terrain_dirty_y1 = render.terrain ? render.terrain->dirty_y1 : 0,
        .terrain_mask_revision = render.terrain ? render.terrain->texture_revision : 0,
        .terrain_owner_depth = mesh.owner_valid ? mesh.owner_depth : NULL,
        .terrain_owner_width = mesh.owner_width,
        .terrain_owner_height = mesh.owner_height,
        .terrain_owner_revision = mesh.owner_revision,
        .wall_art = render.terrain
            ? (wall_enlarged ? render.terrain->wall_hd : render.terrain->wall_native) : NULL,
        .wall_art_width = render.terrain ? kKdcTerrainWallWidth * (wall_enlarged ? kKdcTerrainScale : 1) : 0,
        .wall_art_height = render.terrain ? kKdcTerrainWallHeight * (wall_enlarged ? kKdcTerrainScale : 1) : 0,
        .wall_art_revision = render.terrain ? render.terrain->texture_revision : 0,
        .backdrop = render.backdrop,
        .has_scenery = render.scenery != NULL,
        .scenery_texels = render.scenery
            ? (render.scenery->hd && render.scale > 1 ? render.scenery->hd : render.scenery->native)
            : NULL,
        .scenery_hd = render.scenery != NULL && render.scenery->hd != NULL && render.scale > 1,
        .scenery_revision = render.scenery ? render.scenery->texture_revision : 0,
        .scenery_colors = render.scenery ? render.scenery->colors : NULL,
        .scenery_hscroll = render.ppu->hScroll[2],
        .scenery_vscroll = render.ppu->vScroll[2],
        .decals = decals, .bodies = bodies, .screen = screen,
        .decal_count = render.decal_count, .body_count = render.body_count,
        .screen_count = render.screen_count,
        .piece_cells = gpu_cells, .piece_cell_count = cell_cursor,
        .trajectory = render.trajectory, .trajectory_count = render.trajectory_count,
        .hd_hud = render.hd_hud,
        .props = atlas->projects && effects.props ? KdcPropsList() : NULL,
        .perspective = KdcCameraPerspective(&render.camera, render.height),
    };
    KdcCameraPivot(&render.camera, render.width, render.height, &scene.pivot_x, &scene.pivot_y);
    if (!BuildGpuHud(&render, atlas, &scene)) return 0;
    AddEffects(&render, alpha, &scene, bodies);
    focus_depth = KdcCameraProject(&render.camera, render.camera.target_x, render.camera.target_y,
                                   render.camera.target_z, render.width, render.height).depth;
    focus_scale = render.camera.zoom / render.height;
    const double prepared = Milliseconds();
    const unsigned tex = gpu_orbit_compose(&scene);
    if (!tex) return 0;
    ReportProfile(prepared - started, Milliseconds() - prepared);
    RecordDraw(1, width, height, scale);
    gpu_presents = true;
    return tex;
}
#endif

int KdcOrbitDraw(uint8_t *dst, size_t pitch, const uint8_t *field,
                  int width, int height, double alpha)
{
    return RecordDraw(Draw(dst, pitch, field, width, height, alpha, 1), width, height, 1);
}

int KdcOrbitDrawHd(uint8_t *dst, size_t pitch, const uint8_t *field,
                  int width, int height, double alpha, unsigned scale)
{
    return RecordDraw(Draw(dst, pitch, field, width, height, alpha, scale), width, height, scale);
}

bool KdcOrbitProjectPoint(double x, double y, double z, int width, int height,
                          double alpha, double *screen_x, double *screen_y)
{
    if (!composed || !current.valid || !screen_x || !screen_y) return false;
    KdcCourseCamera cam = current.camera;
    if (continuous && isfinite(alpha) && alpha < 1) {
        alpha = fmax(0, alpha);
        BlendCameras(&cam, &previous.camera, &current.camera, alpha);
    }
    Present(&cam, width, height, alpha);
    if (!gpu_presents) cam.fov = 0;
    KdcCameraPoint p = KdcCameraProject(&cam, x, y, z, width, height);
    *screen_x = p.x;
    *screen_y = p.y;
    return true;
}

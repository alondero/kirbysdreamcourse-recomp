/* See game_effects.h and docs/diorama.md. The events are those of the haptics, which only live
 * play reports: shots that the preview, the computer or a rollback plays off-screen make none. */
#include "game_effects.h"

#include "common_rtl.h"
#include "course_effects.h"
#include "course_geometry.h"
#include "course_orbit.h"
#include "course_view.h"
#include "decomp_scene_memory.h"
#include "decomp_shot_state.h"
#include "game_models.h"
#include "host_haptics.h"
#include "kdc_config.h"
#include "snes/cart.h"
#include "snes/ppu.h"
#include "snes/snes.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

extern int snes_frame_counter;

#define COLORS(...) (const uint32_t[]){__VA_ARGS__}, sizeof((const uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t)
#define WHITE 0xffffffff
#define CREAM 0xfffff4d6
#define GOLD 0xffffd23f
#define ORANGE 0xffff9a2e
#define DUST 0xffe8dcc4
#define SAND_COLOR 0xffe6c98a
#define SEA 0xff8fd8ff
#define PINK 0xffff8cc8
#define MINT 0xff7fe8b0
#define SKY_BLUE 0xff6fb8ff
#define VIOLET 0xffb58cff

static bool enabled, wants_depth;
static bool waiting, leaving;      /* for the ball to leave after the stroke */
static float launch;
static uint8_t launch_seat;
static double launch_from[3];
static unsigned spawned;           /* by the current frame, for the log */

static void Burst(KdcParticleKind kind, unsigned count, const double at[3], double up, double spread,
                  double speed, double lift, double size, unsigned life, const uint32_t *colors,
                  unsigned color_count)
{
    KdcParticlesEmit(&(KdcBurst){kind, count, at[0], at[1], at[2] + up, spread, speed, lift, size, life,
                                 colors, color_count});
    spawned += count;
}

void KdcGameBall(unsigned seat, double at[3])
{
    const unsigned player = seat * 2;
    at[0] = (int16_t)KdcReadWord(g_ram, PLAYER_X_FRACTION + 4 + player) +
            KdcReadWord(g_ram, PLAYER_X_FRACTION + player) / 65536.0;
    at[1] = (int16_t)KdcReadWord(g_ram, PLAYER_Y_FRACTION + 4 + player) +
            KdcReadWord(g_ram, PLAYER_Y_FRACTION + player) / 65536.0;
    at[2] = ((int16_t)KdcReadWord(g_ram, PLAYER_Z_LEVEL + player) * 65536.0 +
             KdcReadWord(g_ram, PLAYER_Z_FRACTION + player)) / 23170.0;
}

bool KdcProjectToPicture(double u, double v, double z, int width, int height,
                         double alpha, double *sx, double *sy)
{
    if (KdcOrbitComposing())
        return KdcOrbitProjectPoint(u, v, z, width, height, alpha, sx, sy);
    /* Native fallback: the original isometric projection minus live scroll. */
    if (!g_snes || !g_snes->cart || !g_snes->ppu) return false;
    KdcCourseGeometry geometry;
    if (!KdcCourseGeometryInit(&geometry, g_ram, 0x20000, g_snes->cart->rom,
                               g_snes->cart->romImageSize))
        return false;
    double px, py;
    KdcCourseGeometryProject(&geometry, u, v, z, &px, &py);
    double cx = KdcCourseScroll(g_snes->ppu->hScroll[0], KdcReadWord(g_ram, SCREEN_LEFT)) + 128;
    double cy = KdcCourseScroll(g_snes->ppu->vScroll[0], KdcReadWord(g_ram, SCREEN_TOP)) + 113;
    *sx = px - cx + width / 2.0;
    *sy = py - cy + 113;
    return true;
}

static void Happened(KdcHapticEvent event, uint8_t seat, float intensity)
{
    if (!enabled) return;
    double at[3];
    KdcGameBall(seat, at);
    const double hard = 0.35 + 0.65 * intensity;
    const unsigned before = spawned;
    switch (event) {
    case KDC_HAPTIC_PUTT_LAUNCH:
        /* The stroke is chosen now, and the ball leaves a little later. */
        if (!leaving) {
            launch = intensity;
            launch_seat = seat;
            for (unsigned k = 0; k < 3; ++k) launch_from[k] = at[k];
            waiting = true;
            return;
        }
        Burst(KDC_PARTICLE_PUFF, (unsigned)(4 + 6 * intensity), at, 0.2, 0.12, 0.045 * hard, 0.03, 11, 22,
              COLORS(DUST, WHITE));
        if (intensity > 0.6f)
            Burst(KDC_PARTICLE_RING, 1, at, 0.05, 0, 0, 0, 13, 20, COLORS(WHITE));
        break;
    case KDC_HAPTIC_WALL_BOUNCE:
        Burst(KDC_PARTICLE_SPARK, (unsigned)(4 + 8 * intensity), at, 0.5, 0.1, 0.09 * hard, 0.10 * hard, 9, 18,
              COLORS(CREAM, GOLD));
        break;
    case KDC_HAPTIC_BUMPER_BOUNCE:
        Burst(KDC_PARTICLE_RING, 1, at, 0.3, 0, 0, 0, 12, 16, COLORS(PINK));
        Burst(KDC_PARTICLE_SPARK, 12, at, 0.5, 0.1, 0.12, 0.14, 11, 22, COLORS(WHITE, PINK, GOLD));
        break;
    case KDC_HAPTIC_LANDING:
        Burst(KDC_PARTICLE_PUFF, (unsigned)(5 + 7 * intensity), at, 0.1, 0.18, 0.06 * hard, 0.015, 10, 24,
              COLORS(DUST, WHITE));
        break;
    case KDC_HAPTIC_BALL_HIT:
        if (seat) return;          /* told once for each */
        Burst(KDC_PARTICLE_SPARK, 14, at, 0.5, 0.15, 0.12, 0.12, 12, 22, COLORS(WHITE, GOLD, PINK));
        break;
    case KDC_HAPTIC_ENEMY_HIT:
        Burst(KDC_PARTICLE_RING, 1, at, 0.4, 0, 0, 0, 14, 18, COLORS(WHITE));
        Burst(KDC_PARTICLE_STAR, 8, at, 0.6, 0.15, 0.10, 0.20, 11, 40, COLORS(GOLD, CREAM));
        Burst(KDC_PARTICLE_PUFF, 6, at, 0.3, 0.2, 0.05, 0.03, 13, 24, COLORS(WHITE, DUST));
        break;
    case KDC_HAPTIC_STAR_COLLECT:
        Burst(KDC_PARTICLE_STAR, 6, at, 0.6, 0.1, 0.07, 0.17, 9, 36, COLORS(GOLD, WHITE));
        Burst(KDC_PARTICLE_SPARK, 8, at, 0.6, 0.2, 0.05, 0.12, 9, 26, COLORS(CREAM, GOLD));
        break;
    case KDC_HAPTIC_ABILITY_SPARK:
        Burst(KDC_PARTICLE_SPARK, 18, at, 0.6, 0.3, 0.14, 0.10, 13, 20, COLORS(WHITE, SEA, 0xfffff27a));
        break;
    case KDC_HAPTIC_ABILITY_FIREBALL:
        Burst(KDC_PARTICLE_SPARK, 14, at, 0.5, 0.2, 0.09, 0.12, 13, 26, COLORS(ORANGE, GOLD, 0xffff5a2a));
        Burst(KDC_PARTICLE_PUFF, 6, at, 0.4, 0.2, 0.05, 0.04, 12, 26, COLORS(0xff8a7a70, ORANGE));
        break;
    case KDC_HAPTIC_ABILITY_STONE_SLAM:
        Burst(KDC_PARTICLE_RING, 1, at, 0.05, 0, 0, 0, 22, 24, COLORS(DUST));
        Burst(KDC_PARTICLE_PUFF, 14, at, 0.1, 0.3, 0.12, 0.02, 15, 32, COLORS(DUST, 0xffb9a48a));
        break;
    case KDC_HAPTIC_ABILITY_TORNADO_TICK:
        Burst(KDC_PARTICLE_PUFF, 4, at, 0.1, 0.35, 0.05, 0.08, 9, 22, COLORS(WHITE, 0xffc9f5d9));
        break;
    case KDC_HAPTIC_WATER_SPLASH:
        Burst(KDC_PARTICLE_DROP, 22, at, 0.2, 0.15, 0.08, 0.34, 6, 44, COLORS(WHITE, SEA, SKY_BLUE));
        Burst(KDC_PARTICLE_RING, 2, at, 0.05, 0, 0, 0, 18, 34, COLORS(WHITE, SEA));
        break;
    case KDC_HAPTIC_OOB_FALL:
        Burst(KDC_PARTICLE_PUFF, 8, at, 0.5, 0.25, 0.04, 0.08, 14, 30, COLORS(WHITE));
        break;
    case KDC_HAPTIC_HOLE_IN_ONE:
        Burst(KDC_PARTICLE_CONFETTI, 90, at, 1, 0.4, 0.17, 0.42, 7, 170,
              COLORS(PINK, GOLD, MINT, SKY_BLUE, VIOLET, WHITE));
        Burst(KDC_PARTICLE_STAR, 14, at, 0.8, 0.2, 0.13, 0.30, 14, 64, COLORS(GOLD, CREAM));
        /* fall through */
    case KDC_HAPTIC_CUP_SINK:
        Burst(KDC_PARTICLE_RING, 1, at, 0.05, 0, 0, 0, 18, 30, COLORS(GOLD));
        Burst(KDC_PARTICLE_STAR, 8, at, 0.6, 0.15, 0.08, 0.24, 11, 50, COLORS(GOLD, WHITE, PINK));
        Burst(KDC_PARTICLE_CONFETTI, 26, at, 0.8, 0.2, 0.10, 0.30, 6, 110,
              COLORS(PINK, GOLD, MINT, SKY_BLUE, VIOLET));
        break;
    default:
        Burst(KDC_PARTICLE_SPARK, 8, at, 0.5, 0.2, 0.08, 0.10, 10, 22, COLORS(WHITE, GOLD));
    }
    static const char *path;
    static bool asked;
    if (!asked) { path = getenv("KDC_PARTICLE_LOG"); asked = true; }
    FILE *file = path && *path ? fopen(path, "a") : NULL;
    if (!file) return;
    fprintf(file, "{\"frame\": %d, \"event\": \"%s\", \"player\": %u, \"spawned\": %u}\n", snes_frame_counter,
            KdcHapticsName(event), seat + 1u, spawned - before);
    fclose(file);
}

/* What a ball throws up as it goes. */
static void Rolling(void)
{
    if (!KdcReadWord(g_ram, SHOT_STARTED) || snes_frame_counter % 4) return;
    const unsigned player = KdcReadWord(g_ram, TURN_PLAYER);
    if (player > 2 || (player & 1)) return;
    static double places[2][3];
    double *last = places[player / 2], at[3];
    KdcGameBall(player / 2, at);
    const double way = fabs(at[0] - last[0]) + fabs(at[1] - last[1]), fall = fabs(at[2] - last[2]);
    for (unsigned k = 0; k < 3; ++k) last[k] = at[k];
    if (way < 0.10 || way > 4 || fall > 0.5) return;
    const KdcMaterial floor = KdcMaterialOfKind(KdcReadWord(g_ram, PLAYER_FLOOR_KIND + player) & 255);
    if (floor == KDC_MATERIAL_SAND)
        Burst(KDC_PARTICLE_PUFF, 2, at, 0.05, 0.1, 0.02, 0.03, 9, 26, COLORS(SAND_COLOR));
    else if (floor == KDC_MATERIAL_WATER)
        Burst(KDC_PARTICLE_DROP, 2, at, 0.1, 0.1, 0.04, 0.13, 4, 20, COLORS(WHITE, SEA));
}

void KdcGameEffectsInitialize(void) { KdcHapticsSetObserver(Happened); }

bool KdcGameEffectsAny(void)
{
    const KdcSettings *s = KdcSettingsCurrent();
    return s->lighting || s->contact_shadows || s->sky || s->particles || s->trail || s->props_3d ||
        wants_depth;
}

void KdcGameEffectsConfigure(bool depth)
{
    wants_depth = depth;
    const KdcSettings *settings = KdcSettingsCurrent();
    KdcGameModelsFollow(settings);
    enabled = settings->particles != 0;
    if (!enabled) waiting = false;
    KdcOrbitConfigureEffects(&(KdcCourseEffects){
        .lighting = settings->lighting,
        .contact_shadows = settings->contact_shadows,
        .sky = settings->sky,
        .particles = enabled,
        .trail = settings->trail,
        .props = settings->props_3d,
        .depth = depth,
    });
}

void KdcGameEffectsFrameEnd(void)
{
    /* For tools/benchmark_hd.py --celebrate: the largest burst of the game, once a second. */
    static int celebrate = -1;
    if (celebrate < 0) celebrate = getenv("KDC_PARTICLE_CELEBRATE") != NULL;
    if (celebrate && snes_frame_counter % 60 == 0) Happened(KDC_HAPTIC_HOLE_IN_ONE, 0, 1);
    if (enabled && waiting) {
        double at[3];
        KdcGameBall(launch_seat, at);
        const double way = fabs(at[0] - launch_from[0]) + fabs(at[1] - launch_from[1]) +
                           fabs(at[2] - launch_from[2]);
        if (way > 4) waiting = false;  /* another hole or a loaded state, not a stroke */
        else if (way > 0.02) {
            waiting = false;
            leaving = true;
            Happened(KDC_HAPTIC_PUTT_LAUNCH, launch_seat, launch);
            leaving = false;
        }
    }
    if (enabled) Rolling();
    KdcOrbitStepEffects();
}

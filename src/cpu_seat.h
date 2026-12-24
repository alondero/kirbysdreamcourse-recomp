#ifndef KDC_CPU_SEAT_H
#define KDC_CPU_SEAT_H

/* The hands of the CPU opponent: they play a chosen shot through player two's ordinary
 * controls. A seat works on the work RAM it is given, so the same code plays the shot in
 * the running game and, to plan it, off-screen. */

#include <stdbool.h>
#include <stdint.h>

typedef struct { unsigned angle, loft, spin_x, spin_y, power; } KdcCpuShot;
typedef struct { double x, y, z; } KdcCpuPoint;

/* The cups, and the enemies and stars that player two does not own yet. */
enum { KDC_CPU_TARGETS = 32 };
typedef struct {
    unsigned count;
    bool open;                                   /* there is a cup */
    KdcCpuPoint at[KDC_CPU_TARGETS];
    bool cup[KDC_CPU_TARGETS], gives_ability[KDC_CPU_TARGETS];
} KdcCpuTargets;

typedef enum { KDC_SEAT_IDLE, KDC_SEAT_THINK, KDC_SEAT_AIM, KDC_SEAT_SETTLE, KDC_SEAT_SPIN,
               KDC_SEAT_POWER, KDC_SEAT_FLIGHT } KdcCpuPhase;
typedef enum {
    KDC_PRESS_NEVER,
    KDC_PRESS_RULES,                             /* when the ball's path calls for it */
    KDC_PRESS_AT,                                /* in frame `press_frame` of the flight */
} KdcCpuPress;

typedef struct {
    unsigned difficulty;
    KdcCpuPhase phase;
    bool planned;                                /* `shot` and `press` are decided */
    unsigned thought, think_frames;              /* it aims after exactly this many frames */
    KdcCpuShot shot;
    int spin_slip, power_slip;
    KdcCpuPress press;
    unsigned press_frame;
    bool applied;
    unsigned settle, tap, last_pad;
    unsigned flight_frames, cooldown;            /* the game's frames while player two's ball moves */
    unsigned flight_pad;                         /* held while the game is late */
} KdcCpuSeat;

static inline unsigned KdcCpuWord(const uint8_t *r, unsigned a)
{ return r[a] | (unsigned)r[a + 1] << 8; }
static inline void KdcCpuPut(uint8_t *r, unsigned a, unsigned v)
{ r[a] = (uint8_t)v; r[a + 1] = (uint8_t)(v >> 8); }
static inline double KdcCpuFixed(const uint8_t *r, unsigned lo, unsigned hi)
{ return (int16_t)KdcCpuWord(r, hi) + KdcCpuWord(r, lo) / 65536.0; }

/* Flat ground slows a roll by about this much a step. */
#define KDC_CPU_DECEL 0.0016

void KdcCpuCollectTargets(const uint8_t *ram, KdcCpuTargets *targets);

/* Player two is on turn in a match, not in a demo. */
bool KdcCpuOwnTurn(const uint8_t *ram);
/* The PCs, in banks $00-$07, at which KdcCpuSeatObserve wants to run. */
enum { KDC_CPU_SEAT_SITES = 5 };
extern const uint32_t kdc_cpu_seat_sites[KDC_CPU_SEAT_SITES];
void KdcCpuSeatObserve(KdcCpuSeat *seat, uint8_t *ram, uint32_t pc);
/* The buttons (SNES_PAD_*) for the coming frame. */
unsigned KdcCpuSeatPad(KdcCpuSeat *seat, const uint8_t *ram);
/* The ball on turn is one that an ability could act on, or acts on. */
bool KdcCpuAbilityUsable(const uint8_t *ram);
/* What KDC_PRESS_RULES would then hold; `flight_frame` spaces out steering. */
unsigned KdcCpuRulesPad(unsigned difficulty, unsigned flight_frame, const uint8_t *ram);

#endif

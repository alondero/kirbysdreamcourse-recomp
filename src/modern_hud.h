#ifndef KDC_MODERN_HUD_H
#define KDC_MODERN_HUD_H

#include "window_ui.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The status bar, the shot panel and a map of the hole, drawn at the window's resolution.
 * docs/modern-hud.md.
 *
 * modern_hud_state.c reads work RAM and never writes it; modern_hud_draw.c lays the parts out and
 * paints them; course_hud.c and course_sprites.c leave out what they replace. */

enum { KDC_HUD_FOES = 16, KDC_HUD_MAP_CELLS = 0x800 };

typedef struct {
    int energy, energy_max, lives, stars, hole_stars;
    unsigned ability;                  /* of decomp_shot_state.h; 0 is none */
    int seconds;                       /* left of the UFO's flight, as the original counts; -1: none */
    bool ability_spent, turn, rolling, hurt, won;
    bool present;                      /* its ball lies on the course */
    float x, y;                        /* cells */
} KdcHudPlayer;

typedef struct { float x, y; bool star; } KdcHudFoe;

typedef struct {
    bool active;                       /* false: the original screens have the stage */
    float opacity;                     /* follows the fades of the game */
    bool versus, open_cup;
    bool leaving;                      /* the star flies off with a player: the original's bar goes too */
    int course, hole, shot, turn;      /* counted from 1; turn: 0 or 1 */
    KdcHudPlayer player[2];
    /* The shot panel: spin while it is chosen, then the power. */
    bool panel, power_on, power_set;
    float power, power_max;            /* of 63 */
    float spin_side, spin_ahead;       /* -1 to 1: where the ball is hit, right and up positive */
    float spin_chosen;                 /* the mark for the chosen point ahead */
    int foes;
    KdcHudFoe foe[KDC_HUD_FOES];
    float cup_x, cup_y;
} KdcHudSnapshot;

/* What the original screens draw in BG3 over the scenery. */
typedef enum { KDC_NATIVE_NONE, KDC_NATIVE_STATUS, KDC_NATIVE_WINDOW } KdcNativePanel;
KdcNativePanel KdcNativePanelOf(const uint16_t *bg3_map, const uint8_t *ram);

/* `course`: the registers show a course. `brightness`: 0 to 15. */
void KdcHudCapture(const uint8_t *ram, bool course, KdcNativePanel panel, int brightness,
                   KdcHudSnapshot *out);
/* Between two frames of the game. What is not a quantity is as in `to`. */
void KdcHudBetween(const KdcHudSnapshot *from, const KdcHudSnapshot *to, double alpha,
                   KdcHudSnapshot *out);

/* ---- Layout and drawing ---- */
typedef enum {
    KDC_HUD_HOLE, KDC_HUD_CARD_1, KDC_HUD_CARD_2, KDC_HUD_MAP, KDC_HUD_METER, KDC_HUD_PARTS
} KdcHudPart;
typedef struct { KdcUiBox box[KDC_HUD_PARTS]; bool shown[KDC_HUD_PARTS]; float unit; } KdcHudLayout;
/* `map_w`, `map_h`: size of the course in cells; 0 leaves the map out. */
void KdcHudArrange(const KdcHudSnapshot *hud, const KdcUi *ui, int scale_percent, int map_w, int map_h,
                   KdcHudLayout *out);

typedef struct {
    bool numbers;                      /* the power as a number too */
    bool recording;                    /* a red light at the hole */
    int scale;                         /* percent */
    const char *name[2];
    uint32_t color[2];                 /* 0xRRGGBB */
    int character[2];
    /* The course: material and height from 0 to 1 per cell; `revision` changes with them. */
    int map_w, map_h;                  /* 0: no map */
    const uint8_t *map_material;       /* KdcMaterial; 0xff for nothing */
    const float *map_height;
    uint64_t map_revision;
    const uint8_t *rom;                /* the verified cartridge, for the portraits; may be NULL */
    size_t rom_size;
    float last_power[2];               /* of the last shot, 0 to 1; negative: none */
} KdcHudStyle;
void KdcHudPaint(const KdcUi *ui, const KdcHudSnapshot *hud, const KdcHudStyle *style);

/* ---- The game's side (modern_hud_host.c) ---- */
struct Ppu;
/* Before a frame is drawn. True: the original status bar and shot panel are to be left out. */
bool KdcModernHudFrame(const struct Ppu *ppu, const uint8_t *ram);
/* Over the window. Nothing when it is off, or when `hide` was asked for. */
void KdcModernHudDraw(const KdcUi *ui);
void KdcModernHudHide(bool hide);      /* photo mode, flyover; it fades back in */
void KdcModernHudReset(void);
bool KdcModernHudActive(void);         /* it has the stage, shown or hidden for a while */
/* How many parts the last KdcModernHudDraw showed, for tests. */
int KdcModernHudWidgets(void);

#endif

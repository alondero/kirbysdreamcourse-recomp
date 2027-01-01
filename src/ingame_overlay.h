#ifndef KDC_INGAME_OVERLAY_H
#define KDC_INGAME_OVERLAY_H

#include "window_screens.h"

#include <stdbool.h>

/* The menu over the running game: quick actions, and the settings that matter while playing.
 * It stands in a drawer at the left, so that the course shows what a setting changes. */
extern const KdcScreen kKdcOverlay;

/* What the menu needs from the game and the host, so that it can be tested without either. */
typedef struct {
    /* Quick actions. NULL when there is no such thing here; `why_not` tells in a few words why
     * it is not possible right now, or returns NULL. */
    void (*retry)(void);
    const char *(*retry_why_not)(void);
    void (*photo)(void);
    const char *(*photo_why_not)(void);
    void (*replays)(void);
    const char *(*replays_why_not)(void);
    void (*career)(void);
    void (*daily)(void);
    const char *(*daily_why_not)(void);
    void (*community)(void);
    const char *(*community_why_not)(void);
    void (*states)(void);
    void (*rewind)(void);
    void (*launcher)(void);
    void (*title)(void);
    void (*quit)(void);
    /* Settings of the host. */
    bool (*widescreen)(void);
    void (*set_widescreen)(bool on);
    int (*volume)(void);
    void (*set_volume)(int percent);
    bool (*fullscreen)(void);
    void (*set_fullscreen)(bool on);
    /* Display shaders: how many, the name of one, which one is in use (0 is none). */
    int (*shaders)(void);
    const char *(*shader_name)(int index);
    int (*shader)(void);
    void (*set_shader)(int index);
    /* Something changed that the frozen picture should show, and once at the end: write it. */
    void (*changed)(void);
    void (*save)(void);
    /* Does what was changed need a restart, which follows when the menu closes? */
    bool (*restarts)(void);
    /* One line under the title: where the player is. */
    void (*where)(char *text, int size);
} KdcOverlayGame;
void KdcOverlayConnect(const KdcOverlayGame *game);

/* For tests: the state of the selection. */
typedef struct { int tab, tabs, row, rows; const char *label; char value[48]; bool enabled; } KdcOverlayView;
KdcOverlayView KdcOverlayCurrentView(void);

#endif

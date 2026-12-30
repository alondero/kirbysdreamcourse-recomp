#ifndef KDC_GAME_HAPTICS_H
#define KDC_GAME_HAPTICS_H

/* Which events of the shot are felt, by whom, and how strongly. docs/haptics.md. */
void KdcGameHapticsInitialize(void);
/* Before each presented frame: settings, and whether anything may be felt now. */
void KdcGameHapticsConfigure(void);
void KdcGameHapticsFrameEnd(void);

#endif

#ifndef KDC_REPLAY_H
#define KDC_REPLAY_H

/* Runtime replay recording, playback, browsing, sharing and the Practice
 * ghost. The container itself lives in replay_format.h; this module owns
 * the live hooks. See docs/replays.md. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Parses and removes the replay CLI flags. Returns 0 to continue, or a
 * process exit code when --replay-list or a validation error ends startup. */
int KdcReplayParseArgs(int *argc, char **argv);

/* Supplies the expected USA ROM hash once known (defaults to the build's
 * SNESRECOMP_ROM_EXPECTED_SHA256). */
void KdcReplaySetRomInfo(const char *usa_rom_sha256_hex);
void KdcReplayInitialize(void);
void KdcReplaySessionReset(void);
void KdcReplayStateLoaded(void);
void KdcReplayShutdown(void);

/* True only during the module's own snapshot save/load calls. */
bool KdcReplaySnapshotActive(void);
/* True while a replay checkpoint is being restored. */
bool KdcReplayLoadingSnapshot(void);

/* Desktop keyboard shortcuts, sampled once per presentation frame. */
void KdcReplayHostSample(void);
/* A quick retry put the hole's start back: record the new attempt instead. */
void KdcReplayHoleRestarted(void);

/* Frame boundary hooks. KdcReplayFrameBegin returns false to freeze the
 * guest this frame (paused playback, finished/mismatched playback, modal
 * browser mid-hole). *handled_practice is set when the replay owns inputs
 * so the practice/CPU input passes are skipped. */
bool KdcReplayFrameBegin(uint32_t *inputs, bool *handled_practice);
void KdcReplayRecordInput(uint32_t inputs);
void KdcReplayFrameEnd(void);
/* 2 or 3 while playback runs at 2x/3x; 1 otherwise. */
int KdcReplayPlaybackSpeed(void);

void KdcReplayOpenBrowser(bool over_title);
bool KdcReplayBrowserOpen(void);
bool KdcReplayIsPlaying(void);
bool KdcReplayIsRecording(void);
void KdcReplayToggleRecord(void);
void KdcReplayToggleGhost(void);
bool KdcReplayGhostVisible(void);
bool KdcReplayOverlayVisible(void);
/* A still is wanted of the frame about to be shown. */
bool KdcReplayStillDue(void);
/* The recording badge is all there is to draw. */
bool KdcReplayOnlyRecording(void);
void KdcReplayCaptureStillIfPending(const uint8_t *argb, size_t pitch,
                                    int width, int height, unsigned scale);

#endif /* KDC_REPLAY_H */

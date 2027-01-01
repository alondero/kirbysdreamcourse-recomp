/* See progress_save.h and docs/casual-rules.md. */
#include "progress_save.h"

#include "common_rtl.h"
#include "snes_osd.h"

#include <stdio.h>
#include <string.h>

/* The game writes its progress over several frames; it is taken once it rests. */
enum { SETTLE_FRAMES = 60, RETRY_FRAMES = 1800, BATTERY_BYTES = 8192 };

static uint8_t seen[BATTERY_BYTES];    /* as of the last frame */
static uint8_t kept[BATTERY_BYTES];    /* what needs no writing */
static char root[96];                  /* where that was */
static bool known;
static int wait;                       /* frames until it is written, 0: nothing to write */

void KdcProgressStateLoaded(void) { known = false; }

void KdcProgressFrame(bool own)
{
    if (!own || !g_sram || g_sram_size != BATTERY_BYTES) {
        known = false;
        return;
    }
    if (!known || strcmp(root, RtlSaveRoot())) {
        memcpy(seen, g_sram, sizeof(seen));
        memcpy(kept, g_sram, sizeof(kept));
        snprintf(root, sizeof(root), "%s", RtlSaveRoot());
        known = true;
        wait = 0;
        return;
    }
    if (memcmp(seen, g_sram, sizeof(seen))) {
        memcpy(seen, g_sram, sizeof(seen));
        wait = memcmp(seen, kept, sizeof(seen)) ? SETTLE_FRAMES : 0;
        return;
    }
    if (!wait || --wait) return;
    if (RtlWriteSram()) {
        memcpy(kept, seen, sizeof(kept));
    } else {
        fputs("Progress: could not be saved, trying again later\n", stderr);
        snes_osd_push("Your progress could not be saved. Check the free space.", 4000);
        wait = RETRY_FRAMES;
    }
}

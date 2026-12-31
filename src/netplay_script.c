/* See netplay_script.h. */
#include "netplay_script.h"

#include "aim_modern_input.h"

#if defined(SNES_HAS_LOBBY_CLIENT) && defined(KDC_EXPERIMENTAL_STATE)
#include "common_rtl.h"
#include "crc32.h"
#include "decomp_scene_memory.h"
#include "desktop/sdl_compat.h"
#include "snes_netplay.h"
#include "snes_netplay_rb.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

enum { PRESSES = 1024, FRAMES = 40000, WRAM = 0x20000, LINGER = 120, HALT_AHEAD = 60 };

typedef struct { uint32_t first, last; unsigned pad; } Press;
typedef struct { uint32_t hash; uint8_t course, hole; } Frame;

static Press presses[PRESSES];
static unsigned press_count;
static uint32_t stop;
static Frame *frames;

static bool Active(void)
{
    static bool loaded;
    if (loaded) return frames != NULL;
    loaded = true;
    const char *path = getenv("KDC_NETPLAY_SCRIPT");
    FILE *in = path && *path ? fopen(path, "r") : NULL;
    if (!in) return false;
    char line[96];
    while (fgets(line, sizeof(line), in)) {
        Press press;
        if (sscanf(line, "stop %u", &stop) == 1) continue;
        if (press_count < PRESSES && sscanf(line, "%u %u %x", &press.first, &press.last, &press.pad) == 3)
            presses[press_count++] = press;
    }
    fclose(in);
    if (stop && stop < FRAMES) frames = calloc(FRAMES, sizeof(*frames));
    return frames != NULL;
}

static void Finish(void)
{
    FILE *out = fopen("netplay-frames.txt", "w");
    for (uint32_t i = 1; out && i <= stop; ++i)
        fprintf(out, "%u %08x %u %u\n", i, (unsigned)frames[i].hash, frames[i].course, frames[i].hole);
    if (out) {
        fprintf(out, "desyncs %u corrected %llu\n", (unsigned)snes_netplay_rb_desync_count(),
                (unsigned long long)snes_netplay_rb_resim_ticks());
        fclose(out);
    }
    out = fopen("netplay-wram.bin", "wb");
    if (out) {
        fwrite(g_ram, 1, WRAM, out);
        fclose(out);
    }
}

uint16_t KdcNetplayScriptPad(unsigned player, uint16_t pad)
{
    if (!Active()) return KdcAimInputNetplay(player, pad);
    static unsigned settled;
    static bool held;
    const uint32_t tick = snes_netplay_sim_tick();
    /* A halt that is set makes the games wait for each other instead of predicting. */
    if (!held && tick + HALT_AHEAD >= stop) {
        snes_netplay_rb_set_hold(stop);
        held = true;
    }
    if (settled || snes_netplay_rb_hold_settled()) {
        /* The other game may still need this one's packets. */
        if (!settled) Finish();
        if (++settled == LINGER) {
            SDL_Event event = {.type = SDL_QUIT};
            SDL_PushEvent(&event);
        }
    }
    unsigned out = 0;
    for (unsigned i = 0; i < press_count; ++i)
        if (tick >= presses[i].first && tick <= presses[i].last) out |= presses[i].pad;
    return (uint16_t)out;
}

void KdcNetplayScriptFrame(uint32_t frame)
{
    if (!Active() || frame >= FRAMES) return;
    frames[frame] = (Frame){crc32_final(crc32_update(CRC32_INIT, g_ram, WRAM)), g_ram[COURSE], g_ram[HOLE]};
}
#else
uint16_t KdcNetplayScriptPad(unsigned player, uint16_t pad) { return KdcAimInputNetplay(player, pad); }
void KdcNetplayScriptFrame(uint32_t frame) { (void)frame; }
#endif

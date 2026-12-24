#include "cpu_preview.h"
#include "common_rtl.h"
#include "offscreen.h"
#include "snes/interp_bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WRAM_SIZE = KDC_OFFSCREEN_RAM, PREVIEW = 0x81a9b8,
       POINT_COUNT = 0x6aee, POINTS = 0xb746, POINTS_END = 0xcf46 };

static uint8_t *native_ram, *bridge_ram, *snapshot;
static size_t snapshot_capacity;
static bool planning;
static unsigned bridge_horizon, checked, matched;

bool KdcCpuPlanning(void) { return planning; }
const char *KdcCpuSnapshotIdentity(const char *identity) { return planning ? NULL : identity; }
void KdcCpuPreviewObserve(uint8_t *r)
{
    if (planning && !KdcCpuWord(r, 0x6ad6)) KdcCpuPut(r, 0x6ad2, bridge_horizon);
}

static bool Flag(const char *name)
{
    const char *v = getenv(name);
    return v && !strcmp(v, "1");
}
static uint8_t *Allocate(size_t size)
{
    uint8_t *p = malloc(size);
    if (!p) { fputs("CPU planner: out of memory\n", stderr); abort(); }
    return p;
}

static void Choose(uint8_t *r, const KdcCpuShot *s, unsigned bounces)
{
    KdcCpuPut(r, 0xd9b4, s->angle);
    KdcCpuPut(r, 0xd9b6, s->loft);
    KdcCpuPut(r, 0xd9b8, s->spin_x);
    KdcCpuPut(r, 0xd9ba, s->spin_y);
    KdcCpuPut(r, 0x6ad6, s->loft ? 2 : 0);
    KdcCpuPut(r, 0x6ad8, s->loft ? 0 : 1);
    KdcCpuPut(r, 0x6b3c, s->power); /* The guide takes its power from here. */
    KdcCpuPut(r, 0x6ace, bounces);  /* A patient player's full lofted guide. */
}

static const uint8_t *Native(const CpuState *regs, const uint8_t *image, const KdcCpuShot *shot,
                             unsigned horizon, unsigned bounces)
{
    KdcOffscreen console;
    if (!native_ram) native_ram = Allocate(WRAM_SIZE);
    KdcOffscreenBegin(&console, native_ram, regs, image, PREVIEW);
    Choose(native_ram, shot, bounces);
    console.horizon = (uint16_t)horizon;
    return KdcOffscreenCall(&console) ? native_ram : NULL;
}

/* The original code, in the running game's own memory: the snapshot takes it all back. */
static const uint8_t *Bridge(const CpuState *regs, const uint8_t *image, const KdcCpuShot *shot,
                             unsigned horizon, unsigned bounces)
{
    if (!bridge_ram) {
        bridge_ram = Allocate(WRAM_SIZE);
        snapshot_capacity = RtlRollbackSnapshotBound();
        snapshot = Allocate(snapshot_capacity);
    }
    planning = true;
    bridge_horizon = horizon;
    const size_t size = RtlRollbackSaveToMemory(snapshot, snapshot_capacity);
    if (!size) { fputs("CPU planner: snapshot unavailable\n", stderr); abort(); }
    memcpy(g_cpu.ram, image, WRAM_SIZE);
    Choose(g_cpu.ram, shot, bounces);
    CpuState cpu = *regs;
    cpu.ram = g_cpu.ram;
    const bool ok = interp_bridge_run(&cpu, PREVIEW) == 1;
    memcpy(bridge_ram, g_cpu.ram, WRAM_SIZE);
    const bool restored = RtlRollbackLoadFromMemory(snapshot, size);
    planning = false;
    /* A failed restore would leave preview scratch in live guest state. */
    if (!restored) { fputs("CPU planner: rollback failed\n", stderr); abort(); }
    return ok ? bridge_ram : NULL;
}

const uint8_t *KdcCpuPreview(const CpuState *regs, const uint8_t *image, const KdcCpuShot *shot,
                             unsigned horizon, unsigned bounces)
{
    static int bridge = -1, verify;
    if (bridge < 0) {
        bridge = Flag("KDC_CPU_PREVIEW_BRIDGE");
        verify = Flag("KDC_CPU_PREVIEW_VERIFY");
    }
    if (bridge) return Bridge(regs, image, shot, horizon, bounces);
    const uint8_t *path = Native(regs, image, shot, horizon, bounces);
    if (verify) {
        const uint8_t *oracle = Bridge(regs, image, shot, horizon, bounces);
        ++checked;
        if (!path == !oracle && (!path ||
            (!memcmp(path + POINT_COUNT, oracle + POINT_COUNT, 2) &&
             !memcmp(path + POINTS, oracle + POINTS, POINTS_END - POINTS)))) ++matched;
        else fprintf(stderr, "CPU verify MISMATCH: angle %u loft %u spin %u/%u power %u\n",
                     shot->angle, shot->loft, shot->spin_x, shot->spin_y, shot->power);
    }
    return path;
}

void KdcCpuPreviewReport(void)
{
    if (checked)
        fprintf(stderr, "CPU verify: %u/%u candidates matched oracle ($6AEE + $B746..$CF45), "
                "mismatches=%u\n", matched, checked, checked - matched);
    checked = matched = 0;
}

/* The interpreter of the framework enters recovered C as in the game: the real
 * interp_bridge.c, src/recovered_entries.c, src/scene_entries.c and every unit.
 *
 * Each case starts at a PC that is no entry, or is one that only a return reaches,
 * and runs up to its routine's return. First the original bytes run alone. Then the
 * entries are installed and the case runs again: once through, and once for every
 * instruction at which a frame's deadline can end C, continuing where it says. Each
 * run must return to the same place with the same machine and clocks.
 *
 * The ROM is the first argument; no ROM bytes are embedded here. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beam_frame_driver.h"
#include "apu.h"
#include "cpu_state.h"
#include "decomp_guest.h"
#include "flow_points.h"
#include "haptic_points.h"
#include "interp_bridge.h"
#include "recovered_entries.h"
#include "sa1.h"
#include "snes.h"
#include "snes_cycles.h"

enum { WRAM_SIZE = 0x20000, ROM_SIZE = 0x100000, STACK = 0x1d80, TASK_PAGE = 0x1e00, FLAG = 0x1f00, BACK_AT = 0x9000 };

typedef struct Machine {
    uint8_t wram[WRAM_SIZE];
    CpuState cpu;
} Machine;
static Machine g_m;
static uint8_t g_rom[ROM_SIZE];

typedef struct Case {
    const char *name;
    uint32_t pc;
    uint8_t frame_size, p;
    uint16_t a, x;
    int saved_x;                 /* pushed above the return frame; -1: nothing */
    uint32_t enters[3];          /* entries whose C has to run */
    uint8_t count;               /* at $40 of the direct page; 0: 2, a row of the handicap grid */
} Case;
static const Case kCases[] = {
    { "JSR to a routine that ends in KdcHleGridPaint", 0x83debc, 2, 0x00, 3, 0x0c00, -1, { 0x83def0 } },
    { "the routine around it", 0x83deb7, 2, 0x00, 0, 0, -1, { 0x83deb7, 0x83def0 } },
    { "wait in a loop with 8-bit A", 0x81d985, 2, CPU_P_M, 0x1234, 0, 0x37, { 0x81d985 } },
    { "indirect call with 8-bit A", 0x809ad7, 2, CPU_P_M, 0x1234, 0, -1, { 0x809ad7 } },
    { "last random place with 8-bit A and X", 0x808f17, 3, CPU_P_M | CPU_P_X, 0x1234, 0x56, -1, { 0x808f17 } },
    { "last of 256 random places", 0x808f28, 3, CPU_P_M | CPU_P_X, 0x1234, 0x56, -1, { 0x808f28 }, 0xff },
};

/* ---- The machine ---- */

CpuState g_cpu;
static Snes s_snes;
Snes *g_snes = &s_snes;
uint8 g_memsel;
int snes_frame_counter, g_interp_apu_driving, g_recomp_stack_top;
uint64_t g_apu_pace_cycles_estimate, g_apu_last_sync_master;
uint16_t g_cpu_entry_s[64];
const char *g_last_recomp_func = "";
void (*g_interp_recent_dump_hook)(int n, FILE *out);

static uint8_t *at(uint8_t bank, uint16_t addr) {
    if (bank == 0x7e || bank == 0x7f) return &g_m.wram[(uint32_t)(bank & 1) << 16 | addr];
    if (addr < 0x2000 && !(bank & 0x40)) return &g_m.wram[addr];
    if (addr >= 0x8000) return &g_rom[((uint32_t)(bank & 0x7f) << 15 | (addr & 0x7fff)) % ROM_SIZE];
    return NULL;                 /* registers: read 0 */
}
uint8 cpu_read8(CpuState *cpu, uint8 bank, uint16 addr) {
    const uint8_t *p = at(bank, addr);
    (void)cpu;
    return p ? *p : 0;
}
void cpu_write8(CpuState *cpu, uint8 bank, uint16 addr, uint8 v) {
    uint8_t *p = at(bank, addr);
    (void)cpu;
    if (p && p >= g_m.wram && p < g_m.wram + WRAM_SIZE) *p = v;
}
uint16 cpu_read16(CpuState *cpu, uint8 bank, uint16 addr) {
    return (uint16)(cpu_read8(cpu, bank, addr) | cpu_read8(cpu, bank, (uint16)(addr + 1)) << 8);
}
void cpu_write16(CpuState *cpu, uint8 bank, uint16 addr, uint16 v) {
    cpu_write8(cpu, bank, addr, (uint8)v);
    cpu_write8(cpu, bank, (uint16)(addr + 1), (uint8)(v >> 8));
}
uint32_t cpu_region_speed(uint32_t addr24) { return (uint32_t)snes_region_speed(addr24, g_memsel); }
uint8 cpu_read8_paced(CpuState *cpu, uint8 bank, uint16 addr) {
    cpu->master_cycles += cpu_region_speed((uint32_t)bank << 16 | addr);
    return cpu_read8(cpu, bank, addr);
}
void cpu_write8_paced(CpuState *cpu, uint8 bank, uint16 addr, uint8 v) {
    cpu->master_cycles += cpu_region_speed((uint32_t)bank << 16 | addr);
    cpu_write8(cpu, bank, addr, v);
}
uint16 cpu_read16_paced(CpuState *cpu, uint8 bank, uint16 addr) {
    const uint8_t low = cpu_read8_paced(cpu, bank, addr);
    return (uint16)(low | cpu_read8_paced(cpu, bank, (uint16)(addr + 1)) << 8);
}
void cpu_write16_paced(CpuState *cpu, uint8 bank, uint16 addr, uint16 v) {
    cpu_write8_paced(cpu, bank, addr, (uint8)v);
    cpu_write8_paced(cpu, bank, (uint16)(addr + 1), (uint8)(v >> 8));
}
uint8_t *cart_getRomPtr(Cart *cart, uint8_t bank, uint16_t addr) {
    (void)cart;
    return addr >= 0x8000 && (bank & 0x7e) != 0x7e ? at(bank, addr) : NULL;
}

/* ---- The rest of the host, idle ---- */

const char *rtl_game_title(void) { return "scene_arrivals_test"; }
bool rtl_apu_frame_timeline_active(void) { return false; }
bool rtl_apu_extended_frame_timing(void) { return false; }
void rtl_sync_apu_to_cpu_locked(void) {}
void RtlApuLock(void) {}
void RtlApuUnlock(void) {}
bool sa1_cpu_irq_pending(const Sa1 *sa1) { (void)sa1; return false; }
uint8_t sdd1_read(Sdd1 *sdd1, uint16_t addr) { (void)sdd1; (void)addr; return 0; }
void debug_on_block_enter(uint32_t pc, uint32_t a, uint32_t x, uint32_t y) { (void)pc; (void)a; (void)x; (void)y; }
void ppudma_note_interrupt(int is_nmi) { (void)is_nmi; }
void snes_refresh_charge(void) {}
/* No DRAM refresh here, so no quiet window either. */
void snes_refresh_state_get(uint64_t *phase, uint64_t *upto) { *phase = 0; *upto = UINT64_MAX; }
void snes_catchupApu(Snes *snes) { (void)snes; }
void snes_sync_master_clock(Snes *snes, uint64_t clock) { (void)snes; (void)clock; }
void cart_sync_coprocessors(Cart *cart, uint64_t clock) { (void)cart; (void)clock; }
uint64_t snes_beam_frame_driver_next_hdma_event(bool *init) { *init = false; return UINT64_MAX; }
void snes_beam_frame_driver_service_hdma_event(bool init, uint64_t event) { (void)init; (void)event; }
SnesBeamSlot snes_beam_frame_driver_continue_past_slot(bool init, uint64_t event) {
    (void)init; (void)event;
    return SNES_BEAM_SLOT_REFUSED;
}
uint64_t snes_beam_frame_driver_quiet_until(void) { return 0; }
void wlog_scope_enter(const char *tag) { (void)tag; }
void wlog_scope_exit(void) {}
void cpu_interrupt_context_enter(void) {}
void cpu_interrupt_context_leave(void) {}
int cpu_interrupt_context_active(void) { return 0; }
void RecompStackPush(const char *name) {
    (void)name;
    if (g_recomp_stack_top < 64) g_cpu_entry_s[g_recomp_stack_top] = g_m.cpu.S;
    ++g_recomp_stack_top;
}
void RecompStackPushInterpreter(const char *name) { RecompStackPush(name); }
void RecompStackPop(void) { --g_recomp_stack_top; }
uint32_t KdcFlowReach(CpuState *cpu, uint32_t pc) { (void)cpu; return pc; }
void KdcHapticsObserve(const CpuState *cpu, KdcHapticEvent event) { (void)cpu; (void)event; }
void KdcObserveSprites(const CpuState *cpu, uint32_t pc) { (void)cpu; (void)pc; }
void KdcObserveProjection(const CpuState *cpu, uint32_t pc) { (void)cpu; (void)pc; }

/* No code is compiled from the ROM here: the interpreter runs all other calls. */
int cpu_take_tailcall_return_context(uint16_t *entry_s, uint8_t *hrv) { (void)entry_s; (void)hrv; return 0; }
uint8 cpu_dispatch_inline_arg_bytes(uint32 pc24) { (void)pc24; return 0; }
int cpu_dispatch_has_entry(CpuState *cpu, uint32 pc24) { (void)cpu; (void)pc24; return 0; }
int cpu_resolve_post_return_skip(uint16_t post_s) { (void)post_s; return 0; }
RecompReturn cpu_dispatch_call_pc_pushed(CpuState *cpu, uint32 pc24, uint32 site, uint8 frame, uint32 *ret) {
    return interp_tier_run_call_frame(cpu, pc24, site, frame, ret);
}
static RecompReturn unexpected(const char *what, uint32_t pc) {
    fprintf(stderr, "unexpected %s at $%06X\n", what, (unsigned)pc);
    exit(1);
}
RecompReturn cpu_dispatch_pc_paired(CpuState *cpu, uint32 pc24, uint8 frame) {
    (void)cpu; (void)frame;
    return unexpected("dispatch", pc24);
}
RecompReturn cpu_unresolved_abandon_balanced(CpuState *cpu, uint32 site, uint16 entry_s, uint8 hrv) {
    (void)cpu; (void)entry_s; (void)hrv;
    return unexpected("abandoned call", site);
}
void KdcAimingOriginalCall(CpuState *cpu, uint32_t pc, uint32_t site) {
    (void)cpu; (void)site;
    (void)unexpected("aiming call", pc);
}
RecompReturn KdcHleCourseSurfaceQuery(CpuState *cpu) { (void)cpu; return unexpected("surface query", 0); }

/* ---- Runs ---- */

/* An installed entry that accepts the machine starts its C here: linked with -Wl,--wrap. */
static uint32_t g_entered[256];
static unsigned g_entered_count;
static bool entered(uint32_t pc) {
    for (unsigned i = 0; i < g_entered_count; ++i)
        if (((g_entered[i] ^ pc) & 0x7fffff) == 0) return true;
    return false;
}
RecompReturn __real_GuestContinue(CpuState *cpu, uint16_t pc, GuestBody body);
RecompReturn __wrap_GuestContinue(CpuState *cpu, uint16_t pc, GuestBody body) {
    const uint32_t at_pc = (uint32_t)cpu->PB << 16 | pc;
    if (!entered(at_pc) && g_entered_count < sizeof(g_entered) / sizeof(g_entered[0]))
        g_entered[g_entered_count++] = at_pc;
    return __real_GuestContinue(cpu, pc, body);
}

static void push(uint8_t v) { g_m.wram[g_m.cpu.S--] = v; }

static void start(const Case *c) {
    CpuState *cpu = &g_m.cpu;
    memset(&g_m, 0, sizeof g_m);
    for (unsigned i = 0; i < WRAM_SIZE; ++i) g_m.wram[i] = (uint8_t)(i * 7 + (i >> 8) * 13);
    memset(g_m.wram, 0, 0x100);                  /* no uploads are queued */
    memset(g_m.wram + TASK_PAGE, 0, 0x100);
    g_m.wram[TASK_PAGE + 0x40] = c->count ? c->count : 2;    /* rows of the handicap grid */
    g_m.wram[TASK_PAGE + 0x42] = 3;
    g_m.wram[FLAG] = 0;
    cpu->S = STACK;
    cpu->D = TASK_PAGE;
    cpu->DB = 0x7e;
    cpu->PB = (uint8_t)(c->pc >> 16);
    cpu->A = c->a; cpu->X = c->x;
    cpu->P = c->p;
    cpu_p_to_mirrors(cpu);
    cpu->master_cycles = 1000;
    if (c->frame_size == 3) push((uint8_t)(c->pc >> 16));
    push((BACK_AT - 1) >> 8);
    push((BACK_AT - 1) & 0xff);
    if (c->saved_x >= 0) { push((uint8_t)(c->saved_x >> 8)); push((uint8_t)c->saved_x); }
}

/* Run until the routine is back, stopping once at `deadline` if there is one.
 * False if it does not come back. */
static bool run(const Case *c, uint64_t deadline, uint32_t *stopped_at) {
    const uint32_t back = (c->pc & 0xff0000) | BACK_AT;
    uint32_t pc = c->pc;
    start(c);
    *stopped_at = 0;
    interp_bridge_set_master_deadline(deadline);
    for (int part = 0; part < 2; ++part) {
        interp_bridge_set_lle_resume_pc(0);
        (void)interp_bridge_run_loop(&g_m.cpu, pc, back, FLAG, 0);
        pc = interp_bridge_lle_resume_pc();
        interp_bridge_set_master_deadline(0);
        if (((pc ^ back) & 0x7fffff) == 0 && g_m.cpu.S == STACK) return true;
        if (part || !deadline) break;
        *stopped_at = pc;
    }
    fprintf(stderr, "%s: at $%06X with S=%04X instead of back at $%06X\n", c->name, (unsigned)pc, g_m.cpu.S,
            (unsigned)back);
    return false;
}

static bool same(const Case *c, const Machine *original) {
    const CpuState *a = &original->cpu, *b = &g_m.cpu;
    if (a->A == b->A && a->X == b->X && a->Y == b->Y && a->S == b->S && a->D == b->D && a->DB == b->DB &&
        a->P == b->P && a->master_cycles == b->master_cycles &&
        memcmp(original->wram, g_m.wram, WRAM_SIZE) == 0) return true;
    fprintf(stderr, "%s: A=%04X X=%04X Y=%04X P=%02X clock %llu, the original A=%04X X=%04X Y=%04X P=%02X clock %llu%s\n",
            c->name, b->A, b->X, b->Y, b->P, (unsigned long long)b->master_cycles, a->A, a->X, a->Y, a->P,
            (unsigned long long)a->master_cycles,
            memcmp(original->wram, g_m.wram, WRAM_SIZE) ? ", and memory differs" : "");
    return false;
}

int main(int argc, char **argv) {
    static Machine original;
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL;
    if (!f || fread(g_rom, 1, ROM_SIZE, f) != ROM_SIZE) return 2;
    fclose(f);
    unsigned failures = 0;
    for (unsigned k = 0; k < sizeof(kCases) / sizeof(kCases[0]); ++k) {
        const Case *c = &kCases[k];
        uint32_t stopped_at = 0, last = 0;
        unsigned stops = 0;
        bool good;
        KdcRecoveredEntriesClear();
        g_entered_count = 0;
        good = run(c, 0, &stopped_at) && !g_entered_count;
        original = g_m;
        KdcRecoveredEntriesInstall();
        good = good && run(c, 0, &stopped_at) && same(c, &original);
        /* Deadlines within one instruction stop at the same PC. */
        for (uint64_t deadline = 1001; good && deadline < original.cpu.master_cycles; deadline += 6) {
            good = run(c, deadline, &stopped_at) && same(c, &original);
            stops += stopped_at != last;
            last = stopped_at;
            if (!good) fprintf(stderr, "  after a deadline at $%06X\n", (unsigned)stopped_at);
        }
        /* C calls $83:DEF0 by itself, except after a deadline at the JSR. */
        for (unsigned i = 0; good && i < 3 && c->enters[i]; ++i)
            if (!entered(c->enters[i])) {
                fprintf(stderr, "%s: no C started at $%06X\n", c->name, (unsigned)c->enters[i]);
                good = false;
            }
        printf("%s: %s, %u deadlines\n", c->name, good ? "same" : "DIFFERENT", stops);
        failures += !good;
    }
    return failures != 0;
}

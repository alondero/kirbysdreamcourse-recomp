/* Differential oracle for the routines listed in KdcRoutine tables (scenes, menus,
 * enemies, course setup): the C and the original bytes run from one random machine
 * and must agree before every instruction.
 *
 * The C runs first and records the registers and clocks at each instruction. The
 * original bytes then run on interp816, one instruction per record. Three things
 * let short runs reach every path:
 *
 * - A conditional branch goes a random way. Both runs set the flag it tests to the
 *   same value first, so loops end and rare cases happen.
 * - A call that leaves the C under test (to an older unit, or to a routine that
 *   waits) is not run. Both runs return from it with the same random registers.
 * - A run starts at a routine's top or at any of its resume points, and ends when
 *   the routine returns or continues in another one. That one has its own runs.
 *
 * Memory is compared at the end of a run, together with a hash of all register
 * writes. The program prints which instructions the original executed; the Python
 * test compares them with the declared code. No ROM bytes are embedded here. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "common_cpu_infra.h"
#include "cpu_state.h"
#include "scene_entries.h"
#include "scenes.h"
#include "interp816.h"
#include "snes/snes.h"

enum { WRAM_SIZE = 0x20000, ROM_SIZE = 0x100000, MAX_ORDINARY_STEPS = 6000, MAX_STEPS = 80000, MAX_CALLS = 24 };
#define YIELD ((RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE)

typedef struct Machine {
    uint8_t wram[WRAM_SIZE];
    CpuState cpu;
    uint32_t reads;              /* register reads so far: each has its own value */
    uint64_t writes;             /* hash of register writes */
    uint64_t refresh_phase, refresh_upto;
} Machine;

typedef struct Step {
    uint32_t pc;
    uint16_t a, x, y, s, d;
    uint8_t db, p;
    int8_t call;                 /* bytes of return frame an outside call pushed */
    uint64_t master, cycles;
} Step;

static uint8_t g_rom[ROM_SIZE], g_covered[0x800000 / 8];
static Machine g_start, g_c, g_original;
static Machine *g_m;
static Step g_steps[MAX_STEPS];
static unsigned g_count, g_calls;
static uint32_t g_seed;
static unsigned g_deadline;      /* the step at which a frame ends */
static bool g_left, g_is_yield;
static uint32_t g_yield_pc;
static bool g_stack_store, g_overwrote_stack;    /* store relative to S; the others */

Snes *g_snes;
uint8_t g_memsel;

static uint32_t mix(uint32_t v) {
    v ^= v >> 16; v *= 0x7feb352du; v ^= v >> 15; v *= 0x846ca68bu;
    return v ^ v >> 16;
}
static uint64_t s_rng;
static uint32_t rnd(void) {
    s_rng ^= s_rng << 13; s_rng ^= s_rng >> 7; s_rng ^= s_rng << 17;
    return (uint32_t)(s_rng >> 16);
}

/* ---- Bus ---- */

static uint32_t speed(uint32_t adr) {
    uint8_t bank = (uint8_t)(adr >> 16);
    uint16_t addr = (uint16_t)adr;
    if (bank >= 0x40 && bank <= 0x7f) return 8;
    if (bank >= 0xc0) return g_memsel ? 6 : 8;
    if (addr >= 0x8000) return bank <= 0x3f ? 8 : g_memsel ? 6 : 8;
    if (addr < 0x2000) return 8;
    if (addr < 0x4000) return 6;
    if (addr < 0x4200) return 12;
    if (addr < 0x6000) return 6;
    return 8;
}
uint32_t cpu_region_speed(uint32_t adr) { return speed(adr); }

static uint8_t bus_read(uint32_t adr) {
    uint8_t bank = (uint8_t)(adr >> 16);
    uint16_t addr = (uint16_t)adr;
    if (bank == 0x7e || bank == 0x7f) return g_m->wram[adr - 0x7e0000];
    if (addr < 0x2000 && !(bank & 0x40)) return g_m->wram[addr];
    if (addr >= 0x8000) return g_rom[((adr >> 16 & 0x7f) << 15 | (addr & 0x7fff)) % ROM_SIZE];
    return (uint8_t)mix(g_seed + ++g_m->reads * 0x10001u + addr);
}
static void bus_write(uint32_t adr, uint8_t value) {
    uint8_t bank = (uint8_t)(adr >> 16);
    uint16_t addr = (uint16_t)adr;
    /* A store through a random index can hit saved registers or return addresses. */
    if ((bank == 0x7e || !(bank & 0x40)) && addr > g_m->cpu.S && addr < 0x1e00 && !g_stack_store)
        g_overwrote_stack = true;
    if (bank == 0x7e || bank == 0x7f) g_m->wram[adr - 0x7e0000] = value;
    else if (addr < 0x2000 && !(bank & 0x40)) g_m->wram[addr] = value;
    else if (addr < 0x8000) g_m->writes = (g_m->writes ^ (adr << 8 | value)) * 1099511628211ull;
}
uint8 cpu_read8_paced(CpuState *cpu, uint8 bank, uint16 addr) {
    uint32_t adr = (uint32_t)bank << 16 | addr;
    cpu->master_cycles += speed(adr);
    return bus_read(adr);
}
/* The SPC must have run up to the start of the instruction that writes a port. */
static uint64_t g_apu_synced;
void RtlApuLock(void) {}
void RtlApuUnlock(void) {}
void rtl_sync_apu_to_cpu_locked(void) { g_apu_synced = g_m->cpu.master_cycles; }
static void check_apu_synced(uint8_t bank, uint16_t addr) {
    if ((bank & 0x40) || addr < 0x2140 || addr >= 0x2180 || g_apu_synced == g_guest_op_start_master) return;
    fprintf(stderr, "write to $%04X with the SPC at %llu, not %llu\n", addr,
            (unsigned long long)g_apu_synced, (unsigned long long)g_guest_op_start_master);
    exit(1);
}
void cpu_write8_paced(CpuState *cpu, uint8 bank, uint16 addr, uint8 value) {
    check_apu_synced(bank, addr);
    uint32_t adr = (uint32_t)bank << 16 | addr;
    cpu->master_cycles += speed(adr);
    bus_write(adr, value);
}
uint16 cpu_read16_paced(CpuState *cpu, uint8 bank, uint16 addr) {
    uint8_t low = cpu_read8_paced(cpu, bank, addr);
    return (uint16)(low | cpu_read8_paced(cpu, bank, (uint16)(addr + 1)) << 8);
}
void cpu_write16_paced(CpuState *cpu, uint8 bank, uint16 addr, uint16 value) {
    cpu_write8_paced(cpu, bank, addr, (uint8_t)value);
    cpu_write8_paced(cpu, bank, (uint16)(addr + 1), (uint8_t)(value >> 8));
}
static uint64_t g_bus_master;
static unsigned g_bus_count;
static uint8_t interp_read(void *mem, uint32_t adr) {
    (void)mem;
    g_bus_master += speed(adr); ++g_bus_count;
    return bus_read(adr);
}
static void interp_write(void *mem, uint32_t adr, uint8_t value) {
    (void)mem;
    g_bus_master += speed(adr); ++g_bus_count;
    bus_write(adr, value);
}
int interp816_opcode_hook(uint32_t addr) { (void)addr; return 0; }

/* DRAM refresh: 40 clocks per scanline, settled after every instruction. */
void snes_refresh_charge(void) {
    uint64_t *clock = &g_m->cpu.master_cycles;
    g_m->refresh_phase += *clock - g_m->refresh_upto;
    while (g_m->refresh_phase >= 1364) {
        g_m->refresh_phase += 40 - 1364;
        *clock += 40;
    }
    g_m->refresh_upto = *clock;
}

/* ---- What both runs do alike ---- */

static Step snapshot(uint32_t pc) {
    const CpuState *c = &g_m->cpu;
    return (Step){ .pc = pc & 0xffffff, .a = c->A, .x = c->X, .y = c->Y, .s = c->S, .d = c->D,
                   .db = c->DB, .p = c->P, .master = c->master_cycles, .cycles = c->cycles };
}

/* Set the flag that the conditional branch `op` tests, for step `index`. */
static void decide(uint8_t op, unsigned index) {
    static const struct { uint8_t op, bit; } kFlags[] = {
        { 0x10, CPU_P_N }, { 0x30, CPU_P_N }, { 0x50, CPU_P_V }, { 0x70, CPU_P_V },
        { 0x90, CPU_P_C }, { 0xb0, CPU_P_C }, { 0xd0, CPU_P_Z }, { 0xf0, CPU_P_Z } };
    uint32_t v = mix(g_seed ^ index * 0x9e3779b9u);
    if ((v & 7) == 0) return;                    /* as the program has it */
    for (unsigned i = 0; i < 8; ++i)
        if (kFlags[i].op == op) {
            g_m->cpu.P = (uint8_t)(v & 8 ? g_m->cpu.P | kFlags[i].bit : g_m->cpu.P & ~kFlags[i].bit);
            cpu_p_to_mirrors(&g_m->cpu);
        }
}
void KdcTestBranchProbe(CpuState *cpu, uint16_t pc, uint8_t op) {
    (void)cpu; (void)pc;
    if (g_count != g_deadline) decide(op, g_count);
}

/* Return from an outside call made by step `index`. Yields the return address. */
static uint32_t outside_call(unsigned index, unsigned frame, bool near_operands) {
    CpuState *c = &g_m->cpu;
    uint16_t pc = (uint16_t)(g_m->wram[(uint16_t)(c->S + 1)] | g_m->wram[(uint16_t)(c->S + 2)] << 8);
    uint8_t bank = frame == 3 ? g_m->wram[(uint16_t)(c->S + 3)] : (uint8_t)(g_steps[index].pc >> 16);
    c->S = (uint16_t)(c->S + frame);
    uint32_t v = mix(g_seed + index * 0x85ebca6bu), w = mix(v);
    c->A = (uint16_t)(w & 1 ? v : v & 0x7e);
    c->X = (uint16_t)(w & 2 ? w >> 16 : w >> 16 & 0x7e);
    c->Y = (uint16_t)(w & 4 ? v >> 16 : v >> 16 & 0x7e);
    c->P = (uint8_t)((c->P & ~0xc3) | (w >> 8 & 0xc3));
    cpu_p_to_mirrors(c);
    if (c->x_flag) { c->X &= 0xff; c->Y &= 0xff; }
    return (uint32_t)bank << 16 | (uint16_t)(pc + 1 + (near_operands ? 2 : 0));
}

/* Half of the calls between routines under test count as outside calls, so that a
 * long callee does not use up the run. A service in RAM has operands to skip. */
bool KdcTestSkipCall(CpuState *cpu, uint16_t pc, uint8_t frame_size) {
    const uint32_t site = g_steps[g_count - 1].pc;
    if ((bus_read(site + 1) | bus_read(site + 2) << 8) < 0x2000 && frame_size == 2) return false;
    if ((mix(g_seed + g_count * 0xc2b2ae35u) & 1) || g_calls >= MAX_CALLS) return false;
    (void)cpu; (void)pc;
    ++g_calls;
    g_steps[g_count - 1].call = (int8_t)frame_size;
    (void)outside_call(g_count - 1, frame_size, false);
    return true;
}

/* ---- The framework, as the C sees it ---- */

int interp_bridge_lle_master_deadline_reached(const CpuState *cpu) {
    (void)cpu;
    return g_count == g_deadline;
}
bool interp_bridge_in_interrupt_body(void) { return false; }
void interp_bridge_run_original_next(uint32_t pc24) { (void)pc24; }
uint64_t snes_beam_frame_driver_next_hdma_event(bool *init) { *init = false; return UINT64_MAX; }
void snes_beam_frame_driver_service_hdma_event(bool init, uint64_t event) { (void)init; (void)event; }
void snes_sync_master_clock(Snes *snes, uint64_t clock) { (void)snes; (void)clock; }

/* Called before every instruction. The record is of the state after refresh. */
bool interp_bridge_interrupt_boundary(CpuState *cpu, uint32_t pc24) {
    (void)cpu;
    snes_refresh_charge();
    if (g_count == g_deadline) return false;
    g_steps[g_count++] = snapshot(pc24);
    g_stack_store = bus_read(pc24) == 0x83;
    return true;
}
RecompReturn interp_bridge_lle_yield_unwind(CpuState *cpu, uint32 pc24) {
    (void)cpu;
    if (!g_left) { g_left = true; g_is_yield = true; g_yield_pc = pc24 & 0xffffff; }
    return YIELD;
}
RecompReturn interp_tier_run_call_frame(CpuState *cpu, uint32 pc24, uint32 site, uint8 frame,
                                        uint32 *ret) {
    (void)cpu; (void)site; (void)frame; (void)ret;
    fprintf(stderr, "C declined to run at $%06X\n", (unsigned)pc24);
    exit(1);
}
RecompReturn cpu_dispatch_call_pc_pushed(CpuState *cpu, uint32 pc24, uint32 site, uint8 frame,
                                         uint32 *ret) {
    (void)cpu; (void)site; (void)ret;
    /* The call layer samples one boundary at the target, before older units. */
    --g_count;
    if (++g_calls > MAX_CALLS) return interp_bridge_lle_yield_unwind(cpu, pc24);
    g_steps[g_count - 1].call = (int8_t)frame;
    (void)outside_call(g_count - 1, frame, false);
    return RECOMP_RETURN_NORMAL;
}

/* A jump into an older unit ends the run. */
#define TAIL(name) RecompReturn name(CpuState *cpu) { \
        (void)cpu; g_left = true; g_is_yield = false; return YIELD; }
KDC_SCENE_TAILS(TAIL)

/* ---- Runs ---- */

static Interp816 *s_ip;
static uint32_t step_original(uint32_t pc) {
    CpuState *c = &g_m->cpu;
    Interp816 *ip = s_ip;
    ip->a = c->A; ip->x = c->X; ip->y = c->Y; ip->sp = c->S; ip->dp = c->D;
    ip->db = c->DB; ip->k = (uint8_t)(pc >> 16); ip->pc = (uint16_t)pc;
    ip->e = c->emulation;
    ip->waiting = ip->stopped = false;
    interp816_setFlags(ip, c->P);
    g_bus_master = 0; g_bus_count = 0;
    unsigned cycles = (unsigned)interp816_runOpcode(ip);
    unsigned internal = cycles > g_bus_count ? cycles - g_bus_count : 0;
    c->A = ip->a; c->X = ip->x; c->Y = ip->y; c->S = ip->sp; c->D = ip->dp;
    c->DB = ip->db; c->emulation = ip->e;
    c->P = interp816_getFlags(ip);
    cpu_p_to_mirrors(c);
    c->cycles += cycles;
    c->master_cycles += g_bus_master + (uint64_t)internal * 6u;
    return (uint32_t)ip->k << 16 | ip->pc;
}

static const KdcRoutine *find_routine(uint32_t pc, bool *at_top) {
    for (unsigned u = 0; u < kdc_scene_unit_count; ++u)
        for (unsigned i = 0; i < *kdc_scene_units[u].count; ++i) {
            const KdcRoutine *r = &kdc_scene_units[u].routines[i];
            if (((r->pc ^ pc) & 0x7fffff) == 0) { *at_top = true; return r; }
            if (((r->pc ^ pc) & 0x7f0000) != 0) continue;
            for (const uint16_t *at = r->resume; at && *at; ++at)
                if (*at == (uint16_t)pc) { *at_top = false; return r; }
        }
    return NULL;
}

static void run_c(uint32_t pc) {
    bool top = true;
    const KdcRoutine *r = find_routine(pc, &top);
    for (;;) {
        g_m->cpu.PB = (uint8_t)(pc >> 16);
        g_guest_resume_pc = top ? 0 : (uint16_t)pc;
        g_guest_yield_depth = 0;
        g_left = g_is_yield = false;
        (void)GuestContinue(&g_m->cpu, (uint16_t)pc, r->body);
        if (!g_left || !g_is_yield || !g_count) return;
        if (g_count == g_deadline) return;
        const uint8_t op = bus_read(g_steps[g_count - 1].pc);
        const unsigned frame = op == 0x20 || op == 0xfc ? 2 : op == 0x22 ? 3 : 0;
        if (!frame || g_steps[g_count - 1].call) return;     /* continues elsewhere */
        if (++g_calls > MAX_CALLS) return;
        const bool operands = op == 0x20 && (uint16_t)g_yield_pc == 0x1030;
        g_steps[g_count - 1].call = (int8_t)(operands ? 5 : frame);
        pc = outside_call(g_count - 1, frame, operands);
        r = find_routine(pc, &top);
        if (!r || top) {                     /* the call returns to another routine */
            g_yield_pc = pc;
            return;
        }
    }
}

static void print_step(const char *label, const Step *s) {
    fprintf(stderr, "  %s %06X A=%04X X=%04X Y=%04X S=%04X D=%04X DB=%02X P=%02X cycles=%llu master=%llu\n",
            label, (unsigned)s->pc, s->a, s->x, s->y, s->s, s->d, s->db, s->p,
            (unsigned long long)s->cycles, (unsigned long long)s->master);
}
static bool equal(const Step *a, const Step *b) {
    return a->pc == b->pc && a->a == b->a && a->x == b->x && a->y == b->y && a->s == b->s &&
           a->d == b->d && a->db == b->db && a->p == b->p && a->master == b->master &&
           a->cycles == b->cycles;
}

static bool run_original(uint32_t pc, uint32_t from) {
    for (unsigned i = 0; i < g_count; ++i) {
        const uint8_t op = bus_read(pc);
        if ((op & 0x1f) == 0x10) decide(op, i);
        snes_refresh_charge();
        Step now = snapshot(pc);
        if (!equal(&now, &g_steps[i])) {
            fprintf(stderr, "from %06X seed %u, instruction %u:\n", (unsigned)from, g_seed, i);
            if (i) print_step("after   ", &g_steps[i - 1]);
            print_step("original", &now);
            print_step("C       ", &g_steps[i]);
            return false;
        }
        g_covered[(pc & 0x7fffff) >> 3] |= (uint8_t)(1u << (pc & 7));
        pc = step_original(pc);
        if (g_steps[i].call) {
            const bool operands = g_steps[i].call == 5;
            pc = outside_call(i, operands ? 2 : (unsigned)g_steps[i].call, operands);
        }
    }
    snes_refresh_charge();
    if (g_left && g_is_yield && ((pc ^ g_yield_pc) & 0x7fffff) != 0) {
        fprintf(stderr, "from %06X seed %u: C continues at %06X, the original at %06X\n",
                (unsigned)from, g_seed, (unsigned)g_yield_pc, (unsigned)pc);
        return false;
    }
    return true;
}

static void put(uint32_t at, uint16_t v) {
    g_start.wram[at] = (uint8_t)v; g_start.wram[at + 1] = (uint8_t)(v >> 8);
}
static const uint32_t kServices[][3] = {   /* RAM address, ROM address, bytes */
    { 0x1018, 0x80e732, 0x18 }, { 0x1030, 0x80e78d, 0x1df } };

/* The console's start clears memory below and above the stack, a byte at a time. */
enum { CLEARS_MEMORY = 0x80800b };

static void make_case(uint32_t pc, uint8_t status, uint32_t seed) {
    g_seed = mix(seed ^ pc * 0x01000193u);
    s_rng = (uint64_t)g_seed << 20 | 0x5a5a5;
    for (unsigned i = 0; i < 8; ++i) (void)rnd();
    for (unsigned i = 0; i < WRAM_SIZE; i += 4) {
        uint32_t v = rnd();
        memcpy(g_start.wram + i, &v, 4);
    }
    CpuState *c = &g_start.cpu;
    memset(c, 0, sizeof *c);
    c->A = (uint16_t)rnd();
    c->X = (uint16_t)(rnd() & 3 ? rnd() & 0x7e : rnd());
    c->Y = (uint16_t)(rnd() & 3 ? rnd() & 0x7e : rnd());
    if (pc == CLEARS_MEMORY) { c->X = 6; c->Y = 7; }
    c->S = 0x1d80;
    static const uint16_t kPages[] = { 0, 0, 0x1e00, 0x1e35 };
    c->D = kPages[rnd() & 3];
    c->DB = rnd() & 3 ? 0x7e : (uint8_t)(pc >> 16);
    c->P = (uint8_t)((rnd() & 0xc7) | status);
    cpu_p_to_mirrors(c);
    if (c->x_flag) { c->X &= 0xff; c->Y &= 0xff; }
    /* Saved registers and return addresses: a pulled P must keep 16 bits. */
    for (unsigned at = 0x1d00; at < 0x1e00; ++at) g_start.wram[at] &= 0xc7;
    put(0xd2, (uint16_t)(rnd() & 0x7e));         /* the running task */
    for (unsigned i = 0; i < sizeof(kServices) / sizeof(kServices[0]); ++i)
        memcpy(g_start.wram + kServices[i][0],
               g_rom + ((kServices[i][1] & 0x7f0000) >> 1 | (kServices[i][1] & 0x7fff)), kServices[i][2]);
    c->master_cycles = 1000;
    g_start.refresh_upto = 1000;
    g_start.refresh_phase = rnd() % 1364;
    g_start.reads = 0; g_start.writes = 0;
    g_memsel = (uint8_t)(rnd() & 1);
    g_deadline = rnd() % 10 ? pc == CLEARS_MEMORY ? MAX_STEPS : MAX_ORDINARY_STEPS : 1 + rnd() % 60;
}
static bool services_intact(void) {
    for (unsigned i = 0; i < sizeof(kServices) / sizeof(kServices[0]); ++i)
        if (memcmp(g_c.wram + kServices[i][0], g_start.wram + kServices[i][0], kServices[i][2]) != 0)
            return false;
    return true;
}

/* 1: equal, 0: different, -1: it overwrote its stack or the services in RAM. */
static int run_case(uint32_t pc, uint8_t status, uint32_t seed) {
    make_case(pc, status, seed);
    g_c = g_start;
    g_m = &g_c;
    memset(g_steps, 0, g_count * sizeof(g_steps[0]));
    g_count = g_calls = 0;
    g_overwrote_stack = false;
    run_c(pc);
    if (pc != CLEARS_MEMORY && (g_overwrote_stack || !services_intact())) return -1;
    snes_refresh_charge();
    g_original = g_start;
    g_m = &g_original;
    if (!run_original(pc, pc)) return 0;
    Step a = snapshot(0);
    g_m = &g_c;
    Step b = snapshot(0);
    if (!equal(&a, &b)) {
        fprintf(stderr, "from %06X seed %u, after the last instruction:\n", (unsigned)pc, g_seed);
        if (g_count) print_step("after   ", &g_steps[g_count - 1]);
        print_step("original", &a);
        print_step("C       ", &b);
        return 0;
    }
    if (g_c.reads != g_original.reads || g_c.writes != g_original.writes ||
        memcmp(g_c.wram, g_original.wram, WRAM_SIZE) != 0) {
        fprintf(stderr, "from %06X seed %u: memory or register writes differ\n", (unsigned)pc, g_seed);
        return 0;
    }
    return 1;
}

int main(int argc, char **argv) {
    if (argc < 5) return 2;                      /* ROM, shard, shards, cases [, pc] */
    FILE *f = fopen(argv[1], "rb");
    if (!f || fread(g_rom, 1, ROM_SIZE, f) != ROM_SIZE) return 2;
    fclose(f);
    const unsigned shard = (unsigned)atoi(argv[2]), shards = (unsigned)atoi(argv[3]);
    const unsigned cases = (unsigned)atoi(argv[4]);
    const uint32_t only = argc > 5 ? (uint32_t)strtoul(argv[5], NULL, 16) : 0;
    s_ip = interp816_init(NULL, interp_read, interp_write);
    unsigned entry = 0, done = 0, failures = 0, discarded = 0;
    for (unsigned u = 0; u < kdc_scene_unit_count; ++u)
        for (unsigned i = 0; i < *kdc_scene_units[u].count; ++i) {
            const KdcRoutine *r = &kdc_scene_units[u].routines[i];
            for (int point = -1; point < 0 || (r->resume && r->resume[point]); ++point) {
                const uint32_t pc = point < 0 ? r->pc : (r->pc & 0xff0000) | r->resume[point];
                if (only ? pc != only : entry++ % shards != shard) continue;
                unsigned good = 0, bad = 0;
                for (unsigned n = 0; n < cases && bad < 2; ++n) {
                    int result = run_case(pc, point < 0 ? r->status : 0, n);
                    good += result == 1; bad += result == 0; discarded += result < 0;
                }
                if (!good && !bad) {
                    fprintf(stderr, "%06X: no run ended\n", (unsigned)pc);
                    ++failures;
                }
                failures += bad != 0;
                done += good;
            }
        }
    for (unsigned at = 0; at < sizeof(g_covered) * 8; ++at)
        if (g_covered[at >> 3] >> (at & 7) & 1) printf("%06x\n", at);
    fprintf(stderr, "%u runs, %u discarded, %u entries failed\n", done, discarded, failures);
    return failures != 0;
}

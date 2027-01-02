/* Differential oracle for every recovered unit that shares src/decomp_guest.c:
 * the units on src/decomp_65816.h and the older sprite queue, submission and
 * projection units.
 *
 * Each case runs twice from one randomized machine: once with only the
 * original bytes on interp816, once with the C replacements installed at their
 * entry points. Both runs take a simulated NMI at the same random master
 * clocks. The replacement run reaches it the way the port does: C yields its
 * exact PC, the C frames unwind, and the interpreter continues mid-routine
 * until the next replaced entry. The full machine state is logged at every
 * delivery, so a wrong register, flag, stack byte, WRAM byte or clock at any
 * sampled instruction boundary is a failure, not only a wrong result. The PC of
 * every executed instruction, hence every possible resume PC, is compared too.
 *
 * Cases whose original run does not return within a step budget (random state
 * can make either program hang) are discarded, and every entry must still
 * reach full instruction coverage of its original bytes from completed cases.
 *
 * With --stage4, a quarter of the cases run a third time, with the shortcuts of Stage 4 on: quiet
 * windows, direct memory and the entries of decomp_stage4_entries.c. That run must match
 * the original too, and what it leaves on the bus must match the run without them.
 *
 * No ROM bytes are embedded in this file. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beam_frame_driver.h"
#include "common_cpu_infra.h"
#include "cpu_state.h"
#include "decomp_65816.h"
#include "decomp_ball_physics.h"
#include "decomp_camera_scroll.h"
#include "decomp_course_flow.h"
#include "decomp_enemy_effects.h"
#include "haptic_points.h"
#include "flow_points.h"
#include "decomp_frame_core.h"
#include "decomp_math.h"
#include "decomp_player_state.h"
#include "decomp_projection.h"
#include "decomp_script_vm.h"
#include "decomp_sound.h"
#include "decomp_obstacle.h"
#include "decomp_special_floors.h"
#include "decomp_aim_controls.h"
#include "decomp_aim_preview.h"
#include "decomp_sprite_finish.h"
#include "decomp_sprite_queue.h"
#include "decomp_sprite_submit.h"
#include "decomp_stage4_entries.h"
#include "decomp_task_scheduler.h"
#include "decomp_upload_queue.h"
#include "interp816.h"
#include "snes/snes.h"
#include "snes/snes_cycles.h"

#define WRAM_SIZE 0x20000u
#define ROM_SIZE 0x100000u
#define MAX_LOG 4096
#define YIELD ((RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE)

typedef struct Event {
    uint32_t kind_pc;
    uint64_t master, cycles, wram;
    uint16_t a, x, y, s, d;
    uint8_t db, p, pb;
} Event;

/* The multipliers and divider, without latency, and the sound driver's side of
 * the port protocol: idle until command $FF, then blocks of words until a block
 * of size zero. It answers after a few polls. */
typedef struct Hardware {
    uint8_t m7_latch, multiplicand, dividend[2];
    uint16_t m7a, quotient, product;
    uint16_t pads[2];
    uint8_t apu_out[2], apu_in[2], apu_next[2];
    uint8_t apu_polls;           /* reads until apu_next appears */
    bool apu_pending, apu_transfer, apu_next_transfer;
    uint16_t apu_left;           /* bytes left in the block */
    uint32_t product24;
    uint64_t apu_writes;         /* hash of every port write */
} Hardware;

typedef struct Machine {
    Hardware hw;
    uint8_t wram[WRAM_SIZE];
    CpuState cpu;
    uint32_t pc;                 /* 24-bit; meaningful while interpreting */
    Event log[MAX_LOG];
    unsigned log_count;
    uint64_t next_nmi;
    uint64_t refresh_phase, refresh_upto;
    uint32_t nmi_period;         /* zero: no interrupts */
    unsigned steps, waits;
    uint32_t wait_seed;
    bool capped, failed;
} Machine;

static uint8_t g_rom[ROM_SIZE];
static Machine g_start, g_original, g_replaced;
static Machine *g_m;
static bool g_use_replacements;
static uint32_t g_yield_pc;
static bool g_yield_deadline;
static unsigned g_step_budget;
static uint8_t g_covered[0x800000 / 8], g_pending[0x800000 / 8];
static uint64_t g_bus_master;
static unsigned g_bus_count;
static unsigned g_c_calls, g_c_yields;

Snes *g_snes;                    /* set only by hdma_boundary() and for Stage 4 */
uint8_t g_memsel;

/* ---- Stage 4 ----------------------------------------------------------------- */

static bool g_stage4_oracle;     /* run cases a third time */
static Cart g_cart;
static Snes g_stage4_snes;
static uint32_t g_entered_pc;
/* What C leaves on the bus, at each access to a register and at each yield. */
static uint64_t g_bus_hash, g_bus_address_hash;
static unsigned g_settled, g_bus_calls, g_inside_entered;
static struct { unsigned settled[2], bus_calls[2]; } g_cost;     /* Stage 4 off, on */

/* The two polls for a frame and the returns to the pass over the tasks. */
enum { POLLS = 4, LISTS = 5, INSIDE_COUNT = POLLS + 3 * LISTS };
static unsigned g_inside_hits[INSIDE_COUNT];
static uint32_t inside_pc(unsigned i) {
    static const uint32_t kPolls[POLLS] = { 0x808471, 0x808474, 0x8084cc, 0x8084cf };
    if (i < POLLS) return kPolls[i];
    i -= POLLS;
    if (i < LISTS) return 0x80e178 + 0x31 * i + 0x27;
    i -= LISTS;
    return 0x80e26d + 0x48 * (i / 2) + (i & 1 ? 0x3e : 0x24);
}

static void note_bus(const CpuState *cpu) {
    g_bus_address_hash = (g_bus_address_hash ^ g_cart.cpuBusAddress) * 1099511628211ull;
    g_bus_hash = (g_bus_hash ^ cpu->open_bus) * 1099511628211ull;
    g_bus_hash = (g_bus_hash ^ cpu->master_cycles) * 1099511628211ull;
}
static void on_bus(CpuState *cpu, uint32_t adr, uint8_t value) {
    g_cart.cpuBusAddress = adr;
    cpu->open_bus = value;
}

/* ---- Bus -------------------------------------------------------------------- */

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

/* Program counters in execution order. A recovered instruction polls the
 * deadline and then prices its own fetch, which names the PC it would yield. */
#define MAX_TRACE 1000000
static uint32_t g_trace_original[MAX_TRACE], g_trace_replaced[MAX_TRACE];
static uint32_t *g_trace;
static unsigned g_trace_count, g_trace_original_count;
static bool g_at_boundary;

static void trace(uint32_t pc) {
    if (g_trace && g_trace_count < MAX_TRACE) g_trace[g_trace_count++] = pc;
}
uint32_t cpu_region_speed(uint32_t adr) {
    if (g_at_boundary) { g_at_boundary = false; trace(adr); }
    return speed(adr);
}

static int wram_offset(uint32_t adr) {
    uint8_t bank = (uint8_t)(adr >> 16);
    uint16_t addr = (uint16_t)adr;
    if (bank == 0x7e || bank == 0x7f) return (int)(adr - 0x7e0000);
    if (addr < 0x2000 && !(bank & 0x40)) return addr;
    return -1;
}

static void log_event(uint32_t kind_pc, bool full) {
    if (g_m->log_count >= MAX_LOG) { g_m->capped = true; return; }
    Event *e = &g_m->log[g_m->log_count++];
    memset(e, 0, sizeof(*e));
    e->kind_pc = kind_pc;
    if (!full) return;
    const CpuState *c = &g_m->cpu;
    e->master = c->master_cycles; e->cycles = c->cycles;
    e->a = c->A; e->x = c->X; e->y = c->Y; e->s = c->S; e->d = c->D;
    e->db = c->DB; e->p = c->P; e->pb = c->PB;
    uint64_t h = 1469598103934665603ull, w;
    for (unsigned i = 0; i < WRAM_SIZE; i += 8) {
        memcpy(&w, g_m->wram + i, 8);
        h = (h ^ w) * 1099511628211ull;
        h ^= h >> 29;
    }
    e->wram = h ^ g_m->hw.apu_writes;
}

static void apu_command(Hardware *h, uint8_t value) {
    const uint16_t word = (uint16_t)(h->apu_in[0] | h->apu_in[1] << 8);
    h->apu_next_transfer = h->apu_transfer;
    if (!h->apu_transfer) {
        if (value == 0) h->apu_next[0] = h->apu_next[1] = 0;
        else if (value == 0xff) {
            h->apu_next[0] = 0xdd; h->apu_next[1] = 0xee;
            h->apu_next_transfer = true;
        } else return;
    } else if (h->apu_left == 0 && word == 0) {
        h->apu_next[0] = h->apu_next[1] = 0;
        h->apu_next_transfer = false;
    } else {
        h->apu_left = h->apu_left ? (uint16_t)(h->apu_left > 2 ? h->apu_left - 2 : 0)
                                  : (uint16_t)(word + 2);
        h->apu_next[0] = (uint8_t)(value + 1); h->apu_next[1] = 0xee;
    }
    if (!h->apu_pending) h->apu_polls = value % 3;
    h->apu_pending = true;
}
static uint64_t g_port_clock;        /* when an audio port was last touched */
static bool hardware_read(uint16_t addr, uint8_t *value) {
    Hardware *h = &g_m->hw;
    if (addr >= 0x2140 && addr < 0x2180) g_port_clock = g_m->cpu.master_cycles;
    switch (addr) {
    case 0x2134: case 0x2135: case 0x2136:
        *value = (uint8_t)(h->product24 >> 8 * (addr - 0x2134)); return true;
    case 0x2140:
        if (h->apu_pending && h->apu_polls-- == 0) {
            h->apu_pending = false;
            h->apu_transfer = h->apu_next_transfer;
            memcpy(h->apu_out, h->apu_next, 2);
        }
        *value = h->apu_out[0]; return true;
    case 0x2141: *value = h->apu_out[1]; return true;
    case 0x4212:                                     /* only ever interpreted */
        *value = g_m->cpu.master_cycles / 1364 % 262 >= 225 ? 0x80 : 0; return true;
    case 0x4218: case 0x4219: case 0x421a: case 0x421b:
        *value = (uint8_t)(h->pads[(addr >> 1) & 1] >> 8 * (addr & 1)); return true;
    case 0x4214: case 0x4215:
        *value = (uint8_t)(h->quotient >> 8 * (addr & 1)); return true;
    case 0x4216: case 0x4217:
        *value = (uint8_t)(h->product >> 8 * (addr & 1)); return true;
    default: return false;
    }
}
static bool hardware_write(uint16_t addr, uint8_t value) {
    Hardware *h = &g_m->hw;
    if (addr >= 0x2140 && addr < 0x2180) g_port_clock = g_m->cpu.master_cycles;
    switch (addr) {
    case 0x2140: case 0x2141: case 0x2142: case 0x2143:
        h->apu_writes = (h->apu_writes ^ ((uint32_t)addr << 8 | value)) * 1099511628211ull;
        if (addr >= 0x2142) h->apu_in[addr & 1] = value;
        if (addr == 0x2140) apu_command(h, value);
        return true;                                 /* hashed, not logged */
    case 0x211b:
        h->m7a = (uint16_t)(value << 8 | h->m7_latch); h->m7_latch = value; break;
    case 0x211c:
        h->m7_latch = value;
        h->product24 = (uint32_t)((int32_t)(int16_t)h->m7a * (int8_t)value);
        break;
    case 0x4202: h->multiplicand = value; break;
    case 0x4203: h->product = (uint16_t)(h->multiplicand * value); break;
    case 0x4204: case 0x4205: h->dividend[addr & 1] = value; break;
    case 0x4206: {
        const unsigned n = h->dividend[0] | h->dividend[1] << 8;
        h->quotient = (uint16_t)(value ? n / value : 0xffff);
        h->product = (uint16_t)(value ? n % value : n);
        break;
    }
    default: break;
    }
    return false;
}

static uint8_t bus_read(uint32_t adr) {
    int off = wram_offset(adr);
    if (off >= 0) return g_m->wram[off];
    uint16_t addr = (uint16_t)adr;
    if (addr >= 0x8000)
        return g_rom[((((adr >> 16) & 0x7f) << 15) | (addr & 0x7fff)) % ROM_SIZE];
    uint8_t value;
    if (hardware_read(addr, &value)) return value;
    return (uint8_t)(addr * 37u >> 3);
}

static void bus_write(uint32_t adr, uint8_t value) {
    int off = wram_offset(adr);
    if (off >= 0) g_m->wram[off] = value;
    else if ((uint16_t)adr < 0x8000 && !hardware_write((uint16_t)adr, value))
        log_event(0x40000000u | (uint32_t)(uint16_t)adr << 8 | value, false);
}

static uint8_t interp_read(void *mem, uint32_t adr) {
    (void)mem;
    g_bus_master += speed(adr); ++g_bus_count;
    const uint8_t value = bus_read(adr);
    on_bus(&g_m->cpu, adr, value);
    return value;
}
static void interp_write(void *mem, uint32_t adr, uint8_t value) {
    (void)mem;
    g_bus_master += speed(adr); ++g_bus_count;
    on_bus(&g_m->cpu, adr, value);
    bus_write(adr, value);
}

static void note_register(const CpuState *cpu, uint32_t adr) {
    ++g_bus_calls;
    if (!(adr & 0x400000) && (uint16_t)adr >= 0x2000 && (uint16_t)adr < 0x6000) note_bus(cpu);
}
uint8 cpu_read8_paced(CpuState *cpu, uint8 bank, uint16 addr) {
    uint32_t adr = ((uint32_t)bank << 16) | addr;
    note_register(cpu, adr);
    cpu->master_cycles += speed(adr);
    const uint8_t value = bus_read(adr);
    on_bus(cpu, adr, value);
    return value;
}
/* The SPC must have run up to the start of the instruction that writes a port. */
static uint64_t g_apu_synced;
uint8_t *cart_getRomPtr(Cart *cart, uint8_t bank, uint16_t addr) {
    (void)cart;
    return &g_rom[(((bank & 0x7fu) << 15) | (addr & 0x7fff)) % ROM_SIZE];
}
uint64_t g_apu_last_sync_master;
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
    uint32_t adr = ((uint32_t)bank << 16) | addr;
    note_register(cpu, adr);
    cpu->master_cycles += speed(adr);
    on_bus(cpu, adr, value);
    bus_write(adr, value);
}

uint16 cpu_read16_paced(CpuState *cpu, uint8 bank, uint16 addr) {
    const uint32_t low = (uint32_t)bank << 16 | addr, high = (uint32_t)bank << 16 | (uint16_t)(addr + 1);
    note_register(cpu, low);
    cpu->master_cycles += speed(low) + speed(high);     /* both, then the access */
    const uint8_t value = bus_read(low), upper = bus_read(high);
    on_bus(cpu, low, upper);
    return (uint16)(value | upper << 8);
}
void cpu_write16_paced(CpuState *cpu, uint8 bank, uint16 addr, uint16 value) {
    check_apu_synced(bank, addr);
    const uint32_t low = (uint32_t)bank << 16 | addr, high = (uint32_t)bank << 16 | (uint16_t)(addr + 1);
    note_register(cpu, low);
    cpu->master_cycles += speed(low) + speed(high);
    on_bus(cpu, low, (uint8_t)(value >> 8));
    bus_write(low, (uint8_t)value);
    bus_write(high, (uint8_t)(value >> 8));
}

/* ---- Framework services the replacements use ---------------------------------- */

static uint64_t g_hdma_event = UINT64_MAX;
static unsigned g_hdma_clocks, g_hdma_served;
void snes_sync_master_clock(Snes *snes, uint64_t clock) { snes->beamMasterLast = clock; }
/* Derived from the beam, like the driver's: a passed slot is not reported. */
uint64_t snes_beam_frame_driver_next_hdma_event(bool *init) {
    *init = false;
    return g_snes->beamMasterLast <= g_hdma_event ? g_hdma_event : UINT64_MAX;
}
void snes_beam_frame_driver_service_hdma_event(bool init, uint64_t event) {
    (void)init; (void)event;
    g_m->cpu.master_cycles += g_hdma_clocks;
    g_hdma_event = UINT64_MAX;
    ++g_hdma_served;
}
static bool g_hdma_continue;
SnesBeamSlot snes_beam_frame_driver_continue_past_slot(bool init, uint64_t event) {
    if (g_hdma_continue) snes_beam_frame_driver_service_hdma_event(init, event);
    return g_hdma_continue ? SNES_BEAM_SLOT_CONTINUE : SNES_BEAM_SLOT_REFUSED;
}
/* The next slot or interrupt; the window itself also stops at the next refresh. */
uint64_t snes_beam_frame_driver_quiet_until(void) {
    bool init;
    const uint64_t slot = snes_beam_frame_driver_next_hdma_event(&init);
    return g_m->nmi_period && g_m->next_nmi < slot ? g_m->next_nmi : slot;
}
void snes_refresh_state_get(uint64_t *phase, uint64_t *upto) {
    *phase = g_m->refresh_phase; *upto = g_m->refresh_upto;
}
uint32_t interp_bridge_recovered_pc(void) { return g_entered_pc; }
int interp816_opcode_hook(uint32_t addr) { (void)addr; return 0; }

/* DRAM refresh: 40 clocks per scanline, the stall itself included. The original
 * settles after every instruction, so a replacement must do the same. */
void snes_refresh_charge(void) {
    uint64_t *clock = &g_m->cpu.master_cycles;
    g_m->refresh_phase += *clock - g_m->refresh_upto;
    while (g_m->refresh_phase >= 1364) {
        g_m->refresh_phase += 40 - 1364;
        *clock += 40;
    }
    g_m->refresh_upto = *clock;
}

static bool nmi_due(void) {
    return g_m->nmi_period && g_m->cpu.master_cycles >= g_m->next_nmi;
}
int interp_bridge_lle_master_deadline_reached(const CpuState *cpu) {
    (void)cpu;
    ++g_settled;
    g_at_boundary = true;
    return nmi_due();
}
RecompReturn interp_bridge_lle_yield_unwind(CpuState *cpu, uint32 pc24) {
    note_bus(cpu);
    g_yield_pc = pc24;
    g_yield_deadline = nmi_due();
    g_at_boundary = false;
    ++g_c_yields;
    return YIELD;
}

/* interp_tier_run_call_frame below never replaces its first instruction. */
void interp_bridge_run_original_next(uint32_t pc24) { (void)pc24; }
bool interp_bridge_in_interrupt_body(void) { return false; }
bool interp_bridge_interrupt_boundary(CpuState *cpu, uint32_t pc24) {
    (void)cpu; (void)pc24;
    return false;
}

/* Every PC the sprite presentation observes. The original run logs them as it
 * interprets. The replacement run logs only what the C reports, so a missing,
 * repeated or displaced observation is a divergence. */
static bool is_observed(uint32_t pc) {
    switch (pc & 0x7fffff) {
    case 0x0082ca: case 0x008823: case 0x008841: case 0x008a3d: case 0x008ae1:
    case 0x008b09: case 0x008c12: case 0x009e9e: case 0x009eec: case 0x00dfc0:
    case 0x00e525: case 0x00e55e: case 0x00e5a6: case 0x00e60b: case 0x00e635:
    case 0x00e776: case 0x01a5cc: case 0x01ae70: case 0x01aea1: case 0x01aefc:
    case 0x01af2d: case 0x01af58: case 0x04efc1: case 0x05977a:
        return true;
    default:
        return false;
    }
}
void KdcObserveSprites(const CpuState *cpu, uint32_t pc) {
    (void)cpu;
    if (is_observed(pc)) log_event(0x800000u | pc, true);
}
void KdcObserveProjection(const CpuState *cpu, uint32_t pc) {
    KdcObserveSprites(cpu, pc);
}

/* Points where optional features act. The stub handler treats both runs alike:
 * it reports the point, may edit A, and may skip ahead as the features do. */
/* Inside a routine (KdcFlowOnInside): the interpreter is hooked there with replacements too,
 * for a routine that it goes on with after a frame's end. */
static bool is_inside_point(uint32_t pc) {
    switch (pc & 0x7fffff) {
    case 0x01805c: case 0x0180f0: case 0x01b048: case 0x01b24f: case 0x01ba62: case 0x01c2c4: case 0x01c30f:
    case 0x02c5e2:
        return true;
    default:
        return false;
    }
}
static bool is_flow_point(uint32_t pc) {
    switch (pc & 0x7fffff) {
    case 0x00f0ff: case 0x00f120: case 0x00f141: case 0x00f15d: case 0x00f1df:
    case 0x00f256: case 0x00f266: case 0x00f48c: case 0x008f5b: case 0x00c168:
    case 0x00c988: case 0x00d4fd: case 0x00d6e8: case 0x00d703: case 0x00d718:
    case 0x00d733: case 0x00d843: case 0x00d85b: case 0x01a619: case 0x01a680:
    case 0x01a93a: case 0x01aa0e: case 0x01bfa9: case 0x01bfb5: case 0x01c005: case 0x01c04c:
    case 0x028a4f: case 0x02b14b: case 0x02b1ca: case 0x03afd8: case 0x03b647: case 0x03b64b: case 0x03b651:
    case 0x03b675: case 0x03b74e: case 0x03b836: case 0x03b83e: case 0x03bbd8:
    case 0x03cf26: case 0x03d495: case 0x03d50a: case 0x03d518: case 0x03dd22:
    case 0x03dfc0: case 0x0482b2: case 0x04cd38: case 0x06fc95:
        return true;
    default:
        return false;
    }
}
void KdcHapticsObserve(const CpuState *cpu, KdcHapticEvent event) { (void)cpu; (void)event; }
static bool g_flow_edits, g_flow_redirects;
uint32_t KdcFlowReach(CpuState *cpu, uint32_t pc) {
    static const uint32_t kRedirects[][2] = {
        { 0x80c988, 0x80c999 }, { 0x80d843, 0x80d84c }, { 0x80d85b, 0x80d864 },
        { 0x80f0ff, 0x80f1db }, { 0x80f1df, 0x80f256 }, { 0x82b14b, 0x82b1c9 },
        { 0x82b1ca, 0x82b270 }, { 0x83b836, 0x83b824 }, { 0x8482b2, 0x8482c3 },
        { 0x86fc95, 0x86fcff },
    };
    log_event(0x800000u | pc, true);
    if (g_flow_edits) cpu->A &= 3;
    for (unsigned i = 0; g_flow_redirects && i < sizeof(kRedirects) / sizeof(kRedirects[0]); ++i)
        if (((kRedirects[i][0] ^ pc) & 0x7fffff) == 0) return kRedirects[i][1];
    return 0;
}

/* ---- Units ------------------------------------------------------------------- */

enum { RANGES = 12 };
typedef struct Unit {
    const char *name;
    uint32_t pc;
    uint8_t frame;
    RecompReturn (*fn)(CpuState *);
    void (*setup)(void);
    uint16_t range[RANGES][2];   /* original code bytes, end exclusive */
    unsigned cases;
    bool block;                  /* ends when the PC leaves `range` */
    bool controls;               /* a loop over frames: ends after a few waits */
} Unit;
extern const Unit kUnits[];
extern const unsigned kUnitCount;

/* The entries that decomp_special_floors.c registers, as units. */
enum { MAX_FLOOR_UNITS = 256 };
static Unit g_floor_units[MAX_FLOOR_UNITS];
static unsigned g_floor_entered[MAX_FLOOR_UNITS];
/* The entries that decomp_aim_controls.c registers. */
enum { MAX_AIM_UNITS = 64 };
static Unit g_aim_units[MAX_AIM_UNITS];
static uint8_t g_is_unit[0x800000 / 8];
static void setup_floor(void);
static void setup_controls(void);
static bool index_units(void) {
    if (kdc_special_floor_entry_count > MAX_FLOOR_UNITS) return false;
    for (unsigned i = 0; i < kUnitCount; ++i)
        g_is_unit[(kUnits[i].pc & 0x7fffff) >> 3] |= (uint8_t)(1u << (kUnits[i].pc & 7));
    for (unsigned i = 0; i < kdc_special_floor_entry_count; ++i) {
        const KdcFloorEntry *entry = &kdc_special_floor_entries[i];
        g_floor_units[i] = (Unit){ .name = "special floor", .pc = entry->pc,
            .frame = entry->frame_size, .fn = entry->body, .setup = setup_floor };
        g_is_unit[(entry->pc & 0x7fffff) >> 3] |= (uint8_t)(1u << (entry->pc & 7));
    }
    if (kdc_aim_control_entry_count > MAX_AIM_UNITS) return false;
    for (unsigned i = 0; i < kdc_aim_control_entry_count; ++i) {
        const KdcAimEntry *entry = &kdc_aim_control_entries[i];
        g_aim_units[i] = (Unit){ .name = "aiming controls", .pc = entry->pc,
            .frame = entry->frame_size, .fn = entry->body, .setup = setup_controls,
            .controls = true };
        g_is_unit[(entry->pc & 0x7fffff) >> 3] |= (uint8_t)(1u << (entry->pc & 7));
    }
    return true;
}
static Unit g_inside_units[INSIDE_COUNT];
static const Unit *find_inside(uint32_t pc) {
    for (unsigned i = 0; i < INSIDE_COUNT; ++i) {
        if (((inside_pc(i) ^ pc) & 0x7fffff) != 0) continue;
        ++g_inside_entered; ++g_inside_hits[i];
        g_inside_units[i] = (Unit){ .name = "inside", .pc = inside_pc(i), .frame = i < POLLS ? 2 : 3,
            .fn = i < 2 ? KdcHleFramePoll : i < POLLS ? KdcHleBlankPoll : KdcHleTaskFrameReturn };
        return &g_inside_units[i];
    }
    return NULL;
}
static const Unit *find_unit(uint32_t pc) {
    if (g_stage4_oracle && g_use_replacements && GuestStage4()) {
        const Unit *inside = find_inside(pc);
        if (inside) return inside;
    }
    pc &= 0x7fffff;
    if (!(g_is_unit[pc >> 3] >> (pc & 7) & 1)) return NULL;
    for (unsigned i = 0; i < kUnitCount; ++i)
        if ((kUnits[i].pc & 0x7fffff) == pc) return &kUnits[i];
    for (unsigned i = 0; i < kdc_special_floor_entry_count; ++i)
        if ((g_floor_units[i].pc & 0x7fffff) == pc) { ++g_floor_entered[i]; return &g_floor_units[i]; }
    for (unsigned i = 0; i < kdc_aim_control_entry_count; ++i)
        if ((g_aim_units[i].pc & 0x7fffff) == pc) { return &g_aim_units[i]; }
    return NULL;
}

/* ---- Execution ------------------------------------------------------------------ */

static Interp816 *s_ip;

/* These run whole game frames, with tasks and waits, or load scenery. No C calls
 * them, so both runs take an RTL instead, after registers and the words that game
 * code waits for have changed. */
static unsigned g_wait_limit;    /* aiming controls: waits before the run ends; else 0 */
static bool is_wait(uint32_t pc) {
    if (g_wait_limit) switch (pc & 0x7fffff) {
    case 0x008f5b: case 0x00cc81: case 0x00e445: case 0x03ae80: case 0x03b33d: case 0x03c8dd:
        return true;
    }
    switch (pc & 0x7fffff) {
    case 0x008f78: case 0x008fb6: case 0x009120: case 0x009208: case 0x00cbf9:
    case 0x00ce45: case 0x00d2fe: case 0x00d7b5: case 0x02db9a: case 0x03ad71:
    case 0x03ae8c:
        return true;
    default:
        return false;
    }
}
static void pass_frames(void) {
    uint32_t v = (g_m->wait_seed + ++g_m->waits) * 0x9e3779b9u;
    v ^= v >> 15;
    CpuState *c = &g_m->cpu;
    if ((g_m->pc & 0x7fffff) != 0x008f78 || (v & 1)) {
        c->A = (uint16_t)v; c->X = (uint16_t)(v >> 3); c->Y = (uint16_t)(v >> 9);
        c->P = (uint8_t)((c->P & ~(CPU_P_Z | CPU_P_C | CPU_P_N)) | (v >> 20 & (CPU_P_Z | CPU_P_C)));
        cpu_p_to_mirrors(c);
    }
    static const uint16_t kWaitedFor[] = {  /* fade, warp, sky and cup scenes */
        0x00ab, 0x699c, 0x6a30, 0x6b88 };
    for (unsigned i = 0; i < 4; ++i) {
        g_m->wram[kWaitedFor[i]] = (uint8_t)(v >> (24 + i) & 1);
        g_m->wram[kWaitedFor[i] + 1] = 0;
    }
    if (g_wait_limit) {                          /* the pad and the fade */
        static const uint16_t kPresses[] = { 0x80, 0x8000, 0x1000, 0x2000, 0x10, 0x20, 0x800, 0x400 };
        uint16_t held = (uint16_t)((v >> 3 & 0x0f00) & (v >> 11));
        uint16_t pressed = (v >> 9 & 3) ? 0 : kPresses[v >> 25 & 7];
        if ((v >> 12 & 3) == 0) held |= 0x4000;
        if ((v >> 14 & 3) == 0) held |= 0x8000;
        held |= pressed;
        g_m->wram[0x67] = (uint8_t)held; g_m->wram[0x68] = (uint8_t)(held >> 8);
        g_m->wram[0x6b] = (uint8_t)pressed; g_m->wram[0x6c] = (uint8_t)(pressed >> 8);
        g_m->wram[0x7e] = (v >> 28 & 1) ? 0x80 : 0x0f;
    }
    /* Now and then the camera is almost at one of the points it scrolls to. */
    static const uint16_t kTargets[][2] = {
        { 0xda58, 0xda5c }, { 0xecbb, 0xecbd }, { 0xd972, 0xd97a }, { 0xd974, 0xd97c } };
    if ((v >> 5 & 7) == 0) {
        const uint16_t *at = kTargets[v >> 16 & 3];
        uint16_t x = (uint16_t)((g_m->wram[at[0]] | g_m->wram[at[0] + 1] << 8) - 0x80 + (v >> 18 & 3));
        uint16_t y = (uint16_t)((g_m->wram[at[1]] | g_m->wram[at[1] + 1] << 8) + 0x70 + (v >> 20 & 3));
        g_m->wram[0x38ac] = (uint8_t)x; g_m->wram[0x38ad] = (uint8_t)(x >> 8);
        g_m->wram[0x38ae] = (uint8_t)y; g_m->wram[0x38af] = (uint8_t)(y >> 8);
    }
    g_m->wram[0x5f] = g_m->wram[0x61] = (uint8_t)((g_m->wait_seed & 3) && (v >> 8 & 31) == 0 ? 0x80 : 0);
}

static void step_original(void) {
    CpuState *c = &g_m->cpu;
    if (is_inside_point(g_m->pc) ||
        (!g_use_replacements && is_flow_point(g_m->pc) && !is_wait(g_m->pc))) {
        uint32_t next = KdcFlowReach(c, g_m->pc);
        if (next) { g_m->pc = next; return; }
    }
    if (is_wait(g_m->pc)) {
        pass_frames();
        g_m->pc = (g_m->pc & 0x800000) | 0x008462;
    }
    trace(g_m->pc);
    if (!g_use_replacements && is_observed(g_m->pc))
        log_event(0x800000u | g_m->pc, true);
    if (!s_ip) s_ip = interp816_init(NULL, interp_read, interp_write);
    Interp816 *ip = s_ip;
    ip->a = c->A; ip->x = c->X; ip->y = c->Y; ip->sp = c->S; ip->dp = c->D;
    ip->db = c->DB; ip->k = (uint8_t)(g_m->pc >> 16); ip->pc = (uint16_t)g_m->pc;
    ip->e = c->emulation;
    ip->waiting = ip->stopped = false;           /* a discarded case may STP */
    interp816_setFlags(ip, c->P);
    if (!g_use_replacements) {
        /* Mark opcode and operand bytes; at most four per instruction. */
        uint8_t op = bus_read(g_m->pc);
        unsigned mode = SNES_OP_MODE[op], length = 2;
        bool m = c->m_flag, x = c->x_flag;
        if (mode == SNES_MODE_IMP || mode == SNES_MODE_ACC) length = 1;
        else if (mode == SNES_MODE_IMM) {
            bool index = op == 0xa0 || op == 0xa2 || op == 0xc0 || op == 0xe0;
            length = (op == 0xc2 || op == 0xe2) ? 2
                   : (op == 0x44 || op == 0x54) ? 3 : (index ? x : m) ? 2 : 3;
        } else if (mode == SNES_MODE_LONG || mode == SNES_MODE_LONG_X) length = 4;
        else if (mode == SNES_MODE_ABS || mode == SNES_MODE_ABS_X ||
                 mode == SNES_MODE_ABS_Y || mode == SNES_MODE_REL16 ||
                 mode == SNES_MODE_INDIR || mode == SNES_MODE_INDIR_X) length = 3;
        for (unsigned i = 0; i < length; ++i) {
            uint32_t at = (g_m->pc + i) & 0x7fffff;
            g_pending[at >> 3] |= (uint8_t)(1u << (at & 7));
        }
    }
    g_bus_master = 0; g_bus_count = 0;
    unsigned cycles = (unsigned)interp816_runOpcode(ip);
    unsigned internal = cycles > g_bus_count ? cycles - g_bus_count : 0;
    c->A = ip->a; c->X = ip->x; c->Y = ip->y; c->S = ip->sp; c->D = ip->dp;
    c->DB = ip->db; c->PB = ip->k; c->emulation = ip->e;
    c->P = interp816_getFlags(ip);
    cpu_p_to_mirrors(c);
    c->cycles += cycles;
    c->master_cycles += g_bus_master + (uint64_t)internal * 6u;
    snes_refresh_charge();
    g_m->pc = (uint32_t)ip->k << 16 | ip->pc;
}

/* What the game's NMI handler does to the state these routines wait on. */
static void deliver_nmi(void) {
    uint8_t *w = g_m->wram;
    log_event(g_m->pc, true);
    w[0x26] = w[0x27] = 0;                          /* byte budget */
    w[0x22] = w[0x24]; w[0x23] = w[0x25];           /* ring drained */
    w[0x2a] = 0xff; w[0x2b] = 0xff;                 /* buffer drained */
    w[0x4d] = 1; w[0x4e] = 0;
    g_m->next_nmi = g_m->cpu.master_cycles + g_m->nmi_period;
}

/* Where an RTS or RTL popping `frame` bytes that end at `end` goes. */
static uint32_t return_address(uint16_t end, uint8_t frame) {
    uint16_t s = (uint16_t)(end - frame);
    uint16_t pc = (uint16_t)(g_m->wram[(uint16_t)(s + 1)] |
                             g_m->wram[(uint16_t)(s + 2)] << 8);
    uint8_t bank = frame == 3 ? g_m->wram[(uint16_t)(s + 3)]
                              : (uint8_t)(g_m->pc >> 16);
    return (uint32_t)bank << 16 | (uint16_t)(pc + 1);
}

static const Unit *g_block;      /* the unit under test, if it is a block */
static bool in_block(const Unit *u, uint32_t pc) {
    if (((pc ^ u->pc) & 0x7f0000) != 0) return false;
    for (unsigned r = 0; r < RANGES; ++r)
        if ((uint16_t)pc >= u->range[r][0] && (uint16_t)pc < u->range[r][1]) return true;
    return false;
}

/* Bytes a continuation's routine saved above its return frame. */
static unsigned g_saved;

/* Run from g_m->pc until the frame on the stack has been consumed. Below the
 * outermost level an interrupt or a C yield unwinds to that level. */
/* Below a compiled caller the port decodes a whole stream in one step and runs
 * past the frame's deadline. C hands such calls to the interpreter instead. */
enum { STREAM_DECODER = 0x809f18, TASK_DISPATCHER = 0x80e434 };
static unsigned g_dispatched;    /* calls C has made and is waiting for */
static bool g_compiled_call;     /* a compiled caller, not the interpreter, enters next */
static uint32_t g_called[512];   /* PCs replaced for compiled callers */
static unsigned g_called_count;
static bool is_called(uint32_t pc) {
    for (unsigned i = 0; i < g_called_count; ++i)
        if (((g_called[i] ^ pc) & 0x7fffff) == 0) return true;
    return false;
}
static RecompReturn run_frame(uint8_t frame, bool outermost, bool suppress) {
    const uint16_t end_s = (uint16_t)(g_m->cpu.S + frame + (outermost ? g_saved : 0));
    const uint32_t ret = return_address(end_s, frame);
    for (;;) {
        if (g_m->cpu.S == end_s && g_m->pc == ret) return RECOMP_RETURN_NORMAL;
        if (outermost && g_block && !in_block(g_block, g_m->pc)) return RECOMP_RETURN_NORMAL;
        if (outermost && g_wait_limit &&
            (g_m->waits >= g_wait_limit || (g_m->pc & 0x7fffff) == 0x00843e))
            return RECOMP_RETURN_NORMAL;         /* or on the long jump out of the hole */
        if (g_m->capped || g_m->failed || ++g_m->steps > g_step_budget) {
            g_m->capped = true;
            return YIELD;
        }
        if (nmi_due()) {
            if (!outermost) {
                g_yield_pc = g_m->pc;
                g_yield_deadline = true;
                return YIELD;
            }
            deliver_nmi();
        }
        if (g_dispatched && ((g_m->pc ^ STREAM_DECODER) & 0x7fffff) == 0) {
            if (!g_m->failed) fprintf(stderr, "C called the stream decoder; it cannot pause there\n");
            g_m->failed = true;
        }
        const Unit *unit = g_use_replacements && !suppress && !(g_wait_limit && is_wait(g_m->pc))
                               ? find_unit(g_m->pc) : NULL;
        suppress = false;
        if (!unit) { step_original(); continue; }

        const uint16_t entry_s = g_m->cpu.S;
        const uint32_t entry_pc = g_m->pc;
        const bool compiled = g_compiled_call;
        g_compiled_call = false;
        const uint8_t entry_pb = g_m->cpu.PB = (uint8_t)(g_m->pc >> 16);
        g_entered_pc = entry_pc;
        ++g_c_calls;
        RecompReturn r = unit->fn(&g_m->cpu);
        if (r == RECOMP_RETURN_NORMAL) {
            /* Continue where the unit's own RTS or RTL went, like the port. An RTS
             * stays in the unit's bank, whatever bank its last call returned from. */
            g_m->pc = entry_pc;
            const uint32_t unit_ret = return_address(g_m->cpu.S, unit->frame);
            /* The older units leave PB to the caller, which pops the frame. */
            if (g_m->cpu.PB == entry_pb) g_m->cpu.PB = (uint8_t)(unit_ret >> 16);
            const bool switches_stack = unit->fn == KdcHleContextRestore;
            if ((g_m->cpu.S < entry_s + unit->frame && !switches_stack) || g_m->cpu.PB != unit_ret >> 16) {
                fprintf(stderr, "%s: bad return S=%04X PB=%02X\n", unit->name,
                        g_m->cpu.S, g_m->cpu.PB);
                g_m->failed = true;
            }
            g_m->pc = unit_ret;
        } else if (!outermost && (g_yield_deadline || compiled)) {
            return YIELD;
        } else {
            /* A deadline leaves every run; any other yield resumes in the run that
             * entered the body. One to the body's own PC declines: the interpreter
             * executes that instruction. Below a compiled caller it instead unwinds
             * to the interpreter, which enters the body again. */
            snes_refresh_charge();   /* as the port does before the next opcode */
            suppress = !compiled && !g_yield_deadline &&
                       ((g_yield_pc ^ entry_pc) & 0x7fffff) == 0;
            g_m->pc = g_yield_pc;
        }
    }
}

RecompReturn cpu_dispatch_call_pc_pushed(CpuState *cpu, uint32 pc24, uint32 site,
                                         uint8 frame, uint32 *ret) {
    (void)cpu; (void)site; (void)ret;
    g_m->pc = pc24;
    if (((pc24 ^ TASK_DISPATCHER) & 0x7fffff) != 0 && !find_unit(pc24)) {
        if (!g_m->failed) fprintf(stderr, "C called $%06X, which is not recovered\n", (unsigned)pc24);
        g_m->failed = true;
    }
    ++g_dispatched;
    g_compiled_call = g_use_replacements && is_called(pc24);
    RecompReturn r = run_frame(frame, false, false);
    --g_dispatched;
    return r;
}
RecompReturn interp_tier_run_call_frame(CpuState *cpu, uint32 pc24, uint32 site,
                                        uint8 frame, uint32 *ret) {
    (void)cpu; (void)site; (void)ret;
    g_m->pc = pc24;
    return run_frame(frame, false, true);
}

/* ---- State generation -------------------------------------------------------- */

static uint64_t s_rng;
static uint32_t rnd(void) {
    s_rng ^= s_rng << 13; s_rng ^= s_rng >> 7; s_rng ^= s_rng << 17;
    return (uint32_t)(s_rng >> 16);
}
static uint32_t below(uint32_t n) { return rnd() % n; }
static int32_t range(int32_t lo, int32_t hi) { return lo + (int32_t)below((uint32_t)(hi - lo + 1)); }
static bool chance(uint32_t percent) { return below(100) < percent; }

static void put(uint32_t at, uint32_t v) {
    g_start.wram[at] = (uint8_t)v;
    g_start.wram[at + 1] = (uint8_t)(v >> 8);
}
static uint16_t get(uint32_t at) {
    return (uint16_t)(g_start.wram[at] | g_start.wram[at + 1] << 8);
}
static uint8_t rom_byte(uint32_t adr) {
    return g_rom[((((adr >> 16) & 0x7f) << 15) | (adr & 0x7fff)) % ROM_SIZE];
}
static CpuState *start(void) { return &g_start.cpu; }

/* Execute an original routine while preparing a case. */
static void prepare_with(uint32_t pc) {
    CpuState saved = g_start.cpu;
    uint32_t period = g_start.nmi_period;
    g_m = &g_start;
    g_trace = NULL;
    g_use_replacements = false;
    g_start.nmi_period = 0;
    g_step_budget = 400000;
    g_start.cpu.S -= 3;
    put(g_start.cpu.S + 1u, 0x8fff);
    g_start.wram[(uint16_t)(g_start.cpu.S + 3)] = 0x80;
    g_start.pc = pc;
    (void)run_frame(3, true, false);
    /* Time goes on: the refresh and interrupt clocks are not rewound. */
    saved.cycles = g_start.cpu.cycles;
    saved.master_cycles = g_start.cpu.master_cycles;
    g_start.cpu = saved;
    g_start.nmi_period = period;
    g_start.steps = 0;
    g_start.log_count = 0;
}

enum { SLOTS = 64 };
static unsigned s_type_of_priority[5][256], s_type_count[5];

/* No type inside the game's table has priority zero, but the list exists; two
 * indices past the table's end read as such and reach it. */
static void index_task_types(void) {
    for (unsigned type = 0; type < 0x100; ++type) {
        unsigned priority = rom_byte(0x80ed3a + 4 * type + 3);
        if (priority <= 8 && !(priority & 1))
            s_type_of_priority[priority / 2][s_type_count[priority / 2]++] = type;
    }
}
static unsigned random_type(void) {
    unsigned p;
    do p = below(5); while (!s_type_count[p]);
    return s_type_of_priority[p][below(s_type_count[p])];
}

static void task_arrays(unsigned live_percent) {
    unsigned live = 0;
    for (unsigned i = 0; i < SLOTS; ++i) {
        bool on = chance(live_percent) || i == 1;
        if (i == 5) on = false;
        put(0x4e1c + 2 * i, on ? below(6) : 0xffff);
        put(0x4e9c + 2 * i, on ? 2 * below(5) : 0xffff);
        put(0x4f1c + 2 * i, 2 * below(SLOTS));
        put(0x679c + 2 * i, on && chance(50) ? 2 * below(5) : 0xffff);
        live += on;
    }
    put(0x6820, live);
    put(0x681e, chance(50) ? 0xffff : below(3));
    put(0x681c, below(4));
    put(0x6824, 10); put(0x6822, 5);
    for (unsigned dp = 0xec; dp <= 0xf4; dp += 2)
        put(start()->D + dp, 2 * below(SLOTS));
}

static void setup_plain(void) {
    put(0x1807, 2 * below(2)); put(0x180b, 2 * below(2));
}
static void setup_task_create(void) {
    task_arrays(chance(20) ? 98 : 40);
    start()->A = (uint16_t)random_type();
}
static void setup_task_create_in_slot(void) {
    setup_task_create();
    start()->Y = 10;
}
static void setup_task_free(void) {
    task_arrays(60);
    unsigned slot = below(SLOTS);
    put(0x4e9c + 2 * slot, 2 * below(5));
    start()->Y = (uint16_t)(2 * slot);
}
static void setup_task_suspend(void) { task_arrays(1 + below(90)); }
static void setup_task_clone(void) {
    setup_task_create();
    put((uint16_t)(start()->D + 0xd2), 2 * below(SLOTS));
    put(get((uint16_t)(start()->D + 0xd2)) + 0x4e1c, random_type());
}
static void setup_task_clone_stop(void) {
    setup_task_clone();
    start()->X = get((uint16_t)(start()->D + 0xd2));
    start()->Y = (uint16_t)(2 * below(SLOTS));
}
static void setup_task_resume_all(void) {
    task_arrays(1 + below(90));
    unsigned suspended = 0;
    put(0x679c, 4);
    for (unsigned i = 0; i < SLOTS; ++i) suspended += !(get(0x679c + 2 * i) & 0x8000);
    put(0x681c, suspended);
}
static void setup_task_resume_one(void) { setup_task_free(); }
static void setup_task_find(void) { task_arrays(70); start()->A = (uint16_t)below(8); }

/* Synthetic tasks in WRAM bank $7E. DB = $7E and D = $1E00 while they run. */
enum { CODE_COUNT = 0xf000, CODE_CREATE = 0xf010, CODE_TASK = 0xf060, CODE_FREE = 0xf0a0 };
static void assemble_tasks(void) {
    static const uint8_t count[] = { 0xee,0x00,0xe0, 0x6b };          /* INC $E000 */
    static const uint8_t create[] = {
        0xad,0x02,0xe0, 0xc9,0x06,0x00, 0xb0,0x23,                    /* if made < 6 */
        0xee,0x02,0xe0, 0x0a, 0xaa, 0xbd,0x10,0xe0,                   /* A = type list */
        0x22,0xba,0xdf,0x80,                                          /* create */
        0xa9,0x60,0xf0, 0x99,0x9c,0x4f, 0xa9,0x7e,0x00, 0x99,0x1c,0x50,
        0xad,0x04,0xe0, 0x99,0x9c,0x52,                               /* delay */
        0xea, 0xea, 0x6b };
    static const uint8_t task[] = {
        0xee,0x06,0xe0, 0xa9,0x05,0x00, 0x22,0x37,0xe4,0x80,          /* yield */
        0xee,0x08,0xe0, 0xa9,0x07,0x01, 0x22,0x37,0xe4,0x80,          /* yield */
        0xa4,0xd2, 0x22,0x60,0xe0,0x80, 0x6b };                       /* free self */
    static const uint8_t release[] = { 0x22,0x60,0xe0,0x80, 0x6b };
    memcpy(g_start.wram + CODE_COUNT, count, sizeof(count));
    memcpy(g_start.wram + CODE_CREATE, create, sizeof(create));
    memcpy(g_start.wram + CODE_TASK, task, sizeof(task));
    memcpy(g_start.wram + CODE_FREE, release, sizeof(release));
    g_start.wram[CODE_CREATE + 7] = sizeof(create) - 9;               /* to RTL */
}
static void setup_task_frame(void) {
    static const uint16_t callbacks[] = { 0, 0, CODE_COUNT, CODE_CREATE, CODE_FREE };
    assemble_tasks();
    start()->D = 0x1e00; start()->DB = 0x7e;
    put(0xe002, chance(30) ? 6 : 0);
    put(0xe004, below(3) - 1u);
    for (unsigned i = 0; i < 8; ++i) put(0xe010 + 2 * i, random_type());
    unsigned live = 0, density = below(4) ? below(50) : 0;
    for (unsigned i = 0; i < SLOTS; ++i) {
        bool on = i != 5 && chance(density);
        put(0x4e1c + 2 * i, on ? below(6) : 0xffff);
        put(0x4e9c + 2 * i, on ? 2 * below(5) : 0xffff);
        put(0x4f9c + 2 * i, chance(50) ? CODE_TASK : CODE_COUNT);
        put(0x501c + 2 * i, 0x7e);
        put(0x529c + 2 * i, below(4) - 1u);
        put(0x509c + 2 * i, on ? callbacks[below(5)] : 0);
        put(0x511c + 2 * i, 0x7e);
        put(0x519c + 2 * i, on ? callbacks[below(5)] : 0);
        put(0x521c + 2 * i, 0x7e);
        live += on;
    }
    put(0x6820, live);
    put(0x681e, 0xffff);
    put(0x6824, 10); put(0x6822, 5);
}

/* A list the game itself passes: LDA #address / JSL $80:8696. */
static bool find_list_call(uint16_t *address, uint8_t *bank) {
    uint32_t at = rnd() % (ROM_SIZE - 8);
    for (unsigned i = 0; i < ROM_SIZE - 8; ++i, at = (at + 1) % (ROM_SIZE - 8)) {
        const uint8_t *r = g_rom + at;
        if (r[0] == 0xa9 && r[2] >= 0x80 && r[3] == 0x22 && r[4] == 0x96 &&
            r[5] == 0x86 && r[6] == 0x80) {
            *address = (uint16_t)(r[1] | r[2] << 8);
            *bank = (uint8_t)(0x80 | at >> 15);
            return true;
        }
    }
    return false;
}
static void upload_state(void) {
    start()->DB = chance(50) ? 0x7e : 0x00;
    put(0x007d, chance(8) ? 0x8081 : 0x0081);
    put(0x0026, chance(30) ? 0x1000 + below(0x500) : below(0x1000));
    unsigned write = 8 * below(64);
    put(0x0024, write);
    put(0x0022, chance(10) ? (write + 8) & 0x1ff : 8 * below(64));
    put(0x0028, 0xc000 + 2 * below(0x1000));
    put(0x002a, chance(15) ? 0xc000 + below(0x1000) : 0xf000);
}
static void setup_upload_list(void) {
    uint16_t address = 0; uint8_t bank = 0x80;
    upload_state();
    start()->D = chance(50) ? 0x1e00 : 0x1f13;
    if (chance(50) && find_list_call(&address, &bank)) {
        g_start.wram[(uint16_t)(start()->S + 3)] = bank;
        start()->A = address;
    } else {
        unsigned n = below(5);
        for (unsigned i = 0; i < n; ++i) g_start.wram[0x1000 + 8 * i] = (uint8_t)(3 * below(12));
        g_start.wram[0x1000 + 8 * n] = 0xff;
        start()->A = 0x1000;
    }
    start()->Y = 0;
    if (chance(25)) { start()->P |= CPU_P_M; cpu_p_to_mirrors(start()); }
}
static void setup_upload_queue(void) {
    upload_state();
    start()->D = chance(50) ? 0x1e00 : 0x1f13;
    start()->A = (uint16_t)(3 + below(0x20));
}
static void setup_reserve(void) { upload_state(); start()->A = (uint16_t)(2 * below(0x200)); }
static void setup_hdma(void) {
    upload_state();
    start()->A = (uint16_t)((start()->A & 0xff00) | below(8));
    start()->X = (uint16_t)(chance(50) ? 0x8000 + below(0x7000) : 0x0800 + below(0x700));
    if (chance(30)) { start()->P |= CPU_P_M; cpu_p_to_mirrors(start()); }
}
static void setup_palette(void) {
    start()->DB = chance(50) ? 0x7e : 0x00;
    start()->A = (uint16_t)(1 + below(0x40));
    start()->X = (uint16_t)(0x8000 + below(0x7000));
    start()->Y = (uint16_t)below(256);
}

static void sprite_queue(void) {
    start()->D = chance(50) ? 0x0000 : 0x1e00;
    put(0x2882, 0xffff);         /* no immediate layout ahead of the queue */
    prepare_with(0x808823);
}
static void setup_oam(void) {
    sprite_queue();
    unsigned used = chance(10) ? 128 : below(129);
    put(0x2c, 0x0600 + 4 * used);
    put(0x2e, 0x0800 + used / 4);
    g_start.wram[0x30] = 0x7e;
    g_start.wram[0x31] = (uint8_t)(0x80 >> 2 * (used & 3) | (used & 3 ? below(256) & 0xff << (8 - 2 * (used & 3)) : 0));
}
static void setup_balls(void) {
    sprite_queue();
    put(0xed07, chance(25));
    put(0x17ff, chance(85)); put(0x1801, below(2)); put(0x1807, 2 * below(2));
    put(0xd96a, chance(10) ? 1 : 0); put(0xd96c, chance(10) ? 1 : 2);
    put(0xd956, chance(10)); put(0xd958, 0);
    put(0x6a94, 1 + below(3)); put(0x6a96, 1 + below(3));
    for (unsigned i = 0; i < 4; ++i) {
        put(0x0b1e + 2 * i, below(9));
        put(0x6a98 + 2 * i, below(3) - 1u);
        put(0x6a9c + 2 * i, below(256)); put(0x6aa0 + 2 * i, below(224));
        put(0xd85a + 2 * i, chance(20) ? 0x11 : 0);
        for (unsigned base = 0xd8ae; base <= 0xd8be; base += 8) put(base + 2 * i, below(2));
    }
    if (chance(30)) { put(0xd8b6, get(0xd8b8)); put(0xd8ae, get(0xd8b0)); }
}
static void setup_overlay(void) {
    setup_balls();
    start()->X = (uint16_t)(2 * below(4));
}
static void occluders(void) {
    unsigned n = below(5);
    put(0xb6b8, n ? n : chance(50));
    for (unsigned i = 0; i < 16; ++i) {
        put(0xb6ba + 2 * i, i < n ? 2 * below(8) : 0xffff);
        put(0xb4f8 + 2 * i, 2 * below(32));
        put(0xb638 + 2 * i, 0x0200 + below(0x60));
        put(0xb678 + 2 * i, 0x0200 + below(0x60));
    }
    for (unsigned i = 0; i < 32; ++i) {
        put(0x589c + 2 * i, below(3)); put(0x599c + 2 * i, below(3));
    }
}
static void setup_course_objects(void) {
    sprite_queue();
    occluders();
    put(0xed07, chance(35));
    put(0x8b9a, 0x0400); put(0x38ac, 0x0200); put(0x38ae, 0x0200);
    put(0x6aca, 1 + below(3));
    put(0x6aee, chance(10) ? 0 : below(24)); put(0x6af0, 1 + below(5)); put(0x6af2, below(4));
    for (unsigned i = 0; i < 3; ++i) {
        put(0x6afa + 2 * i, 0x0200 + below(0x80)); put(0x6b00 + 2 * i, 0x01a0 + below(0x80));
        put(0x6b06 + 2 * i, below(8));
        put(0x6b12 + 2 * i, below(3)); put(0x6b1e + 2 * i, below(3));
    }
    for (unsigned i = 0; i < 24; ++i) {
        put(0x39da + 2 * i, 0x0200 + below(0x80)); put(0x3bda + 2 * i, 0x01a0 + below(0x80));
        put(0x3fda + 2 * i, below(8));
        put(0x45da + 2 * i, chance(50) ? 0 : 0x9000 + below(0x1000));
        put(0xbb46 + 2 * i, below(3)); put(0xc346 + 2 * i, below(3));
    }
}
/* Interrupted at a submission: a loop index in range and a staged bucket. */
static void setup_marker_submit(void) {
    setup_course_objects();
    put(start()->D, below(get(0x6aca)));
    start()->A = (uint16_t)below(10);
}
static void setup_trail_submit(void) {
    setup_course_objects();
    put(start()->D + 2u, below(get(0x6aee) + 1u));
    start()->A = (uint16_t)below(10);
}
static void setup_occluder(void) {
    occluders();
    uint16_t d = start()->D;
    put(d + 0x48, 0x0200 + below(0x60)); put(d + 0x4a, 0x0200 + below(0x60));
    put(d + 0x50, 0x01f0 + below(0x60)); put(d + 0x52, 0x0200 + below(0x60));
    put(d + 0x54, 0x30); put(d + 0x56, 0x20);
    put(d + 0x4e, 2 * below(32));
    put(d + 0x42, below(3)); put(d + 0x46, below(3));
}

static void setup_camera(void) {
    start()->D = 0x1e00;
    upload_state();
    start()->DB = 0x7e;
    int column = range(-40, 80), row = range(-40, 70);
    put(0x0086, (uint32_t)(column * 8 + range(0, 7)));
    put(0x0088, (uint32_t)(row * 8 + range(0, 7)));
    put(0x38b8, (uint32_t)column); put(0x38ba, (uint32_t)row);
    put(0x38bc, (uint32_t)(column + range(-3, 3)));
    put(0x38be, (uint32_t)(row + range(-3, 3)));
    put(0x8b9a, 0x0400);
    put(0x38ac, (uint32_t)(column * 8)); put(0x38ae, (uint32_t)(0x400 - row * 8));
    for (unsigned i = 0; i < 0x400; ++i) {
        unsigned first = below(64), last = chance(12) ? first : first + below(70);
        put(0x93b0 + 2 * i, first); put(0x9bb0 + 2 * i, last);
        put(0x8bb0 + 2 * i, below(0x1800));
    }
}
static void setup_ease(void) {
    int x = range(-64, 1024), y = range(-64, 1024);
    int spread = chance(50) ? 12 : 300;
    put(0x38ac, (uint32_t)(x - 0x80 + (chance(25) ? 0 : range(-spread, spread))));
    put(0x38ae, (uint32_t)(y + 0x70 + (chance(25) ? 0 : range(-spread, spread))));
    start()->A = (uint16_t)x; start()->X = (uint16_t)y;
}

/* A coordinate that is often on or beside a viewport edge. */
static uint16_t near_edge(int low, int high) {
    int at = chance(40) ? range(low, high) : (chance(50) ? low : high) + range(-2, 2);
    return (uint16_t)at;
}
static void setup_oam_upload(void) {
    start()->DB = 0x00;
    if (chance(80)) { start()->P |= CPU_P_M; cpu_p_to_mirrors(start()); }
}
static void setup_oam_upload_start(void) {
    setup_oam_upload();
    start()->P = (uint8_t)((start()->P & ~CPU_P_M) | CPU_P_X);
    start()->X = 1; start()->Y &= 0xff;
    cpu_p_to_mirrors(start());
}
static void setup_enqueue(void) {
    sprite_queue();
    for (unsigned i = 0; i < 10; ++i) put(0x2884 + i * 0x182 + 0x180, 2 * below(0x40));
    start()->A = (uint16_t)below(10);
    put(0x2880, below(10));
}
/* Random layout bytes, weighted toward values that end a layout. */
static void random_layouts(uint32_t at, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i)
        g_start.wram[at + i] = (uint8_t)(chance(25) ? 0x80 : chance(30) ? below(4) : rnd());
}
static void setup_expand(void) {
    setup_oam();
    random_layouts(0x9000, 0x400);
    start()->Y = (uint16_t)(0x9000 + below(0x300));
    if (chance(40)) g_start.wram[start()->Y] = 0x7e;   /* indirect attributes */
    start()->A = (uint16_t)(0x9000 + below(0x300));
    put(0x36, near_edge(-16, 256)); put(0x38, near_edge(-16, 224));
    put(0x40, 0x7e00 | below(256));
}
static void setup_expand_direct(void) {
    setup_expand();
    start()->X = near_edge(-16, 256); start()->Y = near_edge(-16, 224);
}
/* $80:8A3D runs with P, D and DB saved below its return address. */
static void setup_expand_loop(void) {
    setup_expand();
    CpuState *c = start();
    c->X = get(0x2c);
    put(0x32, 0x0800);
    c->D = 0; c->DB = 0x7e;
    c->S -= 4;
    g_saved = 4;
    g_start.wram[c->S + 1] = 0x7e;
    put(c->S + 2u, 0x1e00);
    g_start.wram[c->S + 4] = (uint8_t)(rnd() & 0xc3);
}
static void setup_consume(void) {
    sprite_queue();
    for (unsigned b = 0; b < 10; ++b) {
        unsigned n = below(4);
        put(0x2884 + b * 0x182 + 0x180, 2 * n);
        for (unsigned i = 0; i < n; ++i) {
            put(0x2884 + b * 0x182 + 2 * i, 0x8000 + below(0x7000));
            put(0x2884 + b * 0x182 + 0x80 + 2 * i, near_edge(-16, 256));
            put(0x2884 + b * 0x182 + 0x100 + 2 * i, near_edge(-16, 224));
        }
    }
}
static void setup_task_draw(void) {
    setup_enqueue();
    unsigned slot = 2 * below(SLOTS);
    put((uint16_t)(start()->D + 0xd2), slot);
    start()->X = (uint16_t)slot;
    put(0x0086, below(0x200)); put(0x0088, below(0x200)); put(0x009e, 0x7e);
    bool world = chance(50);
    put(0x5f1c + slot, near_edge(-48, 296) + (world ? get(0x86) : 0u));
    put(0x5f9c + slot, near_edge(-32, 280) + (world ? get(0x88) : 0u));
    put(0x611c + slot, below(3) - 1u); put(0x619c + slot, below(3) - 1u);
    put(0x5d9c + slot, chance(10) ? 0xffff : below(16));
    put(0x5e9c + slot, below(10));
}
static void setup_submit(void) {
    setup_enqueue();
    put(0x0086, chance(50) ? 0 : below(0x200)); put(0x0088, chance(50) ? 0 : below(0x200));
    start()->X = (uint16_t)(near_edge(-48, 296) + get(0x86));
    start()->Y = (uint16_t)(near_edge(-32, 280) + get(0x88));
}
static void setup_actor(void) {
    setup_enqueue();
    unsigned at = 2 * below(16);
    start()->X = (uint16_t)at;
    put((uint16_t)(start()->D + 0xdc), 0x9000); put((uint16_t)(start()->D + 0xde), 0x7e);
    put(0x087e + at, chance(10) ? 0xffff : 0); put(0x6a3e + at, chance(10));
    put(0x0b1e + at, below(10)); put(0x0b7e + at, chance(10) ? 0xffff : below(16));
    put(0x0b9e + at, 0x9000); put(0x0bbe + at, 0x7e);
    put(0x08de + at, chance(50) ? near_edge(-48, 296) : near_edge(-24, 296));
    put(0x08fe + at, chance(50) ? near_edge(-32, 280) : near_edge(-24, 280));
}
static void setup_cull(void) {
    setup_actor();
    start()->A = start()->Y = get(0x08fe + start()->X);
}
/* The scheduler resumes the task with Y = its slot. */
static void setup_reward(void) {
    setup_task_free();
    put((uint16_t)(start()->D + 0xd2), start()->Y);
    put(0x531c + start()->Y, 2 * below(SLOTS));
}
static void setup_shadow(void) {
    setup_task_draw();
    unsigned slot = get((uint16_t)(start()->D + 0xd2));
    put(0x599c + slot, below(3)); put(0x591c + slot, below(8));
    put(0x5b9c + slot, near_edge(-48, 290) + get(0x88));
}
static void setup_shadow_submit(void) {
    setup_submit();
    start()->A = 8;
}
static void setup_occlusion(void) {
    put(0x180b, 2 * below(2));
    put(0xd9fa, chance(10) ? 0xffff : below(4)); put(0xd9fe, chance(10) ? 2 : 0);
    unsigned x = below(32), y = below(34);
    put(0xd9f2, chance(10) ? 0xffff : x); put(0xd9f6, chance(10) ? 0xffff : y);
    put(0x8b94, 32);
    unsigned records = 1 + below(4);
    for (unsigned i = 0; i < 0x90; ++i) put(0xa3b2 + 2 * i, chance(20) ? 0xffff : 0x200);
    g_start.wram[0xa3b2 + 0x200] = (uint8_t)records;
    for (unsigned i = 0; i < records; ++i) {
        uint32_t at = 0xa3b2 + 0x201 + 6 * i;
        unsigned first = below(34);
        g_start.wram[at] = (uint8_t)first; g_start.wram[at + 1] = (uint8_t)(first + below(12));
        g_start.wram[at + 2] = (uint8_t)below(10); put(at + 3, below(0x400));
    }
    for (unsigned i = 0; i < 0x400; ++i) g_start.wram[0x7390 + i] = (uint8_t)below(12);
}

static void setup_flow(void) {
    static const uint16_t kFlags[] = {
        0x00c2, 0x17ff, 0x6a2e, 0xd87e, 0xea7e, 0xeaa9, 0xed07, 0xed5b,
    };
    g_flow_edits = chance(30); g_flow_redirects = chance(20);
    for (unsigned i = 0; i < sizeof(kFlags) / sizeof(kFlags[0]); ++i)
        put(kFlags[i], chance(50));
    unsigned course = below(24), hole = below(8), player = 2 * below(2);
    put(0x6a5a, course); put(0x6a5c, 2 * course);
    put(0x6a5e, hole); put(0x6a60, 2 * hole);
    put(0x1803, player);
    put(0xd82a, chance(30) ? 99 : below(20));
    put(0xea82, below(3));
    for (unsigned i = 0xecfb; i <= 0xed05; i += 2) put(i, below(3));
    put(0x6b3a, below(0x40)); put(0x6b3c, 0x3f);
    put(0x6b3e, chance(50) ? 1 + below(8) : 0u - 1u - below(8));
    if (chance(40)) put(0x006b, below(2) ? 0 : 0x0080);
    put((uint16_t)(start()->D + 0x4a), below(8));
    start()->A = (uint16_t)(chance(10) ? 0 : below(6));
    if (((g_start.pc ^ 0x83b836) & 0x7fffff) == 0 && chance(40)) start()->A = 0xffff;
    start()->X = player; start()->Y = (uint16_t)(2 * below(SLOTS));
    start()->P = (uint8_t)((start()->P & ~(CPU_P_Z | CPU_P_N)) | (chance(60) ? CPU_P_Z : 0));
    cpu_p_to_mirrors(start());
}
static void setup_grid(void) {
    setup_flow();
    start()->A = (uint16_t)(1 + below(g_start.pc == 0x83df35 ? 12 : 2));
    if (g_start.pc != 0x83df35 && chance(30)) start()->A = 0;
    start()->Y = (uint16_t)(rnd() & 0xfffe);
    put(start()->D + 0x40u, below(3));
}
static void setup_frame_step(void) {
    setup_flow();
    if (chance(50)) start()->P |= CPU_P_M;
    if (chance(50)) { start()->P |= CPU_P_X; start()->X &= 0xff; start()->Y &= 0xff; }
    cpu_p_to_mirrors(start());
}
/* In decimal mode this delegates to the original, which would not stop at the
 * end of the block. */
static void setup_delegating_block(void) {
    setup_flow();
    start()->P &= (uint8_t)~CPU_P_D;
    cpu_p_to_mirrors(start());
}
static void setup_map(void) {
    setup_flow();
    put(0xabb6, 3 * below(100));
}
static void setup_scorecard(void) {
    setup_flow();
    start()->S -= 4;                 /* the pulled words */
}

/* ---- Arithmetic ---- */
static uint16_t number(void) {
    static const uint16_t kEdges[] = { 0, 1, 2, 0xff, 0x100, 0x101, 0x7fff, 0x8000, 0x8001, 0xffff };
    if (chance(20)) return kEdges[below(10)];
    return (uint16_t)(chance(40) ? range(-400, 400) : (int32_t)rnd());
}
static void setup_numbers(void) { start()->A = number(); start()->X = number(); }
static void setup_direction(void) {
    setup_numbers();
    start()->DB = 0x00;
    if (chance(15)) start()->X = chance(50) ? start()->A : (uint16_t)-start()->A;
}
static void setup_angle(void) { start()->A = (uint16_t)below(360); }
/* A stream of every command, decoded into $7E:8000 and up. */
static void setup_paced_stream(void) {
    enum { SOURCE = 0x18000 };
    unsigned at = SOURCE, out = 0x40;
    uint8_t *w = g_start.wram;
    for (unsigned n = 1 + below(12); n; --n) {
        unsigned kind = below(7), run = chance(15) ? below(200) : below(32);
        if (chance(20) || run >= 32) {
            w[at++] = (uint8_t)(0xe0 | kind << 2 | run >> 8);
            w[at++] = (uint8_t)run;
        } else w[at++] = (uint8_t)(kind << 5 | run);
        if (kind == 0) at += run + 1;                    /* the random WRAM */
        else if (kind == 1 || kind == 3) ++at;
        else if (kind == 2) at += 2;
        else {
            unsigned from = below(out);
            w[at++] = (uint8_t)(from >> 8); w[at++] = (uint8_t)from;
        }
        out += run + 1;
    }
    w[at] = 0xff;
    start()->A = 0x7f; start()->X = (uint16_t)SOURCE; start()->Y = 0x8000;
    put(0xb1, chance(30) ? 0x4000 : 1 + below(300));
    bool resumed = chance(30);
    put(0xab, resumed);
    if (resumed) {
        put(0xa2, SOURCE & 0xffff); w[0xa4] = 0x7f; put(0xa5, 0x8000);
        put(0xad, 0x8100); put(0xaf, 0);
    }
}

/* ---- Sound ---- */
/* Transfers are long; an interrupt every few instructions would fill the log. */
static void setup_sound(void) {
    if (g_start.nmi_period && g_start.nmi_period < 20000) g_start.nmi_period *= 100;
    g_start.hw.apu_out[0] = (uint8_t)below(2);
    start()->DB = chance(50) ? 0x7e : 0x00;
    put(0x1014, chance(20));
    for (unsigned i = 0; i < 3; ++i) put(0x1008 + 2 * i, chance(50) ? 0 : below(256));
}
static void setup_music(void) {
    setup_sound();
    start()->A = (uint16_t)(chance(12) ? 0 : chance(12) ? below(0x7e) : 0x7e + below(33));
    if (chance(30)) put(0x1004, start()->A);
}
static void setup_song_number(void) { setup_sound(); start()->DB = 0; start()->A = (uint16_t)below(33); }
static void setup_bank_number(void) { setup_sound(); start()->A = (uint16_t)(below(8) != 0); }  /* two banks */
static void setup_effect(void) { setup_sound(); start()->A = (uint16_t)(chance(5) ? 0 : below(0x7e)); }
static void setup_effect_channel(void) {
    setup_effect();
    start()->X = start()->A; start()->Y = (uint16_t)(2 * below(3));
}
static void setup_volume(void) {
    setup_sound();
    if (chance(30)) g_start.wram[0x1017] = 0;
}
static void set_transfer(uint8_t handshake) {
    setup_sound();
    start()->DB = 0;
    g_start.hw.apu_transfer = true;
    g_start.hw.apu_out[0] = handshake; g_start.hw.apu_out[1] = 0xee;
    put((uint16_t)(start()->D + 0xa4), handshake | 0xee00);
}
static void put_blocks(unsigned at, unsigned blocks) {
    for (; blocks; --blocks) {
        unsigned size = 2 * (1 + below(40)) - chance(25);
        put(at, size);
        at += 4 + size;
    }
    put(at, 0);
}
static void setup_send(void) {
    set_transfer((uint8_t)rnd());
    put((uint16_t)(start()->D + 0xa0), 0x9000);
    put((uint16_t)(start()->D + 0xa2), 0x007e);
    put_blocks(0x9000, below(4));
}
static void byte_index(void) { start()->P |= CPU_P_X; cpu_p_to_mirrors(start()); start()->X &= 0xff; start()->Y &= 0xff; }
static void setup_next_block(void) {
    setup_send();
    start()->X = get((uint16_t)(start()->D + 0xa4));
    byte_index();
}
static void setup_next_word(void) {
    setup_next_block();
    unsigned left = 2 * (1 + below(20)) - chance(25);
    put((uint16_t)(start()->D + 0xa6), left);
    g_start.hw.apu_left = (uint16_t)left;
    put_blocks(0x9000 + left, below(3));
}
static void setup_end(void) { set_transfer((uint8_t)rnd()); start()->A = 0; }
static void setup_poll_ports(void) { setup_sound(); start()->DB = 0; }
static void setup_poll_idle(void) {
    set_transfer((uint8_t)rnd());
    g_start.hw.apu_pending = true;
    g_start.hw.apu_polls = (uint8_t)below(20);
}

/* ---- Frame core ---- */
/* A saved context whose restoration returns from the unit under test. */
static void put_context(unsigned at) {
    const uint16_t end = 0x1d80;
    put(at, 0x7e | 0xef << 8); put(at + 2, 0xff | 0x80 << 8);
    g_start.wram[at + 4] = (uint8_t)(rnd() & 0xc3);
    put(at + 5, 0x1e00); put(at + 7, end - 4);
}
static void setup_vblank(void) {
    uint8_t *w = g_start.wram;
    start()->D = 0; start()->DB = 0;
    if (chance(50)) { start()->P |= CPU_P_M; cpu_p_to_mirrors(start()); }
    w[0x80] = chance(20) ? 0 : (uint8_t)range(-5, 5);
    w[0x81] = (uint8_t)(1 + below(3)); w[0x7e] = (uint8_t)(chance(20) ? 0x80 | below(16) : below(16));
    put(0x96, chance(50) ? 0 : 0x2100 + below(0x30));
    put(0xa0, chance(25) ? 0 : below(4));
    put(0x22, 8 * below(64)); put(0x24, chance(20) ? get(0x22) : (get(0x22) + 8 * below(6)) & 0x1ff);
    for (unsigned i = 0; i < 64; ++i) w[0x200 + 8 * i] = (uint8_t)(3 * below(12));
    w[0x1f] = chance(50) ? 0 : (uint8_t)(1u << below(8));
    put(0x1d, 0x4300 + 16 * below(8));
    put(0x20, chance(50) ? 0 : 0x1000);
    w[0x1000] = 0xee; w[0x1001] = 0x02; w[0x1002] = 0x10; w[0x1003] = 0x60;  /* INC $1002; RTS */
}
static void setup_joypad(void) {
    setup_vblank();
    for (unsigned i = 0; i < 2; ++i) {
        const uint16_t pad = (uint16_t)(chance(20) ? 0x3030 : chance(90) ? rnd() & 0xfff0 : rnd());
        g_start.hw.pads[i] = pad;
        put(0x4f + 2 * i, chance(50) ? pad : rnd());
        put(0x6d + 2 * i, chance(50) ? 0 : 1 + below(20));
    }
    put(0x1803, 2 * below(2));
    put(0x16cd, chance(50));
    if (get(0x16cd)) { start()->P &= (uint8_t)~CPU_P_D; cpu_p_to_mirrors(start()); }  /* as in setup_wait */
    put_context(0x16d9);
}
static void setup_hdma_commit(void) {
    setup_vblank();
    start()->P |= CPU_P_M; cpu_p_to_mirrors(start());
}
static void setup_context_save(void) { start()->A = 0x16cf; }
static void setup_context_restore(void) { start()->A = 0x16d9; put_context(0x16d9); }
static void setup_wait(void) {
    start()->DB = chance(50) ? 0x7e : 0x00;
    if (!g_start.nmi_period || g_start.nmi_period > 20000) g_start.nmi_period = 6400;
    g_start.wram[0x4d] = chance(10);
    g_start.wram[0x7d] = chance(80) ? 0x81 : 0x01;
    put(0xc2, chance(60) ? 0 : rnd());
    /* Restoring a context skips frames that run_frame would wait for if the
     * original ran nested, as it does in decimal mode. */
    if (get(0xc2)) { start()->P &= (uint8_t)~CPU_P_D; cpu_p_to_mirrors(start()); }
    put_context(0x16cf);
}
static void setup_wait_done(void) {
    /* The saved A and P lie above the return frame's neighbours. */
    setup_wait();
    start()->S -= 3; g_saved = 3;
    g_start.wram[start()->S + 3u] = (uint8_t)(rnd() & 0xc3);
    start()->P |= CPU_P_M; cpu_p_to_mirrors(start());
}
static void setup_blank_done(void) {
    setup_wait();
    start()->S -= 1; g_saved = 1;
    g_start.wram[start()->S + 1u] = (uint8_t)(rnd() & 0xc3);
    start()->P |= CPU_P_M; cpu_p_to_mirrors(start());
}

/* ---- Animation scripts ---- */
enum { SCRIPT_NATIVE = 0x0f80, SCRIPT_LIST = 0x0f90, SCRIPT_CODE = 0x1000,
       SCRIPT_SUB = 0x0fa0, SCRIPT_VARS = 0x9000 };
static unsigned s_script_at;
static void script8(unsigned v) { g_start.wram[s_script_at++] = (uint8_t)v; }
static void script16(unsigned v) { script8(v); script8(v >> 8); }
static unsigned script_var(void) { return SCRIPT_VARS + 2 * below(16); }
/* {variable, count}; the variable is one no script changes. */
static unsigned script_selector(void) {
    unsigned count = 1 + below(4), var = SCRIPT_VARS + 0x40 + 2 * count;
    put(var, below(count));
    script16(var); script16(count);
    return count;
}
static void script_entries(unsigned count, unsigned width, unsigned value, bool vary) {
    for (unsigned i = 0; i < count; ++i) {
        unsigned v = vary ? rnd() : value;
        if (width == 1) script8(v); else script16(v);
    }
}
static void script_palette_entries(unsigned count) {
    for (unsigned i = 0; i < count; ++i) { script16(0x8000 + below(0x7000)); script8(below(256)); script8(2 + below(16)); }
}
/* One opcode. Returns true if it suspends the channel. */
static bool script_opcode(unsigned op) {
    script8(op);
    unsigned n;
    switch (op) {
    case 0x00: script16(SCRIPT_LIST); script8(rnd()); script8(below(4)); return true;
    case 0x02: n = s_script_at; script16(n + 3); script8(rnd()); return false;
    case 0x04: n = script_selector(); script_entries(n, 2, s_script_at + 2 * n, false); return false;
    case 0x06: script16(SCRIPT_NATIVE); return false;
    case 0x08: script16(script_var()); script16(rnd()); return false;
    case 0x0a: script16(SCRIPT_LIST); return false;
    case 0x0c: script8(rnd()); return false;
    case 0x0e: script8(below(4)); return true;
    case 0x10: script16(SCRIPT_LIST); script8(rnd()); return false;
    case 0x12: script16(SCRIPT_LIST); script8(below(4)); return true;
    case 0x14: script8(rnd()); script8(below(4)); return true;
    case 0x16: case 0x18: case 0x1a: return true;
    case 0x1c: script16(0x8000 + below(0x7000)); script8(rnd()); script8(2 + below(16)); return false;
    case 0x1e: script16(SCRIPT_LIST); script16(0x8000 + below(0x7000)); script8(rnd()); script8(2 + below(16)); return false;
    case 0x20: script16(0x8000 + below(0x7000)); script8(rnd()); script8(2 + below(16)); script8(below(4)); return true;
    case 0x22: script16(SCRIPT_NATIVE); return false;
    case 0x24: return false;
    case 0x26: n = script_selector(); script_entries(n, 2, SCRIPT_LIST, false); return false;
    case 0x28: n = script_selector(); script8(below(4)); script_entries(n, 2, SCRIPT_LIST, false); return true;
    case 0x2a: n = script_selector(); script_entries(n, 1, 0, true); return false;
    case 0x2c: script16(script_var()); n = script_selector(); script_entries(n, 2, 0, true); return false;
    case 0x2e: script16(SCRIPT_SUB); return false;
    case 0x30: n = script_selector(); script_entries(n, 2, SCRIPT_SUB, false); return false;
    case 0x34: case 0x36: script16(script_var()); return false;
    case 0x38: case 0x3a: script16(script_var()); script8(below(4)); return true;
    case 0x3c: case 0x3e: case 0x40: case 0x42: case 0x44:
        script16(script_var()); script16(rnd()); return false;
    case 0x46: script16(script_var()); return true;
    case 0x48: n = script_selector(); script_entries(n, 1, 0, true); return true;
    case 0x4a: n = script_selector(); script_palette_entries(n); return false;
    case 0x4c: n = script_selector(); script8(below(4)); script_palette_entries(n); return true;
    case 0x4e: script8(below(0x7e)); return false;
    case 0x50: script8(below(0x7e)); return false;
    case 0x52: case 0x58: return true;
    case 0x54: script8(1 + below(3)); script_opcode(0x34); script8(0x56); return false;
    default: return false;
    }
}
static unsigned write_script(void) {
    unsigned at = s_script_at;
    for (unsigned i = 0; i < 5; ++i) {
        unsigned op;
        do op = 2 * below(0x2d); while (op == 0x32 || op == 0x56);
        if (script_opcode(op)) break;
    }
    script_opcode(0x0e);
    return at;
}
static void setup_scripts(void) {
    static const uint8_t native[] = { 0xee, 0x80, 0x90, 0x60 };    /* INC $9080; RTS */
    uint8_t *w = g_start.wram;
    upload_state();
    start()->D = 0x1e00; start()->DB = 0x7e;
    memcpy(w + SCRIPT_NATIVE, native, sizeof(native));
    w[SCRIPT_LIST] = (uint8_t)(3 * below(12)); w[SCRIPT_LIST + 8] = 0xff;
    s_script_at = SCRIPT_SUB; script_opcode(0x34); script8(0x32);
    s_script_at = SCRIPT_CODE;
    for (unsigned ch = 0; ch < 0x10; ch += 2) {
        unsigned state = below(4), table = 0x1a00 + 4 * ch, var = SCRIPT_VARS + 0x20 + ch;
        for (unsigned i = 0; i < 4; ++i) put(table + 2 * i, 0);
        put(table + 2 * state, write_script());
        put(0x6830 + ch, chance(30) ? 0xffff : 2 * below(64));
        put(var, state);
        put(0x6840 + ch, var);
        put(0x6850 + ch, chance(60) ? 0xffff : state);
        put(0x6860 + ch, table);
        put(0x6870 + ch, get(table + 2 * state));
        put(0x6880 + ch, 1 + below(3));
        put(0x6890 + ch, chance(80) ? 0 : SCRIPT_NATIVE);
    }
    put(0x1eda, chance(50) ? 0xffff : SCRIPT_LIST);
    put(0x1edc, chance(50) ? 0x00ff : below(255));
}
static void setup_script_resume(void) {
    setup_scripts();
    unsigned ch = 2 * below(8);
    start()->X = (uint16_t)ch;
    put(0x1ed8, ch); put(0x1ed0, get(0x6870 + ch)); put(0x1ed2, 0x87);
}
static void setup_script_start(void) {
    setup_scripts();
    s_script_at = 0x1b00;
    start()->A = 0x1b00;
    script_entries(3, 2, 0, true);
    put(0x6830 + 2 * below(8), 0xffff);
}
static void setup_script_stop(void) { setup_scripts(); start()->X = (uint16_t)(2 * below(8)); }

/* ---- Ball physics ---- */
enum { MAP_SIDE = 8 };
/* A floor kind whose handler for this table is in bank $81, or now and then a
 * special one. */
static unsigned floor_kind(void) {
    for (;;) {
        unsigned kind = below(0x100);
        if (chance(4) || (rom_byte(0x818138 + 3 * kind) == 0x81 && rom_byte(0x818453 + 3 * kind) == 0x81))
            return chance(20) ? 0 : kind;
    }
}
static uint16_t speed_word(void) {
    return (uint16_t)(chance(15) ? 0 : chance(40) ? range(-0x300, 0x300) : chance(60) ? range(-0x1800, 0x1800) : range(-0x7fff, 0x7fff));
}
/* Near a border half of the time, so that steps cross one, or two. */
static uint16_t fraction(void) {
    return (uint16_t)(chance(50) ? rnd() : chance(50) ? below(0x1000) : 0xf000 + below(0x1000));
}
static void put_ball(bool airborne) {
    start()->D = 0x1e00; start()->DB = 0x7e;
    /* Decimal arithmetic makes table indices that hang the original. */
    start()->P &= (uint8_t)~CPU_P_D; cpu_p_to_mirrors(start());
    put(0x8b92, MAP_SIDE); put(0x8b94, MAP_SIDE);
    const unsigned flat = below(3);
    for (unsigned i = 0; i < 0x120; ++i) {
        unsigned shape = flat == 0 ? 1 : chance(10) ? 0 : chance(40) ? 1 : 4 + below(24);
        g_start.wram[0x6b90 + i] = (uint8_t)shape;
        g_start.wram[0x7390 + i] = (uint8_t)(flat == 1 ? 1 : below(3));
        g_start.wram[0x7b90 + i] = (uint8_t)(chance(25) ? rnd() : 0);
        g_start.wram[0x8390 + i] = (uint8_t)floor_kind();
    }
    put(0xd9f0, fraction()); put(0xd9f2, chance(4) ? 0xffff : below(MAP_SIDE));
    put(0xd9f4, fraction()); put(0xd9f6, chance(4) ? 0xffff : below(MAP_SIDE));
    put(0xd9d4, speed_word()); put(0xd9d6, speed_word());
    put(0xd9d8, airborne ? speed_word() : 0);
    put(0xd9ec, airborne); put(0xd9ee, 0);
    prepare_with(0x819479);
    uint32_t z = (uint32_t)(get(0xda08) << 16 | get(0xda06));
    if (airborne) z += (uint32_t)(chance(50) ? range(-0x3000, 0x3000) : range(-0x8000, 0x50000));
    if (airborne && chance(5)) z = 0xffe80000u + below(0x100000);
    put(0xd9f8, z); put(0xd9fa, z >> 16);
    put(0x69ca, 0);
    put(0xd9c8, chance(60) ? 0 : chance(20) ? 10 : below(11));
    put(0xd762, below(2));
    put(0xd9b6, below(2)); put(0xd9d0, below(2));
    put(0xd9cc, chance(30) ? 0 : range(-0x200, 0x200)); put(0xd9ce, range(-0x200, 0x200));
    put(0xda30, 0x6000); put(0xda32, 0x5000);
    put(0xda3c, below(0x8000)); put(0xda3e, below(0x8000)); put(0xda40, below(0x8000)); put(0xda42, below(0x8000));
    put(0xda38, range(-0x100, 0)); put(0xda3a, below(0x2000));
    put(0xda48, below(chance(50) ? 8 : 40)); put(0xd9e2, below(360)); put(0xd9da, below(360));
    put(0xda76, chance(60) ? 0xffff : below(2)); put(0xda7a, below(2));
    put(0x6a7a, chance(70) ? 0 : below(4)); put(0x6a70, chance(20)); put(0x6a72, 2 * below(4));
    put(0x6a6c, chance(70) ? 0xffff : below(0x7e)); put(0x68f0, chance(20) ? 1 + below(3) : 0);
    put(0x6ac0, below(2));
    put(0x180b, 2 * below(2));
    for (unsigned i = 0; i < 4; ++i) { put(0x6b54 + 2 * i, below(12)); put(0xd7d4 + 2 * i, chance(50) ? 13 : below(16)); }
    put(0x1014, 0);
    put(0x67, rnd()); put(0x6b, rnd());
}
static void setup_ball(void) { put_ball(chance(50)); }
/* A ball in the middle of its step: moved, and the cell read again. */
static void put_moved_ball(bool airborne) {
    put_ball(airborne);
    prepare_with(0x818751);
    prepare_with(airborne ? 0x818805 : 0x8189c2);
    prepare_with(0x819479);
    prepare_with(0x819001);
    if (airborne && chance(40)) { put(0xd9f8, get(0xda06) - below(0x400)); put(0xd9fa, get(0xda08)); }
    put(0xda4e, below(2));
    start()->A = get(0xda0a);
}
static void setup_moved(void) { put_moved_ball(chance(50)); }
static void setup_rolling(void) { put_moved_ball(false); }
static void setup_landing(void) { put_moved_ball(true); start()->A = get(0xd9fa); }
static void setup_collision(void) {
    put_moved_ball(chance(50));
    put(0xd9e6, chance(50) ? 0xffff : below(4));
    put(0xd9e4, below(4)); put(0xda4c, range(-3, 3));
}
static void setup_cell(void) {
    put_ball(true);
    if (chance(10)) put(chance(50) ? 0xd9f2 : 0xd9f6, MAP_SIDE + below(4));
}
static void setup_fence(void) {
    put_ball(false);
    start()->X = (uint16_t)below(4); start()->Y = (uint16_t)below(MAP_SIDE * MAP_SIDE);
    put(0x1e48, below(4)); put(0xda1e, 1 + below(15));
}
static void setup_marks(void) {
    put_moved_ball(true);
    put(0xd9d8, range(-0x400, 0x1000));
    if (chance(50)) put(0xda0a, 4);
}
static void setup_reflect(void) { put_ball(chance(80)); start()->A = (uint16_t)below(13); }
static void setup_transform(void) {
    put_ball(chance(80));
    for (unsigned i = 0; i < 9; ++i) put(0x1e4c + 2 * i, chance(30) ? 0 : rnd());
    if (chance(20)) put(0xd9d4, 0);
    if (chance(20)) put(0xd9d6, 0);
}
static void setup_edge(void) {
    put_ball(false);
    for (unsigned dp = 0x44; dp <= 0x4e; dp += 2) put(0x1e00 + dp, below(4));
    put(0x1e44, 1 + below(27)); put(0x1e4a, 1 + below(27));
}
static void setup_fixed(void) { setup_numbers(); start()->D = 0x1e00; }
static void setup_hit_stop_resume(void) {
    put_ball(true);
    start()->S -= 4; g_saved = 4;
    put(start()->S + 1u, 1 + below(3));
    put(start()->S + 3u, chance(50) ? 13 : below(16));
}

/* ---- Special floors ---- */

/* Task slots stay below 64, and registry offsets below 64 bytes. */
static uint16_t some_task(void) { return (uint16_t)(2 * below(SLOTS)); }
static uint16_t some_object(void) { return (uint16_t)(2 * below(32)); }
static uint32_t near_ball(uint32_t fraction_at, int32_t reach) {
    return (uint32_t)(get(fraction_at + 2) << 16 | get(fraction_at)) + (uint32_t)range(-reach, reach);
}
static void put_long(uint32_t low, uint32_t high, uint32_t v) { put(low, v); put(high, v >> 16); }

/* The other kinds that act on the same cell often follow each other. */
static unsigned nearby_kind(unsigned kind) {
    return chance(60) ? kind : chance(60) ? (kind & 0xf0) + below(16) : floor_kind();
}
static void put_warps(unsigned at, unsigned kind) {
    unsigned count = chance(40) ? 2 : 3 + below(2), here = below(count);
    for (unsigned i = 0; i < count; ++i) {
        put(at + 2 * i, i == here ? get(0xd9f2) : below(MAP_SIDE));
        put(at + 10 + 2 * i, i == here ? get(0xd9f6) : below(MAP_SIDE));
        g_start.wram[(0x8390 + get(at + 2 * i) + MAP_SIDE * get(at + 10 + 2 * i)) & 0xffff] = (uint8_t)kind;
    }
    put(at + 2 * count, 0xffff); put(at + 10 + 2 * count, 0xffff);
}
static void put_floor(unsigned kind, bool airborne) {
    task_arrays(60);
    put_moved_ball(airborne);
    if (chance(60)) {
        put(0xd9f0, 0x4000 + below(0x8000)); put(0xd9f4, 0x4000 + below(0x8000));
        prepare_with(0x819479);
        uint32_t z = (uint32_t)(get(0xda08) << 16 | get(0xda06));
        if (airborne) z += (uint32_t)(chance(40) ? range(-0x3000, 0x3000) : range(-0x8000, 0x50000));
        put_long(0xd9f8, 0xd9fa, z);
    }
    const unsigned cell = get(0xd9fc);
    if (cell < 0x120) g_start.wram[0x8390 + cell] = (uint8_t)kind;
    put(0xda0a, kind);
    if (chance(70)) { put(0xda1c, cell); put(0xda10, chance(50) ? rnd() : get(0xd9f0) + range(-0x800, 0x800)); put(0xda14, get(0xd9f4) + range(-0x800, 0x800)); }
    put(0xda2a, nearby_kind(kind));
    put(0xda52, chance(20)); put(0xda2c, below(360)); put(0xda4a, 0); put(0xda6a, below(2));
    put(0xd9c4, chance(20) ? 10 : below(11)); put(0xd9ca, chance(50) ? 0 : 0xffff); put(0xd9c2, below(3)); put(0xd77a, below(2));
    if (chance(5)) put(0xd9c8, 0x10);
    if (chance(20)) put(0xd9c8, 6 + below(5));
    if (chance(25)) put(0xd9d8, range(-0x1000, 0));
    if (chance(15)) { put(0xd9d4, range(-0x700, 0x700)); put(0xd9d6, range(-0x700, 0x700)); }
    if (chance(15)) { put(0xd9d4, range(-0x2400, 0x2400)); put(0xd9d6, range(-0x2400, 0x2400)); }

    /* Objects: a foe, an obstacle, or a Gordo, near the ball now and then. */
    for (unsigned i = 0; i < 0x120; ++i) g_start.wram[0xabb8 + i] = (uint8_t)some_object();
    for (unsigned i = 0; i < 32; ++i) {
        put(0xb4b8 + 2 * i, 0x40 + below(24)); put(0xb4f8 + 2 * i, some_task());
        put(0xb538 + 2 * i, below(MAP_SIDE)); put(0xb578 + 2 * i, below(MAP_SIDE));
        put(0xb5b8 + 2 * i, rnd()); put(0xb5f8 + 2 * i, below(4));
    }
    for (unsigned i = 0; i < SLOTS; ++i) {
        put(0x531c + 2 * i, below(12)); put(0x539c + 2 * i, below(3));
        put(0x541c + 2 * i, below(4)); put(0x549c + 2 * i, below(4));
        put(0x561c + 2 * i, below(2)); put(0x569c + 2 * i, below(4)); put(0x579c + 2 * i, below(2));
        put_long(0x581c + 2 * i, 0x589c + 2 * i, near_ball(0xd9f0, 0x6000));
        put_long(0x591c + 2 * i, 0x599c + 2 * i, near_ball(0xd9f4, 0x6000));
        put_long(0x5a1c + 2 * i, 0x5a9c + 2 * i, near_ball(0xd9f8, 0x6000));
        put(0x5b1c + 2 * i, chance(50) ? 0 : below(20)); put(0x5d9c + 2 * i, below(16));
        put(0x5e9c + 2 * i, below(8));
        put(0x5f1c + 2 * i, below(0x200)); put(0x5f9c + 2 * i, below(0x200));
    }
    unsigned foes = 1 + below(5);
    for (unsigned i = 0; i < foes; ++i) {
        unsigned object = i || cell >= 0x120 ? some_object() : g_start.wram[0xabb8 + cell];
        put(0x69de + 2 * i, object);
        put(0x539c + get(0xb4f8 + object), i <= 1 || chance(30) ? 2 : below(2));
        if (i == 0 && chance(25)) put(0x539c + get(0xb4f8 + object), below(2));
    }
    put(0x69de + 2 * foes, 0xffff);
    put(0x69fe, chance(60) ? 0xffff : some_task()); put(0x6a0a, some_object());
    put(0x693c, some_task()); put(0x6b7c, some_task()); put(0x6a04, some_task());
    unsigned gordos = 1 + below(4);
    put(0xb6b8, gordos);
    for (unsigned i = 0; i < gordos; ++i) put(0xb6ba + 2 * i, some_object());
    put(0x86, below(0x100)); put(0x88, below(0x100));
    for (unsigned at = 0x38ac; at <= 0x38b6; at += 2) put(at, below(0x200));
    for (unsigned at = 0x38c2; at <= 0x38c8; at += 2) put(at, 0);
    for (unsigned at = 0xd972; at <= 0xd980; at += 2) put(at, below(0x200));

    /* Players and their latches, by word. */
    unsigned player = get(0x180b);
    put(0x17ff, below(2)); put(0x1803, chance(60) ? player : 2 - player); put(0x1807, 2 - player);
    put(0x1809, player / 2); put(0x180d, below(2)); put(0x180f, 2 - player);
    static const uint16_t kLatches[] = { 0x69c6, 0x6a0c, 0x6a1a, 0x6a1e, 0x6a32, 0x6a36, 0x6a3e, 0x6a42, 0x6a68, 0xd872, 0xd842 };
    for (unsigned i = 0; i < sizeof(kLatches) / 2; ++i) { put(kLatches[i], chance(30)); put(kLatches[i] + 2u, chance(30)); }
    static const uint16_t kSwitches[] = { 0x3798, 0x69da, 0x6ac0, 0x699a, 0x6a18, 0x6a22, 0x6a24, 0x6a28, 0x6a2a, 0x6a2c, 0x6a2e, 0x6a3a, 0x6a3c, 0x6ad8, 0x6b84 };
    for (unsigned i = 0; i < sizeof(kSwitches) / 2; ++i) put(kSwitches[i], chance(30));
    put(0x6a18, below(4)); put(0x6a24, below(3));
    if (kind >= 0x80 && kind < 0xa0) { if (chance(8)) put(0xd9f0, 0); if (chance(8)) put(0xd9f4, 0); }
    if (chance(50)) put(0x6b84, 0xffff);
    put(0x69ca, chance(10)); put(0x69dc, chance(20) ? 0xffff : below(3));
    if ((kind & 0xf0) == 0x60 && chance(30)) put(0xd9ee, 1);
    if ((kind & 0xf0) == 0x60 && chance(25)) {   /* slow and flat enough to skip */
        put(0xd9c8, 0); put(0xd9d8, range(-0x900, 0)); put(0xd9d4, range(0x400, 0x580)); put(0xd9d6, -range(0x400, 0x580));
    }
    if (kind >= 0xac && kind <= 0xae) {
        if (chance(15)) put(0xd9c8, 7);
        if (chance(25)) {                        /* a corner of the cloud */
            int corner = chance(50) ? 0x3000 : 0xa000;
            put(0xd9f0, corner + range(0, 0x2fff)); put(0xd9f4, corner + range(0, 0x2fff));
        }
    }
    if (kind >= 0x5c && kind < 0x5e) put(0x69ca, below(2));
    if (kind == 8 && chance(30)) {               /* already falling into the cup */
        put(0xda4a, 1); put(0xd9f0, 0x8000); put(0xd9f4, 0x7000);
        put_long(0x6b80, 0x6b82, chance(20) ? 0 : near_ball(0xd9f8, 0x800));
    }
    if (kind == 8 && chance(30)) { put(0xd9f0, 0x7800 + below(0x1000)); put(0xd9f4, 0x7800 + below(0x1000)); put_long(0xd9f8, 0xd9fa, (uint32_t)(get(0xda08) << 16 | get(0xda06)) - below(0x3000)); }
    if (kind == 8) put(0xd9c6, chance(50) ? 2 : 0x10);
    for (unsigned p = 0; p < 4; p += 2) {
        put(0xd852 + p, below(11)); put(0xd85a + p, below(11));
        put(0xd8c2 + p, below(MAP_SIDE * MAP_SIDE)); put(0xd8de + p, chance(70) ? 0x61 : 0x60 + below(20));
        put(0xd8ca + p, below(4)); put(0xd8be + p, below(4));
        if (chance(50)) g_start.wram[0x8390 + get(0xd8c2 + p)] = (uint8_t)(0x70 + below(12));
    }
    put(0x68f8, 2 * below(16));
    put(0x6a54, chance(50) ? 0xffff : 2 * below(4));
    for (unsigned i = 0; i < 5; ++i) put(0x6a4a + 2 * i, some_task());
    if (kind >= 0xb0 && kind <= 0xb9) {
        static const uint16_t kPairs[] = { 0xb6fc, 0xb70e, 0xb720, 0xb732 };
        if (airborne && chance(20)) put(0xd9d8, range(0, 0x1800));
        put_warps(kPairs[kind < 0xb8 ? (kind - 0xb0) / 4 : kind - 0xb6], kind < 0xb8 ? (kind & 0xfc) + below(4) : kind);
    }
    put(0x8b9a, 0x400);
}
/* The kinds whose handler is at pc: 0-255 in the air, 256-511 on the ground. */
static unsigned handled_kinds(uint32_t pc, unsigned *kinds) {
    unsigned count = 0;
    for (unsigned i = 0; i < 512; ++i) {
        unsigned kind = i & 255;
        if (kind == 0x60 || kind == 0x62 || kind == 0x63) continue;   /* hang the original */
        uint32_t at = (i < 256 ? 0x818136 : 0x818451) + 3 * kind;
        uint32_t handler = rom_byte(at) | (uint32_t)rom_byte(at + 1) << 8 | (uint32_t)rom_byte(at + 2) << 16;
        if (((handler ^ pc) & 0x7fffff) == 0) kinds[count++] = i;
    }
    return count;
}
static bool is_handler(uint32_t pc) { unsigned kinds[512]; return handled_kinds(pc, kinds) != 0; }
static void setup_floor(void) {
    unsigned kinds[512], count = handled_kinds(g_start.pc, kinds);
    unsigned pick = kinds[below(count)];
    put_floor(pick & 255, pick < 256);
}
static void setup_water(void) { put_floor(0x60 + (chance(80) ? 4 + below(12) : 1), chance(50)); start()->X = 2 * below(2); }
static void setup_bumper(void) { put_floor(0x28 + below(6), chance(50)); }
static void setup_cup(void) { put_floor(8, chance(50)); }
static void setup_foes(void) {
    put_floor(8, chance(50));
    put(0x69fe, chance(10) ? some_task() : 0xffff);
    if (chance(50)) put(0xb4b8 + 2 * below(18), 0xffff);
}
static void setup_belt(void) { put_floor(0x30 + below(12), chance(50)); }
static void setup_tee(void) {
    put_floor(8, chance(50));
    for (unsigned i = 0; i < 0x400; ++i)
        if (g_start.wram[0x8390 + i] == 0x0c || g_start.wram[0x8390 + i] == 0xc3) g_start.wram[0x8390 + i] = 0;
    if (chance(80)) g_start.wram[0x8390 + below(0x120)] = chance(50) ? 0x0c : 0xc3;
}
static void setup_event(void) { put_floor(0x61, true); start()->A = 2 * below(2); }
static void setup_point(void) { put_floor(2, chance(50)); start()->A = (uint16_t)rnd(); start()->X = (uint16_t)rnd(); }
static void setup_spheres(void) {
    put_floor(0x90, true);
    for (unsigned axis = 0; axis < 3; ++axis) {
        uint32_t a = below(0x80000), b = a + (uint32_t)(chance(85) ? range(-0x5000, 0x5000) : range(-0x30000, 0x30000));
        put_long(0x1e00 + 4 * axis, 0x1e02 + 4 * axis, a); put_long(0x1e20 + 4 * axis, 0x1e22 + 4 * axis, b);
        put(0x1e10 + 2 * axis, speed_word()); put(0x1e30 + 2 * axis, speed_word());
        put(0x1e40 + 4 * axis, b - a);
    }
    put(0x1e0c, 0x2800); put(0x1e2c, 0x30e0); put(0x1e0e, 1); put(0x1e2e, 1 + below(2));
}
static void setup_turn(void) { put_floor(0x14, chance(50)); start()->A = (uint16_t)below(4); }
static void setup_rotate(void) { put_floor(0x14, chance(50)); start()->A = (uint16_t)range(-359, 359); }
static void setup_minimum(void) {
    put_floor(0x90, true);
    start()->A = (uint16_t)below(0x2000);
    start()->X = chance(20) ? 0 : (uint16_t)range(-0x1000, 0x1000); start()->Y = chance(20) ? 0 : (uint16_t)range(-0x1000, 0x1000);
}
static void setup_pair(void) { setup_minimum(); if (chance(50)) start()->A = (uint16_t)-start()->A; if (chance(10)) start()->A = 0; }

/* Code of the special floors, by group. Left out are data, $840E (kinds $60, $62
 * and $63 stop the game there), $8F5B (see SandApply) and $A979 (its angle never
 * gives that much). */
/* The aiming preview: a shot from the ball's place on a course with a good share of
 * bumpers and water, the two special floors that the preview knows. */
static void put_shot(void) {
    unsigned kind = chance(35) ? 0x28 + below(6) : chance(50) ? 0x64 + below(12) : floor_kind();
    put_floor(kind, chance(50));
    const unsigned special = chance(50) ? 0 : 10 + below(60);
    for (unsigned i = 0; i < 0x120; ++i)
        if (chance(special)) g_start.wram[0x8390 + i] = (uint8_t)(chance(50) ? 0x28 + below(6) : 0x64 + below(12));
    for (unsigned i = 0; i < 6; ++i) put(0x6ae2 + 2 * i, get(0xd9f0 + 2 * i));
    if (chance(80)) { put(0x6aea, get(0xda06)); put(0x6aec, get(0xda08)); }
    put(0xd9b4, below(360)); put(0xd9b6, chance(40) ? 0 : chance(50) ? 45 : 1 + below(89));
    put(0xd9b8, below(13)); put(0xd9ba, below(13)); put(0x6b50, below(13)); put(0x6b52, below(13));
    put(0x6b3c, below(0x40)); put(0x6adc, below(0x2400));
    put(0x1801, chance(30)); put(0xed07, chance(20));
    put(0x6abe, chance(40) ? below(0x30) : below(360));
    put(0xda0c, chance(60) ? get(0xd9ec) : below(2)); put(0x6a7a, chance(70) ? 0 : below(4));
    put(0xda24, below(9)); put(0xda1e, chance(30) ? 0x10 : below(29));

    const unsigned markers = below(3);
    put(0x6ad6, below(3)); put(0x6ad8, chance(50));
    put(0x6aca, markers); put(0x6ace, 1 + below(3)); put(0x6acc, 1 + below(3));
    put(0x6ad0, chance(30)); put(0x6aee, below(0x90)); put(0x6b30, below(0x90));
    put(0x6ac6, below(5)); put(0x6ac8, below(6));
    put(0xb744, below(30)); put(0x6ad2, 20 + below(60)); put(0x6ad4, 1 + below(5));
    put(0x6ada, chance(40) ? 1 : below(0x10)); put(0x6ae0, chance(40));
    for (unsigned at = 0x6af4; at < 0x6b30; at += 2) put(at, below(MAP_SIDE));
    for (unsigned i = 0; i < 3; ++i) put(0x6af4 + 2 * i, 0x8f57);
    for (unsigned p = 0; p < 4; p += 2) {        /* the balls as marshalled */
        put(0xd8aa + p, rnd()); put(0xd8ae + p, below(MAP_SIDE));
        put(0xd8b2 + p, rnd()); put(0xd8b6 + p, below(MAP_SIDE));
    }
    put(0x8b9a, 0x100 + below(0x200));
}
static void setup_aim_step(void) {
    put_shot();
    if (chance(30)) { put(0xd9d0, 1); put(0xd9cc, range(-0x200, 0x200)); }
    if (chance(15)) { put(0xd9d4, range(-8, 8)); put(0xd9d6, range(-8, 8)); }
    if (!get(0xd9ec) && chance(50)) put(0xd9d8, 0);
}
static void setup_aim_point(void) {
    put_shot();
    put_long(0x1e40, 0x1e42, near_ball(0xd9f0, 0x8000)); put_long(0x1e44, 0x1e46, near_ball(0xd9f4, 0x8000));
    if (chance(50)) { put(0xd8b2, get(0xd9f4)); put(0xd8b6, get(0xd9f6)); put(0xd8b4, get(0xd9f4)); put(0xd8b8, get(0xd9f6)); }
    if (chance(30)) { put(0xd8aa, get(0xd9f0)); put(0xd8ae, get(0xd9f2)); }
    if (chance(50)) { put(0xd8b2, get(0x1e44)); put(0xd8b6, get(0x1e46)); put(0xd8b4, get(0x1e44)); put(0xd8b8, get(0x1e46)); }
    if (chance(10)) { put(0xda06, 0); put(0xda08, 0); }
    if (chance(20)) put(0xd9fa, 0xffff);
    if (chance(30)) put(0xd9fe, 0);
}
/* A whole path, of any kind, over open or crowded ground. */
static void setup_aim_path(void) {
    put_shot();
    setup_course_objects();                      /* the path is then drawn */
    const unsigned kind = below(3);
    put(0x6ad6, kind); put(0x6ad8, kind == 0 ? chance(90) : chance(kind == 1 ? 60 : 5));
    if (get(0x6ad8) == 0 && kind == 0) put(0xd9b6, 45);
    if (chance(20)) put(0x6b3c, below(8));
    put(0x6a18, 0);
    if (g_start.pc == 0x81aa0e) {
        put(0xb744, 0); put(0x6aca, 0); put(0x6aee, 0); put(0x6ad0, 0); put(0x6ad4, 1); put(0x6ac8, 0);
        put(0x6ad2, kind == 2 ? 0x1f0 : 1 + below(0x50));
        if (chance(70)) { put(0xd9d4, range(-0x1800, 0x1800)); put(0xd9d6, range(-0x1800, 0x1800)); }
        put(0xd9d8, chance(60) ? range(0, 0x1800) : 0);
    }
}
/* Any moment of aiming, in the menu, the spin window, the score cards or the shot. */
static void setup_controls(void) {
    const uint32_t pc = g_start.pc;              /* preparing the path changes it */
    setup_aim_path();
    if (get(0x6ad6) == 2 && chance(60)) { put(0x6ad6, below(2)); put(0x6ad8, 1); }
    if (chance(80)) put(0x6b3c, below(12));
    static const uint16_t kFlags[] = { 0x00c2, 0x17ff, 0x1801, 0x6aae, 0x6ab0, 0x6ae0, 0x6b36, 0xea7c,
                                       0xea7e, 0xed07, 0xed9b, 0xecf9, 0x69a0, 0xed55 };
    static const uint16_t kPresses[] = { 0x80, 0x8000, 0x1000, 0x2000, 0x10, 0x20, 0x800, 0x400 };
    for (unsigned i = 0; i < sizeof(kFlags) / sizeof(kFlags[0]); ++i) put(kFlags[i], chance(30));
    put(0xed57, chance(10)); put(0xed0b, chance(10));
    put(0x1803, 2 * get(0x1801)); put(0x1807, 2 - 2 * get(0x1801));
    put(0xea80, chance(50)); put(0x6b38, chance(80) ? 0 : below(3)); put(0x6aba, chance(30) ? 0 : below(8));
    put(0x6abc, below(3)); put(0x6ac2, below(4)); put(0x6ac4, below(3)); put(0x6ade, below(0x20));
    put(0x6b5c, chance(40) ? 0x0b + below(2) : below(12)); put(0x6b5e, 1 + below(9)); put(0x6b60, chance(50) ? 1 : 0xffff);
    put(0x6b62, 1 + below(2)); put(0x6b3a, below(12)); put(0x6b3e, chance(50) ? 1 + below(3) : 0u - 1u - below(3));
    if (chance(25)) put(0x6b3a, 0xffff & (0u - get(0x6b3e)));
    static const uint8_t kEnds[] = { 0, 1, 5, 6, 7, 11, 12 };
    if (chance(50)) { put(0x6b50, kEnds[below(7)]); put(0x6b52, kEnds[below(7)]); }
    if (chance(50)) { put(0xd9b8, kEnds[below(7)]); put(0xd9ba, kEnds[below(7)]); }
    if (chance(20)) put(0xd9b4, chance(50) ? below(3) : 357 + below(3));
    uint16_t pressed = chance(60) ? 0 : kPresses[below(8)];
    uint16_t held = (uint16_t)((rnd() & rnd() & 0x0f00) | pressed | (chance(25) ? 0x4000 : 0) | (chance(40) ? 0x8000 : 0));
    put(0x0067, held); put(0x006b, pressed);
    /* The shot's task exists throughout; its helpers may be $FFFF, none. Only $C100
     * checks that, so the spin window's task is there whenever the window is open
     * or a shot is being set. */
    for (unsigned i = 0; i < 4; ++i) put(0x6b48 + 2 * i, some_task());
    if (pc == 0x81c100 || (pc >= 0x81a619 && pc < 0x81a956 && !get(0xea80)))
        if (chance(40)) put(0x6b4a, 0xffff);
    if (chance(40)) put(0x6b4c, 0xffff);
    if (chance(40)) put(0x6b4e, 0xffff);
    put(0x38ac, 0x100 + below(0x200)); put(0x38ae, 0x100 + below(0x200));
    put(0x6ab2, 0x80 + below(0x300)); put(0x6ab4, below(0x300)); put(0x6ab6, below(0x300)); put(0x6ab8, 0x80 + below(0x300));
    upload_state(); start()->DB = 0x7e;
    put(0x007d, chance(8) ? 0x0f80 : 0x0f01);     /* seldom blanked: uploads then go at once */
    if (!g_start.nmi_period) g_start.nmi_period = 0x8000;
    /* The window's upload list as the game sets it up. */
    put(0x1811, 0); put(0x1812, 0x280); put(0x1814, 0xe75c); put(0x1816, 0x7e);
    put(0x1817, 0x3c00 + 32 * below(20)); put(0x1819, 0xff);
    if (pc == 0x81b6c3) start()->A = chance(50) ? 45 : 0xffd3;
    /* What the routine pushed before it waited: the frames left of a slide. */
    if (pc == 0x81bd1f || pc == 0x81bd44) {
        start()->S -= 2; g_saved = 2;
        put(start()->S + 1u, 1 + below(3));
    }
    if (chance(30)) {                            /* looking back, the camera almost there */
        put(0x6aae, 1); put(0x0067, get(0x0067) & 0xbfffu);
        put(0x38ac, get(0x6aaa) - 0x80 + range(-3, 3)); put(0x38ae, get(0x6aac) + 0x70 + range(-3, 3));
    }
    if (pc == 0x81bdad) put(0x006b, chance(60) ? 0x80 : chance(40) ? 0x800 : chance(60) ? 0x400 : 0x8000);
    if (pc == 0x81bfb5) {
        put(0x006b, chance(50) ? 0x80 : chance(50) ? 0x8000 : 0);
    }
    if (pc == 0x81c12e) {
        put(0x0067, chance(20) ? 0 : 0x100 << below(2));
        if (chance(60)) put(0x6b5c, 1);
    }
    if (pc == 0x83b214 && chance(70)) put(0xea80, 1);
}
/* A point among course objects of every size, on and around the screen. */
static void setup_object_order(void) {
    put_shot();
    static const uint8_t kSized[] = { 0x02, 0x08, 0x42, 0x4d, 0x4e, 0x4f, 0x50, 0x51, 0x52, 0x90, 0xac };
    const unsigned count = below(9);
    put(0x0fbe, 0x100); put(0x0fc6, 0x100);
    start()->X = (uint16_t)(0x120 + below(0xa0)); start()->Y = (uint16_t)(0x120 + below(0xa0));
    for (unsigned i = 0; i < count; ++i) {
        put(0xb4b8 + 2 * i, chance(80) ? kSized[below(sizeof(kSized))] : below(0x100));
        put(0xb638 + 2 * i, chance(80) ? (uint32_t)start()->X - below(0x50) : below(0x300));
        put(0xb678 + 2 * i, chance(80) ? (uint32_t)start()->Y + below(0x60) - 0x10 : below(0x300));
    }
    put(0xb4b8 + 2 * count, 0xffff);
    put_long(0x1e40, 0x1e42, below(MAP_SIDE << 16)); put_long(0x1e44, 0x1e46, below(MAP_SIDE << 16));
}
/* A point near a base point and two moving objects. */
static void setup_terrain_occlusion(void) {
    put_shot();
    put_long(0x1e40, 0x1e42, below(MAP_SIDE << 16)); put_long(0x1e44, 0x1e46, below(MAP_SIDE << 16));
    if (chance(10)) put(chance(50) ? 0x1e42 : 0x1e46, 0xffff);
    put_long(0xed2f, 0xed31, near_ball(0x1e40, 0x8000)); put_long(0xed33, 0xed35, near_ball(0x1e44, 0x8000));
    put(0xed51, some_task()); put(0xed53, some_task());
    for (unsigned i = 0; i < 2; ++i) {
        const unsigned task = get(0xed51 + 2 * i);
        put_long(0x581c + task, 0x589c + task, near_ball(0x1e40, 0x8000));
        put_long(0x591c + task, 0x599c + task, near_ball(0x1e44, 0x8000));
        if (chance(20)) { put(0x589c + task, get(0x1e42)); put(0x599c + task, get(0x1e46)); }
    }
}
static void setup_aim_angle(void) { put_shot(); start()->A = (uint16_t)below(0x2400); put(0x1e02, below(0x2400)); }
static void setup_aim_power(void) { put_shot(); start()->A = (uint16_t)below(0x40); }

static const struct { const char *name; uint16_t from, to; unsigned cases; } kFloorGroups[] = {
    { "water", 0x8000, 0x8656, 600 },
    { "kracko", 0x8656, 0x8963, 900 },
    { "foes and the cup scene", 0x8963, 0x8efb, 1500 },
    { "sand and bounce pads", 0x8efb, 0x8fe3, 150 },
    { "bumpers", 0x8fe3, 0x9342, 1000 },
    { "air vents", 0x9342, 0x94d3, 60 },
    { "whispy woods", 0x94d3, 0x9653, 200 },
    { "gordos", 0x9653, 0x9cbf, 300 },
    { "conveyor belts", 0x9cbf, 0x9ef9, 60 },
    { "spinners", 0x9ef9, 0xa25d, 60 },
    { "sky switch", 0xa25d, 0xa3eb, 600 },
    { "water switch", 0xa3eb, 0xa55e, 1000 },
    { "spikes, boosters and arrows", 0xa55e, 0xa7dd, 300 },
    { "currents", 0xa7dd, 0xa980, 500 },
    { "warps", 0xa980, 0xad13, 700 },
    { "cup", 0xad13, 0xb0a4, 900 },
};
static const uint16_t kFloorCode[][2] = {
    { 0x8000, 0x8324 }, { 0x8344, 0x83ab }, { 0x83ab, 0x83b9 }, { 0x83b9, 0x83ee },
    { 0x8410, 0x8589 }, { 0x858d, 0x864e },
    { 0x8656, 0x890f }, { 0x8919, 0x8963 }, { 0x8963, 0x8ce8 }, { 0x8cf0, 0x8d4e },
    { 0x8d5a, 0x8e41 }, { 0x8efb, 0x8f5b }, { 0x8f5c, 0x8fe3 },
    { 0x8fe3, 0x911c }, { 0x9122, 0x913e },
    { 0x914a, 0x91f6 }, { 0x92c2, 0x92d0 }, { 0x92dc, 0x9342 }, { 0x9342, 0x94d3 },
    { 0x94d3, 0x9653 }, { 0x9653, 0x967b }, { 0x9693, 0x9992 }, { 0x99a6, 0x9a9d },
    { 0x9abf, 0x9bed }, { 0x9c8d, 0x9cab }, { 0x9cbf, 0x9e96 }, { 0x9e9a, 0x9eab },
    { 0x9ec3, 0x9ef9 }, { 0x9ef9, 0xa25d }, { 0xa25d, 0xa3a5 }, { 0xa3c0, 0xa3eb },
    { 0xa3eb, 0xa538 }, { 0xa540, 0xa55e }, { 0xa55e, 0xa629 }, { 0xa631, 0xa7dd },
    { 0xa7dd, 0xa843 }, { 0xa84b, 0xa8b3 }, { 0xa8bb, 0xa979 }, { 0xa97c, 0xa980 },
    { 0xa980, 0xabda },
    { 0xabe2, 0xac0c }, { 0xac4c, 0xac6c }, { 0xac74, 0xac94 }, { 0xacaa, 0xacbf },
    { 0xad13, 0xaef3 }, { 0xaf09, 0xaf8a }, { 0xafe9, 0xb0a4 },
};

#define ONE(a, b) { { a, b }, { 0, 0 } }
const Unit kUnits[] = {
    { "player load", 0x82efcf, 3, KdcHlePlayerStateLoad, setup_plain, ONE(0xefcf, 0xf15f), 40 },
    { "player store", 0x82f15f, 3, KdcHlePlayerStateStore, setup_plain, ONE(0xf15f, 0xf2ef), 40 },
    { "player motion clear", 0x82f2ef, 3, KdcHlePlayerMotionClear, setup_plain, ONE(0xf2ef, 0xf302), 40 },
    { "ball snapshot", 0x818751, 3, KdcHleBallStateSnapshot, setup_plain, ONE(0x8751, 0x87b2), 40 },
    { "ball restore", 0x8187b2, 3, KdcHleBallStateRestore, setup_plain, ONE(0x87b2, 0x87fb), 40 },
    { "terrain restore", 0x8187ca, 3, KdcHleBallTerrainRestore, setup_plain, ONE(0x87ca, 0x87fb), 40 },

    /* $E009 and $E084 are the dispatch tables. */
    { "task create", 0x80dfba, 3, KdcHleTaskCreate, setup_task_create, { { 0xdfba, 0xe009 }, { 0xe013, 0xe05e } }, 300 },
    { "task create in slot", 0x80dfc0, 3, KdcHleTaskCreateInSlot, setup_task_create_in_slot, { { 0xdfc0, 0xe009 }, { 0xe013, 0xe05e } }, 300 },
    { "task free", 0x80e060, 3, KdcHleTaskFree, setup_task_free, { { 0xe060, 0xe084 }, { 0xe08e, 0xe0c0 } }, 200 },
    { "task frame", 0x80e0c0, 3, KdcHleTaskRunFrame, setup_task_frame, { { 0xe0c0, 0xe0f6 }, { 0xe100, 0xe434 } }, 1200 },
    { "task suspend all", 0x80e46b, 3, KdcHleTaskSuspendAll, setup_task_suspend, ONE(0xe46b, 0xe487), 60 },
    { "task resume one", 0x80e487, 3, KdcHleTaskResumeOne, setup_task_resume_one, ONE(0xe487, 0xe49a), 40 },
    { "task resume all", 0x80e49a, 3, KdcHleTaskResumeAll, setup_task_resume_all, ONE(0xe49a, 0xe4b6), 60 },
    { "task create world flipped", 0x80e4b6, 3, KdcHleTaskCreateWorldFlipped, setup_task_create, ONE(0xe4b6, 0xe4f2), 60 },
    { "task create world", 0x80e4f2, 3, KdcHleTaskCreateWorld, setup_task_create, ONE(0xe4f2, 0xe526), 60 },
    { "task create world return", 0x80e525, 3, KdcHleTaskCreateWorldReturn, setup_plain, ONE(0xe525, 0xe526), 60 },
    { "task clone", 0x80e74a, 3, KdcHleTaskClone, setup_task_clone, ONE(0xe74a, 0xe78d), 100 },
    { "task clone stop", 0x80e776, 3, KdcHleTaskCloneStop, setup_task_clone_stop, ONE(0xe776, 0xe78d), 60 },
    { "task create screen", 0x80e526, 3, KdcHleTaskCreateScreen, setup_task_create, ONE(0xe526, 0xe55a), 60 },
    { "task find", 0x80e654, 3, KdcHleTaskFind, setup_task_find, ONE(0xe654, 0xe667), 60 },
    { "task free type", 0x80e667, 3, KdcHleTaskFreeType, setup_task_find, ONE(0xe667, 0xe67f), 60 },

    { "upload list", 0x808696, 3, KdcHleUploadListQueue, setup_upload_list, ONE(0x8696, 0x86e6), 300 },
    { "upload queue", 0x8086e6, 3, KdcHleUploadQueue, setup_upload_queue, ONE(0x86e6, 0x8768), 500 },
    { "buffer reserve long", 0x808768, 3, KdcHleUploadBufferReserveLong, setup_reserve, ONE(0x8768, 0x876c), 100 },
    { "buffer reserve", 0x80876c, 2, KdcHleUploadBufferReserve, setup_reserve, ONE(0x876c, 0x8799), 300 },
    { "hdma stage long", 0x808799, 3, KdcHleHdmaChannelStageLong, setup_hdma, ONE(0x8799, 0x879d), 100 },
    { "hdma stage", 0x80879d, 2, KdcHleHdmaChannelStage, setup_hdma, ONE(0x879d, 0x87d5), 100 },
    { "hdma window 1", 0x809091, 3, KdcHleHdmaStageWindow1, setup_hdma, ONE(0x9091, 0x90a9), 60 },
    { "hdma windows", 0x8090a9, 3, KdcHleHdmaStageWindows, setup_hdma, ONE(0x90a9, 0x90c1), 60 },
    { "hdma disable", 0x8090c1, 3, KdcHleHdmaDisableChannel4, setup_plain, ONE(0x90c1, 0x90c8), 40 },
    { "palette copy", 0x8090c8, 3, KdcHlePaletteCopy, setup_palette, ONE(0x90c8, 0x90e7), 100 },

    { "oam finish", 0x808866, 3, KdcHleOamFinish, setup_oam, ONE(0x8866, 0x8a1a), 200 },
    { "oam upload", 0x8082a8, 2, KdcHleOamUpload, setup_oam_upload, ONE(0x82a8, 0x82ce), 60 },
    { "oam upload start", 0x8082ca, 2, KdcHleOamUploadStart, setup_oam_upload_start, ONE(0x82ca, 0x82ce), 60 },
    { "balls submit near", 0x808ed8, 2, KdcHleBallsSubmitNear, setup_balls, ONE(0x8ed8, 0x8edd), 300 },
    { "balls submit", 0x819fc3, 3, KdcHleBallsSubmit, setup_balls, ONE(0x9fc3, 0xa08a), 800 },
    { "overlay before", 0x81a08a, 2, KdcHleBallOverlayBefore, setup_overlay, ONE(0xa08a, 0xa095), 60 },
    { "overlay after", 0x81a095, 2, KdcHleBallOverlayAfter, setup_overlay, ONE(0xa095, 0xa0a0), 60 },
    { "overlay submit", 0x81a0a0, 2, KdcHleBallOverlaySubmit, setup_overlay, ONE(0xa0a0, 0xa0bb), 60 },
    { "ball order", 0x81a0c7, 2, KdcHleBallDrawOrder, setup_balls, ONE(0xa0c7, 0xa121), 200 },
    { "course markers", 0x81ae36, 3, KdcHleCourseMarkersSubmit, setup_course_objects, ONE(0xae36, 0xaeaf), 200 },
    { "trail", 0x81aeaf, 3, KdcHleTrailSubmit, setup_course_objects, ONE(0xaeaf, 0xaf82), 200 },
    { "marker terrain", 0x81ae70, 3, KdcHleMarkerTerrain, setup_marker_submit, ONE(0xae70, 0xae76), 200 },
    { "marker occluder", 0x81aea1, 3, KdcHleMarkerOccluder, setup_marker_submit, ONE(0xaea1, 0xaeaf), 200 },
    { "trail terrain", 0x81aefc, 3, KdcHleTrailTerrain, setup_trail_submit, ONE(0xaefc, 0xaf02), 200 },
    { "trail occluder", 0x81af2d, 3, KdcHleTrailOccluder, setup_trail_submit, ONE(0xaf2d, 0xaf58), 200 },
    { "trail extra", 0x81af58, 3, KdcHleTrailExtra, setup_trail_submit, ONE(0xaf58, 0xaf82), 200 },
    { "occluder test", 0x82e608, 3, KdcHleOccluderTest, setup_occluder, ONE(0xe608, 0xe658), 400 },
    { "occluder bucket", 0x82e658, 3, KdcHleOccluderBucket, setup_occluder, ONE(0xe658, 0xe6a0), 200 },

    { "tilemap draw all", 0x80bb8b, 3, KdcHleTilemapDrawAll, setup_camera, ONE(0xbb8b, 0xbbaa), 24 },
    { "camera column", 0x80bbae, 2, KdcHleTilemapCameraColumn, setup_camera, ONE(0xbbae, 0xbbbf), 40 },
    { "camera row", 0x80bbc3, 2, KdcHleTilemapCameraRow, setup_camera, ONE(0xbbc3, 0xbbd4), 40 },
    { "tilemap row", 0x80bbd8, 2, KdcHleTilemapDrawRow, setup_camera, ONE(0xbbd8, 0xbd87), 600 },
    { "tilemap column", 0x80bd87, 2, KdcHleTilemapDrawColumn, setup_camera, ONE(0xbd87, 0xbef2), 200 },
    { "tilemap scroll", 0x80bef2, 3, KdcHleTilemapScroll, setup_camera, ONE(0xbef2, 0xbf4d), 100 },
    { "camera commit", 0x80bf4d, 3, KdcHleCameraCommit, setup_camera, ONE(0xbf4d, 0xbf90), 60 },
    { "camera ease", 0x81ba8a, 3, KdcHleCameraEase, setup_ease, ONE(0xba8a, 0xbaf3), 300 },

    { "queue reset", 0x808823, 3, KdcSpriteQueueReset, setup_plain, ONE(0x8823, 0x8860), 60 },
    { "queue clear long", 0x808841, 3, KdcSpriteQueueClearRtl, setup_plain, ONE(0x8841, 0x8860), 60 },
    { "queue clear", 0x808ae1, 2, KdcSpriteQueueClearNear, setup_plain, ONE(0x8ae1, 0x8b02), 60 },
    { "enqueue staged", 0x808b02, 3, KdcSpriteQueueEnqueueStaged, setup_enqueue, { { 0x8b02, 0x8b0e }, { 0x8b22, 0x8c08 } }, 200 },
    { "enqueue", 0x808b09, 3, KdcSpriteQueueEnqueue, setup_enqueue, { { 0x8b09, 0x8b0e }, { 0x8b22, 0x8c08 } }, 200 },
    { "queue consume", 0x808c08, 2, KdcSpriteQueueConsume, setup_consume, ONE(0x8c12, 0x8d89), 200 },
    { "consume buckets", 0x808c12, 2, KdcSpriteQueueConsumeBuckets, setup_consume, ONE(0x8c12, 0x8d89), 200 },
    { "expand queued", 0x808d89, 2, KdcSpriteLayoutExpandQueued, setup_expand, ONE(0x8d89, 0x8eac), 1200 },
    { "expand direct long", 0x808a1a, 3, KdcSpriteLayoutExpandDirectOuter, setup_expand_direct, ONE(0x8a1a, 0x8ae1), 600 },
    { "expand direct", 0x808a1e, 2, KdcSpriteLayoutExpandDirect, setup_expand_direct, ONE(0x8a1e, 0x8ae1), 600 },
    { "expand direct loop", 0x808a3d, 2, KdcSpriteLayoutExpandDirectLoop, setup_expand_loop, ONE(0x8a3d, 0x8ae1), 600 },
    { "draw world", 0x80e55a, 3, KdcHleSpriteDrawWorld, setup_task_draw, ONE(0xe55a, 0xe5a2), 400 },
    { "draw world cull", 0x80e55e, 3, KdcHleSpriteDrawWorldCull, setup_task_draw, ONE(0xe55e, 0xe5a2), 400 },
    { "draw screen", 0x80e5a2, 3, KdcHleSpriteDrawScreen, setup_task_draw, ONE(0xe5a2, 0xe5e2), 400 },
    { "draw screen cull", 0x80e5a6, 3, KdcHleSpriteDrawScreenCull, setup_task_draw, ONE(0xe5a6, 0xe5e2), 400 },
    { "position update", 0x80e5e2, 3, KdcHleSpritePositionUpdate, setup_task_draw, ONE(0xe5e2, 0xe60b), 60 },
    { "submit world", 0x80e60b, 3, KdcHleSpriteSubmitWorld, setup_submit, ONE(0xe60b, 0xe635), 200 },
    { "submit screen", 0x80e635, 3, KdcHleSpriteSubmitScreen, setup_submit, ONE(0xe635, 0xe654), 200 },
    { "actor submit", 0x809e8e, 2, KdcHleActorSpriteSubmit, setup_actor, ONE(0x9e8e, 0x9ebd), 300 },
    { "actor cull", 0x809e9e, 2, KdcHleActorSpriteCull, setup_cull, ONE(0x9e9e, 0x9ebd), 300 },
    { "course actor cull", 0x809eec, 3, KdcHleCourseActorCull, setup_cull, ONE(0x9eec, 0x9f0b), 300 },
    { "course actor submit", 0x809ebd, 3, KdcHleCourseActorSubmit, setup_actor, ONE(0x9ebd, 0x9f0b), 400 },
    /* $A582-$A590 needs bit 7 of the constant $2D42: unreachable. */
    { "project position", 0x81a4c6, 3, KdcHleProjectPosition, setup_plain, { { 0xa4c6, 0xa582 }, { 0xa591, 0xa5cd } }, 300 },
    { "projection return", 0x81a5cc, 3, KdcHleProjectPositionReturn, setup_plain, ONE(0xa5cc, 0xa5cd), 60 },
    { "terrain occlusion", 0x82f4fd, 3, KdcHleTerrainOcclusionClassify, setup_occlusion, ONE(0xf4fd, 0xf5ba), 600 },

    /* Each reward step ends in the wait at $80:E445, which returns to the
     * scheduler. */
    { "reward rise", 0x84efc1, 3, KdcHleRewardRise, setup_reward, ONE(0xefc1, 0xf00c), 60 },
    { "reward slow", 0x84f00c, 3, KdcHleRewardSlow, setup_reward, ONE(0xf00c, 0xf01f), 60 },
    { "reward settle", 0x84f01f, 3, KdcHleRewardSettle, setup_reward, ONE(0xf01f, 0xf032), 60 },
    { "reward hold", 0x84f032, 3, KdcHleRewardHold, setup_reward, ONE(0xf032, 0xf045), 60 },
    { "reward end", 0x84f045, 3, KdcHleRewardEnd, setup_reward, ONE(0xf045, 0xf04b), 60 },
    { "enemy shadow", 0x859753, 3, KdcHleEnemyShadow, setup_shadow, ONE(0x9753, 0x977e), 200 },
    { "enemy shadow submit", 0x85977a, 3, KdcHleEnemyShadowSubmit, setup_shadow_submit, ONE(0x977a, 0x977e), 100 },

    /* Game flow. Blocks run up to the call or wait they hand over at. */
    { "boot ready", 0x80f0ff, 3, KdcFlowBootReady, setup_flow, ONE(0xf0ff, 0xf102), 20, true },
    { "enter title", 0x80f120, 3, KdcFlowEnterTitle, setup_flow, ONE(0xf120, 0xf124), 20, true },
    { "run title", 0x80f141, 3, KdcFlowRunTitle, setup_flow, ONE(0xf141, 0xf145), 20, true },
    { "enter demo", 0x80f15d, 3, KdcFlowEnterDemo, setup_flow, ONE(0xf15d, 0xf16b), 40, true },
    { "new game ready", 0x80f1df, 3, KdcFlowNewGameReady, setup_flow, ONE(0xf1df, 0xf1e3), 20, true },
    { "load hole", 0x80f256, 3, KdcFlowLoadHole, setup_flow, ONE(0xf256, 0xf25a), 20, true },
    { "hole loaded", 0x80f266, 3, KdcFlowHoleLoaded, setup_flow, ONE(0xf266, 0xf26a), 20, true },
    { "hole finished", 0x80f48c, 3, KdcFlowHoleFinished, setup_flow, ONE(0xf48c, 0xf495), 40, true },
    { "frame step", 0x808f5b, 3, KdcFlowFrameStep, setup_frame_step, ONE(0x8f5b, 0x8f5e), 40, true },
    { "map selected", 0x80c168, 3, KdcFlowMapSelected, setup_flow, ONE(0xc168, 0xc16e), 40, true },
    { "course music", 0x80c967, 3, KdcHleCourseMusic, setup_delegating_block, ONE(0xc967, 0xc99d), 100, true },
    { "hole music", 0x80c988, 3, KdcFlowHoleMusic, setup_flow, ONE(0xc988, 0xc99d), 60, true },
    { "backdrop ramp", 0x80d4dd, 3, KdcHleBackdropRamp, setup_flow, ONE(0xd4dd, 0xd517), 100 },
    { "scenery ramp", 0x80d4fd, 3, KdcFlowSceneryRamp, setup_flow, ONE(0xd4fd, 0xd517), 60 },
    { "scenery load a", 0x80d6e2, 3, KdcHleSceneryLoadA, setup_delegating_block, ONE(0xd6e2, 0xd6fd), 40, true },
    { "scenery tiles a", 0x80d6e8, 3, KdcFlowSceneryTilesA, setup_flow, ONE(0xd6e8, 0xd6fd), 40, true },
    { "scenery map a", 0x80d703, 3, KdcFlowSceneryMapA, setup_flow, ONE(0xd703, 0xd712), 40 },
    { "scenery load b", 0x80d712, 3, KdcHleSceneryLoadB, setup_delegating_block, ONE(0xd712, 0xd72d), 40, true },
    { "scenery tiles b", 0x80d718, 3, KdcFlowSceneryTilesB, setup_flow, ONE(0xd718, 0xd72d), 40, true },
    { "scenery map b", 0x80d733, 3, KdcFlowSceneryMapB, setup_flow, ONE(0xd733, 0xd748), 40 },
    { "course palette", 0x80d839, 3, KdcHleCoursePaletteMain, setup_flow, ONE(0xd839, 0xd851), 60 },
    { "course palette select", 0x80d843, 3, KdcFlowPaletteMainSelect, setup_flow, ONE(0xd843, 0xd851), 40 },
    { "alternate palette", 0x80d851, 3, KdcHleCoursePaletteAlt, setup_flow, ONE(0xd851, 0xd869), 60 },
    { "alternate palette select", 0x80d85b, 3, KdcFlowPaletteAltSelect, setup_flow, ONE(0xd85b, 0xd869), 40 },
    { "turn begin", 0x81a619, 3, KdcFlowTurnBegin, setup_controls, ONE(0xa619, 0xa646), 60, .controls = true },
    { "aim frame", 0x81a680, 3, KdcFlowAimFrame, setup_controls, ONE(0xa680, 0xa683), 60, .controls = true },
    { "prediction length", 0x81aa0e, 3, KdcFlowPredictionLength, setup_aim_path, { { 0xaa0e, 0xaa29 }, { 0xaa2b, 0xaa34 }, { 0xaa3a, 0xaa3e }, { 0xaa44, 0xaa8b }, { 0xaa8d, 0xaa92 }, { 0xaa9a, 0xaab6 }, { 0xaab8, 0xaabd }, { 0xaaca, 0xaae0 }, { 0xaae3, 0xaaf1 } }, 400 },
    { "spin frame", 0x81bfa9, 3, KdcFlowSpinFrame, setup_controls, ONE(0xbfa9, 0xbfb1), 60, .controls = true },
    { "spin buttons", 0x81bfb5, 3, KdcFlowSpinButtons, setup_controls, ONE(0xbfb5, 0xbfe1), 60, .controls = true },
    { "power frame", 0x81c005, 3, KdcFlowPowerFrame, setup_controls, ONE(0xc005, 0xc038), 60, .controls = true },
    { "shot committed", 0x81c04c, 3, KdcFlowShotCommitted, setup_flow, ONE(0xc04c, 0xc050), 20, true },
    { "load map graphics", 0x82b14b, 3, KdcFlowLoadMapGraphics, setup_map, ONE(0xb14b, 0xb16f), 10, true },
    { "load map collision", 0x82b1ca, 3, KdcFlowLoadMapCollision, setup_map, ONE(0xb1ca, 0xb220), 10, true },
    { "title frame", 0x83b647, 3, KdcFlowTitleFrame, setup_flow, ONE(0xb647, 0xb64b), 20, true },
    { "title poll", 0x83b64b, 3, KdcFlowTitlePoll, setup_flow, ONE(0xb64b, 0xb661), 100, true },
    { "title input", 0x83b651, 3, KdcFlowTitleInput, setup_flow, ONE(0xb651, 0xb661), 100, true },
    { "title accepted", 0x83b675, 3, KdcFlowTitleAccepted, setup_flow, ONE(0xb675, 0xb679), 20, true },
    { "root menu result", 0x83b74e, 3, KdcFlowRootMenuResult, setup_flow, ONE(0xb74e, 0xb764), 60, true },
    { "two player result", 0x83b836, 3, KdcFlowTwoPlayerMenuResult, setup_flow, ONE(0xb836, 0xb84a), 60, true },
    { "two player chosen", 0x83b83e, 3, KdcFlowTwoPlayerChosen, setup_flow, ONE(0xb83e, 0xb847), 20, true },
    { "menu laid out", 0x83bbd8, 2, KdcFlowMenuLaidOut, setup_flow, ONE(0xbbd8, 0xbbec), 60 },
    { "scorecard column", 0x83cf26, 3, KdcFlowScorecardColumn, setup_scorecard, ONE(0xcf26, 0xcf2e), 40, true },
    { "scorecard wait", 0x83d495, 3, KdcFlowScorecardWait, setup_flow, ONE(0xd495, 0xd49d), 60, true },
    { "score store", 0x83d4f6, 3, KdcHleScoreStore, setup_flow, ONE(0xd4f6, 0xd518), 60 },
    { "score stored", 0x83d50a, 3, KdcFlowScoreStored, setup_flow, ONE(0xd50a, 0xd50b), 20 },
    { "course select", 0x83d518, 3, KdcFlowCourseSelect, setup_flow, ONE(0xd518, 0xd535), 40, true },
    { "handicap grid", 0x83dd22, 2, KdcFlowHandicapGrid, setup_flow, ONE(0xdd22, 0xdd4e), 400 },
    { "handicap row settings", 0x83dd4e, 2, KdcHleGridRowSettings, setup_grid, ONE(0xdd4e, 0xdd5c), 100 },
    { "handicap row mark", 0x83dd5c, 2, KdcHleGridRowMark, setup_grid, ONE(0xdd5c, 0xdd62), 100 },
    { "handicap setting", 0x83de48, 2, KdcHleGridSetting, setup_grid, ONE(0xde48, 0xdea1), 100 },
    { "handicap mark", 0x83df0e, 2, KdcHleGridMark, setup_grid, ONE(0xdf0e, 0xdf35), 100 },
    { "handicap tiles", 0x83df35, 2, KdcHleGridPaint, setup_grid, ONE(0xdf35, 0xdf64), 100 },
    { "handicap apply", 0x83dfc0, 3, KdcFlowHandicapApply, setup_flow, ONE(0xdfc0, 0xdfeb), 400 },
    { "palette scripts", 0x8482b2, 3, KdcFlowPaletteScripts, setup_flow, ONE(0x82b2, 0x82c3), 40, true },
    { "weather select", 0x84cd38, 3, KdcFlowWeatherSelect, setup_flow, ONE(0xcd38, 0xcd42), 40, true },
    { "course intro", 0x86fc95, 3, KdcFlowCourseIntro, setup_flow, ONE(0xfc95, 0xfc98), 20, true },

    { "stream paced", 0x80a206, 3, KdcHlePacedStreamDecode, setup_paced_stream, ONE(0xa206, 0xa342), 400 },
    { "random", 0x8087dd, 3, KdcHleRandom, setup_plain, ONE(0x87dd, 0x8815), 60 },
    { "multiply by byte", 0x80a342, 3, KdcHleMultiplySignedByByte, setup_numbers, ONE(0xa342, 0xa367), 100 },
    { "multiply mixed", 0x80a367, 3, KdcHleMultiplyMixed, setup_numbers, ONE(0xa367, 0xa378), 200 },
    { "multiply signed", 0x80a378, 3, KdcHleMultiplySigned, setup_numbers, ONE(0xa378, 0xa3e1), 300 },
    { "multiply bytes", 0x80a3e2, 3, KdcHleMultiplyBytes, setup_numbers, ONE(0xa3e2, 0xa3f5), 100 },
    { "multiply unsigned", 0x80a3f5, 3, KdcHleMultiplyUnsigned, setup_numbers, ONE(0xa3f5, 0xa453), 300 },
    { "multiply unsigned byte", 0x80a453, 3, KdcHleMultiplyByByte, setup_numbers, ONE(0xa453, 0xa481), 200 },
    { "cosine", 0x80a4b3, 3, KdcHleCosine, setup_angle, ONE(0xa4b3, 0xa4ba), 100 },
    { "sine", 0x80a4ba, 3, KdcHleSine, setup_angle, ONE(0xa4ba, 0xa4c1), 100 },
    { "direction", 0x80a4c1, 3, KdcHleDirection, setup_direction, ONE(0xa4c1, 0xa594), 800 },
    { "round to byte", 0x80a594, 3, KdcHleRoundToByte, setup_numbers, ONE(0xa594, 0xa5a2), 100 },

    { "music play", 0x80b4ac, 3, KdcHleMusicPlay, setup_music, ONE(0xb4ac, 0xb4f1), 60 },
    { "music start", 0x80b4f1, 3, KdcHleMusicStart, setup_music, ONE(0xb4f1, 0xb521), 80 },
    { "music load", 0x80b521, 3, KdcHleMusicLoad, setup_music, ONE(0xb521, 0xb542), 40 },
    { "effect play", 0x80b542, 3, KdcHleSoundEffectPlay, setup_effect, ONE(0xb542, 0xb5a4), 600 },
    { "effect claim", 0x80b5a4, 2, KdcHleSoundEffectClaim, setup_effect_channel, ONE(0xb5a4, 0xb5b1), 60 },
    { "effect reserve", 0x80b5b1, 2, KdcHleSoundEffectReserve, setup_effect_channel, ONE(0xb5b1, 0xb5ca), 60 },
    { "sound silence", 0x80b5d6, 3, KdcHleSoundSilence, setup_sound, ONE(0xb5d6, 0xb5f1), 60 },
    { "volume full", 0x80b5f1, 3, KdcHleVolumeFull, setup_volume, ONE(0xb5f1, 0xb600), 40 },
    { "volume set", 0x80b5f4, 3, KdcHleVolumeSet, setup_volume, ONE(0xb5f4, 0xb600), 40 },
    { "volume adjust", 0x80b600, 3, KdcHleVolumeAdjust, setup_volume, ONE(0xb600, 0xb620), 100 },
    { "volume fade", 0x80b620, 3, KdcHleVolumeFade, setup_volume, ONE(0xb620, 0xb651), 200 },
    { "sound bank load", 0x80b651, 3, KdcHleSoundBankLoad, setup_bank_number, ONE(0xb651, 0xb69b), 14 },
    { "song load", 0x80b69b, 2, KdcHleSongLoad, setup_song_number, ONE(0xb69b, 0xb6b4), 14 },
    { "transfer send", 0x80b6b4, 2, KdcHleApuTransferSend, setup_send, ONE(0xb6b4, 0xb6f1), 200 },
    { "transfer block", 0x80b6b8, 2, KdcHleApuTransferNextBlock, setup_next_block, ONE(0xb6b8, 0xb6f1), 100 },
    { "transfer word", 0x80b6d0, 2, KdcHleApuTransferNextWord, setup_next_word, ONE(0xb6b8, 0xb6f1), 100 },
    { "transfer poll", 0x80b6d2, 2, KdcHleApuTransferPollWord, setup_next_word, ONE(0xb6b8, 0xb6f1), 100 },
    { "transfer end", 0x80b6f1, 2, KdcHleApuTransferEnd, setup_end, ONE(0xb6f1, 0xb70a), 100 },
    { "transfer idle", 0x80b702, 2, KdcHleApuTransferPollIdle, setup_poll_idle, ONE(0xb702, 0xb70a), 60 },
    { "transfer begin", 0x80b70a, 2, KdcHleApuTransferBegin, setup_poll_ports, ONE(0xb70a, 0xb729), 100 },
    { "transfer ready", 0x80b718, 2, KdcHleApuTransferPollReady, setup_poll_ports, ONE(0xb718, 0xb729), 60 },

    /* Services of the NMI handler. */
    { "brightness fade", 0x808216, 2, KdcHleBrightnessFade, setup_vblank, ONE(0x8216, 0x8250), 300 },
    { "palette upload", 0x808250, 2, KdcHlePaletteUpload, setup_vblank, ONE(0x8250, 0x8288), 100 },
    { "joypad read", 0x8082ce, 2, KdcHleJoypadRead, setup_joypad, ONE(0x82ce, 0x8347), 600 },
    { "scroll upload", 0x808347, 2, KdcHleScrollUpload, setup_vblank, ONE(0x8347, 0x8386), 60 },
    { "vram requests", 0x808386, 2, KdcHleVramRequestsUpload, setup_vblank, ONE(0x8386, 0x83d2), 200 },
    { "hdma commit", 0x8083d2, 2, KdcHleHdmaCommit, setup_vblank, ONE(0x83d2, 0x83fc), 200 },
    { "hdma channel commit", 0x8083e7, 2, KdcHleHdmaChannelCommit, setup_hdma_commit, ONE(0x83e7, 0x83fc), 60 },
    { "hdma commit long", 0x8083fc, 3, KdcHleHdmaChannelCommitLong, setup_vblank, ONE(0x83fc, 0x840c), 60 },
    { "vblank callback", 0x80840c, 2, KdcHleVblankCallback, setup_vblank, ONE(0x840c, 0x841a), 100 },
    { "context save", 0x80841a, 3, KdcHleContextSave, setup_context_save, ONE(0x841a, 0x843e), 60 },
    { "context restore", 0x80843e, 3, KdcHleContextRestore, setup_context_restore, ONE(0x843e, 0x845f), 60 },
    { "frame wait long", 0x80845f, 3, KdcHleFrameWaitLong, setup_wait, ONE(0x845f, 0x84b1), 400 },
    { "frame wait", 0x808463, 2, KdcHleFrameWait, setup_wait, ONE(0x8463, 0x84b1), 400 },
    { "frame wait done", 0x808484, 2, KdcHleFrameWaitDone, setup_wait_done, ONE(0x8484, 0x84b1), 200 },
    { "blank wait long", 0x8084ba, 3, KdcHleBlankWaitLong, setup_wait, ONE(0x84ba, 0x84d6), 60 },
    { "blank wait", 0x8084be, 2, KdcHleBlankWait, setup_wait, ONE(0x84be, 0x84d6), 60 },
    { "blank wait done", 0x8084d1, 2, KdcHleBlankWaitDone, setup_blank_done, ONE(0x84d1, 0x84d6), 60 },

    { "script clear", 0x87803b, 3, KdcHleScriptClearAll, setup_scripts, ONE(0x803b, 0x804c), 30 },
    { "script start", 0x87804c, 3, KdcHleScriptStart, setup_script_start, ONE(0x804c, 0x8085), 100 },
    { "script stop", 0x878087, 3, KdcHleScriptStop, setup_script_stop, ONE(0x8087, 0x808e), 30 },
    /* An index past its table hangs the original, so no case takes one. */
    { "script run", 0x87808e, 3, KdcHleScriptRun, setup_scripts, { { 0x808e, 0x80f4 }, { 0x814e, 0x85bd } }, 1500 },
    { "script channel", 0x878096, 3, KdcHleScriptChannel, setup_script_resume, ONE(0x8096, 0x80f4), 200 },
    { "script next channel", 0x87809d, 3, KdcHleScriptNextChannel, setup_script_resume, ONE(0x8096, 0x80f4), 200 },
    { "script callbacks", 0x8780a7, 3, KdcHleScriptCallbacks, setup_script_resume, ONE(0x80a7, 0x80c2), 100 },
    { "script fetch", 0x8780e9, 3, KdcHleScriptFetch, setup_script_resume, ONE(0x8096, 0x80f4), 200 },

    /* One step of one ball. */
    { "ball step", 0x81801c, 3, KdcHleBallStep, setup_ball, ONE(0x801c, 0x811b), 3000 },
    { "airborne floor", 0x81811b, 3, KdcHleBallAirborneFloor, setup_landing, ONE(0x811b, 0x8136), 200 },
    { "ground floor", 0x818436, 3, KdcHleBallGroundFloor, setup_rolling, ONE(0x8436, 0x8451), 200 },
    { "object contact", 0x8187fb, 3, KdcHleBallWaterMaintain, setup_moved, ONE(0x87fb, 0x8805), 60 },
    { "air move", 0x818805, 3, KdcHleBallAirMove, setup_ball, ONE(0x8805, 0x88af), 200 },
    { "air collide", 0x8188af, 3, KdcHleBallAirCollide, setup_collision, ONE(0x88af, 0x88f9), 300 },
    { "landing plain", 0x8188f9, 3, KdcHleBallLandingPlain, setup_landing, ONE(0x88f9, 0x8905), 60 },
    { "landing", 0x818905, 3, KdcHleBallLanding, setup_landing, ONE(0x8905, 0x89aa), 600 },
    { "landing contact", 0x81892b, 3, KdcHleBallLandingContact, setup_landing, ONE(0x892b, 0x89aa), 300 },
    { "gravity", 0x81899f, 3, KdcHleBallGravity, setup_ball, ONE(0x899f, 0x89aa), 30 },
    { "fall out", 0x8189aa, 3, KdcHleBallFallOut, setup_landing, ONE(0x89aa, 0x89c2), 100 },
    { "ground move", 0x8189c2, 3, KdcHleBallGroundMove, setup_ball, ONE(0x89c2, 0x8a03), 100 },
    { "ground collide", 0x818a03, 3, KdcHleBallGroundCollide, setup_collision, { { 0x8a03, 0x8a47 }, { 0x8b78, 0x8be1 } }, 800 },
    { "roll plain", 0x818a47, 3, KdcHleBallRollPlain, setup_rolling, ONE(0x8a47, 0x8a56), 60 },
    { "roll", 0x818a56, 3, KdcHleBallRoll, setup_rolling, ONE(0x8a56, 0x8b78), 800 },
    { "wall hit stop", 0x818c48, 2, KdcHleBallWallHitStop, setup_collision, { { 0x8c48, 0x8c79 }, { 0x8c95, 0x8ce2 } }, 300 },
    { "landing hit stop", 0x818c79, 2, KdcHleBallLandingHitStop, setup_landing, ONE(0x8c79, 0x8ce2), 300 },
    { "hit stop frame", 0x818cb0, 2, KdcHleBallHitStopFrameDone, setup_hit_stop_resume, { { 0x8cab, 0x8cac }, { 0x8cb0, 0x8ce2 } }, 60 },
    { "spin release", 0x818ce2, 3, KdcHleBallSpinRelease, setup_landing, ONE(0x8ce2, 0x8d17), 100 },
    { "spin curve", 0x818d17, 3, KdcHleBallSpinCurve, setup_rolling, ONE(0x8d17, 0x8d52), 100 },
    { "spin curve turn", 0x818d21, 3, KdcHleBallSpinCurveTurn, setup_rolling, ONE(0x8d21, 0x8d52), 60 },
    { "ground step end", 0x818d52, 3, KdcHleBallGroundStepEnd, setup_rolling, ONE(0x8d52, 0x8d53), 10 },
    { "velocity transform", 0x818daf, 2, KdcHleBallVelocityTransform, setup_transform, ONE(0x8daf, 0x8e5b), 400 },
    { "velocity transform far", 0x818dab, 3, KdcHleBallVelocityTransformFar, setup_transform, ONE(0x8dab, 0x8e5b), 60 },
    { "heading", 0x818e60, 3, KdcHleBallHeadingUpdate, setup_ball, ONE(0x8e60, 0x8e98), 200 },
    { "cell crossing", 0x819001, 3, KdcHleBallCellCrossing, setup_moved, ONE(0x9001, 0x925e), 2000 },
    { "edge height", 0x81925e, 2, KdcHleBallEdgeHeightDifference, setup_edge, ONE(0x925e, 0x9286), 60 },
    { "corner compare", 0x819286, 2, KdcHleBallCornerCompare, setup_edge, ONE(0x9286, 0x92ac), 60 },
    { "cell update", 0x819479, 3, KdcHleBallCellUpdate, setup_cell, { { 0x9479, 0x952a }, { 0x9534, 0x9583 }, { 0x959a, 0x95e4 } }, 1500 },
    { "fence test", 0x8192ac, 2, KdcHleBallFenceTest, setup_fence, ONE(0x92ac, 0x92d0), 100 },
    { "edge bounce", 0x819390, 3, KdcHleBallEdgeBounce, setup_collision, ONE(0x9390, 0x93a0), 60 },
    { "wall bounce", 0x8193d1, 3, KdcHleBallWallBounce, setup_collision, { { 0x93d1, 0x93e2 }, { 0x93ea, 0x9444 } }, 200 },
    { "surface reflect", 0x819444, 3, KdcHleBallSurfaceReflect, setup_reflect, ONE(0x9444, 0x9479), 200 },
    { "fixed multiply signed", 0x819793, 3, KdcHleBallFixedMultiplyRounded, setup_fixed, ONE(0x9793, 0x97a9), 200 },
    { "fixed multiply", 0x8197a9, 3, KdcHleBallFixedMultiply, setup_fixed, ONE(0x97a9, 0x980b), 300 },
    { "seam test", 0x81980b, 3, KdcHleBallSeamTest, setup_rolling, { { 0x980b, 0x983b }, { 0x984b, 0x985d }, { 0x987d, 0x988f }, { 0x98af, 0x98c1 }, { 0x98e1, 0x98f3 }, { 0x9913, 0x9a0d } }, 2500 },
    { "spin marks", 0x819b61, 2, KdcHleBallSpinMarksSpawn, setup_marks, ONE(0x9b61, 0x9bd5), 400 },
    { "spin trail kind", 0x819bd5, 2, KdcHleBallSpinTrailKind, setup_effect, ONE(0x9bd5, 0x9be5), 60 },
    { "contact sound", 0x819be5, 2, KdcHleBallContactSound, setup_landing, ONE(0x9be5, 0x9c23), 200 },

    /* Special floor routines with other callers; the handlers follow in floor_groups(). */
    { "camera goal", 0x81a430, 3, KdcHleFloorCameraGoalFromWorld, setup_plain, ONE(0xa430, 0xa449), 20 },
    { "water drag under", 0x828344, 3, KdcHleFloorWaterDragUnder, setup_water, ONE(0x8344, 0x836e), 60 },
    { "water drag sinking", 0x82836e, 3, KdcHleFloorWaterDragSinking, setup_water, ONE(0x836e, 0x83ab), 60 },
    { "water height", 0x8283b9, 3, KdcHleFloorWaterHeight, setup_water, ONE(0x83b9, 0x83dd), 60 },
    { "water depth", 0x8283dd, 3, KdcHleFloorWaterDepth, setup_water, { { 0x83dd, 0x83ee }, { 0x8410, 0x84db } }, 1000 },
    /* Aiming preview: decomp_aim_preview.c. Left out: branches at $AA29, $AA8B, $AAB6,
     * $AB32, $AB90 and $ABFE that stop the game, and two that a rolling ball cannot
     * take, a bounce ($AAC7) and a repeated test of whether it flies ($AAE0). */
    { "preview path", 0x81a9b8, 3, KdcHleAimPath, setup_aim_path, { { 0xa9b8, 0xaa29 }, { 0xaa2b, 0xaa34 }, { 0xaaf1, 0xab32 }, { 0xab34, 0xab39 }, { 0xab41, 0xab90 }, { 0xab92, 0xab97 }, { 0xaba1, 0xabfe }, { 0xac00, 0xac05 }, { 0xac0f, 0xac3d } }, 500 },
    { "preview refresh", 0x81a956, 2, KdcHleAimRefresh, setup_aim_path, ONE(0xa956, 0xa9b8), 100 },
    { "preview idle", 0x81a98f, 2, KdcHleAimIdle, setup_aim_path, ONE(0xa98f, 0xa9b8), 200 },
    { "preview leaves course", 0x81ac3d, 2, KdcHleAimLeaveCourse, setup_aim_point, ONE(0xac3d, 0xac93), 300 },
    { "preview point", 0x81ac93, 2, KdcHleAimAddPoint, setup_aim_point, ONE(0xac93, 0xad75), 400 },
    { "preview marker", 0x81ad97, 2, KdcHleAimAddMarker, setup_aim_point, ONE(0xad97, 0xae36), 300 },
    { "preview step", 0x81af82, 2, KdcHleAimStep, setup_aim_step, { { 0xaf82, 0xb0be }, { 0xb0c4, 0xb455 } }, 4000 },
    { "launch velocity", 0x81ba0b, 3, KdcHleAimLaunch, setup_aim_angle, ONE(0xba0b, 0xba8a), 300 },
    { "launch velocity at", 0x81ba0e, 3, KdcHleAimLaunchAt, setup_aim_angle, ONE(0xba0e, 0xba8a), 300 },
    { "horizontal part", 0x81ba63, 2, KdcHleAimHorizontalPart, setup_reflect, ONE(0xba63, 0xba8a), 200 },
    { "ball to start", 0x81bb18, 2, KdcHleAimBallToStart, setup_aim_point, ONE(0xbb18, 0xbb3d), 40 },
    { "ball to floor", 0x81bb3d, 3, KdcHleAimBallToFloor, setup_aim_point, ONE(0xbb3d, 0xbb4a), 40 },
    { "view angle", 0x81bb4a, 3, KdcHleAimViewAngle, setup_aim_angle, ONE(0xbb4a, 0xbb62), 100 },
    { "point priority", 0x81bb62, 2, KdcHleAimPointPriority, setup_aim_point, ONE(0xbb62, 0xbbc5), 600 },
    /* Aiming controls: decomp_aim_controls.c. */
    { "aim rom check", 0x818000, 3, KdcHleAimRomCheck, setup_controls, ONE(0x8000, 0x801a), 20 },
    { "aim turn shot", 0x81b555, 2, KdcHleAimTurnShot, setup_controls, { { 0xb555, 0xb60a }, { 0xb60c, 0xb611 }, { 0xb617, 0xb672 }, { 0xb674, 0xb679 }, { 0xb67f, 0xb6ec } }, 1000 },
    { "aim snap angle", 0x81b6c3, 2, KdcHleAimSnapAngle, setup_controls, ONE(0xb6c3, 0xb6ec), 300 },
    { "aim look limits", 0x81b8eb, 3, KdcHleAimLookLimits, setup_controls, ONE(0xb8eb, 0xb908), 20 },
    { "aim arrows draw", 0x81b908, 3, KdcHleAimArrowsDraw, setup_controls, ONE(0xb908, 0xb9a2), 300 },
    { "aim look move", 0x81b9a2, 3, KdcHleAimLookMove, setup_controls, ONE(0xb9a2, 0xba0b), 300 },
    { "aim start save", 0x81baf3, 3, KdcHleAimStartSave, setup_controls, ONE(0xbaf3, 0xbb18), 20 },
    { "aim face aim", 0x81bca0, 3, KdcHleAimFaceAim, setup_controls, ONE(0xbca0, 0xbcb6), 300 },
    { "aim shot start", 0x81be7a, 3, KdcHleAimShotStart, setup_controls, ONE(0xbe7a, 0xbe91), 300 },
    { "aim shot tasks remove", 0x81c100, 3, KdcHleAimShotTasksRemove, setup_controls, ONE(0xc100, 0xc12e), 300 },
    { "aim spin move", 0x81c12e, 2, KdcHleAimSpinMove, setup_controls, ONE(0xc12e, 0xc1d5), 300 },
    { "aim status show", 0x83aeeb, 3, KdcHleAimStatusShow, setup_controls, ONE(0xaeeb, 0xaf1b), 300 },
    { "aim status hide", 0x83af82, 3, KdcHleAimStatusHide, setup_controls, ONE(0xaf82, 0xaf96), 300 },
    { "aim status clear", 0x83af96, 3, KdcHleAimStatusClear, setup_controls, ONE(0xaf96, 0xafa7), 300 },
    { "aim menu upload", 0x83afdc, 3, KdcHleAimMenuUpload, setup_controls, ONE(0xafdc, 0xafe4), 20 },
    { "aim spin window", 0x83b214, 3, KdcHleAimSpinWindow, setup_controls, ONE(0xb214, 0xb322), 1000 },
    { "aim window erase", 0x83b326, 3, KdcHleAimWindowErase, setup_controls, ONE(0xb326, 0xb33d), 300 },
    { "object order", 0x82e26b, 3, KdcHleAimObjectOrder, setup_object_order, { { 0xe26b, 0xe2b2 }, { 0xe2b4, 0xe2b9 }, { 0xe4b9, 0xe5b1 }, { 0xe5e5, 0xe608 } }, 1000 },
    { "terrain occlusion", 0x8798c9, 3, KdcHleTerrainOcclusion, setup_terrain_occlusion, { { 0x98c9, 0x9965 }, { 0x99de, 0x99fe } }, 400 },
    { "over water", 0x82c85f, 3, KdcHleFloorOverWater, setup_water, ONE(0xc85f, 0xc875), 200 },
    { "chosen spin", 0x81c1d5, 2, KdcHleAimSpin, setup_aim_angle, ONE(0xc1d5, 0xc2e6), 400 },
    { "shot speed", 0x81c2e9, 3, KdcHleAimShotSpeed, setup_aim_power, ONE(0xc2e9, 0xc310), 200 },
    { "bumper test", 0x829019, 3, KdcHleFloorBumperTest, setup_bumper, { { 0x9019, 0x911c }, { 0x9122, 0x913e }, { 0x914a, 0x91f6 }, { 0x92c2, 0x92d0 }, { 0x92dc, 0x9342 } }, 1500 },
    { "cup ball task", 0x82ad13, 3, KdcHleFloorCupBallTask, setup_cup, ONE(0xad13, 0xad36), 60 },
    { "cup depth", 0x82afe9, 3, KdcHleFloorCupDepthAt, setup_cup, ONE(0xafe9, 0xb027), 60 },
    { "nearest foe", 0x828e41, 3, KdcHleFloorNearestFoe, setup_foes, ONE(0x8e41, 0x8efb), 200 },
    { "belt half", 0x829e96, 3, KdcHleFloorBeltHalfFar, setup_belt, ONE(0x9e96, 0x9e9a), 60 },
    { "find the tee", 0x82acbf, 3, KdcHleFloorFindTee, setup_tee, ONE(0xacbf, 0xad13), 60 },
    { "tasks 5E", 0x82af90, 3, KdcHleFloorTasks5E, setup_cup, ONE(0xaf90, 0xafb0), 60 },
    { "cup direction", 0x82afb0, 3, KdcHleFloorCupDirection, setup_cup, ONE(0xafb0, 0xafe9), 100 },
    { "status event", 0x83abad, 3, KdcHleFloorHudEventPlayer, setup_event, ONE(0xabad, 0xabc5), 30 },
    { "status event hurt", 0x83abc5, 3, KdcHleFloorHudEventHurt, setup_event, ONE(0xabc5, 0xabdd), 30 },

    /* Obstacle geometry. */
    { "reflect from cell", 0x82e6b4, 3, KdcHleObstacleReflectFromCellCenter, setup_point, ONE(0xe6b4, 0xe701), 100 },
    { "reflect from point", 0x82e6c1, 3, KdcHleObstacleReflectFromPoint, setup_point, ONE(0xe6c1, 0xe701), 100 },
    { "sphere test", 0x82e701, 3, KdcHleObstacleSphereTest, setup_spheres, ONE(0xe701, 0xe7b0), 400 },
    { "sphere collision", 0x82e7b0, 3, KdcHleObstacleSphereCollision, setup_spheres, ONE(0xe7b0, 0xecd7), 300 },
    { "position restore", 0x82ecd7, 3, KdcHleObstaclePositionRestore, setup_ball, ONE(0xecd7, 0xecfc), 20 },
    { "arrow turn", 0x82ecfc, 3, KdcHleObstacleArrowTurn, setup_turn, { { 0xecfc, 0xed06 }, { 0xed0e, 0xed3b } }, 100 },
    { "velocity rotate", 0x82ed3b, 3, KdcHleObstacleVelocityRotate, setup_rotate, ONE(0xed3b, 0xed4c), 60 },
    { "vector rotate", 0x82ed4c, 3, KdcHleObstacleVectorRotate, setup_rotate, ONE(0xed4c, 0xedb5), 200 },
    { "quarter box", 0x82edd8, 3, KdcHleObstacleQuarterBoxTest, setup_point, ONE(0xedd8, 0xede9), 60 },
    { "mirror in line", 0x82ede9, 3, KdcHleObstacleMirrorInLine, setup_rotate, ONE(0xede9, 0xee9a), 200 },
    { "spark destroy", 0x82ee9a, 3, KdcHleObstacleSparkDestroyObject, setup_point, ONE(0xee9a, 0xeed8), 200 },
    { "impact effect", 0x82eed8, 3, KdcHleObstacleImpactEffect, setup_point, ONE(0xeed8, 0xeeed), 60 },
    { "minimum speed", 0x82ef23, 3, KdcHleObstacleMinimumSpeed, setup_minimum, ONE(0xef23, 0xef9b), 200 },
    { "pair minimum", 0x82ef9b, 3, KdcHleObstaclePairMinimum, setup_pair, ONE(0xef9b, 0xefcf), 200 },
};
const unsigned kUnitCount = sizeof(kUnits) / sizeof(kUnits[0]);

/* ---- Comparison ------------------------------------------------------------------ */

static void make_case(const Unit *unit, uint64_t seed) {
    s_rng = seed * 0x9e3779b97f4a7c15ull | 1;
    for (unsigned i = 0; i < 8; ++i) rnd();
    memset(&g_start, 0, sizeof(CpuState) + WRAM_SIZE);
    for (unsigned i = 0; i < WRAM_SIZE; i += 4) {
        uint32_t v = rnd();
        memcpy(g_start.wram + i, &v, 4);
    }
    CpuState *c = start();
    memset(c, 0, sizeof(*c));
    memset(&g_start.hw, 0, sizeof(g_start.hw));
    g_start.refresh_phase = g_start.refresh_upto = 0;
    g_start.steps = g_start.log_count = g_start.waits = 0;
    g_start.capped = g_start.failed = false;
    g_memsel = (uint8_t)chance(50);
    c->A = (uint16_t)rnd(); c->X = (uint16_t)rnd(); c->Y = (uint16_t)rnd();
    c->S = 0x1d80;
    c->D = chance(50) ? 0x1e00 : chance(50) ? 0x0000 : 0x1e35;
    c->DB = 0x7e;
    c->PB = (uint8_t)(unit->pc >> 16);
    c->P = (uint8_t)(rnd() & (CPU_P_N | CPU_P_V | CPU_P_Z | CPU_P_C | CPU_P_I));
    if (chance(3)) c->P |= CPU_P_D;              /* delegated to the original */
    cpu_p_to_mirrors(c);
    /* A return address in ROM that no case executes. */
    c->S = (uint16_t)(c->S - unit->frame);
    put(c->S + 1u, 0xfff0 - 1);
    if (unit->frame == 3) g_start.wram[c->S + 3u] = 0x80;
    g_saved = 0;
    g_flow_edits = g_flow_redirects = false;
    g_start.nmi_period = chance(25) ? 0 : 200u << below(9);
    g_start.pc = unit->pc;
    unit->setup();
    c->master_cycles = 1000; c->cycles = 0;
    g_start.refresh_upto = 1000;
    g_start.refresh_phase = below(1364);
    g_start.next_nmi = 1000 + below(g_start.nmi_period + 1);
    g_start.wait_seed = rnd();
    if (chance(15)) c->PB &= 0x7f;               /* $00-$02 mirrors */
    g_start.pc = (uint32_t)c->PB << 16 | (uint16_t)unit->pc;
}

static bool run_case(const Unit *unit, Machine *m, bool replaced, bool compiled, unsigned budget) {
    *m = g_start;
    m->cpu.ram = m->wram;
    g_m = m;
    g_bus_hash = g_bus_address_hash = 0;
    g_settled = g_bus_calls = g_inside_entered = 0;
    g_stage4_snes.beamMasterLast = 0;
    g_cart.cpuBusAddress = 0;
    g_use_replacements = replaced;
    g_step_budget = budget;
    g_trace = replaced ? g_trace_replaced : g_trace_original;
    g_trace_count = 0;
    g_at_boundary = false;
    g_block = unit->block ? unit : NULL;
    g_wait_limit = unit->controls ? 1 + g_start.wait_seed % 5 : 0;
    g_compiled_call = compiled;
    (void)run_frame(unit->frame, true, false);
    g_block = NULL;
    if (!replaced) g_trace_original_count = g_trace_count;
    log_event(0x20000000u, true);
    return !m->capped;
}

static void print_event(const char *label, const Event *e) {
    fprintf(stderr, "  %s %08X A=%04X X=%04X Y=%04X S=%04X D=%04X DB=%02X P=%02X "
            "PB=%02X cycles=%llu master=%llu wram=%016llX\n", label, e->kind_pc, e->a,
            e->x, e->y, e->s, e->d, e->db, e->p, e->pb, (unsigned long long)e->cycles,
            (unsigned long long)e->master, (unsigned long long)e->wram);
}

static bool same(const Unit *unit, uint64_t seed) {
    unsigned n = g_original.log_count < g_replaced.log_count
                     ? g_original.log_count : g_replaced.log_count;
    for (unsigned i = 0; i < n; ++i)
        if (memcmp(&g_original.log[i], &g_replaced.log[i], sizeof(Event)) != 0) {
            fprintf(stderr, "%s seed %llu: first divergence at event %u\n", unit->name,
                    (unsigned long long)seed, i);
            if (i) print_event("after   ", &g_original.log[i - 1]);
            print_event("original", &g_original.log[i]);
            print_event("replaced", &g_replaced.log[i]);
            for (unsigned j = 0, shown = 0; j < WRAM_SIZE && shown < 8; ++j)
                if (g_original.wram[j] != g_replaced.wram[j] && ++shown)
                    fprintf(stderr, "  final wram %05X: %02X / %02X\n", j,
                            g_original.wram[j], g_replaced.wram[j]);
            return false;
        }
    if (g_original.log_count != g_replaced.log_count) {
        fprintf(stderr, "%s seed %llu: %u events, replaced %u\n", unit->name,
                (unsigned long long)seed, g_original.log_count, g_replaced.log_count);
        return false;
    }
    /* Within a quiet window the C does not name the PCs that it passes. */
    for (unsigned i = 0; !GuestStage4() && (i < g_trace_count || i < g_trace_original_count); ++i)
        if (i >= g_trace_count || i >= g_trace_original_count ||
            g_trace_original[i] != g_trace_replaced[i]) {
            fprintf(stderr, "%s seed %llu: instruction %u is %06X, replaced %06X\n",
                    unit->name, (unsigned long long)seed, i, g_trace_original[i],
                    g_trace_replaced[i]);
            return false;
        }
    return memcmp(g_original.wram, g_replaced.wram, WRAM_SIZE) == 0;
}

/* Coverage and the share of discarded cases need all the cases, so they are checked only
 * without --stage4. */
static unsigned case_count(unsigned cases) { return g_stage4_oracle ? (cases + 3) / 4 : cases; }
static bool mostly_discarded(unsigned done, unsigned cases) { return !g_stage4_oracle && done * 2 < cases; }

/* Run the C of a case whose original run completed and compare the two. */
static bool replaced_matches(const char *name, const Unit *unit, uint64_t seed, bool compiled,
                             unsigned budget) {
    /* The spans of decomp_sprite_queue_native.h do not note addresses. */
    const bool spans = (unit->pc & 0x7fffff) >= 0x8800 && (unit->pc & 0x7fffff) < 0x8c80;
    uint64_t bus = 0, address = 0;
    for (int stage4 = 0; stage4 <= (g_stage4_oracle ? 1 : 0); ++stage4) {
        GuestSetStage4(stage4);
        if (!run_case(unit, &g_replaced, true, compiled, budget) || g_replaced.failed) {
            fprintf(stderr, "%s %06X seed %llu: replacement did not return\n", name,
                    (unsigned)unit->pc, (unsigned long long)seed);
            return false;
        }
        g_cost.settled[stage4] += g_settled; g_cost.bus_calls[stage4] += g_bus_calls;
        if (!same(unit, seed)) {
            fprintf(stderr, "  (%s from %06X, Stage 4 %s)\n", name, (unsigned)unit->pc,
                    stage4 ? "on" : "off");
            return false;
        }
        if (!stage4) { bus = g_bus_hash; address = g_bus_address_hash; }
        else if (!g_inside_entered && (bus != g_bus_hash || (!spans && address != g_bus_address_hash))) {
            fprintf(stderr, "%s %06X seed %llu: Stage 4 leaves another value or address on the bus\n",
                    name, (unsigned)unit->pc, (unsigned long long)seed);
            return false;
        }
    }
    return true;
}

static unsigned report_uncovered(const Unit *unit) {
    unsigned missing = 0;
    if (g_stage4_oracle) return 0;
    for (unsigned r = 0; r < RANGES; ++r) {
        uint32_t first = 0;
        for (uint32_t pc = unit->range[r][0]; pc <= unit->range[r][1]; ++pc) {
            uint32_t at = (unit->pc & 0x7f0000) | pc;
            bool gap = pc < unit->range[r][1] && !(g_covered[at >> 3] >> (at & 7) & 1);
            if (gap && !first) first = pc;
            if (!gap && first) {
                fprintf(stderr, "%s: original bytes %02X:%04X-%04X never executed\n",
                        unit->name, (unsigned)(unit->pc >> 16), first, pc - 1);
                first = 0;
            }
            missing += gap;
        }
    }
    return missing;
}

/* No recovered routine indexes with X=1 yet, so check the layer's page-cross
 * cost directly: each instruction runs from WRAM on interp816 and as C. */
static unsigned indexed_timing(void) {
    typedef void (*Op)(CpuState *, uint16_t, uint16_t);
    static const struct { uint8_t op; Op fn; } ops[] = {
        { 0xbd, LdaAbsX }, { 0xb9, LdaAbsY }, { 0x7d, AdcAbsX }, { 0x79, AdcAbsY },
        { 0xfd, SbcAbsX }, { 0xf9, SbcAbsY }, { 0xdd, CmpAbsX }, { 0xd9, CmpAbsY },
        { 0x3d, AndAbsX }, { 0x39, AndAbsY }, { 0x1d, OraAbsX }, { 0x19, OraAbsY },
        { 0x5d, EorAbsX }, { 0x59, EorAbsY }, { 0xbe, LdxAbsY }, { 0xbc, LdyAbsX },
        { 0x9d, StaAbsX }, { 0x99, StaAbsY }, { 0x9e, StzAbsX }, { 0xde, DecAbsX },
    };
    static Machine other;
    unsigned failures = 0;
    g_use_replacements = false;
    g_trace = NULL;
    for (unsigned i = 0; i < 16 * sizeof(ops) / sizeof(ops[0]); ++i) {
        unsigned at = i / 16, operand = 0x5000 + (i & 1 ? 0xf8 : 0x10);
        make_case(&kUnits[0], i);
        g_start.nmi_period = 0;
        CpuState *c = start();
        c->PB = 0x7e; c->DB = 0x7e;
        c->P = (uint8_t)((i & 2 ? CPU_P_X : 0) | (i & 4 ? CPU_P_M : 0) | (i & 8 ? CPU_P_C : 0));
        cpu_p_to_mirrors(c);
        if (c->x_flag) { c->X = 0x20; c->Y = 0x08; }
        g_start.pc = 0x7e4000;
        g_start.wram[0x4000] = ops[at].op;
        put(0x4001, operand);
        other = g_start;
        g_m = &g_start; step_original();
        g_m = &other; ops[at].fn(&other.cpu, 0x4000, (uint16_t)operand);
        snes_refresh_charge();
        const CpuState *a = &g_start.cpu, *b = &other.cpu;
        if (a->cycles != b->cycles || a->master_cycles != b->master_cycles ||
            a->A != b->A || a->X != b->X || a->Y != b->Y || a->P != b->P ||
            memcmp(g_start.wram, other.wram, WRAM_SIZE) != 0) {
            fprintf(stderr, "opcode %02X operand %04X P=%02X: cycles %llu/%llu\n",
                    ops[at].op, operand, c->P, (unsigned long long)a->cycles,
                    (unsigned long long)b->cycles);
            ++failures;
        }
    }
    return failures;
}

/* The audio side runs up to the clock at which a port is touched. That is the start
 * of the instruction, whatever the port's place in the operand. */
static unsigned port_clock(void) {
    static const struct { uint16_t address; bool byte; } kAccess[] = {
        { 0x2140, true }, { 0x217f, true }, { 0x213f, false }, { 0x2140, false }, { 0x2142, false },
    };
    static Machine other;
    unsigned failures = 0;
    g_use_replacements = false;
    g_trace = NULL;
    for (unsigned i = 0; i < 2 * sizeof(kAccess) / sizeof(kAccess[0]); ++i) {
        const uint16_t address = kAccess[i / 2].address;
        make_case(&kUnits[0], i);
        g_start.nmi_period = 0;
        CpuState *c = start();
        c->PB = 0x7e; c->DB = 0x80;
        c->P = kAccess[i / 2].byte ? CPU_P_M : 0;
        cpu_p_to_mirrors(c);
        g_start.pc = 0x7e4000;
        g_start.wram[0x4000] = i & 1 ? 0x8d : 0xad;     /* STA, LDA */
        put(0x4001, address);
        other = g_start;
        g_port_clock = 0;
        g_m = &g_start; step_original();
        const uint64_t expected = g_port_clock;
        g_port_clock = 0;
        g_m = &other;
        if (i & 1) StaAbs(&other.cpu, 0x4000, address); else LdaAbs(&other.cpu, 0x4000, address);
        if (expected && g_port_clock == expected) continue;
        fprintf(stderr, "audio port in a %s of $%04X: clock %llu/%llu\n", i & 1 ? "store" : "load",
                address, (unsigned long long)expected, (unsigned long long)g_port_clock);
        ++failures;
    }
    return failures;
}

/* HDMA takes bus time. When that crosses a deadline the boundary must yield
 * before the observer runs, or resuming at the same PC observes twice. That
 * holds whether the driver takes the slot or lets the body continue past it,
 * which has to bring the SPC up to date as a yield does. */
static unsigned hdma_boundary(bool continues, bool stage4) {
    static Snes snes;
    GuestSetStage4(stage4);
    make_case(&kUnits[0], 1);
    g_start.pc = 0x80dfba;
    start()->PB = 0x80; start()->P = 0; cpu_p_to_mirrors(start());
    g_start.nmi_period = 1000000;
    g_start.next_nmi = 1000 + 400;
    g_start.refresh_phase = 0;
    g_m = &g_start;
    g_trace = NULL;
    snes.beamMasterLast = 0;
    g_snes = &snes;
    g_hdma_event = 1000 + 70;            /* during the second instruction */
    g_hdma_clocks = 400; g_hdma_served = 0;
    g_apu_synced = 0;
    g_hdma_continue = continues;
    RecompReturn r = KdcHleTaskCreate(start());
    g_hdma_continue = false;
    g_snes = NULL;
    g_hdma_event = UINT64_MAX;
    if (r == YIELD && g_yield_pc == 0x80dfc0 && g_hdma_served == 1 && g_start.log_count == 0 &&
        (g_apu_synced != 0) == continues)
        return 0;
    fprintf(stderr, "hdma boundary (%d, %d): result %d resume %06X served %u observations %u\n",
            continues, stage4, (int)r, g_yield_pc, g_hdma_served, g_start.log_count);
    return 1;
}

/* Run the handlers of one group of special floors, with cases for each. Together
 * they must reach all of its code and every resumed point. */
static unsigned floor_group(unsigned group, unsigned *total) {
    const char *name = kFloorGroups[group].name;
    const uint16_t from = kFloorGroups[group].from, to = kFloorGroups[group].to;
    unsigned failures = 0, cases = 0, done = 0, yields = g_c_yields;
    memset(g_covered, 0, sizeof(g_covered));
    memset(g_floor_entered, 0, sizeof(g_floor_entered));
    for (unsigned u = 0; u < kdc_special_floor_entry_count; ++u) {
        const Unit *unit = &g_floor_units[u];
        const uint16_t pc = (uint16_t)unit->pc;
        if (pc < from || pc >= to || !is_handler(unit->pc)) continue;
        for (unsigned i = 0, bad = 0; i < case_count(kFloorGroups[group].cases) && bad < 3; ++i) {
            uint64_t seed = (uint64_t)unit->pc << 32 | i;
            ++cases;
            make_case(unit, seed);
            memset(g_pending, 0, sizeof(g_pending));
            if (!run_case(unit, &g_original, false, false, 100000)) continue;
            ++done;
            for (unsigned j = 0; j < sizeof(g_covered); ++j) g_covered[j] |= g_pending[j];
            if (!replaced_matches(name, unit, seed, false, 300000)) { ++bad; ++failures; }
        }
    }
    Unit code = { .name = name, .pc = 0x828000 };
    for (unsigned i = 0; i < sizeof(kFloorCode) / sizeof(kFloorCode[0]); ++i)
        /* $83AB is water code that only the switch calls. */
        if (kFloorCode[i][0] == 0x83ab ? from == 0xa3eb : kFloorCode[i][0] >= from && kFloorCode[i][0] < to) {
            code.range[0][0] = kFloorCode[i][0]; code.range[0][1] = kFloorCode[i][1];
            failures += report_uncovered(&code) != 0;
        }
    for (unsigned u = 0; u < kdc_special_floor_entry_count; ++u) {
        const uint16_t pc = (uint16_t)g_floor_units[u].pc;
        if (g_stage4_oracle || pc < from || pc >= to || g_floor_entered[u]) continue;
        fprintf(stderr, "%s: entry %06X never taken\n", name, (unsigned)g_floor_units[u].pc);
        ++failures;
    }
    if (mostly_discarded(done, cases)) {
        fprintf(stderr, "%s: too many discarded cases\n", name);
        ++failures;
    }
    printf("%-28s %4u/%u cases, %u yields\n", name, done, cases, g_c_yields - yields);
    *total += done;
    return failures;
}

/* The aiming controls by area, each with the code that its entries must reach:
 * address, end. Calls handed to the interpreter are left out. */
static const struct {
    const char *name;
    uint32_t code[4][2];
    unsigned cases;                              /* for each entry */
} kAimGroups[] = {
    { "aiming loop", { { 0x81a619, 0x81a646 }, { 0x81a64a, 0x81a80e }, { 0x81a812, 0x81a815 } }, 150 },
    { "aiming loop, final battle", { { 0x81a815, 0x81a936 }, { 0x81a93a, 0x81a956 } }, 300 },
    { "score cards and menu", { { 0x81bcb6, 0x81be74 }, { 0x83afa7, 0x83afe4 } }, 120 },
    { "shot task", { { 0x81be91, 0x81c04c }, { 0x81c050, 0x81c0f0 } }, 160 },
};
static bool in_group(unsigned group, uint32_t pc) {
    for (unsigned r = 0; r < 4; ++r)
        if (pc >= kAimGroups[group].code[r][0] && pc < kAimGroups[group].code[r][1]) return true;
    return false;
}

/* Every entry of one area, the flow points included, a few frames at a time. */
static unsigned aim_group(unsigned group, unsigned *total) {
    static const uint32_t kFlow[] = { 0x81a619, 0x81a680, 0x81bfa9, 0x81bfb5, 0x81c005 };
    const unsigned entries = kdc_aim_control_entry_count, flows = sizeof(kFlow) / sizeof(kFlow[0]);
    const char *name = kAimGroups[group].name;
    unsigned failures = 0, cases = 0, done = 0, yields = g_c_yields;
    memset(g_covered, 0, sizeof(g_covered));
    for (unsigned u = 0; u < entries + flows; ++u) {
        const Unit *unit = u < entries ? &g_aim_units[u] : find_unit(kFlow[u - entries]);
        if (!in_group(group, unit->pc)) continue;
        unsigned finished = 0;
        for (unsigned i = 0, bad = 0; i < case_count(kAimGroups[group].cases) && bad < 3; ++i) {
            uint64_t seed = (uint64_t)unit->pc << 32 | i;
            ++cases;
            make_case(unit, seed);
            memset(g_pending, 0, sizeof(g_pending));
            if (!run_case(unit, &g_original, false, false, 400000)) continue;
            ++done; ++finished;
            for (unsigned j = 0; j < sizeof(g_covered); ++j) g_covered[j] |= g_pending[j];
            if (!replaced_matches(name, unit, seed, false, 1000000)) { ++bad; ++failures; }
        }
        if (mostly_discarded(finished, kAimGroups[group].cases)) {
            fprintf(stderr, "%s %06X: too many discarded cases\n", name, (unsigned)unit->pc);
            ++failures;
        }
    }
    for (unsigned r = 0; r < 4 && kAimGroups[group].code[r][0]; ++r) {
        Unit code = { .name = name, .pc = kAimGroups[group].code[r][0] };
        code.range[0][0] = (uint16_t)kAimGroups[group].code[r][0];
        code.range[0][1] = (uint16_t)kAimGroups[group].code[r][1];
        failures += report_uncovered(&code) != 0;
    }
    printf("%-28s %4u/%u cases, %u yields\n", name, done, cases, g_c_yields - yields);
    *total += done;
    return failures;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--stage4") == 0) {
        g_stage4_oracle = true;
        --argc; ++argv;
    }
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f || fread(g_rom, 1, ROM_SIZE, f) != ROM_SIZE) return 2;
    fclose(f);
    /* Optional shard: unit index modulo N. Then the PCs compiled code calls. */
    unsigned shards = argc > 3 ? (unsigned)atoi(argv[3]) : 1;
    unsigned shard = argc > 3 ? (unsigned)atoi(argv[2]) : 0;
    for (int i = 4; i < argc; ++i) {
        if (g_called_count == sizeof(g_called) / sizeof(g_called[0])) return 2;
        g_called[g_called_count++] = (uint32_t)strtoul(argv[i], NULL, 16);
    }
    if (!index_units()) return 2;
    index_task_types();
    unsigned failures = shard == 0 ? indexed_timing() + port_clock() +
                                       hdma_boundary(false, false) + hdma_boundary(true, false) +
                                       hdma_boundary(false, true) + hdma_boundary(true, true)
                                     : 0, total = 0;
    GuestSetStage4(false);
    if (g_stage4_oracle) {
        g_cart.type = CART_LOROM; g_cart.rom = g_rom; g_cart.romSize = ROM_SIZE;
        g_stage4_snes.cart = &g_cart;
        g_snes = &g_stage4_snes;
    }
    for (unsigned u = 0; u < kUnitCount; ++u) {
        if (u % shards != shard) continue;
        const Unit *unit = &kUnits[u];
        unsigned done = 0, bad = 0, yields = g_c_yields;
        memset(g_covered, 0, sizeof(g_covered));
        for (unsigned i = 0; i < case_count(unit->cases) && bad < 3; ++i) {
            uint64_t seed = (uint64_t)unit->pc << 32 | i;
            make_case(unit, seed);
            memset(g_pending, 0, sizeof(g_pending));
            if (!run_case(unit, &g_original, false, false, 400000)) continue;
            ++done;
            for (unsigned j = 0; j < sizeof(g_covered); ++j) g_covered[j] |= g_pending[j];
            if (!replaced_matches(unit->name, unit, seed, (i & 1) && is_called(unit->pc), 1000000)) ++bad;
        }
        unsigned missing = report_uncovered(unit);
        printf("%-28s %4u/%u cases, %u yields\n", unit->name, done, case_count(unit->cases),
               g_c_yields - yields);
        if (mostly_discarded(done, unit->cases)) {
            fprintf(stderr, "%s: too many discarded cases\n", unit->name);
            ++failures;
        }
        failures += bad + (missing != 0);
        total += done;
    }
    for (unsigned i = 0; i < sizeof(kFloorGroups) / sizeof(kFloorGroups[0]); ++i)
        if (i % shards == shard) failures += floor_group(i, &total);
    for (unsigned i = 0; i < sizeof(kAimGroups) / sizeof(kAimGroups[0]); ++i)
        if (i % shards == shard) failures += aim_group(i, &total);
    if (g_stage4_oracle) {
        printf("stage4: boundaries %u %u bus-calls %u %u inside", g_cost.settled[0], g_cost.settled[1],
               g_cost.bus_calls[0], g_cost.bus_calls[1]);
        for (unsigned i = 0; i < INSIDE_COUNT; ++i) printf(" %u", g_inside_hits[i]);
        printf("\n");
    }
    printf("%u cases, %u replacement calls, %u yields, %u failures\n", total, g_c_calls,
           g_c_yields, failures);
    return failures != 0;
}

/* Differential oracle for the sprite queue/layout decompilation.
 *
 * The original 65816 bytes are executed by the independent interp816 core
 * from the verified local ROM. The replacement is invoked at the same call
 * boundary from the same trampoline. This file deliberately contains no ROM
 * bytes; the Python runner supplies the local ROM path at runtime.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "beam_frame_driver.h"
#include "cpu_state.h"
#include "interp816.h"
#include "decomp_sprite_queue.h"
#include "snes/snes.h"

#define WRAM_SIZE 0x20000u
#define ROM_SIZE  0x100000u
#define START     0x0200u

typedef struct Machine {
    uint8_t wram[WRAM_SIZE];
} Machine;

typedef struct Regs {
    uint16_t a, x, y, sp, dp;
    uint8_t pb, db, p;
    bool emulation;
} Regs;

typedef struct Image {
    Machine machine;
    Regs regs;
    uint16_t wait_pc;
} Image;

typedef struct Outcome {
    Machine machine;
    Regs regs;
    uint16_t pc;
    uint8_t pb;
    uint64_t cycles;
    uint64_t master_cycles;
    uint32_t observed[64];
    unsigned observed_count;
    int failed;
} Outcome;

static uint8_t g_rom[ROM_SIZE];
static Machine *g_bus_machine;
static Outcome *g_observer_outcome;
static int g_use_replacement;
static unsigned g_nested_expansion_originals;
static unsigned g_hdma_services;
static uint64_t g_test_last_hdma = UINT64_MAX;

Snes *g_snes;
static Snes g_test_snes;

static RecompReturn run_nested_execution(CpuState *cpu, uint32_t target_pc24,
                                         uint8_t frame_size, int suppress_first_target);

uint8_t g_memsel = 0;

uint32_t snes_master_clocks_until_line(const Snes *snes, uint32_t line) {
    if (!snes || line >= 262 || snes->vPos >= 262) return 0;
    uint32_t distance = 0;
    uint32_t v = snes->vPos;
    uint32_t h = snes->hPos;
    do {
        distance += 1364u - h;
        h = 0;
        v = (v + 1) % 262;
    } while (v != line);
    return distance;
}

uint32_t snes_master_clocks_until_irq(const Snes *snes) {
    (void)snes;
    return 0;
}

/* DRAM refresh, only while a test names the CPU that pays it. */
static CpuState *g_refresh_cpu;
static uint64_t g_refresh_upto, g_refresh_phase;
static unsigned g_boundaries;
void snes_refresh_state_get(uint64_t *phase, uint64_t *upto) {
    *phase = g_refresh_phase; *upto = g_refresh_cpu ? g_refresh_upto : UINT64_MAX;
}
void snes_refresh_charge(void) {
    ++g_boundaries;
    if (!g_refresh_cpu) return;
    g_refresh_phase += g_refresh_cpu->master_cycles - g_refresh_upto;
    while (g_refresh_phase >= 1364) {
        g_refresh_phase += 40 - 1364;
        g_refresh_cpu->master_cycles += 40;
    }
    g_refresh_upto = g_refresh_cpu->master_cycles;
}
uint8_t *cart_getRomPtr(Cart *cart, uint8_t bank, uint16_t addr) {
    (void)cart;
    return &g_rom[(((bank & 0x7fu) << 15) | (addr & 0x7fff)) % ROM_SIZE];
}
uint64_t g_apu_last_sync_master;
void RtlApuLock(void) {}
void RtlApuUnlock(void) {}
void rtl_sync_apu_to_cpu_locked(void) {}

void snes_sync_master_clock(Snes *snes, uint64_t master_clock) {
    if (!snes || master_clock <= snes->beamMasterLast) return;
    uint64_t position = (uint64_t)snes->vPos * 1364u + snes->hPos +
                        (master_clock - snes->beamMasterLast);
    position %= 262u * 1364u;
    snes->vPos = (uint16_t)(position / 1364u);
    snes->hPos = (uint16_t)(position % 1364u);
    snes->beamMasterLast = master_clock;
}

uint64_t snes_beam_frame_driver_get_hdma_event(void) {
    return g_test_last_hdma;
}

uint64_t snes_beam_frame_driver_next_hdma_event(bool *init) {
    uint32_t h = g_test_snes.hPos;
    uint32_t v = g_test_snes.vPos;
    uint64_t base = g_test_snes.beamMasterLast;
    uint64_t last = snes_beam_frame_driver_get_hdma_event();
    if (v == 0 && h <= 20) {
        uint64_t event = base + (20u - h);
        if (event != last) {
            *init = true;
            return event;
        }
    }
    if (v <= 224 && h <= 1106) {
        uint64_t event = base + (1106u - h);
        if (event != last) {
            *init = false;
            return event;
        }
    }
    if (v < 224) {
        *init = false;
        return base + snes_master_clocks_until_line(&g_test_snes, v + 1) + 1106u;
    }
    *init = true;
    return base + snes_master_clocks_until_line(&g_test_snes, 0) + 20u;
}

void snes_beam_frame_driver_set_hdma_event(uint64_t event) {
    g_test_last_hdma = event;
}

void snes_beam_frame_driver_service_hdma_event(bool init, uint64_t event) {
    (void)init;
    ++g_hdma_services;
    snes_beam_frame_driver_set_hdma_event(event);
}
/* What a Stage 4 span may assume. Zero keeps the instruction-level body. */
static uint64_t g_test_quiet_until;
static uint64_t g_test_master_deadline;
/* With g_slots, slots steal bus time and recovered C continues past them. While an
 * IRQ is armed nothing is quiet; g_slot_irqs arms one during every fourth line. */
static bool g_slots, g_slot_irqs;
static uint64_t g_slot_clocks;
static bool slot_irq_armed(void) { return g_slot_irqs && g_hdma_services % 4 == 3; }
SnesBeamSlot snes_beam_frame_driver_continue_past_slot(bool init, uint64_t event) {
    if (!g_slots || event >= g_test_master_deadline) return SNES_BEAM_SLOT_REFUSED;
    snes_beam_frame_driver_service_hdma_event(init, event);
    g_slot_clocks = g_slot_clocks * 31 + g_refresh_cpu->master_cycles;
    g_refresh_cpu->master_cycles += g_hdma_services * 97 % 300;
    snes_sync_master_clock(g_snes, g_refresh_cpu->master_cycles);
    return g_refresh_cpu->master_cycles >= g_test_master_deadline ? SNES_BEAM_SLOT_YIELD
                                                                 : SNES_BEAM_SLOT_CONTINUE;
}
uint64_t snes_beam_frame_driver_quiet_until(void) {
    bool init;
    if (!g_slots || !g_test_quiet_until) return g_test_quiet_until;
    if (slot_irq_armed()) return 0;
    const uint64_t slot = snes_beam_frame_driver_next_hdma_event(&init);
    return slot < g_test_quiet_until ? slot : g_test_quiet_until;
}

static uint32_t g_test_yield_pc;

bool interp_bridge_in_interrupt_body(void) { return false; }
bool interp_bridge_interrupt_boundary(CpuState *cpu, uint32_t pc24) {
    (void)cpu; (void)pc24;
    return false;
}
void interp_bridge_run_original_next(uint32_t pc24) { (void)pc24; }
int interp_bridge_lle_master_deadline_reached(const CpuState *cpu) {
    return g_test_master_deadline != 0 && cpu->master_cycles >= g_test_master_deadline;
}

RecompReturn interp_bridge_lle_yield_unwind(CpuState *cpu, uint32_t resume_pc24) {
    (void)cpu;
    g_test_yield_pc = resume_pc24;
    return (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE;
}

int interp816_opcode_hook(uint32_t addr) {
    (void)addr;
    return 0;
}

uint32_t cpu_region_speed(uint32_t adr) {
    uint8_t bank = (uint8_t)(adr >> 16);
    uint16_t addr = (uint16_t)adr;
    if (bank >= 0x40 && bank <= 0x7f) return 8;
    if (bank >= 0xc0) return g_memsel ? 6 : 8;
    if (addr >= 0x8000) {
        if (bank <= 0x3f) return 8;
        return g_memsel ? 6 : 8;
    }
    if (addr < 0x2000) return 8;
    if (addr < 0x4000) return 6;
    if (addr < 0x4200) return 12;
    if (addr < 0x6000) return 6;
    return 8;
}

static int machine_wram_offset(uint8_t bank, uint16_t addr) {
    if (bank == 0x7e) return addr;
    if (bank == 0x7f) return 0x10000 + addr;
    if (addr < 0x2000 && (bank <= 0x3f || (bank >= 0x80 && bank <= 0xbf)))
        return addr;
    return -1;
}

static uint64_t s_bus_master;
static uint64_t s_bus_cycles;

static void note_bus_access(uint32_t adr) {
    s_bus_master += cpu_region_speed(adr);
    s_bus_cycles++;
}

static void reset_bus_accesses(void) {
    s_bus_master = 0;
    s_bus_cycles = 0;
}

static uint64_t finish_interp_master(unsigned cycles) {
    uint64_t bus_master = s_bus_master;
    uint64_t bus_cycles = s_bus_cycles;
    unsigned internal = cycles > bus_cycles ? (unsigned)(cycles - bus_cycles) : 0;
    return bus_master + (uint64_t)internal * 6u;
}

static uint8_t machine_read(Machine *m, uint32_t adr) {
    note_bus_access(adr);
    uint8_t bank = (uint8_t)(adr >> 16);
    uint16_t addr = (uint16_t)adr;
    int off = machine_wram_offset(bank, addr);
    if (off >= 0) return m->wram[off];
    if (addr >= 0x8000 && bank != 0x7e && bank != 0x7f) {
        uint32_t phys = ((uint32_t)(bank & 0x7f) << 15) | (addr & 0x7fff);
        return g_rom[phys % ROM_SIZE];
    }
    return 0;
}

static void machine_write(Machine *m, uint32_t adr, uint8_t value) {
    note_bus_access(adr);
    uint8_t bank = (uint8_t)(adr >> 16);
    uint16_t addr = (uint16_t)adr;
    int off = machine_wram_offset(bank, addr);
    if (off >= 0) m->wram[off] = value;
}

static uint8_t interp_bus_read(void *mem, uint32_t adr) {
    return machine_read((Machine *)mem, adr);
}

static void interp_bus_write(void *mem, uint32_t adr, uint8_t value) {
    machine_write((Machine *)mem, adr, value);
}

/* Production cpu_state.c bus replacements for the fixture. They intentionally
 * use the same alias rules as the runtime while keeping the fixture small. */
uint8 cpu_read8(CpuState *cpu, uint8 bank, uint16 addr) {
    uint8_t value = machine_read(g_bus_machine, ((uint32_t)bank << 16) | addr);
    cpu->open_bus = value;
    return value;
}

uint16 cpu_read16(CpuState *cpu, uint8 bank, uint16 addr) {
    uint8_t lo = cpu_read8(cpu, bank, addr);
    uint8_t hi = cpu_read8(cpu, bank, (uint16_t)(addr + 1));
    return (uint16)(lo | ((uint16)hi << 8));
}

void cpu_write8(CpuState *cpu, uint8 bank, uint16 addr, uint8 value) {
    machine_write(g_bus_machine, ((uint32_t)bank << 16) | addr, value);
    cpu->open_bus = value;
}

void cpu_write16(CpuState *cpu, uint8 bank, uint16 addr, uint16 value) {
    cpu_write8(cpu, bank, addr, (uint8)value);
    cpu_write8(cpu, bank, (uint16_t)(addr + 1), (uint8)(value >> 8));
}

uint8 cpu_read8_paced(CpuState *cpu, uint8 bank, uint16 addr) {
    cpu->master_cycles += cpu_region_speed(((uint32_t)bank << 16) | addr);
    return cpu_read8(cpu, bank, addr);
}

uint16 cpu_read16_paced(CpuState *cpu, uint8 bank, uint16 addr) {
    cpu->master_cycles += cpu_region_speed(((uint32_t)bank << 16) | addr) +
        cpu_region_speed(((uint32_t)bank << 16) | (uint16_t)(addr + 1));
    return cpu_read16(cpu, bank, addr);
}

void cpu_write8_paced(CpuState *cpu, uint8 bank, uint16 addr, uint8 value) {
    cpu->master_cycles += cpu_region_speed(((uint32_t)bank << 16) | addr);
    cpu_write8(cpu, bank, addr, value);
}

void cpu_write16_paced(CpuState *cpu, uint8 bank, uint16 addr, uint16 value) {
    cpu->master_cycles += cpu_region_speed(((uint32_t)bank << 16) | addr) +
        cpu_region_speed(((uint32_t)bank << 16) | (uint16_t)(addr + 1));
    cpu_write16(cpu, bank, addr, value);
}

RecompReturn cpu_dispatch_call_pc_pushed(CpuState *cpu, uint32 pc24,
                                         uint32 source_pc24, uint8 frame_size,
                                         uint32 *return_pc24) {
    (void)source_pc24;
    if (return_pc24) *return_pc24 = 0;
    return run_nested_execution(cpu, pc24, frame_size, 0);
}

RecompReturn interp_tier_run_call_frame(CpuState *cpu, uint32 target_pc24,
                                        uint32 source_pc24, uint8 frame_size,
                                        uint32 *return_pc24) {
    (void)source_pc24;
    if (return_pc24) *return_pc24 = 0;
    return run_nested_execution(cpu, target_pc24, frame_size, 1);
}

void KdcObserveSprites(const CpuState *cpu, uint32_t pc) {
    (void)cpu;
    if (g_observer_outcome && g_observer_outcome->observed_count < 64) {
        uint32_t canonical = 0x800000u | (pc & 0xffffu);
        g_observer_outcome->observed[g_observer_outcome->observed_count++] = canonical;
    }
}

typedef RecompReturn (*ReplacementFn)(CpuState *);
typedef struct Replacement {
    uint16_t pc;
    ReplacementFn fn;
    unsigned frame_size;
} Replacement;

static const Replacement g_replacements[] = {
    { 0x8823, KdcSpriteQueueReset, 3 },
    { 0x8841, KdcSpriteQueueClearRtl, 3 },
    { 0x8ae1, KdcSpriteQueueClearNear, 2 },
    { 0x8b02, KdcSpriteQueueEnqueueStaged, 3 },
    { 0x8b09, KdcSpriteQueueEnqueue, 3 },
    { 0x8c08, KdcSpriteQueueConsume, 2 },
    { 0x8d89, KdcSpriteLayoutExpandQueued, 2 },
    { 0x8a1a, KdcSpriteLayoutExpandDirectOuter, 3 },
    { 0x8a1e, KdcSpriteLayoutExpandDirect, 2 },
};

static const Replacement *find_replacement(uint32_t pc24) {
    uint8_t bank = (uint8_t)(pc24 >> 16);
    uint16_t pc = (uint16_t)pc24;
    if (!(bank == 0x00 || bank == 0x80)) return NULL;
    for (unsigned i = 0; i < sizeof(g_replacements) / sizeof(g_replacements[0]); ++i)
        if (g_replacements[i].pc == pc) return &g_replacements[i];
    return NULL;
}

static int is_observer_hook(uint32_t pc24) {
    uint8_t bank = (uint8_t)(pc24 >> 16);
    uint16_t pc = (uint16_t)pc24;
    if (!(bank == 0x00 || bank == 0x80)) return 0;
    switch (pc) {
        case 0x8823: case 0x8841: case 0x8ae1: case 0x8b09:
        case 0x8c12: case 0x8a3d:
            return 1;
        default:
            return 0;
    }
}

static void observe(Outcome *out, uint32_t pc24) {
    if (out->observed_count < 64)
        out->observed[out->observed_count++] = 0x800000u | (pc24 & 0xffffu);
}

static void interp_to_cpu(const Interp816 *ip, const Machine *m, CpuState *cpu) {
    memset(cpu, 0, sizeof(*cpu));
    cpu->A = ip->a;
    cpu->X = ip->x;
    cpu->Y = ip->y;
    cpu->S = ip->sp;
    cpu->D = ip->dp;
    cpu->DB = ip->db;
    cpu->PB = ip->k;
    cpu->P = interp816_getFlags((Interp816 *)ip);
    cpu->emulation = ip->e ? 1 : 0;
    cpu->ram = (uint8 *)m->wram;
    cpu_p_to_mirrors(cpu);
}

static void cpu_to_interp(const CpuState *cpu, Interp816 *ip) {
    ip->a = cpu->A;
    ip->x = cpu->X;
    ip->y = cpu->Y;
    ip->sp = cpu->S;
    ip->dp = cpu->D;
    ip->db = cpu->DB;
    ip->e = cpu->emulation ? true : false;
    interp816_setFlags(ip, cpu->P);
}

typedef struct ReturnFrame {
    uint16_t pc;
    uint8_t bank;
} ReturnFrame;

static ReturnFrame capture_return_frame(const Machine *m, const Interp816 *ip,
                                        unsigned frame_size) {
    uint16_t lo = machine_read((Machine *)m, (uint16_t)(ip->sp + 1));
    uint16_t hi = machine_read((Machine *)m, (uint16_t)(ip->sp + 2));
    ReturnFrame frame;
    frame.pc = (uint16_t)(((hi << 8) | lo) + 1);
    frame.bank = ip->k;
    if (frame_size == 3)
        frame.bank = machine_read((Machine *)m, (uint16_t)(ip->sp + 3));
    return frame;
}

static RecompReturn run_nested_execution(CpuState *cpu, uint32_t target_pc24,
                                         uint8_t frame_size, int suppress_first_target) {
    Machine *machine = g_bus_machine;
    if ((target_pc24 & 0xffffu) == 0x8d89u)
        ++g_nested_expansion_originals;
    Outcome *outcome = g_observer_outcome;
    if (!machine || !outcome) {
        fprintf(stderr, "nested execution without an active machine\n");
        exit(2);
    }

    Interp816 *ip = interp816_init(machine, interp_bus_read, interp_bus_write);
    cpu_to_interp(cpu, ip);
    ip->k = (uint8_t)(target_pc24 >> 16);
    ip->pc = (uint16_t)target_pc24;
    const uint16_t entry_s = cpu->S;
    const ReturnFrame frame = capture_return_frame(machine, ip, frame_size);
    uint64_t cycles = 0;
    uint64_t master_cycles = 0;
    unsigned steps = 0;
    int failed = 0;

    for (;;) {
        if (ip->sp == (uint16_t)(entry_s + frame_size) &&
            ip->pc == frame.pc && ip->k == frame.bank)
            break;
        if (++steps >= 20000) {
            fprintf(stderr, "nested step cap at %02X:%04X target $%06X\n",
                    ip->k, ip->pc, target_pc24);
            failed = 1;
            break;
        }

        uint32_t pc24 = ((uint32_t)ip->k << 16) | ip->pc;
        int suppress = suppress_first_target && pc24 == target_pc24;
        const Replacement *replacement = suppress ? NULL : find_replacement(pc24);
        if (g_use_replacement && replacement) {
            ReturnFrame replacement_frame = capture_return_frame(
                machine, ip, replacement->frame_size);
            CpuState child;
            interp_to_cpu(ip, machine, &child);
            RecompReturn r = replacement->fn(&child);
            if (r != RECOMP_RETURN_NORMAL) {
                fprintf(stderr, "nested replacement at $%06X returned %d\n",
                        pc24, (int)r);
                failed = 1;
                interp816_free(ip);
                outcome->failed = 1;
                return r;
            }
            cycles += child.cycles;
            master_cycles += child.master_cycles;
            cpu_to_interp(&child, ip);
            ip->pc = replacement_frame.pc;
            ip->k = replacement_frame.bank;
        } else {
            if (!g_use_replacement && is_observer_hook(pc24)) observe(outcome, pc24);
            reset_bus_accesses();
            unsigned opcode_cycles = (unsigned)interp816_runOpcode(ip);
            if (getenv("KDC_ORACLE_TRACE"))
                fprintf(stderr, "[op] %02X:%04X cyc=%u bus=%llu\n",
                        (uint8_t)(pc24 >> 16), (uint16_t)pc24, opcode_cycles,
                        (unsigned long long)s_bus_cycles);
            cycles += opcode_cycles;
            master_cycles += finish_interp_master(opcode_cycles);
        }
        suppress_first_target = 0;
    }

    cpu->A = ip->a;
    cpu->X = ip->x;
    cpu->Y = ip->y;
    cpu->S = ip->sp;
    cpu->D = ip->dp;
    cpu->DB = ip->db;
    cpu->PB = ip->k;
    cpu->P = interp816_getFlags(ip);
    cpu->emulation = ip->e ? 1 : 0;
    cpu_p_to_mirrors(cpu);
    cpu->cycles += cycles;
    cpu->master_cycles += master_cycles;
    interp816_free(ip);
    if (failed) outcome->failed = 1;
    return RECOMP_RETURN_NORMAL;
}

static Outcome run_image(const Image *image, int use_replacement) {
    Outcome out;
    memset(&out, 0, sizeof(out));
    out.machine = image->machine;
    g_bus_machine = &out.machine;
    g_observer_outcome = &out;
    g_use_replacement = use_replacement;

    Interp816 *ip = interp816_init(&out.machine, interp_bus_read, interp_bus_write);
    ip->a = image->regs.a;
    ip->x = image->regs.x;
    ip->y = image->regs.y;
    ip->sp = image->regs.sp;
    ip->dp = image->regs.dp;
    ip->k = image->regs.pb;
    ip->db = image->regs.db;
    ip->pc = START;
    ip->e = image->regs.emulation;
    interp816_setFlags(ip, image->regs.p);

    uint64_t cycles = 0;
    uint64_t master_cycles = 0;
    unsigned steps = 0;
    while (steps++ < 20000) {
        uint32_t pc24 = ((uint32_t)ip->k << 16) | ip->pc;
        if (ip->pc == image->wait_pc && ip->k == image->regs.pb) break;

        if (use_replacement) {
            const Replacement *replacement = find_replacement(pc24);
            if (replacement) {
                ReturnFrame frame = capture_return_frame(&out.machine, ip,
                                                         replacement->frame_size);
                CpuState cpu;
                interp_to_cpu(ip, &out.machine, &cpu);
                g_bus_machine = &out.machine;
                RecompReturn r = replacement->fn(&cpu);
                if (r != RECOMP_RETURN_NORMAL) {
                    fprintf(stderr, "replacement at $%06X returned %d\n", pc24, (int)r);
                    out.failed = 1;
                    break;
                }
                if (getenv("KDC_ORACLE_TRACE"))
                    fprintf(stderr, "[replacement] %04X cycles=%llu master=%llu\n",
                            (uint16_t)pc24, (unsigned long long)cpu.cycles,
                            (unsigned long long)cpu.master_cycles);
                cycles += cpu.cycles;
                master_cycles += cpu.master_cycles;
                cpu_to_interp(&cpu, ip);
                ip->pc = frame.pc;
                ip->k = frame.bank;
                continue;
            }
        }
        if (!g_use_replacement && is_observer_hook(pc24)) observe(&out, pc24);
        reset_bus_accesses();
        unsigned opcode_cycles = (unsigned)interp816_runOpcode(ip);
        if (getenv("KDC_ORACLE_TRACE"))
            fprintf(stderr, "[op] %02X:%04X cyc=%u bus=%llu\n",
                    (uint8_t)(pc24 >> 16), (uint16_t)pc24, opcode_cycles,
                    (unsigned long long)s_bus_cycles);
        cycles += opcode_cycles;
        master_cycles += finish_interp_master(opcode_cycles);
    }
    if (steps >= 20000) {
        fprintf(stderr, "step cap reached at %02X:%04X\n", ip->k, ip->pc);
        out.failed = 1;
    }

    out.regs.a = ip->a;
    out.regs.x = ip->x;
    out.regs.y = ip->y;
    out.regs.sp = ip->sp;
    out.regs.dp = ip->dp;
    out.regs.db = ip->db;
    out.regs.pb = ip->k;
    out.regs.p = interp816_getFlags(ip);
    out.regs.emulation = ip->e;
    out.pc = ip->pc;
    out.pb = ip->k;
    out.cycles = cycles;
    out.master_cycles = master_cycles;
    interp816_free(ip);
    g_observer_outcome = NULL;
    g_bus_machine = NULL;
    g_use_replacement = 0;
    return out;
}

static void write_word(Machine *m, uint32_t offset, uint16_t value) {
    m->wram[offset] = (uint8_t)value;
    m->wram[offset + 1] = (uint8_t)(value >> 8);
}

static void put_code(Image *image, const uint8_t *code, unsigned len) {
    memcpy(&image->machine.wram[START], code, len);
    image->machine.wram[START + len] = 0x80;
    image->machine.wram[START + len + 1] = 0xfe;
    image->wait_pc = (uint16_t)(START + len);
}

static Image base_image(void) {
    Image image;
    memset(&image, 0, sizeof(image));
    image.regs.sp = 0x1fff;
    image.regs.pb = 0x80;
    image.regs.db = 0x7e;
    image.regs.p = 0x04; /* native, 16-bit A/X, IRQ disable set */
    image.regs.emulation = false;
    return image;
}

static int compare_image(const char *name, const Image *image) {
    if (getenv("KDC_ORACLE_TRACE")) fprintf(stderr, "[case] %s\n", name);
    Outcome original = run_image(image, 0);
    Outcome replacement = run_image(image, 1);
    int failures = 0;
    if (original.failed || replacement.failed) {
        printf("FAIL %-30s runner failure original=%d replacement=%d\n",
               name, original.failed, replacement.failed);
        return 1;
    }

#define CHECK_FIELD(field, label) do { \
    if (original.regs.field != replacement.regs.field) { \
        printf("FAIL %-30s " label " original=%x replacement=%x\n", \
               name, (unsigned)original.regs.field, (unsigned)replacement.regs.field); \
        failures++; \
    } \
} while (0)
    CHECK_FIELD(a, "A");
    CHECK_FIELD(x, "X");
    CHECK_FIELD(y, "Y");
    CHECK_FIELD(sp, "S");
    CHECK_FIELD(dp, "D");
    CHECK_FIELD(db, "DB");
    CHECK_FIELD(pb, "PB");
    CHECK_FIELD(p, "P");
#undef CHECK_FIELD

    if (original.regs.emulation != replacement.regs.emulation) {
        printf("FAIL %-30s emulation mismatch\n", name);
        failures++;
    }
    if (memcmp(original.machine.wram, replacement.machine.wram, WRAM_SIZE) != 0) {
        unsigned first = 0;
        while (first < WRAM_SIZE &&
               original.machine.wram[first] == replacement.machine.wram[first])
            ++first;
        printf("FAIL %-30s WRAM first diff $%04X original=%02X replacement=%02X\n",
               name, first, original.machine.wram[first], replacement.machine.wram[first]);
        printf("    OAM original    ");
        for (unsigned oi = 0x600; oi < 0x612; ++oi) printf("%02X", original.machine.wram[oi]);
        printf("\n    OAM replacement ");
        for (unsigned ri = 0x600; ri < 0x612; ++ri) printf("%02X", replacement.machine.wram[ri]);
        printf("\n    counts orig/repl");
        for (unsigned bucket = 0; bucket < 10; ++bucket) {
            unsigned at = 0x2884 + bucket * 0x182 + 0x180;
            printf(" %u:%02x%02x/%02x%02x", bucket,
                   original.machine.wram[at + 1], original.machine.wram[at],
                   replacement.machine.wram[at + 1], replacement.machine.wram[at]);
        }
        printf("\n");
        failures++;
    }
    if (original.cycles != replacement.cycles) {
        printf("FAIL %-30s cycles original=%llu replacement=%llu\n",
               name, (unsigned long long)original.cycles,
               (unsigned long long)replacement.cycles);
        failures++;
    }
    if (original.master_cycles != replacement.master_cycles) {
        printf("FAIL %-30s master original=%llu replacement=%llu\n",
               name, (unsigned long long)original.master_cycles,
               (unsigned long long)replacement.master_cycles);
        failures++;
    }
    if (original.observed_count != replacement.observed_count ||
        memcmp(original.observed, replacement.observed,
               original.observed_count * sizeof(original.observed[0])) != 0) {
        printf("FAIL %-30s observers original=%u replacement=%u\n",
               name, original.observed_count, replacement.observed_count);
        failures++;
    }
    if (!failures)
        printf("PASS %-30s cycles=%llu master=%llu observers=%u\n", name,
               (unsigned long long)original.cycles,
               (unsigned long long)original.master_cycles, original.observed_count);
    return failures ? 1 : 0;
}

static Image enqueue_staging_image(void) {
    static const uint8_t code[] = {
        0xa9, 0xb8, 0x89,       /* LDA #$89b8 */
        0x85, 0xc0,             /* STA $c0 */
        0xa9, 0x31, 0x01,       /* LDA #$0131 */
        0x85, 0xc2,             /* STA $c2 */
        0xa2, 0x45, 0x00,       /* LDX #$0045 */
        0xa0, 0x37, 0x00,       /* LDY #$0037 */
        0xa9, 0x03, 0x00,       /* LDA #$0003 */
        0x8d, 0x80, 0x28,       /* STA $2880 */
        0x22, 0x02, 0x8b, 0x80  /* JSL $808b02 */
    };
    Image image = base_image();
    write_word(&image.machine, 0x2884 + 3 * 0x182 + 0x180, 2);
    put_code(&image, code, sizeof(code));
    return image;
}

static Image enqueue_mirror_last_slot_image(void) {
    static const uint8_t code[] = {
        0xa9, 0x34, 0x12,       /* LDA #$1234 */
        0x85, 0xc0,             /* STA $c0 */
        0xa9, 0x45, 0x03,       /* LDA #$0345 */
        0x85, 0xc2,             /* STA $c2 */
        0xa0, 0x67, 0x00,       /* LDY #$0067 */
        0xa9, 0x09, 0x00,       /* LDA #$0009 */
        0x22, 0x09, 0x8b, 0x00  /* JSL $008b09 */
    };
    Image image = base_image();
    image.regs.dp = 0x0100;
    write_word(&image.machine, 0x2884 + 9 * 0x182 + 0x180, 0x7e);
    put_code(&image, code, sizeof(code));
    return image;
}

static Image enqueue_plane_overlap_image(void) {
    static const uint8_t code[] = {
        0xa9, 0xaa, 0x55,       /* LDA #$55aa */
        0x85, 0xc0,             /* STA $c0 */
        0xa9, 0x34, 0x12,       /* LDA #$1234 */
        0x85, 0xc2,             /* STA $c2 */
        0xa0, 0xbc, 0x00,       /* LDY #$00bc */
        0xa9, 0x00, 0x00,       /* LDA #$0000 */
        0x22, 0x09, 0x8b, 0x80  /* JSL $808b09 */
    };
    Image image = base_image();
    write_word(&image.machine, 0x2884 + 0x180, 0x80);
    put_code(&image, code, sizeof(code));
    return image;
}

static Image clear_rtl_image(void) {
    static const uint8_t code[] = {
        0x22, 0x41, 0x88, 0x80  /* JSL $808841 */
    };
    Image image = base_image();
    for (unsigned bucket = 0; bucket < 10; ++bucket)
        write_word(&image.machine, 0x2884 + bucket * 0x182 + 0x180,
                   (uint16_t)(0x20 + bucket));
    image.machine.wram[0x2884] = 0xaa;
    put_code(&image, code, sizeof(code));
    return image;
}

static Image clear_near_image(void) {
    static const uint8_t code[] = {
        0x20, 0xe1, 0x8a        /* JSR $8ae1 */
    };
    Image image = base_image();
    for (unsigned bucket = 0; bucket < 10; ++bucket)
        write_word(&image.machine, 0x2884 + bucket * 0x182 + 0x180,
                   (uint16_t)(0x40 + bucket));
    put_code(&image, code, sizeof(code));
    return image;
}

static Image reset_image(void) {
    static const uint8_t code[] = {
        0x22, 0x23, 0x88, 0x80  /* JSL $808823 */
    };
    Image image = base_image();
    for (unsigned offset = 0x2c; offset < 0x36; ++offset)
        image.machine.wram[offset] = 0xaa;
    for (unsigned bucket = 0; bucket < 10; ++bucket)
        write_word(&image.machine, 0x2884 + bucket * 0x182 + 0x180, 0xffff);
    put_code(&image, code, sizeof(code));
    return image;
}

static void set_bytes(Machine *m, uint32_t offset, const char *hex) {
    while (*hex) {
        while (*hex == ' ') ++hex;
        if (!*hex) break;
        unsigned value;
        sscanf(hex, "%2x", &value);
        m->wram[offset++] = (uint8_t)value;
        hex += 2;
    }
}

static Image queued_repeat_image(void) {
    static const uint8_t code[] = {
        0x20, 0x08, 0x8c,       /* JSR $8c08 */
        0x20, 0x08, 0x8c        /* JSR $8c08 */
    };
    Image image = base_image();
    image.regs.db = 0x7f;
    image.regs.a = 0x1200;
    image.regs.x = 30;
    image.regs.y = 7;
    image.regs.dp = 0x1e00;
    write_word(&image.machine, 0x2c, 0x600);
    write_word(&image.machine, 0x2e, 0x800);
    write_word(&image.machine, 0x30, 0x8000);
    write_word(&image.machine, 0x32, 0x800);
    write_word(&image.machine, 0x2882, 0xffff);
    write_word(&image.machine, 0x2884, 0x1200);
    write_word(&image.machine, 0x2904, 30);
    write_word(&image.machine, 0x2984, 7);
    write_word(&image.machine, 0x2a04, 2);
    write_word(&image.machine, 0x2500, 2);
    write_word(&image.machine, 0x12882, 0xffff);
    write_word(&image.machine, 0x1009e, 0x7f);
    set_bytes(&image.machine, 0x1200, "7e 00 25 7e 34 12 05 81");
    put_code(&image, code, sizeof(code));
    return image;
}

static Image queued_order_image(void) {
    static const uint8_t code[] = {
        0x22, 0x02, 0x8b, 0x80,                         /* JSL $808b02 */
        0xa9, 0x01, 0x00, 0x8f, 0x80, 0x28, 0x7e,       /* select bucket 1 */
        0xa9, 0x00, 0x14, 0xa2, 0x14, 0x00, 0xa0, 0x1e, 0x00,
        0x22, 0x02, 0x8b, 0x80,
        0xa9, 0x00, 0x15, 0xa2, 0x14, 0x00, 0xa0, 0x1e, 0x00,
        0x22, 0x02, 0x8b, 0x80,
        0xa9, 0x02, 0x00, 0x8f, 0x00, 0x25, 0x7e,       /* priority := 2 */
        0x20, 0x08, 0x8c                                /* JSR $8c08 */
    };
    Image image = base_image();
    image.regs.a = 0x1200;
    image.regs.x = 30;
    image.regs.y = 7;
    image.regs.dp = 0x1e00;
    write_word(&image.machine, 0x2c, 0x600);
    write_word(&image.machine, 0x2e, 0x800);
    write_word(&image.machine, 0x30, 0x8000);
    write_word(&image.machine, 0x32, 0x800);
    write_word(&image.machine, 0x2500, 0);
    write_word(&image.machine, 0x2880, 6);
    write_word(&image.machine, 0x2882, 0xffff);
    set_bytes(&image.machine, 0x1200, "7e 00 25 80 00 13");
    set_bytes(&image.machine, 0x1300, "fe 34 92 fb 81");
    set_bytes(&image.machine, 0x1400, "7f 34 56 01 80");
    set_bytes(&image.machine, 0x1500, "03 56 78 ff 81");
    put_code(&image, code, sizeof(code));
    return image;
}

static Image direct_case_image(unsigned kind) {
    static const uint8_t direct_code[] = {
        0x22, 0x1a, 0x8a, 0x80  /* JSL $808a1a */
    };
    static const uint8_t update_code[] = {
        0xa9, 0x01, 0x00, 0x8f, 0x00, 0x01, 0x7e,
        0xa9, 0x00, 0x10,
        0x22, 0x1a, 0x8a, 0x80
    };
    Image image = base_image();
    image.regs.db = 0x7e;
    image.regs.a = kind == 2 ? 0xffff : 0x1000;
    image.regs.x = kind == 4 ? 256 : 12;
    image.regs.y = 20;
    image.regs.dp = 0x1e00;
    write_word(&image.machine, 0x2c, 0x600);
    write_word(&image.machine, 0x2e, 0x800);
    write_word(&image.machine, 0x30, 0x8000);
    write_word(&image.machine, 0x32, kind == 3 ? 0x600 : 0x800);
    write_word(&image.machine, 0x2882, 0xffff);
    image.machine.wram[0x41] = 0x7f;
    write_word(&image.machine, 0x10100, 1);
    set_bytes(&image.machine, 0x11000, "7f 00 01 00 11 10 11");
    set_bytes(&image.machine, 0x11100, "08 de bc 05 81");
    set_bytes(&image.machine, 0x11110, "02 aa aa 01 80");
    if (kind == 2) {
        image.machine.wram[0x1ffff] = 0x80;
        write_word(&image.machine, 0x0000, 0x1100);
        write_word(&image.machine, 0x10000, 0x1110);
    }
    if (kind == 1) put_code(&image, update_code, sizeof(update_code));
    else put_code(&image, direct_code, sizeof(direct_code));
    return image;
}

static Image queued_mutable_image(void) {
    static const uint8_t code[] = {
        0x22, 0x02, 0x8b, 0x80,
        0xa9, 0x01, 0x00, 0x8f, 0x01, 0x12, 0x7e,
        0x20, 0x08, 0x8c
    };
    Image image = base_image();
    image.regs.db = 0x7e;
    image.regs.a = 0x1200;
    image.regs.x = 30;
    image.regs.y = 7;
    image.regs.dp = 0x1e00;
    write_word(&image.machine, 0x2c, 0x600);
    write_word(&image.machine, 0x2e, 0x800);
    write_word(&image.machine, 0x30, 0x8000);
    write_word(&image.machine, 0x32, 0x800);
    write_word(&image.machine, 0x2882, 0xffff);
    set_bytes(&image.machine, 0x1200, "08 de bc 05 81");
    put_code(&image, code, sizeof(code));
    return image;
}

static Image queued_clear_image(int use_rtl) {
    static const uint8_t rtl_code[] = {
        0x20, 0x08, 0x8c,
        0x22, 0x41, 0x88, 0x80,
        0x20, 0x08, 0x8c
    };
    static const uint8_t rts_code[] = {
        0x20, 0x08, 0x8c,
        0x20, 0xe1, 0x8a,
        0x20, 0x08, 0x8c
    };
    Image image = base_image();
    image.regs.db = 0x7f;
    image.regs.a = 0x1200;
    image.regs.x = 30;
    image.regs.y = 7;
    image.regs.dp = 0x1e00;
    write_word(&image.machine, 0x2c, 0x600);
    write_word(&image.machine, 0x2e, 0x800);
    write_word(&image.machine, 0x30, 0x8000);
    write_word(&image.machine, 0x32, 0x800);
    write_word(&image.machine, 0x2882, 0xffff);
    write_word(&image.machine, 0x2884, 0x1200);
    write_word(&image.machine, 0x2904, 30);
    write_word(&image.machine, 0x2984, 7);
    write_word(&image.machine, 0x2a04, 2);
    write_word(&image.machine, 0x2500, 2);
    write_word(&image.machine, 0x12882, 0xffff);
    write_word(&image.machine, 0x1009e, 0x7f);
    set_bytes(&image.machine, 0x1200, "7e 00 25 7e 34 12 05 81");
    if (use_rtl) put_code(&image, rtl_code, sizeof(rtl_code));
    else put_code(&image, rts_code, sizeof(rts_code));
    return image;
}

static Image direct_edge_image(unsigned kind) {
    static const uint8_t code[] = {
        0x22, 0x1a, 0x8a, 0x80
    };
    Image image = base_image();
    image.regs.db = 0x7e;
    image.regs.a = kind == 4 ? 0x1400 : 0x1300;
    image.regs.x = kind == 2 ? 0x100 : 0x30;
    image.regs.y = kind == 1 ? 0x40 : 0x30;
    image.regs.dp = 0x1e00;
    write_word(&image.machine, 0x2c, 0x600);
    write_word(&image.machine, 0x2e, 0x800);
    write_word(&image.machine, 0x30, 0x8000);
    write_word(&image.machine, 0x32, kind == 3 ? 0x604 : 0x800);
    write_word(&image.machine, 0x2882, 0xffff);
    image.machine.wram[0x41] = 0x7e;
    switch (kind) {
        case 0:
            set_bytes(&image.machine, 0x1300,
                      "00 22 11 00 00 01 44 33 f8 01 ec 66 55 10 00 05 88 77 fb 81");
            break;
        case 1:
            set_bytes(&image.machine, 0x1300,
                      "a0 22 11 00 00 00 44 33 01 81");
            break;
        case 2:
            set_bytes(&image.machine, 0x1300,
                      "00 22 11 70 00 00 44 33 01 81");
            break;
        case 3:
            set_bytes(&image.machine, 0x1300,
                      "00 22 11 00 00 01 44 33 01 81");
            break;
        default:
            set_bytes(&image.machine, 0x1400, "80 00 15");
            set_bytes(&image.machine, 0x1500, "00 22 11 00 81");
            break;
    }
    put_code(&image, code, sizeof(code));
    return image;
}

static Image enqueue_width_fallback_image(void) {
    Image image;
    memset(&image, 0, sizeof(image));
    image.regs.a = 4;
    image.regs.x = 0x1000;
    image.regs.y = 0x2000;
    image.regs.sp = 0x1ff;
    image.regs.db = 0x80;
    image.regs.pb = 0x80;
    static const uint8_t code[] = {
        0xe2, 0x30,
        0x22, 0x02, 0x8b, 0x80,
    };
    put_code(&image, code, sizeof(code));
    return image;
}


typedef struct SnapshotRun {
    Machine machine;
    CpuState cpu;
    int failed;
} SnapshotRun;

static int read_snapshot_record(FILE *fp, Machine *machine, CpuState *cpu) {
    cpu->ram = machine->wram;
#define READ_FIELD(field) \
    if (fread(&cpu->field, sizeof(cpu->field), 1, fp) != 1) return 0
    READ_FIELD(A);
    READ_FIELD(X);
    READ_FIELD(Y);
    READ_FIELD(S);
    READ_FIELD(D);
    READ_FIELD(DB);
    READ_FIELD(PB);
    READ_FIELD(P);
    READ_FIELD(m_flag);
    READ_FIELD(x_flag);
    READ_FIELD(emulation);
    READ_FIELD(_flag_N);
    READ_FIELD(_flag_V);
    READ_FIELD(_flag_Z);
    READ_FIELD(_flag_C);
    READ_FIELD(_flag_I);
    READ_FIELD(_flag_D);
    READ_FIELD(open_bus);
#undef READ_FIELD
    return fread(machine->wram, 1, WRAM_SIZE, fp) == WRAM_SIZE;
}

static SnapshotRun run_snapshot_expansion(const Machine *machine,
                                          const CpuState *cpu,
                                          int use_replacement) {
    SnapshotRun run;
    memset(&run, 0, sizeof(run));
    run.machine = *machine;
    run.cpu = *cpu;
    run.cpu.ram = run.machine.wram;
    run.cpu.cycles = 0;
    run.cpu.master_cycles = 0;
    Outcome observer;
    memset(&observer, 0, sizeof(observer));
    g_bus_machine = &run.machine;
    g_observer_outcome = &observer;
    g_use_replacement = use_replacement;
    if (use_replacement) {
        if (KdcSpriteLayoutExpandQueued(&run.cpu) != RECOMP_RETURN_NORMAL)
            run.failed = 1;
    } else {
        uint32_t target = ((uint32_t)run.cpu.PB << 16) | 0x8d89;
        if (run_nested_execution(&run.cpu, target, 2, 1) != RECOMP_RETURN_NORMAL)
            run.failed = 1;
    }
    if (observer.failed) run.failed = 1;
    g_bus_machine = NULL;
    g_observer_outcome = NULL;
    g_use_replacement = 0;
    return run;
}

static int compare_snapshot_record(unsigned index, const Machine *machine,
                                   const CpuState *cpu) {
    SnapshotRun original = run_snapshot_expansion(machine, cpu, 0);
    SnapshotRun replacement = run_snapshot_expansion(machine, cpu, 1);
    int failures = 0;
    if (original.failed || replacement.failed) {
        printf("SNAPSHOT %u FAIL runner original=%d replacement=%d\n",
               index, original.failed, replacement.failed);
        return 1;
    }
#define CHECK_CPU(field, label) do { \
    if (original.cpu.field != replacement.cpu.field) { \
        printf("SNAPSHOT %u FAIL " label " original=%llx replacement=%llx\n", \
               index, (unsigned long long)original.cpu.field, \
               (unsigned long long)replacement.cpu.field); \
        failures++; \
    } \
} while (0)
    CHECK_CPU(A, "A");
    CHECK_CPU(X, "X");
    CHECK_CPU(Y, "Y");
    CHECK_CPU(S, "S");
    CHECK_CPU(D, "D");
    CHECK_CPU(DB, "DB");
    CHECK_CPU(PB, "PB");
    CHECK_CPU(P, "P");
    CHECK_CPU(cycles, "cycles");
    CHECK_CPU(master_cycles, "master");
#undef CHECK_CPU
    if (memcmp(original.machine.wram, replacement.machine.wram, WRAM_SIZE) != 0) {
        unsigned first = 0;
        while (first < WRAM_SIZE &&
               original.machine.wram[first] == replacement.machine.wram[first])
            ++first;
        printf("SNAPSHOT %u FAIL WRAM first diff $%04X original=%02X replacement=%02X\n",
               index, first, original.machine.wram[first], replacement.machine.wram[first]);
        failures++;
    }
    if (!failures)
        printf("SNAPSHOT %u PASS cycles=%llu master=%llu\n", index,
               (unsigned long long)original.cpu.cycles,
               (unsigned long long)original.cpu.master_cycles);
    return failures ? 1 : 0;
}

static int run_snapshot_file(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        perror(path);
        return 2;
    }
    unsigned index = 0;
    int failures = 0;
    for (;;) {
        Machine machine;
        CpuState cpu;
        memset(&machine, 0, sizeof(machine));
        memset(&cpu, 0, sizeof(cpu));
        if (!read_snapshot_record(fp, &machine, &cpu)) break;
        failures += compare_snapshot_record(index++, &machine, &cpu);
    }
    fclose(fp);
    printf("SNAPSHOT RESULT: %u records, %d failures\n", index, failures);
    return failures ? 1 : 0;
}

static int compare_image_fastrom(const char *name, const Image *image) {
    g_memsel = 1;
    int failures = compare_image(name, image);
    g_memsel = 0;
    return failures;
}

static void expansion_entry_fixture(Machine *machine, CpuState *cpu) {
    memset(machine, 0, sizeof(*machine));
    memset(cpu, 0, sizeof(*cpu));
    write_word(machine, 0x2c, 0x600);
    write_word(machine, 0x2e, 0x800);
    write_word(machine, 0x30, 0x8000);
    write_word(machine, 0x32, 0x800);
    write_word(machine, 0x36, 30);
    write_word(machine, 0x38, 7);
    set_bytes(machine, 0x1200, "08 de bc 05 81");
    machine->wram[0x1fec] = 0x37;
    machine->wram[0x1fed] = 0x8c;
    cpu->Y = 0x1200;
    cpu->S = 0x1feb;
    cpu->DB = 0x89;
    cpu->PB = 0x80;
    cpu->P = 0x04;
    cpu->ram = machine->wram;
    cpu_p_to_mirrors(cpu);
}

static void beam_hdma_distance(uint32_t distance) {
    memset(&g_test_snes, 0, sizeof(g_test_snes));
    g_test_snes.vPos = 100;
    if (distance <= 1106)
        g_test_snes.hPos = (uint16_t)(1106 - distance);
    else
        g_test_snes.hPos = (uint16_t)(2470 - distance);
    g_test_snes.beamMasterLast = 0;
    g_snes = &g_test_snes;
}

static int beam_guard_crossing_case(void) {
    Machine machine;
    CpuState cpu;
    expansion_entry_fixture(&machine, &cpu);
    Outcome observer;
    memset(&observer, 0, sizeof(observer));
    g_bus_machine = &machine;
    g_observer_outcome = &observer;
    g_nested_expansion_originals = 0;
    g_hdma_services = 0;
    g_test_last_hdma = UINT64_MAX;
    beam_hdma_distance(6);
    RecompReturn r = KdcSpriteLayoutExpandQueued(&cpu);
    g_snes = NULL;
    g_bus_machine = NULL;
    g_observer_outcome = NULL;
    if (r != RECOMP_RETURN_NORMAL || g_nested_expansion_originals != 0 ||
        g_hdma_services != 1) {
        printf("FAIL %-30s raster-boundary services=%u fallback=%u result=%d\n",
               "queued-expansion-raster-guard", g_hdma_services,
               g_nested_expansion_originals, (int)r);
        return 1;
    }
    printf("PASS %-30s services=%u\n", "queued-expansion-raster-guard",
           g_hdma_services);
    return 0;
}

static int beam_guard_clear_case(void) {
    Machine measure_machine;
    CpuState measure_cpu;
    expansion_entry_fixture(&measure_machine, &measure_cpu);
    g_bus_machine = &measure_machine;
    if (KdcSpriteLayoutExpandQueued(&measure_cpu) != RECOMP_RETURN_NORMAL) {
        g_bus_machine = NULL;
        printf("FAIL %-30s measurement run failed\n", "queued-expansion-raster-clear");
        return 1;
    }
    uint64_t elapsed = measure_cpu.master_cycles;
    g_bus_machine = NULL;
    if (elapsed >= 2400) {
        printf("FAIL %-30s fixture too long elapsed=%llu\n",
               "queued-expansion-raster-clear", (unsigned long long)elapsed);
        return 1;
    }

    Machine machine;
    CpuState cpu;
    expansion_entry_fixture(&machine, &cpu);
    Outcome observer;
    memset(&observer, 0, sizeof(observer));
    g_bus_machine = &machine;
    g_observer_outcome = &observer;
    g_nested_expansion_originals = 0;
    g_hdma_services = 0;
    g_test_last_hdma = UINT64_MAX;
    beam_hdma_distance((uint32_t)elapsed + 1);
    RecompReturn r = KdcSpriteLayoutExpandQueued(&cpu);
    g_snes = NULL;
    g_bus_machine = NULL;
    g_observer_outcome = NULL;
    if (r != RECOMP_RETURN_NORMAL || g_nested_expansion_originals != 0 ||
        g_hdma_services != 0) {
        printf("FAIL %-30s clear-run services=%u fallback=%u result=%d elapsed=%llu\n",
               "queued-expansion-raster-clear", g_hdma_services,
               g_nested_expansion_originals,
               (int)r, (unsigned long long)elapsed);
        return 1;
    }
    printf("PASS %-30s services=%u elapsed=%llu\n",
           "queued-expansion-raster-clear", g_hdma_services,
           (unsigned long long)elapsed);
    return 0;
}

static int beam_guard_deadline_yield_case(void) {
    Machine machine;
    CpuState cpu;
    expansion_entry_fixture(&machine, &cpu);
    Outcome observer;
    memset(&observer, 0, sizeof(observer));
    g_bus_machine = &machine;
    g_observer_outcome = &observer;
    g_nested_expansion_originals = 0;
    g_hdma_services = 0;
    g_test_last_hdma = UINT64_MAX;
    g_test_yield_pc = 0;
    beam_hdma_distance(6);
    g_test_master_deadline = 6;
    RecompReturn r = KdcSpriteLayoutExpandQueued(&cpu);
    g_test_master_deadline = 0;
    g_snes = NULL;
    g_bus_machine = NULL;
    g_observer_outcome = NULL;
    if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE ||
        /* The due slot is left to the frame driver, as the interpreter leaves
         * it; servicing it first made the driver rewind the guest clock. */
        g_test_yield_pc != 0x808d8b || g_hdma_services != 0 || cpu.X != 0x600) {
        printf("FAIL %-30s result=%d resume=%06X services=%u X=%04X\n",
               "queued-expansion-deadline-yield", (int)r, g_test_yield_pc,
               g_hdma_services, (unsigned)cpu.X);
        return 1;
    }
    printf("PASS %-30s resume=%06X services=%u\n",
           "queued-expansion-deadline-yield", g_test_yield_pc, g_hdma_services);
    return 0;
}

static uint32_t g_random = 0x4b444331;
static uint32_t random_below(uint32_t limit) {
    g_random ^= g_random << 13;
    g_random ^= g_random >> 17;
    g_random ^= g_random << 5;
    return g_random % limit;
}

/* A layout of plausible records with commands and links, or whatever ROM data
 * the pointer lands on. The deadline ends a run that loops through links. */
static void random_expansion(Machine *machine, CpuState *cpu, bool direct) {
    static const uint8_t banks[] = {0x7e, 0x7f, 0x89, 0x00, 0x8f, 0x3f};
    memset(cpu, 0, sizeof(*cpu));
    for (unsigned i = 0; i < 0x3000; i += 2)
        write_word(machine, i, (uint16_t)random_below(0x10000));
    write_word(machine, 0x2c, (uint16_t)(random_below(16) ? 0x600 + random_below(128) * 4
                                                           : random_below(0x2100)));
    write_word(machine, 0x2e, (uint16_t)(random_below(16) ? 0x800 + random_below(32)
                                                           : random_below(0x10000)));
    machine->wram[0x30] = random_below(16) ? 0 : 0x7e;
    write_word(machine, 0x32, (uint16_t)(random_below(8) ? 0x800 : 0x600 + random_below(0x200)));
    write_word(machine, 0x36, (uint16_t)(random_below(0x140) - 0x20));
    write_word(machine, 0x38, (uint16_t)(random_below(0x120) - 0x20));
    const uint8_t bank = banks[random_below(sizeof(banks))];
    uint16_t layout = (uint16_t)(random_below(8) ? 0x1000 + random_below(0x400)
                                                 : random_below(0x10000));
    if (bank != 0x7e && bank != 0x7f && random_below(2)) layout |= 0x8000;
    const int at = machine_wram_offset(bank, layout);
    if (at >= 0 && at < 0x1f000) {
        const unsigned records = 1 + random_below(12);
        for (unsigned i = 0; i < records; ++i) {
            uint8_t *record = machine->wram + at + i * 5;
            for (unsigned j = 0; j < 5; ++j) record[j] = (uint8_t)random_below(256);
            if (random_below(4)) record[0] = (uint8_t)(random_below(64) - 32);
            record[4] = (uint8_t)((i + 1 == records ? 0x80 : 0) | random_below(2));
        }
        if (random_below(4) == 0) {
            machine->wram[at] = direct ? 0x7f : 0x7e;
            write_word(machine, (uint32_t)at + 1, (uint16_t)random_below(0x2000));
        }
    }
    cpu->A = (uint16_t)random_below(0x10000);
    cpu->Y = layout;
    cpu->S = 0x1feb;
    cpu->DB = bank;
    cpu->PB = 0x80;
    cpu->P = (uint8_t)(0x04 | (random_below(0x100) &
                               (CPU_P_N | CPU_P_V | CPU_P_Z | CPU_P_C)));
    if (direct) {
        cpu->A = layout;
        cpu->X = (uint16_t)(random_below(0x140) - 0x20);
        cpu->Y = (uint16_t)(random_below(0x120) - 0x20);
        cpu->DB = 0x7e;
        machine->wram[0x41] = bank;
    }
    cpu_p_to_mirrors(cpu);
}

/* A Stage 4 span must be indistinguishable from its instructions wherever the
 * scheduler can look. Interrupt random expansions at random clocks: both bodies
 * have to stop before the same instruction in the same state, at the same clock.
 * Most of them also cross HDMA slots, which must be serviced at the same clocks.
 * The instruction-level body is checked against the original code above. */
static int native_span_case(void) {
    static Machine base, bodies[2];
    unsigned boundaries[2] = {0, 0}, yields = 0, slots = 0;
    int failures = 0;
    memset(&g_test_snes, 0, sizeof(g_test_snes));
    for (unsigned index = 0; index < 60000 && failures < 5; ++index) {
        const bool direct = random_below(3) == 0;
        CpuState start, cpu[2];
        RecompReturn result[2];
        uint32_t resume[2];
        random_expansion(&base, &start, direct);
        const uint64_t deadline = 1 + random_below(12000);
        const uint32_t phase = random_below(1364);
        g_memsel = (uint8_t)random_below(2);
        g_slots = random_below(4) != 0;
        g_slot_irqs = random_below(4) == 0;
        const uint16_t line = (uint16_t)random_below(262), dot = (uint16_t)random_below(1364);
        unsigned services[2];
        uint64_t slot_clocks[2];
        g_snes = &g_test_snes;
        for (unsigned native = 0; native < 2; ++native) {
            memcpy(&bodies[native], &base, 0x3000);
            memcpy(&bodies[native].wram[0x10000], &base.wram[0x10000], 0x3000);
            cpu[native] = start;
            cpu[native].ram = bodies[native].wram;
            g_bus_machine = &bodies[native];
            g_refresh_cpu = &cpu[native];
            g_refresh_upto = 0;
            g_refresh_phase = phase;
            g_boundaries = 0;
            g_test_yield_pc = 0;
            g_test_master_deadline = deadline;
            g_test_quiet_until = native ? deadline : 0;
            g_test_snes.vPos = line;
            g_test_snes.hPos = dot;
            g_test_snes.beamMasterLast = g_slots ? 0 : UINT64_MAX / 2;
            g_test_last_hdma = UINT64_MAX;
            g_hdma_services = 0;
            g_slot_clocks = 0;
            result[native] = direct ? KdcSpriteLayoutExpandDirect(&cpu[native])
                                    : KdcSpriteLayoutExpandQueued(&cpu[native]);
            resume[native] = g_test_yield_pc;
            boundaries[native] += g_boundaries;
            services[native] = g_hdma_services;
            slot_clocks[native] = g_slot_clocks;
        }
        slots += services[0];
        yields += result[0] != RECOMP_RETURN_NORMAL;
        cpu[1].ram = cpu[0].ram;
        if (result[0] != result[1] || resume[0] != resume[1] ||
            services[0] != services[1] || slot_clocks[0] != slot_clocks[1] ||
            memcmp(&cpu[0], &cpu[1], sizeof(cpu[0])) != 0 ||
            memcmp(&bodies[0], &bodies[1], sizeof(bodies[0])) != 0) {
            printf("FAIL native-span %u slots=%u/%u direct=%d deadline=%llu result=%d/%d resume=%06X/%06X "
                   "A=%04X/%04X X=%04X/%04X Y=%04X/%04X P=%02X/%02X master=%llu/%llu\n",
                   index, services[0], services[1], direct, (unsigned long long)deadline, (int)result[0], (int)result[1],
                   resume[0], resume[1], cpu[0].A, cpu[1].A, cpu[0].X, cpu[1].X, cpu[0].Y,
                   cpu[1].Y, cpu[0].P, cpu[1].P, (unsigned long long)cpu[0].master_cycles,
                   (unsigned long long)cpu[1].master_cycles);
            ++failures;
        }
        /* Undo writes that landed outside the randomized pages. */
        if (memcmp(&bodies[0].wram[0x3000], &base.wram[0x3000], 0xd000) != 0 ||
            memcmp(&bodies[0].wram[0x13000], &base.wram[0x13000], 0xd000) != 0)
            bodies[0] = bodies[1] = base;
    }
    g_snes = NULL;
    g_bus_machine = NULL;
    g_refresh_cpu = NULL;
    g_test_master_deadline = g_test_quiet_until = 0;
    g_slots = g_slot_irqs = false;
    g_memsel = 0;
    /* Equal state proves nothing about spans that never ran. */
    if (boundaries[1] * 2 > boundaries[0] || yields < 1000 || slots < 50000) {
        printf("FAIL native-span coverage: boundaries %u/%u yields %u slots %u\n",
               boundaries[0], boundaries[1], yields, slots);
        ++failures;
    }
    if (!failures)
        printf("PASS %-30s boundaries=%u/%u yields=%u slots=%u\n", "native-spans",
               boundaries[0], boundaries[1], yields, slots);
    return failures;
}

static int queued_priority_deadline_yield_pc_case(void) {
    Machine machine;
    CpuState cpu;
    expansion_entry_fixture(&machine, &cpu);
    set_bytes(&machine, 0x1200, "7e 00 20");
    machine.wram[0x2000] = 3;
    g_bus_machine = &machine;
    g_test_yield_pc = 0;
    g_test_master_deadline = 590;
    RecompReturn r = KdcSpriteLayoutExpandQueued(&cpu);
    g_test_master_deadline = 0;
    g_bus_machine = NULL;
    if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE ||
        g_test_yield_pc != 0x808e39) {
        printf("FAIL %-30s result=%d resume=%06X\n",
               "queued-priority-deadline-yield", (int)r, g_test_yield_pc);
        return 1;
    }
    printf("PASS %-30s resume=%06X\n",
           "queued-priority-deadline-yield", g_test_yield_pc);
    return 0;
}

static int queued_normal_epilogue_deadline_yield_pc_case(void) {
    Machine machine;
    CpuState cpu;
    expansion_entry_fixture(&machine, &cpu);
    g_bus_machine = &machine;
    g_test_yield_pc = 0;
    g_test_master_deadline = 966;
    RecompReturn r = KdcSpriteLayoutExpandQueued(&cpu);
    g_test_master_deadline = 0;
    g_bus_machine = NULL;
    if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE ||
        g_test_yield_pc != 0x808e27) {
        printf("FAIL %-30s result=%d resume=%06X\n",
               "queued-normal-epilogue-yield", (int)r, g_test_yield_pc);
        return 1;
    }
    printf("PASS %-30s resume=%06X\n",
           "queued-normal-epilogue-yield", g_test_yield_pc);
    return 0;
}

static int queued_priority_epilogue_deadline_yield_pc_case(void) {
    Machine machine;
    CpuState cpu;
    expansion_entry_fixture(&machine, &cpu);
    set_bytes(&machine, 0x1200, "7e 00 20 08 de bc 05 81");
    machine.wram[0x2000] = 3;
    g_bus_machine = &machine;
    g_test_yield_pc = 0;
    g_test_master_deadline = 1486;
    RecompReturn r = KdcSpriteLayoutExpandQueued(&cpu);
    g_test_master_deadline = 0;
    g_bus_machine = NULL;
    if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE ||
        g_test_yield_pc != 0x808ea7) {
        printf("FAIL %-30s result=%d resume=%06X\n",
               "queued-priority-epilogue-yield", (int)r, g_test_yield_pc);
        return 1;
    }
    printf("PASS %-30s resume=%06X\n",
           "queued-priority-epilogue-yield", g_test_yield_pc);
    return 0;
}

static int reset_deadline_yield_pc_case(void) {
    Machine machine;
    CpuState cpu;
    memset(&machine, 0, sizeof(machine));
    memset(&cpu, 0, sizeof(cpu));
    cpu.ram = machine.wram;
    cpu.S = 0x1fff;
    cpu.DB = 0x7e;
    cpu.PB = 0x80;
    cpu.P = 0x04;
    g_bus_machine = &machine;
    g_test_yield_pc = 0;
    g_test_master_deadline = 40;
    RecompReturn r = KdcSpriteQueueReset(&cpu);
    g_test_master_deadline = 0;
    g_bus_machine = NULL;
    if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE ||
        g_test_yield_pc != 0x808829 || cpu.X != 0x600 ||
        machine.wram[0x2c] != 0x00 || machine.wram[0x2d] != 0x06) {
        printf("FAIL %-30s result=%d resume=%06X X=%04X mem=%02X%02X\n",
               "sprite-reset-deadline-yield", (int)r, g_test_yield_pc,
               (unsigned)cpu.X, machine.wram[0x2d], machine.wram[0x2c]);
        return 1;
    }
    printf("PASS %-30s resume=%06X\n",
           "sprite-reset-deadline-yield", g_test_yield_pc);
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 2 && argc != 3) {
        fprintf(stderr, "usage: %s <usa-rom> [expansion-states]\n", argv[0]);
        return 2;
    }
    FILE *fp = fopen(argv[1], "rb");
    if (!fp) {
        perror(argv[1]);
        return 2;
    }
    if (fread(g_rom, 1, ROM_SIZE, fp) != ROM_SIZE) {
        fprintf(stderr, "expected a 1 MiB headerless USA ROM\n");
        fclose(fp);
        return 2;
    }
    fclose(fp);

    if (argc == 3)
        return run_snapshot_file(argv[2]);

    int failures = 0;
    failures += native_span_case();
    failures += beam_guard_deadline_yield_case();
    failures += queued_priority_deadline_yield_pc_case();
    failures += queued_normal_epilogue_deadline_yield_pc_case();
    failures += queued_priority_epilogue_deadline_yield_pc_case();
    failures += reset_deadline_yield_pc_case();
    failures += beam_guard_crossing_case();
    failures += beam_guard_clear_case();
    {
        Image image = enqueue_staging_image();
        failures += compare_image("enqueue-staged", &image);
    }
    {
        Image image = enqueue_mirror_last_slot_image();
        failures += compare_image("enqueue-mirror-last-slot", &image);
    }
    {
        Image image = enqueue_plane_overlap_image();
        failures += compare_image("enqueue-plane-overlap", &image);
    }
    {
        Image image = clear_rtl_image();
        failures += compare_image("queue-clear-rtl", &image);
    }
    {
        Image image = clear_near_image();
        failures += compare_image("queue-clear-near", &image);
    }
    {
        Image image = reset_image();
        failures += compare_image("sprite-reset", &image);
    }
    {
        Image image = queued_repeat_image();
        failures += compare_image("queued-repeat", &image);
    }
    {
        Image image = queued_order_image();
        failures += compare_image("queued-order-linked-priority", &image);
    }
    {
        Image image = queued_order_image();
        image.machine.wram[0x2882] = 0;
        image.machine.wram[0x2883] = 0;
        failures += compare_image("queued-dynamic-service", &image);
    }
    {
        Image image = enqueue_width_fallback_image();
        failures += compare_image("enqueue-width-fallback", &image);
    }
    {
        Image image = direct_case_image(0);
        failures += compare_image("direct-wram-selector", &image);
    }
    {
        Image image = direct_case_image(1);
        failures += compare_image("direct-selector-update", &image);
    }
    {
        Image image = direct_case_image(2);
        failures += compare_image("direct-cross-bank-link", &image);
    }
    {
        Image image = direct_case_image(3);
        failures += compare_image("direct-full", &image);
    }
    {
        Image image = direct_case_image(4);
        failures += compare_image("direct-rejected-x", &image);
    }
    {
        Image image = queued_mutable_image();
        failures += compare_image("queued-mutable", &image);
    }
    {
        Image image = queued_mutable_image();
        failures += compare_image_fastrom("queued-mutable-fastrom", &image);
    }
    {
        Image image = queued_clear_image(1);
        failures += compare_image("queued-rtl-clear", &image);
    }
    {
        Image image = queued_clear_image(0);
        failures += compare_image("queued-rts-clear", &image);
    }
    {
        Image image = direct_edge_image(0);
        failures += compare_image("direct-pack-high-table", &image);
    }
    {
        Image image = direct_edge_image(1);
        failures += compare_image("direct-rejected-y-continues", &image);
    }
    {
        Image image = direct_edge_image(2);
        failures += compare_image("direct-rejected-x-continues", &image);
    }
    {
        Image image = direct_edge_image(3);
        failures += compare_image("direct-capacity-cutoff", &image);
    }
    {
        Image image = direct_edge_image(4);
        failures += compare_image("direct-link-chain", &image);
    }

    if (failures) {
        printf("RESULT: FAIL (%d failing cases)\n", failures);
        return 1;
    }
    printf("RESULT: PASS\n");
    return 0;
}

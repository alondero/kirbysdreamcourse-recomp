/* Differential oracle for viewport-culling draw callbacks and sprite
 * producers. Original 65816 bytes run through interp816; the replacement is
 * invoked at the same architecture boundary from an identical machine. No
 * ROM bytes are embedded in this file. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beam_frame_driver.h"
#include "cpu_state.h"
#include "decomp_sprite_queue.h"
#include "decomp_sprite_submit.h"
#include "interp816.h"
#include "snes/snes.h"

#define WRAM_SIZE 0x20000u
#define ROM_SIZE 0x100000u
#define START 0x0200u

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
    uint32_t observed[128];
    unsigned observed_count;
    int failed;
} Outcome;

static uint8_t g_rom[ROM_SIZE];
static Machine *g_bus_machine;
static Outcome *g_observer_outcome;
static int g_use_replacement;
static unsigned g_hdma_services;
static uint64_t g_test_last_hdma = UINT64_MAX;
static uint64_t g_test_master_deadline;
static uint32_t g_test_yield_pc;

Snes *g_snes;
static Snes g_test_snes;

static RecompReturn run_nested_execution(CpuState *cpu, uint32_t target_pc24,
                                         uint8_t frame_size,
                                         int suppress_first_target);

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

/* Not modeled here. decomp_guest_units_test.c runs these entries with refresh. */
void snes_refresh_charge(void) {}
/* No DRAM refresh here, so no quiet window either. */
void snes_refresh_state_get(uint64_t *phase, uint64_t *upto) { *phase = 0; *upto = UINT64_MAX; }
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
SnesBeamSlot snes_beam_frame_driver_continue_past_slot(bool init, uint64_t event) {
    (void)init; (void)event;
    return SNES_BEAM_SLOT_REFUSED;
}
uint64_t snes_beam_frame_driver_quiet_until(void) { return 0; }

bool interp_bridge_in_interrupt_body(void) { return false; }
bool interp_bridge_interrupt_boundary(CpuState *cpu, uint32_t pc24) {
    (void)cpu; (void)pc24;
    return false;
}
void interp_bridge_run_original_next(uint32_t pc24) { (void)pc24; }
int interp_bridge_lle_master_deadline_reached(const CpuState *cpu) {
    return g_test_master_deadline != 0 &&
           cpu->master_cycles >= g_test_master_deadline;
}

RecompReturn interp_bridge_lle_yield_unwind(CpuState *cpu,
                                            uint32_t resume_pc24) {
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
    if (g_observer_outcome && g_observer_outcome->observed_count < 128) {
        uint32_t canonical = 0x800000u | (pc & 0xffffu);
        g_observer_outcome->observed[g_observer_outcome->observed_count++] =
            canonical;
    }
}

typedef RecompReturn (*ReplacementFn)(CpuState *);
typedef struct Replacement {
    uint16_t pc;
    ReplacementFn fn;
    unsigned frame_size;
} Replacement;

static const Replacement g_replacements[] = {
    { 0xe55a, KdcHleSpriteDrawWorld, 3 },
    { 0xe55e, KdcHleSpriteDrawWorldCull, 3 },
    { 0xe5a2, KdcHleSpriteDrawScreen, 3 },
    { 0xe5a6, KdcHleSpriteDrawScreenCull, 3 },
    { 0xe5e2, KdcHleSpritePositionUpdate, 3 },
    { 0xe60b, KdcHleSpriteSubmitWorld, 3 },
    { 0xe635, KdcHleSpriteSubmitScreen, 3 },
    { 0x9e8e, KdcHleActorSpriteSubmit, 2 },
    { 0x9ebd, KdcHleCourseActorSubmit, 3 },
    { 0x9e9e, KdcHleActorSpriteCull, 2 },
    { 0x9eec, KdcHleCourseActorCull, 3 },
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
    for (unsigned i = 0; i < sizeof(g_replacements) / sizeof(g_replacements[0]);
         ++i)
        if (g_replacements[i].pc == pc) return &g_replacements[i];
    return NULL;
}

static int is_observer_hook(uint32_t pc24) {
    uint8_t bank = (uint8_t)(pc24 >> 16);
    uint16_t pc = (uint16_t)pc24;
    if (!(bank == 0x00 || bank == 0x80)) return 0;
    switch (pc) {
        case 0xe55e: case 0xe5a6: case 0xe60b: case 0xe635:
        case 0x9e9e: case 0x9eec: case 0x8b09:
            return 1;
        default:
            return 0;
    }
}

static void observe(Outcome *out, uint32_t pc24) {
    if (out->observed_count < 128)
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

static RecompReturn run_nested_execution(CpuState *cpu, uint32 target_pc24,
                                         uint8_t frame_size,
                                         int suppress_first_target) {
    Machine *machine = g_bus_machine;
    Outcome *outcome = g_observer_outcome;
    Interp816 *ip = interp816_init(machine, interp_bus_read, interp_bus_write);
    ip->a = cpu->A;
    ip->x = cpu->X;
    ip->y = cpu->Y;
    ip->sp = cpu->S;
    ip->dp = cpu->D;
    ip->db = cpu->DB;
    ip->k = (uint8_t)(target_pc24 >> 16);
    ip->pc = (uint16_t)target_pc24;
    ip->e = cpu->emulation ? true : false;
    interp816_setFlags(ip, cpu->P);
    const uint16_t entry_s = cpu->S;
    const ReturnFrame frame = capture_return_frame(machine, ip, frame_size);
    uint64_t cycles = 0;
    uint64_t master_cycles = 0;
    unsigned steps = 0;
    int failed = 0;
    uint32_t declined = UINT32_MAX;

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
        int suppress = (suppress_first_target && pc24 == target_pc24) || pc24 == declined;
        declined = UINT32_MAX;
        const Replacement *replacement = suppress ? NULL : find_replacement(pc24);
        if (g_use_replacement && replacement) {
            CpuState child;
            interp_to_cpu(ip, machine, &child);
            RecompReturn r = replacement->fn(&child);
            if (r != RECOMP_RETURN_NORMAL && g_test_yield_pc == pc24 && !child.cycles) {
                declined = pc24;     /* the original runs this instruction */
                continue;
            }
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
            ip->sp = (uint16_t)(ip->sp - replacement->frame_size);
            ReturnFrame replacement_frame = capture_return_frame(
                machine, ip, replacement->frame_size);
            ip->sp = child.S;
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
                    fprintf(stderr, "replacement at $%06X returned %d\n", pc24,
                            (int)r);
                    out.failed = 1;
                    break;
                }
                if (getenv("KDC_ORACLE_TRACE"))
                    fprintf(stderr,
                            "[replacement] %04X cycles=%llu master=%llu\n",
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

static void put_call(Image *image, int is_long, uint8_t bank, uint16_t target) {
    uint8_t *p = &image->machine.wram[START];
    if (is_long) {
        p[0] = 0x22;
        p[1] = (uint8_t)target;
        p[2] = (uint8_t)(target >> 8);
        p[3] = bank;
        p += 4;
    } else {
        p[0] = 0x20;
        p[1] = (uint8_t)target;
        p[2] = (uint8_t)(target >> 8);
        p += 3;
    }
    p[0] = 0x80;
    p[1] = 0xfe;
    image->wait_pc = (uint16_t)(START + (is_long ? 4 : 3));
}

static Image base_image(void) {
    Image image;
    memset(&image, 0, sizeof(image));
    image.regs.sp = 0x1fff;
    image.regs.pb = 0x80;
    image.regs.db = 0x7e;
    image.regs.p = 0x04;
    image.regs.emulation = false;
    return image;
}

static int compare_image(const char *name, const Image *image) {
    if (getenv("KDC_ORACLE_TRACE")) fprintf(stderr, "[case] %s\n", name);
    Outcome original = run_image(image, 0);
    Outcome replacement = run_image(image, 1);
    int failures = 0;
    if (original.failed || replacement.failed) {
        printf("FAIL %-30s runner original=%d replacement=%d\n", name,
               original.failed, replacement.failed);
        return 1;
    }
#define CHECK_FIELD(field, label) do { \
    if (original.regs.field != replacement.regs.field) { \
        printf("FAIL %-30s " label " original=%x replacement=%x\n", name, \
               (unsigned)original.regs.field, (unsigned)replacement.regs.field); \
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
        printf("FAIL %-30s WRAM first diff $%05X original=%02X replacement=%02X\n",
               name, first, original.machine.wram[first],
               replacement.machine.wram[first]);
        failures++;
    }
    if (original.cycles != replacement.cycles) {
        printf("FAIL %-30s cycles original=%llu replacement=%llu\n", name,
               (unsigned long long)original.cycles,
               (unsigned long long)replacement.cycles);
        failures++;
    }
    if (original.master_cycles != replacement.master_cycles) {
        printf("FAIL %-30s master original=%llu replacement=%llu\n", name,
               (unsigned long long)original.master_cycles,
               (unsigned long long)replacement.master_cycles);
        failures++;
    }
    if (original.observed_count != replacement.observed_count ||
        memcmp(original.observed, replacement.observed,
               original.observed_count * sizeof(original.observed[0])) != 0) {
        printf("FAIL %-30s observers original=%u replacement=%u\n", name,
               original.observed_count, replacement.observed_count);
        for (unsigned i = 0; i < original.observed_count; ++i)
            printf("  orig[%u]=%06X\n", i, original.observed[i]);
        for (unsigned i = 0; i < replacement.observed_count; ++i)
            printf("  repl[%u]=%06X\n", i, replacement.observed[i]);
        failures++;
    }
    if (!failures)
        printf("PASS %-30s cycles=%llu master=%llu observers=%u\n", name,
               (unsigned long long)original.cycles,
               (unsigned long long)original.master_cycles,
               original.observed_count);
    return failures ? 1 : 0;
}

static void write_mem_word(Machine *m, uint8_t bank, uint16_t addr,
                           uint16_t value) {
    int off = machine_wram_offset(bank, addr);
    if (off >= 0) write_word(m, (uint32_t)off, value);
}

static void set_dp_word(Machine *m, uint16_t d, uint8_t operand,
                        uint16_t value) {
    write_word(m, (uint16_t)(d + operand), value);
}

/* Shared task-table setup for E55A/E55E/E5A2/E5A6. */
typedef struct TaskFixture {
    uint16_t world_x, world_y;
    uint16_t cam_x, cam_y;
    uint16_t animation;
    uint16_t bucket;
    uint16_t table_base;
    uint16_t layout;
    uint8_t layout_bank;
    uint16_t slot;
    uint16_t d;
    uint8_t db;
} TaskFixture;

static Image task_fixture_image(uint16_t target, uint8_t call_bank,
                                const TaskFixture *f) {
    Image image = base_image();
    image.regs.db = f->db;
    image.regs.dp = f->d;
    image.regs.pb = call_bank;
    put_call(&image, 1, call_bank, target);
    Machine *m = &image.machine;
    set_dp_word(m, f->d, 0xd2, f->slot);
    write_mem_word(m, f->db, (uint16_t)(0x5d9c + f->slot), f->animation);
    write_mem_word(m, f->db, (uint16_t)(0x5e1c + f->slot), f->table_base);
    write_mem_word(m, f->db, (uint16_t)(0x5e9c + f->slot), f->bucket);
    write_mem_word(m, f->db, (uint16_t)(0x5f1c + f->slot), f->world_x);
    write_mem_word(m, f->db, (uint16_t)(0x5f9c + f->slot), f->world_y);
    write_mem_word(m, f->db, 0x0086, f->cam_x);
    write_mem_word(m, f->db, 0x0088, f->cam_y);
    write_mem_word(m, f->db, 0x009e, f->layout_bank);
    uint16_t table_addr =
        (uint16_t)(f->table_base + (uint16_t)(2u * (f->animation & 0x7fffu)));
    write_mem_word(m, f->layout_bank, table_addr, f->layout);
    return image;
}

static TaskFixture default_task_fixture(void) {
    TaskFixture f;
    memset(&f, 0, sizeof(f));
    f.world_x = 120;
    f.world_y = 80;
    f.cam_x = 20;
    f.cam_y = 10;
    f.animation = 2;
    f.bucket = 3;
    f.table_base = 0x0100;
    f.layout = 0x143f;
    f.layout_bank = 0x89;
    f.slot = 4;
    f.d = 0x1e00;
    f.db = 0x7e;
    return f;
}

static int test_world_and_screen_cull(void) {
    int failures = 0;
    char name[64];

    /* E55E direct, accepted, including low-WRAM $89 layout table. */
    {
        TaskFixture f = default_task_fixture();
        snprintf(name, sizeof(name), "e55e-accepted");
        Image image = task_fixture_image(0xe55e, 0x80, &f);
        failures += compare_image(name, &image);
    }
    /* Mirror bank entry and direct-page alignment. */
    {
        TaskFixture f = default_task_fixture();
        f.d = 0x0100;
        f.bucket = 7;
        snprintf(name, sizeof(name), "e55e-mirror-dp");
        Image image = task_fixture_image(0xe55e, 0x00, &f);
        failures += compare_image(name, &image);
    }
    /* DB=$7F target fields and queue writes. */
    {
        TaskFixture f = default_task_fixture();
        f.db = 0x7f;
        f.table_base = 0x0100;
        f.layout_bank = 0x00; /* low WRAM mirror through bank 0 */
        snprintf(name, sizeof(name), "e55e-db7f");
        Image image = task_fixture_image(0xe55e, 0x80, &f);
        /* The table is read through bank $00 (WRAM mirror below $2000). */
        failures += compare_image(name, &image);
    }
    /* Boundary sweep with camera subtraction. */
    static const int world_y_values[] = { -33, -32, -31, 0, 246, 279, 280, 281 };
    for (unsigned i = 0; i < sizeof(world_y_values) / sizeof(world_y_values[0]); ++i) {
        TaskFixture f = default_task_fixture();
        f.cam_y = (uint16_t)0x0030;
        f.world_y = (uint16_t)(f.cam_y + world_y_values[i]);
        snprintf(name, sizeof(name), "e55e-world-y-%d", world_y_values[i]);
        Image image = task_fixture_image(0xe55e, 0x80, &f);
        failures += compare_image(name, &image);
    }
    static const int world_x_values[] = { -49, -48, -47, 0, 200, 295, 296, 297 };
    for (unsigned i = 0; i < sizeof(world_x_values) / sizeof(world_x_values[0]); ++i) {
        TaskFixture f = default_task_fixture();
        f.cam_x = (uint16_t)0x0040;
        f.world_x = (uint16_t)(f.cam_x + world_x_values[i]);
        snprintf(name, sizeof(name), "e55e-world-x-%d", world_x_values[i]);
        Image image = task_fixture_image(0xe55e, 0x80, &f);
        failures += compare_image(name, &image);
    }
    {
        TaskFixture f = default_task_fixture();
        f.animation = 0x8001;
        snprintf(name, sizeof(name), "e55e-hidden-animation");
        Image image = task_fixture_image(0xe55e, 0x80, &f);
        failures += compare_image(name, &image);
    }
    /* ROM-backed layout pointer table through bank $89. */
    {
        TaskFixture f = default_task_fixture();
        f.table_base = 0x9000;
        f.animation = 2;
        f.layout_bank = 0x89;
        snprintf(name, sizeof(name), "e55e-rom-layout-table");
        Image image = task_fixture_image(0xe55e, 0x80, &f);
        failures += compare_image(name, &image);
    }
    /* ROMed table source and DB=$7F target fields. */
    {
        TaskFixture f = default_task_fixture();
        f.db = 0x7f;
        f.table_base = 0x9000;
        f.animation = 4;
        f.layout_bank = 0x89;
        snprintf(name, sizeof(name), "e55e-db7f-rom-layout");
        Image image = task_fixture_image(0xe55e, 0x80, &f);
        failures += compare_image(name, &image);
    }
    /* E5A6 direct: screen coordinates are tested without camera subtraction. */
    {
        TaskFixture f = default_task_fixture();
        f.world_x = 10;
        f.world_y = 20;
        f.cam_x = 0x1234;
        f.cam_y = 0x5678;
        snprintf(name, sizeof(name), "e5a6-accepted-ignores-camera");
        Image image = task_fixture_image(0xe5a6, 0x80, &f);
        failures += compare_image(name, &image);
    }
    static const int screen_y_values[] = { -33, -32, -1, 0, 279, 280 };
    for (unsigned i = 0; i < sizeof(screen_y_values) / sizeof(screen_y_values[0]); ++i) {
        TaskFixture f = default_task_fixture();
        f.world_y = (uint16_t)screen_y_values[i];
        snprintf(name, sizeof(name), "e5a6-screen-y-%d", screen_y_values[i]);
        Image image = task_fixture_image(0xe5a6, 0x80, &f);
        failures += compare_image(name, &image);
    }
    static const int screen_x_values[] = { -49, -48, -1, 0, 295, 296 };
    for (unsigned i = 0; i < sizeof(screen_x_values) / sizeof(screen_x_values[0]); ++i) {
        TaskFixture f = default_task_fixture();
        f.world_x = (uint16_t)screen_x_values[i];
        snprintf(name, sizeof(name), "e5a6-screen-x-%d", screen_x_values[i]);
        Image image = task_fixture_image(0xe5a6, 0x80, &f);
        failures += compare_image(name, &image);
    }
    {
        TaskFixture f = default_task_fixture();
        f.animation = 0xffff;
        f.db = 0x7f;
        f.d = 0x0120;
        snprintf(name, sizeof(name), "e5a6-hidden-db7f-dp");
        Image image = task_fixture_image(0xe5a6, 0x80, &f);
        failures += compare_image(name, &image);
    }

    /* E55A full: position update carries into the high coordinates then culls. */
    {
        TaskFixture f = default_task_fixture();
        f.world_x = 0x0010;
        f.world_y = 0x0020;
        f.cam_x = 0x0004;
        f.cam_y = 0x0005;
        f.bucket = 5;
        f.slot = 6;
        snprintf(name, sizeof(name), "e55a-update-carry-accepted");
        Image image = task_fixture_image(0xe55a, 0x80, &f);
        Machine *m = &image.machine;
        /* Low fractions overflow into the integer X/Y words during the JSL. */
        write_mem_word(m, f.db, (uint16_t)(0x609c + f.slot), 0xffff);
        write_mem_word(m, f.db, (uint16_t)(0x629c + f.slot), 0x0002);
        write_mem_word(m, f.db, (uint16_t)(0x619c + f.slot), 0x0001);
        write_mem_word(m, f.db, (uint16_t)(0x601c + f.slot), 0xffff);
        write_mem_word(m, f.db, (uint16_t)(0x621c + f.slot), 0x0003);
        write_mem_word(m, f.db, (uint16_t)(0x611c + f.slot), 0x0002);
        failures += compare_image(name, &image);
    }
    {
        TaskFixture f = default_task_fixture();
        f.world_x = 0x0010;
        f.world_y = 0x0010;
        f.cam_x = 0x0000;
        f.cam_y = 0x0000;
        f.slot = 8;
        snprintf(name, sizeof(name), "e55a-mirror-update-reject");
        Image image = task_fixture_image(0xe55a, 0x00, &f);
        write_mem_word(&image.machine, f.db, (uint16_t)(0x609c + f.slot), 0xfffe);
        write_mem_word(&image.machine, f.db, (uint16_t)(0x629c + f.slot), 0x0004);
        failures += compare_image(name, &image);
    }
    {
        TaskFixture f = default_task_fixture();
        f.world_x = 0x0100;
        f.world_y = 0x0100;
        f.cam_x = 0;
        f.cam_y = 0;
        f.bucket = 9;
        snprintf(name, sizeof(name), "e5a2-update-accepted");
        Image image = task_fixture_image(0xe5a2, 0x80, &f);
        write_mem_word(&image.machine, f.db, (uint16_t)(0x609c + f.slot), 0xfff0);
        write_mem_word(&image.machine, f.db, (uint16_t)(0x629c + f.slot), 0x0030);
        failures += compare_image(name, &image);
    }
    {
        TaskFixture f = default_task_fixture();
        f.world_x = 0x0100;
        f.world_y = 0x0100;
        f.cam_x = 0;
        f.cam_y = 0;
        snprintf(name, sizeof(name), "e5a2-update-mirror-reject");
        Image image = task_fixture_image(0xe5a2, 0x00, &f);
        write_mem_word(&image.machine, f.db, (uint16_t)(0x601c + f.slot), 0xfff8);
        write_mem_word(&image.machine, f.db, (uint16_t)(0x621c + f.slot), 0x0010);
        failures += compare_image(name, &image);
    }
    return failures;
}

static int test_position_update(void) {
    int failures = 0;
    char name[64];
    for (unsigned variant = 0; variant < 6; ++variant) {
        Image image = base_image();
        image.regs.db = (variant & 1) ? 0x7f : 0x7e;
        image.regs.dp = (variant & 2) ? 0x0100 : 0x1e00;
        uint8_t slot = (uint8_t)(4 + 2 * variant);
        put_call(&image, 1, (variant & 4) ? 0x00 : 0x80, 0xe5e2);
        Machine *m = &image.machine;
        set_dp_word(m, image.regs.dp, 0xd2, slot);
        uint8_t db = image.regs.db;
        write_mem_word(m, db, (uint16_t)(0x5f1c + slot), 0x0100 + variant);
        write_mem_word(m, db, (uint16_t)(0x601c + slot), 0xffff - variant);
        write_mem_word(m, db, (uint16_t)(0x611c + slot), 0xfff0);
        write_mem_word(m, db, (uint16_t)(0x621c + slot), 0x0010 + variant);
        write_mem_word(m, db, (uint16_t)(0x5f9c + slot), 0x8000);
        write_mem_word(m, db, (uint16_t)(0x609c + slot), 0xffff);
        write_mem_word(m, db, (uint16_t)(0x619c + slot), 0xffff);
        write_mem_word(m, db, (uint16_t)(0x629c + slot), 0x0002 + variant);
        snprintf(name, sizeof(name), "e5e2-variant-%u", variant);
        failures += compare_image(name, &image);
    }
    return failures;
}

typedef struct SubmitFixture {
    uint16_t bucket;
    uint16_t x, y;
    uint16_t cam_x, cam_y;
    uint16_t layout;
    uint16_t d;
    uint8_t db;
} SubmitFixture;

static Image submit_fixture_image(uint16_t target, uint8_t call_bank,
                                  const SubmitFixture *f) {
    Image image = base_image();
    image.regs.db = f->db;
    image.regs.dp = f->d;
    image.regs.pb = call_bank;
    image.regs.a = f->bucket;
    image.regs.x = f->x;
    image.regs.y = f->y;
    put_call(&image, 1, call_bank, target);
    Machine *m = &image.machine;
    set_dp_word(m, f->d, 0xc0, f->layout);
    write_mem_word(m, f->db, 0x0086, f->cam_x);
    write_mem_word(m, f->db, 0x0088, f->cam_y);
    return image;
}

static SubmitFixture default_submit_fixture(void) {
    SubmitFixture f;
    f.bucket = 4;
    f.x = 100;
    f.y = 60;
    f.cam_x = 20;
    f.cam_y = 10;
    f.layout = 0x145d;
    f.d = 0x1e00;
    f.db = 0x7e;
    return f;
}

static int test_submit_helpers(void) {
    int failures = 0;
    char name[64];
    {
        SubmitFixture f = default_submit_fixture();
        Image image = submit_fixture_image(0xe60b, 0x80, &f);
        snprintf(name, sizeof(name), "e60b-accepted-world");
        failures += compare_image(name, &image);
    }
    {
        SubmitFixture f = default_submit_fixture();
        f.d = 0x0100;
        f.bucket = 8;
        f.db = 0x7f;
        Image image = submit_fixture_image(0xe60b, 0x00, &f);
        snprintf(name, sizeof(name), "e60b-mirror-db7f-dp");
        failures += compare_image(name, &image);
    }
    static const int y_values[] = { -33, -32, 0, 279, 280, 281 };
    for (unsigned i = 0; i < sizeof(y_values) / sizeof(y_values[0]); ++i) {
        SubmitFixture f = default_submit_fixture();
        f.cam_y = 0x40;
        f.y = (uint16_t)(f.cam_y + y_values[i]);
        Image image = submit_fixture_image(0xe60b, 0x80, &f);
        snprintf(name, sizeof(name), "e60b-y-%d", y_values[i]);
        failures += compare_image(name, &image);
    }
    static const int x_values[] = { -49, -48, 0, 295, 296, 297 };
    for (unsigned i = 0; i < sizeof(x_values) / sizeof(x_values[0]); ++i) {
        SubmitFixture f = default_submit_fixture();
        f.cam_x = 0x20;
        f.x = (uint16_t)(f.cam_x + x_values[i]);
        Image image = submit_fixture_image(0xe60b, 0x80, &f);
        snprintf(name, sizeof(name), "e60b-x-%d", x_values[i]);
        failures += compare_image(name, &image);
    }
    {
        SubmitFixture f = default_submit_fixture();
        f.x = 7;
        f.y = 9;
        f.cam_x = 0x4000;
        f.cam_y = 0x5000;
        Image image = submit_fixture_image(0xe635, 0x80, &f);
        snprintf(name, sizeof(name), "e635-accepted-screen");
        failures += compare_image(name, &image);
    }
    {
        SubmitFixture f = default_submit_fixture();
        f.d = 0x0130;
        f.bucket = 2;
        f.db = 0x7f;
        Image image = submit_fixture_image(0xe635, 0x00, &f);
        snprintf(name, sizeof(name), "e635-mirror-db7f-dp");
        failures += compare_image(name, &image);
    }
    static const int screen_y_values[] = { -33, -32, 0, 279, 280 };
    for (unsigned i = 0; i < sizeof(screen_y_values) / sizeof(screen_y_values[0]); ++i) {
        SubmitFixture f = default_submit_fixture();
        f.y = (uint16_t)screen_y_values[i];
        Image image = submit_fixture_image(0xe635, 0x80, &f);
        snprintf(name, sizeof(name), "e635-y-%d", screen_y_values[i]);
        failures += compare_image(name, &image);
    }
    static const int screen_x_values[] = { -49, -48, 295, 296 };
    for (unsigned i = 0; i < sizeof(screen_x_values) / sizeof(screen_x_values[0]); ++i) {
        SubmitFixture f = default_submit_fixture();
        f.x = (uint16_t)screen_x_values[i];
        Image image = submit_fixture_image(0xe635, 0x80, &f);
        snprintf(name, sizeof(name), "e635-x-%d", screen_x_values[i]);
        failures += compare_image(name, &image);
    }
    return failures;
}

typedef struct ActorFixture {
    uint16_t input_a;
    uint16_t slot_x;
    uint16_t screen_x, screen_y;
    uint16_t bucket;
    uint16_t layout;
    uint16_t pointer_low;
    uint8_t pointer_bank;
    uint16_t d;
    uint8_t db;
} ActorFixture;

static ActorFixture default_actor_fixture(void) {
    ActorFixture f;
    f.input_a = 3;
    f.slot_x = 6;
    f.screen_x = 120;
    f.screen_y = 90;
    f.bucket = 2;
    f.layout = 0x1499;
    f.pointer_low = 0x1200;
    f.pointer_bank = 0x7e;
    f.d = 0x1e00;
    f.db = 0x7e;
    return f;
}

static Image actor_fixture_image(uint8_t call_bank, const ActorFixture *f) {
    Image image = base_image();
    image.regs.pb = call_bank;
    image.regs.db = f->db;
    image.regs.dp = f->d;
    image.regs.a = f->input_a;
    image.regs.x = f->slot_x;
    put_call(&image, 0, call_bank, 0x9e8e);
    Machine *m = &image.machine;
    set_dp_word(m, f->d, 0xdc, f->pointer_low);
    set_dp_word(m, f->d, 0xde, f->pointer_bank);
    uint16_t table_addr = (uint16_t)(f->pointer_low + 2u * f->input_a);
    write_mem_word(m, f->pointer_bank, table_addr, f->layout);
    write_mem_word(m, f->db, (uint16_t)(0x0b1e + f->slot_x), f->bucket);
    write_mem_word(m, f->db, (uint16_t)(0x08de + f->slot_x), f->screen_x);
    write_mem_word(m, f->db, (uint16_t)(0x08fe + f->slot_x), f->screen_y);
    return image;
}

static int test_actor_sprite(void) {
    int failures = 0;
    char name[64];
    {
        ActorFixture f = default_actor_fixture();
        Image image = actor_fixture_image(0x80, &f);
        snprintf(name, sizeof(name), "9e8e-accepted");
        failures += compare_image(name, &image);
    }
    {
        ActorFixture f = default_actor_fixture();
        f.d = 0x0100;
        f.db = 0x7f;
        Image image = actor_fixture_image(0x00, &f);
        snprintf(name, sizeof(name), "9e8e-mirror-db7f-dp");
        failures += compare_image(name, &image);
    }
    {
        ActorFixture f = default_actor_fixture();
        f.input_a = 0x1000;      /* ASL -> $2000, crosses $7E:FFFF -> $7F */
        f.pointer_low = 0xfff0;
        f.pointer_bank = 0x7e;
        f.layout = 0x14b7;
        Image image = actor_fixture_image(0x80, &f);
        /* The effective read crosses into bank $7F at offset $1FF0. */
        write_mem_word(&image.machine, 0x7f, 0x1ff0, f.layout);
        snprintf(name, sizeof(name), "9e8e-pointer-bank-carry");
        failures += compare_image(name, &image);
    }
    static const int y_values[] = { -33, -32, 0, 279, 280 };
    for (unsigned i = 0; i < sizeof(y_values) / sizeof(y_values[0]); ++i) {
        ActorFixture f = default_actor_fixture();
        f.screen_y = (uint16_t)y_values[i];
        Image image = actor_fixture_image(0x80, &f);
        snprintf(name, sizeof(name), "9e8e-y-%d", y_values[i]);
        failures += compare_image(name, &image);
    }
    static const int x_values[] = { -49, -48, 0, 295, 296 };
    for (unsigned i = 0; i < sizeof(x_values) / sizeof(x_values[0]); ++i) {
        ActorFixture f = default_actor_fixture();
        f.screen_x = (uint16_t)x_values[i];
        Image image = actor_fixture_image(0x80, &f);
        snprintf(name, sizeof(name), "9e8e-x-%d", x_values[i]);
        failures += compare_image(name, &image);
    }
    return failures;
}

typedef struct CourseActorFixture {
    uint16_t slot_x;
    uint16_t hidden_087e;
    uint16_t busy_6a3e;
    uint16_t bucket;
    uint16_t index_0b7e;
    uint16_t pointer_low;
    uint16_t pointer_high_word;
    uint16_t screen_x, screen_y;
    uint16_t layout;
    uint16_t d;
    uint8_t db;
} CourseActorFixture;

static CourseActorFixture default_course_actor_fixture(void) {
    CourseActorFixture f;
    f.slot_x = 8;
    f.hidden_087e = 0;
    f.busy_6a3e = 0;
    f.bucket = 5;
    f.index_0b7e = 7;
    f.pointer_low = 0x1300;
    f.pointer_high_word = 0x007e;
    f.screen_x = 140;
    f.screen_y = 100;
    f.layout = 0x14b7;
    f.d = 0x1e00;
    f.db = 0x7e;
    return f;
}

static Image course_actor_fixture_image(uint8_t call_bank,
                                        const CourseActorFixture *f) {
    Image image = base_image();
    image.regs.pb = call_bank;
    image.regs.db = f->db;
    image.regs.dp = f->d;
    image.regs.x = f->slot_x;
    put_call(&image, 1, call_bank, 0x9ebd);
    Machine *m = &image.machine;
    uint8_t db = f->db;
    write_mem_word(m, db, (uint16_t)(0x087e + f->slot_x), f->hidden_087e);
    write_mem_word(m, db, (uint16_t)(0x6a3e + f->slot_x), f->busy_6a3e);
    write_mem_word(m, db, (uint16_t)(0x0b1e + f->slot_x), f->bucket);
    write_mem_word(m, db, (uint16_t)(0x0b7e + f->slot_x), f->index_0b7e);
    write_mem_word(m, db, (uint16_t)(0x0b9e + f->slot_x), f->pointer_low);
    write_mem_word(m, db, (uint16_t)(0x0bbe + f->slot_x),
                   f->pointer_high_word);
    write_mem_word(m, db, (uint16_t)(0x08de + f->slot_x), f->screen_x);
    write_mem_word(m, db, (uint16_t)(0x08fe + f->slot_x), f->screen_y);
    uint8_t pointer_bank = (uint8_t)(f->pointer_high_word & 0xff);
    uint16_t table_addr =
        (uint16_t)(f->pointer_low +
                   (uint16_t)(2u * (f->index_0b7e & 0x7fffu)));
    write_mem_word(m, pointer_bank, table_addr, f->layout);
    return image;
}

static int test_course_actor(void) {
    int failures = 0;
    char name[64];
    {
        CourseActorFixture f = default_course_actor_fixture();
        Image image = course_actor_fixture_image(0x80, &f);
        snprintf(name, sizeof(name), "9ebd-accepted");
        failures += compare_image(name, &image);
    }
    {
        CourseActorFixture f = default_course_actor_fixture();
        f.d = 0x0120;
        f.db = 0x7f;
        Image image = course_actor_fixture_image(0x00, &f);
        snprintf(name, sizeof(name), "9ebd-mirror-db7f-dp");
        failures += compare_image(name, &image);
    }
    {
        CourseActorFixture f = default_course_actor_fixture();
        f.index_0b7e = 0x1000;
        f.pointer_low = 0xfff0;
        f.pointer_high_word = 0x007e;
        Image image = course_actor_fixture_image(0x80, &f);
        write_mem_word(&image.machine, 0x7f, 0x1ff0, f.layout);
        snprintf(name, sizeof(name), "9ebd-pointer-bank-carry");
        failures += compare_image(name, &image);
    }
    {
        CourseActorFixture f = default_course_actor_fixture();
        f.hidden_087e = 0x8000;
        Image image = course_actor_fixture_image(0x80, &f);
        snprintf(name, sizeof(name), "9ebd-hidden-087e");
        failures += compare_image(name, &image);
    }
    {
        CourseActorFixture f = default_course_actor_fixture();
        f.busy_6a3e = 1;
        Image image = course_actor_fixture_image(0x80, &f);
        snprintf(name, sizeof(name), "9ebd-busy-6a3e");
        failures += compare_image(name, &image);
    }
    {
        CourseActorFixture f = default_course_actor_fixture();
        f.index_0b7e = 0x8000;
        Image image = course_actor_fixture_image(0x80, &f);
        snprintf(name, sizeof(name), "9ebd-hidden-0b7e-after-store");
        failures += compare_image(name, &image);
    }
    static const int y_values[] = { -25, -24, 0, 279, 280 };
    for (unsigned i = 0; i < sizeof(y_values) / sizeof(y_values[0]); ++i) {
        CourseActorFixture f = default_course_actor_fixture();
        f.screen_y = (uint16_t)y_values[i];
        Image image = course_actor_fixture_image(0x80, &f);
        snprintf(name, sizeof(name), "9ebd-y-%d", y_values[i]);
        failures += compare_image(name, &image);
    }
    static const int x_values[] = { -25, -24, 0, 295, 296 };
    for (unsigned i = 0; i < sizeof(x_values) / sizeof(x_values[0]); ++i) {
        CourseActorFixture f = default_course_actor_fixture();
        f.screen_x = (uint16_t)x_values[i];
        Image image = course_actor_fixture_image(0x80, &f);
        snprintf(name, sizeof(name), "9ebd-x-%d", x_values[i]);
        failures += compare_image(name, &image);
    }
    return failures;
}

static int test_unsupported_width_fallbacks(void) {
    int failures = 0;
    char name[64];

    struct {
        const char *label;
        uint16_t target;
        int long_call;
        uint16_t a, x, y, slot;
    } cases[] = {
        { "fallback-e55a", 0xe55a, 1, 0, 0, 0, 4 },
        { "fallback-e55e", 0xe55e, 1, 0, 0, 0, 4 },
        { "fallback-e5a2", 0xe5a2, 1, 0, 0, 0, 4 },
        { "fallback-e5a6", 0xe5a6, 1, 0, 0, 0, 4 },
        { "fallback-e5e2", 0xe5e2, 1, 0, 0, 0, 4 },
        { "fallback-e60b", 0xe60b, 1, 3, 10, 10, 0 },
        { "fallback-e635", 0xe635, 1, 3, 10, 10, 0 },
        { "fallback-9e8e", 0x9e8e, 0, 3, 4, 0, 0 },
        { "fallback-9ebd", 0x9ebd, 1, 0, 8, 0, 0 },
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        Image image = base_image();
        put_call(&image, cases[i].long_call, 0x80, cases[i].target);
        image.regs.a = cases[i].a;
        image.regs.x = cases[i].x;
        image.regs.y = cases[i].y;
        image.regs.p = CPU_P_I | CPU_P_D; /* decimal clear is required */
        Machine *m = &image.machine;
        set_dp_word(m, 0, 0xd2, 4);
        set_dp_word(m, 0, 0xc0, 0x145d);
        write_mem_word(m, 0x7e, 0x5d9c + 4, 1);
        write_mem_word(m, 0x7e, 0x5e1c + 4, 0x0100);
        write_mem_word(m, 0x7e, 0x5e9c + 4, 3);
        write_mem_word(m, 0x7e, 0x5f1c + 4, 100);
        write_mem_word(m, 0x7e, 0x5f9c + 4, 100);
        write_mem_word(m, 0x7e, 0x009e, 0x0089);
        write_mem_word(m, 0x89, 0x0102, 0x143f);
        write_mem_word(m, 0x7e, 0x0b1e + 4, 3);
        write_mem_word(m, 0x7e, 0x08de + 4, 100);
        write_mem_word(m, 0x7e, 0x08fe + 4, 100);
        set_dp_word(m, 0, 0xdc, 0x0100);
        set_dp_word(m, 0, 0xde, 0x0089);
        write_mem_word(m, 0x7e, 0x087e + cases[i].x, 0);
        write_mem_word(m, 0x7e, 0x6a3e + cases[i].x, 0);
        write_mem_word(m, 0x7e, 0x0b7e + cases[i].x, 1);
        write_mem_word(m, 0x7e, 0x0b9e + cases[i].x, 0x0100);
        write_mem_word(m, 0x7e, 0x0bbe + cases[i].x, 0x0089);
        snprintf(name, sizeof(name), "%s", cases[i].label);
        failures += compare_image(name, &image);
    }
    return failures;
}

static int test_deadline_and_hdma_guards(void) {
    int failures = 0;
    /* Direct call to a representative culling helper with a deadline armed
     * inside the first instruction charges: it must yield at an exact original
     * instruction PC (bank-qualified) rather than returning normally. */
    Machine machine;
    memset(&machine, 0, sizeof(machine));
    CpuState cpu;
    memset(&cpu, 0, sizeof(cpu));
    cpu.ram = machine.wram;
    cpu.S = 0x1ffc;
    cpu.D = 0;
    cpu.DB = 0x7e;
    cpu.PB = 0x80;
    cpu.P = 0x04;
    cpu_p_to_mirrors(&cpu);
    set_dp_word(&machine, 0, 0xd2, 4);
    write_mem_word(&machine, 0x7e, 0x5d9c + 4, 1);
    write_mem_word(&machine, 0x7e, 0x5e1c + 4, 0x0100);
    write_mem_word(&machine, 0x7e, 0x5e9c + 4, 3);
    write_mem_word(&machine, 0x7e, 0x5f1c + 4, 100);
    write_mem_word(&machine, 0x7e, 0x5f9c + 4, 100);
    write_mem_word(&machine, 0x7e, 0x0086, 0);
    write_mem_word(&machine, 0x7e, 0x0088, 0);
    write_mem_word(&machine, 0x7e, 0x009e, 0x0089);
    write_mem_word(&machine, 0x89, 0x0102, 0x143f);
    g_bus_machine = &machine;
    g_observer_outcome = NULL;
    g_test_yield_pc = 0;
    g_test_master_deadline = 1;
    RecompReturn r = KdcHleSpriteDrawWorldCull(&cpu);
    g_test_master_deadline = 0;
    if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE ||
        g_test_yield_pc != 0x80e560u) {
        printf("FAIL deadline-world-cull result=%d resume=%06X\n", (int)r,
               g_test_yield_pc);
        failures++;
    } else {
        printf("PASS %-30s resume=%06X\n", "deadline-world-cull", g_test_yield_pc);
    }

    memset(&machine, 0, sizeof(machine));
    memset(&cpu, 0, sizeof(cpu));
    cpu.ram = machine.wram;
    cpu.S = 0x1ffc;
    cpu.DB = 0x7e;
    cpu.PB = 0x80;
    cpu.P = 0x04;
    cpu_p_to_mirrors(&cpu);
    set_dp_word(&machine, 0, 0xd2, 4);
    write_mem_word(&machine, 0x7e, 0x609c + 4, 0xffff);
    write_mem_word(&machine, 0x7e, 0x629c + 4, 1);
    write_mem_word(&machine, 0x7e, 0x5f9c + 4, 100);
    write_mem_word(&machine, 0x7e, 0x619c + 4, 0);
    write_mem_word(&machine, 0x7e, 0x601c + 4, 0);
    write_mem_word(&machine, 0x7e, 0x621c + 4, 0);
    write_mem_word(&machine, 0x7e, 0x5f1c + 4, 100);
    write_mem_word(&machine, 0x7e, 0x611c + 4, 0);
    g_bus_machine = &machine;
    g_observer_outcome = NULL;
    g_test_yield_pc = 0;
    g_test_master_deadline = 1;
    r = KdcHleSpritePositionUpdate(&cpu);
    g_test_master_deadline = 0;
    if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE ||
        g_test_yield_pc != 0x80e5e4u) {
        printf("FAIL deadline-position-update result=%d resume=%06X\n", (int)r,
               g_test_yield_pc);
        failures++;
    } else {
        printf("PASS %-30s resume=%06X\n", "deadline-position-update",
               g_test_yield_pc);
    }

    /* HDMA event within the first instruction's master-clock span: the
     * helper services it without falling back to the interpreter. */
    memset(&machine, 0, sizeof(machine));
    memset(&cpu, 0, sizeof(cpu));
    memset(&g_test_snes, 0, sizeof(g_test_snes));
    cpu.ram = machine.wram;
    cpu.S = 0x1ffc;
    cpu.DB = 0x7e;
    cpu.PB = 0x80;
    cpu.P = 0x04;
    cpu_p_to_mirrors(&cpu);
    set_dp_word(&machine, 0, 0xd2, 4);
    write_mem_word(&machine, 0x7e, 0x08de + 4, 100);
    write_mem_word(&machine, 0x7e, 0x08fe + 4, 100);
    g_bus_machine = &machine;
    g_observer_outcome = NULL;
    g_hdma_services = 0;
    g_test_last_hdma = UINT64_MAX;
    g_snes = &g_test_snes;
    g_test_snes.vPos = 100;
    g_test_snes.hPos = 1106 - 2; /* event = base + 2 clocks */
    g_test_last_hdma = UINT64_MAX;
    r = KdcHleSpriteDrawScreenCull(&cpu);
    g_snes = NULL;
    g_bus_machine = NULL;
    if (r != RECOMP_RETURN_NORMAL || g_hdma_services < 1) {
        printf("FAIL hdma-service-e5a6 result=%d services=%u\n", (int)r,
               g_hdma_services);
        failures++;
    } else {
        printf("PASS %-30s services=%u\n", "hdma-service-e5a6",
               g_hdma_services);
    }
    return failures;
}

static int compare_image_memsel(const char *name, const Image *image, int memsel) {
    g_memsel = (uint8_t)memsel;
    int failures = compare_image(name, image);
    g_memsel = 0;
    return failures;
}

static uint32_t next_rng(uint32_t *state) {
    *state = *state * 1664525u + 1013904223u;
    return *state;
}

static uint8_t random_flags(uint32_t *state) {
    uint32_t r = next_rng(state);
    uint8_t p = CPU_P_I;
    if (r & 1) p |= CPU_P_C;
    if (r & 2) p |= CPU_P_V;
    if (r & 4) p |= CPU_P_N;
    if (r & 8) p |= CPU_P_Z;
    return p;
}

static int test_random_sweep(void) {
    int failures = 0;
    uint32_t rng = 0x207c0111u;
    char name[64];

    for (unsigned i = 0; i < 16; ++i) {
        TaskFixture f = default_task_fixture();
        uint32_t r = next_rng(&rng);
        f.db = (r & 1) ? 0x7f : 0x7e;
        f.d = (r & 2) ? 0x1e00 : ((r & 4) ? 0x0100 : 0);
        f.slot = (uint16_t)(((r >> 4) & 0x3f) * 2);
        f.animation = (r & 0x100) ? (uint16_t)(0x8000 | (r & 0x7fff))
                                  : (uint16_t)((r >> 9) & 0xff);
        f.bucket = (uint16_t)((r >> 17) % 10);
        f.layout = (uint16_t)(r >> 8);
        f.layout_bank = 0x89;
        f.table_base = (uint16_t)(0x0100 + ((r >> 3) & 0x600));
        f.cam_x = (uint16_t)next_rng(&rng);
        f.cam_y = (uint16_t)next_rng(&rng);
        int dx = (int)(next_rng(&rng) % 520) - 130;
        int dy = (int)(next_rng(&rng) % 520) - 130;
        f.world_x = (uint16_t)(f.cam_x + dx);
        f.world_y = (uint16_t)(f.cam_y + dy);
        Image image = task_fixture_image((i & 1) ? 0xe55e : 0xe5a6,
                                         (i & 2) ? 0x00 : 0x80, &f);
        image.regs.p = random_flags(&rng);
        snprintf(name, sizeof(name), "random-cull-%02u", i);
        failures += compare_image_memsel(name, &image, (i % 4) == 0);
    }
    for (unsigned i = 0; i < 8; ++i) {
        TaskFixture f = default_task_fixture();
        uint32_t r = next_rng(&rng);
        f.db = (r & 1) ? 0x7f : 0x7e;
        f.d = (r & 2) ? 0x1e00 : 0x0100;
        f.slot = (uint16_t)(((r >> 4) & 0x3f) * 2);
        f.animation = (uint16_t)((r >> 8) & 0x7fff);
        f.bucket = (uint16_t)((r >> 20) % 10);
        f.layout = (uint16_t)(r >> 8);
        f.layout_bank = 0x89;
        f.table_base = 0x0900;
        f.cam_x = (uint16_t)next_rng(&rng);
        f.cam_y = (uint16_t)next_rng(&rng);
        f.world_x = (uint16_t)(f.cam_x + ((int)(next_rng(&rng) % 400) - 60));
        f.world_y = (uint16_t)(f.cam_y + ((int)(next_rng(&rng) % 400) - 60));
        Image image = task_fixture_image((i & 1) ? 0xe55a : 0xe5a2,
                                         (i & 2) ? 0x00 : 0x80, &f);
        Machine *m = &image.machine;
        write_mem_word(m, f.db, (uint16_t)(0x609c + f.slot),
                       (uint16_t)next_rng(&rng));
        write_mem_word(m, f.db, (uint16_t)(0x629c + f.slot),
                       (uint16_t)next_rng(&rng));
        write_mem_word(m, f.db, (uint16_t)(0x619c + f.slot),
                       (uint16_t)next_rng(&rng));
        write_mem_word(m, f.db, (uint16_t)(0x601c + f.slot),
                       (uint16_t)next_rng(&rng));
        write_mem_word(m, f.db, (uint16_t)(0x621c + f.slot),
                       (uint16_t)next_rng(&rng));
        write_mem_word(m, f.db, (uint16_t)(0x611c + f.slot),
                       (uint16_t)next_rng(&rng));
        image.regs.p = random_flags(&rng);
        snprintf(name, sizeof(name), "random-draw-full-%02u", i);
        failures += compare_image_memsel(name, &image, (i % 2) == 0);
    }
    for (unsigned i = 0; i < 16; ++i) {
        Image image = base_image();
        uint32_t r = next_rng(&rng);
        image.regs.db = (r & 1) ? 0x7f : 0x7e;
        image.regs.dp = (r & 2) ? 0x0100 : ((r & 4) ? 0x1e00 : 0);
        image.regs.p = random_flags(&rng);
        uint16_t slot = (uint16_t)(((r >> 4) & 0x3f) * 2);
        put_call(&image, 1, (r & 8) ? 0x00 : 0x80, 0xe5e2);
        Machine *m = &image.machine;
        set_dp_word(m, image.regs.dp, 0xd2, slot);
        static const uint16_t fields[] = {
            0x5f1c, 0x601c, 0x611c, 0x621c, 0x5f9c, 0x609c, 0x619c, 0x629c
        };
        for (unsigned k = 0; k < sizeof(fields) / sizeof(fields[0]); ++k)
            write_mem_word(m, image.regs.db, (uint16_t)(fields[k] + slot),
                           (uint16_t)next_rng(&rng));
        snprintf(name, sizeof(name), "random-position-%02u", i);
        failures += compare_image_memsel(name, &image, (i % 4) == 0);
    }
    for (unsigned i = 0; i < 16; ++i) {
        SubmitFixture f = default_submit_fixture();
        uint32_t r = next_rng(&rng);
        f.db = (r & 1) ? 0x7f : 0x7e;
        f.d = (r & 2) ? 0x1e00 : 0x0120;
        f.bucket = (uint16_t)((r >> 4) % 10);
        f.layout = (uint16_t)(r >> 8);
        f.cam_x = (uint16_t)next_rng(&rng);
        f.cam_y = (uint16_t)next_rng(&rng);
        int dx = (int)(next_rng(&rng) % 420) - 90;
        int dy = (int)(next_rng(&rng) % 420) - 90;
        f.x = (uint16_t)(f.cam_x + dx);
        f.y = (uint16_t)(f.cam_y + dy);
        Image image = submit_fixture_image((i & 1) ? 0xe60b : 0xe635,
                                           (i & 2) ? 0x00 : 0x80, &f);
        if ((i & 1) == 0) {
            /* Screen-coordinate helper does not subtract the camera. */
            image.regs.x = (uint16_t)dx;
            image.regs.y = (uint16_t)dy;
        }
        image.regs.p = random_flags(&rng);
        snprintf(name, sizeof(name), "random-submit-%02u", i);
        failures += compare_image_memsel(name, &image, (i % 4) == 0);
    }
    for (unsigned i = 0; i < 16; ++i) {
        ActorFixture f = default_actor_fixture();
        uint32_t r = next_rng(&rng);
        f.db = (r & 1) ? 0x7f : 0x7e;
        f.d = (r & 2) ? 0x1e00 : 0x0100;
        f.slot_x = (uint16_t)((r >> 4) & 0x1f);
        f.bucket = (uint16_t)((r >> 9) % 10);
        f.input_a = (uint16_t)((r >> 12) & 0x1ff);
        f.pointer_low = 0x0800;
        f.pointer_bank = (r & 0x20000) ? 0x89
                         : ((r & 0x40000) ? 0x7f : 0x7e);
        f.layout = (uint16_t)((r >> 3) ^ i);
        f.screen_x = (uint16_t)((int)(next_rng(&rng) % 420) - 90);
        f.screen_y = (uint16_t)((int)(next_rng(&rng) % 420) - 90);
        Image image = actor_fixture_image((r & 0x80000) ? 0x00 : 0x80, &f);
        image.regs.p = random_flags(&rng);
        snprintf(name, sizeof(name), "random-actor-%02u", i);
        failures += compare_image_memsel(name, &image, (i % 4) == 0);
    }
    for (unsigned i = 0; i < 16; ++i) {
        CourseActorFixture f = default_course_actor_fixture();
        uint32_t r = next_rng(&rng);
        f.db = (r & 1) ? 0x7f : 0x7e;
        f.d = (r & 2) ? 0x1e00 : 0x0100;
        f.slot_x = (uint16_t)((r >> 4) & 0x1f);
        f.hidden_087e = (r & 0x100) ? 0x8000 : (uint16_t)r;
        f.busy_6a3e = (r & 0x200) ? (uint16_t)(r | 1) : 0;
        f.bucket = (uint16_t)((r >> 12) % 10);
        f.index_0b7e = (r & 0x400) ? (uint16_t)(0x8000 | (r & 0xff))
                                   : (uint16_t)((r >> 16) & 0x1ff);
        f.pointer_low = 0x0800;
        uint8_t pointer_bank =
            (r & 0x80000) ? 0x89 : ((r & 0x100000) ? 0x7f : 0x7e);
        f.pointer_high_word =
            (uint16_t)(pointer_bank | ((r & 0xff) << 8));
        f.layout = (uint16_t)((r >> 5) ^ i);
        f.screen_x = (uint16_t)((int)(next_rng(&rng) % 420) - 90);
        f.screen_y = (uint16_t)((int)(next_rng(&rng) % 420) - 90);
        Image image = course_actor_fixture_image((r & 0x200000) ? 0x00 : 0x80,
                                                 &f);
        image.regs.p = random_flags(&rng);
        snprintf(name, sizeof(name), "random-course-actor-%02u", i);
        failures += compare_image_memsel(name, &image, (i % 4) == 0);
    }
    return failures;
}

static int deadline_entry_case(const char *name, RecompReturn (*fn)(CpuState *),
                               uint8_t frame_size, const Image *image,
                               uint32_t expected_resume) {
    Machine machine = image->machine;
    g_bus_machine = &machine;
    g_observer_outcome = NULL;
    CpuState cpu;
    memset(&cpu, 0, sizeof(cpu));
    cpu.ram = machine.wram;
    cpu.S = (uint16_t)(0x2000u - frame_size);
    cpu.A = image->regs.a;
    cpu.X = image->regs.x;
    cpu.Y = image->regs.y;
    cpu.D = image->regs.dp;
    cpu.DB = image->regs.db;
    cpu.PB = 0x80;
    cpu.P = image->regs.p;
    cpu.emulation = image->regs.emulation ? 1 : 0;
    cpu_p_to_mirrors(&cpu);
    g_test_yield_pc = 0;
    g_test_master_deadline = 1;
    RecompReturn r = fn(&cpu);
    g_test_master_deadline = 0;
    g_bus_machine = NULL;
    if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE ||
        g_test_yield_pc != expected_resume) {
        printf("FAIL %-30s result=%d resume=%06X expected=%06X\n",
               name, (int)r, g_test_yield_pc, expected_resume);
        return 1;
    }
    printf("PASS %-30s resume=%06X\n", name, g_test_yield_pc);
    return 0;
}

static int test_deadline_yield_pcs(void) {
    int failures = 0;
    TaskFixture tf = default_task_fixture();
    tf.world_x = 100;
    tf.world_y = 60;
    tf.cam_x = 10;
    tf.cam_y = 10;
    Image world = task_fixture_image(0xe55a, 0x80, &tf);
    failures += deadline_entry_case("deadline-e55a", KdcHleSpriteDrawWorld, 3,
                                    &world, 0x80e5e2u);
    Image world_cull = task_fixture_image(0xe55e, 0x80, &tf);
    failures += deadline_entry_case("deadline-e55e", KdcHleSpriteDrawWorldCull,
                                    3, &world_cull, 0x80e560u);
    Image screen = task_fixture_image(0xe5a2, 0x80, &tf);
    failures += deadline_entry_case("deadline-e5a2", KdcHleSpriteDrawScreen, 3,
                                    &screen, 0x80e5e2u);
    Image screen_cull = task_fixture_image(0xe5a6, 0x80, &tf);
    failures += deadline_entry_case("deadline-e5a6", KdcHleSpriteDrawScreenCull,
                                    3, &screen_cull, 0x80e5a8u);
    Image position = base_image();
    put_call(&position, 1, 0x80, 0xe5e2);
    set_dp_word(&position.machine, 0, 0xd2, 4);
    failures += deadline_entry_case("deadline-e5e2", KdcHleSpritePositionUpdate,
                                    3, &position, 0x80e5e4u);
    SubmitFixture sf = default_submit_fixture();
    Image submit_world = submit_fixture_image(0xe60b, 0x80, &sf);
    failures += deadline_entry_case("deadline-e60b", KdcHleSpriteSubmitWorld, 3,
                                    &submit_world, 0x80e60du);
    Image submit_screen = submit_fixture_image(0xe635, 0x80, &sf);
    failures += deadline_entry_case("deadline-e635", KdcHleSpriteSubmitScreen,
                                    3, &submit_screen, 0x80e637u);
    ActorFixture af = default_actor_fixture();
    Image actor = actor_fixture_image(0x80, &af);
    failures += deadline_entry_case("deadline-9e8e", KdcHleActorSpriteSubmit, 2,
                                    &actor, 0x809e8fu);
    CourseActorFixture cf = default_course_actor_fixture();
    Image course_actor = course_actor_fixture_image(0x80, &cf);
    failures += deadline_entry_case("deadline-9ebd", KdcHleCourseActorSubmit, 3,
                                    &course_actor, 0x809ec0u);
    return failures;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s <usa-rom>\n", argv[0]);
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

    int failures = 0;
    failures += test_world_and_screen_cull();
    failures += test_position_update();
    failures += test_submit_helpers();
    failures += test_actor_sprite();
    failures += test_course_actor();
    failures += test_unsupported_width_fallbacks();
    failures += test_random_sweep();
    failures += test_deadline_yield_pcs();
    failures += test_deadline_and_hdma_guards();
    if (failures) {
        printf("RESULT: FAIL (%d failing checks)\n", failures);
        return 1;
    }
    printf("RESULT: PASS\n");
    return 0;
}

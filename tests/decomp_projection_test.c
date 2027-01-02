#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "beam_frame_driver.h"
#include "cpu_state.h"
#include "snes/interp816.h"
#include "decomp_projection.h"
#include "snes/snes.h"

#define WRAM_SIZE 0x20000u
#define ROM_SIZE 0x100000u

typedef struct Harness {
    uint8_t wram[WRAM_SIZE];
    CpuState cpu;
    uint8_t hw_multiplicand;
    uint8_t hw_multiplier;
    uint16_t hw_product;
    int16_t m7matrix[4];
    uint8_t m7prev;
    uint64_t access_count;
    uint64_t access_master;
    unsigned projection_observations;
} Harness;

static uint8_t g_rom[ROM_SIZE];
static Harness *g_bus;
uint8_t g_memsel = 1;
Snes *g_snes = NULL;
static uint64_t g_test_master_deadline;
static uint32_t g_test_yield_pc;
static unsigned g_hdma_services;
static uint64_t g_test_next_hdma_event = UINT64_MAX;
static Snes g_test_snes;

uint32_t snes_master_clocks_until_line(const Snes *snes, uint32_t line) {
    (void)snes; (void)line;
    return 0;
}

uint32_t snes_master_clocks_until_irq(const Snes *snes) {
    (void)snes;
    return 0;
}

/* Not modeled here. decomp_guest_units_test.c runs these entries with refresh. */
void snes_refresh_charge(void) {}
/* No DRAM refresh here, so no quiet window either. */
void snes_refresh_state_get(uint64_t *phase, uint64_t *upto) { *phase = 0; *upto = UINT64_MAX; }
uint64_t g_apu_last_sync_master;
void RtlApuLock(void) {}
void RtlApuUnlock(void) {}
void rtl_sync_apu_to_cpu_locked(void) {}

void snes_sync_master_clock(Snes *snes, uint64_t master_clock) {
    if (snes) snes->beamMasterLast = master_clock;
}

uint64_t snes_beam_frame_driver_get_hdma_event(void) {
    return g_test_next_hdma_event;
}

uint64_t snes_beam_frame_driver_next_hdma_event(bool *init) {
    *init = false;
    return g_test_next_hdma_event;
}

void snes_beam_frame_driver_set_hdma_event(uint64_t event) {
    g_test_next_hdma_event = event;
}

void snes_beam_frame_driver_service_hdma_event(bool init, uint64_t event) {
    (void)init; (void)event;
    ++g_hdma_services;
    snes_beam_frame_driver_set_hdma_event(UINT64_MAX);
}
SnesBeamSlot snes_beam_frame_driver_continue_past_slot(bool init, uint64_t event) {
    (void)init; (void)event;
    return SNES_BEAM_SLOT_REFUSED;
}
uint64_t snes_beam_frame_driver_quiet_until(void) { return 0; }

int interp_bridge_in_lle_scheduler(void) {
    return 1;
}

int interp_bridge_has_direct_paired_bounce(void) {
    return 0;
}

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

static int rom_offset(uint8_t bank, uint16_t addr, uint32_t *out) {
    uint8_t canonical = bank & 0x7f;
    if (addr < 0x8000 && canonical < 0x40) return 0;
    if (canonical >= 0x70) return 0;
    *out = ((uint32_t)canonical << 15) | (addr & 0x7fff);
    return 1;
}

static uint32_t harness_region_speed(uint32_t adr) {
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

uint32_t cpu_region_speed(uint32_t adr) {
    return harness_region_speed(adr);
}

static int is_mmio(uint8_t bank, uint16_t addr) {
    return (bank <= 0x3f || (bank >= 0x80 && bank <= 0xbf)) &&
           addr >= 0x2000 && addr < 0x6000;
}

static void harness_note_access(Harness *h, uint32_t adr) {
    h->access_count++;
    h->access_master += harness_region_speed(adr);
}

static int32_t mode7_product(const Harness *h) {
    return (int32_t)h->m7matrix[0] * (h->m7matrix[1] >> 8);
}

static uint8_t bus_read(Harness *h, uint32_t adr) {
    harness_note_access(h, adr);
    uint8_t bank = (uint8_t)(adr >> 16);
    uint16_t addr = (uint16_t)adr;
    int32_t woff = cpu_wram_offset(bank, addr);
    uint8_t value;
    if (woff >= 0) {
        value = h->wram[woff];
    } else if (is_mmio(bank, addr)) {
        if (addr >= 0x2134 && addr <= 0x2136) {
            int32_t product = mode7_product(h);
            value = (uint8_t)(product >> (8 * (addr - 0x2134)));
        } else if (addr == 0x4216) {
            value = (uint8_t)h->hw_product;
        } else if (addr == 0x4217) {
            value = (uint8_t)(h->hw_product >> 8);
        } else {
            value = h->cpu.open_bus;
        }
    } else {
        uint32_t roff;
        if (rom_offset(bank, addr, &roff)) value = g_rom[roff & 0xfffff];
        else value = h->cpu.open_bus;
    }
    h->cpu.open_bus = value;
    return value;
}

static void bus_write(Harness *h, uint32_t adr, uint8_t value) {
    harness_note_access(h, adr);
    uint8_t bank = (uint8_t)(adr >> 16);
    uint16_t addr = (uint16_t)adr;
    h->cpu.open_bus = value;
    int32_t woff = cpu_wram_offset(bank, addr);
    if (woff >= 0) {
        h->wram[woff] = value;
        return;
    }
    if (!is_mmio(bank, addr)) return;
    if (addr >= 0x211b && addr <= 0x211e) {
        h->m7matrix[addr - 0x211b] = (int16_t)(((uint16_t)value << 8) | h->m7prev);
        h->m7prev = value;
    } else if (addr == 0x4202) {
        h->hw_multiplicand = value;
    } else if (addr == 0x4203) {
        h->hw_multiplier = value;
        h->hw_product = (uint16_t)(h->hw_multiplicand * h->hw_multiplier);
    }
}

static uint8_t interp_read(void *mem, uint32_t adr) {
    return bus_read((Harness *)mem, adr);
}

static void interp_write(void *mem, uint32_t adr, uint8_t value) {
    bus_write((Harness *)mem, adr, value);
}

uint8_t cpu_read8(CpuState *cpu, uint8_t bank, uint16_t addr) {
    (void)cpu;
    return bus_read(g_bus, ((uint32_t)bank << 16) | addr);
}

uint16_t cpu_read16(CpuState *cpu, uint8_t bank, uint16_t addr) {
    uint8_t lo = cpu_read8(cpu, bank, addr);
    uint8_t hi = cpu_read8(cpu, bank, (uint16_t)(addr + 1));
    return (uint16_t)(lo | ((uint16_t)hi << 8));
}

uint32_t cpu_read24(CpuState *cpu, uint8_t bank, uint16_t addr) {
    uint32_t lo = cpu_read8(cpu, bank, addr);
    uint32_t mid = cpu_read8(cpu, bank, (uint16_t)(addr + 1));
    uint32_t hi = cpu_read8(cpu, bank, (uint16_t)(addr + 2));
    return lo | (mid << 8) | (hi << 16);
}

void cpu_write8(CpuState *cpu, uint8_t bank, uint16_t addr, uint8_t value) {
    (void)cpu;
    bus_write(g_bus, ((uint32_t)bank << 16) | addr, value);
}

void cpu_write16(CpuState *cpu, uint8_t bank, uint16_t addr, uint16_t value) {
    cpu_write8(cpu, bank, addr, (uint8_t)value);
    cpu_write8(cpu, bank, (uint16_t)(addr + 1), (uint8_t)(value >> 8));
}

uint8_t cpu_read8_paced(CpuState *cpu, uint8_t bank, uint16_t addr) {
    cpu->master_cycles += cpu_region_speed(((uint32_t)bank << 16) | addr);
    return cpu_read8(cpu, bank, addr);
}

uint16_t cpu_read16_paced(CpuState *cpu, uint8_t bank, uint16_t addr) {
    cpu->master_cycles += cpu_region_speed(((uint32_t)bank << 16) | addr) +
        cpu_region_speed(((uint32_t)bank << 16) | (uint16_t)(addr + 1));
    return cpu_read16(cpu, bank, addr);
}

void cpu_write8_paced(CpuState *cpu, uint8_t bank, uint16_t addr, uint8_t value) {
    cpu->master_cycles += cpu_region_speed(((uint32_t)bank << 16) | addr);
    cpu_write8(cpu, bank, addr, value);
}

void cpu_write16_paced(CpuState *cpu, uint8_t bank, uint16_t addr, uint16_t value) {
    cpu->master_cycles += cpu_region_speed(((uint32_t)bank << 16) | addr) +
        cpu_region_speed(((uint32_t)bank << 16) | (uint16_t)(addr + 1));
    cpu_write16(cpu, bank, addr, value);
}

void KdcObserveProjection(const CpuState *cpu, uint32_t pc) {
    (void)cpu;
    if ((pc & 0x7fffffu) == 0x01a5ccu) g_bus->projection_observations++;
}

static void fill_wram(Harness *h) {
    uint32_t x = 0x20408142u;
    for (size_t i = 0; i < sizeof(h->wram); i++) {
        x = x * 1664525u + 1013904223u;
        h->wram[i] = (uint8_t)(x >> 24);
    }
}

static void harness_init(Harness *h) {
    memset(h, 0, sizeof(*h));
    fill_wram(h);
    memset(&h->cpu, 0, sizeof(h->cpu));
    h->cpu.ram = h->wram;
    h->cpu.S = 0x1fff;
    h->cpu.D = 0;
    h->cpu.DB = 0x7e;
    h->cpu.PB = 0x81;
    h->cpu.P = 0x04;
    cpu_p_to_mirrors(&h->cpu);
    h->m7matrix[0] = 0x1234;
    h->m7matrix[1] = (int16_t)0x8842;
    h->m7prev = 0x77;
    h->hw_multiplicand = 0x31;
    h->hw_multiplier = 0x52;
    h->hw_product = 0x1234;
    g_bus = h;
}

static void write16_wram(Harness *h, uint32_t off, uint16_t value) {
    h->wram[off & 0x1ffff] = (uint8_t)value;
    h->wram[(off + 1) & 0x1ffff] = (uint8_t)(value >> 8);
}

static void write_abs16(Harness *h, uint8_t bank, uint16_t addr, uint16_t value) {
    int32_t off = cpu_wram_offset(bank, addr);
    if (off >= 0) write16_wram(h, (uint32_t)off, value);
}

static void write_abs8(Harness *h, uint8_t bank, uint16_t addr, uint8_t value) {
    int32_t off = cpu_wram_offset(bank, addr);
    if (off >= 0) h->wram[off] = value;
}

static uint16_t rom_read16(uint8_t bank, uint16_t addr) {
    uint32_t roff;
    if (!rom_offset(bank, addr, &roff)) return 0;
    return (uint16_t)(g_rom[roff & 0xfffff] | ((uint16_t)g_rom[(roff + 1) & 0xfffff] << 8));
}

static uint16_t push_frame(CpuState *cpu, int frame_size) {
    if (frame_size == 3) {
        cpu_write8(cpu, 0, cpu->S, cpu->PB); cpu->S--;
        cpu_write8(cpu, 0, cpu->S, 0xc2); cpu->S--;
        cpu_write8(cpu, 0, cpu->S, 0xc4); cpu->S--;
    } else {
        cpu_write8(cpu, 0, cpu->S, 0xc2); cpu->S--;
        cpu_write8(cpu, 0, cpu->S, 0xc4); cpu->S--;
    }
    cpu->host_return_valid = (uint8_t)frame_size;
    return cpu->S;
}

static void interp_from_cpu(Interp816 *out, Harness *h, uint8_t bank, uint16_t pc) {
    memset(out, 0, sizeof(*out));
    out->mem = h;
    out->read = interp_read;
    out->write = interp_write;
    out->a = h->cpu.A;
    out->x = h->cpu.X;
    out->y = h->cpu.Y;
    out->sp = h->cpu.S;
    out->dp = h->cpu.D;
    out->db = h->cpu.DB;
    out->k = bank;
    out->pc = pc;
    interp816_setFlags(out, h->cpu.P);
    out->e = h->cpu.emulation != 0;
}

static void cpu_from_interp(CpuState *out, const Interp816 *in) {
    out->A = in->a;
    out->X = in->x;
    out->Y = in->y;
    out->S = in->sp;
    out->D = in->dp;
    out->DB = in->db;
    out->PB = in->k;
    out->P = interp816_getFlags((Interp816 *)in);
    cpu_p_to_mirrors(out);
}

static uint64_t master_estimate(uint64_t cycles, uint64_t access_count, uint64_t access_master) {
    uint64_t internal = cycles > access_count ? cycles - access_count : 0;
    return access_master + internal * 6;
}

typedef struct RunResult {
    uint64_t cycles;
    int completed;
} RunResult;

static RunResult execute_original(Harness *h, uint8_t bank, uint16_t pc,
                                  uint16_t done_s) {
    uint64_t prior_cycles = h->cpu.cycles;
    uint64_t prior_master = h->cpu.master_cycles;
    uint64_t prior_access_count = h->access_count;
    uint64_t prior_access_master = h->access_master;
    Interp816 core;
    interp_from_cpu(&core, h, bank, pc);
    RunResult result = {0, 0};
    for (int steps = 0; steps < 20000; steps++) {
        if ((core.k & 0x7f) == 0x01 && core.pc == 0xa5cc)
            h->projection_observations++;
        result.cycles += (uint64_t)interp816_runOpcode(&core);
        if (core.sp == done_s) {
            result.completed = 1;
            break;
        }
    }
    cpu_from_interp(&h->cpu, &core);
    h->cpu.cycles = prior_cycles + result.cycles;
    h->cpu.master_cycles = prior_master + master_estimate(
        result.cycles, h->access_count - prior_access_count,
        h->access_master - prior_access_master);
    return result;
}

static RunResult run_original(Harness *h, uint8_t bank, uint16_t pc,
                              uint16_t entry_s, int frame_size) {
    h->access_count = 0;
    h->access_master = 0;
    h->cpu.cycles = 0;
    h->cpu.master_cycles = 0;
    return execute_original(h, bank, pc, (uint16_t)(entry_s + frame_size));
}

RecompReturn interp_tier_run_call_frame(CpuState *cpu, uint32_t target_pc24,
                                        uint32_t source_pc24, uint8_t frame_size,
                                        uint32_t *return_pc24) {
    (void)source_pc24;
    if (return_pc24) *return_pc24 = 0;
    Harness *h = g_bus;
    uint16_t done_s = (uint16_t)(cpu->S + frame_size);
    (void)execute_original(h, (uint8_t)(target_pc24 >> 16), (uint16_t)target_pc24,
                           done_s);
    return RECOMP_RETURN_NORMAL;
}

static void print_state_diff(const char *name, const CpuState *want, const CpuState *got) {
    if (want->A != got->A) printf("%s A want=%04X got=%04X\n", name, want->A, got->A);
    if (want->X != got->X) printf("%s X want=%04X got=%04X\n", name, want->X, got->X);
    if (want->Y != got->Y) printf("%s Y want=%04X got=%04X\n", name, want->Y, got->Y);
    if (want->S != got->S) printf("%s S want=%04X got=%04X\n", name, want->S, got->S);
    if (want->D != got->D) printf("%s D want=%04X got=%04X\n", name, want->D, got->D);
    if (want->DB != got->DB) printf("%s DB want=%02X got=%02X\n", name, want->DB, got->DB);
    if (want->P != got->P) printf("%s P want=%02X got=%02X\n", name, want->P, got->P);
}

static int compare_pair(const char *name, const Harness *oracle, const Harness *replacement) {
    int ok = 1;
    unsigned diffs = 0;
    for (uint32_t i = 0; i < WRAM_SIZE; i++) {
        if (oracle->wram[i] != replacement->wram[i]) {
            if (diffs < 8) printf("%s memory [%05X %02X!=%02X]\n", name, i,
                                  oracle->wram[i], replacement->wram[i]);
            diffs++;
        }
    }
    if (diffs) {
        printf("%s memory diffs=%u\n", name, diffs);
        ok = 0;
    }
    CpuState want = oracle->cpu;
    CpuState got = replacement->cpu;
    if (want.A != got.A || want.X != got.X || want.Y != got.Y ||
        want.S != got.S || want.D != got.D || want.DB != got.DB || want.P != got.P) {
        print_state_diff(name, &want, &got);
        ok = 0;
    }
    if (want.open_bus != got.open_bus) {
        printf("%s open-bus want=%02X got=%02X\n", name, want.open_bus, got.open_bus);
        ok = 0;
    }
    if (want.cycles != got.cycles || want.master_cycles != got.master_cycles) {
        printf("%s timing want=(%llu,%llu) got=(%llu,%llu)\n", name,
               (unsigned long long)want.cycles, (unsigned long long)want.master_cycles,
               (unsigned long long)got.cycles, (unsigned long long)got.master_cycles);
        ok = 0;
    }
    if (oracle->hw_multiplicand != replacement->hw_multiplicand ||
        oracle->hw_multiplier != replacement->hw_multiplier ||
        oracle->hw_product != replacement->hw_product) {
        printf("%s hw-mult want=(%02X,%02X,%04X) got=(%02X,%02X,%04X)\n", name,
               oracle->hw_multiplicand, oracle->hw_multiplier, oracle->hw_product,
               replacement->hw_multiplicand, replacement->hw_multiplier, replacement->hw_product);
        ok = 0;
    }
    for (unsigned i = 0; i < 4; i++) {
        if (oracle->m7matrix[i] != replacement->m7matrix[i]) {
            printf("%s m7[%u] want=%04X got=%04X\n", name, i,
                   (uint16_t)oracle->m7matrix[i], (uint16_t)replacement->m7matrix[i]);
            ok = 0;
        }
    }
    if (oracle->m7prev != replacement->m7prev) {
        printf("%s m7prev want=%02X got=%02X\n", name, oracle->m7prev, replacement->m7prev);
        ok = 0;
    }
    if (oracle->projection_observations != replacement->projection_observations) {
        printf("%s projection observer want=%u got=%u\n", name,
               oracle->projection_observations, replacement->projection_observations);
        ok = 0;
    }
    return ok;
}

typedef struct ProjectionCase {
    const char *name;
    uint16_t u_low, u_int, v_low, v_int, z_low, z_int;
    uint16_t origin_x, origin_y_base, origin_z;
    uint16_t d9d2;
    uint16_t d;
    uint8_t db, pb;
    uint8_t memsel;
} ProjectionCase;

static void setup_projection(Harness *h, const ProjectionCase *tc) {
    write16_wram(h, (uint16_t)(tc->d + 0x40), tc->u_low);
    write16_wram(h, (uint16_t)(tc->d + 0x42), tc->u_int);
    write16_wram(h, (uint16_t)(tc->d + 0x44), tc->v_low);
    write16_wram(h, (uint16_t)(tc->d + 0x46), tc->v_int);
    write16_wram(h, (uint16_t)(tc->d + 0x48), tc->z_low);
    write16_wram(h, (uint16_t)(tc->d + 0x4a), tc->z_int);
    write_abs16(h, tc->db, 0x8b9a, tc->origin_y_base);
    write_abs16(h, tc->db, 0x8b9c, tc->origin_x);
    write_abs16(h, tc->db, 0x8b9e, tc->origin_z);
    write_abs16(h, tc->db, 0xd9d2, tc->d9d2);
    h->cpu.D = tc->d;
    h->cpu.DB = tc->db;
    h->cpu.PB = tc->pb;
}

static void set_projection_entry_state(Harness *h, const ProjectionCase *tc) {
    h->cpu.A = (uint16_t)(0xbeaf ^ tc->u_low);
    h->cpu.X = (uint16_t)(0x1357 ^ tc->v_low);
    h->cpu.Y = (uint16_t)(0x2468 ^ tc->z_low);
    uint8_t entry_p = CPU_P_I;
    if (tc->u_low & 1) entry_p |= CPU_P_C;
    if (tc->u_int & 1) entry_p |= CPU_P_V;
    if (tc->v_int & 1) entry_p |= CPU_P_N;
    if (tc->z_int & 1) entry_p |= CPU_P_Z;
    h->cpu.P = entry_p;
    cpu_p_to_mirrors(&h->cpu);
}

static int run_projection_case(const ProjectionCase *tc) {
    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    setup_projection(&oracle, tc);
    setup_projection(&replacement, tc);
    set_projection_entry_state(&oracle, tc);
    set_projection_entry_state(&replacement, tc);
    g_memsel = tc->memsel;

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 3);
    oracle.access_count = 0;
    oracle.access_master = 0;
    RunResult rr = run_original(&oracle, tc->pb, 0xa4c6, entry_s, 3);
    if (!rr.completed) {
        printf("projection %s oracle did not return\n", tc->name);
        return 0;
    }

    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    replacement.access_count = 0;
    replacement.access_master = 0;
    push_frame(&replacement.cpu, 3);
    replacement.cpu.cycles = 0;
    replacement.cpu.master_cycles = 0;
    KdcHleProjectPosition(&replacement.cpu);

    char name[96];
    snprintf(name, sizeof(name), "projection %s", tc->name);
    return compare_pair(name, &oracle, &replacement);
}

static int test_projection(void) {
    static const ProjectionCase cases[] = {
        {"positive-z", 0x1234, 0x0003, 0xabcd, 0x0004, 0x2000, 0x0002, 0x0100, 0x0080, 0x0010, 0, 0, 0x7e, 0x81, 1},
        {"negative-z", 0x8001, 0x0005, 0x4000, 0x0002, 0xe000, 0x0081, 0x0030, 0x00c0, 0x0020, 0, 0, 0x7e, 0x81, 1},
        {"zero-z-carry", 0xffff, 0x0001, 0xffff, 0x0001, 0x0000, 0x0000, 0xfff0, 0x0000, 0x0008, 0, 0, 0x7e, 0x81, 1},
        {"signed-coordinates", 0x6000, 0xfffc, 0xa000, 0x0008, 0x7f00, 0x0001, 0x8000, 0x7000, 0xffe0, 0, 0, 0x7e, 0x81, 1},
        {"nonzero-dp", 0x1357, 0x0007, 0x2468, 0x0006, 0xc000, 0x0083, 0x0100, 0x0080, 0x0010, 0, 0x0120, 0x7e, 0x81, 1},
        {"bank7f-db", 0x7777, 0x0002, 0x1111, 0x0009, 0x3000, 0x0004, 0x0100, 0x0080, 0x0010, 0, 0, 0x7f, 0x81, 1},
        {"mirror-slowrom", 0x0001, 0x0002, 0x0003, 0x0004, 0x5000, 0x0001, 0x0020, 0x0040, 0x0060, 0, 0, 0x7e, 0x01, 0},
    };
    int ok = 1;
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
        if (!run_projection_case(&cases[i])) ok = 0;
    uint32_t seed = 0x81a4c6f5u;
    char sweep_name[32];
    for (unsigned i = 0; i < 24; i++) {
        seed = seed * 1664525u + 1013904223u;
        uint16_t u_low = (uint16_t)(seed >> 16);
        seed = seed * 1664525u + 1013904223u;
        uint16_t u_int = (uint16_t)(seed >> 16);
        seed = seed * 1664525u + 1013904223u;
        uint16_t v_low = (uint16_t)(seed >> 16);
        seed = seed * 1664525u + 1013904223u;
        uint16_t v_int = (uint16_t)(seed >> 16);
        seed = seed * 1664525u + 1013904223u;
        uint16_t z_low = (uint16_t)(seed >> 16);
        seed = seed * 1664525u + 1013904223u;
        uint16_t z_int = (uint16_t)(seed >> 16);
        seed = seed * 1664525u + 1013904223u;
        uint16_t origin_x = (uint16_t)(seed >> 16);
        seed = seed * 1664525u + 1013904223u;
        uint16_t origin_y = (uint16_t)(seed >> 16);
        seed = seed * 1664525u + 1013904223u;
        uint16_t origin_z = (uint16_t)(seed >> 16);
        seed = seed * 1664525u + 1013904223u;
        uint16_t d9d2 = (uint16_t)(seed >> 16);
        static const uint16_t dps[] = {0, 1, 0x0100, 0xffff};
        snprintf(sweep_name, sizeof(sweep_name), "deterministic-sweep-%02u", i);
        ProjectionCase sweep = {
            sweep_name, u_low, u_int, v_low, v_int, z_low, z_int,
            origin_x, origin_y, origin_z, d9d2, dps[i & 3],
            (i & 8) ? 0x7f : 0x7e, (i & 4) ? 0x01 : 0x81,
            (uint8_t)((i & 2) != 0)
        };
        if (!run_projection_case(&sweep)) ok = 0;
    }
    g_memsel = 1;
    return ok;
}

typedef struct OcclusionCase {
    const char *name;
    uint32_t x, y, z;
    uint16_t shape;
    uint8_t state;
    uint8_t cell;
    uint16_t player;
    uint16_t dp;
    uint8_t db;
} OcclusionCase;

static void set_position(Harness *h, uint8_t bank, uint32_t x, uint32_t y, uint32_t z) {
    write_abs16(h, bank, 0xd9f0, (uint16_t)x);
    write_abs16(h, bank, 0xd9f2, (uint16_t)(x >> 16));
    write_abs16(h, bank, 0xd9f4, (uint16_t)y);
    write_abs16(h, bank, 0xd9f6, (uint16_t)(y >> 16));
    write_abs16(h, bank, 0xd9f8, (uint16_t)z);
    write_abs16(h, bank, 0xd9fa, (uint16_t)(z >> 16));
}

static uint32_t z_from_base(unsigned elevation, int high_delta, int low_delta) {
    uint16_t index = (uint16_t)((elevation + 1) * 2);
    uint16_t low = rom_read16(0x88, (uint16_t)(0x8000 + index));
    uint16_t high = rom_read16(0x88, (uint16_t)(0x80c8 + index));
    return ((uint32_t)(uint16_t)(high + high_delta) << 16) |
           (uint16_t)(low + low_delta);
}

static void install_occlusion_stream(Harness *h, uint8_t bank, uint16_t table_index,
                                     const uint8_t *records, unsigned record_count) {
    if (!records) {
        write_abs16(h, bank, (uint16_t)(0xa3b2 + table_index), 0xffff);
        return;
    }
    write_abs16(h, bank, (uint16_t)(0xa3b2 + table_index), 0x0100);
    uint32_t base = 0xa3b2 + 0x0100;
    memset(h->wram + base, 0, 1 + record_count * 5);
    h->wram[base] = (uint8_t)record_count;
    memcpy(h->wram + base + 1, records, record_count * 5);
}

static void setup_occlusion(Harness *h, const OcclusionCase *tc,
                            const uint8_t *records, unsigned record_count, uint32_t z) {
    uint8_t bank = tc->db ? tc->db : 0x7e;
    set_position(h, bank, tc->x, tc->y, z);
    write_abs16(h, bank, 0xd9fe, tc->shape);
    write_abs16(h, bank, 0x8b94, 32);
    write_abs16(h, bank, 0x180b, tc->player);
    uint16_t xint = (uint16_t)(tc->x >> 16);
    uint16_t yint = (uint16_t)(tc->y >> 16);
    unsigned carry = ((uint32_t)(uint16_t)tc->x + (uint16_t)tc->y) > 0xffffu;
    uint16_t table_index = (uint16_t)((xint + yint + carry) * 2);
    install_occlusion_stream(h, bank, table_index, records, record_count);
    write_abs8(h, bank, (uint16_t)(0x7390 + tc->cell), 2);
    h->cpu.PB = 0x82;
    h->cpu.DB = bank;
    h->cpu.D = tc->dp;
}

static void set_occlusion_entry_state(Harness *h, const OcclusionCase *tc, uint32_t z) {
    h->cpu.A = (uint16_t)(0xa5c3 ^ (uint16_t)tc->x);
    h->cpu.X = (uint16_t)(0x5a96 ^ (uint16_t)tc->y);
    h->cpu.Y = (uint16_t)(0x3c69 ^ (uint16_t)z);
    uint8_t entry_p = CPU_P_I;
    if (tc->x & 1) entry_p |= CPU_P_C;
    if (tc->y & 1) entry_p |= CPU_P_V;
    if (z & 1) entry_p |= CPU_P_N;
    if (tc->shape & 1) entry_p |= CPU_P_Z;
    h->cpu.P = entry_p;
    cpu_p_to_mirrors(&h->cpu);
}

static int run_occlusion_case(const OcclusionCase *tc, const uint8_t *records,
                              unsigned record_count, uint32_t z) {
    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    setup_occlusion(&oracle, tc, records, record_count, z);
    setup_occlusion(&replacement, tc, records, record_count, z);
    set_occlusion_entry_state(&oracle, tc, z);
    set_occlusion_entry_state(&replacement, tc, z);

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, 0x82, 0xf4fd, entry_s, 3);
    if (!rr.completed) {
        printf("occlusion %s oracle did not return\n", tc->name);
        return 0;
    }

    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    replacement.access_count = 0;
    replacement.access_master = 0;
    push_frame(&replacement.cpu, 3);
    replacement.cpu.cycles = 0;
    replacement.cpu.master_cycles = 0;
    KdcHleTerrainOcclusionClassify(&replacement.cpu);

    char name[96];
    snprintf(name, sizeof(name), "occlusion %s", tc->name);
    return compare_pair(name, &oracle, &replacement);
}

static int test_occlusion(void) {
    static const uint8_t one_record[] = {
        0x02, 0x06, 0x07, 0x09, 0x00,
    };
    static const uint8_t two_records[] = {
        0x04, 0x06, 0x05, 0x09, 0x00,
        0x02, 0x06, 0x07, 0x09, 0x00,
    };
    static const uint8_t no_match[] = {
        0x04, 0x06, 0x07, 0x09, 0x00,
    };
    int ok = 1;
    uint32_t z_visible_high = z_from_base(2, 1, 0);
    uint32_t z_occluded_high = z_from_base(2, -1, 0);
    uint32_t z_visible_equal = z_from_base(2, 0, 1);
    uint32_t z_occluded_equal = z_from_base(2, 0, 0);

    OcclusionCase base = {"visible-high", 0x00030000, 0x00040000, 0, 0, 7, 9, 0, 0, 0};
    if (!run_occlusion_case(&base, one_record, 1, z_visible_high)) ok = 0;
    base.name = "occluded-high";
    if (!run_occlusion_case(&base, one_record, 1, z_occluded_high)) ok = 0;
    base.name = "visible-equal-low";
    if (!run_occlusion_case(&base, one_record, 1, z_visible_equal)) ok = 0;
    base.name = "occluded-equal";
    if (!run_occlusion_case(&base, one_record, 1, z_occluded_equal)) ok = 0;
    base.name = "second-record";
    if (!run_occlusion_case(&base, two_records, 2, z_occluded_equal)) ok = 0;
    base.name = "count-exhausted";
    if (!run_occlusion_case(&base, no_match, 1, z_occluded_equal)) ok = 0;
    base.name = "negative-table-entry";
    if (!run_occlusion_case(&base, NULL, 0, z_occluded_equal)) ok = 0;
    base.name = "player-two";
    base.player = 2;
    if (!run_occlusion_case(&base, one_record, 1, z_occluded_equal)) ok = 0;
    base.player = 0;

    OcclusionCase special = base;
    special.name = "shape-nonzero-skips";
    special.shape = 3;
    if (!run_occlusion_case(&special, one_record, 1, z_occluded_equal)) ok = 0;
    special.name = "negative-z-class-one";
    special.shape = 0;
    if (!run_occlusion_case(&special, one_record, 1, 0x80010000u)) ok = 0;
    special.name = "out-of-range-class-one";
    special.y = 0x00200000;
    if (!run_occlusion_case(&special, one_record, 1, z_occluded_equal)) ok = 0;
    special.name = "negative-y-finishes";
    special.y = 0xffff0000u;
    if (!run_occlusion_case(&special, one_record, 1, z_occluded_equal)) ok = 0;
    special.name = "negative-x-class-one";
    special.x = 0xfffe0000u;
    special.y = 0x00040000u;
    if (!run_occlusion_case(&special, one_record, 1, z_occluded_equal)) ok = 0;

    static const uint8_t min_equal_record[] = {
        0x03, 0x06, 0x07, 0x09, 0x00,
    };
    base.name = "scan-min-inclusive";
    if (!run_occlusion_case(&base, min_equal_record, 1, z_occluded_equal)) ok = 0;
    static const uint8_t max_equal_record[] = {
        0x02, 0x03, 0x07, 0x09, 0x00,
    };
    base.name = "scan-max-exclusive";
    if (!run_occlusion_case(&base, max_equal_record, 1, z_occluded_equal)) ok = 0;
    static const uint8_t signed_min_record[] = {
        0xf0, 0x20, 0x07, 0x09, 0x00,
    };
    base.name = "scan-signed-min-quirk";
    if (!run_occlusion_case(&base, signed_min_record, 1, z_occluded_equal)) ok = 0;
    static const uint8_t high_cell_index_record[] = {
        0x02, 0x06, 0x07, 0x09, 0x01,
    };
    base.name = "cell-index-high-byte";
    if (!run_occlusion_case(&base, high_cell_index_record, 1, z_occluded_equal)) ok = 0;
    base.name = "nonzero-direct-page";
    base.dp = 0x0100;
    if (!run_occlusion_case(&base, one_record, 1, z_occluded_equal)) ok = 0;
    base.dp = 0;
    base.name = "bank7f-db";
    base.db = 0x7f;
    if (!run_occlusion_case(&base, one_record, 1, z_occluded_equal)) ok = 0;
    base.db = 0;

    OcclusionCase fractional = base;
    fractional.name = "fractional-carry-table-index";
    fractional.x = 0x0003ffffu;
    fractional.y = 0x00040001u;
    static const uint8_t carry_record[] = {
        0x02, 0x06, 0x07, 0x09, 0x00,
    };
    if (!run_occlusion_case(&fractional, carry_record, 1, z_occluded_equal)) ok = 0;
    return ok;
}

typedef int (*GuardSetup)(Harness *);

static int projection_deadline_yield_case(void) {
    ProjectionCase tc = {"deadline", 0x1234, 0x0003, 0xabcd, 0x0004,
                         0x2000, 0x0002, 0x0100, 0x0080, 0x0010,
                         0, 0, 0x7e, 0x81, 1};
    Harness h;
    harness_init(&h);
    setup_projection(&h, &tc);
    g_bus = &h;
    push_frame(&h.cpu, 3);
    g_test_master_deadline = 1;
    g_test_yield_pc = 0;
    RecompReturn r = KdcHleProjectPosition(&h.cpu);
    g_test_master_deadline = 0;
    if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE || g_test_yield_pc != 0x81a4c8u) {
        printf("projection-deadline-yield r=%d pc=%06X\n", (int)r, g_test_yield_pc);
        return 1;
    }
    return 0;
}

static int occlusion_deadline_yield_case(void) {
    static const uint8_t record[] = {0x02, 0x06, 0x07, 0x09, 0x00};
    OcclusionCase tc = {"deadline", 0x00030000, 0x00040000, 0, 0, 7, 9, 0, 0, 0};
    Harness h;
    harness_init(&h);
    setup_occlusion(&h, &tc, record, 1, 0x00010000u);
    g_bus = &h;
    push_frame(&h.cpu, 3);
    g_test_master_deadline = 1;
    g_test_yield_pc = 0;
    RecompReturn r = KdcHleTerrainOcclusionClassify(&h.cpu);
    g_test_master_deadline = 0;
    if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE || g_test_yield_pc != 0x82f500u) {
        printf("occlusion-deadline-yield r=%d pc=%06X\n", (int)r, g_test_yield_pc);
        return 1;
    }
    return 0;
}

static int projection_observer_deadline_case(void) {
    ProjectionCase tc = {"observer-deadline", 0x1234, 0x0003, 0xabcd, 0x0004,
                         0x2000, 0x0002, 0x0100, 0x0080, 0x0010,
                         0, 0, 0x7e, 0x81, 1};
    Harness h;
    harness_init(&h);
    setup_projection(&h, &tc);
    g_bus = &h;
    push_frame(&h.cpu, 3);
    g_test_master_deadline = 2462;
    g_test_yield_pc = 0;
    RecompReturn r = KdcHleProjectPosition(&h.cpu);
    g_test_master_deadline = 0;
    if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE ||
        g_test_yield_pc != 0x81a5ccu || h.projection_observations != 0) {
        printf("projection-observer-deadline r=%d pc=%06X observations=%u\n",
               (int)r, g_test_yield_pc, h.projection_observations);
        return 1;
    }
    return 0;
}

static int projection_hdma_service_case(void) {
    ProjectionCase tc = {"hdma", 0x1234, 0x0003, 0xabcd, 0x0004,
                         0x2000, 0x0002, 0x0100, 0x0080, 0x0010,
                         0, 0, 0x7e, 0x81, 1};
    Harness h;
    harness_init(&h);
    setup_projection(&h, &tc);
    g_bus = &h;
    push_frame(&h.cpu, 3);
    memset(&g_test_snes, 0, sizeof(g_test_snes));
    g_snes = &g_test_snes;
    g_hdma_services = 0;
    snes_beam_frame_driver_set_hdma_event(1);
    RecompReturn r = KdcHleProjectPosition(&h.cpu);
    g_snes = NULL;
    if (r != RECOMP_RETURN_NORMAL || g_hdma_services != 1) {
        printf("projection-hdma-service r=%d services=%u\n", (int)r, g_hdma_services);
        return 1;
    }
    return 0;
}

static int test_execution_guards(void) {
    int failures = 0;
    failures += projection_deadline_yield_case();
    failures += occlusion_deadline_yield_case();
    failures += projection_observer_deadline_case();
    failures += projection_hdma_service_case();
    return failures == 0;
}

static int test_projection_resume_composition(void) {
    ProjectionCase tc = {"resume-composition", 0x1234, 0x0003, 0xabcd, 0x0004,
                         0x2000, 0x0002, 0x0100, 0x0080, 0x0010,
                         0, 0, 0x7e, 0x81, 1};
    Harness oracle;
    harness_init(&oracle);
    setup_projection(&oracle, &tc);
    set_projection_entry_state(&oracle, &tc);
    g_memsel = tc.memsel;
    g_bus = &oracle;
    uint16_t oracle_entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, tc.pb, 0xa4c6, oracle_entry_s, 3);
    if (!rr.completed) {
        printf("projection resume-composition oracle did not return\n");
        return 0;
    }

    unsigned resumes = 0;
    uint64_t deadline = 1;
    for (unsigned step = 0; step < 180; step++) {
        Harness partial;
        harness_init(&partial);
        setup_projection(&partial, &tc);
        set_projection_entry_state(&partial, &tc);
        g_bus = &partial;
        uint16_t entry_s = push_frame(&partial.cpu, 3);
        g_test_master_deadline = deadline;
        g_test_yield_pc = 0;
        RecompReturn r = KdcHleProjectPosition(&partial.cpu);
        g_test_master_deadline = 0;
        if (r == RECOMP_RETURN_NORMAL)
            break;
        if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE || !g_test_yield_pc) {
            printf("projection resume-composition bad yield r=%d pc=%06X\n",
                   (int)r, g_test_yield_pc);
            return 0;
        }
        uint32_t resume_pc = g_test_yield_pc;
        uint64_t boundary_master = partial.cpu.master_cycles;
        RunResult cont = execute_original(&partial, (uint8_t)(resume_pc >> 16),
                                          (uint16_t)resume_pc,
                                          (uint16_t)(entry_s + 3));
        if (!cont.completed) {
            printf("projection resume-composition continuation did not return pc=%06X\n",
                   resume_pc);
            return 0;
        }
        char name[128];
        snprintf(name, sizeof(name), "projection resume-composition pc=%06X", resume_pc);
        if (!compare_pair(name, &oracle, &partial))
            return 0;
        resumes++;
        deadline = boundary_master + 1;
    }
    g_memsel = 1;
    if (resumes < 80) {
        printf("projection resume-composition only covered %u resumes\n", resumes);
        return 0;
    }
    return 1;
}

static int test_occlusion_resume_composition(void) {
    static const uint8_t record[] = {0x02, 0x06, 0x07, 0x09, 0x00};
    OcclusionCase tc = {"resume-composition", 0x00030000, 0x00040000, 0, 0, 7, 9, 0, 0, 0};
    uint32_t z = z_from_base(2, 0, 0);
    Harness oracle;
    harness_init(&oracle);
    setup_occlusion(&oracle, &tc, record, 1, z);
    set_occlusion_entry_state(&oracle, &tc, z);
    g_bus = &oracle;
    uint16_t oracle_entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, 0x82, 0xf4fd, oracle_entry_s, 3);
    if (!rr.completed) {
        printf("occlusion resume-composition oracle did not return\n");
        return 0;
    }

    unsigned resumes = 0;
    uint64_t deadline = 1;
    for (unsigned step = 0; step < 140; step++) {
        Harness partial;
        harness_init(&partial);
        setup_occlusion(&partial, &tc, record, 1, z);
        set_occlusion_entry_state(&partial, &tc, z);
        g_bus = &partial;
        uint16_t entry_s = push_frame(&partial.cpu, 3);
        g_test_master_deadline = deadline;
        g_test_yield_pc = 0;
        RecompReturn r = KdcHleTerrainOcclusionClassify(&partial.cpu);
        g_test_master_deadline = 0;
        if (r == RECOMP_RETURN_NORMAL)
            break;
        if (r != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE || !g_test_yield_pc) {
            printf("occlusion resume-composition bad yield r=%d pc=%06X\n",
                   (int)r, g_test_yield_pc);
            return 0;
        }
        uint32_t resume_pc = g_test_yield_pc;
        uint64_t boundary_master = partial.cpu.master_cycles;
        RunResult cont = execute_original(&partial, (uint8_t)(resume_pc >> 16),
                                          (uint16_t)resume_pc,
                                          (uint16_t)(entry_s + 3));
        if (!cont.completed) {
            printf("occlusion resume-composition continuation did not return pc=%06X\n",
                   resume_pc);
            return 0;
        }
        char name[128];
        snprintf(name, sizeof(name), "occlusion resume-composition pc=%06X", resume_pc);
        if (!compare_pair(name, &oracle, &partial))
            return 0;
        resumes++;
        deadline = boundary_master + 1;
    }
    if (resumes < 45) {
        printf("occlusion resume-composition only covered %u resumes\n", resumes);
        return 0;
    }
    return 1;
}

static int test_unsupported_width_delegates(void) {
    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    ProjectionCase tc = {"unused", 0x1234, 0x0003, 0xabcd, 0x0004,
                         0x2000, 0x0002, 0x0100, 0x0080, 0x0010,
                         0, 0, 0x7e, 0x81, 1};
    setup_projection(&oracle, &tc);
    setup_projection(&replacement, &tc);
    oracle.cpu.P = replacement.cpu.P = CPU_P_I | CPU_P_M;
    cpu_p_to_mirrors(&oracle.cpu);
    cpu_p_to_mirrors(&replacement.cpu);

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, 0x81, 0xa4c6, entry_s, 3);
    if (!rr.completed) {
        printf("width delegation oracle did not return\n");
        return 0;
    }
    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    replacement.access_count = 0;
    replacement.access_master = 0;
    push_frame(&replacement.cpu, 3);
    replacement.cpu.cycles = 0;
    replacement.cpu.master_cycles = 0;
    KdcHleProjectPosition(&replacement.cpu);
    return compare_pair("width delegation", &oracle, &replacement);
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s rom\n", argv[0]);
        return 2;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) {
        perror(argv[1]);
        return 2;
    }
    if (fread(g_rom, 1, ROM_SIZE, f) != ROM_SIZE) {
        fprintf(stderr, "short ROM\n");
        fclose(f);
        return 2;
    }
    fclose(f);
    int ok = 1;
    if (!test_projection()) ok = 0;
    if (!test_occlusion()) ok = 0;
    if (!test_execution_guards()) ok = 0;
    if (!test_projection_resume_composition()) ok = 0;
    if (!test_occlusion_resume_composition()) ok = 0;
    if (!test_unsupported_width_delegates()) ok = 0;
    if (!ok) return 1;
    printf("projection/occlusion replacement oracle passed\n");
    return 0;
}

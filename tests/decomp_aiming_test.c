#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "cpu_state.h"
#include "snes/interp816.h"
#include "decomp_aiming.h"

typedef struct Harness {
    uint8_t wram[0x20000];
    CpuState cpu;
    uint8_t hw_multiplicand;
    uint8_t hw_multiplier;
    uint16_t hw_product;
    uint16_t hw_dividend;
    uint8_t hw_divisor;
    uint16_t hw_quotient;
    uint16_t m7a;
    uint16_t m7b;
    uint8_t m7prev;
    uint64_t access_count;
    uint64_t access_master;
    uint16_t read_count[0x20000];
    uint16_t write_count[0x20000];
} Harness;

static uint8_t g_rom_image[0x100000];

typedef struct RunResult {
    uint64_t cycles;
    uint8_t flags;
    int completed;
    unsigned steps;
    uint32_t recent_pc[32];
    unsigned recent_index;
} RunResult;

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
    if (bank >= 0xc0) return 6;
    if (addr >= 0x8000) {
        if (bank <= 0x3f) return 8;
        return 6;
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

static int g_direct_paired_bounce;
static uint32_t g_last_yield_resume;

int interp_bridge_in_lle_scheduler(void) {
    return g_direct_paired_bounce;
}

int interp_bridge_has_direct_paired_bounce(void) {
    return g_direct_paired_bounce;
}

int interp_bridge_lle_master_deadline_reached(const CpuState *cpu) {
    (void)cpu;
    return 0;
}

RecompReturn interp_bridge_lle_yield_unwind(CpuState *cpu, uint32_t resume_pc24) {
    (void)cpu;
    g_last_yield_resume = resume_pc24;
    return (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE;
}

static void harness_note_access(Harness *h, uint32_t adr) {
    h->access_count++;
    h->access_master += harness_region_speed(adr);
}

static uint8_t bus_read(Harness *h, uint32_t adr) {
    harness_note_access(h, adr);
    uint8_t bank = (uint8_t)(adr >> 16);
    uint16_t addr = (uint16_t)adr;
    int32_t woff = cpu_wram_offset(bank, addr);
    if (woff >= 0) {
        h->read_count[woff]++;
        return h->wram[woff];
    }
    if ((bank <= 0x3f || (bank >= 0x80 && bank <= 0xbf)) &&
        addr >= 0x2134 && addr <= 0x2136) {
        int32_t product = (int16_t)h->m7a * (int8_t)(h->m7b >> 8);
        return (uint8_t)(product >> (8 * (addr - 0x2134)));
    }
    if ((bank <= 0x3f || (bank >= 0x80 && bank <= 0xbf)) &&
        addr >= 0x4000 && addr < 0x6000) {
        if (addr == 0x4214) return (uint8_t)h->hw_quotient;
        if (addr == 0x4215) return (uint8_t)(h->hw_quotient >> 8);
        if (addr == 0x4216) return (uint8_t)h->hw_product;
        if (addr == 0x4217) return (uint8_t)(h->hw_product >> 8);
        return h->cpu.open_bus;
    }
    uint32_t roff;
    if (rom_offset(bank, addr, &roff)) return g_rom_image[roff & 0xfffff];
    return h->cpu.open_bus;
}

static void bus_write(Harness *h, uint32_t adr, uint8_t value) {
    harness_note_access(h, adr);
    uint8_t bank = (uint8_t)(adr >> 16);
    uint16_t addr = (uint16_t)adr;
    int32_t woff = cpu_wram_offset(bank, addr);
    if (woff >= 0) {
        h->write_count[woff]++;
        h->wram[woff] = value;
        return;
    }
    if ((bank <= 0x3f || (bank >= 0x80 && bank <= 0xbf)) &&
        (addr == 0x211b || addr == 0x211c)) {
        uint16_t latched = (uint16_t)(((uint16_t)value << 8) | h->m7prev);
        if (addr == 0x211b) h->m7a = latched;
        else h->m7b = latched;
        h->m7prev = value;
        return;
    }
    if ((bank <= 0x3f || (bank >= 0x80 && bank <= 0xbf)) &&
        addr >= 0x4000 && addr < 0x6000) {
        if (addr == 0x4202) h->hw_multiplicand = value;
        else if (addr == 0x4203) {
            h->hw_multiplier = value;
            h->hw_product = (uint16_t)(h->hw_multiplicand * h->hw_multiplier);
        } else if (addr == 0x4204) {
            h->hw_dividend = (uint16_t)((h->hw_dividend & 0xff00u) | value);
        } else if (addr == 0x4205) {
            h->hw_dividend = (uint16_t)((h->hw_dividend & 0x00ffu) | ((uint16_t)value << 8));
        } else if (addr == 0x4206) {
            h->hw_divisor = value;
            if (!value) {
                h->hw_quotient = 0xffffu;
                h->hw_product = h->hw_dividend;
            } else {
                h->hw_quotient = (uint16_t)(h->hw_dividend / value);
                h->hw_product = (uint16_t)(h->hw_dividend % value);
            }
        }
        return;
    }
}

static uint8_t interp_read(void *mem, uint32_t adr) {
    return bus_read((Harness *)mem, adr);
}

static void interp_write(void *mem, uint32_t adr, uint8_t value) {
    bus_write((Harness *)mem, adr, value);
}

static Harness *g_bus;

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

static void write16(Harness *h, uint16_t addr, uint16_t value) {
    h->wram[addr] = (uint8_t)value;
    h->wram[(uint16_t)(addr + 1)] = (uint8_t)(value >> 8);
}

static void harness_init(Harness *h) {
    memset(h, 0, sizeof(*h));
    memset(&h->cpu, 0, sizeof(h->cpu));
    h->cpu.ram = h->wram;
    h->cpu.S = 0x1fff;
    h->cpu.D = 0x1e00;
    h->cpu.DB = 0x7e;
    h->cpu.PB = 0x81;
    h->cpu.P = 0x04;
    h->cpu.m_flag = 0;
    h->cpu.x_flag = 0;
    h->cpu.emulation = 0;
    h->cpu._flag_I = 1;
    g_bus = h;
}

static void setup_flat_course(Harness *h) {
    memset(h->wram, 0, sizeof(h->wram));
    write16(h, 0x8b90, 144);
    write16(h, 0x8b92, 12);
    write16(h, 0x8b94, 12);
    write16(h, 0xb4b8, 0xffff);
    for (unsigned y = 2; y < 10; ++y) {
        for (unsigned x = 2; x < 10; ++x) {
            unsigned index = y * 12 + x;
            h->wram[0x6b90 + index] = 1;
            h->wram[0x7390 + index] = 2;
        }
    }
}

static void setup_shot(Harness *h, unsigned type, unsigned angle, unsigned power,
                       unsigned spin_x, unsigned spin_y) {
    const char *image_path = getenv("KDC_AIMING_WRAM_IMAGE");
    if (image_path) {
        FILE *image = fopen(image_path, "rb");
        if (!image) {
            perror(image_path);
            exit(2);
        }
        if (fread(h->wram, 1, sizeof(h->wram), image) != sizeof(h->wram)) {
            fputs("WRAM image is not 128 KiB\n", stderr);
            exit(2);
        }
        fclose(image);
    }
    write16(h, 0x1803, 0);
    write16(h, 0xd872, 0);
    write16(h, 0xd9b4, (uint16_t)angle);
    unsigned loft = type ? 30 : 0;
    const char *loft_env = getenv("KDC_AIMING_SCAN_LOFT");
    if (loft_env) loft = (unsigned)strtoul(loft_env, NULL, 0);
    write16(h, 0xd9b6, (uint16_t)loft);
    write16(h, 0xd9b8, (uint16_t)spin_x);
    write16(h, 0xd9ba, (uint16_t)spin_y);
    write16(h, 0x6ad6, (uint16_t)type);
    write16(h, 0x6ad8, type ? 0 : 1);
    write16(h, 0x6b3c, (uint16_t)power);
    const char *bounce_env = getenv("KDC_AIMING_SCAN_BOUNCES");
    if (bounce_env) write16(h, 0x6ace, (uint16_t)strtoul(bounce_env, NULL, 0));
    write16(h, 0x6ae2, 0x8000);
    write16(h, 0x6ae4, 4);
    write16(h, 0x6ae6, 0x8000);
    write16(h, 0x6ae8, 4);
    write16(h, 0x6aea, 0x0f86);
    write16(h, 0x6aec, 1);
    const char *pos_x = getenv("KDC_AIMING_SCAN_POS_X");
    const char *pos_y = getenv("KDC_AIMING_SCAN_POS_Y");
    const char *pos_z = getenv("KDC_AIMING_SCAN_POS_Z");
    if (pos_x) write16(h, 0x6ae4, (uint16_t)strtoul(pos_x, NULL, 0));
    if (pos_y) write16(h, 0x6ae8, (uint16_t)strtoul(pos_y, NULL, 0));
    if (pos_z) write16(h, 0x6aec, (uint16_t)strtoul(pos_z, NULL, 0));
    write16(h, 0xda06, 0x0f86);
    write16(h, 0xda08, 1);
    write16(h, 0xd9fe, 1);
    write16(h, 0xda00, 2);
}

static uint16_t push_frame(CpuState *cpu, int frame_size) {
    if (frame_size == 3) {
        cpu_write8(cpu, 0, cpu->S, 0x81); cpu->S--;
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

static uint64_t harness_master_estimate(const Harness *h, uint64_t cycles) {
    uint64_t internal = cycles > h->access_count ? cycles - h->access_count : 0;
    return h->access_master + internal * 6;
}

static RunResult run_original(Harness *h, uint8_t bank, uint16_t pc,
                              uint16_t entry_s, int frame_size) {
    h->access_count = 0;
    h->access_master = 0;
    Interp816 core;
    interp_from_cpu(&core, h, bank, pc);
    RunResult result = {0, 0, 0, 0, {0}, 0};
    uint16_t done_s = (uint16_t)(entry_s + frame_size);
    static uint64_t profile_cycles[65536];
    static uint32_t profile_counts[65536];
    int profiling = getenv("KDC_AIMING_PC_PROFILE") != NULL;
    uint32_t recent_pc[32];
    unsigned recent_index = 0;
    memset(recent_pc, 0, sizeof(recent_pc));
    if (profiling) {
        memset(profile_cycles, 0, sizeof(profile_cycles));
        memset(profile_counts, 0, sizeof(profile_counts));
    }
    unsigned step_cap = 2000000;
    const char *cap_env = getenv("KDC_AIMING_STOP_STEPS");
    if (cap_env) step_cap = (unsigned)strtoul(cap_env, NULL, 0);
    for (unsigned steps = 0; steps < step_cap; steps++) {
        result.steps = steps + 1;
        uint16_t pc_before = core.pc;
        if (getenv("KDC_AIMING_TRACE_CORE") && core.k == 0x81 && pc_before == 0xaf82) {
            printf("origcore x=%04X y=%04X z=%04X fx=%04X fy=%04X fz=%04X vx=%04X vy=%04X vz=%04X cc=%04X ce=%04X d0=%04X air=%04X da04=%04X da06=%04X da08=%04X da0a=%04X da24=%04X da38=%04X\n",
                   h->wram[0xd9f2] | ((unsigned)h->wram[0xd9f3] << 8),
                   h->wram[0xd9f6] | ((unsigned)h->wram[0xd9f7] << 8),
                   h->wram[0xd9fa] | ((unsigned)h->wram[0xd9fb] << 8),
                   h->wram[0xd9f0] | ((unsigned)h->wram[0xd9f1] << 8),
                   h->wram[0xd9f4] | ((unsigned)h->wram[0xd9f5] << 8),
                   h->wram[0xd9f8] | ((unsigned)h->wram[0xd9f9] << 8),
                   h->wram[0xd9d4] | ((unsigned)h->wram[0xd9d5] << 8),
                   h->wram[0xd9d6] | ((unsigned)h->wram[0xd9d7] << 8),
                   h->wram[0xd9d8] | ((unsigned)h->wram[0xd9d9] << 8),
                   h->wram[0xd9cc] | ((unsigned)h->wram[0xd9cd] << 8),
                   h->wram[0xd9ce] | ((unsigned)h->wram[0xd9cf] << 8),
                   h->wram[0xd9d0] | ((unsigned)h->wram[0xd9d1] << 8),
                   h->wram[0xd9ec] | ((unsigned)h->wram[0xd9ed] << 8),
                   h->wram[0xda04] | ((unsigned)h->wram[0xda05] << 8),
                   h->wram[0xda06] | ((unsigned)h->wram[0xda07] << 8),
                   h->wram[0xda08] | ((unsigned)h->wram[0xda09] << 8),
                   h->wram[0xda0a] | ((unsigned)h->wram[0xda0b] << 8),
                   h->wram[0xda24] | ((unsigned)h->wram[0xda25] << 8),
                   h->wram[0xda38] | ((unsigned)h->wram[0xda39] << 8));
        }
        recent_pc[recent_index++ & 31u] = ((uint32_t)core.k << 16) | pc_before;
        unsigned cost = (unsigned)interp816_runOpcode(&core);
        result.cycles += (uint64_t)cost;
        if (profiling && core.k == 0x81) {
            profile_cycles[pc_before] += cost;
            profile_counts[pc_before]++;
        }
        if (getenv("KDC_AIMING_BREAK_LOOPS") && core.k == 0x82 && core.pc == 0xe2b2 && steps > 100) {
            unsigned same = 1;
            for (unsigned j = 1; j < 32 && j <= steps; j++) {
                if (recent_pc[(recent_index - 1 - j) & 31u] != 0x82e2b2u) break;
                same++;
            }
            if (same >= 8) break;
        }
        if (core.sp == done_s) {
            result.completed = 1;
            break;
        }
    }
    if (profiling) {
        unsigned first = 0xa900, last = 0xae36;
        if (getenv("KDC_AIMING_PC_PROFILE_FULL")) {
            first = 0;
            last = 0x10000;
        }
        for (unsigned pc = first; pc < last; pc++) {
            if (profile_counts[pc]) {
                printf("profile %04X count=%u cycles=%llu\n", pc, profile_counts[pc], (unsigned long long)profile_cycles[pc]);
            }
        }
    }
    result.flags = interp816_getFlags(&core);
    memcpy(result.recent_pc, recent_pc, sizeof(recent_pc));
    result.recent_index = recent_index;
    cpu_from_interp(&h->cpu, &core);
    h->cpu.cycles = result.cycles;
    h->cpu.master_cycles = harness_master_estimate(h, result.cycles);
    return result;
}


static uint64_t g_delegate_cycles[16];
static uint32_t g_delegate_counts[16];
static uint32_t g_delegate_targets[16];

void KdcAimingOriginalCall(CpuState *cpu, uint32_t target_pc24,
                           uint32_t source_pc24, uint16_t return_minus_one,
                           uint8_t frame_size) {
    Harness *h = g_bus;
    uint64_t prior_access_count = h->access_count;
    uint64_t prior_access_master = h->access_master;
    /* A long call frame carries the caller's bank byte, not the callee's:
     * that is what the original JSL pushes and what the RTL reloads into PB. */
    if (frame_size == 3) {
        cpu_write8(cpu, 0, cpu->S, (uint8_t)(source_pc24 >> 16)); cpu->S--;
    }
    if (frame_size != 0) {
        cpu_write8(cpu, 0, cpu->S, (uint8_t)(return_minus_one >> 8)); cpu->S--;
        cpu_write8(cpu, 0, cpu->S, (uint8_t)return_minus_one); cpu->S--;
    } else {
        /* The caller's long frame is already on the stack. */
        frame_size = 3;
    }
    uint16_t entry_s = cpu->S;
    Interp816 core;
    interp_from_cpu(&core, h, (uint8_t)(target_pc24 >> 16), (uint16_t)target_pc24);
    uint64_t cycles = 0;
    int completed = 0;
    uint16_t done_s = (uint16_t)(entry_s + frame_size);
    for (unsigned steps = 0; steps < 500000; steps++) {
        cycles += (uint64_t)interp816_runOpcode(&core);
        if (core.sp == done_s) {
            completed = 1;
            break;
        }
    }
    if (!completed) {
        printf("delegated call %06X did not return\n", (unsigned)target_pc24);
        exit(1);
    }
    int slot = -1;
    for (int i = 0; i < 16; i++) {
        if (g_delegate_targets[i] == target_pc24 && g_delegate_counts[i]) { slot = i; break; }
        if (!g_delegate_counts[i] && slot < 0) slot = i;
    }
    if (slot >= 0) {
        g_delegate_targets[slot] = target_pc24;
        g_delegate_counts[slot]++;
        g_delegate_cycles[slot] += cycles;
    }
    cpu_from_interp(cpu, &core);
    uint64_t access_delta = h->access_count - prior_access_count;
    uint64_t access_master_delta = h->access_master - prior_access_master;
    uint64_t internal = cycles > access_delta ? cycles - access_delta : 0;
    cpu->cycles += cycles;
    cpu->master_cycles += access_master_delta + internal * 6;
}

static int compare_pair(const char *name, const Harness *oracle, const Harness *replacement,
                        uint16_t entry_s) {
    int ok = 1;
    unsigned count_diffs = 0;
    for (uint32_t i = 0; i < 0x20000; i++) {
        if (oracle->read_count[i] != replacement->read_count[i] ||
            oracle->write_count[i] != replacement->write_count[i]) {
            if (count_diffs < 30)
                printf("%s access [%05X r %u!=%u w %u!=%u]\n", name, i,
                       oracle->read_count[i], replacement->read_count[i],
                       oracle->write_count[i], replacement->write_count[i]);
            count_diffs++;
        }
    }
    for (int i = 0; i < 16; i++) {
        if (g_delegate_counts[i]) {
            printf("%s delegate %06X count=%u cycles=%llu\n", name,
                   (unsigned)g_delegate_targets[i], g_delegate_counts[i],
                   (unsigned long long)g_delegate_cycles[i]);
            g_delegate_counts[i] = 0;
            g_delegate_cycles[i] = 0;
            g_delegate_targets[i] = 0;
        }
    }
    printf("%s access diffs=%u\n", name, count_diffs);
    unsigned diffs = 0;
    /* The shallow stack region cannot be compared exactly: the replacement
     * inlines the physics core and several leaf helpers, so it never pushes
     * the original's JSR/JSL frames (or the register saves inside the leaf
     * multiplies) at those addresses.  The original's transient frame bytes
     * remain as residue there after the frames are popped.  Everything deeper
     * than the first inlined frame level *is* compared exactly - delegated
     * helper calls push real frames, so a wrong bank byte or return address
     * in any delegated frame leaves visible residue outside this window.
     * Measured residue after correct framing: 12 bytes at entry_s-12..entry_s-1
     * across all oracle cases; 16 covers that with margin. */
    uint16_t ignore_lo = (uint16_t)(entry_s - 16);
    uint16_t ignore_hi = (uint16_t)(entry_s + 4);
    for (uint32_t i = 0; i < 0x20000; i++) {
        if (i >= ignore_lo && i <= ignore_hi) continue;
        if (oracle->wram[i] != replacement->wram[i]) {
            if (diffs < 12) {
                printf("%s memory [%05X %02X!=%02X]\n", name, i,
                       oracle->wram[i], replacement->wram[i]);
            }
            diffs++;
        }
    }
    if (diffs) {
        printf("%s memory diffs=%u\n", name, diffs);
        ok = 0;
    }
    const CpuState *w = &oracle->cpu, *g = &replacement->cpu;
    if (w->A != g->A || w->X != g->X || w->Y != g->Y || w->S != g->S ||
        w->D != g->D || w->DB != g->DB || w->P != g->P) {
        printf("%s regs want A=%04X X=%04X Y=%04X S=%04X D=%04X DB=%02X P=%02X\n", name,
               w->A, w->X, w->Y, w->S, w->D, w->DB, w->P);
        printf("%s regs got  A=%04X X=%04X Y=%04X S=%04X D=%04X DB=%02X P=%02X\n", name,
               g->A, g->X, g->Y, g->S, g->D, g->DB, g->P);
        ok = 0;
    }
    if (w->cycles != g->cycles || w->master_cycles != g->master_cycles) {
        printf("%s timing want=(%llu,%llu) got=(%llu,%llu)\n", name,
               (unsigned long long)w->cycles, (unsigned long long)w->master_cycles,
               (unsigned long long)g->cycles, (unsigned long long)g->master_cycles);
        if (!getenv("KDC_AIMING_IGNORE_TIMING")) ok = 0;
    }
    if (oracle->hw_product != replacement->hw_product ||
        oracle->hw_quotient != replacement->hw_quotient ||
        oracle->hw_dividend != replacement->hw_dividend ||
        oracle->m7a != replacement->m7a || oracle->m7b != replacement->m7b ||
        oracle->m7prev != replacement->m7prev) {
        printf("%s hardware want product=%04X quotient=%04X dividend=%04X got product=%04X quotient=%04X dividend=%04X\n",
               name, oracle->hw_product, oracle->hw_quotient, oracle->hw_dividend,
               replacement->hw_product, replacement->hw_quotient, replacement->hw_dividend);
        ok = 0;
    }
    return ok;
}

static int run_case(unsigned type, unsigned angle, unsigned power,
                    unsigned spin_x, unsigned spin_y, const char *label) {
    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    setup_flat_course(&oracle);
    setup_flat_course(&replacement);
    setup_shot(&oracle, type, angle, power, spin_x, spin_y);
    setup_shot(&replacement, type, angle, power, spin_x, spin_y);

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, 0x81, 0xa9b8, entry_s, 3);
    if (!rr.completed) {
        printf("%s oracle did not return after %u steps (%llu cycles)\n",
               label, rr.steps, (unsigned long long)rr.cycles);
        printf("%s state tick=%04X type=%04X air=%04X prior=%04X z=%04X%04X vz=%04X vx=%04X vy=%04X contact=%04X terrain=%04X height=%04X%04X power=%04X input=%04X\n",
               label,
               oracle.wram[0xb744] | ((unsigned)oracle.wram[0xb745] << 8),
               oracle.wram[0x6ad6] | ((unsigned)oracle.wram[0x6ad7] << 8),
               oracle.wram[0xd9ec] | ((unsigned)oracle.wram[0xd9ed] << 8),
               oracle.wram[0xda0c] | ((unsigned)oracle.wram[0xda0d] << 8),
               oracle.wram[0xd9fa] | ((unsigned)oracle.wram[0xd9fb] << 8),
               oracle.wram[0xd9f8] | ((unsigned)oracle.wram[0xd9f9] << 8),
               oracle.wram[0xd9d8] | ((unsigned)oracle.wram[0xd9d9] << 8),
               oracle.wram[0xd9d4] | ((unsigned)oracle.wram[0xd9d5] << 8),
               oracle.wram[0xd9d6] | ((unsigned)oracle.wram[0xd9d7] << 8),
               oracle.wram[0x6ac6] | ((unsigned)oracle.wram[0x6ac7] << 8),
               oracle.wram[0xd9fe] | ((unsigned)oracle.wram[0xd9ff] << 8),
               oracle.wram[0xda08] | ((unsigned)oracle.wram[0xda09] << 8),
               oracle.wram[0xda06] | ((unsigned)oracle.wram[0xda07] << 8),
               oracle.wram[0x6adc] | ((unsigned)oracle.wram[0x6add] << 8),
               oracle.wram[0x6b3c] | ((unsigned)oracle.wram[0x6b3d] << 8));
        printf("%s stuckregs A=%04X X=%04X Y=%04X P=%02X\n", label,
               oracle.cpu.A, oracle.cpu.X, oracle.cpu.Y, oracle.cpu.P);
        printf("%s recent", label);
        for (unsigned i = 0; i < 32; i++) printf(" %06X", (unsigned)rr.recent_pc[(rr.recent_index + i) & 31u]);
        printf("\n");
        return 0;
    }

    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    push_frame(&replacement.cpu, 3);
    RecompReturn hr = KdcHleAimingPreview(&replacement.cpu);
    if (hr != RECOMP_RETURN_NORMAL) {
        printf("%s replacement returned nonlocal %u\n", label, (unsigned)hr);
        return 0;
    }
    char name[96];
    snprintf(name, sizeof(name), "aiming %s", label);
    int ok = compare_pair(name, &oracle, &replacement, entry_s);
    printf("%s oracle steps=%u cycles=%llu samples=%u %s\n", label, rr.steps,
           (unsigned long long)rr.cycles,
           oracle.wram[0x6aee] | ((unsigned)oracle.wram[0x6aef] << 8),
           ok ? "match" : "MISMATCH");
    if (getenv("KDC_AIMING_SCAN_STATE")) {
        printf("%s final tick=%04X air=%04X prior=%04X z=%04X%04X vz=%04X vx=%04X vy=%04X contact=%04X terrain=%04X endmark=%04X edges=%04X slots=%04X\n",
               label,
               oracle.wram[0xb744] | ((unsigned)oracle.wram[0xb745] << 8),
               oracle.wram[0xd9ec] | ((unsigned)oracle.wram[0xd9ed] << 8),
               oracle.wram[0xda0c] | ((unsigned)oracle.wram[0xda0d] << 8),
               oracle.wram[0xd9fa] | ((unsigned)oracle.wram[0xd9fb] << 8),
               oracle.wram[0xd9f8] | ((unsigned)oracle.wram[0xd9f9] << 8),
               oracle.wram[0xd9d8] | ((unsigned)oracle.wram[0xd9d9] << 8),
               oracle.wram[0xd9d4] | ((unsigned)oracle.wram[0xd9d5] << 8),
               oracle.wram[0xd9d6] | ((unsigned)oracle.wram[0xd9d7] << 8),
               oracle.wram[0x6ac6] | ((unsigned)oracle.wram[0x6ac7] << 8),
               oracle.wram[0xd9fe] | ((unsigned)oracle.wram[0xd9ff] << 8),
               oracle.wram[0x6ad0] | ((unsigned)oracle.wram[0x6ad1] << 8),
               oracle.wram[0x6ac8] | ((unsigned)oracle.wram[0x6ac9] << 8),
               oracle.wram[0x6aca] | ((unsigned)oracle.wram[0x6acb] << 8));
    }
    if (getenv("KDC_AIMING_SCAN_STATE")) {
        printf("%s statepair oracle/repl x=%04X/%04X y=%04X/%04X z=%04X/%04X vx=%04X/%04X vy=%04X/%04X vz=%04X/%04X da04=%04X/%04X da3a=%04X/%04X\n",
               label,
               oracle.wram[0xd9f2] | ((unsigned)oracle.wram[0xd9f3] << 8), replacement.wram[0xd9f2] | ((unsigned)replacement.wram[0xd9f3] << 8),
               oracle.wram[0xd9f6] | ((unsigned)oracle.wram[0xd9f7] << 8), replacement.wram[0xd9f6] | ((unsigned)replacement.wram[0xd9f7] << 8),
               oracle.wram[0xd9fa] | ((unsigned)oracle.wram[0xd9fb] << 8), replacement.wram[0xd9fa] | ((unsigned)replacement.wram[0xd9fb] << 8),
               oracle.wram[0xd9d4] | ((unsigned)oracle.wram[0xd9d5] << 8), replacement.wram[0xd9d4] | ((unsigned)replacement.wram[0xd9d5] << 8),
               oracle.wram[0xd9d6] | ((unsigned)oracle.wram[0xd9d7] << 8), replacement.wram[0xd9d6] | ((unsigned)replacement.wram[0xd9d7] << 8),
               oracle.wram[0xd9d8] | ((unsigned)oracle.wram[0xd9d9] << 8), replacement.wram[0xd9d8] | ((unsigned)replacement.wram[0xd9d9] << 8),
               oracle.wram[0xda04] | ((unsigned)oracle.wram[0xda05] << 8), replacement.wram[0xda04] | ((unsigned)replacement.wram[0xda05] << 8),
               oracle.wram[0xda3a] | ((unsigned)oracle.wram[0xda3b] << 8), replacement.wram[0xda3a] | ((unsigned)replacement.wram[0xda3b] << 8));
    }
    return ok;
}

static int run_helper_probe(uint32_t target) {
    Harness h;
    harness_init(&h);
    h.cpu.A = (uint16_t)strtoul((getenv("KDC_AIMING_HELPER_A") ? getenv("KDC_AIMING_HELPER_A") : "0"), NULL, 0);
    h.cpu.X = (uint16_t)strtoul((getenv("KDC_AIMING_HELPER_X") ? getenv("KDC_AIMING_HELPER_X") : "0"), NULL, 0);
    h.cpu.Y = (uint16_t)strtoul((getenv("KDC_AIMING_HELPER_Y") ? getenv("KDC_AIMING_HELPER_Y") : "0"), NULL, 0);
    uint16_t entry_s = push_frame(&h.cpu, 3);
    RunResult r = run_original(&h, (uint8_t)(target >> 16), (uint16_t)target, entry_s, 3);
    printf("helper done=%u steps=%u cycles=%llu A=%04X X=%04X Y=%04X w389e=%04X w38a0=%04X prod=%04X quot=%04X div=%04X\n",
           r.completed, r.steps, (unsigned long long)r.cycles, h.cpu.A, h.cpu.X, h.cpu.Y,
           h.wram[0x389e] | ((unsigned)h.wram[0x389f] << 8),
           h.wram[0x38a0] | ((unsigned)h.wram[0x38a1] << 8),
           h.hw_product, h.hw_quotient, h.hw_dividend);
    return r.completed ? 0 : 1;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s <rom>\n", argv[0]);
        return 2;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) {
        perror(argv[1]);
        return 2;
    }
    size_t size = fread(g_rom_image, 1, sizeof(g_rom_image), f);
    fclose(f);
    if (size != sizeof(g_rom_image)) {
        fprintf(stderr, "unexpected ROM size %u\n", (unsigned)size);
        return 2;
    }

    const char *helper = getenv("KDC_AIMING_HELPER");
    if (helper) return run_helper_probe((uint32_t)strtoul(helper, NULL, 0));

    const char *scan_type = getenv("KDC_AIMING_SCAN_TYPE");
    if (scan_type) {
        unsigned type = (unsigned)strtoul(scan_type, NULL, 0);
        unsigned angle = (unsigned)strtoul(getenv("KDC_AIMING_SCAN_ANGLE"), NULL, 0);
        unsigned power = (unsigned)strtoul(getenv("KDC_AIMING_SCAN_POWER"), NULL, 0);
        unsigned spin_x = (unsigned)strtoul(getenv("KDC_AIMING_SCAN_SPIN_X"), NULL, 0);
        unsigned spin_y = (unsigned)strtoul(getenv("KDC_AIMING_SCAN_SPIN_Y"), NULL, 0);
        return run_case(type, angle, power, spin_x, spin_y, "scan") ? 0 : 1;
    }

    int ok = 1;
    ok &= run_case(0, 45, 32, 6, 6, "flat ground");
    ok &= run_case(1, 45, 32, 6, 6, "flat type-1 loft");
    ok &= run_case(2, 45, 32, 6, 6, "flat type-2 loft");
    ok &= run_case(0, 117, 38, 3, 9, "flat banked spin");
    if (!ok) return 1;
    printf("aiming replacement oracle: all cases matched\n");
    return 0;
}

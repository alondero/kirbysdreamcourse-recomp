#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "cpu_state.h"
#include "snes/interp816.h"
#include "course_collision.h"

typedef struct Harness {
    uint8_t wram[0x20000];
    CpuState cpu;
    uint16_t hw_multiplicand;
    uint16_t hw_multiplier;
    uint16_t hw_product;
    uint64_t access_count;
    uint64_t access_master;
} Harness;

static uint8_t g_rom_image[0x100000];

typedef struct RunResult {
    uint64_t cycles;
    uint8_t flags;
    int completed;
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
    if (woff >= 0) return h->wram[woff];
    if ((bank <= 0x3f || (bank >= 0x80 && bank <= 0xbf)) &&
        addr >= 0x4000 && addr < 0x6000) {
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
        h->wram[woff] = value;
        return;
    }
    if ((bank <= 0x3f || (bank >= 0x80 && bank <= 0xbf)) &&
        addr >= 0x4000 && addr < 0x6000) {
        if (addr == 0x4202) h->hw_multiplicand = value;
        else if (addr == 0x4203) {
            h->hw_multiplier = value;
            h->hw_product = (uint16_t)(h->hw_multiplicand * h->hw_multiplier);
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
    h->cpu.PB = 0x82;
    h->cpu.P = 0x04;
    h->cpu.m_flag = 0;
    h->cpu.x_flag = 0;
    h->cpu.emulation = 0;
    h->cpu._flag_I = 1;
    g_bus = h;
}

static uint16_t push_frame(CpuState *cpu, int frame_size) {
    if (frame_size == 3) {
        cpu_write8(cpu, 0, cpu->S, 0x80); cpu->S--;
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
    RunResult result = {0, 0, 0};
    uint16_t done_s = (uint16_t)(entry_s + frame_size);
    for (int steps = 0; steps < 200000; steps++) {
        result.cycles += (uint64_t)interp816_runOpcode(&core);
        if (core.sp == done_s) {
            result.completed = 1;
            break;
        }
    }
    result.flags = interp816_getFlags(&core);
    cpu_from_interp(&h->cpu, &core);
    h->cpu.cycles = result.cycles;
    h->cpu.master_cycles = harness_master_estimate(h, result.cycles);
    if (getenv("KDC_CYCLE_TRACE")) {
        uint64_t internal = result.cycles > h->access_count ? result.cycles - h->access_count : 0;
        printf("cycletrace %02X:%04X cycles=%llu accesses=%llu access-master=%llu master-est=%llu\n",
               bank, pc, (unsigned long long)result.cycles,
               (unsigned long long)h->access_count,
               (unsigned long long)h->access_master,
               (unsigned long long)(h->access_master + internal * 6));
    }
    return result;
}

typedef struct CompareReport {
    unsigned memory_diffs;
    unsigned first_diffs[16];
} CompareReport;

static int compare_memory(const Harness *want, const Harness *got,
                          uint16_t entry_s, CompareReport *report) {
    memset(report, 0, sizeof(*report));
    uint16_t ignore_lo = (uint16_t)(entry_s - 48);
    uint16_t ignore_hi = (uint16_t)(entry_s + 4);
    for (uint32_t i = 0; i < 0x20000; i++) {
        if (i >= ignore_lo && i <= ignore_hi) continue;
        if (want->wram[i] != got->wram[i]) {
            if (report->memory_diffs < 16) report->first_diffs[report->memory_diffs] = i;
            report->memory_diffs++;
        }
    }
    return report->memory_diffs == 0;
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

static int compare_pair(const char *name, const Harness *oracle, const Harness *replacement,
                        uint16_t entry_s) {
    int ok = 1;
    CompareReport memory;
    if (!compare_memory(oracle, replacement, entry_s, &memory)) {
        printf("%s memory diffs=%u", name, memory.memory_diffs);
        unsigned shown = memory.memory_diffs < 8 ? memory.memory_diffs : 8;
        for (unsigned i = 0; i < shown; i++) {
            unsigned a = memory.first_diffs[i];
            printf(" [%05X %02X!=%02X]", a, oracle->wram[a], replacement->wram[a]);
        }
        printf("\n");
        ok = 0;
    }
    CpuState want = oracle->cpu;
    CpuState got = replacement->cpu;
    if (want.A != got.A || want.X != got.X || want.Y != got.Y ||
        want.S != got.S || want.D != got.D || want.DB != got.DB || want.P != got.P) {
        print_state_diff(name, &want, &got);
        ok = 0;
    }
    uint64_t want_cycles = oracle->cpu.cycles;
    uint64_t got_cycles = replacement->cpu.cycles;
    uint64_t want_master = oracle->cpu.master_cycles;
    uint64_t got_master = replacement->cpu.master_cycles;
    if (getenv("KDC_TIMING_TRACE")) {
        printf("timingtrace %s want=(%llu,%llu) got=(%llu,%llu)\n", name,
               (unsigned long long)want_cycles, (unsigned long long)want_master,
               (unsigned long long)got_cycles, (unsigned long long)got_master);
    }
    if (want_cycles != got_cycles || want_master != got_master) {
        printf("%s timing want=(%llu,%llu) got=(%llu,%llu)\n", name,
               (unsigned long long)want_cycles, (unsigned long long)want_master,
               (unsigned long long)got_cycles, (unsigned long long)got_master);
        ok = 0;
    }
    if (oracle->hw_multiplicand != replacement->hw_multiplicand ||
        oracle->hw_multiplier != replacement->hw_multiplier ||
        oracle->hw_product != replacement->hw_product) {
        printf("%s multiplier want=(%04X,%04X,%04X) got=(%04X,%04X,%04X)\n", name,
               oracle->hw_multiplicand, oracle->hw_multiplier, oracle->hw_product,
               replacement->hw_multiplicand, replacement->hw_multiplier, replacement->hw_product);
        ok = 0;
    }
    return ok;
}

static void set_map(Harness *h, unsigned map) {
    write16(h, 0xabb2, (uint16_t)map);
    write16(h, 0xabb4, (uint16_t)(map * 2));
    write16(h, 0xabb6, (uint16_t)(map * 3));
}

static int run_decoder_case_ex(const uint8_t *stream, size_t stream_len,
                               const char *label, uint16_t entry_d,
                               int check_php_frame) {
    uint32_t roff = 0;
    if (!rom_offset(0x88, 0xf000, &roff) || roff + 2048 > sizeof(g_rom_image)) {
        printf("decoder %s patch address invalid\n", label);
        return 0;
    }
    uint8_t saved[2048];
    memcpy(saved, g_rom_image + roff, sizeof(saved));
    memset(g_rom_image + roff, 0xff, sizeof(saved));
    memcpy(g_rom_image + roff, stream, stream_len);

    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    oracle.cpu.A = replacement.cpu.A = 0xab88u;
    oracle.cpu.X = replacement.cpu.X = 0xf000;
    oracle.cpu.Y = replacement.cpu.Y = 0x9000;
    oracle.cpu.PB = replacement.cpu.PB = 0x80;
    oracle.cpu.P = replacement.cpu.P = 0x04;
    oracle.cpu.D = replacement.cpu.D = entry_d;
    oracle.cpu._flag_I = replacement.cpu._flag_I = 1;

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, 0x80, 0x9f18, entry_s, 3);
    if (!rr.completed) {
        printf("decoder %s oracle did not return\n", label);
        memcpy(g_rom_image + roff, saved, sizeof(saved));
        return 0;
    }

    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    push_frame(&replacement.cpu, 3);
    KdcHleCourseStreamDecode(&replacement.cpu);

    memcpy(g_rom_image + roff, saved, sizeof(saved));
    char name[96];
    snprintf(name, sizeof(name), "decoder %s", label);
    int ok = compare_pair(name, &oracle, &replacement, entry_s);
    if (check_php_frame) {
        uint16_t php_addr = (uint16_t)(entry_s - 2);
        if (oracle.wram[php_addr] != replacement.wram[php_addr]) {
            printf("%s php-frame [%04X %02X!=%02X]\n", name, php_addr,
                   oracle.wram[php_addr], replacement.wram[php_addr]);
            ok = 0;
        }
    }
    return ok;
}

static int run_decoder_case(const uint8_t *stream, size_t stream_len,
                            const char *label) {
    return run_decoder_case_ex(stream, stream_len, label, 0, 0);
}

static int test_decoder_paired_delegation(void) {
    static const uint8_t stream[] = {
        0x02, 0x11, 0x22, 0x33,
        0x21, 0x44,
        0xff,
    };
    uint32_t roff = 0;
    if (!rom_offset(0x88, 0xf000, &roff) || roff + sizeof(stream) > sizeof(g_rom_image)) {
        printf("decoder paired-delegation patch address invalid\n");
        return 0;
    }
    uint8_t saved[sizeof(stream)];
    memcpy(saved, g_rom_image + roff, sizeof(saved));
    memcpy(g_rom_image + roff, stream, sizeof(stream));

    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    oracle.cpu.A = replacement.cpu.A = 0xab88u;
    oracle.cpu.X = replacement.cpu.X = 0xf000;
    oracle.cpu.Y = replacement.cpu.Y = 0x9000;
    oracle.cpu.PB = replacement.cpu.PB = 0x80;
    oracle.cpu.P = replacement.cpu.P = 0x04;
    oracle.cpu._flag_I = replacement.cpu._flag_I = 1;

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, 0x80, 0x9f18, entry_s, 3);
    if (!rr.completed) {
        printf("decoder paired-delegation oracle did not return\n");
        memcpy(g_rom_image + roff, saved, sizeof(saved));
        return 0;
    }

    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    push_frame(&replacement.cpu, 3);
    g_direct_paired_bounce = 1;
    g_last_yield_resume = 0;
    RecompReturn hr = KdcHleCourseStreamDecode(&replacement.cpu);
    g_direct_paired_bounce = 0;
    int ok = 1;
    if (hr != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE ||
        g_last_yield_resume != 0x809f18u) {
        printf("decoder paired-delegation did not delegate to the original entry hr=%X resume=%06X\n",
               (unsigned)hr, (unsigned)g_last_yield_resume);
        ok = 0;
    } else {
        uint64_t partial_cycles = replacement.cpu.cycles;
        uint64_t partial_master = replacement.cpu.master_cycles;
        uint64_t prior_access_count = replacement.access_count;
        uint64_t prior_access_master = replacement.access_master;
        Interp816 core;
        interp_from_cpu(&core, &replacement, 0x80, 0x9f18);
        uint64_t resume_cycles = 0;
        int completed = 0;
        uint16_t done_s = (uint16_t)(entry_s + 3);
        for (int steps = 0; steps < 200000; steps++) {
            resume_cycles += (uint64_t)interp816_runOpcode(&core);
            if (core.sp == done_s) {
                completed = 1;
                break;
            }
        }
        if (!completed) {
            printf("decoder paired-delegation resumed original did not return\n");
            ok = 0;
        } else {
            uint64_t access_delta = replacement.access_count - prior_access_count;
            uint64_t access_master_delta = replacement.access_master - prior_access_master;
            uint64_t internal = resume_cycles > access_delta ? resume_cycles - access_delta : 0;
            cpu_from_interp(&replacement.cpu, &core);
            replacement.cpu.cycles = partial_cycles + resume_cycles;
            replacement.cpu.master_cycles = partial_master + access_master_delta + internal * 6;
            if (!compare_pair("decoder paired-delegation", &oracle, &replacement, entry_s)) ok = 0;
        }
    }

    memcpy(g_rom_image + roff, saved, sizeof(saved));
    return ok;
}

static int test_decoder(void) {
    static const uint8_t all_families[] = {
        0x02, 0x11, 0x22, 0x33,
        0x21, 0x44,
        0x41, 0x55, 0x66,
        0x61, 0x70,
        0x81, 0x00, 0x00,
        0xa1, 0x00, 0x01,
        0xc1, 0x00, 0x08,
        0xe0, 0x02, 0xaa, 0xbb, 0xcc,
        0xe4, 0x01, 0x99,
        0xff,
    };
    static const uint8_t extended_long_repeat[] = {
        0xe7, 0xff, 0x99,
        0xff,
    };
    static const uint8_t literal_only[] = {0x02, 0x11, 0x22, 0x33, 0xff};
    static const uint8_t repeat_byte_only[] = {0x21, 0x44, 0xff};
    static const uint8_t repeat_word_only[] = {0x41, 0x55, 0x66, 0xff};
    static const uint8_t increment_only[] = {0x61, 0x70, 0xff};
    static const uint8_t forward_only[] = {0x02, 0x11, 0x22, 0x33,
                                           0x81, 0x00, 0x00, 0xff};
    static const uint8_t bit_reverse_only[] = {0x02, 0x11, 0x22, 0x33,
                                               0xa1, 0x00, 0x01, 0xff};
    static const uint8_t backward_only[] = {0x02, 0x11, 0x22, 0x33,
                                            0xc1, 0x00, 0x02, 0xff};
    static const uint8_t extended_forward_only[] = {0x02, 0x11, 0x22, 0x33,
                                                    0xfc, 0x01, 0x00, 0x00, 0xff};
    static const uint8_t extended_bit_reverse_only[] = {0x02, 0x11, 0x22, 0x33,
                                                        0xf4, 0x01, 0x00, 0x00, 0xff};
    static const uint8_t extended_backward_only[] = {0x02, 0x11, 0x22, 0x33,
                                                     0xf8, 0x01, 0x00, 0x02, 0xff};
    static const uint8_t extended_literal_only[] = {0xe0, 0x02, 0xaa, 0xbb, 0xcc, 0xff};
    static const uint8_t literal_one[] = {0x00, 0x11, 0xff};
    static const uint8_t literal_thirty_two[] = {
        0x1f,
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
        17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32,
        0xff,
    };
    static const uint8_t repeat_byte_one[] = {0x20, 0x44, 0xff};
    static const uint8_t repeat_byte_thirty_two[] = {0x3f, 0x44, 0xff};
    int ok = 1;
    if (!run_decoder_case(all_families, sizeof(all_families), "all-families")) ok = 0;
    if (!run_decoder_case(extended_long_repeat, sizeof(extended_long_repeat),
                          "extended-long-repeat")) ok = 0;
    if (!run_decoder_case(literal_only, sizeof(literal_only), "literal")) ok = 0;
    if (!run_decoder_case(repeat_byte_only, sizeof(repeat_byte_only), "repeat-byte")) ok = 0;
    if (!run_decoder_case(repeat_word_only, sizeof(repeat_word_only), "repeat-word")) ok = 0;
    if (!run_decoder_case(increment_only, sizeof(increment_only), "increment")) ok = 0;
    if (!run_decoder_case(forward_only, sizeof(forward_only), "forward")) ok = 0;
    if (!run_decoder_case(bit_reverse_only, sizeof(bit_reverse_only), "bit-reverse")) ok = 0;
    if (!run_decoder_case(backward_only, sizeof(backward_only), "backward")) ok = 0;
    if (!run_decoder_case(extended_forward_only, sizeof(extended_forward_only), "extended-forward")) ok = 0;
    if (!run_decoder_case(extended_bit_reverse_only, sizeof(extended_bit_reverse_only), "extended-bit-reverse")) ok = 0;
    if (!run_decoder_case(extended_backward_only, sizeof(extended_backward_only), "extended-backward")) ok = 0;
    if (!run_decoder_case(extended_literal_only, sizeof(extended_literal_only), "extended-literal")) ok = 0;
    if (!run_decoder_case_ex(literal_only, sizeof(literal_only),
                             "literal-nonzero-entry-d", 0x9234, 1)) ok = 0;
    if (!run_decoder_case(literal_one, sizeof(literal_one), "literal-one")) ok = 0;
    if (!run_decoder_case(literal_thirty_two, sizeof(literal_thirty_two), "literal-32")) ok = 0;
    if (!run_decoder_case(repeat_byte_one, sizeof(repeat_byte_one), "repeat-byte-one")) ok = 0;
    if (!run_decoder_case(repeat_byte_thirty_two, sizeof(repeat_byte_thirty_two), "repeat-byte-32")) ok = 0;
    return ok;
}

static int test_loader_paired_delegation(void) {
    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    set_map(&oracle, 0);
    set_map(&replacement, 0);

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, 0x82, 0xb1ca, entry_s, 3);
    if (!rr.completed) {
        printf("loader paired-delegation oracle did not return\n");
        return 0;
    }

    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    push_frame(&replacement.cpu, 3);
    g_direct_paired_bounce = 1;
    g_last_yield_resume = 0;
    RecompReturn hr = KdcHleCourseCollisionLoad(&replacement.cpu);
    g_direct_paired_bounce = 0;
    int ok = 1;
    if (hr != (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE ||
        g_last_yield_resume != 0x82b1cau) {
        printf("loader paired-delegation did not delegate to the original entry hr=%X resume=%06X\n",
               (unsigned)hr, (unsigned)g_last_yield_resume);
        ok = 0;
    } else {
        uint64_t prior_access_count = replacement.access_count;
        uint64_t prior_access_master = replacement.access_master;
        Interp816 core;
        interp_from_cpu(&core, &replacement, 0x82, 0xb1ca);
        uint64_t resume_cycles = 0;
        int completed = 0;
        uint16_t done_s = (uint16_t)(entry_s + 3);
        for (int steps = 0; steps < 200000; steps++) {
            resume_cycles += (uint64_t)interp816_runOpcode(&core);
            if (core.sp == done_s) {
                completed = 1;
                break;
            }
        }
        if (!completed) {
            printf("loader paired-delegation resumed original did not return\n");
            ok = 0;
        } else {
            uint64_t access_delta = replacement.access_count - prior_access_count;
            uint64_t access_master_delta = replacement.access_master - prior_access_master;
            uint64_t internal = resume_cycles > access_delta ? resume_cycles - access_delta : 0;
            cpu_from_interp(&replacement.cpu, &core);
            replacement.cpu.cycles = resume_cycles;
            replacement.cpu.master_cycles = access_master_delta + internal * 6;
            if (!compare_pair("loader paired-delegation", &oracle, &replacement, entry_s)) ok = 0;
        }
    }
    return ok;
}

static int test_loader(void) {
    static const unsigned maps[] = {0, 1, 2, 127, 128, 184, 255};
    int ok = 1;
    for (unsigned mi = 0; mi < sizeof(maps) / sizeof(maps[0]); mi++) {
        Harness oracle, replacement;
        harness_init(&oracle);
        harness_init(&replacement);
        set_map(&oracle, maps[mi]);
        set_map(&replacement, maps[mi]);

        g_bus = &oracle;
        uint16_t entry_s = push_frame(&oracle.cpu, 3);
        RunResult rr = run_original(&oracle, 0x82, 0xb1ca, entry_s, 3);
        if (!rr.completed) {
            printf("loader map %u oracle did not return\n", maps[mi]);
            ok = 0;
            continue;
        }

        g_bus = &replacement;
        replacement.cpu.S = 0x1fff;
        push_frame(&replacement.cpu, 3);
        KdcHleCourseCollisionLoad(&replacement.cpu);

        char name[64];
        snprintf(name, sizeof(name), "loader map %u", maps[mi]);
        if (!compare_pair(name, &oracle, &replacement, entry_s)) ok = 0;
    }
    return ok;
}

static void setup_loaded_fixture(Harness *fixture, unsigned map) {
    harness_init(fixture);
    set_map(fixture, map);
    g_bus = fixture;
    uint16_t entry_s = push_frame(&fixture->cpu, 3);
    RunResult rr = run_original(fixture, 0x82, 0xb1ca, entry_s, 3);
    if (!rr.completed) {
        fprintf(stderr, "fixture loader did not return\n");
        exit(2);
    }
}

static void install_shape_pattern(Harness *h) {
    for (unsigned i = 0; i < 256; i++) {
        if ((i & 15) == 15) h->wram[0x6b90 + i] = 0;
        else h->wram[0x6b90 + i] = (uint8_t)(1 + ((i * 7 + 3) % 27));
        h->wram[0x7390 + i] = (uint8_t)((i * 11 + 5) & 0x3f);
        h->wram[0x7b90 + i] = (uint8_t)((i * 5 + 1) & 0xff);
        h->wram[0x8390 + i] = (uint8_t)((i * 13 + 7) & 0xff);
    }
}

static void set_position(Harness *h, uint32_t x, uint32_t y) {
    write16(h, 0xd9f0, (uint16_t)x);
    write16(h, 0xd9f2, (uint16_t)(x >> 16));
    write16(h, 0xd9f4, (uint16_t)y);
    write16(h, 0xd9f6, (uint16_t)(y >> 16));
}

static int run_surface_case(Harness *fixture, uint32_t x, uint32_t y, const char *label) {
    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    memcpy(oracle.wram, fixture->wram, sizeof(oracle.wram));
    memcpy(replacement.wram, fixture->wram, sizeof(replacement.wram));
    set_position(&oracle, x, y);
    set_position(&replacement, x, y);
    oracle.cpu.PB = replacement.cpu.PB = 0x81;
    oracle.cpu.P = replacement.cpu.P = 0x04;
    oracle.cpu._flag_I = replacement.cpu._flag_I = 1;

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, 0x81, 0x9479, entry_s, 3);
    if (!rr.completed) {
        printf("surface %s oracle did not return\n", label);
        return 0;
    }

    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    push_frame(&replacement.cpu, 3);
    KdcHleCourseSurfaceQuery(&replacement.cpu);

    char name[96];
    snprintf(name, sizeof(name), "surface %s", label);
    return compare_pair(name, &oracle, &replacement, entry_s);
}

static int test_surface(void) {
    Harness fixture;
    setup_loaded_fixture(&fixture, 184);
    install_shape_pattern(&fixture);
    int ok = 1;
    static const uint16_t fractions[] = {0x0000, 0x0001, 0x0080, 0x1234, 0x7fff,
                                         0x8000, 0x8001, 0xaaaa, 0xfffe, 0xffff};
    for (unsigned shape = 1; shape <= 27; shape++) {
        unsigned cell = (shape * 9) & 0xff;
        fixture.wram[0x6b90 + cell] = (uint8_t)shape;
        unsigned xf = fractions[(shape * 3) % 10];
        unsigned yf = fractions[(shape * 5 + 1) % 10];
        uint32_t x = ((uint32_t)(cell & 15) << 16) | xf;
        uint32_t y = ((uint32_t)(cell >> 4) << 16) | yf;
        char label[64];
        snprintf(label, sizeof(label), "shape%u", shape);
        if (!run_surface_case(&fixture, x, y, label)) ok = 0;
    }
    struct EdgeCase { uint32_t x, y; const char *name; } cases[] = {
        {0x00000000, 0x00000000, "origin"},
        {0x00018000, 0x00018000, "centred"},
        {0x00010000, 0x00010000, "cell-corner"},
        {0x0001ffff, 0x0001ffff, "cell-end"},
        {0x000fffff, 0x000fffff, "last-cell-end"},
        {0x00100000, 0x00000000, "x-at-width"},
        {0x00000000, 0x00100000, "y-at-height"},
        {0xffff8000, 0x00000000, "x-negative"},
        {0x00000000, 0xffff8000, "y-negative"},
        {0xffffffff, 0xffffffff, "both-negative"},
        {0x0001ffff, 0x000000ff, "x-greater-frac"},
        {0x000000ff, 0x0001ffff, "y-greater-frac"},
        {0x00008000, 0x00008000, "equal-half"},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        if (!run_surface_case(&fixture, cases[i].x, cases[i].y, cases[i].name)) ok = 0;
    }
    fixture.wram[0x6b90 + 0x11] = 0;
    if (!run_surface_case(&fixture, 0x0180, 0x0180, "shape-zero")) ok = 0;
    return ok;
}

typedef RecompReturn (*CourseHelper)(CpuState *cpu);

static int run_direct_surface_entry(uint16_t pc, CourseHelper helper,
                                    uint16_t x_fract, uint16_t y_fract,
                                    uint16_t elevation_index, uint16_t shape,
                                    const char *label) {
    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    write16(&oracle, 0xd9f0, x_fract);
    write16(&replacement, 0xd9f0, x_fract);
    write16(&oracle, 0xd9f4, y_fract);
    write16(&replacement, 0xd9f4, y_fract);
    oracle.cpu.Y = replacement.cpu.Y = (uint16_t)(elevation_index * 2);
    write16(&oracle, 0x00ba, (uint16_t)(shape * 2));
    write16(&replacement, 0x00ba, (uint16_t)(shape * 2));
    oracle.cpu.PB = replacement.cpu.PB = 0x81;
    oracle.cpu.P = replacement.cpu.P = 0x04;
    oracle.cpu._flag_I = replacement.cpu._flag_I = 1;

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, 0x81, pc, entry_s, 3);
    if (!rr.completed) {
        printf("direct surface %s oracle did not return\n", label);
        return 0;
    }

    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    push_frame(&replacement.cpu, 3);
    helper(&replacement.cpu);

    char name[96];
    snprintf(name, sizeof(name), "direct surface %s", label);
    return compare_pair(name, &oracle, &replacement, entry_s);
}

static int test_direct_surface_entries(void) {
    struct Entry { uint16_t pc; CourseHelper helper; const char *name; } entries[] = {
        {0x9534, KdcHleCourseSurfaceFlat, "flat"},
        {0x9539, KdcHleCourseSurfaceX, "x"},
        {0x953e, KdcHleCourseSurfaceY, "y"},
        {0x9543, KdcHleCourseSurfaceInverseX, "inverse-x"},
        {0x954b, KdcHleCourseSurfaceInverseY, "inverse-y"},
        {0x9597, KdcHleCourseSurfaceDiagonalSumZero, "diagonal-zero"},
        {0x959a, KdcHleCourseSurfaceDiagonalSum, "diagonal-sum"},
        {0x95a3, KdcHleCourseSurfaceDiagonalInverseX, "diagonal-inverse-x"},
        {0x95af, KdcHleCourseSurfaceDiagonalInverseY, "diagonal-inverse-y"},
        {0x95bb, KdcHleCourseSurfaceDiagonalInverseBoth, "diagonal-inverse-both"},
    };
    int ok = 1;
    static const uint16_t fractions[][2] = {
        {0x0000, 0x0000}, {0x0001, 0xffff}, {0x7fff, 0x8000},
        {0x8000, 0x7fff}, {0xffff, 0x0001}, {0x5a82, 0xa57d},
    };
    for (unsigned ei = 0; ei < sizeof(entries) / sizeof(entries[0]); ei++) {
        for (unsigned fi = 0; fi < sizeof(fractions) / sizeof(fractions[0]); fi++) {
            char label[128];
            snprintf(label, sizeof(label), "%s-%u", entries[ei].name, fi);
            if (!run_direct_surface_entry(entries[ei].pc, entries[ei].helper,
                                          fractions[fi][0], fractions[fi][1],
                                          (uint16_t)(7 + fi * 13),
                                          (uint16_t)(16 + ei), label)) ok = 0;
        }
    }
    return ok;
}

static int run_direct_sampler_entry(uint16_t pc, CourseHelper helper,
                                    uint16_t x_fract, uint16_t y_fract,
                                    uint16_t elevation_index, uint16_t shape,
                                    const char *label) {
    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    write16(&oracle, 0x0000, x_fract);
    write16(&replacement, 0x0000, x_fract);
    write16(&oracle, 0x0004, y_fract);
    write16(&replacement, 0x0004, y_fract);
    oracle.cpu.Y = replacement.cpu.Y = (uint16_t)(elevation_index * 2);
    write16(&oracle, 0x00ba, (uint16_t)(shape * 2));
    write16(&replacement, 0x00ba, (uint16_t)(shape * 2));
    oracle.cpu.PB = replacement.cpu.PB = 0x81;
    oracle.cpu.P = replacement.cpu.P = 0x04;
    oracle.cpu._flag_I = replacement.cpu._flag_I = 1;

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, 0x81, pc, entry_s, 3);
    if (!rr.completed) {
        printf("direct sampler %s oracle did not return\n", label);
        return 0;
    }

    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    push_frame(&replacement.cpu, 3);
    helper(&replacement.cpu);

    char name[96];
    snprintf(name, sizeof(name), "direct sampler %s", label);
    return compare_pair(name, &oracle, &replacement, entry_s);
}

static int test_direct_sampler_entries(void) {
    struct Entry { uint16_t pc; CourseHelper helper; const char *name; } entries[] = {
        {0x96ee, KdcHleCourseSamplerFlat, "flat"},
        {0x96f3, KdcHleCourseSamplerX, "x"},
        {0x96f7, KdcHleCourseSamplerY, "y"},
        {0x96fb, KdcHleCourseSamplerInverseX, "inverse-x"},
        {0x9702, KdcHleCourseSamplerInverseY, "inverse-y"},
        {0x974a, KdcHleCourseSamplerDiagonalSumZero, "diagonal-sum-zero"},
        {0x974d, KdcHleCourseSamplerDiagonalSum, "diagonal-sum"},
        {0x9754, KdcHleCourseSamplerDiagonalInverseX, "diagonal-inverse-x"},
        {0x975f, KdcHleCourseSamplerDiagonalInverseY, "diagonal-inverse-y"},
        {0x976a, KdcHleCourseSamplerDiagonalInverseBoth, "diagonal-inverse-both"},
    };
    int ok = 1;
    static const uint16_t fractions[][2] = {
        {0x0000, 0x0000}, {0x0001, 0xffff}, {0x7fff, 0x8000},
        {0x8000, 0x7fff}, {0xffff, 0x0001}, {0x5a82, 0xa57d},
    };
    for (unsigned ei = 0; ei < sizeof(entries) / sizeof(entries[0]); ei++) {
        for (unsigned fi = 0; fi < sizeof(fractions) / sizeof(fractions[0]); fi++) {
            char label[128];
            snprintf(label, sizeof(label), "%s-%u", entries[ei].name, fi);
            if (!run_direct_sampler_entry(entries[ei].pc, entries[ei].helper,
                                          fractions[fi][0], fractions[fi][1],
                                          (uint16_t)(11 + fi * 17),
                                          (uint16_t)(16 + ei), label)) ok = 0;
        }
    }
    return ok;
}

static void set_sampler_position(Harness *h, uint32_t x, uint32_t y) {
    write16(h, 0x0000, (uint16_t)x);
    write16(h, 0x0002, (uint16_t)(x >> 16));
    write16(h, 0x0004, (uint16_t)y);
    write16(h, 0x0006, (uint16_t)(y >> 16));
}

static int run_sampler_case(Harness *fixture, uint32_t x, uint32_t y, const char *label) {
    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    memcpy(oracle.wram, fixture->wram, sizeof(oracle.wram));
    memcpy(replacement.wram, fixture->wram, sizeof(replacement.wram));
    set_sampler_position(&oracle, x, y);
    set_sampler_position(&replacement, x, y);
    oracle.cpu.PB = replacement.cpu.PB = 0x81;
    oracle.cpu.P = replacement.cpu.P = 0x04;
    oracle.cpu._flag_I = replacement.cpu._flag_I = 1;

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 3);
    RunResult rr = run_original(&oracle, 0x81, 0x9661, entry_s, 3);
    if (!rr.completed) {
        printf("sampler %s oracle did not return\n", label);
        return 0;
    }

    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    push_frame(&replacement.cpu, 3);
    KdcHleCourseSurfaceSampler(&replacement.cpu);

    char name[96];
    snprintf(name, sizeof(name), "sampler %s", label);
    return compare_pair(name, &oracle, &replacement, entry_s);
}

static int test_sampler(void) {
    Harness fixture;
    setup_loaded_fixture(&fixture, 184);
    install_shape_pattern(&fixture);
    int ok = 1;
    static const uint32_t positions[][2] = {
        {0x00000000, 0x00000000},
        {0x00018000, 0x00018000},
        {0x0001ffff, 0x00000001},
        {0x00000001, 0x0001ffff},
        {0x00077fff, 0x00088001},
        {0x000f0000, 0x000f0000},
        {0x00100000, 0x00000000},
        {0xffff8000, 0x00000000},
    };
    for (unsigned i = 0; i < sizeof(positions) / sizeof(positions[0]); i++) {
        char label[64];
        snprintf(label, sizeof(label), "position-%u", i);
        if (!run_sampler_case(&fixture, positions[i][0], positions[i][1], label)) ok = 0;
    }
    for (unsigned shape = 16; shape <= 27; shape++) {
        unsigned cell = (shape * 5) & 0xff;
        fixture.wram[0x6b90 + cell] = (uint8_t)shape;
        uint32_t x = ((uint32_t)(cell & 15) << 16) | (0x2000u + shape * 997u);
        uint32_t y = ((uint32_t)(cell >> 4) << 16) | (0xd000u - shape * 379u);
        char label[64];
        snprintf(label, sizeof(label), "compound-shape%u", shape);
        if (!run_sampler_case(&fixture, x, y, label)) ok = 0;
    }
    fixture.wram[0x6b90 + 0x22] = 0;
    if (!run_sampler_case(&fixture, 0x00028000, 0x00028000, "shape-zero")) ok = 0;
    return ok;
}

static void set_edge_inputs(Harness *h, uint16_t x, uint16_t y,
                            uint16_t direction, uint16_t slope) {
    h->cpu.X = x;
    h->cpu.Y = y;
    write16(h, 0xda1e, direction);
    write16(h, 0x0048, slope);
}

static int run_edge_case(uint16_t x, uint16_t y, uint16_t direction,
                         uint16_t slope, uint8_t edge_byte, const char *label) {
    Harness oracle, replacement;
    harness_init(&oracle);
    harness_init(&replacement);
    oracle.wram[0x7b90 + y] = edge_byte;
    replacement.wram[0x7b90 + y] = edge_byte;
    set_edge_inputs(&oracle, x, y, direction, slope);
    set_edge_inputs(&replacement, x, y, direction, slope);
    oracle.cpu.PB = replacement.cpu.PB = 0x81;
    oracle.cpu.P = replacement.cpu.P = 0x04;
    oracle.cpu._flag_I = replacement.cpu._flag_I = 1;

    g_bus = &oracle;
    uint16_t entry_s = push_frame(&oracle.cpu, 2);
    RunResult rr = run_original(&oracle, 0x81, 0x92ac, entry_s, 2);
    if (!rr.completed) {
        printf("edge %s oracle did not return\n", label);
        return 0;
    }

    g_bus = &replacement;
    replacement.cpu.S = 0x1fff;
    push_frame(&replacement.cpu, 2);
    KdcHleCourseEdgeQuery(&replacement.cpu);

    char name[96];
    snprintf(name, sizeof(name), "edge %s", label);
    return compare_pair(name, &oracle, &replacement, entry_s);
}

static int test_edge(void) {
    int ok = 1;
    static const uint8_t edge_values[] = {0, 1, 2, 3, 4, 7, 8, 15, 0x10, 0xff};
    for (unsigned xi = 0; xi < 8; xi++) {
        uint16_t x = (uint16_t)(xi * 2);
        for (unsigned ei = 0; ei < sizeof(edge_values) / sizeof(edge_values[0]); ei++) {
            char label[96];
            snprintf(label, sizeof(label), "x%u edge%02X", xi, edge_values[ei]);
            if (!run_edge_case(x, (uint16_t)(0x20 + xi * 3 + ei),
                               (uint16_t)((xi * 2 + ei) & 0x1f),
                               (uint16_t)(0x1000 + xi * 0x111 + ei * 17),
                               edge_values[ei], label)) ok = 0;
        }
    }
    return ok;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: %s ROM\n", argv[0]);
        return 2;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) {
        perror(argv[1]);
        return 2;
    }
    size_t n = fread(g_rom_image, 1, sizeof(g_rom_image), f);
    fclose(f);
    if (n != sizeof(g_rom_image)) {
        fprintf(stderr, "unexpected ROM size %u\n", (unsigned)n);
        return 2;
    }

    int ok = 1;
    if (!test_decoder()) ok = 0;
    if (!test_decoder_paired_delegation()) ok = 0;
    if (!test_loader_paired_delegation()) ok = 0;
    if (!test_loader()) ok = 0;
    if (!test_surface()) ok = 0;
    if (!test_direct_surface_entries()) ok = 0;
    if (!test_direct_sampler_entries()) ok = 0;
    if (!test_sampler()) ok = 0;
    if (!test_edge()) ok = 0;
    if (ok) printf("course collision replacement oracle: PASS\n");
    return ok ? 0 : 1;
}

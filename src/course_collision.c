#include "course_collision.h"

#include <stdint.h>

#include "decomp_routines.h"
#include "decomp_scene_memory.h"
#include "snes/snes_regs.h"

#define HAL_REFERENCE_FALLTHROUGH_CYCLES 7u

/* Tables in ROM. Those of the maps have three bytes for each map: the header, then the
 * compressed planes of the course. */
enum {
    MAP_PARAMETERS = 0x88A770, MAP_SHAPE_STREAMS = 0x88AA70, MAP_FLOOR_KIND_STREAMS = 0x88AD70,
    MAP_ELEVATION_STREAMS = 0x88B070, MAP_FENCE_STREAMS = 0x88B370,
    MAP_OCCLUSION_STREAMS = 0x88C570,
    MAP_HEADER_BYTES = 0x20,
    FENCE_RESPONSES = 0x8192D0, SURFACE_AXES = 0x8195E4,
    SLOPE_HEIGHTS = 0x888190,
    FLOOR_STEP = 0x5A82,             /* one level of elevation, as a fraction */
};

/* Direct page. */
enum {
    /* Of the decoder. */
    STREAM_SOURCE = 0xA2, STREAM_SOURCE_BANK = 0xA4, STREAM_ORIGIN = 0xA5, RUN = 0xA7, KIND = 0xA9,
    /* Of the loader. */
    DP_HEADER = 0xBC, DP_HEADER_BANK = 0xBE,
    /* Of the queries. */
    TO_SIDE = 0x48, TEMP = 0xB0, SHAPE_INDEX = 0xBA,
    /* The sampler's point, and what it finds there. */
    SAMPLE_X_FRACTION = 0x00, SAMPLE_X_CELL = 0x02, SAMPLE_Y_FRACTION = 0x04, SAMPLE_Y_CELL = 0x06,
    SAMPLE_FLOOR_FRACTION = 0x08, SAMPLE_FLOOR_LEVEL = 0x0A, SAMPLE_SHAPE = 0x0C,
    SAMPLE_SURFACE = 0x0E, SAMPLE_ORIENTATION = 0x10, SAMPLE_ELEVATION = 0x12,
    SAMPLE_FLOOR_KIND = 0x14, SAMPLE_CELL = 0x16,
};

/* Return addresses, less one, of the calls that decode the planes, in bank $82. */
enum {
    SHAPES_DECODED = 0xB21F, FLOOR_KINDS_DECODED = 0xB233, ELEVATIONS_DECODED = 0xB247,
    FENCES_DECODED = 0xB25B, OCCLUSION_DECODED = 0xB26F,
};

static void kdc_charge_access(CpuState *cpu, uint8_t bank, uint16_t addr) {
    uint32_t speed = cpu_region_speed(((uint32_t)bank << 16) | addr);
    if (speed > 6) cpu->master_cycles += speed - 6;
}

static uint8_t kdc_cpu_read8(CpuState *cpu, uint8_t bank, uint16_t addr) {
    kdc_charge_access(cpu, bank, addr);
    return cpu_read8(cpu, bank, addr);
}

static uint16_t kdc_cpu_read16(CpuState *cpu, uint8_t bank, uint16_t addr) {
    uint8_t lo = kdc_cpu_read8(cpu, bank, addr);
    uint8_t hi = kdc_cpu_read8(cpu, bank, (uint16_t)(addr + 1));
    return (uint16_t)(lo | ((uint16_t)hi << 8));
}

static void kdc_cpu_write8(CpuState *cpu, uint8_t bank, uint16_t addr, uint8_t value) {
    kdc_charge_access(cpu, bank, addr);
    cpu_write8(cpu, bank, addr, value);
}

static void kdc_cpu_write16(CpuState *cpu, uint8_t bank, uint16_t addr, uint16_t value) {
    kdc_cpu_write8(cpu, bank, addr, (uint8_t)value);
    kdc_cpu_write8(cpu, bank, (uint16_t)(addr + 1), (uint8_t)(value >> 8));
}

#define cpu_read8 kdc_cpu_read8
#define cpu_read16 kdc_cpu_read16
#define cpu_write8 kdc_cpu_write8
#define cpu_write16 kdc_cpu_write16

static void kdc_charge_cycles(CpuState *cpu, uint32_t cycles) {
    cpu->cycles += cycles;
    cpu->master_cycles += (uint64_t)cycles * 6;
}

static void push8(CpuState *cpu, uint8_t value) {
    cpu_write8(cpu, 0, cpu->S, value);
    cpu->S = (uint16_t)(cpu->S - 1);
}

static void push16(CpuState *cpu, uint16_t value) {
    push8(cpu, (uint8_t)(value >> 8));
    push8(cpu, (uint8_t)value);
}

static uint8_t pull8(CpuState *cpu) {
    cpu->S = (uint16_t)(cpu->S + 1);
    return cpu_read8(cpu, 0, cpu->S);
}

static uint16_t pull16(CpuState *cpu) {
    uint8_t lo = pull8(cpu);
    uint8_t hi = pull8(cpu);
    return (uint16_t)(lo | ((uint16_t)hi << 8));
}

static void push_jsl_frame(CpuState *cpu, uint8_t bank, uint16_t return_minus_one) {
    push8(cpu, bank);
    push16(cpu, return_minus_one);
}

static void pop_jsl_frame(CpuState *cpu) {
    (void)pull8(cpu);
    (void)pull8(cpu);
    (void)pull8(cpu);
}

static uint8_t read_abs8(CpuState *cpu, uint16_t addr) {
    return cpu_read8(cpu, cpu->DB, addr);
}

static uint16_t read_abs16(CpuState *cpu, uint16_t addr) {
    return cpu_read16(cpu, cpu->DB, addr);
}

static void write_abs8(CpuState *cpu, uint16_t addr, uint8_t value) {
    cpu_write8(cpu, cpu->DB, addr, value);
}

static void write_abs16(CpuState *cpu, uint16_t addr, uint16_t value) {
    cpu_write16(cpu, cpu->DB, addr, value);
}

static uint16_t read_dp16(CpuState *cpu, uint16_t addr) {
    return cpu_read16(cpu, 0, (uint16_t)(cpu->D + addr));
}

static void write_dp16(CpuState *cpu, uint16_t addr, uint16_t value) {
    cpu_write16(cpu, 0, (uint16_t)(cpu->D + addr), value);
}

static uint16_t read_long16(CpuState *cpu, uint32_t base, uint16_t index) {
    uint32_t lo_adr = (base + index) & 0xFFFFFFu;
    uint32_t hi_adr = (lo_adr + 1) & 0xFFFFFFu;
    uint8_t lo = cpu_read8(cpu, (uint8_t)(lo_adr >> 16), (uint16_t)lo_adr);
    uint8_t hi = cpu_read8(cpu, (uint8_t)(hi_adr >> 16), (uint16_t)hi_adr);
    return (uint16_t)(lo | ((uint16_t)hi << 8));
}

static void set_nz16(CpuState *cpu, uint16_t value) {
    cpu->_flag_Z = value == 0;
    cpu->_flag_N = (value & 0x8000u) != 0;
}

static void lda16(CpuState *cpu, uint16_t value) {
    cpu->A = value;
    set_nz16(cpu, value);
}

static void ldx16(CpuState *cpu, uint16_t value) {
    cpu->X = value;
    set_nz16(cpu, value);
}

static void ldy16(CpuState *cpu, uint16_t value) {
    cpu->Y = value;
    set_nz16(cpu, value);
}

static void cmp16(CpuState *cpu, uint16_t left, uint16_t right) {
    uint16_t result = (uint16_t)(left - right);
    cpu->_flag_C = left >= right;
    set_nz16(cpu, result);
}

static void and16(CpuState *cpu, uint16_t value) {
    cpu->A &= value;
    set_nz16(cpu, cpu->A);
}

static void ora16(CpuState *cpu, uint16_t value) {
    cpu->A |= value;
    set_nz16(cpu, cpu->A);
}

static void eor16(CpuState *cpu, uint16_t value) {
    cpu->A ^= value;
    set_nz16(cpu, cpu->A);
}

static void xba(CpuState *cpu) {
    uint8_t low = (uint8_t)cpu->A;
    uint8_t high = (uint8_t)(cpu->A >> 8);
    cpu->A = (uint16_t)(((uint16_t)low << 8) | high);
    cpu->_flag_Z = high == 0;
    cpu->_flag_N = (high & 0x80u) != 0;
}

static void asl_a16(CpuState *cpu) {
    cpu->_flag_C = (cpu->A & 0x8000u) != 0;
    cpu->A = (uint16_t)(cpu->A << 1);
    set_nz16(cpu, cpu->A);
}

static void lsr_a16(CpuState *cpu) {
    cpu->_flag_C = (cpu->A & 1u) != 0;
    cpu->A = (uint16_t)(cpu->A >> 1);
    set_nz16(cpu, cpu->A);
}

static void ror_a16(CpuState *cpu) {
    uint8_t old_carry = cpu->_flag_C != 0;
    cpu->_flag_C = (cpu->A & 1u) != 0;
    cpu->A = (uint16_t)((cpu->A >> 1) | ((uint16_t)old_carry << 15));
    set_nz16(cpu, cpu->A);
}

static void adc16(CpuState *cpu, uint16_t value) {
    uint32_t sum = (uint32_t)cpu->A + value + (cpu->_flag_C != 0);
    uint16_t result = (uint16_t)sum;
    cpu->_flag_V = ((~(cpu->A ^ value) & (cpu->A ^ result) & 0x8000u) != 0);
    cpu->_flag_C = sum > 0xFFFFu;
    cpu->A = result;
    set_nz16(cpu, result);
}

static void sbc16(CpuState *cpu, uint16_t value) {
    uint16_t inverted = (uint16_t)(value ^ 0xFFFFu);
    uint32_t sum = (uint32_t)cpu->A + inverted + (cpu->_flag_C != 0);
    uint16_t result = (uint16_t)sum;
    cpu->_flag_V = (((cpu->A ^ result) & (inverted ^ result) & 0x8000u) != 0);
    cpu->_flag_C = sum > 0xFFFFu;
    cpu->A = result;
    set_nz16(cpu, result);
}

typedef struct HalDecodeResult {
    uint16_t a;
    uint16_t x;
    uint16_t y;
    uint32_t cycles;
} HalDecodeResult;

static uint8_t hal_read8(CpuState *cpu, uint8_t bank, uint16_t addr) {
    return cpu_read8(cpu, bank, addr);
}

static uint8_t hal_stream_read(CpuState *cpu, uint16_t y) {
    uint16_t offset = cpu_read16(cpu, 0, STREAM_SOURCE);
    uint8_t bank = cpu_read8(cpu, 0, STREAM_SOURCE_BANK);
    uint32_t adr = (((uint32_t)bank << 16) | offset) + y;
    adr &= 0xFFFFFFu;
    return hal_read8(cpu, (uint8_t)(adr >> 16), (uint16_t)adr);
}

static uint16_t hal_stream_read16(CpuState *cpu, uint16_t y) {
    uint16_t offset = cpu_read16(cpu, 0, STREAM_SOURCE);
    uint8_t bank = cpu_read8(cpu, 0, STREAM_SOURCE_BANK);
    uint32_t base = ((uint32_t)bank << 16) | offset;
    uint32_t lo_adr = (base + y) & 0xFFFFFFu;
    uint32_t hi_adr = (base + (uint16_t)(y + 1)) & 0xFFFFFFu;
    uint8_t lo = hal_read8(cpu, (uint8_t)(lo_adr >> 16), (uint16_t)lo_adr);
    uint8_t hi = hal_read8(cpu, (uint8_t)(hi_adr >> 16), (uint16_t)hi_adr);
    return (uint16_t)(lo | ((uint16_t)hi << 8));
}

static void hal_count_write(CpuState *cpu, uint16_t count) {
    cpu_write16(cpu, 0, RUN, count);
}

static uint16_t hal_count_read(CpuState *cpu) {
    return cpu_read16(cpu, 0, RUN);
}

static void hal_count_dec(CpuState *cpu) {
    hal_count_write(cpu, (uint16_t)(hal_count_read(cpu) - 1));
}

static void hal_count_inc(CpuState *cpu) {
    hal_count_write(cpu, (uint16_t)(hal_count_read(cpu) + 1));
}

static void hal_write8(CpuState *cpu, uint16_t x, uint8_t value) {
    cpu_write8(cpu, cpu->DB, x, value);
}

static void hal_write16(CpuState *cpu, uint16_t x, uint16_t value) {
    cpu_write8(cpu, cpu->DB, x, (uint8_t)value);
    cpu_write8(cpu, cpu->DB, (uint16_t)(x + 1), (uint8_t)(value >> 8));
}

static uint8_t hal_read_output8(CpuState *cpu, uint16_t x) {
    return cpu_read8(cpu, cpu->DB, x);
}

static HalDecodeResult decode_hal_stream(CpuState *cpu, uint16_t initial_a,
                                         uint16_t source, uint16_t destination) {
    uint16_t original_d = cpu->D;
    uint16_t a = initial_a;
    uint16_t x = destination;
    uint16_t y = 0;
    uint32_t cycles = 36;

    cpu_mirrors_to_p(cpu);
    push16(cpu, original_d);
    push16(cpu, 0);
    cpu->D = pull16(cpu);
    set_nz16(cpu, cpu->D);
    cpu_mirrors_to_p(cpu);
    push8(cpu, (uint8_t)cpu->P);

    cpu_write16(cpu, 0, STREAM_SOURCE, source);
    cpu_write8(cpu, 0, STREAM_SOURCE_BANK, (uint8_t)initial_a);
    cpu_write16(cpu, 0, STREAM_ORIGIN, destination);

    for (;;) {
        uint8_t command = hal_stream_read(cpu, y);
        a = (uint16_t)((a & 0xFF00u) | command);
        cycles += 11;
        if (command == 0xFFu) break;

        uint8_t operation = (uint8_t)(command & 0xE0u);
        uint16_t count;
        int extended = operation == 0xE0u;
        if (extended) {
            command = hal_stream_read(cpu, y);
            operation = (uint8_t)((command << 3) & 0xE0u);
            push8(cpu, operation);
            command = hal_stream_read(cpu, y);
            y++;
            uint8_t high = (uint8_t)(command & 0x03u);
            cpu_write8(cpu, 0, RUN + 1, high);
            uint8_t low = hal_stream_read(cpu, y);
            y++;
            cpu_write8(cpu, 0, RUN, low);
            hal_count_inc(cpu);
            count = (uint16_t)(((uint16_t)high << 8) | low);
            count++;
        } else {
            push8(cpu, operation);
            command = hal_stream_read(cpu, y);
            y++;
            count = (uint16_t)((command & 0x1Fu) + 1);
            cpu_write8(cpu, 0, RUN, (uint8_t)count);
            cpu_write8(cpu, 0, RUN + 1, 0);
        }
        operation = pull8(cpu);
        cpu->_flag_Z = operation == 0;
        cpu->_flag_N = (operation & 0x80u) != 0;
        a = (uint16_t)((a & 0xFF00u) | operation);
        uint16_t command_count = count;
        cycles += extended ? 67 : 32;
        cycles += operation < 0x80u ? 3 : 5;

        if (operation == 0x00u) {
            cycles += 14 + 31 * command_count;
            while (count != 0) {
                uint8_t value = hal_stream_read(cpu, y);
                y++;
                a = (uint16_t)((a & 0xFF00u) | value);
                hal_write8(cpu, x, value);
                x++;
                hal_count_dec(cpu);
                count--;
            }
        } else if (operation == 0x20u) {
            cycles += 28 + 12 * command_count;
            uint8_t value = hal_stream_read(cpu, y);
            y++;
            a = (uint16_t)((a & 0xFF00u) | value);
            push16(cpu, y);
            count = cpu_read16(cpu, 0, RUN);
            while (count != 0) {
                hal_write8(cpu, x, value);
                x++;
                count--;
            }
            y = pull16(cpu);
        } else if (operation == 0x40u) {
            cycles += 41 + 15 * command_count;
            uint16_t value = hal_stream_read16(cpu, y);
            y = (uint16_t)(y + 2);
            a = value;
            push16(cpu, y);
            count = cpu_read16(cpu, 0, RUN);
            while (count != 0) {
                hal_write16(cpu, x, value);
                x = (uint16_t)(x + 2);
                count--;
            }
            y = pull16(cpu);
        } else if (operation == 0x60u) {
            cycles += 36 + 14 * command_count;
            uint8_t value = hal_stream_read(cpu, y);
            y++;
            a = (uint16_t)((a & 0xFF00u) | value);
            push16(cpu, y);
            count = cpu_read16(cpu, 0, RUN);
            while (count != 0) {
                hal_write8(cpu, x, (uint8_t)a);
                x++;
                a = (uint16_t)((a & 0xFF00u) | ((a + 1) & 0xFFu));
                count--;
            }
            y = pull16(cpu);
        } else {
            cycles += 38;
            if (operation == 0xA0u) cycles += 16 + 89 * command_count;
            else if (operation == 0xC0u) cycles += 20 + 30 * command_count;
            else {
                cycles += 12 + 30 * command_count;
                if (operation == 0xE0u) cycles += HAL_REFERENCE_FALLTHROUGH_CYCLES;
            }
            cpu_write8(cpu, 0, KIND, operation);
            uint16_t encoded = hal_stream_read16(cpu, y);
            uint16_t reference = (uint16_t)((encoded << 8) | (encoded >> 8));
            reference = (uint16_t)(reference + cpu_read16(cpu, 0, STREAM_ORIGIN));
            a = reference;
            y = (uint16_t)(y + 2);
            push16(cpu, y);
            y = reference;
            operation = cpu_read8(cpu, 0, KIND);
            a = (uint16_t)((a & 0xFF00u) | operation);

            if (operation == 0xA0u) {
                while (count != 0) {
                    uint8_t value = hal_read_output8(cpu, y);
                    cpu_write8(cpu, 0, KIND, value);
                    uint8_t reversed = value;
                    for (unsigned bit = 0; bit < 8; bit++) {
                        uint8_t scratch = cpu_read8(cpu, 0, KIND);
                        cpu_write8(cpu, 0, KIND, (uint8_t)(scratch << 1));
                        uint8_t carry = (uint8_t)(scratch >> 7);
                        reversed = (uint8_t)((reversed >> 1) | (carry << 7));
                    }
                    a = (uint16_t)((a & 0xFF00u) | reversed);
                    hal_write8(cpu, x, reversed);
                    y++;
                    x++;
                    hal_count_dec(cpu);
                    count--;
                }
            } else if (operation == 0xC0u) {
                while (count != 0) {
                    uint8_t value = hal_read_output8(cpu, y);
                    a = (uint16_t)((a & 0xFF00u) | value);
                    hal_write8(cpu, x, value);
                    y--;
                    x++;
                    hal_count_dec(cpu);
                    count--;
                }
            } else {
                while (count != 0) {
                    uint8_t value = hal_read_output8(cpu, y);
                    a = (uint16_t)((a & 0xFF00u) | value);
                    hal_write8(cpu, x, value);
                    y++;
                    x++;
                    hal_count_dec(cpu);
                    count--;
                }
            }
            y = pull16(cpu);
        }
    }

    cpu->P = pull8(cpu);
    cpu_p_to_mirrors(cpu);
    cpu->D = pull16(cpu);
    set_nz16(cpu, cpu->D);
    HalDecodeResult result = {a, x, y, cycles + 14};
    return result;
}

static void surface_add_base(CpuState *cpu) {
    cpu->X = cpu->Y;
    set_nz16(cpu, cpu->X);
    cpu->_flag_C = 0;
    adc16(cpu, read_long16(cpu, ELEVATION_FRACTIONS, cpu->X));
    write_abs16(cpu, FLOOR_FRACTION, cpu->A);
    lda16(cpu, 0);
    adc16(cpu, read_long16(cpu, ELEVATION_LEVELS, cpu->X));
    write_abs16(cpu, FLOOR_LEVEL, cpu->A);
}

static void surface_simple_transform_add(CpuState *cpu, uint16_t value) {
    lda16(cpu, value);
    and16(cpu, 0xFF80u);
    xba(cpu);
    asl_a16(cpu);
    adc16(cpu, 0);
    asl_a16(cpu);
    ldx16(cpu, cpu->A);
    lda16(cpu, read_long16(cpu, SLOPE_HEIGHTS, cpu->X));
    surface_add_base(cpu);
}

static void surface_simple_entry(CpuState *cpu, unsigned selector,
                                 uint16_t x_fract_addr, uint16_t y_fract_addr) {
    if (selector == 0) {
        lda16(cpu, FLOOR_STEP);
        surface_add_base(cpu);
        return;
    }
    uint16_t value;
    if (selector == 1) value = read_abs16(cpu, x_fract_addr);
    else if (selector == 2) value = read_abs16(cpu, y_fract_addr);
    else if (selector == 3) value = (uint16_t)(read_abs16(cpu, x_fract_addr) ^ 0xFFFFu);
    else value = (uint16_t)(read_abs16(cpu, y_fract_addr) ^ 0xFFFFu);
    surface_simple_transform_add(cpu, value);
}

static void surface_diagonal_shared(CpuState *cpu) {
    ror_a16(cpu);
    lsr_a16(cpu);
    lsr_a16(cpu);
    lsr_a16(cpu);
    lsr_a16(cpu);
    lsr_a16(cpu);
    and16(cpu, 0x07FEu);
    ldx16(cpu, cpu->A);
    lda16(cpu, read_long16(cpu, SLOPE_HEIGHTS, cpu->X));
    ldx16(cpu, read_dp16(cpu, SHAPE_INDEX));
    cpu->_flag_C = 1;
    sbc16(cpu, read_long16(cpu, SHAPE_BASES, cpu->X));
    surface_add_base(cpu);
}

static void surface_diagonal_entry(CpuState *cpu, unsigned selector,
                                   uint16_t x_fract_addr, uint16_t y_fract_addr,
                                   int negative_form) {
    uint16_t x_fract = read_abs16(cpu, x_fract_addr);
    uint16_t y_fract = read_abs16(cpu, y_fract_addr);
    if (selector == 5) {
        lda16(cpu, x_fract);
        eor16(cpu, 0xFFFFu);
        if (negative_form) {
            cpu->A = (uint16_t)(cpu->A + 1);
            set_nz16(cpu, cpu->A);
        }
        cpu->_flag_C = 0;
        adc16(cpu, y_fract);
    } else if (selector == 6) {
        lda16(cpu, x_fract);
        eor16(cpu, 0xFFFFu);
        if (negative_form) {
            cpu->A = (uint16_t)(cpu->A + 1);
            set_nz16(cpu, cpu->A);
        }
        cpu_write16(cpu, 0, (uint16_t)(cpu->D + TEMP), cpu->A);
        lda16(cpu, y_fract);
        eor16(cpu, 0xFFFFu);
        if (negative_form) {
            cpu->A = (uint16_t)(cpu->A + 1);
            set_nz16(cpu, cpu->A);
        }
        cpu->_flag_C = 0;
        adc16(cpu, read_dp16(cpu, TEMP));
    } else if (selector == 7) {
        lda16(cpu, y_fract);
        eor16(cpu, 0xFFFFu);
        if (negative_form) {
            cpu->A = (uint16_t)(cpu->A + 1);
            set_nz16(cpu, cpu->A);
        }
        cpu->_flag_C = 0;
        adc16(cpu, x_fract);
    } else {
        lda16(cpu, x_fract);
        cpu->_flag_C = 0;
        adc16(cpu, y_fract);
    }
    surface_diagonal_shared(cpu);
}

static unsigned surface_orientation_cycles(uint16_t orientation) {
    static const unsigned costs[] = {36, 37, 41, 38};
    return costs[orientation & 3];
}

static unsigned surface_simple_entry_cycles(unsigned selector) {
    if (selector == 0) return 41;
    if (selector == 3) return 67;
    return 64;
}

static unsigned surface_diagonal_entry_cycles(unsigned selector) {
    if (selector == 6) return 99;
    if (selector == 8) return 88;
    return 91;
}

static unsigned surface_invalid_cycles(uint16_t orientation, unsigned stage) {
    unsigned cost = surface_orientation_cycles(orientation) + 39 + 36;
    if (stage == 1) return cost + 8;
    if (stage == 2) return cost + 15;
    if (stage == 3) return cost + 22;
    if (stage == 4) return cost + 29;
    return cost + 53;
}

static uint16_t execute_surface_query(CpuState *cpu) {
    uint16_t x_fract = read_abs16(cpu, X_FRACTION);
    ldx16(cpu, x_fract);
    uint16_t y_fract = read_abs16(cpu, Y_FRACTION);
    lda16(cpu, y_fract);
    ldy16(cpu, 0);
    cpu->_flag_C = 0;
    adc16(cpu, read_abs16(cpu, X_FRACTION));
    if (cpu->_flag_C) {
        cpu->Y = (uint16_t)(cpu->Y + 1);
        set_nz16(cpu, cpu->Y);
        cmp16(cpu, x_fract, read_abs16(cpu, Y_FRACTION));
        if (!cpu->_flag_C) {
            cpu->Y = (uint16_t)(cpu->Y + 1);
            set_nz16(cpu, cpu->Y);
        }
    } else {
        cmp16(cpu, x_fract, read_abs16(cpu, Y_FRACTION));
        if (!cpu->_flag_C) ldy16(cpu, 3);
    }
    uint16_t orientation = cpu->Y;
    write_abs16(cpu, ORIENTATION, cpu->Y);

    lda16(cpu, read_abs16(cpu, COURSE_WIDTH));
    xba(cpu);
    ora16(cpu, read_abs16(cpu, Y_CELL));
    cpu_write16(cpu, 0, WRMPYA, cpu->A);
    lda16(cpu, read_abs16(cpu, X_CELL));
    cpu->_flag_C = 0;
    adc16(cpu, cpu_read16(cpu, 0, RDMPYL));
    write_abs16(cpu, CELL, cpu->A);
    ldx16(cpu, cpu->A);

    lda16(cpu, read_abs16(cpu, X_CELL));
    int invalid = 0;
    unsigned invalid_stage = 0;
    if (cpu->_flag_N) {
        invalid = 1;
        invalid_stage = 1;
    }
    if (!invalid) {
        cmp16(cpu, cpu->A, read_abs16(cpu, COURSE_WIDTH));
        if (cpu->_flag_C) {
            invalid = 1;
            invalid_stage = 2;
        }
    }
    if (!invalid) {
        lda16(cpu, read_abs16(cpu, Y_CELL));
        if (cpu->_flag_N) {
            invalid = 1;
            invalid_stage = 3;
        }
    }
    if (!invalid) {
        cmp16(cpu, cpu->A, read_abs16(cpu, COURSE_HEIGHT));
        if (cpu->_flag_C) {
            invalid = 1;
            invalid_stage = 4;
        }
    }

    uint16_t shape = 0;
    if (!invalid) {
        lda16(cpu, read_long16(cpu, WORK_RAM + CELL_ELEVATIONS, cpu->X));
        and16(cpu, 0x00FFu);
        write_abs16(cpu, ELEVATION, cpu->A);
        lda16(cpu, read_long16(cpu, WORK_RAM + CELL_SHAPES, cpu->X));
        and16(cpu, 0x00FFu);
        shape = cpu->A;
        if (shape == 0) {
            invalid = 1;
            invalid_stage = 5;
        }
    }

    if (invalid) {
        write_abs16(cpu, SHAPE, 0);
        write_abs16(cpu, ELEVATION, 0);
        write_abs16(cpu, FLOOR_KIND, 0);
        write_abs16(cpu, FLOOR_FRACTION, 0);
        write_abs16(cpu, FLOOR_LEVEL, 0);
        write_abs16(cpu, SURFACE, 0);
        return (uint16_t)surface_invalid_cycles(orientation, invalid_stage);
    }

    write_abs16(cpu, SHAPE, shape);
    lda16(cpu, read_long16(cpu, WORK_RAM + CELL_FLOOR_KINDS, cpu->X));
    and16(cpu, 0x00FFu);
    write_abs16(cpu, FLOOR_KIND, cpu->A);

    lda16(cpu, read_abs16(cpu, SHAPE));
    asl_a16(cpu);
    cpu_write16(cpu, 0, (uint16_t)(cpu->D + SHAPE_INDEX), cpu->A);
    asl_a16(cpu);
    cpu->_flag_C = 0;
    adc16(cpu, read_abs16(cpu, ORIENTATION));
    asl_a16(cpu);
    ldx16(cpu, cpu->A);
    uint16_t table_offset = cpu->X;
    lda16(cpu, read_long16(cpu, CORNER_SURFACES, cpu->X));
    write_abs16(cpu, SURFACE, cpu->A);

    lda16(cpu, read_abs16(cpu, ELEVATION));
    asl_a16(cpu);
    cpu->Y = cpu->A;
    set_nz16(cpu, cpu->Y);
    lda16(cpu, read_abs16(cpu, SHAPE));
    and16(cpu, 0x0010u);

    if (!cpu->_flag_Z) {
        lda16(cpu, read_long16(cpu, SHAPE_OFFSETS, table_offset));
        if (!cpu->_flag_N) {
            surface_add_base(cpu);
            return (uint16_t)(surface_orientation_cycles(orientation) + 213);
        }
        lda16(cpu, read_abs16(cpu, SURFACE));
        asl_a16(cpu);
        ldx16(cpu, cpu->A);
        unsigned selector = (unsigned)(cpu->X / 2);
        surface_diagonal_entry(cpu, selector,
                               X_FRACTION, Y_FRACTION, 0);
        return (uint16_t)(surface_orientation_cycles(orientation) + 191 +
                          surface_diagonal_entry_cycles(selector));
    }

    ldx16(cpu, read_abs16(cpu, SURFACE));
    lda16(cpu, read_long16(cpu, SURFACE_AXES, cpu->X));
    and16(cpu, 0x00FFu);
    asl_a16(cpu);
    ldx16(cpu, cpu->A);
    unsigned selector = (unsigned)(cpu->X / 2);
    if (selector == 0) {
        lda16(cpu, FLOOR_STEP);
        surface_add_base(cpu);
    } else {
        surface_simple_entry(cpu, selector, X_FRACTION, Y_FRACTION);
    }
    return (uint16_t)(surface_orientation_cycles(orientation) + 190 +
                      surface_simple_entry_cycles(selector));
}

static void sampler_add_base(CpuState *cpu) {
    cpu->X = cpu->Y;
    set_nz16(cpu, cpu->X);
    cpu->_flag_C = 0;
    adc16(cpu, read_long16(cpu, ELEVATION_FRACTIONS, cpu->X));
    write_dp16(cpu, SAMPLE_FLOOR_FRACTION, cpu->A);
    lda16(cpu, 0);
    adc16(cpu, read_long16(cpu, ELEVATION_LEVELS, cpu->X));
    write_dp16(cpu, SAMPLE_FLOOR_LEVEL, cpu->A);
}

static void sampler_simple_transform_add(CpuState *cpu, uint16_t value) {
    lda16(cpu, value);
    and16(cpu, 0xFF80u);
    xba(cpu);
    asl_a16(cpu);
    adc16(cpu, 0);
    asl_a16(cpu);
    ldx16(cpu, cpu->A);
    lda16(cpu, read_long16(cpu, SLOPE_HEIGHTS, cpu->X));
    sampler_add_base(cpu);
}

static void sampler_simple_entry(CpuState *cpu, unsigned selector) {
    if (selector == 0) {
        lda16(cpu, FLOOR_STEP);
        sampler_add_base(cpu);
        return;
    }
    uint16_t value;
    if (selector == 1) value = read_dp16(cpu, SAMPLE_X_FRACTION);
    else if (selector == 2) value = read_dp16(cpu, SAMPLE_Y_FRACTION);
    else if (selector == 3) value = (uint16_t)(read_dp16(cpu, SAMPLE_X_FRACTION) ^ 0xFFFFu);
    else value = (uint16_t)(read_dp16(cpu, SAMPLE_Y_FRACTION) ^ 0xFFFFu);
    sampler_simple_transform_add(cpu, value);
}

static void sampler_diagonal_shared(CpuState *cpu) {
    ror_a16(cpu);
    lsr_a16(cpu);
    lsr_a16(cpu);
    lsr_a16(cpu);
    lsr_a16(cpu);
    lsr_a16(cpu);
    and16(cpu, 0x07FEu);
    ldx16(cpu, cpu->A);
    lda16(cpu, read_long16(cpu, SLOPE_HEIGHTS, cpu->X));
    ldx16(cpu, read_dp16(cpu, SHAPE_INDEX));
    cpu->_flag_C = 1;
    sbc16(cpu, read_long16(cpu, SHAPE_BASES, cpu->X));
    sampler_add_base(cpu);
}

static void sampler_diagonal_entry(CpuState *cpu, unsigned selector) {
    uint16_t x_fract = read_dp16(cpu, SAMPLE_X_FRACTION);
    uint16_t y_fract = read_dp16(cpu, SAMPLE_Y_FRACTION);
    if (selector == 5) {
        lda16(cpu, x_fract);
        eor16(cpu, 0xFFFFu);
        cpu->A = (uint16_t)(cpu->A + 1);
        set_nz16(cpu, cpu->A);
        cpu->_flag_C = 0;
        adc16(cpu, y_fract);
    } else if (selector == 6) {
        lda16(cpu, x_fract);
        eor16(cpu, 0xFFFFu);
        cpu->A = (uint16_t)(cpu->A + 1);
        set_nz16(cpu, cpu->A);
        write_dp16(cpu, TEMP, cpu->A);
        lda16(cpu, y_fract);
        eor16(cpu, 0xFFFFu);
        cpu->A = (uint16_t)(cpu->A + 1);
        set_nz16(cpu, cpu->A);
        cpu->_flag_C = 0;
        adc16(cpu, read_dp16(cpu, TEMP));
    } else if (selector == 7) {
        lda16(cpu, y_fract);
        eor16(cpu, 0xFFFFu);
        cpu->A = (uint16_t)(cpu->A + 1);
        set_nz16(cpu, cpu->A);
        cpu->_flag_C = 0;
        adc16(cpu, x_fract);
    } else {
        lda16(cpu, x_fract);
        cpu->_flag_C = 0;
        adc16(cpu, y_fract);
    }
    sampler_diagonal_shared(cpu);
}

static uint16_t read_abs_indexed16(CpuState *cpu, uint16_t base, uint16_t index) {
    uint32_t lo_adr = (((uint32_t)cpu->DB << 16) + base + index) & 0xFFFFFFu;
    uint32_t hi_adr = (lo_adr + 1) & 0xFFFFFFu;
    uint8_t lo = cpu_read8(cpu, (uint8_t)(lo_adr >> 16), (uint16_t)lo_adr);
    uint8_t hi = cpu_read8(cpu, (uint8_t)(hi_adr >> 16), (uint16_t)hi_adr);
    return (uint16_t)(lo | ((uint16_t)hi << 8));
}

static unsigned sampler_orientation_cycles(uint16_t orientation) {
    static const unsigned costs[] = {31, 32, 36, 33};
    return costs[orientation & 3];
}

static unsigned sampler_simple_entry_cycles(unsigned selector) {
    if (selector == 0) return 39;
    if (selector == 3) return 64;
    return 61;
}

static unsigned sampler_diagonal_entry_cycles(unsigned selector) {
    if (selector == 0) return 87;
    if (selector == 6) return 99;
    if (selector == 8) return 84;
    return 89;
}

static uint16_t execute_surface_sampler(CpuState *cpu) {
    uint16_t x_fract = read_dp16(cpu, SAMPLE_X_FRACTION);
    ldx16(cpu, x_fract);
    uint16_t y_fract = read_dp16(cpu, SAMPLE_Y_FRACTION);
    lda16(cpu, y_fract);
    ldy16(cpu, 0);
    cpu->_flag_C = 0;
    adc16(cpu, read_dp16(cpu, SAMPLE_X_FRACTION));
    if (cpu->_flag_C) {
        cpu->Y = (uint16_t)(cpu->Y + 1);
        set_nz16(cpu, cpu->Y);
        cmp16(cpu, x_fract, read_dp16(cpu, SAMPLE_Y_FRACTION));
        if (!cpu->_flag_C) {
            cpu->Y = (uint16_t)(cpu->Y + 1);
            set_nz16(cpu, cpu->Y);
        }
    } else {
        cmp16(cpu, x_fract, read_dp16(cpu, SAMPLE_Y_FRACTION));
        if (!cpu->_flag_C) ldy16(cpu, 3);
    }
    uint16_t orientation = cpu->Y;
    write_dp16(cpu, SAMPLE_ORIENTATION, cpu->Y);

    lda16(cpu, read_abs16(cpu, COURSE_WIDTH));
    xba(cpu);
    ora16(cpu, read_dp16(cpu, SAMPLE_Y_CELL));
    cpu_write16(cpu, 0, WRMPYA, cpu->A);
    lda16(cpu, read_dp16(cpu, SAMPLE_X_CELL));
    cpu->_flag_C = 0;
    adc16(cpu, cpu_read16(cpu, 0, RDMPYL));
    write_dp16(cpu, SAMPLE_CELL, cpu->A);
    ldx16(cpu, cpu->A);

    lda16(cpu, read_abs_indexed16(cpu, CELL_ELEVATIONS, cpu->X));
    and16(cpu, 0x00FFu);
    write_dp16(cpu, SAMPLE_ELEVATION, cpu->A);
    lda16(cpu, read_abs_indexed16(cpu, CELL_SHAPES, cpu->X));
    and16(cpu, 0x00FFu);
    uint16_t shape = cpu->A;
    if (shape == 0) {
        write_dp16(cpu, SAMPLE_FLOOR_FRACTION, 0);
        write_dp16(cpu, SAMPLE_FLOOR_LEVEL, 0);
        write_dp16(cpu, SAMPLE_SHAPE, 0);
        write_dp16(cpu, SAMPLE_SURFACE, 0);
        write_dp16(cpu, SAMPLE_ELEVATION, 0);
        write_dp16(cpu, SAMPLE_FLOOR_KIND, 0);
        return (uint16_t)(sampler_orientation_cycles(orientation) + 92);
    }

    write_dp16(cpu, SAMPLE_SHAPE, shape);
    lda16(cpu, read_abs_indexed16(cpu, CELL_FLOOR_KINDS, cpu->X));
    and16(cpu, 0x00FFu);
    write_dp16(cpu, SAMPLE_FLOOR_KIND, cpu->A);

    lda16(cpu, read_dp16(cpu, SAMPLE_SHAPE));
    asl_a16(cpu);
    write_dp16(cpu, SHAPE_INDEX, cpu->A);
    asl_a16(cpu);
    cpu->_flag_C = 0;
    adc16(cpu, read_dp16(cpu, SAMPLE_ORIENTATION));
    asl_a16(cpu);
    ldx16(cpu, cpu->A);
    uint16_t table_offset = cpu->X;
    lda16(cpu, read_long16(cpu, CORNER_SURFACES, cpu->X));
    write_dp16(cpu, SAMPLE_SURFACE, cpu->A);

    lda16(cpu, read_dp16(cpu, SAMPLE_ELEVATION));
    asl_a16(cpu);
    cpu->Y = cpu->A;
    set_nz16(cpu, cpu->Y);
    lda16(cpu, read_dp16(cpu, SAMPLE_SHAPE));
    and16(cpu, 0x0010u);

    if (!cpu->_flag_Z) {
        lda16(cpu, read_long16(cpu, SHAPE_OFFSETS, table_offset));
        if (!cpu->_flag_N) {
            sampler_add_base(cpu);
            return (uint16_t)(sampler_orientation_cycles(orientation) + 174);
        }
        lda16(cpu, read_dp16(cpu, SAMPLE_SURFACE));
        asl_a16(cpu);
        ldx16(cpu, cpu->A);
        unsigned selector = (unsigned)(cpu->X / 2);
        sampler_diagonal_entry(cpu, selector);
        return (uint16_t)(sampler_orientation_cycles(orientation) + 153 +
                          sampler_diagonal_entry_cycles(selector));
    }

    ldx16(cpu, read_dp16(cpu, SAMPLE_SURFACE));
    lda16(cpu, read_long16(cpu, SURFACE_AXES, cpu->X));
    and16(cpu, 0x00FFu);
    asl_a16(cpu);
    ldx16(cpu, cpu->A);
    unsigned selector = (unsigned)(cpu->X / 2);
    sampler_simple_entry(cpu, selector);
    return (uint16_t)(sampler_orientation_cycles(orientation) + 152 +
                      sampler_simple_entry_cycles(selector));
}

static uint16_t execute_edge_query(CpuState *cpu) {
    uint16_t mask = read_long16(cpu, FENCE_MASKS, cpu->X);
    lda16(cpu, mask);
    and16(cpu, read_abs_indexed16(cpu, CELL_FENCES, cpu->Y));
    and16(cpu, 0x000Fu);
    if (cpu->_flag_Z) return 24;

    lda16(cpu, read_dp16(cpu, TO_SIDE));
    write_abs16(cpu, EDGE_SIDE, cpu->A);
    lda16(cpu, read_abs16(cpu, OLD_SHAPE));
    asl_a16(cpu);
    asl_a16(cpu);
    adc16(cpu, read_dp16(cpu, TO_SIDE));
    ldx16(cpu, cpu->A);
    lda16(cpu, read_long16(cpu, FENCE_RESPONSES, cpu->X));
    and16(cpu, 0x00FFu);
    write_abs16(cpu, FENCE_RESPONSE, cpu->A);
    return 61;
}

static RecompReturn finish_long_call(CpuState *cpu) {
    cpu_mirrors_to_p(cpu);
    (void)pull8(cpu);
    (void)pull8(cpu);
    (void)pull8(cpu);
    return RECOMP_RETURN_NORMAL;
}

static RecompReturn finish_short_call(CpuState *cpu) {
    cpu_mirrors_to_p(cpu);
    (void)pull8(cpu);
    (void)pull8(cpu);
    return RECOMP_RETURN_NORMAL;
}

RecompReturn KdcHleCourseSurfaceQuery(CpuState *cpu) {
    uint16_t cycles = execute_surface_query(cpu);
    kdc_charge_cycles(cpu, cycles);
    return finish_long_call(cpu);
}

RecompReturn KdcHleCourseEdgeQuery(CpuState *cpu) {
    uint16_t cycles = execute_edge_query(cpu);
    kdc_charge_cycles(cpu, cycles);
    return finish_short_call(cpu);
}

static RecompReturn surface_simple_hle(CpuState *cpu, unsigned selector) {
    surface_simple_entry(cpu, selector, X_FRACTION, Y_FRACTION);
    kdc_charge_cycles(cpu, surface_simple_entry_cycles(selector));
    return finish_long_call(cpu);
}

static RecompReturn surface_diagonal_hle(CpuState *cpu, unsigned selector) {
    surface_diagonal_entry(cpu, selector, X_FRACTION, Y_FRACTION, 0);
    kdc_charge_cycles(cpu, surface_diagonal_entry_cycles(selector));
    return finish_long_call(cpu);
}

RecompReturn KdcHleCourseSurfaceFlat(CpuState *cpu) {
    return surface_simple_hle(cpu, 0);
}

RecompReturn KdcHleCourseSurfaceX(CpuState *cpu) {
    return surface_simple_hle(cpu, 1);
}

RecompReturn KdcHleCourseSurfaceY(CpuState *cpu) {
    return surface_simple_hle(cpu, 2);
}

RecompReturn KdcHleCourseSurfaceInverseX(CpuState *cpu) {
    return surface_simple_hle(cpu, 3);
}

RecompReturn KdcHleCourseSurfaceInverseY(CpuState *cpu) {
    return surface_simple_hle(cpu, 4);
}

RecompReturn KdcHleCourseSurfaceDiagonalSumZero(CpuState *cpu) {
    return surface_diagonal_hle(cpu, 0);
}

RecompReturn KdcHleCourseSurfaceDiagonalSum(CpuState *cpu) {
    return surface_diagonal_hle(cpu, 8);
}

RecompReturn KdcHleCourseSurfaceDiagonalInverseX(CpuState *cpu) {
    return surface_diagonal_hle(cpu, 5);
}

RecompReturn KdcHleCourseSurfaceDiagonalInverseY(CpuState *cpu) {
    return surface_diagonal_hle(cpu, 7);
}

RecompReturn KdcHleCourseSurfaceDiagonalInverseBoth(CpuState *cpu) {
    return surface_diagonal_hle(cpu, 6);
}

RecompReturn KdcHleCourseSurfaceSampler(CpuState *cpu) {
    uint16_t cycles = execute_surface_sampler(cpu);
    kdc_charge_cycles(cpu, cycles);
    return finish_long_call(cpu);
}

static RecompReturn sampler_simple_hle(CpuState *cpu, unsigned selector) {
    sampler_simple_entry(cpu, selector);
    kdc_charge_cycles(cpu, sampler_simple_entry_cycles(selector));
    return finish_long_call(cpu);
}

static RecompReturn sampler_diagonal_hle(CpuState *cpu, unsigned selector) {
    sampler_diagonal_entry(cpu, selector);
    kdc_charge_cycles(cpu, sampler_diagonal_entry_cycles(selector));
    return finish_long_call(cpu);
}

RecompReturn KdcHleCourseSamplerFlat(CpuState *cpu) {
    return sampler_simple_hle(cpu, 0);
}

RecompReturn KdcHleCourseSamplerX(CpuState *cpu) {
    return sampler_simple_hle(cpu, 1);
}

RecompReturn KdcHleCourseSamplerY(CpuState *cpu) {
    return sampler_simple_hle(cpu, 2);
}

RecompReturn KdcHleCourseSamplerInverseX(CpuState *cpu) {
    return sampler_simple_hle(cpu, 3);
}

RecompReturn KdcHleCourseSamplerInverseY(CpuState *cpu) {
    return sampler_simple_hle(cpu, 4);
}

RecompReturn KdcHleCourseSamplerDiagonalSumZero(CpuState *cpu) {
    return sampler_diagonal_hle(cpu, 0);
}

RecompReturn KdcHleCourseSamplerDiagonalSum(CpuState *cpu) {
    return sampler_diagonal_hle(cpu, 8);
}

RecompReturn KdcHleCourseSamplerDiagonalInverseX(CpuState *cpu) {
    return sampler_diagonal_hle(cpu, 5);
}

RecompReturn KdcHleCourseSamplerDiagonalInverseY(CpuState *cpu) {
    return sampler_diagonal_hle(cpu, 7);
}

RecompReturn KdcHleCourseSamplerDiagonalInverseBoth(CpuState *cpu) {
    return sampler_diagonal_hle(cpu, 6);
}

static HalDecodeResult decode_course_stream(CpuState *cpu, uint32_t table,
                                            uint16_t index, uint16_t destination) {
    uint16_t source = read_long16(cpu, table, index);
    uint16_t bank_word = read_long16(cpu, table + 2, index);
    return decode_hal_stream(cpu, bank_word, source, destination);
}

static HalDecodeResult decode_course_stream_call(CpuState *cpu, uint32_t table,
                                                 uint16_t index, uint16_t destination,
                                                 uint16_t return_minus_one) {
    push_jsl_frame(cpu, cpu->PB, return_minus_one);
    HalDecodeResult result = decode_course_stream(cpu, table, index, destination);
    pop_jsl_frame(cpu);
    return result;
}

RecompReturn KdcHleCourseStreamDecode(CpuState *cpu) {
    if (interp_bridge_has_direct_paired_bounce()) {
        return interp_bridge_lle_yield_unwind(
            cpu, ((uint32_t)cpu->PB << 16) | (uint16_t)AT(KdcHleCourseStreamDecode));
    }
    HalDecodeResult result = decode_hal_stream(cpu, cpu->A, cpu->X, cpu->Y);
    cpu->A = result.a;
    cpu->X = result.x;
    cpu->Y = result.y;
    kdc_charge_cycles(cpu, result.cycles);
    return finish_long_call(cpu);
}

RecompReturn KdcHleCourseCollisionLoad(CpuState *cpu) {
    if (interp_bridge_has_direct_paired_bounce()) {
        return interp_bridge_lle_yield_unwind(
            cpu, ((uint32_t)cpu->PB << 16) | (uint16_t)AT(KdcHleCourseCollisionLoad));
    }
    write_abs16(cpu, CELL_SHAPES, 0);
    for (uint32_t addr = CELL_SHAPES + 1; addr <= CELL_COUNT + 1; addr++) {
        (void)read_abs8(cpu, (uint16_t)(addr - 1));
        write_abs8(cpu, (uint16_t)addr, 0);
    }

    uint16_t index3 = read_abs16(cpu, MAP_LONG);
    uint16_t header_offset = read_long16(cpu, MAP_PARAMETERS, index3);
    uint16_t header_bank_word = read_long16(cpu, MAP_PARAMETERS + 2, index3);
    write_dp16(cpu, DP_HEADER, header_offset);
    write_dp16(cpu, DP_HEADER_BANK, header_bank_word);
    for (uint16_t y = 0; y < MAP_HEADER_BYTES; y = (uint16_t)(y + 2)) {
        uint16_t indirect_offset = cpu_read16(cpu, 0, (uint16_t)(cpu->D + DP_HEADER));
        uint8_t indirect_bank = cpu_read8(cpu, 0, (uint16_t)(cpu->D + DP_HEADER_BANK));
        uint32_t adr = ((((uint32_t)indirect_bank << 16) | indirect_offset) + y) & 0xFFFFFFu;
        uint16_t value = cpu_read16(cpu, (uint8_t)(adr >> 16), (uint16_t)adr);
        write_abs16(cpu, (uint16_t)(CELL_COUNT + y), value);
    }

    write_abs16(cpu, COURSE_ORIGIN_X, 0);
    lda16(cpu, read_abs16(cpu, COURSE_PIXEL_WIDTH));
    asl_a16(cpu);
    asl_a16(cpu);
    asl_a16(cpu);
    write_abs16(cpu, COURSE_PIXEL_WIDTH, cpu->A);
    lda16(cpu, read_abs16(cpu, COURSE_PIXEL_HEIGHT));
    asl_a16(cpu);
    asl_a16(cpu);
    asl_a16(cpu);
    write_abs16(cpu, COURSE_PIXEL_HEIGHT, cpu->A);
    uint8_t final_carry = cpu->_flag_C;

    HalDecodeResult result;
    uint32_t stream_cycles = 0;
    index3 = read_abs16(cpu, MAP_LONG);
    result = decode_course_stream_call(cpu, MAP_SHAPE_STREAMS, index3, CELL_SHAPES, SHAPES_DECODED);
    stream_cycles += result.cycles;
    index3 = read_abs16(cpu, MAP_LONG);
    result = decode_course_stream_call(cpu, MAP_FLOOR_KIND_STREAMS, index3, CELL_FLOOR_KINDS,
                                       FLOOR_KINDS_DECODED);
    stream_cycles += result.cycles;
    index3 = read_abs16(cpu, MAP_LONG);
    result = decode_course_stream_call(cpu, MAP_ELEVATION_STREAMS, index3, CELL_ELEVATIONS,
                                       ELEVATIONS_DECODED);
    stream_cycles += result.cycles;
    index3 = read_abs16(cpu, MAP_LONG);
    result = decode_course_stream_call(cpu, MAP_FENCE_STREAMS, index3, CELL_FENCES, FENCES_DECODED);
    stream_cycles += result.cycles;
    index3 = read_abs16(cpu, MAP_LONG);
    result = decode_course_stream_call(cpu, MAP_OCCLUSION_STREAMS, index3, OCCLUSION_RECORDS,
                                       OCCLUSION_DECODED);
    stream_cycles += result.cycles;

    cpu->A = result.a;
    cpu->X = result.x;
    cpu->Y = result.y;
    cpu->_flag_C = final_carry;
    cpu->_flag_N = 0;
    cpu->_flag_Z = 1;
    kdc_charge_cycles(cpu, 57963 + stream_cycles);
    return finish_long_call(cpu);
}

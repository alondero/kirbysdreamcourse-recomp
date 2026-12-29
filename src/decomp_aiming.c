#include "decomp_aiming.h"
#include "decomp_routines.h"
#include "decomp_scene_memory.h"
#include "snes/snes_regs.h"
#include "course_collision.h"

#include <stdint.h>

#ifdef KDC_AIMING_TEST_TRACE
#include <stdio.h>
#include <stdlib.h>
#endif

/* The names of decomp_aim_preview.c, which covers the same routines. */
#define SLOPE_PULL_X 0x819e85u
#define SLOPE_PULL_Y 0x819e97u

enum { THIS_BANK = 0x810000 };              /* where the recovered routines are */

enum {
    PRODUCT = 0x389e, PRODUCT_HIGH = 0x38a0, GRAVITY = 0xda38,
    POINT_X = 0xbb46, POINT_Y = 0xc346, POINT_Z = 0xcb46,

    /* Sprite lists of the points and markers. */
    ART_POINT_AIR_WET = 0x8f39, ART_POINT_GROUND_WET = 0x8f52, ART_BALL = 0x8f57,
    ART_BALL_ALTERNATE = 0x8f61, ART_IN_WATER = 0x8f6b, ART_EDGE = 0x8f75,

    MAX_STEP_UP = 0x2d41,                   /* the ball climbs an edge lower than this */

    /* STEP_EVENT: what happened in a step. */
    EVENT_BOUNCE = 1, EVENT_WALL = 2, EVENT_EDGE = 3, EVENT_DROP = 4,

    /* PREVIEW_KIND */
    PATH_ROLLS = 0, PATH_FLIES = 1, PATH_BOUNCES = 2,
};

enum {                                      /* direct page */
    /* The course position to project. */
    PLACE_X_FRACTION = 0x40, PLACE_X_CELL = 0x42, PLACE_Y_FRACTION = 0x44,
    PLACE_Y_CELL = 0x46, PLACE_Z_FRACTION = 0x48, PLACE_Z_LEVEL = 0x4a,
    /* Launch. */
    LAUNCH_LOFT = 0x00, GROUND_SPEED = 0x02, STRENGTH = 0x04,
    /* Spin: a part of it, the speed that a lofted ball curls with, and the two choices. */
    CURL = 0x00, CURL_SPEED = 0x02, SIDE_CHOICE = 0x04, AHEAD_CHOICE = 0x06,
    /* One step. */
    SURFACE_INDEX = 0x80, RISE_X = 0x82, RISE_Y = 0x84, CLIMB_X = 0x86, DRAG_X = 0x88,
    DRAG_Y = 0x8a, SCALED = 0x90, SCALED_HIGH = 0x92, TEMP = 0xb0,
    /* Points and markers: the word offset in their arrays, and the sprite list. */
    ART = 0x10, POINT_INDEX = 0x14, MARKER_INDEX = 0x14,
    /* Where the ball crossed the border of the course. */
    BORDER_X_FRACTION = 0xb0, BORDER_X_CELL = 0xb2, BORDER_Y_FRACTION = 0xb4,
    BORDER_Y_CELL = 0xb6,
};

static void aiming_charge_access(CpuState *cpu, uint8_t bank, uint16_t addr) {
    uint32_t speed = cpu_region_speed(((uint32_t)bank << 16) | addr);
    if (speed > 6) cpu->master_cycles += speed - 6;
}

static uint8_t aiming_cpu_read8(CpuState *cpu, uint8_t bank, uint16_t addr) {
    aiming_charge_access(cpu, bank, addr);
    return cpu_read8(cpu, bank, addr);
}

static uint16_t aiming_cpu_read16(CpuState *cpu, uint8_t bank, uint16_t addr) {
    uint8_t lo = aiming_cpu_read8(cpu, bank, addr);
    uint8_t hi = aiming_cpu_read8(cpu, bank, (uint16_t)(addr + 1));
    return (uint16_t)(lo | ((uint16_t)hi << 8));
}

static void aiming_cpu_write8(CpuState *cpu, uint8_t bank, uint16_t addr, uint8_t value) {
    aiming_charge_access(cpu, bank, addr);
    cpu_write8(cpu, bank, addr, value);
}

static void aiming_cpu_write16(CpuState *cpu, uint8_t bank, uint16_t addr, uint16_t value) {
    aiming_cpu_write8(cpu, bank, addr, (uint8_t)value);
    aiming_cpu_write8(cpu, bank, (uint16_t)(addr + 1), (uint8_t)(value >> 8));
}

#define cpu_read8 aiming_cpu_read8
#define cpu_read16 aiming_cpu_read16
#define cpu_write8 aiming_cpu_write8
#define cpu_write16 aiming_cpu_write16

static void charge_cycles(CpuState *cpu, unsigned cycles) {
    cpu->cycles += cycles;
    cpu->master_cycles += (uint64_t)cycles * 6;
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

static uint16_t read_absx16(CpuState *cpu, uint16_t addr) {
    uint32_t effective = ((uint32_t)cpu->DB << 16) + addr + cpu->X;
    return cpu_read16(cpu, (uint8_t)(effective >> 16), (uint16_t)effective);
}

static void write_absx16(CpuState *cpu, uint16_t addr, uint16_t value) {
    uint32_t effective = ((uint32_t)cpu->DB << 16) + addr + cpu->X;
    cpu_write16(cpu, (uint8_t)(effective >> 16), (uint16_t)effective, value);
}

static uint16_t read_long16(CpuState *cpu, uint32_t base, uint16_t index) {
    uint32_t lo_adr = (base + index) & 0xffffffu;
    uint32_t hi_adr = (lo_adr + 1) & 0xffffffu;
    uint8_t lo = cpu_read8(cpu, (uint8_t)(lo_adr >> 16), (uint16_t)lo_adr);
    uint8_t hi = cpu_read8(cpu, (uint8_t)(hi_adr >> 16), (uint16_t)hi_adr);
    return (uint16_t)(lo | ((uint16_t)hi << 8));
}

static uint16_t read_dp16(CpuState *cpu, uint8_t addr) {
    return cpu_read16(cpu, 0, (uint16_t)(cpu->D + addr));
}

static void write_dp16(CpuState *cpu, uint8_t addr, uint16_t value) {
    cpu_write16(cpu, 0, (uint16_t)(cpu->D + addr), value);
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

static void cmp16(CpuState *cpu, uint16_t a, uint16_t value) {
    uint16_t result = (uint16_t)(a - value);
    cpu->_flag_C = a >= value;
    set_nz16(cpu, result);
}

static void adc16(CpuState *cpu, uint16_t value) {
    uint32_t result = (uint32_t)cpu->A + value + (cpu->_flag_C != 0);
    uint16_t r16 = (uint16_t)result;
    cpu->_flag_V = (~(cpu->A ^ value) & (cpu->A ^ r16) & 0x8000u) != 0;
    cpu->_flag_C = result > 0xffffu;
    cpu->A = r16;
    set_nz16(cpu, cpu->A);
}

static void sbc16(CpuState *cpu, uint16_t value) {
    uint16_t inverted = (uint16_t)~value;
    uint32_t result = (uint32_t)cpu->A + inverted + (cpu->_flag_C != 0);
    uint16_t result16 = (uint16_t)result;
    cpu->_flag_V = (~(cpu->A ^ inverted) & (cpu->A ^ result16) & 0x8000u) != 0;
    cpu->_flag_C = result > 0xffffu;
    cpu->A = result16;
    set_nz16(cpu, cpu->A);
}

static uint16_t inc16(CpuState *cpu, uint16_t value) {
    uint16_t result = (uint16_t)(value + 1);
    set_nz16(cpu, result);
    return result;
}

static uint16_t dec16(CpuState *cpu, uint16_t value) {
    uint16_t result = (uint16_t)(value - 1);
    set_nz16(cpu, result);
    return result;
}

static void inc_abs16(CpuState *cpu, uint16_t addr) {
    write_abs16(cpu, addr, inc16(cpu, read_abs16(cpu, addr)));
}

static void dec_abs16(CpuState *cpu, uint16_t addr) {
    write_abs16(cpu, addr, dec16(cpu, read_abs16(cpu, addr)));
}

static uint8_t pull8(CpuState *cpu) {
    cpu->S = (uint16_t)(cpu->S + 1);
    return cpu_read8(cpu, 0, cpu->S);
}

static void push16(CpuState *cpu, uint16_t value) {
    cpu->S = (uint16_t)(cpu->S - 1);
    cpu_write16(cpu, 0, cpu->S, value);
    cpu->S = (uint16_t)(cpu->S - 1);
}

static uint16_t pull16(CpuState *cpu) {
    uint16_t value;
    cpu->S = (uint16_t)(cpu->S + 1);
    value = cpu_read16(cpu, 0, cpu->S);
    cpu->S = (uint16_t)(cpu->S + 1);
    set_nz16(cpu, value);
    return value;
}

static void adc16_with_carry(CpuState *cpu, uint16_t *acc, uint16_t value) {
    uint32_t result = (uint32_t)*acc + value + (cpu->_flag_C != 0);
    uint16_t result16 = (uint16_t)result;
    cpu->_flag_V = (~(*acc ^ value) & (*acc ^ result16) & 0x8000u) != 0;
    cpu->_flag_C = result > 0xffffu;
    *acc = result16;
}

static void and16(CpuState *cpu, uint16_t value) {
    cpu->A &= value;
    set_nz16(cpu, cpu->A);
}

static void ora16(CpuState *cpu, uint16_t value) {
    cpu->A |= value;
    set_nz16(cpu, cpu->A);
}

static void lsr16(CpuState *cpu) {
    cpu->_flag_C = (cpu->A & 1) != 0;
    cpu->A >>= 1;
    set_nz16(cpu, cpu->A);
}

static void xba16(CpuState *cpu) {
    cpu->A = (uint16_t)((cpu->A >> 8) | (cpu->A << 8));
    cpu->_flag_Z = (cpu->A & 0xffu) == 0;
    cpu->_flag_N = (cpu->A & 0x80u) != 0;
}

static void finish_long_call(CpuState *cpu) {
    cpu_mirrors_to_p(cpu);
    (void)pull8(cpu);
    (void)pull8(cpu);
    (void)pull8(cpu);
}

/* Every delegated call site in this module sits in bank $81, so the caller
 * identity passed to the seam is the exact resumption point in that bank. */
static void call_original(CpuState *cpu, uint32_t target, uint16_t return_minus_one,
                          uint8_t frame_size) {
    uint32_t source = THIS_BANK | (uint16_t)(return_minus_one + 1u);
    KdcAimingOriginalCall(cpu, target, source, return_minus_one, frame_size);
}

/* Whole-routine fallback for CPU states the native implementation does not
 * cover.  The caller's long frame is already on the stack, exactly as the
 * original $81:A9B8 entry expects, so the seam is told not to push another. */
static RecompReturn run_original_preview(CpuState *cpu) {
    KdcAimingOriginalCall(cpu, AT(KdcHleAimPath), AT(KdcHleAimPath), 0, 0);
    return RECOMP_RETURN_NORMAL;
}

static void call_owned_surface_query(CpuState *cpu, uint16_t return_minus_one) {
    cpu_write8(cpu, 0, cpu->S, 0x81);
    cpu->S = (uint16_t)(cpu->S - 1);
    cpu_write8(cpu, 0, cpu->S, (uint8_t)(return_minus_one >> 8));
    cpu->S = (uint16_t)(cpu->S - 1);
    cpu_write8(cpu, 0, cpu->S, (uint8_t)return_minus_one);
    cpu->S = (uint16_t)(cpu->S - 1);
    (void)KdcHleCourseSurfaceQuery(cpu);
}

static uint32_t read_mode7_product24(CpuState *cpu) {
    uint32_t lo = cpu_read8(cpu, 0, MPYL);
    uint32_t mid = cpu_read8(cpu, 0, MPYM);
    uint32_t hi = cpu_read8(cpu, 0, MPYL + 2);
    uint32_t product = lo | (mid << 8) | (hi << 16);
    return (product & 0x800000u) ? product | 0xff000000u : product;
}

/* Signed 16x8-bit multiplication using the Mode 7 multiplier at $80:A342. */
static void multiply_signed16x8(CpuState *cpu) {
    uint16_t multiplicand = cpu->A;
    uint8_t multiplier = (uint8_t)cpu->X;
    uint8_t high;
    uint16_t low;

    cpu_write8(cpu, 0, M7A, (uint8_t)multiplicand);
    cpu_write8(cpu, 0, M7A, (uint8_t)(multiplicand >> 8));
    cpu_write8(cpu, 0, M7B, multiplier);
    cpu_write8(cpu, 0, M7B, multiplier);

    high = cpu_read8(cpu, 0, MPYL + 2);
    write_abs8(cpu, PRODUCT_HIGH, high);
    low = cpu_read16(cpu, 0, MPYL);
    write_abs16(cpu, PRODUCT, low);
    lda16(cpu, low);
    charge_cycles(cpu, 57);
}

/*
 * Signed 16x16-bit multiplication at $80:A378.  The original uses the
 * Mode 7 signed 16x8-bit multiplier once for each multiplier byte and
 * repairs the low-byte signedness with a middle-word correction.  Keep
 * the same register writes, stack residue, scratch layout, and final
 * processor flags; those are observable to callers even though the
 * arithmetic result is simply (int16_t)A * (int16_t)X.
 */
static void multiply_signed16(CpuState *cpu) {
    uint16_t multiplicand = cpu->A;
    uint16_t multiplier = cpu->X;
    uint16_t caller_y = cpu->Y;
    uint16_t low_word;
    uint16_t high_word;
    uint32_t low_product;
    uint32_t high_product;
    uint16_t addend;
    uint16_t middle;
    unsigned correction_carry = 0;
    unsigned cycles = 138;

    push16(cpu, caller_y);
    cpu->Y = multiplicand;
    set_nz16(cpu, cpu->Y);

    cpu_write8(cpu, 0, M7A, (uint8_t)multiplicand);
    cpu_write8(cpu, 0, M7A, (uint8_t)(multiplicand >> 8));
    cpu_write8(cpu, 0, M7B, (uint8_t)multiplier);
    low_product = read_mode7_product24(cpu);
    if (low_product & 0x800000u) cycles += 2;

    low_word = (uint16_t)low_product;
    high_word = (uint16_t)((low_product >> 16) & 0xffffu);
    write_abs16(cpu, PRODUCT, low_word);
    write_abs16(cpu, PRODUCT_HIGH, high_word);

    cpu_write8(cpu, 0, M7B, (uint8_t)(multiplier >> 8));
    high_product = read_mode7_product24(cpu);

    cpu->_flag_C = 0;
    addend = (uint16_t)((high_product & 0xffu) << 8);
    adc16_with_carry(cpu, &low_word, addend);
    write_abs16(cpu, PRODUCT, low_word);

    adc16_with_carry(cpu, &high_word, (uint16_t)((high_product >> 8) & 0xffffu));
    write_abs16(cpu, PRODUCT_HIGH, high_word);

    if (multiplier & 0x80u) {
        middle = read_abs16(cpu, PRODUCT_MID);
        cpu->_flag_C = 0;
        adc16_with_carry(cpu, &middle, multiplicand);
        write_abs16(cpu, PRODUCT_MID, middle);
        cycles += 21;
        correction_carry = cpu->_flag_C != 0;
        if (correction_carry) {
            write_abs16(cpu, PRODUCT_TOP, inc16(cpu, read_abs16(cpu, PRODUCT_TOP)));
            cycles += 7;
        }
        if (multiplicand & 0x8000u) {
            write_abs16(cpu, PRODUCT_TOP, dec16(cpu, read_abs16(cpu, PRODUCT_TOP)));
            cycles += 7;
        }
        cpu->A = multiplicand;
    } else {
        cpu->A = 0;
    }

    cpu->Y = pull16(cpu);
    charge_cycles(cpu, cycles);
    cpu->master_cycles += 32;
}
static uint16_t rol16_value(CpuState *cpu, uint16_t value) {
    uint8_t carry = (uint8_t)(cpu->_flag_C != 0);
    cpu->_flag_C = (value & 0x8000u) != 0;
    value = (uint16_t)((value << 1) | carry);
    set_nz16(cpu, value);
    return value;
}

static void rol_abs16(CpuState *cpu, uint16_t addr) {
    write_abs16(cpu, addr, rol16_value(cpu, read_abs16(cpu, addr)));
}

static uint16_t ror16_value(CpuState *cpu, uint16_t value) {
    uint16_t high = cpu->_flag_C ? 0x8000u : 0;
    cpu->_flag_C = (value & 1) != 0;
    value = (uint16_t)((value >> 1) | high);
    set_nz16(cpu, value);
    return value;
}

/* Power/loft speed coefficient lookup and scaling at $81:C2E9. */
static void prepare_speed_coefficient(CpuState *cpu) {
    uint16_t index = (uint16_t)(cpu->A << 1);
    uint16_t scale;
    unsigned loft_table;

    cpu->_flag_C = (cpu->A & 0x8000u) != 0;
    cpu->X = index;
    set_nz16(cpu, cpu->X);

    scale = read_long16(cpu, SHOT_POWERS, cpu->X);
    lda16(cpu, scale);
    ldy16(cpu, read_abs16(cpu, LOFT));
    loft_table = !cpu->_flag_Z;
    if (loft_table) {
        scale = read_long16(cpu, SHOT_POWERS_LOFTED, cpu->X);
        lda16(cpu, scale);
    }
    ldx16(cpu, cpu->A);
    lda16(cpu, read_long16(cpu, SHOT_SPEED_UNIT, 0));
    multiply_signed16(cpu);

    lda16(cpu, read_abs16(cpu, PRODUCT_HIGH));
    rol_abs16(cpu, 0x389e);
    cpu->A = rol16_value(cpu, cpu->A);
    rol_abs16(cpu, 0x389e);
    cpu->A = rol16_value(cpu, cpu->A);
    write_abs16(cpu, SHOT_SPEED, cpu->A);
    charge_cycles(cpu, loft_table ? 75 : 70);
}

static uint16_t asl16_value(CpuState *cpu, uint16_t value) {
    cpu->_flag_C = (value & 0x8000u) != 0;
    value = (uint16_t)(value << 1);
    set_nz16(cpu, value);
    return value;
}

static void asl_abs16(CpuState *cpu, uint16_t addr) {
    write_abs16(cpu, addr, asl16_value(cpu, read_abs16(cpu, addr)));
}

static void eor16(CpuState *cpu, uint16_t value) {
    cpu->A ^= value;
    set_nz16(cpu, cpu->A);
}

/* Trigonometric table lookups at $80:A4B3 (cosine) and $80:A4BA (sine). */
static uint16_t lookup_trig(CpuState *cpu, uint32_t table) {
    cpu->A = asl16_value(cpu, cpu->A);
    cpu->X = cpu->A;
    set_nz16(cpu, cpu->X);
    lda16(cpu, read_long16(cpu, table, cpu->X));
    charge_cycles(cpu, 16);
    return cpu->A;
}

/* Signed fixed-point horizontal component scaling at $81:BA63. */
static void scale_horizontal_component(CpuState *cpu) {
    uint8_t pushed_p;
    unsigned negative;

    cpu->X = read_dp16(cpu, GROUND_SPEED);
    set_nz16(cpu, cpu->X);
    multiply_signed16(cpu);

    lda16(cpu, read_abs16(cpu, PRODUCT_HIGH));
    negative = cpu->_flag_N != 0;
    cpu_mirrors_to_p(cpu);
    pushed_p = cpu->P;
    cpu_write8(cpu, 0, cpu->S, pushed_p);
    cpu->S = (uint16_t)(cpu->S - 1);

    if (cpu->_flag_N) {
        lda16(cpu, read_abs16(cpu, PRODUCT));
        eor16(cpu, 0xffffu);
        write_abs16(cpu, PRODUCT, cpu->A);
        lda16(cpu, read_abs16(cpu, PRODUCT_HIGH));
        eor16(cpu, 0xffffu);
    }

    asl_abs16(cpu, 0x389e);
    cpu->A = rol16_value(cpu, cpu->A);

    cpu->S = (uint16_t)(cpu->S + 1);
    cpu->P = cpu_read8(cpu, 0, cpu->S);
    cpu_p_to_mirrors(cpu);
    (void)pushed_p;

    if (cpu->_flag_N) {
        eor16(cpu, 0xffffu);
        cpu->A = inc16(cpu, cpu->A);
    }
    charge_cycles(cpu, negative ? 70 : 46);
}

static void store_spin_output(CpuState *cpu) {
    ldx16(cpu, read_abs16(cpu, TURN_PLAYER));
    lda16(cpu, read_abs16(cpu, SPIN_Y));
    write_absx16(cpu, PLAYER_SPIN_Y, cpu->A);
    lda16(cpu, read_abs16(cpu, SPIN_X));
    write_absx16(cpu, PLAYER_SPIN_X, cpu->A);
    lda16(cpu, read_abs16(cpu, SPINNING));
    write_absx16(cpu, PLAYER_SPINNING, cpu->A);
    ldx16(cpu, read_abs16(cpu, WAITING_PLAYER));
    write_absx16(cpu, PLAYER_SPIN_X, 0);
    write_absx16(cpu, PLAYER_SPIN_Y, 0);
    write_absx16(cpu, PLAYER_SPINNING, 0);
}

static void scaled_spin_component(CpuState *cpu, uint32_t trig_table, unsigned use_kept_curl) {
    lda16(cpu, read_abs16(cpu, AIM_ANGLE));
    lookup_trig(cpu, trig_table);
    xba16(cpu);
    cpu->X = cpu->A;
    set_nz16(cpu, cpu->X);
    if (use_kept_curl) lda16(cpu, read_dp16(cpu, CURL));
    else lda16(cpu, read_abs16(cpu, PRODUCT_MID));
    write_dp16(cpu, CURL, cpu->A);
    multiply_signed16x8(cpu);
    lda16(cpu, read_abs16(cpu, PRODUCT_MID));
}

/* Spin acceleration and sideways-bounce setup at $81:C1D5. */
static void prepare_spin_effects(CpuState *cpu) {
    unsigned airborne;
    unsigned y_effect = 0;
    unsigned x_effect = 0;
    lda16(cpu, read_abs16(cpu, SPIN_SIDE));
    write_dp16(cpu, SIDE_CHOICE, cpu->A);
    lda16(cpu, read_abs16(cpu, SPIN_AHEAD));
    write_dp16(cpu, AHEAD_CHOICE, cpu->A);
    write_abs16(cpu, SPIN_X, 0);
    write_abs16(cpu, SPIN_Y, 0);
    write_abs16(cpu, SPINNING, 0);

    lda16(cpu, read_abs16(cpu, LOFT));
    airborne = !cpu->_flag_Z;
    if (cpu->_flag_Z) {
        ldx16(cpu, read_dp16(cpu, SIDE_CHOICE));
        lda16(cpu, read_long16(cpu, ROLL_SPIN_SIDE, cpu->X));
        and16(cpu, 0x00ffu);
        cpu->X = cpu->A;
        set_nz16(cpu, cpu->X);
        lda16(cpu, read_long16(cpu, ROLL_SPIN_UNIT, 0));
        multiply_signed16x8(cpu);
        lda16(cpu, read_abs16(cpu, PRODUCT_MID));
        write_abs16(cpu, SPIN_X, cpu->A);

        ldx16(cpu, read_dp16(cpu, AHEAD_CHOICE));
        lda16(cpu, read_long16(cpu, ROLL_SPIN_AHEAD, cpu->X));
        and16(cpu, 0x00ffu);
        cpu->X = cpu->A;
        set_nz16(cpu, cpu->X);
        lda16(cpu, read_abs16(cpu, SHOT_SPEED));
        multiply_signed16x8(cpu);
        lda16(cpu, read_abs16(cpu, PRODUCT_MID));
        write_abs16(cpu, SPIN_Y, cpu->A);
        ora16(cpu, read_abs16(cpu, SPIN_X));
        write_abs16(cpu, SPINNING, cpu->A);
        store_spin_output(cpu);
        charge_cycles(cpu, 197);
        cpu->master_cycles += 32;
        return;
    }

    lda16(cpu, read_abs16(cpu, SHOT_SPEED));
    lsr16(cpu);
    write_dp16(cpu, CURL_SPEED, cpu->A);
    lsr16(cpu);
    cpu->_flag_C = 0;
    adc16(cpu, read_dp16(cpu, CURL_SPEED));
    adc16(cpu, read_long16(cpu, CURL_SPEED_BASE, 0));
    cpu->A = asl16_value(cpu, cpu->A);
    write_dp16(cpu, CURL_SPEED, cpu->A);

    lda16(cpu, read_dp16(cpu, AHEAD_CHOICE));
    cpu->A = asl16_value(cpu, cpu->A);
    cpu->X = cpu->A;
    set_nz16(cpu, cpu->X);
    lda16(cpu, read_long16(cpu, CURL_AHEAD, cpu->X));
    y_effect = !cpu->_flag_Z;
    if (y_effect) {
        ldx16(cpu, read_dp16(cpu, CURL_SPEED));
        multiply_signed16(cpu);
        scaled_spin_component(cpu, COSINE_TABLE, 0);
        write_abs16(cpu, SPIN_X, cpu->A);

        scaled_spin_component(cpu, SINE_TABLE, 1);
        write_abs16(cpu, SPIN_Y, cpu->A);
        inc_abs16(cpu, SPINNING);
    }

    ldx16(cpu, read_dp16(cpu, SIDE_CHOICE));
    lda16(cpu, read_long16(cpu, CURL_SIDE, cpu->X));
    and16(cpu, 0x00ffu);
    x_effect = !cpu->_flag_Z;
    if (x_effect) {
        cpu->X = cpu->A;
        set_nz16(cpu, cpu->X);
        lda16(cpu, read_dp16(cpu, CURL_SPEED));
        multiply_signed16x8(cpu);

        lda16(cpu, read_abs16(cpu, AIM_ANGLE));
        lookup_trig(cpu, SINE_TABLE);
        xba16(cpu);
        cpu->X = cpu->A;
        set_nz16(cpu, cpu->X);
        lda16(cpu, read_abs16(cpu, PRODUCT_MID));
        write_dp16(cpu, CURL, cpu->A);
        multiply_signed16x8(cpu);
        lda16(cpu, read_abs16(cpu, PRODUCT_MID));
        cpu->_flag_C = 0;
        adc16(cpu, read_abs16(cpu, SPIN_X));
        write_abs16(cpu, SPIN_X, cpu->A);

        lda16(cpu, read_abs16(cpu, AIM_ANGLE));
        lookup_trig(cpu, COSINE_TABLE);
        eor16(cpu, 0xffffu);
        cpu->A = inc16(cpu, cpu->A);
        xba16(cpu);
        cpu->X = cpu->A;
        set_nz16(cpu, cpu->X);
        lda16(cpu, read_dp16(cpu, CURL));
        multiply_signed16x8(cpu);
        lda16(cpu, read_abs16(cpu, PRODUCT_MID));
        cpu->_flag_C = 0;
        adc16(cpu, read_abs16(cpu, SPIN_Y));
        write_abs16(cpu, SPIN_Y, cpu->A);
        inc_abs16(cpu, SPINNING);
    }

    store_spin_output(cpu);
    unsigned spin_cycles = 170 + (y_effect ? 105 : 1) + (x_effect ? 126 : 1);
    charge_cycles(cpu, airborne ? spin_cycles : 197);
    cpu->master_cycles += airborne ? (8 + (y_effect ? 32 : 0) + (x_effect ? 60 : 0)) : 32;
}

/* Initial shot velocity decomposition at $81:BA0B. */
static void prepare_initial_velocities(CpuState *cpu) {
    uint16_t trig;
    unsigned airborne_loft;

    lda16(cpu, read_abs16(cpu, SHOT_SPEED));
    write_dp16(cpu, STRENGTH, cpu->A);

    lda16(cpu, read_abs16(cpu, LOFT));
    ldx16(cpu, read_abs16(cpu, SHOT_ROLLS));
    airborne_loft = cpu->_flag_Z != 0;
    if (!cpu->_flag_Z) lda16(cpu, 0);
    write_dp16(cpu, LAUNCH_LOFT, cpu->A);

    lookup_trig(cpu, SINE_TABLE);
    trig = cpu->A;
    cpu->X = trig;
    set_nz16(cpu, cpu->X);
    lda16(cpu, read_dp16(cpu, STRENGTH));
    multiply_signed16(cpu);
    lda16(cpu, read_abs16(cpu, PRODUCT_HIGH));
    asl_abs16(cpu, 0x389e);
    cpu->A = rol16_value(cpu, cpu->A);
    write_abs16(cpu, VELOCITY_Z, cpu->A);

    lda16(cpu, read_dp16(cpu, LAUNCH_LOFT));
    lookup_trig(cpu, COSINE_TABLE);
    trig = cpu->A;
    cpu->X = trig;
    set_nz16(cpu, cpu->X);
    lda16(cpu, read_dp16(cpu, STRENGTH));
    multiply_signed16(cpu);
    lda16(cpu, read_abs16(cpu, PRODUCT_HIGH));
    asl_abs16(cpu, 0x389e);
    cpu->A = rol16_value(cpu, cpu->A);
    write_dp16(cpu, GROUND_SPEED, cpu->A);

    lda16(cpu, read_abs16(cpu, AIM_ANGLE));
    lookup_trig(cpu, COSINE_TABLE);
    scale_horizontal_component(cpu);
    write_abs16(cpu, VELOCITY_X, cpu->A);

    lda16(cpu, read_abs16(cpu, AIM_ANGLE));
    lookup_trig(cpu, SINE_TABLE);
    scale_horizontal_component(cpu);
    write_abs16(cpu, VELOCITY_Y, cpu->A);
    charge_cycles(cpu, airborne_loft ? 167 : 169);
    cpu->master_cycles += 28;
}

static void copy_start_position(CpuState *cpu) {
    charge_cycles(cpu, 66);
    cpu->master_cycles += 8;
    lda16(cpu, read_abs16(cpu, START_X_FRACTION));
    write_abs16(cpu, X_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, START_X));
    write_abs16(cpu, X_CELL, cpu->A);
    lda16(cpu, read_abs16(cpu, START_Y_FRACTION));
    write_abs16(cpu, Y_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, START_Y));
    write_abs16(cpu, Y_CELL, cpu->A);
    lda16(cpu, read_abs16(cpu, START_Z_FRACTION));
    write_abs16(cpu, Z_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, START_Z));
    write_abs16(cpu, Z_LEVEL, cpu->A);
}

static void copy_surface_height(CpuState *cpu) {
    charge_cycles(cpu, 26);
    cpu->master_cycles += 12;
    lda16(cpu, read_abs16(cpu, FLOOR_FRACTION));
    write_abs16(cpu, Z_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, FLOOR_LEVEL));
    write_abs16(cpu, Z_LEVEL, cpu->A);
}

static void snapshot_motion_state(CpuState *cpu) {
    charge_cycles(cpu, 166);
    cpu->master_cycles += 12;
    static const uint16_t source[] = {
        AIRBORNE, IN_WATER, X_FRACTION, X_CELL, Y_FRACTION, Y_CELL, Z_FRACTION, Z_LEVEL,
        CELL, SHAPE, ELEVATION, ORIENTATION, SURFACE, FLOOR_FRACTION, FLOOR_LEVEL, FLOOR_KIND,
    };
    for (unsigned i = 0; i < sizeof(source) / sizeof(source[0]); ++i) {
        lda16(cpu, read_abs16(cpu, source[i]));
        write_abs16(cpu, (uint16_t)(OLD_AIRBORNE + i * 2), cpu->A);
    }
}

static void project_and_record(CpuState *cpu) {
    call_original(cpu, AT(KdcHleProjectPosition), 0xad14, 3);
    call_original(cpu, AT(KdcHleAimPointPriority), 0xad17, 2);
    ldx16(cpu, read_dp16(cpu, POINT_INDEX));
    write_absx16(cpu, POINT_PRIORITY, cpu->A);
    lda16(cpu, read_abs16(cpu, WORLD_X));
    write_absx16(cpu, POINT_SCREEN_X, cpu->A);
    lda16(cpu, read_abs16(cpu, WORLD_Y));
    write_absx16(cpu, POINT_SCREEN_Y, cpu->A);
    lda16(cpu, read_dp16(cpu, ART));
    write_absx16(cpu, POINT_ART, cpu->A);
}

/* Airborne object-contact maintenance at $81:87FB. */
static void maintain_airborne_object_contact(CpuState *cpu) {
    call_original(cpu, AT(KdcHleFloorOverWater), 0x87fe, 3);
    if (!cpu->_flag_C) write_abs16(cpu, IN_WATER, 0);
}

/* Loft spin transfer at $81:8CE2. */
static void transfer_loft_spin(CpuState *cpu) {
    lda16(cpu, read_abs16(cpu, LOFT));
    if (cpu->_flag_Z) return;
    lda16(cpu, read_abs16(cpu, SPINNING));
    if (cpu->_flag_Z) return;
    lda16(cpu, read_abs16(cpu, SHOT_STARTED));
    if (!cpu->_flag_Z) call_original(cpu, AT(KdcHleBallSpinMarksSpawn), 0x8cf3, 2);
    lda16(cpu, read_abs16(cpu, LOFT));
    if (cpu->_flag_Z) return;
    lda16(cpu, read_abs16(cpu, SPIN_X));
    cpu->_flag_C = 0;
    adc16(cpu, read_abs16(cpu, VELOCITY_X));
    write_abs16(cpu, VELOCITY_X, cpu->A);
    lda16(cpu, read_abs16(cpu, SPIN_Y));
    cpu->_flag_C = 0;
    adc16(cpu, read_abs16(cpu, VELOCITY_Y));
    write_abs16(cpu, VELOCITY_Y, cpu->A);
    write_abs16(cpu, SPINNING, 0);
    write_abs16(cpu, SPIN_X, 0);
    write_abs16(cpu, SPIN_Y, 0);
}

/* Ground movement-direction and friction-class update at $81:8E60. */
static void update_ground_direction(CpuState *cpu) {
    lda16(cpu, read_abs16(cpu, VELOCITY_X));
    ora16(cpu, read_abs16(cpu, VELOCITY_Y));
    if (cpu->_flag_Z) lda16(cpu, read_abs16(cpu, LAST_HEADING));
    else {
        ldx16(cpu, read_abs16(cpu, VELOCITY_Y));
        lda16(cpu, read_abs16(cpu, VELOCITY_X));
        call_original(cpu, AT(KdcHleDirection), 0x8e76, 3);
    }
    write_abs16(cpu, HEADING, cpu->A);
    ldx16(cpu, cpu->A);
    lda16(cpu, read_long16(cpu, HEADING_SIXTEENTHS, cpu->X));
    and16(cpu, 0x00ffu);
    write_abs16(cpu, HEADING_STEP, cpu->A);
    lsr16(cpu);
    write_abs16(cpu, HEADING_HALF_STEP, cpu->A);
    lda16(cpu, read_abs16(cpu, VELOCITY_X));
    ora16(cpu, read_abs16(cpu, VELOCITY_Y));
    if (cpu->_flag_Z) return;
    lda16(cpu, read_abs16(cpu, HEADING));
    write_abs16(cpu, LAST_HEADING, cpu->A);
}

/* Signed fixed-point slope/bounce scaling at $81:97A9.  This uses the
 * Mode 7 multiplier once for each multiplier byte and returns bit 1 of the
 * 32-bit product sign magnitude pipeline (the original performs ASL/ROL). */
static void multiply_scaled_signed16(CpuState *cpu) {
    uint16_t multiplicand = cpu->A;
    uint16_t multiplier = cpu->X;
    uint16_t low_product;

    cpu->Y = multiplicand;
    set_nz16(cpu, cpu->Y);
    cpu_write8(cpu, 0, M7A, (uint8_t)multiplicand);
    cpu_write8(cpu, 0, M7A, (uint8_t)(multiplicand >> 8));
    cpu_write8(cpu, 0, M7B, (uint8_t)multiplier);
    low_product = (uint16_t)cpu_read16(cpu, 0, MPYL);
    write_dp16(cpu, SCALED, low_product);
    lda16(cpu, cpu_read16(cpu, 0, MPYM));
    and16(cpu, 0xff00u);
    if (cpu->_flag_N) ora16(cpu, 0x00ffu);
    xba16(cpu);
    write_dp16(cpu, SCALED_HIGH, cpu->A);

    cpu_write8(cpu, 0, M7B, (uint8_t)(multiplier >> 8));
    low_product = (uint16_t)cpu_read16(cpu, 0, MPYL);
    lda16(cpu, low_product);
    and16(cpu, 0x00ffu);
    xba16(cpu);
    cpu->_flag_C = 0;
    adc16(cpu, read_dp16(cpu, SCALED));
    write_dp16(cpu, SCALED, cpu->A);
    lda16(cpu, cpu_read16(cpu, 0, MPYM));
    adc16(cpu, read_dp16(cpu, SCALED_HIGH));
    write_dp16(cpu, SCALED_HIGH, cpu->A);

    lda16(cpu, multiplier);
    and16(cpu, 0x0080u);
    if (!cpu->_flag_Z) {
        lda16(cpu, cpu->Y);
        cpu->_flag_C = 0;
        adc16(cpu, read_dp16(cpu, SCALED + 1));
        write_dp16(cpu, SCALED + 1, cpu->A);
        if (cpu->_flag_C) write_dp16(cpu, SCALED_HIGH + 1, inc16(cpu, read_dp16(cpu, SCALED_HIGH + 1)));
        lda16(cpu, cpu->Y);
        if (cpu->_flag_N) write_dp16(cpu, SCALED_HIGH + 1, dec16(cpu, read_dp16(cpu, SCALED_HIGH + 1)));
    }
    write_dp16(cpu, SCALED, asl16_value(cpu, read_dp16(cpu, SCALED)));
    lda16(cpu, read_dp16(cpu, SCALED_HIGH));
    cpu->A = rol16_value(cpu, cpu->A);
}

static void multiply_scaled_abs_signed16(CpuState *cpu) {
    cmp16(cpu, cpu->A, 0);
    if (!cpu->_flag_N) {
        multiply_scaled_signed16(cpu);
        return;
    }
    eor16(cpu, 0xffffu);
    cpu->A = inc16(cpu, cpu->A);
    multiply_scaled_signed16(cpu);
    eor16(cpu, 0xffffu);
    cpu->A = inc16(cpu, cpu->A);
}

/* Ball physics integration and contact dispatch at $81:AF82.  The leaf
 * collision/effect helpers are still delegated while their own boundaries are
 * recovered; the control flow, fixed-point integration, drag, landing, and
 * ground-to-air transition logic are owned here. */
static void integrate_airborne_coordinate(CpuState *cpu, uint16_t velocity_addr,
                                          uint16_t fraction_addr, uint16_t position_addr) {
    write_dp16(cpu, TEMP, 0);
    lda16(cpu, read_abs16(cpu, velocity_addr));
    if (cpu->_flag_N) write_dp16(cpu, TEMP, dec16(cpu, read_dp16(cpu, TEMP)));
    cpu->_flag_C = 0;
    adc16(cpu, read_abs16(cpu, fraction_addr));
    write_abs16(cpu, fraction_addr, cpu->A);
    lda16(cpu, read_abs16(cpu, position_addr));
    adc16(cpu, read_dp16(cpu, TEMP));
    write_abs16(cpu, position_addr, cpu->A);
}

static void integrate_ground_coordinate(CpuState *cpu, uint16_t velocity_addr,
                                        uint16_t fraction_addr, uint16_t position_addr) {
    lda16(cpu, read_abs16(cpu, velocity_addr));
    push16(cpu, cpu->A);
    cpu->_flag_C = 0;
    adc16(cpu, read_abs16(cpu, fraction_addr));
    write_abs16(cpu, fraction_addr, cpu->A);
    lda16(cpu, 0);
    adc16(cpu, read_abs16(cpu, position_addr));
    write_abs16(cpu, position_addr, cpu->A);
    cpu->A = pull16(cpu);
    if (!cpu->_flag_N) return;
    dec_abs16(cpu, position_addr);
}

static void apply_airborne_drag(CpuState *cpu, uint16_t velocity_addr) {
    uint16_t original;
    lda16(cpu, read_abs16(cpu, velocity_addr));
    original = cpu->A;
    cpu->Y = cpu->A;
    if (cpu->_flag_N) {
        eor16(cpu, 0xffffu);
        cpu->A = inc16(cpu, cpu->A);
        cpu->_flag_C = 0;
        adc16(cpu, 0x0080u);
        xba16(cpu);
        and16(cpu, 0x00ffu);
        cpu->_flag_C = 0;
        adc16(cpu, original);
    } else {
        cpu->_flag_C = 0;
        adc16(cpu, 0x0080u);
        xba16(cpu);
        and16(cpu, 0x00ffu);
        write_dp16(cpu, TEMP, cpu->A);
        lda16(cpu, original);
        cpu->_flag_C = 1;
        sbc16(cpu, read_dp16(cpu, TEMP));
    }
    write_abs16(cpu, velocity_addr, cpu->A);
}

static uint16_t rounded_friction_product(CpuState *cpu, unsigned negative) {
    asl_abs16(cpu, 0x389e);
    lda16(cpu, read_abs16(cpu, PRODUCT_HIGH));
    cpu->A = rol16_value(cpu, cpu->A);
    cpu->_flag_C = 0;
    adc16(cpu, negative ? 0xff80u : 0x0080u);
    xba16(cpu);
    if (negative) ora16(cpu, 0xff00u);
    else and16(cpu, 0x00ffu);
    return cpu->A;
}

static uint16_t ground_friction_amount(CpuState *cpu, uint32_t table) {
    unsigned negative;
    uint16_t direction;
    uint16_t coefficient;
    uint16_t amount;
    lda16(cpu, read_abs16(cpu, HEADING));
    direction = cpu->A;
    cpu->A = asl16_value(cpu, cpu->A);
    ldx16(cpu, cpu->A);
    lda16(cpu, read_long16(cpu, table, cpu->X));
    coefficient = cpu->A;
    negative = cpu->_flag_N != 0;
    ldx16(cpu, read_abs16(cpu, FRICTION));
    multiply_signed16(cpu);
    amount = rounded_friction_product(cpu, negative);
#ifdef KDC_AIMING_TEST_TRACE
    if (getenv("KDC_AIMING_TRACE_CORE"))
        printf("friction table=%06X dir=%04X coef=%04X scale=%04X amount=%04X\n",
               (unsigned)table, direction, coefficient, read_abs16(cpu, FRICTION), amount);
#endif
    return amount;
}

static void subtract_ground_drag(CpuState *cpu, uint16_t velocity_addr, uint16_t amount) {
    uint16_t result;
    if (amount == 0) return;
    lda16(cpu, read_abs16(cpu, velocity_addr));
    cpu->_flag_C = 1;
    if (cpu->_flag_N) {
        sbc16(cpu, amount);
        result = cpu->A;
        if (cpu->_flag_C) lda16(cpu, 0);
    } else {
        sbc16(cpu, amount);
        result = cpu->A;
        if (cpu->_flag_C) cpu->A = result;
        else lda16(cpu, 0);
    }
    write_abs16(cpu, velocity_addr, cpu->A);
}

static void apply_slope_acceleration(CpuState *cpu, uint16_t velocity_addr,
                                     uint32_t coefficient_table, uint16_t index,
                                     uint16_t return_minus_one) {
    uint16_t coefficient;
    lda16(cpu, read_long16(cpu, coefficient_table, index));
    coefficient = cpu->A;
    if (coefficient == 0) return;
    ldy16(cpu, coefficient);
    ldx16(cpu, read_abs16(cpu, FRICTION_RECORD));
    lda16(cpu, read_long16(cpu, SLOPE_ACCELERATIONS, cpu->X));
    ldx16(cpu, cpu->Y);
    (void)return_minus_one;
    multiply_scaled_signed16(cpu);
    cpu->_flag_C = 0;
    adc16(cpu, read_abs16(cpu, velocity_addr));
    write_abs16(cpu, velocity_addr, cpu->A);
}

static void add_gravity_and_return(CpuState *cpu) {
    lda16(cpu, read_abs16(cpu, GRAVITY));
    cpu->_flag_C = 0;
    adc16(cpu, read_abs16(cpu, VELOCITY_Z));
    write_abs16(cpu, VELOCITY_Z, cpu->A);
}

static void physics_preview_step(CpuState *cpu) {
    uint16_t value;
    uint16_t coefficient_index;

    write_abs16(cpu, WATER_LEVEL, 0);
    write_abs16(cpu, WATER_FRACTION, 0);
    write_abs16(cpu, STEP_EVENT, 0);
    snapshot_motion_state(cpu);
    lda16(cpu, read_abs16(cpu, AIRBORNE));
    if (!cpu->_flag_Z) goto airborne_path;
    goto ground_path;

airborne_path:
    integrate_airborne_coordinate(cpu, VELOCITY_X, X_FRACTION, X_CELL);
    integrate_airborne_coordinate(cpu, VELOCITY_Y, Y_FRACTION, Y_CELL);
    integrate_airborne_coordinate(cpu, VELOCITY_Z, Z_FRACTION, Z_LEVEL);
    apply_airborne_drag(cpu, VELOCITY_X);
    apply_airborne_drag(cpu, VELOCITY_Y);
    inc_abs16(cpu, AIR_STEPS);
    call_owned_surface_query(cpu, 0xb037);
    maintain_airborne_object_contact(cpu);
    lda16(cpu, read_abs16(cpu, DEFAULT_BOUNCE_SPEED));
    write_abs16(cpu, BOUNCE_SPEED, cpu->A);
    lda16(cpu, read_abs16(cpu, DEFAULT_BOUNCE_HEIGHT));
    write_abs16(cpu, BOUNCE_HEIGHT, cpu->A);
    lda16(cpu, read_abs16(cpu, Z_LEVEL));
    if (cpu->_flag_N) return;
    call_original(cpu, AT(KdcHleBallCellCrossing), 0xb051, 3);
    ldx16(cpu, cpu->A);
    lda16(cpu, read_abs16(cpu, EDGE_SIDE));
    if (cpu->_flag_N) goto airborne_contact_test;
    lda16(cpu, read_abs16(cpu, Z_FRACTION));
    cpu->_flag_C = 1;
    sbc16(cpu, read_abs16(cpu, OLD_FLOOR_FRACTION));
    ldy16(cpu, cpu->A);
    lda16(cpu, read_abs16(cpu, Z_LEVEL));
    sbc16(cpu, read_abs16(cpu, OLD_FLOOR_LEVEL));
    if (!cpu->_flag_C) goto airborne_contact3;
    if (!cpu->_flag_Z) goto airborne_contact_test;
    cmp16(cpu, cpu->Y, MAX_STEP_UP);
    if (!cpu->_flag_C) goto airborne_contact3;

airborne_contact_test:
    lda16(cpu, cpu->X);
    if (cpu->_flag_Z || cpu->_flag_N) goto airborne_object_dispatch;
    lda16(cpu, read_abs16(cpu, Z_LEVEL));
    cmp16(cpu, cpu->A, read_abs16(cpu, FLOOR_LEVEL));
    if (!cpu->_flag_Z) goto airborne_height_compare_done;
    lda16(cpu, read_abs16(cpu, Z_FRACTION));
    cmp16(cpu, cpu->A, read_abs16(cpu, FLOOR_FRACTION));
airborne_height_compare_done:
    if (cpu->_flag_C) goto airborne_object_dispatch;
    lda16(cpu, EVENT_WALL);
    write_abs16(cpu, STEP_EVENT, cpu->A);
    call_original(cpu, AT(KdcHleBallWallBounce), 0xb08d, 3);
    write_abs16(cpu, SPIN_X, 0);
    write_abs16(cpu, SPIN_Y, 0);
    write_abs16(cpu, SPINNING, 0);
    lda16(cpu, read_abs16(cpu, VELOCITY_Z));
    ldx16(cpu, read_abs16(cpu, WALL_RESTITUTION_Z));
    multiply_scaled_abs_signed16(cpu);
    cpu->_flag_C = 0;
    adc16(cpu, read_abs16(cpu, GRAVITY));
    write_abs16(cpu, VELOCITY_Z, cpu->A);
    return;

airborne_contact3:
    lda16(cpu, EVENT_EDGE);
    write_abs16(cpu, STEP_EVENT, cpu->A);
    call_original(cpu, AT(KdcHleBallEdgeBounce), 0xb0b2, 3);
    add_gravity_and_return(cpu);
    return;

airborne_object_dispatch:
    ldx16(cpu, read_abs16(cpu, FLOOR_KIND));
    lda16(cpu, read_long16(cpu, PREVIEW_FLOORS, cpu->X));
    and16(cpu, 0x00ffu);
    if (cpu->_flag_Z) goto airborne_height_logic;
    cpu->A = dec16(cpu, cpu->A);
    if (cpu->_flag_Z) goto airborne_object_type1;
    lda16(cpu, read_abs16(cpu, WATER_OFF));
    if (!cpu->_flag_Z) goto airborne_height_logic;
    call_original(cpu, AT(KdcHleFloorWaterDepth), 0xb0db, 3);
    if (cpu->_flag_Z) goto airborne_height_logic;
    call_original(cpu, AT(KdcHleFloorWaterHeight), 0xb0e1, 3);
    lda16(cpu, read_abs16(cpu, IN_WATER));
    if (cpu->_flag_Z) goto airborne_height_logic;
    lda16(cpu, read_abs16(cpu, Z_LEVEL));
    cmp16(cpu, cpu->A, read_abs16(cpu, WATER_LEVEL));
    if (!cpu->_flag_Z) goto airborne_object_height_done;
    lda16(cpu, read_abs16(cpu, Z_FRACTION));
    cmp16(cpu, cpu->A, read_abs16(cpu, WATER_FRACTION));
airborne_object_height_done:
    if (cpu->_flag_C) write_abs16(cpu, IN_WATER, 0);
    else call_original(cpu, AT(KdcHleFloorWaterDragSinking), 0xb0fa, 3);
    goto airborne_height_logic;

airborne_object_type1:
    lda16(cpu, read_abs16(cpu, Z_FRACTION));
    cpu->_flag_C = 1;
    sbc16(cpu, read_abs16(cpu, FLOOR_FRACTION));
    ldx16(cpu, cpu->A);
    lda16(cpu, read_abs16(cpu, Z_LEVEL));
    sbc16(cpu, read_abs16(cpu, FLOOR_LEVEL));
    if (!cpu->_flag_C) goto airborne_object_probe;
    if (!cpu->_flag_Z) goto airborne_height_logic;
    cmp16(cpu, cpu->X, MAX_STEP_UP);
    if (cpu->_flag_C) goto airborne_height_logic;
airborne_object_probe:
    write_abs16(cpu, HIT_EDGE, 0);
    call_original(cpu, AT(KdcHleFloorBumperTest), 0xb11f, 3);
    lda16(cpu, read_abs16(cpu, HIT_EDGE));
    if (cpu->_flag_Z) goto airborne_height_logic;
    lda16(cpu, EVENT_EDGE);
    write_abs16(cpu, STEP_EVENT, cpu->A);
    goto airborne_gravity_return;

airborne_height_logic:
    lda16(cpu, read_abs16(cpu, SEAM_STEPS));
    if (cpu->_flag_Z) goto airborne_no_roll_delay;
    inc_abs16(cpu, SEAM_STEPS);
    lda16(cpu, read_abs16(cpu, SEAM_STEPS));
    cmp16(cpu, cpu->A, 3);
    if (!cpu->_flag_C) goto airborne_gravity_return;
    write_abs16(cpu, SEAM_STEPS, 0);
    goto airborne_gravity_return;

airborne_no_roll_delay:
    lda16(cpu, read_abs16(cpu, WATER_LEVEL));
    ora16(cpu, read_abs16(cpu, WATER_FRACTION));
    if (cpu->_flag_Z) goto airborne_use_current_surface;
    lda16(cpu, read_abs16(cpu, IN_WATER));
    if (!cpu->_flag_Z) goto airborne_use_current_surface;
    lda16(cpu, read_abs16(cpu, Z_LEVEL));
    cmp16(cpu, cpu->A, read_abs16(cpu, WATER_LEVEL));
    if (!cpu->_flag_Z) goto airborne_stored_height_done;
    lda16(cpu, read_abs16(cpu, Z_FRACTION));
    cmp16(cpu, cpu->A, read_abs16(cpu, WATER_FRACTION));
airborne_stored_height_done:
    if (cpu->_flag_C) goto airborne_gravity_return;
    lda16(cpu, read_abs16(cpu, WATER_LEVEL));
    write_abs16(cpu, Z_LEVEL, cpu->A);
    lda16(cpu, read_abs16(cpu, WATER_FRACTION));
    write_abs16(cpu, Z_FRACTION, cpu->A);
    lda16(cpu, 0);
    goto airborne_landing;

airborne_use_current_surface:
    lda16(cpu, read_abs16(cpu, Z_LEVEL));
    cmp16(cpu, cpu->A, read_abs16(cpu, FLOOR_LEVEL));
    if (!cpu->_flag_Z) goto airborne_surface_height_done;
    lda16(cpu, read_abs16(cpu, Z_FRACTION));
    cmp16(cpu, cpu->A, read_abs16(cpu, FLOOR_FRACTION));
airborne_surface_height_done:
    if (!cpu->_flag_C) goto airborne_clamp_surface;

airborne_gravity_return:
    add_gravity_and_return(cpu);
    return;

airborne_clamp_surface:
    lda16(cpu, read_abs16(cpu, FLOOR_LEVEL));
    write_abs16(cpu, Z_LEVEL, cpu->A);
    lda16(cpu, read_abs16(cpu, FLOOR_FRACTION));
    write_abs16(cpu, Z_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, SURFACE));

airborne_landing:
    call_original(cpu, AT(KdcHleBallSurfaceReflect), 0xb19f, 3);
    lda16(cpu, EVENT_BOUNCE);
    write_abs16(cpu, STEP_EVENT, cpu->A);
    transfer_loft_spin(cpu);
    write_abs16(cpu, SPINNING, 0);
    lda16(cpu, read_abs16(cpu, AIR_STEPS));
    write_abs16(cpu, AIR_STEPS, 0);
    cmp16(cpu, cpu->A, read_long16(cpu, MIN_AIR_STEPS, 0));
    if (!cpu->_flag_C) {
        write_abs16(cpu, AIRBORNE, 0);
        write_abs16(cpu, VELOCITY_Z, 0);
        return;
    }
    lda16(cpu, read_abs16(cpu, VELOCITY_X));
    ldx16(cpu, read_abs16(cpu, BOUNCE_SPEED));
    multiply_scaled_abs_signed16(cpu);
    write_abs16(cpu, VELOCITY_X, cpu->A);
    lda16(cpu, read_abs16(cpu, VELOCITY_Y));
    ldx16(cpu, read_abs16(cpu, BOUNCE_SPEED));
    multiply_scaled_abs_signed16(cpu);
    write_abs16(cpu, VELOCITY_Y, cpu->A);
    lda16(cpu, read_abs16(cpu, VELOCITY_Z));
    ldx16(cpu, read_abs16(cpu, BOUNCE_HEIGHT));
    multiply_scaled_abs_signed16(cpu);
    write_abs16(cpu, VELOCITY_Z, cpu->A);
    goto airborne_gravity_return;

ground_path:
    integrate_ground_coordinate(cpu, VELOCITY_X, X_FRACTION, X_CELL);
    integrate_ground_coordinate(cpu, VELOCITY_Y, Y_FRACTION, Y_CELL);
    lda16(cpu, read_abs16(cpu, FLOOR_FRACTION));
    write_abs16(cpu, Z_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, FLOOR_LEVEL));
    write_abs16(cpu, Z_LEVEL, cpu->A);
    update_ground_direction(cpu);
    call_owned_surface_query(cpu, 0xb239);
    ldx16(cpu, 0);
    ldy16(cpu, read_abs16(cpu, SURFACE));
    if (!cpu->_flag_Z) ldx16(cpu, 2);
    write_abs16(cpu, FRICTION_RECORD, cpu->X);
    lda16(cpu, read_long16(cpu, FRICTIONS, cpu->X));
    write_abs16(cpu, FRICTION, cpu->A);
    call_original(cpu, AT(KdcHleBallCellCrossing), 0xb252, 3);
    value = cpu->A;
    ldx16(cpu, read_abs16(cpu, EDGE_SIDE));
    if (!cpu->_flag_N) goto ground_contact3;
    ldx16(cpu, value);
    if (cpu->_flag_Z) goto ground_object_dispatch;
    if (cpu->_flag_N) goto ground_contact4;
    lda16(cpu, EVENT_WALL);
    write_abs16(cpu, STEP_EVENT, cpu->A);
    call_original(cpu, AT(KdcHleBallWallBounce), 0xb266, 3);
    write_abs16(cpu, SPIN_X, 0);
    write_abs16(cpu, SPIN_Y, 0);
    write_abs16(cpu, SPINNING, 0);
    return;

ground_contact4:
    lda16(cpu, EVENT_DROP);
    write_abs16(cpu, STEP_EVENT, cpu->A);
    lda16(cpu, read_abs16(cpu, OLD_SURFACE));
    goto become_airborne;

ground_contact3:
    lda16(cpu, EVENT_EDGE);
    write_abs16(cpu, STEP_EVENT, cpu->A);
    call_original(cpu, AT(KdcHleBallEdgeBounce), 0xb283, 3);
    return;

ground_object_dispatch:
    ldx16(cpu, read_abs16(cpu, FLOOR_KIND));
    lda16(cpu, read_long16(cpu, PREVIEW_FLOORS, cpu->X));
    and16(cpu, 0x00ffu);
    if (cpu->_flag_Z) goto ground_friction;
    cpu->A = dec16(cpu, cpu->A);
    if (cpu->_flag_Z) goto ground_object_type1;
    lda16(cpu, read_abs16(cpu, WATER_OFF));
    if (!cpu->_flag_Z) goto ground_friction;
    call_original(cpu, AT(KdcHleFloorWaterHeight), 0xb29c, 3);
    ldx16(cpu, read_abs16(cpu, TURN_PLAYER));
    lda16(cpu, read_absx16(cpu, PLAYER_IN_WATER));
    if (!cpu->_flag_Z) goto ground_object_check;
    lda16(cpu, read_abs16(cpu, WATER_LEVEL));
    write_abs16(cpu, FLOOR_LEVEL, cpu->A);
    lda16(cpu, read_abs16(cpu, WATER_FRACTION));
    write_abs16(cpu, FLOOR_FRACTION, cpu->A);
    write_abs16(cpu, SURFACE, 0);
    goto ground_object_clear;
ground_object_check:
    call_original(cpu, AT(KdcHleFloorWaterDepth), 0xb2a8, 3);
    if (cpu->_flag_Z) goto ground_object_clear;
    call_original(cpu, AT(KdcHleFloorWaterDragUnder), 0xb2ae, 3);
    lda16(cpu, 1);
    write_abs16(cpu, IN_WATER, cpu->A);
    goto ground_friction;
ground_object_clear:
    write_abs16(cpu, IN_WATER, 0);
    goto ground_friction;

ground_object_type1:
    write_abs16(cpu, HIT_EDGE, 0);
    call_original(cpu, AT(KdcHleFloorBumperTest), 0xb2d1, 3);
    lda16(cpu, read_abs16(cpu, HIT_EDGE));
    if (cpu->_flag_Z) goto ground_friction;
    lda16(cpu, EVENT_EDGE);
    write_abs16(cpu, STEP_EVENT, cpu->A);
    return;

ground_friction:
    call_original(cpu, AT(KdcHleBallSeamTest), 0xb2e1, 3);
    if (cpu->_flag_C) goto become_airborne;

    value = ground_friction_amount(cpu, COSINE_TABLE);
    write_dp16(cpu, DRAG_X, value);
    subtract_ground_drag(cpu, VELOCITY_X, value);

    lda16(cpu, read_abs16(cpu, SURFACE));
    cpu->A = asl16_value(cpu, cpu->A);
    ldx16(cpu, cpu->A);
    write_dp16(cpu, SURFACE_INDEX, cpu->A);
    coefficient_index = cpu->A;
    apply_slope_acceleration(cpu, VELOCITY_X, SLOPE_PULL_X, coefficient_index, 0xb356);

    value = ground_friction_amount(cpu, SINE_TABLE);
    write_dp16(cpu, DRAG_Y, value);
    subtract_ground_drag(cpu, VELOCITY_Y, value);

    ldx16(cpu, read_dp16(cpu, SURFACE_INDEX));
    coefficient_index = cpu->X;
    apply_slope_acceleration(cpu, VELOCITY_Y, SLOPE_PULL_Y, coefficient_index, 0xb3c8);

    lda16(cpu, read_abs16(cpu, SPINNING));
    if (cpu->_flag_Z) return;
    lda16(cpu, read_abs16(cpu, SPIN_X));
    if (cpu->_flag_Z) return;
    lda16(cpu, read_abs16(cpu, SPIN_X));
    eor16(cpu, 0xffffu);
    ldx16(cpu, read_abs16(cpu, VELOCITY_Y));
    multiply_signed16(cpu);
    lda16(cpu, read_abs16(cpu, PRODUCT_HIGH));
    cpu->_flag_C = 0;
    adc16(cpu, read_abs16(cpu, VELOCITY_X));
    write_abs16(cpu, VELOCITY_X, cpu->A);
    lda16(cpu, read_abs16(cpu, SPIN_X));
    ldx16(cpu, read_abs16(cpu, VELOCITY_X));
    multiply_signed16(cpu);
    lda16(cpu, read_abs16(cpu, PRODUCT_HIGH));
    cpu->_flag_C = 0;
    adc16(cpu, read_abs16(cpu, VELOCITY_Y));
    write_abs16(cpu, VELOCITY_Y, cpu->A);
    return;

become_airborne:
    cpu->A = asl16_value(cpu, cpu->A);
    ldx16(cpu, cpu->A);
    lda16(cpu, read_long16(cpu, SURFACE_RISE_X, cpu->X));
    write_dp16(cpu, RISE_X, cpu->A);
    lda16(cpu, read_long16(cpu, SURFACE_RISE_Y, cpu->X));
    write_dp16(cpu, RISE_Y, cpu->A);
    lda16(cpu, read_abs16(cpu, VELOCITY_X));
    ldx16(cpu, read_dp16(cpu, RISE_X));
    multiply_signed16(cpu);
    lda16(cpu, read_abs16(cpu, PRODUCT_HIGH));
    write_dp16(cpu, CLIMB_X, cpu->A);
    lda16(cpu, read_abs16(cpu, VELOCITY_Y));
    ldx16(cpu, read_dp16(cpu, RISE_Y));
    multiply_signed16(cpu);
    lda16(cpu, read_abs16(cpu, PRODUCT_HIGH));
    cpu->_flag_C = 0;
    adc16(cpu, read_dp16(cpu, CLIMB_X));
    write_abs16(cpu, VELOCITY_Z, cpu->A);
    lda16(cpu, read_abs16(cpu, SURFACE));
    if (!cpu->_flag_Z) {
        lda16(cpu, read_abs16(cpu, OLD_SHAPE));
        and16(cpu, 0x0010u);
        if (cpu->_flag_Z) {
            lda16(cpu, read_abs16(cpu, VELOCITY_Z));
            push16(cpu, cpu->A);
            cpu->A = rol16_value(cpu, cpu->A);
            cpu->A = pull16(cpu);
            cpu->A = ror16_value(cpu, cpu->A);
            write_abs16(cpu, VELOCITY_Z, cpu->A);
        }
    }
    lda16(cpu, 1);
    write_abs16(cpu, AIRBORNE, cpu->A);
}

#ifdef KDC_AIMING_TEST_TRACE
static void trace_physics_core(CpuState *cpu) {
    if (!getenv("KDC_AIMING_TRACE_CORE")) return;
    printf("replcore x=%04X y=%04X z=%04X fx=%04X fy=%04X fz=%04X vx=%04X vy=%04X vz=%04X cc=%04X ce=%04X d0=%04X air=%04X da04=%04X da06=%04X da08=%04X da0a=%04X da24=%04X da38=%04X\n",
           read_abs16(cpu, X_CELL), read_abs16(cpu, Y_CELL), read_abs16(cpu, Z_LEVEL),
           read_abs16(cpu, X_FRACTION), read_abs16(cpu, Y_FRACTION), read_abs16(cpu, Z_FRACTION),
           read_abs16(cpu, VELOCITY_X), read_abs16(cpu, VELOCITY_Y), read_abs16(cpu, VELOCITY_Z),
           read_abs16(cpu, SPIN_X), read_abs16(cpu, SPIN_Y), read_abs16(cpu, SPINNING),
           read_abs16(cpu, AIRBORNE), read_abs16(cpu, SURFACE), read_abs16(cpu, FLOOR_FRACTION),
           read_abs16(cpu, FLOOR_LEVEL), read_abs16(cpu, FLOOR_KIND), read_abs16(cpu, OLD_SURFACE),
           read_abs16(cpu, GRAVITY));
}
#else
static void trace_physics_core(CpuState *cpu) { (void)cpu; }
#endif

static void record_sample(CpuState *cpu) {
    charge_cycles(cpu, 130);
    cpu->master_cycles += 8;
    lda16(cpu, read_abs16(cpu, POINT_COUNT));
    cpu->A = (uint16_t)(cpu->A + cpu->A);
    set_nz16(cpu, cpu->A);
    ldx16(cpu, cpu->A);
    write_dp16(cpu, POINT_INDEX, cpu->X);

    lda16(cpu, read_abs16(cpu, X_FRACTION));
    write_dp16(cpu, PLACE_X_FRACTION, cpu->A);
    write_absx16(cpu, POINT_X_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, X_CELL));
    write_dp16(cpu, PLACE_X_CELL, cpu->A);
    write_absx16(cpu, POINT_X, cpu->A);
    lda16(cpu, read_abs16(cpu, Y_FRACTION));
    write_dp16(cpu, PLACE_Y_FRACTION, cpu->A);
    write_absx16(cpu, POINT_Y_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, Y_CELL));
    write_dp16(cpu, PLACE_Y_CELL, cpu->A);
    write_absx16(cpu, POINT_Y, cpu->A);
    lda16(cpu, read_abs16(cpu, Z_FRACTION));
    write_dp16(cpu, PLACE_Z_FRACTION, cpu->A);
    write_absx16(cpu, POINT_Z_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, Z_LEVEL));
    write_dp16(cpu, PLACE_Z_LEVEL, cpu->A);
    write_absx16(cpu, POINT_Z, cpu->A);
    lda16(cpu, read_abs16(cpu, FLOOR_FRACTION));
    write_absx16(cpu, POINT_FLOOR_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, FLOOR_LEVEL));
    write_absx16(cpu, POINT_FLOOR, cpu->A);

    uint16_t tile;
    unsigned airborne = read_abs16(cpu, AIRBORNE) != 0;
    charge_cycles(cpu, airborne ? 2 : 3);
    if (airborne) {
        tile = ART_POINT_AIR_WET;
        ldx16(cpu, read_abs16(cpu, IN_WATER));
        charge_cycles(cpu, cpu->X == 0 ? 34 : 11);
        if (cpu->X == 0) {
            lda16(cpu, read_abs16(cpu, LEG));
            cmp16(cpu, cpu->A, 4);
            if (cpu->_flag_C) lda16(cpu, 3);
            cpu->A = (uint16_t)(cpu->A + cpu->A);
            set_nz16(cpu, cpu->A);
            ldx16(cpu, cpu->A);
            tile = read_long16(cpu, POINT_ART_AIR, cpu->X);
        }
    } else {
        tile = ART_POINT_GROUND_WET;
        ldx16(cpu, read_abs16(cpu, IN_WATER));
        charge_cycles(cpu, cpu->X == 0 ? 31 : 11);
        if (cpu->X == 0) {
            lda16(cpu, read_abs16(cpu, LEG));
            cmp16(cpu, cpu->A, 4);
            if (cpu->_flag_C) lda16(cpu, 3);
            cpu->A = (uint16_t)(cpu->A + cpu->A);
            set_nz16(cpu, cpu->A);
            ldx16(cpu, cpu->A);
            tile = read_long16(cpu, POINT_ART_GROUND, cpu->X);
        }
    }
    lda16(cpu, tile);
    write_dp16(cpu, ART, cpu->A);
    charge_cycles(cpu, 65);
    project_and_record(cpu);

    uint16_t surface_or = 0;
    if (airborne) {
        charge_cycles(cpu, 13);
        surface_or = (uint16_t)(read_abs16(cpu, FLOOR_FRACTION) | read_abs16(cpu, FLOOR_LEVEL));
    }
    if (read_abs16(cpu, AIRBORNE) == 0 || surface_or == 0) {
        if (airborne) charge_cycles(cpu, 15);
        ldx16(cpu, read_dp16(cpu, POINT_INDEX));
        write_absx16(cpu, SHADOW_ART, 0);
        if (!airborne) charge_cycles(cpu, 15);
    } else {
        charge_cycles(cpu, 76);
        lda16(cpu, read_abs16(cpu, FLOOR_FRACTION));

        write_dp16(cpu, PLACE_Z_FRACTION, cpu->A);
        lda16(cpu, read_abs16(cpu, FLOOR_LEVEL));
        write_dp16(cpu, PLACE_Z_LEVEL, cpu->A);
        call_original(cpu, AT(KdcHleProjectPosition), 0xad56, 3);
        ldy16(cpu, read_dp16(cpu, POINT_INDEX));
        lda16(cpu, read_abs16(cpu, WORLD_X));
        cpu->X = cpu->Y;
        write_absx16(cpu, SHADOW_SCREEN_X, cpu->A);
        lda16(cpu, read_abs16(cpu, WORLD_Y));
        write_absx16(cpu, SHADOW_SCREEN_Y, cpu->A);
        lda16(cpu, read_abs16(cpu, SURFACE));
        cpu->A = (uint16_t)(cpu->A + cpu->A);
        set_nz16(cpu, cpu->A);
        ldx16(cpu, cpu->A);
        lda16(cpu, read_long16(cpu, SHADOW_ARTS, cpu->X));
        cpu->X = cpu->Y;
        write_absx16(cpu, SHADOW_ART, cpu->A);
    }
    charge_cycles(cpu, 14);
    inc_abs16(cpu, POINT_COUNT);
}

static void finish_marker(CpuState *cpu) {
    uint16_t end_marked = read_abs16(cpu, PAST_EDGE);
    charge_cycles(cpu, end_marked != 0 ? 189 : 200);
    lda16(cpu, read_abs16(cpu, MARKER_COUNT));
    cpu->A = (uint16_t)(cpu->A + cpu->A);
    set_nz16(cpu, cpu->A);
    ldx16(cpu, cpu->A);
    write_dp16(cpu, MARKER_INDEX, cpu->X);

    if (end_marked != 0) {
        lda16(cpu, read_abs16(cpu, POINTS_BEFORE_EDGE));
        write_abs16(cpu, POINT_COUNT, cpu->A);
        lda16(cpu, read_absx16(cpu, MARKER_X_FRACTION));
        write_dp16(cpu, PLACE_X_FRACTION, cpu->A);
        lda16(cpu, read_absx16(cpu, MARKER_X));
        write_dp16(cpu, PLACE_X_CELL, cpu->A);
        lda16(cpu, read_absx16(cpu, MARKER_Y_FRACTION));
        write_dp16(cpu, PLACE_Y_FRACTION, cpu->A);
        lda16(cpu, read_absx16(cpu, MARKER_Y));
        write_dp16(cpu, PLACE_Y_CELL, cpu->A);
        lda16(cpu, read_absx16(cpu, MARKER_Z_FRACTION));
        write_dp16(cpu, PLACE_Z_FRACTION, cpu->A);
        lda16(cpu, read_absx16(cpu, MARKER_Z));
        write_dp16(cpu, PLACE_Z_LEVEL, cpu->A);
        lda16(cpu, read_absx16(cpu, MARKER_ART));
    } else {
        lda16(cpu, read_abs16(cpu, X_FRACTION));
        write_dp16(cpu, PLACE_X_FRACTION, cpu->A);
        write_absx16(cpu, MARKER_X_FRACTION, cpu->A);
        lda16(cpu, read_abs16(cpu, X_CELL));
        write_dp16(cpu, PLACE_X_CELL, cpu->A);
        write_absx16(cpu, MARKER_X, cpu->A);
        lda16(cpu, read_abs16(cpu, Y_FRACTION));
        write_dp16(cpu, PLACE_Y_FRACTION, cpu->A);
        write_absx16(cpu, MARKER_Y_FRACTION, cpu->A);
        lda16(cpu, read_abs16(cpu, Y_CELL));
        write_dp16(cpu, PLACE_Y_CELL, cpu->A);
        write_absx16(cpu, MARKER_Y, cpu->A);
        lda16(cpu, read_abs16(cpu, Z_FRACTION));
        write_dp16(cpu, PLACE_Z_FRACTION, cpu->A);
        lda16(cpu, read_abs16(cpu, Z_LEVEL));
        write_dp16(cpu, PLACE_Z_LEVEL, cpu->A);
        lda16(cpu, ART_IN_WATER);
        ldy16(cpu, read_abs16(cpu, IN_WATER));
        if (cpu->Y == 0) {
            lda16(cpu, ART_BALL);
            ldy16(cpu, read_abs16(cpu, TURN));
            charge_cycles(cpu, cpu->Y != 0 ? 12 : 10);
            if (cpu->Y != 0) lda16(cpu, ART_BALL_ALTERNATE);
        }
    }

    write_absx16(cpu, MARKER_ART, cpu->A);
    call_original(cpu, AT(KdcHleProjectPosition), 0xae0f, 3);
    ldx16(cpu, read_dp16(cpu, MARKER_INDEX));
    lda16(cpu, read_abs16(cpu, WORLD_X));
    write_absx16(cpu, MARKER_SCREEN_X, cpu->A);
    lda16(cpu, read_abs16(cpu, WORLD_Y));
    write_absx16(cpu, MARKER_SCREEN_Y, cpu->A);
    call_original(cpu, AT(KdcHleAimPointPriority), 0xae20, 2);
    ldx16(cpu, read_dp16(cpu, MARKER_INDEX));
    write_absx16(cpu, MARKER_PRIORITY, cpu->A);
    lda16(cpu, read_abs16(cpu, MARKER_SCREEN_X));
    write_abs16(cpu, FIRST_MARKER_SCREEN_X, cpu->A);
    lda16(cpu, read_abs16(cpu, MARKER_SCREEN_Y));
    write_abs16(cpu, FIRST_MARKER_SCREEN_Y, cpu->A);
    inc_abs16(cpu, MARKER_COUNT);
}

static unsigned restore_edge_cell(CpuState *cpu) {
    unsigned direction = read_abs16(cpu, WALL_SIDE) & 3;
    if (direction == 0) {
        write_abs16(cpu, Y_FRACTION, 0);
    } else if (direction == 1) {
        inc_abs16(cpu, X_CELL);
        write_abs16(cpu, X_FRACTION, 0);
    } else if (direction == 2) {
        inc_abs16(cpu, Y_CELL);
        write_abs16(cpu, Y_FRACTION, 0);
    } else {
        write_abs16(cpu, X_FRACTION, 0);
    }
    return direction;
}

static unsigned finish_ground_transition(CpuState *cpu) {
    lda16(cpu, read_abs16(cpu, OLD_Z_FRACTION));
    write_abs16(cpu, Z_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, OLD_Z_LEVEL));
    write_abs16(cpu, Z_LEVEL, cpu->A);
    lda16(cpu, read_abs16(cpu, OLD_FLOOR_FRACTION));
    write_abs16(cpu, FLOOR_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, OLD_FLOOR_LEVEL));
    write_abs16(cpu, FLOOR_LEVEL, cpu->A);
    lda16(cpu, read_abs16(cpu, OLD_SURFACE));
    write_abs16(cpu, SURFACE, cpu->A);
    lda16(cpu, read_abs16(cpu, OLD_SHAPE));
    write_abs16(cpu, SHAPE, cpu->A);
    return restore_edge_cell(cpu);
}

static int check_preview_end(CpuState *cpu) {
    cpu->master_cycles += 8;
    charge_cycles(cpu, 5);
    uint16_t terrain = read_abs16(cpu, SHAPE);
    if (terrain != 0) {
        charge_cycles(cpu, 7);
        uint16_t z_high = read_abs16(cpu, Z_LEVEL);
        if ((z_high & 0x8000u) == 0) {
            charge_cycles(cpu, 15);
            write_abs16(cpu, PAST_EDGE, 0);
            cpu->_flag_C = 0;
            return 0;
        }
        charge_cycles(cpu, 1);
    } else {
        charge_cycles(cpu, 3);
    }

    charge_cycles(cpu, 5);
    if (read_abs16(cpu, PAST_EDGE) == 0) {
        charge_cycles(cpu, 112);
        inc_abs16(cpu, PAST_EDGE);
        lda16(cpu, read_abs16(cpu, POINT_COUNT));
        write_abs16(cpu, POINTS_BEFORE_EDGE, cpu->A);
        lda16(cpu, read_abs16(cpu, MARKER_COUNT));
        cpu->A = (uint16_t)(cpu->A + cpu->A);
        set_nz16(cpu, cpu->A);
        ldx16(cpu, cpu->A);
        lda16(cpu, read_abs16(cpu, OLD_X_FRACTION));
        write_absx16(cpu, MARKER_X_FRACTION, cpu->A);
        lda16(cpu, read_abs16(cpu, OLD_X_CELL));
        write_absx16(cpu, MARKER_X, cpu->A);
        lda16(cpu, read_abs16(cpu, OLD_Y_FRACTION));
        write_absx16(cpu, MARKER_Y_FRACTION, cpu->A);
        lda16(cpu, read_abs16(cpu, OLD_Y_CELL));
        write_absx16(cpu, MARKER_Y, cpu->A);
        lda16(cpu, read_abs16(cpu, OLD_FLOOR_FRACTION));
        write_absx16(cpu, MARKER_Z_FRACTION, cpu->A);
        lda16(cpu, read_abs16(cpu, OLD_FLOOR_LEVEL));
        write_absx16(cpu, MARKER_Z, cpu->A);
        lda16(cpu, ART_EDGE);
        write_absx16(cpu, MARKER_ART, cpu->A);
        cpu->_flag_C = 0;
        return 0;
    }

    charge_cycles(cpu, 10);
    uint16_t z_high = read_abs16(cpu, Z_LEVEL);
    lda16(cpu, z_high);
    cpu->_flag_C = (z_high & 0x8000u) != 0;
    charge_cycles(cpu, cpu->_flag_C ? 9 : 10);
    return cpu->_flag_C;
}

static void copy_loft_impact_cell(CpuState *cpu) {
    write_dp16(cpu, BORDER_X_FRACTION, read_abs16(cpu, X_FRACTION));
    write_dp16(cpu, BORDER_X_CELL, read_abs16(cpu, X_CELL));
    write_dp16(cpu, BORDER_Y_FRACTION, read_abs16(cpu, Y_FRACTION));
    write_dp16(cpu, BORDER_Y_CELL, read_abs16(cpu, Y_CELL));
    unsigned direction = read_abs16(cpu, WALL_SIDE) & 3;
    if (direction == 0) {
        write_dp16(cpu, BORDER_Y_FRACTION, 0);
    } else if (direction == 1) {
        write_dp16(cpu, BORDER_X_CELL, inc16(cpu, read_dp16(cpu, BORDER_X_CELL)));
        write_dp16(cpu, BORDER_X_FRACTION, 0);
    } else if (direction == 2) {
        write_dp16(cpu, BORDER_Y_CELL, inc16(cpu, read_dp16(cpu, BORDER_Y_CELL)));
        write_dp16(cpu, BORDER_Y_FRACTION, 0);
    } else {
        write_dp16(cpu, BORDER_X_FRACTION, 0);
    }
}

static void record_loft_impact(CpuState *cpu) {
    unsigned direction = read_abs16(cpu, WALL_SIDE) & 3;
    unsigned player = read_abs16(cpu, TURN);
    static const unsigned direction_costs[4] = {7, 10, 12, 5};
    charge_cycles(cpu, 70 + direction_costs[direction] + (player != 0 ? 87 : 86));
    inc_abs16(cpu, PAST_EDGE);
    lda16(cpu, read_abs16(cpu, POINT_COUNT));
    write_abs16(cpu, POINTS_BEFORE_EDGE, cpu->A);
    copy_loft_impact_cell(cpu);
    lda16(cpu, read_abs16(cpu, MARKER_COUNT));
    cpu->A = (uint16_t)(cpu->A + cpu->A);
    set_nz16(cpu, cpu->A);
    ldx16(cpu, cpu->A);
    lda16(cpu, read_dp16(cpu, BORDER_X_FRACTION));
    write_absx16(cpu, MARKER_X_FRACTION, cpu->A);
    lda16(cpu, read_dp16(cpu, BORDER_X_CELL));
    write_absx16(cpu, MARKER_X, cpu->A);
    lda16(cpu, read_dp16(cpu, BORDER_Y_FRACTION));
    write_absx16(cpu, MARKER_Y_FRACTION, cpu->A);
    lda16(cpu, read_dp16(cpu, BORDER_Y_CELL));
    write_absx16(cpu, MARKER_Y, cpu->A);
    lda16(cpu, read_abs16(cpu, OLD_FLOOR_FRACTION));
    write_absx16(cpu, MARKER_Z_FRACTION, cpu->A);
    lda16(cpu, read_abs16(cpu, OLD_FLOOR_LEVEL));
    write_absx16(cpu, MARKER_Z, cpu->A);
    lda16(cpu, ART_BALL);
    ldy16(cpu, read_abs16(cpu, TURN));
    if (cpu->Y != 0) lda16(cpu, ART_BALL_ALTERNATE);
    write_absx16(cpu, MARKER_ART, cpu->A);
}

static void ground_preview_loop(CpuState *cpu);

/* Returns nonzero when the contact-1 endpoint limit already used the
 * stacked root return; in that case AD97 is not run a second time. */
static int type1_contact_action(CpuState *cpu, unsigned contact) {
    if (contact == EVENT_BOUNCE) {
        finish_marker(cpu);
        return 2;
    }
    if (contact == EVENT_WALL || contact == EVENT_EDGE)
        inc_abs16(cpu, LEG);
    return 0;
}

static void type1_preview_loop(CpuState *cpu) {
    charge_cycles(cpu, 4);
    for (;;) {
        charge_cycles(cpu, 14);
        inc_abs16(cpu, PREVIEW_STEPS);
        trace_physics_core(cpu);
        physics_preview_step(cpu);

        charge_cycles(cpu, 10);
        uint16_t airborne = read_abs16(cpu, AIRBORNE);
        int same_state = airborne == read_abs16(cpu, OLD_AIRBORNE);
        charge_cycles(cpu, same_state ? 2 : 3);
        int skip_end_check = 0;
        if (!same_state) {
            charge_cycles(cpu, 13);
            inc_abs16(cpu, LEG);
            unsigned transition_surface = read_abs16(cpu, SHAPE);
            charge_cycles(cpu, transition_surface == 0 ? 2 : 3);
            if (transition_surface == 0) {
                record_loft_impact(cpu);
                skip_end_check = 1;
            }
        } else {
            charge_cycles(cpu, 2);
            if (airborne == 0) {
                charge_cycles(cpu, 5);
                skip_end_check = 1;
            } else {
                charge_cycles(cpu, 3);
            }
        }
        if (!skip_end_check) {
            charge_cycles(cpu, 6);
            if (check_preview_end(cpu)) {
                charge_cycles(cpu, 5);
                break;
            }
            charge_cycles(cpu, 3);
        }

        charge_cycles(cpu, 5);
        unsigned contact = read_abs16(cpu, STEP_EVENT);
        if (contact == 0) {
            charge_cycles(cpu, 3);
        } else {
            charge_cycles(cpu, 17);
            int action = type1_contact_action(cpu, contact);
            if (action == 2) {
                charge_cycles(cpu, 3);
                return;
            }
            if (contact == EVENT_WALL || contact == EVENT_EDGE)
                charge_cycles(cpu, 8);
        }

        charge_cycles(cpu, 8);
        dec_abs16(cpu, STEPS_TO_POINT);
        charge_cycles(cpu, cpu->_flag_Z ? 2 : 3);
        if (cpu->_flag_Z) {
            charge_cycles(cpu, 14);
            lda16(cpu, 3);
            write_abs16(cpu, STEPS_TO_POINT, cpu->A);
            record_sample(cpu);
        }
        charge_cycles(cpu, 5);
        if (read_abs16(cpu, AIRBORNE) != 0) {
            charge_cycles(cpu, 5);
            continue;
        }
        charge_cycles(cpu, 16);
        lda16(cpu, read_abs16(cpu, PREVIEW_STEPS));
        cmp16(cpu, cpu->A, read_abs16(cpu, STEP_LIMIT));
        charge_cycles(cpu, cpu->_flag_C ? 3 : 2);
        if (cpu->_flag_C)
            break;
    }
    finish_marker(cpu);
}

/* In the original, every type-2 exit converges on the shared RTS at $AE35
 * (or the early RTS at $AC1D for the contact-1 sample cap); both pop the
 * synthetic near frame pushed at the $AA2D dispatch and resume at the same
 * tail, so this loop has no outcome to report back. */
static void type2_preview_loop(CpuState *cpu) {
    charge_cycles(cpu, 4);
    for (;;) {
        charge_cycles(cpu, 14);
        inc_abs16(cpu, PREVIEW_STEPS);
        trace_physics_core(cpu);
        physics_preview_step(cpu);

        charge_cycles(cpu, 10);
        int changed = read_abs16(cpu, AIRBORNE) != read_abs16(cpu, OLD_AIRBORNE);
        charge_cycles(cpu, changed ? 3 : 2);
        if (changed) {
            charge_cycles(cpu, 29);
            lda16(cpu, read_long16(cpu, STEP_LIMITS, 0));
            cpu->_flag_C = 0;
            adc16(cpu, read_abs16(cpu, PREVIEW_STEPS));
            write_abs16(cpu, STEP_LIMIT, cpu->A);
            inc_abs16(cpu, LEG);
            ground_preview_loop(cpu);
            return;
        }
        charge_cycles(cpu, 9);
        if (check_preview_end(cpu)) {
            charge_cycles(cpu, 5);
            break;
        }
        charge_cycles(cpu, 3);

        charge_cycles(cpu, 5);
        unsigned contact = read_abs16(cpu, STEP_EVENT);
        if (contact == 0) {
            charge_cycles(cpu, 3);
        } else {
            charge_cycles(cpu, 17);
            if (contact == EVENT_BOUNCE) {
                charge_cycles(cpu, 6);
                cpu->master_cycles += 8;
                finish_marker(cpu);
                charge_cycles(cpu, 18);
                inc_abs16(cpu, LEG);
                lda16(cpu, read_abs16(cpu, MARKER_COUNT));
                cmp16(cpu, cpu->A, read_abs16(cpu, MARKER_LIMIT));
                charge_cycles(cpu, cpu->_flag_C ? 8 : 3);
                if (cpu->_flag_C)
                    return;
            } else if (contact == EVENT_WALL || contact == EVENT_EDGE) {
                charge_cycles(cpu, 8);
                inc_abs16(cpu, LEG);
            }
        }

        charge_cycles(cpu, 8);
        dec_abs16(cpu, STEPS_TO_POINT);
        charge_cycles(cpu, cpu->_flag_Z ? 2 : 3);
        if (cpu->_flag_Z) {
            charge_cycles(cpu, 14);
            lda16(cpu, 5);
            write_abs16(cpu, STEPS_TO_POINT, cpu->A);
            record_sample(cpu);
        }
        charge_cycles(cpu, 13);
        lda16(cpu, read_abs16(cpu, PREVIEW_STEPS));
        cmp16(cpu, cpu->A, read_abs16(cpu, STEP_LIMIT));
        charge_cycles(cpu, cpu->_flag_C ? 3 : 2);
        if (cpu->_flag_C)
            break;
    }
    finish_marker(cpu);
}

static void ground_preview_loop(CpuState *cpu) {
    charge_cycles(cpu, 4);
    for (;;) {
        charge_cycles(cpu, 14);
        inc_abs16(cpu, PREVIEW_STEPS);
        trace_physics_core(cpu);
        physics_preview_step(cpu);

        charge_cycles(cpu, 10);
        lda16(cpu, read_abs16(cpu, AIRBORNE));
        cmp16(cpu, cpu->A, read_abs16(cpu, OLD_AIRBORNE));
        charge_cycles(cpu, cpu->_flag_Z ? 2 : 3);
        if (!cpu->_flag_Z) {
            charge_cycles(cpu, 13);
            inc_abs16(cpu, LEG);
            unsigned transition_surface = read_abs16(cpu, SHAPE);
            charge_cycles(cpu, transition_surface == 0 ? 2 : 3);
            if (transition_surface == 0) {
                charge_cycles(cpu, 80);
                unsigned direction = finish_ground_transition(cpu);
                charge_cycles(cpu, direction == 0 ? 11 : direction == 1 ? 16 : direction == 2 ? 19 : 8);
            } else {
                charge_cycles(cpu, 3);
            }
            break;
        }
        charge_cycles(cpu, 4);
        ldx16(cpu, cpu->A);
        if (cpu->X != 0) {
            charge_cycles(cpu, 1);
            break;
        }
        charge_cycles(cpu, 3);

        charge_cycles(cpu, 5);
        unsigned contact = read_abs16(cpu, STEP_EVENT);
        if (contact == 0) {
            charge_cycles(cpu, 3);
        } else {
            charge_cycles(cpu, 17);
            if (contact == EVENT_BOUNCE) {
                charge_cycles(cpu, 3);
                break;
            }
            if (contact == EVENT_WALL || contact == EVENT_EDGE) {
                charge_cycles(cpu, 8);
                inc_abs16(cpu, LEG);
            }
        }

        charge_cycles(cpu, 8);
        dec_abs16(cpu, STEPS_TO_POINT);
        charge_cycles(cpu, cpu->_flag_Z ? 2 : 3);
        if (cpu->_flag_Z) {
            charge_cycles(cpu, 14);
            lda16(cpu, 3);
            write_abs16(cpu, STEPS_TO_POINT, cpu->A);
            record_sample(cpu);
        }
        charge_cycles(cpu, 5);
        if (read_abs16(cpu, AIRBORNE) != 0) {
            charge_cycles(cpu, 5);
            continue;
        }
        charge_cycles(cpu, 16);
        lda16(cpu, read_abs16(cpu, PREVIEW_STEPS));
        cmp16(cpu, cpu->A, read_abs16(cpu, STEP_LIMIT));
        charge_cycles(cpu, cpu->_flag_C ? 3 : 2);
        if (cpu->_flag_C)
            break;
    }
    finish_marker(cpu);
}

RecompReturn KdcHleAimingPreview(CpuState *cpu) {
    /* The native implementation is written for the state every verified call
     * site uses: native mode, binary arithmetic, 16-bit memory and index
     * widths, and DBR pointing at the WRAM mirror.  Anything else runs the
     * original bytes instead. */
    if (cpu->emulation || cpu->_flag_D || cpu->m_flag || cpu->x_flag ||
        cpu->DB != 0x7e)
        return run_original_preview(cpu);
    charge_cycles(cpu, 211);
    copy_start_position(cpu);
    write_abs16(cpu, SHOT_STARTED, 0);
    write_abs16(cpu, PREVIEW_STEPS, 0);
    write_abs16(cpu, MARKER_COUNT, 0);
    write_abs16(cpu, LEG, 0);
    write_abs16(cpu, PAST_EDGE, 0);
    lda16(cpu, 1);
    write_abs16(cpu, STEPS_TO_POINT, cpu->A);
    write_abs16(cpu, POINT_COUNT, 0);
    write_abs16(cpu, AIR_STEPS, 0);
    ldx16(cpu, read_abs16(cpu, TURN_PLAYER));
    lda16(cpu, read_absx16(cpu, PLAYER_IN_WATER));
    write_abs16(cpu, IN_WATER, cpu->A);
    write_abs16(cpu, SEAM_STEPS, 0);
    write_abs16(cpu, WATER_LEVEL, 0);
    write_abs16(cpu, WATER_FRACTION, 0);
    lda16(cpu, read_abs16(cpu, POWER_MAX));
    prepare_speed_coefficient(cpu);
    lda16(cpu, read_abs16(cpu, CHOSEN_SPIN_SIDE));
    write_abs16(cpu, SPIN_SIDE, cpu->A);
    lda16(cpu, read_abs16(cpu, CHOSEN_SPIN_AHEAD));
    write_abs16(cpu, SPIN_AHEAD, cpu->A);
    prepare_spin_effects(cpu);
    prepare_initial_velocities(cpu);

    lda16(cpu, read_abs16(cpu, PREVIEW_KIND));
    cpu->A = (uint16_t)(cpu->A + cpu->A);
    set_nz16(cpu, cpu->A);
    ldx16(cpu, cpu->A);
    lda16(cpu, read_long16(cpu, STEP_LIMITS, cpu->X));
    write_abs16(cpu, STEP_LIMIT, cpu->A);
    lda16(cpu, read_abs16(cpu, SHOT_ROLLS) ^ 1);
    write_abs16(cpu, AIRBORNE, cpu->A);
    call_owned_surface_query(cpu, 0xaa1au);
    copy_surface_height(cpu);
    snapshot_motion_state(cpu);

    cpu->master_cycles += 8;
    lda16(cpu, read_abs16(cpu, PREVIEW_KIND));
    uint16_t dispatch_type = cpu->A;
    if (dispatch_type == PATH_ROLLS) {
        ground_preview_loop(cpu);
    } else if (dispatch_type == PATH_FLIES) {
        type1_preview_loop(cpu);
    } else if (dispatch_type == PATH_BOUNCES) {
        type2_preview_loop(cpu);
    }
    charge_cycles(cpu, 11);
    write_abs16(cpu, FELL_OUT, 0);
    finish_long_call(cpu);
    return RECOMP_RETURN_NORMAL;
}

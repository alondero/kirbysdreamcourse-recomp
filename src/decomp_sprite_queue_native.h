#ifndef KDC_DECOMP_SPRITE_QUEUE_NATIVE_H
#define KDC_DECOMP_SPRITE_QUEUE_NATIVE_H

/* Stage 4 form of the layout record loop (docs/decompilation.md).
 *
 * A layout record is five bytes: Y offset, tile word, X offset, flags. Expanding
 * one appends an OAM entry at X and shifts two bits, the X sign and the size,
 * into the high-table accumulator.
 *
 * One record outlasts a scanline, so it is cut into four spans. Each span works
 * out its result and its exact cost, and commits only when it ends before the
 * beam has anything to say. Otherwise it changes nothing and returns false, and
 * the instruction-level body in decomp_sprite_queue_expander.h runs the span.
 * That body also keeps the rare paths: commands, links, rejected entries and the
 * end of a layout. */

/* The direct page is at zero while layouts expand. */
enum {
    SPRITE_HIGH_POINTER = 0x2e, SPRITE_HIGH_BITS = 0x31, SPRITE_OAM_LIMIT = 0x32,
    SPRITE_BASE_X = 0x36, SPRITE_BASE_Y = 0x38, SPRITE_SIGN = 0x3a,
    SPRITE_PRIORITY = 0x3f, SPRITE_RECORD_SIZE = 5
};

/* Bus activity of a span: program bytes fetched, internal cycles, and bytes
 * transferred to or from WRAM and the layout. Each cost below names the
 * instructions it adds up, as they appear in decomp_sprite_queue_expander.h. */
typedef struct SpanCost { unsigned fetch, internal, wram, layout; } SpanCost;

typedef struct LayoutSpans {
    uint8_t *ram;
    const uint8_t *rom;         /* the data bank from $8000 up, once a record needs it */
    unsigned fetch_clocks, rom_clocks;
    uint64_t quiet_until;
} LayoutSpans;

typedef struct LayoutRecord {
    const uint8_t *bytes;
    unsigned clocks;            /* for each byte read */
} LayoutRecord;

static inline SpanCost AddCost(SpanCost a, unsigned fetch, unsigned internal,
                               unsigned wram) {
    return (SpanCost){a.fetch + fetch, a.internal + internal, a.wram + wram, a.layout};
}

static inline uint16_t Word(const uint8_t *at) {
    return (uint16_t)(at[0] | (at[1] << 8));
}

static inline void PutWord(uint8_t *at, uint16_t value) {
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
}

static LayoutSpans LayoutSpansBegin(const CpuState *cpu) {
    LayoutSpans spans = {0};
    const uint32_t bank = (uint32_t)cpu->DB << 16;
    if (cpu->D != 0) return spans;
    spans.ram = cpu->ram;
    spans.fetch_clocks = cpu_region_speed(((uint32_t)cpu->PB << 16) | 0x8000);
    spans.rom_clocks = cpu_region_speed(bank | 0x8000);
    return spans;
}

/* Most layouts are ROM data; the game builds some in WRAM. The record may not
 * overlap page zero, which holds the expander's own variables, or cross into
 * another region, and the OAM entry must be in low WRAM. */
static bool FindRecord(LayoutSpans *spans, const CpuState *cpu, LayoutRecord *record) {
    const unsigned y = cpu->Y, end = y + SPRITE_RECORD_SIZE;
    if (!spans->ram || cpu->X < 0x100 || cpu->X >= 0x1ff0 || y < 0x100 || end > 0x10000)
        return false;
    if (cpu->DB == 0x7e || cpu->DB == 0x7f) {
        *record = (LayoutRecord){spans->ram + ((size_t)(cpu->DB & 1) << 16) + y, SNES_CYC_SLOW};
        return true;
    }
    if ((cpu->DB & 0x7f) >= 0x40) return false;
    if (end <= 0x2000) {
        *record = (LayoutRecord){spans->ram + y, SNES_CYC_SLOW};
        return true;
    }
    if (y < 0x8000 || !g_snes) return false;
    /* Not RomPtr, which reports an unmapped bank as a failure of the game. */
    if (!spans->rom) spans->rom = cart_getRomPtr(g_snes->cart, cpu->DB, 0x8000);
    if (!spans->rom) return false;
    *record = (LayoutRecord){spans->rom + (y - 0x8000), spans->rom_clocks};
    return true;
}

/* Charge a span that starts at pc, or refuse it. The clock is settled again
 * only when the span does not fit the window that is already known. */
static bool ReserveSpan(LayoutSpans *spans, CpuState *cpu, uint16_t pc, SpanCost cost,
                        unsigned layout_clocks) {
    const uint64_t clocks = (uint64_t)cost.fetch * spans->fetch_clocks +
                            (uint64_t)cost.internal * SNES_CYC_INTERNAL +
                            (uint64_t)cost.wram * SNES_CYC_SLOW +
                            (uint64_t)cost.layout * layout_clocks;
    if (cpu->master_cycles + clocks >= spans->quiet_until) {
        BeamInstructionBoundary(cpu, pc);
        spans->quiet_until = GuestQuietUntil(cpu);
        if (cpu->master_cycles + clocks >= spans->quiet_until) return false;
    }
    cpu->cycles += cost.fetch + cost.internal + cost.wram + cost.layout;
    cpu->master_cycles += clocks;
    return true;
}

static inline void CommitFlags(CpuState *cpu, uint8_t mask, uint8_t bits) {
    cpu->P = (uint8_t)((cpu->P & ~mask) | bits);
    cpu_p_to_mirrors(cpu);
}

static inline uint8_t FlagsNZ(unsigned value, unsigned sign) {
    return (uint8_t)((value == 0 ? CPU_P_Z : 0) | (value & sign ? CPU_P_N : 0));
}

static inline void SetLowA(CpuState *cpu, uint8_t value) {
    cpu->A = (uint16_t)((cpu->A & 0xff00) | value);
}

/* Place the entry vertically and copy its tile word. */
static bool NativePlaceY(LayoutSpans *spans, CpuState *cpu, uint16_t pc, bool priority) {
    LayoutRecord found;
    if (!FindRecord(spans, cpu, &found)) return false;
    const uint8_t *record = found.bytes;
    const uint8_t dy = record[0];
    /* A link, or a command in one of the two expanders. */
    if (dy == 0x80 || dy == 0x7e || dy == 0x7f) return false;

    const uint16_t offset = dy & 0x80 ? (uint16_t)(0xff00 | dy) : dy;
    const uint16_t base = Word(spans->ram + SPRITE_BASE_Y);
    const uint16_t y = (uint16_t)(base + offset);
    const bool on_screen = y < 0xe0;
    if (!on_screen && y < 0xffe0) return false;

    /* LDA layout,Y; AND #; and unless a priority applies, CMP #; BEQ. The four
     * layout bytes are this word and the tile word. */
    SpanCost cost = priority ? (SpanCost){6, 1, 0, 4} : (SpanCost){11, 1, 0, 4};
    cost = dy & 0x80 ? AddCost(cost, 11, 1, 0)      /* CMP #; BCC; BEQ; ORA #; CLC */
                     : AddCost(cost, 5, 1, 0);      /* CMP #; BCC taken */
    cost = AddCost(cost, 5, 0, 2);                  /* ADC dp; CMP # */
    cost = on_screen ? AddCost(cost, 2, 1, 0)       /* BCC taken */
                     : AddCost(cost, 7, 1, 0);      /* BCC; CMP #; BCS taken */
    cost = AddCost(cost, 9, 4, 4);                  /* STA dp,X; LDA layout,Y; STA dp,X; SEP */
    if (priority) cost = AddCost(cost, 5, 0, 2);    /* AND #; ORA dp */
    if (!ReserveSpan(spans, cpu, pc, cost, found.clocks)) return false;

    uint8_t *oam = spans->ram + cpu->X;
    PutWord(oam + 1, y);
    uint16_t tile = Word(record + 1);
    if (priority)
        tile = (uint16_t)((tile & 0xcfff) | Word(spans->ram + SPRITE_PRIORITY));
    PutWord(oam + 2, tile);

    cpu->A = tile;
    cpu->open_bus = (uint8_t)(tile >> 8);
    const bool overflow = ~(base ^ offset) & (base ^ y) & 0x8000;
    CommitFlags(cpu, CPU_P_N | CPU_P_V | CPU_P_Z | CPU_P_C,
                (uint8_t)(FlagsNZ(tile, 0x8000) | (overflow ? CPU_P_V : 0) |
                          (on_screen ? 0 : CPU_P_C) | CPU_P_M));
    return true;
}

/* Place the entry horizontally. Its ninth bit is left in the accumulator. */
static bool NativePlaceX(LayoutSpans *spans, CpuState *cpu, uint16_t pc) {
    LayoutRecord found;
    if (!FindRecord(spans, cpu, &found)) return false;
    const uint8_t dx = found.bytes[3];
    const uint8_t sign = dx & 0x80 ? 0xff : 0;
    const unsigned low = dx + spans->ram[SPRITE_BASE_X];
    const uint8_t base_high = spans->ram[SPRITE_BASE_X + 1];
    const unsigned sum = sign + base_high + (low >> 8);
    const uint8_t high = (uint8_t)sum;
    if (high != 0 && high != 0xff) return false;

    SpanCost cost = {5, 1, 1, 1};                   /* STZ dp; LDA layout,Y */
    cost = sign ? AddCost(cost, 4, 1, 2)            /* BPL; DEC dp */
                : AddCost(cost, 2, 1, 0);           /* BPL taken */
    cost = AddCost(cost, 9, 2, 4);                  /* CLC; ADC dp; STA dp,X; LDA dp; ADC dp */
    cost = high ? AddCost(cost, 6, 0, 0)            /* BEQ; CMP #; BNE */
                : AddCost(cost, 2, 1, 0);           /* BEQ taken */
    if (!ReserveSpan(spans, cpu, pc, cost, found.clocks)) return false;

    spans->ram[SPRITE_SIGN] = sign;
    spans->ram[cpu->X] = (uint8_t)low;
    SetLowA(cpu, high);
    cpu->open_bus = base_high;
    const bool overflow = ~(sign ^ base_high) & (sign ^ high) & 0x80;
    const bool carry = high || sum > 0xff;
    CommitFlags(cpu, CPU_P_N | CPU_P_V | CPU_P_Z | CPU_P_C,
                (uint8_t)(CPU_P_Z | (overflow ? CPU_P_V : 0) | (carry ? CPU_P_C : 0)));
    return true;
}

/* Shift the X sign and the size into the high table and step to the next entry.
 * A marker bit falls out when four entries have filled a byte. */
static bool NativePackHighBits(LayoutSpans *spans, CpuState *cpu, uint16_t pc) {
    LayoutRecord found;
    if (!FindRecord(spans, cpu, &found)) return false;
    uint8_t *const ram = spans->ram;
    const uint8_t *flags = found.bytes + 4;
    const unsigned sign_bit = (cpu->A >> 7) & 1;
    const unsigned size_bit = *flags & 1;
    const uint8_t old = ram[SPRITE_HIGH_BITS];
    const uint8_t packed = (uint8_t)((old >> 2) | (sign_bit << 6) | (size_bit << 7));
    const bool full = old & 2;

    /* ROL; ROR dp; LDA layout,Y; ROR; ROR dp. The second layout byte is the
     * final LDA's. */
    SpanCost cost = {9, 5, 4, 2};
    uint32_t target = 0;
    if (full) {
        const uint32_t pointer = Word(ram + SPRITE_HIGH_POINTER) |
                                 ((uint32_t)ram[SPRITE_HIGH_POINTER + 2] << 16);
        target = pointer & 0xffff;
        if ((pointer >> 16) != 0 || target < 0x100 || target >= 0x2000) return false;
        cost = AddCost(cost, 12, 1, 8);     /* BCC; LDA dp; STA [dp]; INC dp; LDA #; STA dp */
    } else {
        cost = AddCost(cost, 2, 1, 0);      /* BCC taken */
    }
    cost = AddCost(cost, 7, 5, 0);          /* INX four times; LDA layout,Y */
    if (!ReserveSpan(spans, cpu, pc, cost, found.clocks)) return false;

    if (full) {
        ram[target] = packed;
        ++ram[SPRITE_HIGH_POINTER];
        ram[SPRITE_HIGH_BITS] = 0x80;
    } else {
        ram[SPRITE_HIGH_BITS] = packed;
    }
    cpu->X = (uint16_t)(cpu->X + 4);
    SetLowA(cpu, *flags);
    cpu->open_bus = *flags;
    CommitFlags(cpu, CPU_P_N | CPU_P_Z | CPU_P_C,
                (uint8_t)(FlagsNZ(*flags, 0x80) | (full ? CPU_P_C : 0)));
    return true;
}

/* Step to the next record while the layout and OAM both have room. */
static bool NativeAdvance(LayoutSpans *spans, CpuState *cpu, uint16_t pc) {
    if (!spans->ram || cpu->_flag_N) return false;
    const uint16_t limit = Word(spans->ram + SPRITE_OAM_LIMIT);
    if (cpu->X >= limit) return false;
    /* BMI; CPX dp; BCC taken; INY five times; REP */
    if (!ReserveSpan(spans, cpu, pc, (SpanCost){13, 7, 2, 0}, 0)) return false;
    cpu->Y = (uint16_t)(cpu->Y + SPRITE_RECORD_SIZE);
    cpu->open_bus = (uint8_t)(limit >> 8);
    CommitFlags(cpu, CPU_P_N | CPU_P_Z | CPU_P_C | CPU_P_M, FlagsNZ(cpu->Y, 0x8000));
    return true;
}

#endif

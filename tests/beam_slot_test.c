/* Recovered C that continues past HDMA slots must see the timeline it would see
 * if it returned to the frame driver at each one.
 *
 * The real frame driver and the real src/decomp_guest.c run random guest programs
 * against a small beam model: DMA that crosses slots, raster IRQs, late NMIs, waits
 * and HDMA that steals bus time. Each program runs four times: unwinding at every
 * slot, continuing past slots, continuing with Stage 4 spans, and with quiet windows,
 * in which the boundary between two instructions is skipped. Everything the hardware
 * could observe, with its clock, must be the same. */
#include <stdio.h>
#include <string.h>

#include "beam_frame_driver.h"
#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "decomp_guest.h"
#include "snes/cx4.h"
#include "snes/dma.h"
#include "snes/interp_bridge.h"
#include "snes/sa1.h"
#include "snes/snes.h"

enum { LINE = 1364, LINES = 262, OPS = 512, FRAMES = 4, LOG = 1 << 16 };

static Snes s_snes;
static Ppu s_ppu;
static Cart s_cart;
CpuState g_cpu;
Snes *g_snes = &s_snes;
Ppu *g_ppu = &s_ppu;
uint64_t g_apu_last_sync_master;

static uint32_t s_random;
static uint32_t below(uint32_t limit) {
    s_random ^= s_random << 13;
    s_random ^= s_random >> 17;
    s_random ^= s_random << 5;
    return s_random % limit;
}

/* ---- What the hardware can observe -------------------------------------------- */

typedef struct Event { uint64_t clock; uint32_t kind, value; } Event;
typedef struct Trace { unsigned count; Event events[LOG]; } Trace;
static Trace s_traces[4], *s_trace;
static void observe(char kind, uint32_t value) {
    if (s_trace->count < LOG)
        s_trace->events[s_trace->count] = (Event){g_cpu.master_cycles, (uint8_t)kind, value};
    ++s_trace->count;
}

/* ---- Beam, refresh and HDMA --------------------------------------------------- */

static uint32_t irq_distance(void) {
    if (!s_snes.hIrqEnabled && !s_snes.vIrqEnabled) return 0;
    const uint32_t target = s_snes.hIrqEnabled ? s_snes.hTimer * 4u : 0;
    uint32_t distance = 0, h = s_snes.hPos, v = s_snes.vPos;
    for (unsigned scanned = 0; scanned <= LINES; ++scanned) {
        if ((!s_snes.vIrqEnabled || v == s_snes.vTimer) && target >= h && distance + target > h)
            return distance + target - h;
        distance += LINE;
        distance -= h;
        h = 0;
        v = (v + 1) % LINES;
        if ((!s_snes.vIrqEnabled || v == s_snes.vTimer) && target == 0) return distance;
    }
    return 0;
}
uint32_t snes_master_clocks_until_irq(const Snes *snes) {
    return snes->inIrq ? 0 : irq_distance();
}
uint32_t snes_master_clocks_until_line(const Snes *snes, uint32_t line) {
    const uint32_t field = LINE * LINES, now = snes->vPos * LINE + snes->hPos;
    return (line * LINE + field - now) % field;
}
/* Like the real walk, stops one clock past a comparator match. */
void snes_advance_master_cycles(Snes *snes, uint32_t clocks) {
    const uint32_t match = irq_distance();
    if (match && match < clocks) {
        snes->inIrq = true;
        clocks = match + 1;
    }
    const uint32_t at = (snes->vPos * LINE + snes->hPos + clocks) % (LINE * LINES);
    snes->vPos = (uint16_t)(at / LINE);
    snes->hPos = (uint16_t)(at % LINE);
    snes->beamMasterLast += clocks;
}
void snes_sync_master_clock(Snes *snes, uint64_t clock) {
    if (clock < snes->beamMasterLast) snes->beamMasterLast = clock;
    else if (clock > snes->beamMasterLast)
        snes_advance_master_cycles(snes, (uint32_t)(clock - snes->beamMasterLast));
}

static uint64_t s_refresh_phase, s_refresh_upto;
void snes_refresh_charge(void) {
    s_refresh_phase += g_cpu.master_cycles - s_refresh_upto;
    while (s_refresh_phase >= LINE) {
        s_refresh_phase += 40 - LINE;
        g_cpu.master_cycles += 40;
    }
    s_refresh_upto = g_cpu.master_cycles;
}
void snes_refresh_exempt(void) {
    s_refresh_phase = (s_refresh_phase + g_cpu.master_cycles - s_refresh_upto) % LINE;
    s_refresh_upto = g_cpu.master_cycles;
}

static struct {
    unsigned continued, native, irq_in_transfer, nmi_in_transfer, field_ended, slot_passed, irqs, nmis, skipped;
} s_seen;
static uint32_t s_hdma_seed;
static void queue_nmi(void) {
    s_snes.lateNmiQueued = true;
    s_snes.lateNmiDue = g_cpu.master_cycles + 6;
}
static uint32_t hdma(char kind) {
    const uint32_t mix = (s_snes.vPos + 1) * 2654435761u ^ s_hdma_seed;
    observe(kind, s_snes.vPos);
    if (mix >> 24 == 0 && !s_snes.lateNmiQueued) {
        queue_nmi();
        ++s_seen.nmi_in_transfer;
    }
    return mix & 0x300 ? 0 : 8 + (mix >> 10) % 600;
}
uint32_t dma_initHdmaCounted(Dma *dma) { (void)dma; return hdma('I'); }
uint32_t dma_doHdmaCounted(Dma *dma) { (void)dma; return hdma('H'); }

/* ---- The guest program -------------------------------------------------------- */

typedef enum Kind { WORK, STORE, DMA, ARM_IRQ, DISARM_IRQ, SEI, CLI, LATE_NMI, WAIT } Kind;
typedef struct Op { Kind kind; uint32_t value; } Op;
static Op s_ops[OPS];
static int s_run;                       /* 0 unwinds, 1 continues, 2 adds spans, 3 quiet windows */
static uint32_t s_resume;
static unsigned s_polls;
static const char *s_failure;

static void guest_op(const Op *op) {
    g_guest_op_start_master = g_cpu.master_cycles;
    /* These act through registers, which is what ends a quiet window. */
    if (op->kind == STORE || (op->kind >= DMA && op->kind <= DISARM_IRQ) || op->kind == LATE_NMI)
        GuestRegisterWrite(&g_cpu, 0x804200, true, 0);
    g_cpu.master_cycles += op->kind == WORK ? op->value : 24;
    switch (op->kind) {
    case WORK: g_cpu.X = (uint16_t)(g_cpu.X * 5 + op->value); break;
    case STORE: observe('S', op->value ^ g_cpu.X); break;
    case DMA: {
        bool init;
        const uint64_t slot = snes_beam_frame_driver_next_hdma_event(&init);
        g_cpu.master_cycles += op->value;
        snes_sync_master_clock(g_snes, g_cpu.master_cycles);
        s_seen.slot_passed += s_snes.beamMasterLast > slot;
        break;
    }
    case ARM_IRQ:
        s_snes.hIrqEnabled = op->value & 1;
        s_snes.vIrqEnabled = !s_snes.hIrqEnabled || (op->value & 2);
        s_snes.hTimer = (uint16_t)((op->value >> 2) % 340);
        s_snes.vTimer = (uint16_t)((op->value >> 12) % LINES);
        break;
    case DISARM_IRQ: s_snes.hIrqEnabled = s_snes.vIrqEnabled = s_snes.inIrq = false; break;
    case SEI: g_cpu._flag_I = 1; break;
    case CLI: g_cpu._flag_I = 0; break;
    case LATE_NMI: if (!s_snes.lateNmiQueued) queue_nmi(); break;
    case WAIT: break;
    }
}

static void check_quiet_window(uint64_t until) {
    bool init;
    if (!until) return;
    if (s_snes.lateNmiQueued) s_failure = "quiet with an NMI queued";
    if (s_snes.inIrq || s_snes.hIrqEnabled || s_snes.vIrqEnabled)
        s_failure = "quiet with an IRQ armed";
    if (until + 40 > snes_beam_frame_driver_next_hdma_event(&init))
        s_failure = "quiet up to a slot, without room for a refresh";
    if (until + 40 > g_cpu.master_cycles + LINE) s_failure = "quiet for more than a line";
}

/* The next boundary is about to be skipped: it must have had nothing to do. */
static void check_skipped_boundary(void) {
    bool init;
    ++s_seen.skipped;
    if (s_snes.lateNmiQueued) s_failure = "skipped with an NMI queued";
    if (s_snes.inIrq || s_snes.hIrqEnabled || s_snes.vIrqEnabled)
        s_failure = "skipped with an IRQ armed";
    if (interp_bridge_lle_master_deadline_reached(&g_cpu)) s_failure = "skipped a deadline";
    if (g_cpu.master_cycles >= snes_beam_frame_driver_next_hdma_event(&init)) s_failure = "skipped a slot";
    if (s_refresh_phase + g_cpu.master_cycles - s_refresh_upto >= LINE) s_failure = "skipped a refresh";
}

/* Samples only the deadline before an instruction, like the older units. */
static RecompReturn guest_body(CpuState *cpu) {
    unsigned at = s_resume & (OPS - 1);
    for (;;) {
        if (GuestQuiet(cpu)) check_skipped_boundary();
        if (GuestDeadlineDue(cpu)) {
            g_guest_yield_pc = 0x808000u | at;
            longjmp(g_guest_yield_env[g_guest_yield_depth - 1], 1);
        }
        if (s_run == 2) {
            const uint64_t until = GuestQuietUntil(cpu);
            unsigned end = at;
            uint64_t clocks = 0;
            check_quiet_window(until);
            while (end < OPS && end < at + 12 && s_ops[end].kind == WORK)
                clocks += s_ops[end++].value;
            if (end > at && cpu->master_cycles + clocks < until) {
                for (; at < end; ++at) guest_op(&s_ops[at]);
                at &= OPS - 1;
                ++s_seen.native;
                continue;
            }
        }
        guest_op(&s_ops[at]);
        /* A poll that finds nothing leaves the CPU parked for up to a line. */
        if (s_ops[at].kind == WAIT && s_polls++ < s_ops[at].value) {
            snes_sync_master_clock(g_snes, cpu->master_cycles);
            s_resume = 0x808000u | at;
            return RECOMP_RETURN_NORMAL;
        }
        s_polls = 0;
        at = (at + 1) & (OPS - 1);
    }
}

/* ---- The bridge --------------------------------------------------------------- */

static uint64_t s_deadline;
static void (*s_boundary_hook)(void);
static void (*s_event_hook)(CpuState *, uint32_t);
void interp_bridge_set_master_deadline(uint64_t clock) { s_deadline = clock; }
int interp_bridge_lle_master_deadline_reached(const CpuState *cpu) {
    return (s_deadline && cpu->master_cycles >= s_deadline) ||
           (s_snes.lateNmiQueued && cpu->master_cycles >= s_snes.lateNmiDue);
}
RecompReturn interp_bridge_lle_yield_unwind(CpuState *cpu, uint32_t pc) {
    (void)cpu;
    s_resume = pc;
    return RECOMP_RETURN_LLE_UNWIND_BASE;
}
uint32_t interp_bridge_lle_resume_pc(void) { return s_resume; }
int interp_bridge_lle_took_wai(void) { return 0; }
bool interp_bridge_in_interrupt_body(void) { return false; }
void interp_bridge_run_original_next(uint32_t pc) { (void)pc; }
void interp_bridge_set_interrupt_boundary_hook(void (*hook)(void)) { s_boundary_hook = hook; }
void interp_bridge_set_interrupt_event_hook(void (*hook)(CpuState *, uint32_t)) {
    s_event_hook = hook;
}
int interp_bridge_run_until_quiescent(CpuState *cpu, uint32_t pc) {
    s_resume = pc;
    (void)GuestEnter(cpu, (uint16_t)pc, 0, true, guest_body);
    return 1;
}

static uint8_t s_stack[0x10000];
int interp_bridge_run_interrupt(CpuState *cpu, uint32_t vector) {
    const bool nmi = vector == 0x1234;
    observe(nmi ? 'N' : 'Q', s_snes.vPos);
    ++*(nmi ? &s_seen.nmis : &s_seen.irqs);
    if (!nmi) s_snes.inIrq = false;
    for (unsigned op = 0; op < 20; ++op) {
        cpu->master_cycles += 34;
        snes_refresh_charge();
        if (s_boundary_hook) s_boundary_hook();
        if (s_event_hook && s_snes.lateNmiQueued && cpu->master_cycles >= s_snes.lateNmiDue)
            s_event_hook(cpu, 0x009000u + op);
    }
    cpu->P = s_stack[(uint16_t)(cpu->S + 1)];
    cpu_p_to_mirrors(cpu);
    s_resume = s_stack[(uint16_t)(cpu->S + 2)] | s_stack[(uint16_t)(cpu->S + 3)] << 8 |
               s_stack[(uint16_t)(cpu->S + 4)] << 16;
    cpu->S += 4;
    cpu->master_cycles += 44;
    if (s_boundary_hook) s_boundary_hook();
    return 1;
}

/* The seam under test. Run 0 is the driver without it. */
SnesBeamSlot __real_snes_beam_frame_driver_continue_past_slot(bool init, uint64_t event);
SnesBeamSlot __wrap_snes_beam_frame_driver_continue_past_slot(bool init, uint64_t event) {
    if (s_run == 0) return SNES_BEAM_SLOT_REFUSED;
    const bool irq = s_snes.inIrq;
    const bool must_stop = s_snes.lateNmiQueued || (irq && !g_cpu._flag_I);
    const unsigned events = s_trace->count;
    const SnesBeamSlot result = __real_snes_beam_frame_driver_continue_past_slot(init, event);
    if (result != SNES_BEAM_SLOT_REFUSED && must_stop) s_failure = "continued with an interrupt to deliver";
    if (result == SNES_BEAM_SLOT_REFUSED && s_trace->count != events) s_failure = "refused after servicing the slot";
    s_seen.continued += result == SNES_BEAM_SLOT_CONTINUE;
    s_seen.field_ended += result == SNES_BEAM_SLOT_YIELD && !s_snes.lateNmiQueued && !s_snes.inIrq;
    s_seen.irq_in_transfer += result && !irq && s_snes.inIrq && !g_cpu._flag_I;
    return result;
}

/* ---- Everything else the two sources link against ----------------------------- */

uint32_t cpu_region_speed(uint32_t address) { (void)address; return 8; }
uint8 cpu_read8_paced(CpuState *cpu, uint8 bank, uint16 address) {
    (void)bank;
    cpu->master_cycles += 8;
    return address == 0xffea ? 0x34 : address == 0xffee ? 0x78 : address == 0xffeb ? 0x12 : 0x56;
}
void cpu_write8_paced(CpuState *cpu, uint8 bank, uint16 address, uint8 value) {
    (void)bank;
    cpu->master_cycles += 8;
    s_stack[address] = value;
}
uint16 cpu_read16_paced(CpuState *cpu, uint8 bank, uint16 address) {
    (void)cpu; (void)bank; (void)address;
    return 0;
}
void cpu_write16_paced(CpuState *cpu, uint8 bank, uint16 address, uint16 value) {
    (void)cpu; (void)bank; (void)address; (void)value;
}
RecompReturn interp_tier_run_call_frame(CpuState *cpu, uint32 target, uint32 source, uint8 frame,
                                        uint32 *result) {
    (void)cpu; (void)target; (void)source; (void)frame; (void)result;
    s_failure = "the body was not entered";
    return RECOMP_RETURN_NORMAL;
}
uint8_t snes_read(Snes *snes, uint32_t address) { (void)snes; (void)address; return 0x80; }
void snes_set_hdma_beam_enabled(Snes *snes, bool enabled) { (void)snes; (void)enabled; }
void snes_set_raster_irq_beam_enabled(bool enabled) { (void)enabled; }
void snes_refresh_state_get(uint64_t *phase, uint64_t *upto) {
    *phase = s_refresh_phase;
    *upto = s_run == 3 ? s_refresh_upto : UINT64_MAX;        /* or no window opens */
}
void snes_refresh_state_set(uint64_t phase, uint64_t upto) { (void)phase; (void)upto; }
void cart_sync_coprocessors(Cart *cart, uint64_t clock) { (void)cart; (void)clock; }
int cx4_irq_pending(const Cx4 *cx4) { (void)cx4; return 0; }
bool sa1_cpu_irq_pending(const Sa1 *sa1) { (void)sa1; return false; }
void RtlApuLock(void) {}
void RtlApuUnlock(void) {}
void rtl_sync_apu_to_cpu_locked(void) {}
bool ppu_checkOverscan(Ppu *ppu) { (void)ppu; return false; }
void ppu_handleVblank(Ppu *ppu) { (void)ppu; }
void ppu_rasterBegin(Ppu *ppu) { (void)ppu; }
void ppu_rasterRenderBegin(Ppu *ppu) { (void)ppu; }
void ppu_rasterRenderEnd(Ppu *ppu) { (void)ppu; }
void ppu_rasterApplyLine(Ppu *ppu, int line) { (void)ppu; (void)line; }
int ppu_rasterTakeHdmaen(uint8_t *value) { (void)value; return 0; }
void ppu_runLine(Ppu *ppu, int line) { (void)ppu; (void)line; }
void ppu_runLineState(Ppu *ppu, int line) { (void)ppu; (void)line; }

/* ---- Runs --------------------------------------------------------------------- */

static void random_program(void) {
    /* Without interrupts in half of the programs, so that spans get to run. */
    const uint32_t interrupts = below(2) ? 24 : 0;
    for (unsigned i = 0; i < OPS; ++i) {
        const uint32_t pick = below(1000);
        Op op = {WORK, 12 + 2 * below(24)};
        if (pick < 100) op = (Op){STORE, below(65536)};
        else if (pick < 108) op = (Op){DMA, 8 * below(500)};
        else if (pick < 116) op = (Op){WAIT, below(6)};
        else if (pick < 116 + interrupts)
            op = (Op){(Kind)(ARM_IRQ + below(5)), below(1u << 24)};
        s_ops[i] = op;
    }
}

static void run_program(int run, bool nmi) {
    s_run = run;
    s_trace = &s_traces[run];
    s_trace->count = 0;
    memset(&s_snes, 0, sizeof(s_snes));
    memset(&g_cpu, 0, sizeof(g_cpu));
    s_snes.ppu = &s_ppu;
    s_snes.cart = &s_cart;
    s_snes.nmiEnabled = nmi;
    s_snes.vPos = 225;
    g_cpu.S = 0x1fff;
    g_cpu.PB = 0x80;
    s_refresh_phase = s_refresh_upto = 0;
    s_polls = 0;
    snes_beam_frame_driver_reset();
    snes_beam_frame_driver_set_state(0x808000, false);
    if (GuestQuietUntil(&g_cpu) != 0) s_failure = "quiet outside a slice";
    for (unsigned frame = 0; frame < FRAMES; ++frame) {
        snes_beam_frame_driver_run_frame();
        observe('F', s_resume ^ g_cpu.X);
        observe('B', (uint32_t)(s_snes.vPos << 16 | s_snes.hPos));
        observe('P', (uint32_t)(g_cpu.S << 16 | g_cpu._flag_I));
    }
}

static int compare(unsigned program, int run) {
    const Trace *a = &s_traces[0], *b = &s_traces[run];
    for (unsigned i = 0; i < a->count || i < b->count; ++i) {
        const Event *x = &a->events[i], *y = &b->events[i];
        if (i < a->count && i < b->count && x->clock == y->clock && x->kind == y->kind &&
            x->value == y->value)
            continue;
        printf("FAIL program %u run %d event %u: %c %X at %llu, expected %c %X at %llu\n",
               program, run, i, (int)y->kind, (unsigned)y->value, (unsigned long long)y->clock,
               (int)x->kind, (unsigned)x->value, (unsigned long long)x->clock);
        return 1;
    }
    return 0;
}

int main(void) {
    int failures = 0;
    for (unsigned program = 0; program < 400 && failures < 5; ++program) {
        s_random = 0x9e3779b9u * (program + 1);
        random_program();
        s_hdma_seed = below(UINT32_MAX);
        const bool nmi = below(2);
        for (int run = 0; run < 4; ++run) {
            run_program(run, nmi);
            if (s_trace->count > LOG) s_failure = "trace overflow";
            if (run) failures += compare(program, run);
            if (s_failure) {
                printf("FAIL program %u run %d: %s\n", program, run, s_failure);
                s_failure = NULL;
                ++failures;
            }
        }
    }
    /* Equal traces prove nothing about cases that never came up. */
    if (s_seen.continued < 10000 || s_seen.native < 10000 || s_seen.skipped < 100000 || s_seen.irq_in_transfer < 20 ||
        s_seen.nmi_in_transfer < 100 || s_seen.slot_passed < 1000 || s_seen.irqs < 1000 ||
        s_seen.nmis < 1000) {
        printf("FAIL coverage\n");
        ++failures;
    }
    printf("continued=%u native=%u irq-in-transfer=%u nmi-in-transfer=%u field-ended=%u slot-passed=%u "
           "irqs=%u nmis=%u skipped=%u\n", s_seen.continued, s_seen.native, s_seen.irq_in_transfer,
           s_seen.nmi_in_transfer, s_seen.field_ended, s_seen.slot_passed, s_seen.irqs, s_seen.nmis,
           s_seen.skipped);
    return failures != 0;
}

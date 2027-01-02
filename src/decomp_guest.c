#include "decomp_guest.h"

#include <stdlib.h>

#include "beam_frame_driver.h"
#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "snes/snes.h"

extern Snes *g_snes;

enum { LINE_CLOCKS = 1364, REFRESH_CLOCKS = 40 };
enum { FAST_ROM = 0x808000 };        /* the first bank that $420D speeds up */

jmp_buf g_guest_yield_env[GUEST_YIELD_DEPTH];
unsigned g_guest_yield_depth;
uint32_t g_guest_yield_pc;
uint16_t g_guest_resume_pc;
int g_guest_op_internal_cycles;
uint64_t g_guest_op_start_master;
uint64_t g_guest_quiet_until;
GuestMemory g_guest_memory;

/* -1: not read yet. */
static int s_stage4 = -1;
bool GuestStage4(void) {
    if (s_stage4 < 0) {
        const char *option = getenv("KDC_STAGE4_NATIVE");
        s_stage4 = !option || option[0] != '0';
    }
    return s_stage4 != 0;
}
void GuestSetStage4(bool on) { s_stage4 = on; }

/* The runtime's memory diagnostics watch its bus, so leave all accesses to it while
 * one is on. Asked once, as the runtime does. */
static bool BusIsWatched(void) {
#if SNESRECOMP_TRACE || defined(SNES_COSIM)
    return true;
#else
    static int watched = -1;
    if (watched < 0)
        watched = getenv("SNESRECOMP_PACELOG") || getenv("SNESRECOMP_WLOG") ||
                  getenv("SNESRECOMP_WLOG_ADDR");
    return watched != 0;
#endif
}

void GuestBeginBody(void) {
    g_guest_quiet_until = 0;
    Cart *cart = g_snes ? g_snes->cart : NULL;
    if (!cart || cart->type != CART_LOROM || !cart->rom || !GuestStage4() || BusIsWatched()) {
        g_guest_memory.rom = NULL;
        return;
    }
    g_guest_memory = (GuestMemory){cart->rom, cart->romSize, &cart->cpuBusAddress,
                                   (uint8_t)cpu_region_speed(FAST_ROM)};
}

/* Call right after the beam has caught up with the CPU and nothing was due. The
 * window ends at the next DRAM refresh at the latest, so none is charged late. */
static void OpenQuietWindow(void) {
    uint64_t phase, charged_upto;
    g_guest_quiet_until = 0;
    if (!g_snes || !GuestStage4()) return;
    snes_refresh_state_get(&phase, &charged_upto);
    if (charged_upto == UINT64_MAX || phase >= LINE_CLOCKS) return;
    const uint64_t refresh = charged_upto + LINE_CLOCKS - phase;
    const uint64_t until = snes_beam_frame_driver_quiet_until();
    g_guest_quiet_until = until < refresh ? until : refresh;
}

/* Before a register access: bring the beam to the start of the instruction, where the
 * skipped boundary would have left it, and let the next boundary look again. */
static void CloseQuietWindow(void) {
    if (!g_guest_quiet_until) return;
    g_guest_quiet_until = 0;
    if (g_snes->beamMasterLast < g_guest_op_start_master)
        snes_sync_master_clock(g_snes, g_guest_op_start_master);
}

/* The beam reaches an HDMA slot on every visible line, with or without an active
 * channel, and the driver's deadline is never later than the next slot. Unwinding
 * there would leave the rest of the routine to the interpreter on 224 lines of a
 * frame, so continue past it unless the driver has something to decide. The SPC
 * catches up here as it does when a body unwinds. */
static SnesBeamSlot ContinuePastSlot(CpuState *cpu, bool init, uint64_t event) {
    const SnesBeamSlot slot = snes_beam_frame_driver_continue_past_slot(init, event);
    if (slot != SNES_BEAM_SLOT_CONTINUE) return slot;
    RtlApuLock();
    g_apu_last_sync_master = cpu->master_cycles;
    rtl_sync_apu_to_cpu_locked();
    RtlApuUnlock();
    return slot;
}

/* Refresh is 40 clocks per scanline. Charging it late would sample a deadline
 * early by that much for every line the body has crossed.
 *
 * The next HDMA slot is read before the beam advances, because the driver
 * derives it from the beam position and would skip a slot already passed.
 * Where the driver does not continue past a slot, a due deadline is reported
 * before servicing the slot, which then belongs to the driver; servicing it here
 * would make the driver rewind the guest clock. HDMA takes bus time, so the
 * deadline is sampled again after each event. */
bool GuestDeadlineDue(CpuState *cpu) {
    if (GuestQuiet(cpu)) return false;
    /* An interrupt handler runs to its RTI; GuestBoundary services it. */
    if (interp_bridge_in_interrupt_body()) return false;
    for (unsigned serviced = 0; ; ++serviced) {
        bool init = false;
        snes_refresh_charge();
        const uint64_t event = g_snes ? snes_beam_frame_driver_next_hdma_event(&init)
                                      : UINT64_MAX;
        if (g_snes) snes_sync_master_clock(g_snes, cpu->master_cycles);
        /* The beam can stop short of the slot at an IRQ latch. */
        const bool reached = cpu->master_cycles >= event &&
                             g_snes->beamMasterLast >= event && serviced < 8;
        const SnesBeamSlot slot = reached ? ContinuePastSlot(cpu, init, event)
                                          : SNES_BEAM_SLOT_REFUSED;
        if (slot == SNES_BEAM_SLOT_CONTINUE) continue;
        /* Also marks the unwind as one for the driver. */
        if (interp_bridge_lle_master_deadline_reached(cpu)) return true;
        if (!reached) {
            OpenQuietWindow();
            return false;
        }
        snes_beam_frame_driver_service_hdma_event(init, event);
    }
}

/* One line's worth at most, so that a single refresh can fall inside the span. */
uint64_t GuestQuietUntil(const CpuState *cpu) {
    if (!g_snes || !GuestStage4()) return 0;
    uint64_t until = snes_beam_frame_driver_quiet_until();
    if (until > cpu->master_cycles + LINE_CLOCKS) until = cpu->master_cycles + LINE_CLOCKS;
    return until > REFRESH_CLOCKS ? until - REFRESH_CLOCKS : 0;
}

static bool IsAudioPort(uint32_t ea, bool byte) {
    /* A word at $213F has its high byte in the first audio port. */
    return (uint16_t)ea >= (byte ? 0x2140 : 0x213f) && (uint16_t)ea < 0x2180;
}

static uint64_t RegisterClockLead(const CpuState *cpu, uint32_t ea, bool byte,
                                  bool write) {
    const uint64_t speed = cpu_region_speed(ea);
    if (IsAudioPort(ea, byte))
        return cpu->master_cycles - g_guest_op_start_master + (byte ? 1 : 2) * speed;
    return write ? 0 : speed;
}

uint16_t GuestRegisterRead(CpuState *cpu, uint32_t ea, bool byte) {
    const uint64_t lead = RegisterClockLead(cpu, ea, byte, false);
    const uint8_t bank = (uint8_t)(ea >> 16);
    CloseQuietWindow();
    cpu->master_cycles -= lead;
    uint16_t value = byte ? cpu_read8_paced(cpu, bank, (uint16_t)ea)
                          : cpu_read16_paced(cpu, bank, (uint16_t)ea);
    cpu->master_cycles += lead;
    return value;
}

/* The interpreter runs the SPC up to the start of an instruction that writes a port. A write also ties the two clocks
 * together the first time after a reset, wherever the SPC then is, so a late SPC would
 * stay late. */
void GuestRegisterWrite(CpuState *cpu, uint32_t ea, bool byte, uint16_t value) {
    const uint64_t lead = RegisterClockLead(cpu, ea, byte, true);
    const uint8_t bank = (uint8_t)(ea >> 16);
    CloseQuietWindow();
    if (IsAudioPort(ea, byte)) {
        const uint64_t now = cpu->master_cycles;
        cpu->master_cycles = g_guest_op_start_master;
        RtlApuLock();
        rtl_sync_apu_to_cpu_locked();
        RtlApuUnlock();
        cpu->master_cycles = now;
    }
    cpu->master_cycles -= lead;
    if (byte) cpu_write8_paced(cpu, bank, (uint16_t)ea, (uint8_t)value);
    else cpu_write16_paced(cpu, bank, (uint16_t)ea, value);
    cpu->master_cycles += lead;
    if (g_guest_memory.rom)          /* $420D sets it */
        g_guest_memory.fast_rom_clocks = (uint8_t)cpu_region_speed(FAST_ROM);
}

RecompReturn GuestRunOriginal(CpuState *cpu, uint16_t pc, uint8_t frame_size) {
    uint32_t target = ((uint32_t)cpu->PB << 16) | pc;
    interp_bridge_run_original_next(target);
    const RecompReturn result = interp_tier_run_call_frame(cpu, target, target, frame_size, NULL);
    GuestBeginBody();                /* for the caller, if it is C */
    return result;
}

RecompReturn GuestEnter(CpuState *cpu, uint16_t pc, uint8_t frame_size,
                        bool supported, GuestBody body) {
    if (!supported || g_guest_yield_depth >= GUEST_YIELD_DEPTH)
        return GuestRunOriginal(cpu, pc, frame_size);
    GuestBeginBody();
    cpu_mirrors_to_p(cpu);
    const unsigned slot = g_guest_yield_depth++;
    if (setjmp(g_guest_yield_env[slot]) != 0) {
        g_guest_yield_depth = slot;
        return interp_bridge_lle_yield_unwind(cpu, g_guest_yield_pc);
    }
    RecompReturn result = body(cpu);
    g_guest_yield_depth = slot;
    return result;
}

RecompReturn GuestDecline(CpuState *cpu, uint16_t pc) {
    return interp_bridge_lle_yield_unwind(cpu, ((uint32_t)cpu->PB << 16) | pc);
}

RecompReturn GuestContinue(CpuState *cpu, uint16_t pc, GuestBody body) {
    if (g_guest_yield_depth >= GUEST_YIELD_DEPTH) return GuestDecline(cpu, pc);
    return GuestEnter(cpu, pc, 0, true, body);
}

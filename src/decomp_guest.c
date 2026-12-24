#include "decomp_guest.h"

#include "beam_frame_driver.h"
#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "snes/snes.h"

extern Snes *g_snes;

jmp_buf g_guest_yield_env[GUEST_YIELD_DEPTH];
unsigned g_guest_yield_depth;
uint32_t g_guest_yield_pc;
uint16_t g_guest_resume_pc;
int g_guest_op_internal_cycles;
uint64_t g_guest_op_start_master;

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
        if (!reached) return false;
        snes_beam_frame_driver_service_hdma_event(init, event);
    }
}

/* One line's worth at most, so that a single refresh can fall inside the span. */
uint64_t GuestQuietUntil(const CpuState *cpu) {
    enum { LINE = 1364, REFRESH = 40 };
    if (!g_snes) return 0;
    uint64_t until = snes_beam_frame_driver_quiet_until();
    if (until > cpu->master_cycles + LINE) until = cpu->master_cycles + LINE;
    return until > REFRESH ? until - REFRESH : 0;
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
}

RecompReturn GuestRunOriginal(CpuState *cpu, uint16_t pc, uint8_t frame_size) {
    uint32_t target = ((uint32_t)cpu->PB << 16) | pc;
    interp_bridge_run_original_next(target);
    return interp_tier_run_call_frame(cpu, target, target, frame_size, NULL);
}

RecompReturn GuestEnter(CpuState *cpu, uint16_t pc, uint8_t frame_size,
                        bool supported, GuestBody body) {
    if (!supported || g_guest_yield_depth >= GUEST_YIELD_DEPTH)
        return GuestRunOriginal(cpu, pc, frame_size);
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

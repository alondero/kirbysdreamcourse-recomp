#ifndef KDC_OFFSCREEN_GUEST_H
#define KDC_OFFSCREEN_GUEST_H

/* The bottom of decomp_65816.h for units compiled with KDC_OFFSCREEN: the same
 * instructions on the memory of a KdcOffscreen, without clocks, interrupts or deadlines.
 *
 * Nothing yields in the middle of a routine here. A unit leaves its C only where the
 * original waits or jumps away; the runner in offscreen.c goes on from that PC. */

#include "offscreen.h"

typedef RecompReturn (*GuestBody)(CpuState *);

extern const uint8_t *kdc_offscreen_rom;
extern uint32_t kdc_offscreen_rom_mask;
extern uint32_t kdc_offscreen_resume;     /* where to go on after leaving C */
extern uint8_t kdc_offscreen_frame;       /* bytes the last finished routine's return popped */
#define g_guest_resume_pc kdc_offscreen_resume_pc
extern uint16_t g_guest_resume_pc;        /* where in its routine a resumable body starts */

uint8_t KdcOffscreenRegisterRead(CpuState *cpu, uint16_t address);
void KdcOffscreenRegisterWrite(CpuState *cpu, uint16_t address, uint8_t value);
/* Call a routine whose return frame is on the stack; leave C if it is not recovered here. */
RecompReturn KdcOffscreenCallBody(CpuState *cpu, uint32_t pc);

/* Names for this copy of the units; see tools/build_offscreen_names.py. */
#include "offscreen_names.h"

/* What the wide and rotated views watch in the running game. */
#include "course_sprites.h"
#define KdcObserveSprites(cpu, pc) ((void)(cpu))
#define KdcObserveProjection(cpu, pc) ((void)(cpu))

static inline uint8_t *OffscreenRam(const CpuState *cpu, uint32_t ea) {
    if ((ea & 0xfe0000u) == 0x7e0000u) return &cpu->ram[ea & 0x1ffff];
    if (!(ea & 0x40e000u)) return &cpu->ram[ea & 0x1fff];
    return NULL;
}
static inline const uint8_t *OffscreenRom(uint32_t ea) {
    const uint32_t bank = ea >> 16 & 0x7f;
    if (!(ea & 0x8000) && (bank < 0x40 || bank >= 0x70)) return NULL;
    return &kdc_offscreen_rom[((bank << 15) | (ea & 0x7fff)) & kdc_offscreen_rom_mask];
}
static inline bool OffscreenIsRegister(uint32_t ea) {
    return !(ea & 0x400000u) && (uint16_t)ea >= 0x2000 && (uint16_t)ea < 0x6000;
}
/* Save memory reads as zero: a shot does not look at it, and must not change it. */
static inline uint8_t BusRead(CpuState *cpu, uint32_t ea) {
    const uint8_t *at = OffscreenRam(cpu, ea);
    if (!at) at = OffscreenRom(ea);
    if (at) return *at;
    return OffscreenIsRegister(ea) ? KdcOffscreenRegisterRead(cpu, (uint16_t)ea) : 0;
}
static inline void BusWrite(CpuState *cpu, uint32_t ea, uint8_t value) {
    uint8_t *at = OffscreenRam(cpu, ea);
    if (at) *at = value;
    else if (OffscreenIsRegister(ea)) KdcOffscreenRegisterWrite(cpu, (uint16_t)ea, value);
}

static inline uint32_t NextByte(uint32_t ea, bool bank0) {
    return bank0 ? (uint16_t)(ea + 1) : (ea + 1) & 0xffffffu;
}
/* Both bytes of a word lie together except at the end of a mapped block. */
static inline uint16_t BusLoad(CpuState *cpu, uint32_t ea, bool bank0, bool byte) {
    if (!byte && (ea & 0x1fff) != 0x1fff) {
        const uint8_t *at = OffscreenRam(cpu, ea);
        if (!at) at = OffscreenRom(ea);
        if (at) return (uint16_t)(at[0] | at[1] << 8);
    }
    uint16_t value = BusRead(cpu, ea);
    if (!byte) value |= (uint16_t)(BusRead(cpu, NextByte(ea, bank0)) << 8);
    return value;
}
static inline void BusStore(CpuState *cpu, uint32_t ea, bool bank0, bool byte, uint16_t value) {
    BusWrite(cpu, ea, (uint8_t)value);
    if (!byte) BusWrite(cpu, NextByte(ea, bank0), (uint8_t)(value >> 8));
}

#define GUEST_COMPOSE_P(cpu) cpu_mirrors_to_p(cpu)

static inline void GuestBoundary(CpuState *cpu, uint16_t pc) { (void)cpu; (void)pc; }
static inline bool GuestDeadlineDue(CpuState *cpu) { (void)cpu; return false; }
static inline void GuestBeginBody(void) {}
static inline void OpBegin(CpuState *cpu, uint16_t pc, uint8_t op, bool taken) {
    (void)cpu; (void)pc; (void)op; (void)taken;
}
static inline void OpEnd(CpuState *cpu) { (void)cpu; }

/* Leave C: every caller returns, and the runner goes on at pc. */
static inline RecompReturn GuestResumeOriginal(CpuState *cpu, uint16_t pc) {
    kdc_offscreen_resume = (uint32_t)cpu->PB << 16 | pc;
    return (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE;
}
static inline RecompReturn GuestDecline(CpuState *cpu, uint16_t pc) {
    return GuestResumeOriginal(cpu, pc);
}
static inline RecompReturn GuestEnter(CpuState *cpu, uint16_t pc, uint8_t frame_size,
                                      bool supported, GuestBody body) {
    if (!supported) return GuestResumeOriginal(cpu, pc);
    RecompReturn result = body(cpu);
    if (result == RECOMP_RETURN_NORMAL && frame_size) kdc_offscreen_frame = frame_size;
    return result;
}
static inline RecompReturn GuestContinue(CpuState *cpu, uint16_t pc, GuestBody body) {
    return GuestEnter(cpu, pc, 0, true, body);
}

#endif

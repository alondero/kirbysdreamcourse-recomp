/* The screen that a failed SRAM check shows at reset, $84:8000-$84:804E.
 *
 * The reset code writes two values to $70:1FF0 and $70:3FF0. On the real cartridge both are
 * the same byte of the 8 KB SRAM. If they differ, there is more memory than the cartridge
 * has, as in a copier, and the reset code jumps here instead of starting the game. The
 * console-region check has a screen of its own at $86:8000 and shares the end of this one.
 *
 * docs/boot-warning.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    FADE_REQUEST = 0x7f, PALETTES_CHANGED = 0xa0, PALETTE_COLORS = 0x0400,
    COPY_WARNING_COLORS = 0x98f850,

    /* Values. */
    ONLY_BACKGROUND_3 = 4, NMI_ON = 0x80, COPY_WARNING_BANK = 0x93, FADE_IN_FAST = 0x101,
    COPY_WARNING_UPLOAD = 0x804f, COPY_WARNING_PICTURE = 0xcb31,
};

static RecompReturn BootWarningShow(CpuState *cpu);

/* $84:8000: Load the picture and the five colors of the warning into background 3 and show
 * it. Entered by a jump from the reset code; does not return. */
static RecompReturn CopyWarningScreen(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0x8000, 1);
    StaLong(cpu, 0x8003, BGMODE);
    /* Background 3 has its tiles at VRAM $5000 and its map at $5800. */
    LdxImm(cpu, 0x8007, 0x5000);
    LdyImm(cpu, 0x800a, 0x5800);
    GUEST_CALL(JslBody(cpu, 0x800d, 0x80, Layer3Setup));
    /* Unpack the picture and send its tiles and its map to VRAM. */
    LdaImm(cpu, 0x8011, COPY_WARNING_BANK);
    LdxImm(cpu, 0x8014, COPY_WARNING_PICTURE);
    JSL_AWAY(0x8017, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0x801b, COPY_WARNING_UPLOAD));
    /* Five colors, copied from the last one down. The words pushed here are never pulled;
     * nothing returns. */
    LdxImm(cpu, 0x8022, 8);
    do {
        Pha(cpu, 0x8025);
        LdaLongX(cpu, 0x8026, COPY_WARNING_COLORS);
        StaAbsX(cpu, 0x802a, PALETTE_COLORS);
        Dex(cpu, 0x802d);
        Dex(cpu, 0x802e);
    } while (Bpl(cpu, 0x802f));
    return BootWarningShow(cpu);
    }
}

/* $84:8031: The end of both warning screens, shared with the one for the wrong region at
 * $86:8000: show background 3 only, turn the NMI on, fade in and stop. */
static RecompReturn BootWarningShow(CpuState *cpu) {
    LdaImm(cpu, 0x8031, 1);
    TsbAbs(cpu, 0x8034, PALETTES_CHANGED);
    Sep(cpu, 0x8037, 0x20);
    LdaImm(cpu, 0x8039, ONLY_BACKGROUND_3);
    StaLong(cpu, 0x803b, TM);
    LdaImm(cpu, 0x803f, NMI_ON);
    StaLong(cpu, 0x8041, NMITIMEN);
    Rep(cpu, 0x8045, 0x20);
    SetAbs(cpu, 0x8047, FADE_REQUEST, FADE_IN_FAST);
    /* Only a reset leads out of here. */
    return Halt(cpu, 0x804d);
}

const KdcRoutine kdc_copy_warning_routines[] = {
    { 0x848000, 0, 0, CopyWarningScreen, RESUMES(0x801b) },
    { 0x848031, 0, 0, BootWarningShow, NULL },
};
const unsigned kdc_copy_warning_routine_count =
    sizeof(kdc_copy_warning_routines) / sizeof(kdc_copy_warning_routines[0]);

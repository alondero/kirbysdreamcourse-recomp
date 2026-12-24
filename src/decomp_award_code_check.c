/* A second check of the program, run at the award ceremony, $87:8000.
 *
 * At the start $81:8000 adds up the code that looks for copiers and other regions, and
 * leaves the difference from the right sum in ROM_CHECK. This routine adds up $81:8000
 * itself, so it also notices a copy in which that first test was changed. Such a copy plays
 * until the first award, and then loses all saved games.
 *
 * docs/save-check.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    ROM_CHECK = 0x3798, SAVE_MEMORY = 0x700000, CHECKED_CODE = 0x818000,
    CHECKED_CODE_SUM = 0x878039,

    /* Values. */
    LAST_CHECKED_BYTE = 0x19, LAST_SAVE_WORD = 0x1ffe,
};


/* $87:8000: Called when the star of the award ceremony bursts. Adds up the routine at
 * $81:8000 as 26 overlapping words and compares the sum with the word at $87:8039. If it
 * differs, or ROM_CHECK is set, it clears all 8 KB of save memory, writes $1234 to $24 and
 * $0200, and halts. */
RecompReturn AwardCodeCheck(CpuState *cpu) {
    LdaAbs(cpu, 0x8000, ROM_CHECK);
    if (!Bne(cpu, 0x8003)) {
        /* 26 words that overlap, one from each byte. */
        LdxImm(cpu, 0x8005, LAST_CHECKED_BYTE);
        LdaImm(cpu, 0x8008, 0);
        do {
            AddLongX(cpu, 0x800b, CHECKED_CODE);
            Dex(cpu, 0x8010);
        } while (Bpl(cpu, 0x8011));
        CmpLong(cpu, 0x8013, CHECKED_CODE_SUM);
        if (Beq(cpu, 0x8017)) return Rtl(cpu, 0x8038);
    }
    /* Failed: every saved game goes. */
    LdxImm(cpu, 0x8019, LAST_SAVE_WORD);
    LdaImm(cpu, 0x801c, 0);
    do {
        StaLongX(cpu, 0x801f, SAVE_MEMORY);
        Dex(cpu, 0x8023);
        Dex(cpu, 0x8024);
    } while (Bpl(cpu, 0x8025));
    /* The meaning of the two values is not known; probably they stop the frame interrupt's
     * work. */
    SetAbs(cpu, 0x8027, 0x24, 0x1234);
    StaAbs(cpu, 0x802d, 0x0200);
    StzAbs(cpu, 0x8030, 0x9e);
    StzAbs(cpu, 0x8033, 0x4b);
    return Halt(cpu, 0x8036);
    return Rtl(cpu, 0x8038);
}

const KdcRoutine kdc_award_code_check_routines[] = {
    { 0x878000, 3, 0, AwardCodeCheck, NULL },
};
const unsigned kdc_award_code_check_routine_count =
    sizeof(kdc_award_code_check_routines) / sizeof(kdc_award_code_check_routines[0]);

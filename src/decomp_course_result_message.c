/* The message about something new in the menus after a one-player course, $83:F985-$83:FAB6.
 *
 * A new medal can open new entries in the menus. After the award ceremony the game counts
 * the unlock words before and after RebuildUnlocks takes the new medal into account. If
 * there are more, it shows one of six texts: three for the steps of the normal courses and
 * three for those of the extra courses.
 *
 * docs/menus.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PAD_PRESSED = 0x6b, FADE_REQUEST = 0x7f, PALETTES_CHANGED = 0xa0,
    TWO_PLAYER_EXTRA_UNLOCKED = 0xeaa9, ONE_PLAYER_EXTRA_UNLOCKED = 0xeaab,
    MAP_SELECT_UNLOCKED = 0xeaad, SOUND_TEST_UNLOCKED = 0xeaaf, DANCE_SELECT_UNLOCKED = 0xeab1,
    MAP_SELECT_EXTRA_UNLOCKED = 0xeab3, NEW_MEDAL = 0xec4b, UNLOCK_TEXTS = 0x83fada,

    /* Values. */
    MEDAL_IS_NEW = 1, FIRST_EXTRA_TEXT = 3, MESSAGE_LAYOUT = 0xf, TASK_UNLOCK_COLORS = 0x7a,
    MUSIC_UNLOCK = 0x83, FADE_IN = 0x101, BUTTONS_CONFIRM = 0x1080,
};


/* $83:F985: After a one-player course: if the course gave a new medal, compare the number of
 * unlocks before and after it, and show the text for the new number if it went up. */
static RecompReturn UnlockMessageCheck(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Without a new medal nothing can have changed. */
    LdaAbs(cpu, 0xf985, NEW_MEDAL);
    AndImm(cpu, 0xf988, MEDAL_IS_NEW);
    if (!Bne(cpu, 0xf98b)) {
        JmpAbs(cpu, 0xf98d);
    } else {
        /* Extra courses: count the three unlocks that they give. */
        LdaAbs(cpu, 0xf990, 0xeab9);
        if (!Beq(cpu, 0xf993)) {
            LdaImm(cpu, 0xf995, 0);
            AddAbs(cpu, 0xf998, SOUND_TEST_UNLOCKED);
            AdcAbs(cpu, 0xf99c, DANCE_SELECT_UNLOCKED);
            AdcAbs(cpu, 0xf99f, MAP_SELECT_EXTRA_UNLOCKED);
            StaDp(cpu, 0xf9a2, 0xb8);
            /* Work out the unlocks again, with the new medal, and count once more. */
            GUEST_CALL(JslBody(cpu, 0xf9a4, 0x81, UnlocksOfFileInUse));
            LdaImm(cpu, 0xf9a8, 0);
            AddAbs(cpu, 0xf9ab, SOUND_TEST_UNLOCKED);
            AdcAbs(cpu, 0xf9af, DANCE_SELECT_UNLOCKED);
            AdcAbs(cpu, 0xf9b2, MAP_SELECT_EXTRA_UNLOCKED);
            CmpDp(cpu, 0xf9b5, 0xb8);
            if (Beq(cpu, 0xf9b7)) return Rtl(cpu, 0xf9e9);
            /* Texts 3-5: the first, second or third unlock. */
            AddImm(cpu, 0xf9b9, FIRST_EXTRA_TEXT);
            DecA(cpu, 0xf9bd);
            Bra(cpu, 0xf9be);
        } else {
            /* Normal courses: the other three unlocks, and texts 0-2. */
            LdaImm(cpu, 0xf9c0, 0);
            AddAbs(cpu, 0xf9c3, TWO_PLAYER_EXTRA_UNLOCKED);
            AdcAbs(cpu, 0xf9c7, ONE_PLAYER_EXTRA_UNLOCKED);
            AdcAbs(cpu, 0xf9ca, MAP_SELECT_UNLOCKED);
            StaDp(cpu, 0xf9cd, 0xb8);
            GUEST_CALL(JslBody(cpu, 0xf9cf, 0x81, UnlocksOfFileInUse));
            LdaImm(cpu, 0xf9d3, 0);
            AddAbs(cpu, 0xf9d6, TWO_PLAYER_EXTRA_UNLOCKED);
            AdcAbs(cpu, 0xf9da, ONE_PLAYER_EXTRA_UNLOCKED);
            AdcAbs(cpu, 0xf9dd, MAP_SELECT_UNLOCKED);
            CmpDp(cpu, 0xf9e0, 0xb8);
            if (Beq(cpu, 0xf9e2)) return Rtl(cpu, 0xf9e9);
            DecA(cpu, 0xf9e4);
        }
        JSL_AWAY(0xf9e5, 0x83f9ea);   /* UnlockMessageShow */
    }
    return Rtl(cpu, 0xf9e9);
    }
}

/* $83:F9EA: A = message (0-5). Show the text of UNLOCK_TEXTS on a screen of its own, with
 * music, until START or A; then fade out. */
static RecompReturn UnlockMessageShow(CpuState *cpu) {
    GUEST_RESUMABLE {
    StaDp(cpu, 0xf9ea, 0xb0);
    /* A new screen with the graphics of the title and of the message. */
    GUEST_CALL(JslGuest(cpu, 0xf9ec, 0x80b5d6));   /* KdcHleSoundSilence */
    GUEST_CALL(JslBody(cpu, 0xf9f0, 0x80, SceneReset));
    LdaImm(cpu, 0xf9f4, MESSAGE_LAYOUT);
    GUEST_CALL(JslBody(cpu, 0xf9f7, 0x80, DisplayLayoutLoad));
    LdaImm(cpu, 0xf9fb, 0x92);
    LdxImm(cpu, 0xf9fe, 0xc1f2);
    JSL_AWAY(0xfa01, 0x80ca9c);   /* GraphicsDecode */
    LdaImm(cpu, 0xfa05, 0x94);
    LdxImm(cpu, 0xfa08, 0xb329);
    LdyImm(cpu, 0xfa0b, 0xc00);
    JSL_AWAY(0xfa0e, 0x80ca9f);   /* GraphicsDecodeTo */
    GUEST_CALL(QueueUpload(cpu, 0xfa12, 0xfab7));
    LdaImm(cpu, 0xfa19, 0x94);
    LdxImm(cpu, 0xfa1c, 0xee5f);
    JSL_AWAY(0xfa1f, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xfa23, 0xfac8));
    /* The tilemap, and the text on it from column 3, row 3. */
    LdaImm(cpu, 0xfa2a, 0x94);
    LdxImm(cpu, 0xfa2d, 0xf3a8);
    LdyImm(cpu, 0xfa30, 0x39da);
    JSL_AWAY(0xfa33, 0x809f18);   /* KdcHleCourseStreamDecode */
    SetDp(cpu, 0xfa37, 0x40, 3);
    SetDp(cpu, 0xfa3c, 0x42, 3);
    LdaDp(cpu, 0xfa41, 0xb0);
    LdaWordTable(cpu, 0xfa43, UNLOCK_TEXTS);
    LdyImm(cpu, 0xfa49, 0x83);
    GUEST_CALL(JslBody(cpu, 0xfa4c, 0x83, MenuTextDraw));
    GUEST_CALL(QueueUpload(cpu, 0xfa50, 0xfad1));
    /* Colors, and the message in front of a tinted background. */
    LdaImm(cpu, 0xfa57, 0x38);
    LdxImm(cpu, 0xfa5a, 0xf808);
    LdyImm(cpu, 0xfa5d, 0x400);
    Phb(cpu, 0xfa60);
    Mvn(cpu, 0xfa61, 0x98, 0x00);
    Plb(cpu, 0xfa64);
    SetAbs(cpu, 0xfa65, PALETTES_CHANGED, 1);
    Sep(cpu, 0xfa6b, 0x20);
    LdaImm(cpu, 0xfa6d, 5);
    StaLong(cpu, 0xfa6f, TM);
    LdaImm(cpu, 0xfa73, 0x20);
    StaLong(cpu, 0xfa75, CGWSEL);
    LdaImm(cpu, 0xfa79, 1);
    StaLong(cpu, 0xfa7b, CGADSUB);
    Rep(cpu, 0xfa7f, 0x20);
    /* An HDMA table, and the task for the moving colors. */
    LdaImm(cpu, 0xfa81, 2);
    LdxImm(cpu, 0xfa84, 0xfae6);
    GUEST_CALL(JslGuest(cpu, 0xfa87, 0x808799));   /* KdcHleHdmaChannelStageLong */
    GUEST_CALL(CreateTask(cpu, 0xfa8b, TASK_UNLOCK_COLORS));
    /* Fade in and wait for START or A. */
    SetAbs(cpu, 0xfa92, FADE_REQUEST, FADE_IN);
    GUEST_CALL(PlayMusic(cpu, 0xfa98, MUSIC_UNLOCK));
    JSL_AWAY(0xfa9f, 0x808fc8);   /* ScreenFadeInWait */
    do {
        JSL_AWAY(0xfaa3, 0x808f5b);
        LdaAbs(cpu, 0xfaa7, PAD_PRESSED);
        AndImm(cpu, 0xfaaa, BUTTONS_CONFIRM);
    } while (Beq(cpu, 0xfaad));
    JSL_AWAY(0xfaaf, 0x808fd8);   /* ScreenFadeOut */
    StzAbs(cpu, 0xfab3, 0x16);
    return Rtl(cpu, 0xfab6);
    }
}

const KdcRoutine kdc_course_result_message_routines[] = {
    { 0x83f985, 3, 0, UnlockMessageCheck, RESUMES(0xf9e9) },
    { 0x83f9ea, 3, 0, UnlockMessageShow, RESUMES(0xfa05, 0xfa12, 0xfa23, 0xfa37, 0xfaa3, 0xfaa7,
        0xfab3) },
};
const unsigned kdc_course_result_message_routine_count =
    sizeof(kdc_course_result_message_routines) / sizeof(kdc_course_result_message_routines[0]);

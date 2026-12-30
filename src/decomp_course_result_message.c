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
    HDMA_ENABLED = 0x16, FADE_REQUEST = 0x7f, PALETTES_CHANGED = 0xa0,
    MESSAGE_TILES_UPLOAD = 0xfab7, BACKGROUND_UPLOAD = 0xfac8, TEXT_TILEMAP_UPLOAD = 0xfad1,
    BACKGROUND_SHADE = 0xfae6,              /* HDMA: COLDATA for each line */
    UNLOCK_TEXTS = 0x83fada,

    /* Compressed graphics and colors: the font, tiles, two tilemaps, all palettes. */
    FONT_TILES = 0xc1f2,                    /* bank $92 */
    MESSAGE_TILES = 0xb329, BACKGROUND_TILEMAP = 0xee5f, FRAME_TILEMAP = 0xf3a8, /* bank $94 */
    MESSAGE_PALETTES = 0xf808,              /* bank $98 */

    /* Direct page. */
    TEXT_COLUMN = 0x40, TEXT_ROW = 0x42,

    /* Values. */
    MEDAL_IS_NEW = 1, FIRST_EXTRA_TEXT = 3, MESSAGE_LAYOUT = 0xf, TASK_UNLOCK_COLORS = 0x7a,
    MUSIC_UNLOCK = 0x83, FADE_IN = 0x101, BUTTONS_CONFIRM = 0x1080,
};


/* $83:F985: After a one-player course: if the course gave a new medal, compare the number of
 * unlocks before and after it, and show the text for the new number if it went up. */
static RecompReturn UnlockMessageCheck(CpuState *cpu) {
    enum { UNLOCKS_BEFORE = 0xb8 };
    GUEST_RESUMABLE {
    /* Without a new medal nothing can have changed. */
    LdaAbs(cpu, 0xf985, COURSE_NEWS);
    AndImm(cpu, 0xf988, MEDAL_IS_NEW);
    if (!Bne(cpu, 0xf98b)) {
        JmpAbs(cpu, 0xf98d);
    } else {
        /* Extra courses: count the three unlocks that they give. */
        LdaAbs(cpu, 0xf990, EXTRA_COURSES);
        if (!Beq(cpu, 0xf993)) {
            LdaImm(cpu, 0xf995, 0);
            AddAbs(cpu, 0xf998, SOUND_TEST_UNLOCKED);
            AdcAbs(cpu, 0xf99c, DANCE_SELECT_UNLOCKED);
            AdcAbs(cpu, 0xf99f, MAP_SELECT_EXTRA_UNLOCKED);
            StaDp(cpu, 0xf9a2, UNLOCKS_BEFORE);
            /* Work out the unlocks again, with the new medal, and count once more. */
            GUEST_CALL(JslBody(cpu, 0xf9a4, UnlocksOfFileInUse));
            LdaImm(cpu, 0xf9a8, 0);
            AddAbs(cpu, 0xf9ab, SOUND_TEST_UNLOCKED);
            AdcAbs(cpu, 0xf9af, DANCE_SELECT_UNLOCKED);
            AdcAbs(cpu, 0xf9b2, MAP_SELECT_EXTRA_UNLOCKED);
            CmpDp(cpu, 0xf9b5, UNLOCKS_BEFORE);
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
            StaDp(cpu, 0xf9cd, UNLOCKS_BEFORE);
            GUEST_CALL(JslBody(cpu, 0xf9cf, UnlocksOfFileInUse));
            LdaImm(cpu, 0xf9d3, 0);
            AddAbs(cpu, 0xf9d6, TWO_PLAYER_EXTRA_UNLOCKED);
            AdcAbs(cpu, 0xf9da, ONE_PLAYER_EXTRA_UNLOCKED);
            AdcAbs(cpu, 0xf9dd, MAP_SELECT_UNLOCKED);
            CmpDp(cpu, 0xf9e0, UNLOCKS_BEFORE);
            if (Beq(cpu, 0xf9e2)) return Rtl(cpu, 0xf9e9);
            DecA(cpu, 0xf9e4);
        }
        JSL_AWAY(0xf9e5, AT(UnlockMessageShow));
    }
    return Rtl(cpu, 0xf9e9);
    }
}

/* $83:F9EA: A = message (0-5). Show the text of UNLOCK_TEXTS on a screen of its own, with
 * music, until START or A; then fade out. */
static RecompReturn UnlockMessageShow(CpuState *cpu) {
    enum { MESSAGE = 0xb0 };
    GUEST_RESUMABLE {
    StaDp(cpu, 0xf9ea, MESSAGE);
    /* A new screen with the graphics of the title and of the message. */
    GUEST_CALL(JslGuest(cpu, 0xf9ec, AT(KdcHleSoundSilence)));
    GUEST_CALL(JslBody(cpu, 0xf9f0, SceneReset));
    LdaImm(cpu, 0xf9f4, MESSAGE_LAYOUT);
    GUEST_CALL(JslBody(cpu, 0xf9f7, DisplayLayoutLoad));
    LdaImm(cpu, 0xf9fb, 0x92);
    LdxImm(cpu, 0xf9fe, FONT_TILES);
    JSL_AWAY(0xfa01, AT(GraphicsDecode));
    LdaImm(cpu, 0xfa05, 0x94);
    LdxImm(cpu, 0xfa08, MESSAGE_TILES);
    LdyImm(cpu, 0xfa0b, 0xc00);
    JSL_AWAY(0xfa0e, AT(GraphicsDecodeTo));
    GUEST_CALL(QueueUpload(cpu, 0xfa12, MESSAGE_TILES_UPLOAD));
    LdaImm(cpu, 0xfa19, 0x94);
    LdxImm(cpu, 0xfa1c, BACKGROUND_TILEMAP);
    JSL_AWAY(0xfa1f, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xfa23, BACKGROUND_UPLOAD));
    /* The tilemap, and the text on it from column 3, row 3. */
    LdaImm(cpu, 0xfa2a, 0x94);
    LdxImm(cpu, 0xfa2d, FRAME_TILEMAP);
    LdyImm(cpu, 0xfa30, TEXT_TILEMAP);
    JSL_AWAY(0xfa33, AT(KdcHleCourseStreamDecode));
    SetDp(cpu, 0xfa37, TEXT_COLUMN, 3);
    SetDp(cpu, 0xfa3c, TEXT_ROW, 3);
    LdaDp(cpu, 0xfa41, MESSAGE);
    LdaWordTable(cpu, 0xfa43, UNLOCK_TEXTS);
    LdyImm(cpu, 0xfa49, 0x83);
    GUEST_CALL(JslBody(cpu, 0xfa4c, MenuTextDraw));
    GUEST_CALL(QueueUpload(cpu, 0xfa50, TEXT_TILEMAP_UPLOAD));
    /* Colors, and the message in front of a tinted background. */
    LdaImm(cpu, 0xfa57, 0x38);
    LdxImm(cpu, 0xfa5a, MESSAGE_PALETTES);
    LdyImm(cpu, 0xfa5d, PALETTE);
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
    LdxImm(cpu, 0xfa84, BACKGROUND_SHADE);
    GUEST_CALL(JslGuest(cpu, 0xfa87, AT(KdcHleHdmaChannelStageLong)));
    GUEST_CALL(CreateTask(cpu, 0xfa8b, TASK_UNLOCK_COLORS));
    /* Fade in and wait for START or A. */
    SetAbs(cpu, 0xfa92, FADE_REQUEST, FADE_IN);
    GUEST_CALL(PlayMusic(cpu, 0xfa98, MUSIC_UNLOCK));
    JSL_AWAY(0xfa9f, AT(ScreenFadeInWait));
    do {
        JSL_AWAY(0xfaa3, AT(KdcFlowFrameStep));
        LdaAbs(cpu, 0xfaa7, PAD_PRESSED);
        AndImm(cpu, 0xfaaa, BUTTONS_CONFIRM);
    } while (Beq(cpu, 0xfaad));
    JSL_AWAY(0xfaaf, AT(ScreenFadeOut));
    StzAbs(cpu, 0xfab3, HDMA_ENABLED);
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

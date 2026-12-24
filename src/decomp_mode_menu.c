/* The screen after a reset, the title screen and the menus over it, $83:B4BC-$83:BC87.
 *
 * A menu is a byte string in the ROM: 0 sets the text position, 1 draws a text, 2 draws a
 * text that can be chosen (with the result that the choice gives and, for hidden entries,
 * the address of the word that has to be nonzero), and $FF ends the menu. MenuBuild draws it
 * into a tilemap buffer and fills the tables of the entries; RunMenu moves the cursor and
 * returns the result of the entry. The root menu then goes to the one-player, two-player,
 * lesson, map select, sound test and dance select menus; each either returns to the root
 * menu or leaves the title screen with TWO_PLAYER, LESSON, EXTRA_COURSES and COURSE set for
 * the start of the game (docs/root-mode-menu.md).
 *
 * docs/menus.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PAD_HELD = 0x67, PAD_PRESSED = 0x6b, FADE_REQUEST = 0x7f, DEMO_MODE = 0xc2,
    MATCH_LEAD_WORD = 0xd7fc, SCREEN_TIMER = 0xea82, TITLE_MENU_OPEN = 0xea84,
    MENU_CURSOR_TASK = 0xea8c, ENTRY_Y = 0xea97, ENTRY_RESULT = 0xeaa0,
    TWO_PLAYER_EXTRA_UNLOCKED = 0xeaa9, ONE_PLAYER_EXTRA_UNLOCKED = 0xeaab,
    MAP_SELECT_UNLOCKED = 0xeaad, SOUND_TEST_UNLOCKED = 0xeaaf, DANCE_SELECT_UNLOCKED = 0xeab1,
    MAP_SELECT_EXTRA_UNLOCKED = 0xeab3, EXTRA_COURSES = 0xeab9, DANCE_CHOSEN = 0xecb9,
    SOUND_TEST_LIMITS = 0x83baaf,

    /* Values. */
    TASK_STARTUP_PALETTE = 2, TASK_TITLE_SPARKLE = 3, TASK_MENU_CURSOR = 4, DRAW_ENTRY = 4,
    TASK_TITLE_PALETTE = 5, SOUND_BACK = 0xb, BUTTONS_FASTER = 0x30, SOUND_CHOOSE = 0x34,
    SOUND_START = 0x35, SOUND_CURSOR = 0x53, MUSIC_NONE = 0x7e, MARK_ABOVE = 0x7e,
    FIRST_SONG = 0x7e, SECOND_MARK_ABOVE = 0x7f, MUSIC_TITLE = 0x82, TEXT_NEW_LINE = 0xfe,
    MENU_END = 0xff, FADE_IN = 0x101, BUTTON_LEFT = 0x200, BUTTONS_LEFT_RIGHT = 0x300,
    TITLE_FRAMES = 0x4b0, BUTTONS_CONFIRM = 0x1080, BUTTONS_NEXT = 0x2400, BUTTONS_ENTRY = 0x2c00,
    BUTTONS_SOUND_TEST = 0x2f00, BUTTON_BACK = 0x8000, BUTTONS_ANY = 0xbc80, FADE_OUT = 0xff01,
    CANCELLED = 0xffff,
};

static RecompReturn RebuildMenuWithoutUnlocks(CpuState *cpu);
static RecompReturn MenuTilemapClear(CpuState *cpu);
static RecompReturn MenuBuildStep(CpuState *cpu);
static RecompReturn MenuBuildText(CpuState *cpu);
static RecompReturn MenuCursorPlace(CpuState *cpu);

/* $83:B4BC: Runs once after a reset. If the word at $06 is zero, only load the two sound
 * banks. Else show the picture of layout $10 while they load, let task 2 step its palette,
 * and fade out when the task is done. */
static RecompReturn StartupScreen(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xb4bc, 0x06);
    if (!Bne(cpu, 0xb4bf)) {
        /* No screen: load sound banks 0 and 1 and return. */
        GUEST_CALL(JslGuest(cpu, 0xb4c1, 0x80b5d6));   /* KdcHleSoundSilence */
        GUEST_CALL(JslGuest(cpu, 0xb4c5, 0x80b5f1));   /* KdcHleVolumeFull */
        LdaImm(cpu, 0xb4c9, 0);
        GUEST_CALL(JslGuest(cpu, 0xb4cc, 0x80b651));   /* KdcHleSoundBankLoad */
        LdaImm(cpu, 0xb4d0, 1);
        GUEST_CALL(JslGuest(cpu, 0xb4d3, 0x80b651));   /* KdcHleSoundBankLoad */
        return Rtl(cpu, 0xb4d7);
    }
    /* Load the picture and its palette, then fade in. */
    GUEST_CALL(JslBody(cpu, 0xb4d8, 0x80, SceneReset));
    LdaImm(cpu, 0xb4dc, 0x10);
    GUEST_CALL(JslBody(cpu, 0xb4df, 0x80, DisplayLayoutLoad));
    LdaImm(cpu, 0xb4e3, 0x93);
    LdxImm(cpu, 0xb4e6, 0x9c00);
    JSL_AWAY(0xb4e9, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xb4ed, 0xb53e));
    LdaImm(cpu, 0xb4f4, 0x1e);
    JSL_AWAY(0xb4f7, 0x80d2fe);   /* PaletteLoad */
    LdaImm(cpu, 0xb4fb, 0x102);
    StaLong(cpu, 0xb4fe, TM);
    LdaImm(cpu, 0xb502, 0x2202);
    StaLong(cpu, 0xb505, CGWSEL);
    SetAbs(cpu, 0xb509, FADE_REQUEST, FADE_IN);
    /* The sound banks load while the picture is on the screen. */
    LdaImm(cpu, 0xb50f, 0);
    GUEST_CALL(JslGuest(cpu, 0xb512, 0x80b651));   /* KdcHleSoundBankLoad */
    LdaImm(cpu, 0xb516, 1);
    GUEST_CALL(JslGuest(cpu, 0xb519, 0x80b651));   /* KdcHleSoundBankLoad */
    GUEST_CALL(JslBody(cpu, 0xb51d, 0x80, WarmBootMarkWrite));
    /* The task counts SCREEN_TIMER up when it is done. */
    GUEST_CALL(CreateTask(cpu, 0xb521, TASK_STARTUP_PALETTE));
    StzAbs(cpu, 0xb528, SCREEN_TIMER);
    do {
        JSL_AWAY(0xb52b, 0x808f5b);
        LdaAbs(cpu, 0xb52f, SCREEN_TIMER);
    } while (Beq(cpu, 0xb532));
    SetAbs(cpu, 0xb534, FADE_REQUEST, FADE_OUT);
    JmpLong(cpu, 0xb53a, 0x80);
    return JumpAway(cpu, 0x808fde);
    }
}

/* $83:B557: Build and show the title screen: clear the state of the menus and matches, load
 * the graphics, set up color math and HDMA, start the music and the title's tasks. The loop
 * after it ($83:B647) waits for START or A, or for SCREEN_TIMER, which starts the attract
 * demo. */
static RecompReturn TitleScreen(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xb557, 0x80, SceneReset));
    LdaImm(cpu, 0xb55b, 1);
    GUEST_CALL(JslBody(cpu, 0xb55e, 0x80, DisplayLayoutLoad));
    GUEST_CALL(JslGuest(cpu, 0xb562, 0x80b5d6));   /* KdcHleSoundSilence */
    GUEST_CALL(JslGuest(cpu, 0xb566, 0x80b5f1));   /* KdcHleVolumeFull */
    /* The demo starts after 1200 frames. */
    SetAbs(cpu, 0xb56a, SCREEN_TIMER, TITLE_FRAMES);
    /* Forget what the last game or menu left behind. */
    StzAbs(cpu, 0xb570, DEMO_MODE);
    StzAbs(cpu, 0xb573, 0xece7);
    StzAbs(cpu, 0xb576, TITLE_MENU_OPEN);
    StzAbs(cpu, 0xb579, LESSON);
    StzAbs(cpu, 0xb57c, 0x69a0);
    StzAbs(cpu, 0xb57f, EXTRA_COURSES);
    StzAbs(cpu, 0xb582, MATCH_LEAD);
    StzAbs(cpu, 0xb585, MATCH_LEAD_WORD);
    StzAbs(cpu, 0xb588, DANCE_CHOSEN);
    StzAbs(cpu, 0xb58b, TURN);
    StzAbs(cpu, 0xb58e, PLAYER_WORD);
    /* The graphics of the title, in two parts, and its tilemaps. */
    LdaImm(cpu, 0xb591, 0x92);
    LdxImm(cpu, 0xb594, 0xc1f2);
    JSL_AWAY(0xb597, 0x80ca9c);   /* GraphicsDecode */
    LdaImm(cpu, 0xb59b, 0x8b);
    LdxImm(cpu, 0xb59e, 0x8000);
    LdyImm(cpu, 0xb5a1, 0xc00);
    JSL_AWAY(0xb5a4, 0x80ca9f);   /* GraphicsDecodeTo */
    GUEST_CALL(QueueUpload(cpu, 0xb5a8, 0xb6ba));
    LdaImm(cpu, 0xb5af, 0x92);
    LdxImm(cpu, 0xb5b2, 0x8550);
    JSL_AWAY(0xb5b5, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xb5b9, 0xb6d3));
    /* The palettes: 512 bytes to the copy of the palette memory. */
    LdaImm(cpu, 0xb5c0, 0x200);
    LdxImm(cpu, 0xb5c3, 0xaf29);
    LdyImm(cpu, 0xb5c6, 0x400);
    Phb(cpu, 0xb5c9);
    Mvn(cpu, 0xb5ca, 0x94, 0x00);
    Plb(cpu, 0xb5cd);
    SetAbs(cpu, 0xb5ce, 0xa0, 3);
    GUEST_CALL(JslGuest(cpu, 0xb5d4, 0x818000));   /* KdcHleAimRomCheck */
    /* Backgrounds 1-3 on the main screen, sprites on the subscreen, color math between them. */
    LdaImm(cpu, 0xb5d8, 0x1007);
    StaLong(cpu, 0xb5db, TM);
    LdaImm(cpu, 0xb5df, 0x4302);
    StaLong(cpu, 0xb5e2, CGWSEL);
    LdaImm(cpu, 0xb5e6, 0x1000);
    StaLong(cpu, 0xb5e9, TMW);
    LdaImm(cpu, 0xb5ed, 0xa00);
    StaLong(cpu, 0xb5f0, W34SEL);
    LdaImm(cpu, 0xb5f4, 0);
    StaLong(cpu, 0xb5f7, WBGLOG);
    LdaImm(cpu, 0xb5fb, 0xe0);
    StaLong(cpu, 0xb5fe, COLDATA);
    SetAbs(cpu, 0xb602, 0x083a, 0x83);
    /* HDMA for the windows and channel 5. */
    LdaImm(cpu, 0xb608, 0xbec0);
    GUEST_CALL(JslGuest(cpu, 0xb60b, 0x8090a9));   /* KdcHleHdmaStageWindows */
    GUEST_CALL(JslGuest(cpu, 0xb60f, 0x8083fc));   /* KdcHleHdmaChannelCommitLong */
    LdaImm(cpu, 0xb613, 5);
    LdxImm(cpu, 0xb616, 0xb6f6);
    GUEST_CALL(JslGuest(cpu, 0xb619, 0x808799));   /* KdcHleHdmaChannelStageLong */
    /* Fade in, start the music and create the title's sprites. */
    SetAbs(cpu, 0xb61d, FADE_REQUEST, FADE_IN);
    GUEST_CALL(PlayMusic(cpu, 0xb623, MUSIC_TITLE));
    LdaImm(cpu, 0xb62a, 2);
    do {
        Pha(cpu, 0xb62d);
        GUEST_CALL(CreateTask(cpu, 0xb62e, TASK_TITLE_SPARKLE));
        Pla(cpu, 0xb635);
        StaAbsY(cpu, 0xb636, 0x531c);
        DecA(cpu, 0xb639);
    } while (Bpl(cpu, 0xb63a));
    GUEST_CALL(CreateTask(cpu, 0xb63c, TASK_TITLE_PALETTE));
    JSL_AWAY(0xb643, 0x808fc2);   /* ScreenFadeIn */
    return JumpAway(cpu, 0x83b647);
    }
}

/* $83:B661: Fade out, stop the music and return from TitleScreen. DEMO_MODE is set by then. */
static RecompReturn TitleScreenLeaveForDemo(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xb661, 0x808fd8);   /* ScreenFadeOut */
    GUEST_CALL(PlayMusic(cpu, 0xb665, 0x0));
    JSL_AWAY(0xb66c, 0x808f5b);
    GUEST_CALL(JslGuest(cpu, 0xb670, 0x80b5f1));   /* KdcHleVolumeFull */
    return Rtl(cpu, 0xb674);
    }
}

/* $83:B679: START or A on the title screen. Darken the picture with color math, tell the
 * title's sprites to go away, create the cursor and open the root menu. */
static RecompReturn TitleMenuOpen(CpuState *cpu) {
    /* Subtract a fixed color from the picture behind the menu. */
    Sep(cpu, 0xb679, 0x20);
    LdaImm(cpu, 0xb67b, 0);
    StaLong(cpu, 0xb67d, W12SEL);
    StaLong(cpu, 0xb681, TMW);
    StaLong(cpu, 0xb685, TSW);
    LdaImm(cpu, 0xb689, 0x31);
    StaLong(cpu, 0xb68b, COLDATA);
    LdaImm(cpu, 0xb68f, 0x53);
    StaLong(cpu, 0xb691, COLDATA);
    LdaImm(cpu, 0xb695, 0x8c);
    StaLong(cpu, 0xb697, COLDATA);
    LdaImm(cpu, 0xb69b, 0xb3);
    StaLong(cpu, 0xb69d, CGADSUB);
    LdaImm(cpu, 0xb6a1, 0x17);
    StaLong(cpu, 0xb6a3, TM);
    Rep(cpu, 0xb6a7, 0x20);
    GUEST_CALL(JslGuest(cpu, 0xb6a9, 0x8090c1));   /* KdcHleHdmaDisableChannel4 */
    /* The sprites of the title see this and go away. */
    IncAbs(cpu, 0xb6ad, TITLE_MENU_OPEN);
    GUEST_CALL(PlaySound(cpu, 0xb6b0, SOUND_CURSOR));
    JmpAbs(cpu, 0xb6b7);
    /* HDMA for the window of the menu, then the cursor. */
    SetAbs(cpu, 0xb702, 0x083a, 0x83);
    LdaImm(cpu, 0xb708, 0xbdce);
    GUEST_CALL(JslGuest(cpu, 0xb70b, 0x809091));   /* KdcHleHdmaStageWindow1 */
    LdaImm(cpu, 0xb70f, TASK_MENU_CURSOR);
    GUEST_CALL(JslGuest(cpu, 0xb712, 0x80e526));   /* KdcHleTaskCreateScreen */
    StyAbs(cpu, 0xb716, MENU_CURSOR_TASK);
    StzAbs(cpu, 0xb719, MENU_CURSOR_SAVED);
    GUEST_CALL(JslBody(cpu, 0xb71c, 0x81, RebuildUnlocks));
    return RebuildMenuWithoutUnlocks(cpu);
}

/* $83:B720: Show the root menu with the cursor where it was. The long version appears when
 * map select, the sound test, dance select or the extra courses are unlocked. $83:B74E goes
 * to the chosen menu. */
static RecompReturn RebuildMenuWithoutUnlocks(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xb720, MENU_CURSOR_SAVED);
    StaAbs(cpu, 0xb723, MENU_CURSOR);
    StzAbs(cpu, 0xb726, MENU_CAN_CANCEL);
    LdyImm(cpu, 0xb729, 0x83);
    /* Is anything unlocked that only the long menu shows? */
    LdaAbs(cpu, 0xb72c, MAP_SELECT_UNLOCKED);
    OraAbs(cpu, 0xb72f, SOUND_TEST_UNLOCKED);
    OraAbs(cpu, 0xb732, DANCE_SELECT_UNLOCKED);
    OraAbs(cpu, 0xb735, MAP_SELECT_EXTRA_UNLOCKED);
    if (!Bne(cpu, 0xb738)) {
        LdaImm(cpu, 0xb73a, 0xb78e);
        Bra(cpu, 0xb73d);
    } else {
        LdaImm(cpu, 0xb73f, 0xb7a7);
    }
    JSR_AWAY(0xb742, 0x83bb44);   /* RunMenu */
    Pha(cpu, 0xb745);
    GUEST_CALL(PlaySound(cpu, 0xb746, SOUND_CHOOSE));
    Pla(cpu, 0xb74d);
    return JumpAway(cpu, 0x83b74e);
    }
}

/* $83:B770: Play the sound of a choice, wait 20 frames, fade out and return from TitleScreen
 * to start the game. */
static RecompReturn TitleMenuLeaveForGame(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(PlaySound(cpu, 0xb770, SOUND_START));
    LdaImm(cpu, 0xb777, 0x14);
    do {
        Pha(cpu, 0xb77a);
        JSL_AWAY(0xb77b, 0x808f5b);
        Pla(cpu, 0xb77f);
        DecA(cpu, 0xb780);
    } while (Bne(cpu, 0xb781));
    JSL_AWAY(0xb783, 0x808fd8);   /* ScreenFadeOut */
    StzAbs(cpu, 0xb787, SINGLE_HOLE);
    JmpLong(cpu, 0xb78a, 0x80);
    return KdcHleHdmaDisableChannel4(cpu);
    }
}

/* $83:B7D8: Choose the normal or the extra courses for one player, if they are unlocked.
 * Back returns to the root menu. */
static RecompReturn OnePlayerMenu(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdyImm(cpu, 0xb7d8, 0x83);
    LdxImm(cpu, 0xb7db, 0xb7fb);
    LdaAbs(cpu, 0xb7de, ONE_PLAYER_EXTRA_UNLOCKED);
    if (!Beq(cpu, 0xb7e1)) LdxImm(cpu, 0xb7e3, 0xb80a);
    Txa(cpu, 0xb7e6);
    JSR_AWAY(0xb7e7, 0x83bb44);   /* RunMenu */
    Tax(cpu, 0xb7ea);
    if (!Bmi(cpu, 0xb7eb)) {
        if (!Beq(cpu, 0xb7ed)) IncAbs(cpu, 0xb7ef, EXTRA_COURSES);
        StzAbs(cpu, 0xb7f2, TWO_PLAYER);
        JmpAbs(cpu, 0xb7f5);
        return TitleMenuLeaveForGame(cpu);
    }
    JmpAbs(cpu, 0xb7f8);
    return RebuildMenuWithoutUnlocks(cpu);
    }
}

/* $83:B824: Choose the normal or the extra courses for two players, if they are unlocked.
 * The rest, $83:B836, sets TWO_PLAYER and starts the game, or returns to the root menu. */
static RecompReturn TwoPlayerMenu(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdyImm(cpu, 0xb824, 0x83);
    LdxImm(cpu, 0xb827, 0xb84a);
    LdaAbs(cpu, 0xb82a, TWO_PLAYER_EXTRA_UNLOCKED);
    if (!Beq(cpu, 0xb82d)) LdxImm(cpu, 0xb82f, 0xb859);
    Txa(cpu, 0xb832);
    JSR_AWAY(0xb833, 0x83bb44);   /* RunMenu */
    return JumpAway(cpu, 0x83b836);
    }
}

/* $83:B873: The root menu's lesson entry: set LESSON and start. */
static RecompReturn LessonMenuChoose(CpuState *cpu) {
    IncAbs(cpu, 0xb873, LESSON);
    JmpAbs(cpu, 0xb876);
    return TitleMenuLeaveForGame(cpu);
}

/* $83:B879: Choose the number of players, then a course's dance. For two players a fifth
 * entry is the dance of a drawn match. Sets COURSE, MATCH_LEAD and DANCE_CHOSEN and leaves
 * the title screen. */
static RecompReturn DanceSelectMenu(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        LdaImm(cpu, 0xb879, 0xb8e2);
        /* First the number of players. */
        LdyImm(cpu, 0xb87c, 0x83);
        JSR_AWAY(0xb87f, 0x83bb44);   /* RunMenu */
        StzAbs(cpu, 0xb882, MENU_CURSOR);
        Tax(cpu, 0xb885);
        if (!Bmi(cpu, 0xb886)) {
            Php(cpu, 0xb888);
            GUEST_CALL(PlaySound(cpu, 0xb889, SOUND_CHOOSE));
            Plp(cpu, 0xb890);
            if (Bne(cpu, 0xb891)) goto at_b8ac;
            Bra(cpu, 0xb893);
        } else {
            JmpAbs(cpu, 0xb895);
            return RebuildMenuWithoutUnlocks(cpu);
        }
        /* One player: the dances of the eight courses. */
        LdaImm(cpu, 0xb898, 0xb8f8);
        LdyImm(cpu, 0xb89b, 0x83);
        JSR_AWAY(0xb89e, 0x83bb44);   /* RunMenu */
        Tax(cpu, 0xb8a1);
        if (!Bmi(cpu, 0xb8a2)) {
            StzAbs(cpu, 0xb8a4, MATCH_LEAD);
            StzAbs(cpu, 0xb8a7, TWO_PLAYER);
            Bra(cpu, 0xb8aa);
            goto at_b8c9;
        at_b8ac:
            /* Two players: four courses and the draw. */
            LdaImm(cpu, 0xb8ac, 0xb934);
            LdyImm(cpu, 0xb8af, 0x83);
            JSR_AWAY(0xb8b2, 0x83bb44);   /* RunMenu */
            Tax(cpu, 0xb8b5);
            if (!Bmi(cpu, 0xb8b6)) {
                LdxImm(cpu, 0xb8b8, 1);
                StxAbs(cpu, 0xb8bb, MATCH_LEAD);
                StxAbs(cpu, 0xb8be, TWO_PLAYER);
                CmpImm(cpu, 0xb8c1, DRAW_ENTRY);
                if (!Bne(cpu, 0xb8c4)) IncAbs(cpu, 0xb8c6, MATCH_LEAD);
            at_b8c9:
                /* The course number selects the dance; MATCH_LEAD selects who dances. */
                StaAbs(cpu, 0xb8c9, COURSE);
                AslA(cpu, 0xb8cc);
                StaAbs(cpu, 0xb8cd, COURSE_WORD);
                IncAbs(cpu, 0xb8d0, DANCE_CHOSEN);
                JmpAbs(cpu, 0xb8d3);
                return TitleMenuLeaveForGame(cpu);
            }
        }
        GUEST_CALL(PlaySound(cpu, 0xb8d6, SOUND_BACK));
        StzAbs(cpu, 0xb8dd, MENU_CURSOR);
        Bra(cpu, 0xb8e0);
    }
    }
}

/* $83:B95B: Choose the normal or the extra courses for map select, then go to MapSelect.
 * Back returns to the root menu. */
static RecompReturn MapSelectMenu(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xb95b, 0xb98d);
    LdyImm(cpu, 0xb95e, 0x83);
    JSR_AWAY(0xb961, 0x83bb44);   /* RunMenu */
    Tax(cpu, 0xb964);
    if (!Bmi(cpu, 0xb965)) {
        StaAbs(cpu, 0xb967, EXTRA_COURSES);
        StzAbs(cpu, 0xb96a, COURSE);
        StzAbs(cpu, 0xb96d, HOLE);
        GUEST_CALL(PlaySound(cpu, 0xb970, SOUND_START));
        LdaImm(cpu, 0xb977, 0x1e);
        JSL_AWAY(0xb97a, 0x808faa);   /* MenuWaitFrames */
        JSL_AWAY(0xb97e, 0x808fd8);   /* ScreenFadeOut */
        GUEST_CALL(JslGuest(cpu, 0xb982, 0x8090c1));   /* KdcHleHdmaDisableChannel4 */
        JmpLong(cpu, 0xb986, 0x82);
        return JumpAway(cpu, 0x82f903);
    }
    JmpAbs(cpu, 0xb98a);
    return RebuildMenuWithoutUnlocks(cpu);
    }
}

/* $83:B9A5: Choose a sound effect or a song by number. LEFT and RIGHT change it (faster
 * while L or R is held), A or START plays it, B returns to the root menu. */
static RecompReturn SoundTestMenu(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xb9a5, 0x83, MenuTilemapClear));
    LdaImm(cpu, 0xb9a9, 0xbab3);
    LdyImm(cpu, 0xb9ac, 0x83);
    JSR_AWAY(0xb9af, 0x83bb4a);   /* MenuBuild */
    /* $B0 = effect, $B2 = song, $B4 = frames until LEFT or RIGHT repeats. */
    StzDp(cpu, 0xb9b2, 0xb0);
    StzDp(cpu, 0xb9b4, 0xb2);
    SetDp(cpu, 0xb9b6, 0xb4, 1);
    GUEST_CALL(PlayMusic(cpu, 0xb9bb, MUSIC_NONE));
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0xb9c2, MenuCursorPlace));
        for (;;) {
        at_b9c5:
            JSL_AWAY(0xb9c5, 0x808f5b);
            /* LEFT and RIGHT repeat every 12 frames, or every 4 with L or R. */
            LdaAbs(cpu, 0xb9c9, PAD_HELD);
            AndImm(cpu, 0xb9cc, BUTTONS_LEFT_RIGHT);
            if (!Beq(cpu, 0xb9cf)) {
                Tax(cpu, 0xb9d1);
                DecDp(cpu, 0xb9d2, 0xb4);
                if (Bne(cpu, 0xb9d4)) continue;
                LdyImm(cpu, 0xb9d6, 0xc);
                LdaAbs(cpu, 0xb9d9, PAD_HELD);
                AndImm(cpu, 0xb9dc, BUTTONS_FASTER);
                if (!Beq(cpu, 0xb9df)) LdyImm(cpu, 0xb9e1, 4);
                StyDp(cpu, 0xb9e4, 0xb4);
                JmpAbs(cpu, 0xb9e6);
                goto at_ba51;
            }
            /* Not held: the next press works at once. */
            SetDp(cpu, 0xb9e9, 0xb4, 1);
            LdaAbs(cpu, 0xb9ee, PAD_PRESSED);
            AndImm(cpu, 0xb9f1, BUTTONS_ANY);
            if (!Beq(cpu, 0xb9f4)) {
                Tax(cpu, 0xb9f6);
                AndImm(cpu, 0xb9f7, BUTTONS_SOUND_TEST);
                if (!Bne(cpu, 0xb9fa)) {
                    /* B leaves; A and START play what the cursor is on. */
                    Txa(cpu, 0xb9fc);
                    AndImm(cpu, 0xb9fd, BUTTON_BACK);
                    if (!Beq(cpu, 0xba00)) {
                        GUEST_CALL(PlayMusic(cpu, 0xba02, MUSIC_TITLE));
                        JmpAbs(cpu, 0xba09);
                        return RebuildMenuWithoutUnlocks(cpu);
                    }
                    /* First entry: an effect, with the music stopped. Second entry: a song. */
                    LdaAbs(cpu, 0xba0c, MENU_CURSOR);
                    if (!Bne(cpu, 0xba0f)) {
                        GUEST_CALL(PlayMusic(cpu, 0xba11, MUSIC_NONE));
                        LdaDp(cpu, 0xba18, 0xb0);
                        GUEST_CALL(JslGuest(cpu, 0xba1a, 0x80b542));   /* KdcHleSoundEffectPlay */
                        Bra(cpu, 0xba1e);
                        continue;
                    }
                    LdaDp(cpu, 0xba20, 0xb2);
                    AddImm(cpu, 0xba22, FIRST_SONG);
                    GUEST_CALL(JslGuest(cpu, 0xba26, 0x80b4ac));   /* KdcHleMusicPlay */
                    Bra(cpu, 0xba2a);
                    continue;
                }
                /* UP, DOWN and SELECT move between the two entries. */
                Txa(cpu, 0xba2c);
                AndImm(cpu, 0xba2d, BUTTONS_ENTRY);
                if (Beq(cpu, 0xba30)) goto at_ba51;
                LdxAbs(cpu, 0xba32, MENU_CURSOR);
                AndImm(cpu, 0xba35, BUTTONS_NEXT);
                if (Bne(cpu, 0xba38)) goto at_ba3f;
                Dex(cpu, 0xba3a);
                if (!Bmi(cpu, 0xba3b)) break;
            }
        }
        Bra(cpu, 0xba3d);
        goto at_ba4b;
    at_ba3f:
        Inx(cpu, 0xba3f);
        LdaAbsX(cpu, 0xba40, ENTRY_X);
        AndImm(cpu, 0xba43, 0xff);
        CmpImm(cpu, 0xba46, MENU_END);
        if (Beq(cpu, 0xba49)) goto at_baac;
    at_ba4b:
        StxAbs(cpu, 0xba4b, MENU_CURSOR);
        JmpAbs(cpu, 0xba4e);
    }
at_ba51:
    /* Y = entry * 2. Add or subtract one, within the entry's limit. */
    LdaAbs(cpu, 0xba51, MENU_CURSOR);
    AslA(cpu, 0xba54);
    Tay(cpu, 0xba55);
    Txa(cpu, 0xba56);
    Tyx(cpu, 0xba57);
    AndImm(cpu, 0xba58, BUTTON_LEFT);
    if (!Bne(cpu, 0xba5b)) {
        LdaImm(cpu, 0xba5d, 1);
        Bra(cpu, 0xba60);
    } else {
        LdaImm(cpu, 0xba62, 0xffff);
    }
    Clc(cpu, 0xba65);
    AdcDpX(cpu, 0xba66, 0xb0);
    if (!Bmi(cpu, 0xba68)) {
        CmpLongX(cpu, 0xba6a, SOUND_TEST_LIMITS);
        if (!Bcs(cpu, 0xba6e)) {
            StaDpX(cpu, 0xba70, 0xb0);
            /* Convert to digits and write the three digits into the entry's row. */
            GUEST_CALL(JslBody(cpu, 0xba72, 0x83, NumberToDigits));
            LdaImm(cpu, 0xba76, 0xc);
            LdyAbs(cpu, 0xba79, MENU_CURSOR);
            if (!Beq(cpu, 0xba7c)) LdaImm(cpu, 0xba7e, 0xe);
            OraImm(cpu, 0xba81, 0x2000);
            StaLong(cpu, 0xba84, WRMPYA);
            LdaImm(cpu, 0xba88, 0x12);
            AddLong(cpu, 0xba8b, RDMPYL);
            AslA(cpu, 0xba90);
            Tay(cpu, 0xba91);
            LdxImm(cpu, 0xba92, 2);
            do {
                LdaDpX(cpu, 0xba95, 0x42);
                AndImm(cpu, 0xba97, 0xff);
                OraImm(cpu, 0xba9a, 0x2010);
                StaAbsY(cpu, 0xba9d, POINT_SCREEN_X);
                Dey(cpu, 0xbaa0);
                Dey(cpu, 0xbaa1);
                Dex(cpu, 0xbaa2);
            } while (Bpl(cpu, 0xbaa3));
            GUEST_CALL(QueueUpload(cpu, 0xbaa5, 0xbb3b));
        }
    }
at_baac:
    JmpAbs(cpu, 0xbaac);
    goto at_b9c5;
    }
}

/* $83:BACC: Clear the tilemap buffer of the menus. */
static RecompReturn MenuTilemapClear(CpuState *cpu) {
    LdxImm(cpu, 0xbacc, 0x800);
    do {
        StzAbsX(cpu, 0xbacf, POINT_SCREEN_X);
        Dex(cpu, 0xbad2);
        Dex(cpu, 0xbad3);
    } while (Bpl(cpu, 0xbad4));
    return Rtl(cpu, 0xbad6);
}

/* $83:BAD7: A:Y = text (address, bank), $40 = column, $42 = row. Draw a text into the
 * tilemap buffer. $FE starts a new line, $FF ends, $7E and $7F are marks above the last
 * character. The row ends one below the text. */
RecompReturn MenuTextDraw(CpuState *cpu) {
    StaDp(cpu, 0xbad7, 0xbc);
    StyDp(cpu, 0xbad9, 0xbe);
    LdaDp(cpu, 0xbadb, 0x40);
    StaDp(cpu, 0xbadd, 0x44);
    LdyImm(cpu, 0xbadf, 0);
    for (;;) {
        /* X = offset of the tile at column $40, row $42 (32 tiles per row). */
        LdaDp(cpu, 0xbae2, 0x42);
        OraImm(cpu, 0xbae4, 0x2000);
        StaLong(cpu, 0xbae7, WRMPYA);
        LdaDp(cpu, 0xbaeb, 0x40);
        AddLong(cpu, 0xbaed, RDMPYL);
        AslA(cpu, 0xbaf2);
        Tax(cpu, 0xbaf3);
        for (;;) {
            LdaDpLongY(cpu, 0xbaf4, 0xbc);
            Iny(cpu, 0xbaf6);
            AndImm(cpu, 0xbaf7, 0xff);
            CmpImm(cpu, 0xbafa, MENU_END);
            if (Beq(cpu, 0xbafd)) {
                IncDp(cpu, 0xbb38, 0x42);
                return Rtl(cpu, 0xbb3a);
            }
            CmpImm(cpu, 0xbaff, TEXT_NEW_LINE);
            if (Beq(cpu, 0xbb02)) break;
            CmpImm(cpu, 0xbb04, MARK_ABOVE);
            if (!Beq(cpu, 0xbb07)) {
                CmpImm(cpu, 0xbb09, SECOND_MARK_ABOVE);
                if (!Beq(cpu, 0xbb0c)) {
                    OraImm(cpu, 0xbb0e, 0x2000);
                    StaAbsX(cpu, 0xbb11, POINT_SCREEN_X);
                    Inx(cpu, 0xbb14);
                    Inx(cpu, 0xbb15);
                    IncDp(cpu, 0xbb16, 0x44);
                    Bra(cpu, 0xbb18);
                    continue;
                }
            }
            /* A mark goes one row up and one tile back. */
            OraImm(cpu, 0xbb1a, 0x2000);
            StaDp(cpu, 0xbb1d, 0xb6);
            StxDp(cpu, 0xbb1f, 0xb8);
            Txa(cpu, 0xbb21);
            SubImm(cpu, 0xbb22, 0x42);
            Tax(cpu, 0xbb26);
            LdaDp(cpu, 0xbb27, 0xb6);
            StaAbsX(cpu, 0xbb29, POINT_SCREEN_X);
            LdxDp(cpu, 0xbb2c, 0xb8);
            Bra(cpu, 0xbb2e);
        }
        /* A new line starts at the same column. */
        IncDp(cpu, 0xbb30, 0x42);
        LdaDp(cpu, 0xbb32, 0x40);
        StaDp(cpu, 0xbb34, 0x44);
        Bra(cpu, 0xbb36);
    }
    IncDp(cpu, 0xbb38, 0x42);
    return Rtl(cpu, 0xbb3a);
}

/* $83:BB44: A:Y = menu (address, bank), MENU_CURSOR = first entry. Show the menu and move
 * the cursor until START or A; return A = result of the entry. B returns A = $FFFF if
 * MENU_CAN_CANCEL is set. */
static RecompReturn RunMenu(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSR_AWAY(0xbb44, 0x83bb4a);   /* MenuBuild */
    JmpAbs(cpu, 0xbb47);
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0xbbec, MenuCursorPlace));
        for (;;) {
            JSL_AWAY(0xbbef, 0x808f5b);
            /* Wait for a button. */
            LdaAbs(cpu, 0xbbf3, PAD_PRESSED);
            AndImm(cpu, 0xbbf6, BUTTONS_ANY);
            if (!Beq(cpu, 0xbbf9)) {
                Tax(cpu, 0xbbfb);
                AndImm(cpu, 0xbbfc, BUTTONS_ENTRY);
                if (Bne(cpu, 0xbbff)) goto at_bc24;
                Txa(cpu, 0xbc01);
                AndImm(cpu, 0xbc02, BUTTONS_CONFIRM);
                if (!Beq(cpu, 0xbc05)) {
                    /* START or A: return the result of the entry. */
                    LdxAbs(cpu, 0xbc07, MENU_CURSOR);
                    LdaAbsX(cpu, 0xbc0a, ENTRY_RESULT);
                    AndImm(cpu, 0xbc0d, 0xff);
                    return Rts(cpu, 0xbc10);
                }
                /* B counts only if the menu can be cancelled. */
                LdaAbs(cpu, 0xbc11, MENU_CAN_CANCEL);
                if (Bne(cpu, 0xbc14)) break;
                JmpAbs(cpu, 0xbc16);
            }
        }
        GUEST_CALL(PlaySound(cpu, 0xbc19, SOUND_BACK));
        LdaImm(cpu, 0xbc20, CANCELLED);
        return Rts(cpu, 0xbc23);
    at_bc24:
        /* DOWN and SELECT go to the next entry, UP to the previous one. */
        AndImm(cpu, 0xbc24, BUTTONS_NEXT);
        if (!Beq(cpu, 0xbc27)) {
            LdxAbs(cpu, 0xbc29, MENU_CURSOR);
            Inx(cpu, 0xbc2c);
            LdaAbsX(cpu, 0xbc2d, ENTRY_X);
            AndImm(cpu, 0xbc30, 0xff);
            CmpImm(cpu, 0xbc33, MENU_END);
            if (Bne(cpu, 0xbc36)) goto at_bc44;
            JmpAbs(cpu, 0xbc38);
            continue;
        }
        LdxAbs(cpu, 0xbc3b, MENU_CURSOR);
        Dex(cpu, 0xbc3e);
        if (!Bpl(cpu, 0xbc3f)) {
            JmpAbs(cpu, 0xbc41);
            continue;
        }
    at_bc44:
        StxAbs(cpu, 0xbc44, MENU_CURSOR);
        GUEST_CALL(PlaySound(cpu, 0xbc47, SOUND_CURSOR));
        JmpAbs(cpu, 0xbc4e);
    }
    }
}

/* $83:BB4A: A:Y = menu (address, bank). Clear the tilemap buffer and the entry count, draw
 * the menu and queue its upload. */
static RecompReturn MenuBuild(CpuState *cpu) {
    StaDp(cpu, 0xbb4a, 0x46);
    StyDp(cpu, 0xbb4c, 0x48);
    GUEST_CALL(JslBody(cpu, 0xbb4e, 0x83, MenuTilemapClear));
    StzDp(cpu, 0xbb52, 0x4a);
    return MenuBuildStep(cpu);
}

/* $83:BB54: Take the next byte of the menu and go to its handler: 0 place, 1 text, 2 entry,
 * $FF end ($83:BBD8 closes the entry table and queues the upload). */
static RecompReturn MenuBuildStep(CpuState *cpu) {
    LdaDpLong(cpu, 0xbb54, 0x46);
    IncDp(cpu, 0xbb56, 0x46);
    AndImm(cpu, 0xbb58, 0xff);
    CmpImm(cpu, 0xbb5b, MENU_END);
    if (!Bne(cpu, 0xbb5e)) {
        JmpAbs(cpu, 0xbb60);
        return JumpAway(cpu, 0x83bbd8);
    }
    CmpImm(cpu, 0xbb63, 3);
    while (Bcs(cpu, 0xbb66)) {}
    AslA(cpu, 0xbb68);
    Tax(cpu, 0xbb69);
    return JmpTableAway(cpu, 0xbb6a, 0xbb6d);
}

/* $83:BB73: Menu byte 0: the next two bytes are the column and the row of the text. */
static RecompReturn MenuBuildPlace(CpuState *cpu) {
    LdaDpLong(cpu, 0xbb73, 0x46);
    IncDp(cpu, 0xbb75, 0x46);
    AndImm(cpu, 0xbb77, 0xff);
    StaDp(cpu, 0xbb7a, 0x40);
    LdaDpLong(cpu, 0xbb7c, 0x46);
    IncDp(cpu, 0xbb7e, 0x46);
    AndImm(cpu, 0xbb80, 0xff);
    StaDp(cpu, 0xbb83, 0x42);
    Bra(cpu, 0xbb85);
    return MenuBuildStep(cpu);
}

/* $83:BB87: Menu byte 2: $FFFF or the 24-bit address of an unlock word, a result byte and a
 * text. Skip the entry if the word is zero; else add it to the entry tables and draw it. */
static RecompReturn MenuBuildEntry(CpuState *cpu) {
    /* $FFFF means that the entry is always there. */
    LdaDpLong(cpu, 0xbb87, 0x46);
    IncDp(cpu, 0xbb89, 0x46);
    IncDp(cpu, 0xbb8b, 0x46);
    CmpImm(cpu, 0xbb8d, 0xffff);
    if (!Beq(cpu, 0xbb90)) {
        StaDp(cpu, 0xbb92, 0xbc);
        LdaDpLong(cpu, 0xbb94, 0x46);
        IncDp(cpu, 0xbb96, 0x46);
        StaDp(cpu, 0xbb98, 0xbe);
        LdaDpLong(cpu, 0xbb9a, 0xbc);
        if (!Bne(cpu, 0xbb9c)) {
            /* Locked: skip the result and the text. */
            for (unsigned i = 0; i < 4; ++i)
                IncDp(cpu, (uint16_t)(0xbb9e + 2 * i), 0x46);
            JmpAbs(cpu, 0xbba6);
            return MenuBuildStep(cpu);
        }
    }
    /* Add the entry to the three tables. */
    LdxDp(cpu, 0xbba9, 0x4a);
    LdaDp(cpu, 0xbbab, 0x40);
    StaAbsX(cpu, 0xbbad, ENTRY_X);
    LdaDp(cpu, 0xbbb0, 0x42);
    StaAbsX(cpu, 0xbbb2, ENTRY_Y);
    LdaDpLong(cpu, 0xbbb5, 0x46);
    IncDp(cpu, 0xbbb7, 0x46);
    AndImm(cpu, 0xbbb9, 0xff);
    StaAbsX(cpu, 0xbbbc, ENTRY_RESULT);
    IncDp(cpu, 0xbbbf, 0x4a);
    return MenuBuildText(cpu);
}

/* $83:BBC1: Menu byte 1, and the end of an entry: draw the text at the 24-bit address that
 * follows. */
static RecompReturn MenuBuildText(CpuState *cpu) {
    LdaDpLong(cpu, 0xbbc1, 0x46);
    IncDp(cpu, 0xbbc3, 0x46);
    IncDp(cpu, 0xbbc5, 0x46);
    Tax(cpu, 0xbbc7);
    LdaDpLong(cpu, 0xbbc8, 0x46);
    IncDp(cpu, 0xbbca, 0x46);
    AndImm(cpu, 0xbbcc, 0xff);
    Tay(cpu, 0xbbcf);
    Txa(cpu, 0xbbd0);
    GUEST_CALL(JslBody(cpu, 0xbbd1, 0x83, MenuTextDraw));
    JmpAbs(cpu, 0xbbd5);
    return MenuBuildStep(cpu);
}

/* $83:BC51: Put the cursor's sprite left of entry MENU_CURSOR. */
static RecompReturn MenuCursorPlace(CpuState *cpu) {
    LdxAbs(cpu, 0xbc51, MENU_CURSOR);
    LdyAbs(cpu, 0xbc54, MENU_CURSOR_TASK);
    /* y = row * 8 + 2. */
    LdaAbsX(cpu, 0xbc57, ENTRY_Y);
    AndImm(cpu, 0xbc5a, 0xff);
    OraImm(cpu, 0xbc5d, 0x800);
    StaLong(cpu, 0xbc60, WRMPYA);
    LdaImm(cpu, 0xbc64, 2);
    AddLong(cpu, 0xbc67, RDMPYL);
    StaAbsY(cpu, 0xbc6c, TASK_Y);
    /* x = column * 8 - 10. */
    LdaAbsX(cpu, 0xbc6f, ENTRY_X);
    AndImm(cpu, 0xbc72, 0xff);
    OraImm(cpu, 0xbc75, 0x800);
    StaLong(cpu, 0xbc78, WRMPYA);
    LdaImm(cpu, 0xbc7c, 0xfff6);
    AddLong(cpu, 0xbc7f, RDMPYL);
    StaAbsY(cpu, 0xbc84, TASK_X);
    return Rts(cpu, 0xbc87);
}

const KdcRoutine kdc_mode_menu_routines[] = {
    { 0x83b4bc, 3, 0, StartupScreen, RESUMES(0xb4ed, 0xb4fb, 0xb52f) },
    { 0x83b557, 0, 0, TitleScreen, RESUMES(0xb59b, 0xb5a8, 0xb5b9) },
    { 0x83b661, 3, 0, TitleScreenLeaveForDemo, RESUMES(0xb665, 0xb670) },
    { 0x83b679, 0, 0, TitleMenuOpen, NULL },
    { 0x83b720, 0, 0, RebuildMenuWithoutUnlocks, RESUMES(0xb745) },
    { 0x83b770, 3, 0, TitleMenuLeaveForGame, RESUMES(0xb77f, 0xb787) },
    { 0x83b7d8, 3, 0, OnePlayerMenu, RESUMES(0xb7ea) },
    { 0x83b824, 0, 0, TwoPlayerMenu, NULL },
    { 0x83b873, 3, 0, LessonMenuChoose, NULL },
    { 0x83b879, 3, 0, DanceSelectMenu, RESUMES(0xb882, 0xb8a1, 0xb8b5) },
    { 0x83b95b, 0, 0, MapSelectMenu, RESUMES(0xb964, 0xb97e, 0xb982) },
    { 0x83b9a5, 0, 0, SoundTestMenu, RESUMES(0xb9b2, 0xb9c9) },
    { 0x83bacc, 3, 0, MenuTilemapClear, NULL },
    { 0x83bad7, 3, 0, MenuTextDraw, NULL },
    { 0x83bb44, 2, 0, RunMenu, RESUMES(0xbb47, 0xbbf3) },
    { 0x83bb4a, 0, 0, MenuBuild, NULL },
    { 0x83bb54, 0, 0, MenuBuildStep, NULL },
    { 0x83bb73, 0, 0, MenuBuildPlace, NULL },
    { 0x83bb87, 0, 0, MenuBuildEntry, NULL },
    { 0x83bbc1, 0, 0, MenuBuildText, NULL },
    { 0x83bc51, 2, 0, MenuCursorPlace, NULL },
};
const unsigned kdc_mode_menu_routine_count =
    sizeof(kdc_mode_menu_routines) / sizeof(kdc_mode_menu_routines[0]);

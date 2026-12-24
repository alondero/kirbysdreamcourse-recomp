/* Choosing a save file before a one-player game, $81:EA36-$81:FC2B in parts.
 *
 * FileScreen shows a menu with four rows: play a file, make a new one, erase one, and look
 * at the records. With the extra courses only the first and the last can be reached. Playing
 * or erasing opens the list of five files. A new file, or L or R held while a file is
 * chosen, leads to the picture editor (src/decomp_picture_editor.c). The screen ends in
 * FileScreenPlay, which loads the file's course, or by the saved context of the mode menu.
 *
 * A hidden function changes medals: with the list open and the cursor on file 5, X twice on
 * the first pad, then R, A and Y on the second pad. It only works if file 5 exists and has
 * been shown the map of the set of courses in use. While it is on, Y, B, A and X on the
 * second pad change the medal of courses 1-4, with L held 5-8, up and down change the course
 * that the file has reached, and start ends it.
 *
 * docs/save-files.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PAD_NOW = 0x4f, PAD_2_NOW = 0x51, PAD_BUTTONS = 0x5f, PAD_BUTTONS_PLAYER_2 = 0x61,
    TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, TASK_WORD_C = 0x541c,
    ONE_PLAYER_EXTRA_UNLOCKED = 0xeaab, FILE_MENU_ROW = 0xeab5, SAVE_MEMBER = 0xeab7,
    EXTRA_COURSES = 0xeab9, MEDAL_TASKS = 0xec3d, LAST_LIST_MEDALS_TASK = 0xec45,
    NEW_MEDAL = 0xec4b, WINDOW_MAP = 0xec6f, WINDOW_COLUMN = 0xec71, WINDOW_ROW = 0xec73,
    WINDOW_RIGHT = 0xec75, WINDOW_BOTTOM = 0xec77, FILE_LINE = 0xec7b, ERASE_ANSWER = 0xec7f,
    KEPT_AND_BACK = 0xec87, RECORDS_SHOWN = 0xec8b, RECORDS_TOP = 0xec8d, RECORDS_CURSOR = 0xec9d,
    LIST_TO_ERASE = 0xecad, MEDAL_CHANGES_ON = 0xecaf, SAVED_COURSE = 0x700010,
    SAVED_COURSE_FILE_5 = 0x700018, SAVED_FLAGS = 0x70001a, SAVED_AGE = 0x700024,
    SAVED_PICTURE = 0x70002e, SAVED_CHECKSUM = 0x70020e, SAVED_CHECKSUM_FILE_5 = 0x700216,
    SAVED_MEDAL = 0x70021a, FILE_COUNT = 0x701b38, NEXT_AGE = 0x701b3c,
    PICTURE_OFFSETS = 0x81f1c9, ANSWER_COLORS = 0x81f4d7, LIST_LIGHT_TOPS = 0x81f639,
    LIST_LIGHT_BOTTOMS = 0x81f643, MENU_ROW_COLORS = 0x81fb7c,

    /* Values. */
    MAPS_MENU = 0, FLAG_MAP_SHOWN = 1, MAPS_LIST = 1, ROW_NEW_FILE = 1, FLAG_EXTRA_MAP_SHOWN = 2,
    MAPS_LIST_BACK = 2, ANSWER_YES = 2, MEDAL_BITS = 3, MAPS_CHOSEN = 3, LAST_FILE = 4,
    MAPS_ERASE = 4, FILES = 5, MEDALS_PLACE_ERASE = 5, MEDALS_PLACE_CHOSEN = 6,
    EXTRA_FIRST_COURSE = 8, MAPS_CLEAR = 8, BUTTON_R = 0x10, BUTTON_L = 0x20, EXTRA_MEDALS = 0x20,
    BUTTONS_L_R = 0x30, BUTTON_X = 0x40, BUTTON_A = 0x80, SONG_FILES = 0x94,
    TASK_FILE_SCREEN = 0x98, TASK_FILE_MEDALS = 0x99, PAD_RIGHT = 0x100, FILE_5_MEDALS = 0x100,
    PAD_LEFT = 0x200, PAD_DOWN = 0x400, PAD_UP = 0x800, BUTTON_START = 0x1000,
    MAP_FILE_LIST = 0x3800, BUTTON_Y = 0x4000, MAP_CHOSEN_FILE = 0x4000, MAP_ERASE_FILE = 0x4800,
    BUTTON_B = 0x8000, NO_FILE = 0x9999, MENU_ROW_LIT = 0xf168, NO_TASK = 0xffff,
};

static RecompReturn MedalChangesAllowed(CpuState *cpu);
static RecompReturn FileMenuRun(CpuState *cpu);
static RecompReturn FileScreenPlay(CpuState *cpu);

/* $81:EA36: Task type $98: draw the decoration of the file screen, and wait for the buttons
 * that turn on the hidden change of medals. MEDAL_CHANGES_ON is 1 while it runs. */
static RecompReturn FileScreenTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Nothing is on; the decoration is drawn in every frame. */
    StzAbs(cpu, 0xea36, MEDAL_CHANGES_ON);
    StzAbsX(cpu, 0xea39, TASK_WORD_B);
    StzAbsX(cpu, 0xea3c, TASK_WORD_A);
    SetTaskUpdate(cpu, 0xea3f, 0x81ebb1);   /* FileScreenDecorate */
    for (;;) {
    at_ea4b:
        /* Wait until the list is open with file 5. Every step below starts here again when
         * that ends. */
        StzAbs(cpu, 0xea4b, MEDAL_CHANGES_ON);
        SLEEP(0xea4e, 0);
        GUEST_CALL(JsrBody(cpu, 0xea55, MedalChangesAllowed));
        if (!Bcc(cpu, 0xea58)) {
            do {
                /* X on the first pad. */
                SLEEP(0xea5a, 0);
                GUEST_CALL(JsrBody(cpu, 0xea61, MedalChangesAllowed));
                if (Bcc(cpu, 0xea64)) goto at_ea4b;
                LdaAbs(cpu, 0xea66, PAD_BUTTONS);
                AndImm(cpu, 0xea69, BUTTON_X);
            } while (Beq(cpu, 0xea6c));
            do {
                /* X again. */
                SLEEP(0xea6e, 0);
                GUEST_CALL(JsrBody(cpu, 0xea75, MedalChangesAllowed));
                if (Bcc(cpu, 0xea78)) goto at_ea4b;
                LdaAbs(cpu, 0xea7a, PAD_BUTTONS);
                AndImm(cpu, 0xea7d, BUTTON_X);
            } while (Beq(cpu, 0xea80));
            do {
                /* R on the second pad. */
                SLEEP(0xea82, 0);
                GUEST_CALL(JsrBody(cpu, 0xea89, MedalChangesAllowed));
                if (Bcc(cpu, 0xea8c)) goto at_ea4b;
                LdaAbs(cpu, 0xea8e, PAD_BUTTONS_PLAYER_2);
                AndImm(cpu, 0xea91, BUTTON_R);
            } while (Beq(cpu, 0xea94));
            do {
                /* A on the second pad. */
                SLEEP(0xea96, 0);
                GUEST_CALL(JsrBody(cpu, 0xea9d, MedalChangesAllowed));
                if (Bcc(cpu, 0xeaa0)) goto at_ea4b;
                LdaAbs(cpu, 0xeaa2, PAD_BUTTONS_PLAYER_2);
                AndImm(cpu, 0xeaa5, BUTTON_A);
            } while (Beq(cpu, 0xeaa8));
            do {
                /* Y on the second pad. */
                SLEEP(0xeaaa, 0);
                GUEST_CALL(JsrBody(cpu, 0xeab1, MedalChangesAllowed));
                if (Bcc(cpu, 0xeab4)) goto at_ea4b;
                LdaAbs(cpu, 0xeab6, PAD_BUTTONS_PLAYER_2);
                AndImm(cpu, 0xeab9, BUTTON_Y);
            } while (Beq(cpu, 0xeabc));
            /* It is on. $B0 is 4 while L is held, for courses 5-8. */
            IncAbs(cpu, 0xeabe, MEDAL_CHANGES_ON);
            for (;;) {
                StzDp(cpu, 0xeac1, 0xb0);
                LdaAbs(cpu, 0xeac3, PAD_2_NOW);
                AndImm(cpu, 0xeac6, BUTTON_L);
                if (!Beq(cpu, 0xeac9)) SetDp(cpu, 0xeacb, 0xb0, 4);
                /* Y, B, A, X: medal of course 0-3. */
                LdaAbs(cpu, 0xead0, PAD_BUTTONS_PLAYER_2);
                Tay(cpu, 0xead3);
                AndImm(cpu, 0xead4, BUTTON_Y);
                if (!Beq(cpu, 0xead7)) {
                    LdaImm(cpu, 0xead9, 0);
                    JmpAbs(cpu, 0xeadc);
                    goto at_eb43;
                }
                Tya(cpu, 0xeadf);
                AndImm(cpu, 0xeae0, BUTTON_B);
                if (!Beq(cpu, 0xeae3)) {
                    LdaImm(cpu, 0xeae5, 1);
                    JmpAbs(cpu, 0xeae8);
                    goto at_eb43;
                }
                Tya(cpu, 0xeaeb);
                AndImm(cpu, 0xeaec, BUTTON_A);
                if (!Beq(cpu, 0xeaef)) {
                    LdaImm(cpu, 0xeaf1, 2);
                    JmpAbs(cpu, 0xeaf4);
                    goto at_eb43;
                }
                Tya(cpu, 0xeaf7);
                AndImm(cpu, 0xeaf8, BUTTON_X);
                if (!Beq(cpu, 0xeafb)) {
                    LdaImm(cpu, 0xeafd, 3);
                    JmpAbs(cpu, 0xeb00);
                    goto at_eb43;
                }
                /* Up and down: the course that the file has reached. */
                Tya(cpu, 0xeb03);
                AndImm(cpu, 0xeb04, PAD_UP);
                if (!Beq(cpu, 0xeb07)) {
                    LdaImm(cpu, 0xeb09, 1);
                    Bra(cpu, 0xeb0c);
                } else {
                    Tya(cpu, 0xeb0e);
                    AndImm(cpu, 0xeb0f, PAD_DOWN);
                    if (Beq(cpu, 0xeb12)) goto at_eb2b;
                    LdaImm(cpu, 0xeb14, 0xffff);
                }
                /* Keep it in the range of the set. */
                AddLong(cpu, 0xeb17, SAVED_COURSE_FILE_5);
                AndImm(cpu, 0xeb1c, 0xf);
                LdxAbs(cpu, 0xeb1f, EXTRA_COURSES);
                if (!Bne(cpu, 0xeb22)) AndImm(cpu, 0xeb24, 7);
                StaLong(cpu, 0xeb27, SAVED_COURSE_FILE_5);
            at_eb2b:
                /* Next frame. Start ends it. */
                SLEEP(0xeb2b, 0);
                LdaAbs(cpu, 0xeb32, PAD_BUTTONS_PLAYER_2);
                AndImm(cpu, 0xeb35, BUTTON_START);
                if (Bne(cpu, 0xeb38)) break;
                JmpAbs(cpu, 0xeb3a);
            }
            StzAbs(cpu, 0xeb3d, MEDAL_CHANGES_ON);
            JmpAbs(cpu, 0xeb40);
        }
    }
at_eb43:
    /* Offset of the medal in file 5. */
    AddDp(cpu, 0xeb43, 0xb0);
    AslA(cpu, 0xeb46);
    AslA(cpu, 0xeb47);
    AddImm(cpu, 0xeb48, FILE_5_MEDALS);
    LdxAbs(cpu, 0xeb4c, EXTRA_COURSES);
    if (!Beq(cpu, 0xeb4f)) AddImm(cpu, 0xeb51, EXTRA_MEDALS);
    Tax(cpu, 0xeb55);
    /* The next medal; after 3 comes none. */
    LdaLongX(cpu, 0xeb56, SAVED_MEDAL);
    IncA(cpu, 0xeb5a);
    AndImm(cpu, 0xeb5b, MEDAL_BITS);
    StaDp(cpu, 0xeb5e, 0xb0);
    LdaLongX(cpu, 0xeb60, SAVED_MEDAL);
    AndImm(cpu, 0xeb64, 0xfffc);
    OraDp(cpu, 0xeb67, 0xb0);
    StaLongX(cpu, 0xeb69, SAVED_MEDAL);
    /* Correct the checksum. */
    LdaImm(cpu, 0xeb6d, LAST_FILE);
    GUEST_CALL(JslBody(cpu, 0xeb70, 0x81, SaveChecksum));
    StaLong(cpu, 0xeb74, SAVED_CHECKSUM_FILE_5);
    JmpAbs(cpu, 0xeb78);
    goto at_eb2b;
    }
}

/* $81:EB7B: Return carry set if the list of files is open to play, with the cursor on file
 * 5, and that file exists and has the flag of the set in use. */
static RecompReturn MedalChangesAllowed(CpuState *cpu) {
    /* File 5 exists, its medals are shown, and the menu is at the first row. */
    LdaLong(cpu, 0xeb7b, SAVED_COURSE_FILE_5);
    CmpImm(cpu, 0xeb7f, NO_FILE);
    if (!Beq(cpu, 0xeb82)) {
        LdaAbs(cpu, 0xeb84, LAST_LIST_MEDALS_TASK);
        if (!Bmi(cpu, 0xeb87)) {
            LdaAbs(cpu, 0xeb89, FILE_MENU_ROW);
            if (!Bne(cpu, 0xeb8c)) {
                /* The cursor is on file 5, and its map has been shown. */
                LdaAbs(cpu, 0xeb8e, SAVE_MEMBER);
                CmpImm(cpu, 0xeb91, LAST_FILE);
                if (!Bne(cpu, 0xeb94)) {
                    LdaWordTable(cpu, 0xeb96, SAVED_FLAGS);
                    LdyAbs(cpu, 0xeb9c, EXTRA_COURSES);
                    if (!Bne(cpu, 0xeb9f)) {
                        AndImm(cpu, 0xeba1, FLAG_MAP_SHOWN);
                        if (Bne(cpu, 0xeba4)) {
                            Sec(cpu, 0xebad);
                            return Rts(cpu, 0xebae);
                        }
                        Bra(cpu, 0xeba6);
                    } else {
                        AndImm(cpu, 0xeba8, FLAG_EXTRA_MAP_SHOWN);
                        if (!Beq(cpu, 0xebab)) {
                            Sec(cpu, 0xebad);
                            return Rts(cpu, 0xebae);
                        }
                    }
                }
            }
        }
    }
    Clc(cpu, 0xebaf);
    return Rts(cpu, 0xebb0);
}

/* $81:ED48: Load music, graphics, tile maps and pictures of the file screens, start
 * FileScreenTask, and put all cursors at their start. */
static RecompReturn FileScreenLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Music and graphics. */
    GUEST_CALL(PlayMusic(cpu, 0xed48, SONG_FILES));
    LdaImm(cpu, 0xed4f, 3);
    JSL_AWAY(0xed52, 0x80cc81);   /* ReloadScenery */
    LdaImm(cpu, 0xed56, 4);
    JSL_AWAY(0xed59, 0x80cc81);   /* ReloadScenery */
    LdaImm(cpu, 0xed5d, 4);
    JSL_AWAY(0xed60, 0x80cd89);   /* WindowGraphicsLoad */
    LdaImm(cpu, 0xed64, 5);
    JSL_AWAY(0xed67, 0x80ce45);   /* GraphicsLoad */
    /* The stamps of the editor and the pictures of the members. */
    JSR_AWAY(0xed6b, 0x81cfd6);   /* StampPicturesUpload */
    GUEST_CALL(JsrBody(cpu, 0xed6e, MemberPicturesUpload));
    /* Tile maps: both layers of the windows, then the pieces for their text. */
    LdaImm(cpu, 0xed71, 0);
    JSL_AWAY(0xed74, 0x80d618);   /* StatusGraphicsLoad */
    LdaImm(cpu, 0xed78, 0x91);
    LdxImm(cpu, 0xed7b, 0x9a6f);
    LdyImm(cpu, 0xed7e, 0x3000);
    JSL_AWAY(0xed81, 0x80ca9f);   /* GraphicsDecodeTo */
    LdaImm(cpu, 0xed85, 0x93);
    LdxImm(cpu, 0xed88, 0xaef7);
    LdyImm(cpu, 0xed8b, 0x9800);
    JSL_AWAY(0xed8e, 0x80ca9f);   /* GraphicsDecodeTo */
    LdaImm(cpu, 0xed92, 0x93);
    LdxImm(cpu, 0xed95, 0xce8d);
    LdyImm(cpu, 0xed98, 0xdadc);
    JSL_AWAY(0xed9b, 0x809f18);   /* KdcHleCourseStreamDecode */
    /* The first row, the screen's own task, empty maps, colors. */
    StzAbs(cpu, 0xed9f, FILE_MENU_ROW);
    GUEST_CALL(CreateTask(cpu, 0xeda2, TASK_FILE_SCREEN));
    LdaImm(cpu, 0xeda9, MAPS_CLEAR);
    JSR_AWAY(0xedac, 0x81ee32);   /* ScreenMapsUpload */
    LdaImm(cpu, 0xedaf, 7);
    JSL_AWAY(0xedb2, 0x80d2fe);   /* PaletteLoad */
    /* All cursors at the start. */
    StzAbs(cpu, 0xedb6, RECORDS_SHOWN);
    StzAbs(cpu, 0xedb9, SAVE_MEMBER);
    LdaImm(cpu, 0xedbc, 0);
    Tax(cpu, 0xedbf);
    do {
        StaAbsX(cpu, 0xedc0, RECORDS_TOP);
        StaAbsX(cpu, 0xedc3, RECORDS_CURSOR);
        Inx(cpu, 0xedc6);
        Inx(cpu, 0xedc7);
        CpxImm(cpu, 0xedc8, 0x10);
    } while (Bcc(cpu, 0xedcb));
    /* No medals are shown. */
    SetAbs(cpu, 0xedcd, MEDAL_TASKS, NO_TASK);
    for (unsigned i = 0; i < 6; ++i)
        StaAbs(cpu, (uint16_t)(0xedd3 + 3 * i), (uint16_t)(0xec3f + 2 * i));
    return Rts(cpu, 0xede5);
    }
}

/* $81:F2D8: First row of the menu: choose a file and play it. L or R held with the choice
 * opens the picture editor for it first. Back to the menu if there is no file or the player
 * goes back. */
static RecompReturn FilePlay(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* No file to play. */
    LdaLong(cpu, 0xf2d8, FILE_COUNT);
    if (!Bne(cpu, 0xf2dc)) {
        GUEST_CALL(JsrBody(cpu, 0xf2de, FileSoundBack));
        JmpAbs(cpu, 0xf2e1);
        return FileMenuRun(cpu);
    }
    /* Choose from the list. */
    StzAbs(cpu, 0xf2e4, LIST_TO_ERASE);
    JSR_AWAY(0xf2e7, 0x81f547);   /* FileListChoose */
    if (!Bcs(cpu, 0xf2ea)) {
        /* B: back to the menu. */
        GUEST_CALL(JsrBody(cpu, 0xf2ec, FileSoundBack));
        GUEST_CALL(JsrBody(cpu, 0xf2ef, FileMedalsRemoveAll));
        LdaImm(cpu, 0xf2f2, MAPS_MENU);
        JSR_AWAY(0xf2f5, 0x81ee32);   /* ScreenMapsUpload */
        JmpAbs(cpu, 0xf2f8);
        return FileMenuRun(cpu);
    }
    /* With L or R: change the picture first. */
    LdaAbs(cpu, 0xf2fb, PAD_NOW);
    AndImm(cpu, 0xf2fe, BUTTONS_L_R);
    if (!Beq(cpu, 0xf301)) {
        GUEST_CALL(JsrBody(cpu, 0xf303, FileSoundChoose));
        JSR_AWAY(0xf306, 0x81ef8b);   /* ScreenSlideUp */
        GUEST_CALL(JsrBody(cpu, 0xf309, FileMedalsRemoveAll));
        JSR_AWAY(0xf30c, 0x81e0e1);   /* PictureEditor */
        if (!Bcs(cpu, 0xf30f)) {
            /* The player left the editor: the menu again. */
            LdaImm(cpu, 0xf311, MAPS_MENU);
            JSR_AWAY(0xf314, 0x81ee32);   /* ScreenMapsUpload */
            JSR_AWAY(0xf317, 0x81ef93);   /* ScreenSlideDown */
            JmpAbs(cpu, 0xf31a);
            return FileMenuRun(cpu);
        }
        JmpAbs(cpu, 0xf31d);
        return FileScreenPlay(cpu);
    }
    /* The chosen file gets its own window over the list, with lit medals. */
    GUEST_CALL(JsrBody(cpu, 0xf320, FileMedalsRemoveUpper));
    GUEST_CALL(CreateTask(cpu, 0xf323, TASK_FILE_MEDALS));
    SetAbsY(cpu, 0xf32a, TASK_WORD_C, 1);
    SetAbsY(cpu, 0xf330, TASK_WORD_B, MEDALS_PLACE_CHOSEN);
    LdaAbs(cpu, 0xf336, SAVE_MEMBER);
    StaAbsY(cpu, 0xf339, TASK_WORD_A);
    LdxImm(cpu, 0xf33c, 0xc);
    Tya(cpu, 0xf33f);
    StaAbsX(cpu, 0xf340, MEDAL_TASKS);
    GUEST_CALL(JsrBody(cpu, 0xf343, FileSoundAccept));
    /* The list turns plain, the chosen file is drawn in the window. */
    SetAbs(cpu, 0xf346, WINDOW_MAP, MAP_FILE_LIST);
    SetAbs(cpu, 0xf34c, WINDOW_COLUMN, 3);
    SetAbs(cpu, 0xf352, WINDOW_ROW, 9);
    SetAbs(cpu, 0xf358, WINDOW_RIGHT, 0x1c);
    SetAbs(cpu, 0xf35e, WINDOW_BOTTOM, 0x18);
    GUEST_CALL(JsrBody(cpu, 0xf364, WindowTextPlain));
    SetAbs(cpu, 0xf367, WINDOW_MAP, MAP_CHOSEN_FILE);
    SetAbs(cpu, 0xf36d, WINDOW_ROW, 0xc);
    LdaAbs(cpu, 0xf373, SAVE_MEMBER);
    StaAbs(cpu, 0xf376, FILE_LINE);
    GUEST_CALL(JsrBody(cpu, 0xf379, FileLineDraw));
    /* Show it for 45 frames, then play. */
    LdaImm(cpu, 0xf37c, MAPS_CHOSEN);
    JSR_AWAY(0xf37f, 0x81ee32);   /* ScreenMapsUpload */
    LdaImm(cpu, 0xf382, 0x2d);
    JSL_AWAY(0xf385, 0x808faa);   /* MenuWaitFrames */
    JmpAbs(cpu, 0xf389);
    return FileScreenPlay(cpu);
    }
}

/* $81:F38C: Third row of the menu: choose a file, ask, and erase it. Then the menu again. */
static RecompReturn FileErase(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* No file to erase. */
    LdaLong(cpu, 0xf38c, FILE_COUNT);
    if (!Bne(cpu, 0xf390)) {
        GUEST_CALL(JsrBody(cpu, 0xf392, FileSoundBack));
        JmpAbs(cpu, 0xf395);
        return FileMenuRun(cpu);
    }
    /* Choose from the list. */
    SetAbs(cpu, 0xf398, LIST_TO_ERASE, 1);
    JSR_AWAY(0xf39e, 0x81f547);   /* FileListChoose */
    if (!Bcs(cpu, 0xf3a1)) {
        /* B: back to the menu. */
        GUEST_CALL(JsrBody(cpu, 0xf3a3, FileMedalsRemoveAll));
        GUEST_CALL(JsrBody(cpu, 0xf3a6, FileSoundBack));
        LdaImm(cpu, 0xf3a9, MAPS_MENU);
        JSR_AWAY(0xf3ac, 0x81ee32);   /* ScreenMapsUpload */
        JmpAbs(cpu, 0xf3af);
        return FileMenuRun(cpu);
    }
    /* Ask. The answer is not 0 for yes. */
    GUEST_CALL(JsrBody(cpu, 0xf3b2, FileMedalsRemoveUpper));
    GUEST_CALL(JsrBody(cpu, 0xf3b5, FileSoundChoose));
    JSR_AWAY(0xf3b8, 0x81f420);   /* FileEraseAsk */
    if (!Beq(cpu, 0xf3bb)) {
        /* Erase the file, count the rest and draw its empty picture. */
        GUEST_CALL(JsrBody(cpu, 0xf3bd, FileSoundAccept));
        LdaAbs(cpu, 0xf3c0, SAVE_MEMBER);
        GUEST_CALL(JslBody(cpu, 0xf3c3, 0x81, SaveFileErase));
        GUEST_CALL(JslBody(cpu, 0xf3c7, 0x81, SaveFilesCount));
        LdaAbs(cpu, 0xf3cb, SAVE_MEMBER);
        GUEST_CALL(JsrBody(cpu, 0xf3ce, MemberPictureExpand));
        /* Close up the lists of records, and start all pages of records at the top. */
        GUEST_CALL(JsrBody(cpu, 0xf3d1, FileMedalsRemoveAll));
        GUEST_CALL(JsrBody(cpu, 0xf3d4, RecordOrderCompact));
        LdaImm(cpu, 0xf3d7, 0);
        Tax(cpu, 0xf3da);
        do {
            StaAbsX(cpu, 0xf3db, RECORDS_TOP);
            StaAbsX(cpu, 0xf3de, RECORDS_CURSOR);
            Inx(cpu, 0xf3e1);
            Inx(cpu, 0xf3e2);
            CpxImm(cpu, 0xf3e3, 0x10);
        } while (Bcc(cpu, 0xf3e6));
        /* The menu again, with the row for a new file if none is left. */
        StzAbs(cpu, 0xf3e8, SAVE_MEMBER);
        LdaLong(cpu, 0xf3eb, FILE_COUNT);
        if (!Bne(cpu, 0xf3ef)) SetAbs(cpu, 0xf3f1, FILE_MENU_ROW, ROW_NEW_FILE);
        LdaImm(cpu, 0xf3f7, MAPS_MENU);
        JSR_AWAY(0xf3fa, 0x81ee32);   /* ScreenMapsUpload */
        GUEST_CALL(JsrBody(cpu, 0xf3fd, FileMenuColors));
        GUEST_CALL(QueueUpload(cpu, 0xf400, 0xcf56));
        JSL_AWAY(0xf407, 0x808f5b);
        JmpAbs(cpu, 0xf40b);
        return FileMenuRun(cpu);
    }
    /* No: the menu again. */
    GUEST_CALL(JsrBody(cpu, 0xf40e, FileMedalsRemoveAll));
    GUEST_CALL(JsrBody(cpu, 0xf411, FileSoundBack));
    LdaImm(cpu, 0xf414, MAPS_MENU);
    JSR_AWAY(0xf417, 0x81ee32);   /* ScreenMapsUpload */
    GUEST_CALL(JsrBody(cpu, 0xf41a, FileMenuColors));
    JmpAbs(cpu, 0xf41d);
    return FileMenuRun(cpu);
    }
}

/* $81:F420: Show the chosen file and ask whether to erase it. Left is yes, right is no, and
 * it starts with no. Return A not 0 to erase; B returns 0. */
static RecompReturn FileEraseAsk(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The list turns plain, and the file is drawn in the window with the question. */
    SetAbs(cpu, 0xf420, WINDOW_MAP, MAP_FILE_LIST);
    SetAbs(cpu, 0xf426, WINDOW_COLUMN, 3);
    SetAbs(cpu, 0xf42c, WINDOW_ROW, 9);
    SetAbs(cpu, 0xf432, WINDOW_RIGHT, 0x1c);
    SetAbs(cpu, 0xf438, WINDOW_BOTTOM, 0x18);
    GUEST_CALL(JsrBody(cpu, 0xf43e, WindowTextPlain));
    SetAbs(cpu, 0xf441, WINDOW_MAP, MAP_ERASE_FILE);
    SetAbs(cpu, 0xf447, WINDOW_ROW, 0xb);
    LdaAbs(cpu, 0xf44d, SAVE_MEMBER);
    StaAbs(cpu, 0xf450, FILE_LINE);
    GUEST_CALL(JsrBody(cpu, 0xf453, FileLineDraw));
    /* The cursor starts at no. */
    StzAbs(cpu, 0xf456, ERASE_ANSWER);
    LdaImm(cpu, 0xf459, MAPS_ERASE);
    JSR_AWAY(0xf45c, 0x81ee32);   /* ScreenMapsUpload */
    /* The lit medals of the file. */
    GUEST_CALL(CreateTask(cpu, 0xf45f, TASK_FILE_MEDALS));
    SetAbsY(cpu, 0xf466, TASK_WORD_C, 1);
    SetAbsY(cpu, 0xf46c, TASK_WORD_B, MEDALS_PLACE_ERASE);
    LdaAbs(cpu, 0xf472, SAVE_MEMBER);
    StaAbsY(cpu, 0xf475, TASK_WORD_A);
    LdxImm(cpu, 0xf478, 0xa);
    Tya(cpu, 0xf47b);
    StaAbsX(cpu, 0xf47c, MEDAL_TASKS);
    Bra(cpu, 0xf47f);
    goto at_f4bf;
    for (;;) {
        /* A: that is the answer. */
        LdaAbs(cpu, 0xf481, PAD_BUTTONS);
        Tay(cpu, 0xf484);
        AndImm(cpu, 0xf485, BUTTON_A);
        if (!Beq(cpu, 0xf488)) {
            LdaImm(cpu, 0xf48a, MEDALS_PLACE_ERASE);
            GUEST_CALL(JsrBody(cpu, 0xf48d, FileMedalsRemove));
            LdaAbs(cpu, 0xf490, ERASE_ANSWER);
            return Rts(cpu, 0xf493);
        }
        /* B: no. */
        Tya(cpu, 0xf494);
        AndImm(cpu, 0xf495, BUTTON_B);
        if (!Beq(cpu, 0xf498)) {
            LdaImm(cpu, 0xf49a, MEDALS_PLACE_ERASE);
            GUEST_CALL(JsrBody(cpu, 0xf49d, FileMedalsRemove));
            LdaImm(cpu, 0xf4a0, 0);
            return Rts(cpu, 0xf4a3);
        }
        /* Left: yes; right: no. */
        Tya(cpu, 0xf4a4);
        AndImm(cpu, 0xf4a5, PAD_LEFT);
        if (!Beq(cpu, 0xf4a8)) {
            GUEST_CALL(JsrBody(cpu, 0xf4aa, FileSoundCursor));
            SetAbs(cpu, 0xf4ad, ERASE_ANSWER, ANSWER_YES);
        }
        Tya(cpu, 0xf4b3);
        AndImm(cpu, 0xf4b4, PAD_RIGHT);
        if (!Beq(cpu, 0xf4b7)) {
            GUEST_CALL(JsrBody(cpu, 0xf4b9, FileSoundCursor));
            StzAbs(cpu, 0xf4bc, ERASE_ANSWER);
        }
    at_f4bf:
        /* Light the answer under the cursor. */
        LdxAbs(cpu, 0xf4bf, ERASE_ANSWER);
        LdaLongX(cpu, 0xf4c2, ANSWER_COLORS);
        Tax(cpu, 0xf4c6);
        LdyImm(cpu, 0xf4c7, 0x41);
        LdaImm(cpu, 0xf4ca, 0xc);
        GUEST_CALL(JslGuest(cpu, 0xf4cd, 0x8090c8));   /* KdcHlePaletteCopy */
        JSL_AWAY(0xf4d1, 0x808f5b);
        Bra(cpu, 0xf4d5);
    }
    }
}

/* $81:F547: Show the list and move the cursor, SAVE_MEMBER, until a file is accepted (carry
 * set) or B is pressed (carry clear). LIST_TO_ERASE is 1 if the choice is for erasing. An
 * empty file cannot be chosen, nor one for the extra courses that has not opened them. */
static RecompReturn FileListChoose(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Draw the list. */
    GUEST_CALL(JsrBody(cpu, 0xf547, FileListDraw));
    LdaImm(cpu, 0xf54a, MAPS_LIST_BACK);
    JSR_AWAY(0xf54d, 0x81ee32);   /* ScreenMapsUpload */
    JmpAbs(cpu, 0xf550);
    goto at_f5c0;
    for (;;) {
        /* A: test the file. */
        LdaAbs(cpu, 0xf553, PAD_BUTTONS);
        Tay(cpu, 0xf556);
        AndImm(cpu, 0xf557, BUTTON_A);
        if (!Beq(cpu, 0xf55a)) {
            LdaAbs(cpu, 0xf55c, SAVE_MEMBER);
            LdaWordTable(cpu, 0xf55f, SAVED_COURSE);
            CmpImm(cpu, 0xf565, NO_FILE);
            if (!Beq(cpu, 0xf568)) {
                /* To play the extra courses, the file must have reached them and have at
                 * least the second medal on all of the first eight. */
                LdyAbs(cpu, 0xf56a, LIST_TO_ERASE);
                if (!Bne(cpu, 0xf56d)) {
                    LdyAbs(cpu, 0xf56f, EXTRA_COURSES);
                    if (!Beq(cpu, 0xf572)) {
                        CmpImm(cpu, 0xf574, EXTRA_FIRST_COURSE);
                        if (Bcc(cpu, 0xf577)) goto at_f584;
                        GUEST_CALL(JslBody(cpu, 0xf579, 0x81, UnlocksOfFileInUse));
                        LdaAbs(cpu, 0xf57d, ONE_PLAYER_EXTRA_UNLOCKED);
                        if (Beq(cpu, 0xf580)) goto at_f584;
                    }
                }
                Sec(cpu, 0xf582);
                return Rts(cpu, 0xf583);
            }
        at_f584:
            /* Not possible. */
            GUEST_CALL(JsrBody(cpu, 0xf584, FileSoundRefuse));
        }
        /* B: leave the list. */
        Tya(cpu, 0xf587);
        AndImm(cpu, 0xf588, BUTTON_B);
        if (!Beq(cpu, 0xf58b)) {
            Clc(cpu, 0xf58d);
            return Rts(cpu, 0xf58e);
        }
        /* Up, around the end. */
        Tya(cpu, 0xf58f);
        AndImm(cpu, 0xf590, PAD_UP);
        if (!Beq(cpu, 0xf593)) {
            GUEST_CALL(JsrBody(cpu, 0xf595, FileSoundCursor));
            DecAbs(cpu, 0xf598, SAVE_MEMBER);
            if (!Bpl(cpu, 0xf59b)) {
                SetAbs(cpu, 0xf59d, SAVE_MEMBER, LAST_FILE);
                Bra(cpu, 0xf5a3);
            }
        } else {
            /* Down, around the end. */
            Tya(cpu, 0xf5a5);
            AndImm(cpu, 0xf5a6, PAD_DOWN);
            if (!Beq(cpu, 0xf5a9)) {
                GUEST_CALL(JsrBody(cpu, 0xf5ab, FileSoundCursor));
                IncAbs(cpu, 0xf5ae, SAVE_MEMBER);
                LdaAbs(cpu, 0xf5b1, SAVE_MEMBER);
                CmpImm(cpu, 0xf5b4, FILES);
                if (!Bcc(cpu, 0xf5b7)) {
                    StzAbs(cpu, 0xf5b9, SAVE_MEMBER);
                    Bra(cpu, 0xf5bc);
                }
            } else {
                Bra(cpu, 0xf5be);
                goto at_f627;
            }
        }
        for (;;) {
        at_f5c0:
            /* Light the medals of the file under the cursor only. */
            LdxImm(cpu, 0xf5c0, 8);
            do {
                LdyAbsX(cpu, 0xf5c3, MEDAL_TASKS);
                SetAbsY(cpu, 0xf5c6, TASK_WORD_C, 0);
                Dex(cpu, 0xf5cc);
                Dex(cpu, 0xf5cd);
            } while (Bpl(cpu, 0xf5ce));
            LdaAbs(cpu, 0xf5d0, SAVE_MEMBER);
            AslA(cpu, 0xf5d3);
            Tax(cpu, 0xf5d4);
            LdyAbsX(cpu, 0xf5d5, MEDAL_TASKS);
            SetAbsY(cpu, 0xf5d8, TASK_WORD_C, 1);
            /* The same for its line. */
            SetAbs(cpu, 0xf5de, WINDOW_MAP, MAP_FILE_LIST);
            SetAbs(cpu, 0xf5e4, WINDOW_COLUMN, 2);
            SetAbs(cpu, 0xf5ea, WINDOW_ROW, 9);
            SetAbs(cpu, 0xf5f0, WINDOW_RIGHT, 0x1d);
            SetAbs(cpu, 0xf5f6, WINDOW_BOTTOM, 0x18);
            GUEST_CALL(JsrBody(cpu, 0xf5fc, WindowTextPlain));
            /* Rows of that line. */
            LdaAbs(cpu, 0xf5ff, SAVE_MEMBER);
            LdaWordTable(cpu, 0xf602, LIST_LIGHT_TOPS);
            StaAbs(cpu, 0xf608, WINDOW_ROW);
            LdaLongX(cpu, 0xf60b, LIST_LIGHT_BOTTOMS);
            StaAbs(cpu, 0xf60f, WINDOW_BOTTOM);
            SetAbs(cpu, 0xf612, WINDOW_COLUMN, 2);
            SetAbs(cpu, 0xf618, WINDOW_RIGHT, 0x1d);
            GUEST_CALL(JsrBody(cpu, 0xf61e, WindowTextLight));
            LdaImm(cpu, 0xf621, MAPS_LIST);
            JSR_AWAY(0xf624, 0x81ee32);   /* ScreenMapsUpload */
        at_f627:
            /* While medals are being changed, draw the list again in every frame. */
            JSL_AWAY(0xf627, 0x808f5b);
            LdaAbs(cpu, 0xf62b, MEDAL_CHANGES_ON);
            if (Beq(cpu, 0xf62e)) break;
            GUEST_CALL(JsrBody(cpu, 0xf630, FileListDraw));
            JmpAbs(cpu, 0xf633);
        }
        JmpAbs(cpu, 0xf636);
    }
    }
}

/* $81:FA49: Second row of the menu: take the first empty file and draw its picture. If the
 * player keeps it, the file starts at course 0 and is played, or only appears in the menu if
 * Y was held. With five files nothing happens. */
static RecompReturn FileNew(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* All five are in use. */
    LdaLong(cpu, 0xfa49, FILE_COUNT);
    CmpImm(cpu, 0xfa4d, FILES);
    if (!Bcc(cpu, 0xfa50)) {
        JmpAbs(cpu, 0xfa52);
        return FileMenuRun(cpu);
    }
    /* The first empty file. */
    LdxImm(cpu, 0xfa55, 0);
    for (;;) {
        LdaLongX(cpu, 0xfa58, SAVED_COURSE);
        CmpImm(cpu, 0xfa5c, NO_FILE);
        if (Beq(cpu, 0xfa5f)) break;
        Inx(cpu, 0xfa61);
        Inx(cpu, 0xfa62);
        Bra(cpu, 0xfa63);
    }
    Txa(cpu, 0xfa65);
    LsrA(cpu, 0xfa66);
    StaAbs(cpu, 0xfa67, SAVE_MEMBER);
    /* An empty picture. */
    LdaAbs(cpu, 0xfa6a, SAVE_MEMBER);
    LdaWordTable(cpu, 0xfa6d, PICTURE_OFFSETS);
    Tax(cpu, 0xfa73);
    LdyImm(cpu, 0xfa74, 0x30);
    LdaImm(cpu, 0xfa77, 0);
    do {
        StaLongX(cpu, 0xfa7a, SAVED_PICTURE);
        Inx(cpu, 0xfa7e);
        Inx(cpu, 0xfa7f);
        Dey(cpu, 0xfa80);
    } while (Bne(cpu, 0xfa81));
    /* Let the player draw it. */
    StzAbs(cpu, 0xfa83, KEPT_AND_BACK);
    JSR_AWAY(0xfa86, 0x81ef8b);   /* ScreenSlideUp */
    JSR_AWAY(0xfa89, 0x81e0e1);   /* PictureEditor */
    if (!Bcs(cpu, 0xfa8c)) {
        LdaAbs(cpu, 0xfa8e, KEPT_AND_BACK);
        if (Beq(cpu, 0xfa91)) goto at_faca;
    }
    /* Start the file at course 0 with the next age and a checksum. */
    LdaAbs(cpu, 0xfa93, SAVE_MEMBER);
    AslA(cpu, 0xfa96);
    Tax(cpu, 0xfa97);
    LdaImm(cpu, 0xfa98, 0);
    StaLongX(cpu, 0xfa9b, SAVED_COURSE);
    LdaLong(cpu, 0xfa9f, NEXT_AGE);
    StaLongX(cpu, 0xfaa3, SAVED_AGE);
    IncA(cpu, 0xfaa7);
    StaLong(cpu, 0xfaa8, NEXT_AGE);
    Phx(cpu, 0xfaac);
    LdaAbs(cpu, 0xfaad, SAVE_MEMBER);
    GUEST_CALL(JslBody(cpu, 0xfab0, 0x81, SaveChecksum));
    Plx(cpu, 0xfab4);
    StaLongX(cpu, 0xfab5, SAVED_CHECKSUM);
    /* One more file. Play it, unless the player only wanted to keep it. */
    LdaLong(cpu, 0xfab9, FILE_COUNT);
    IncA(cpu, 0xfabd);
    StaLong(cpu, 0xfabe, FILE_COUNT);
    LdaAbs(cpu, 0xfac2, KEPT_AND_BACK);
    if (!Bne(cpu, 0xfac5)) {
        JmpAbs(cpu, 0xfac7);
        return FileScreenPlay(cpu);
    }
at_faca:
    /* Back to the menu. */
    JSR_AWAY(0xfaca, 0x81ef93);   /* ScreenSlideDown */
    JmpAbs(cpu, 0xfacd);
    return FileMenuRun(cpu);
    }
}

/* $81:FAD0: Move the cursor over the menu, FILE_MENU_ROW, until A is pressed. With the extra
 * courses it changes between the first and the last row. */
static RecompReturn FileMenuChoose(CpuState *cpu) {
    GUEST_RESUMABLE {
    Bra(cpu, 0xfad0);
    goto at_fb2d;
    for (;;) {
        /* With the extra courses, up and down change between rows 0 and 3. */
        LdaAbs(cpu, 0xfad2, PAD_BUTTONS);
        Tay(cpu, 0xfad5);
        LdxAbs(cpu, 0xfad6, EXTRA_COURSES);
        if (!Beq(cpu, 0xfad9)) {
            AndImm(cpu, 0xfadb, PAD_UP);
            if (!Beq(cpu, 0xfade)) {
                LdaAbs(cpu, 0xfae0, FILE_MENU_ROW);
                EorImm(cpu, 0xfae3, 3);
                StaAbs(cpu, 0xfae6, FILE_MENU_ROW);
                Bra(cpu, 0xfae9);
            } else {
                Tya(cpu, 0xfaeb);
                AndImm(cpu, 0xfaec, PAD_DOWN);
                if (Beq(cpu, 0xfaef)) goto at_fb11;
                LdaAbs(cpu, 0xfaf1, FILE_MENU_ROW);
                EorImm(cpu, 0xfaf4, 3);
                StaAbs(cpu, 0xfaf7, FILE_MENU_ROW);
                Bra(cpu, 0xfafa);
            }
        } else {
            /* Otherwise all four rows. */
            AndImm(cpu, 0xfafc, 0x800);
            if (!Beq(cpu, 0xfaff)) {
                DecAbs(cpu, 0xfb01, FILE_MENU_ROW);
                Bra(cpu, 0xfb04);
            } else {
                Tya(cpu, 0xfb06);
                AndImm(cpu, 0xfb07, PAD_DOWN);
                if (!Beq(cpu, 0xfb0a)) {
                    IncAbs(cpu, 0xfb0c, FILE_MENU_ROW);
                    Bra(cpu, 0xfb0f);
                } else {
                at_fb11:
                    /* A: this row. */
                    Tya(cpu, 0xfb11);
                    AndImm(cpu, 0xfb12, BUTTON_A);
                    if (!Beq(cpu, 0xfb15)) {
                        GUEST_CALL(JsrBody(cpu, 0xfb17, FileSoundChoose));
                        return Rts(cpu, 0xfb1a);
                    }
                    JmpAbs(cpu, 0xfb1b);
                    goto at_fb2d;
                }
            }
        }
        /* The cursor moved. */
        GUEST_CALL(JsrBody(cpu, 0xfb1e, FileSoundCursor));
        LdaAbs(cpu, 0xfb21, FILE_MENU_ROW);
        AndImm(cpu, 0xfb24, 3);
        StaAbs(cpu, 0xfb27, FILE_MENU_ROW);
        GUEST_CALL(JsrBody(cpu, 0xfb2a, FileMenuColors));
    at_fb2d:
        JSL_AWAY(0xfb2d, 0x808f5b);
        JmpAbs(cpu, 0xfb31);
    }
    }
}

/* $81:FB34: Upload the menu and color its rows. */
static RecompReturn FileMenuShow(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xfb34, MAPS_MENU);
    JSR_AWAY(0xfb37, 0x81ee32);   /* ScreenMapsUpload */
    return FileMenuColors(cpu);
    }
}

/* $81:FB3A: Give all rows of the menu plain colors and the chosen one lit colors. Without
 * any file, the cursor goes to the row for a new one. */
RecompReturn FileMenuColors(CpuState *cpu) {
    /* All rows plain. */
    GUEST_CALL(CopyPalette(cpu, 0xfb3a, 0xc, 0xf180, 0x51));
    GUEST_CALL(CopyPalette(cpu, 0xfb47, 0xc, 0xf18c, 0x61));
    /* Without a file only the row for a new one makes sense. */
    LdaLong(cpu, 0xfb54, FILE_COUNT);
    if (!Bne(cpu, 0xfb58)) SetAbs(cpu, 0xfb5a, FILE_MENU_ROW, ROW_NEW_FILE);
    /* Three lit colors for the chosen row. */
    LdaAbs(cpu, 0xfb60, FILE_MENU_ROW);
    LdaWordTable(cpu, 0xfb63, MENU_ROW_COLORS);
    Tay(cpu, 0xfb69);
    Txa(cpu, 0xfb6a);
    AddAbs(cpu, 0xfb6b, FILE_MENU_ROW);
    AslA(cpu, 0xfb6f);
    AdcImm(cpu, 0xfb70, MENU_ROW_LIT);
    Tax(cpu, 0xfb73);
    LdaImm(cpu, 0xfb74, 6);
    GUEST_CALL(JslGuest(cpu, 0xfb77, 0x8090c8));   /* KdcHlePaletteCopy */
    return Rts(cpu, 0xfb7b);
}

/* $81:FBF5: Before a game with one player: load and show the menu for the files, and run it.
 * Two players skip it. */
static RecompReturn FileScreen(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xfbf5, TWO_PLAYER);
    if (!Beq(cpu, 0xfbf8)) return Rtl(cpu, 0xfbfa);
    /* Build the screen. */
    GUEST_CALL(JslBody(cpu, 0xfbfb, 0x80, SceneReset));
    LdaImm(cpu, 0xfbff, 2);
    GUEST_CALL(JslBody(cpu, 0xfc02, 0x80, DisplayLayoutLoad));
    /* Load, show and run the menu. */
    JSR_AWAY(0xfc06, 0x81ed48);   /* FileScreenLoad */
    GUEST_CALL(JsrBody(cpu, 0xfc09, FileScreenLayers));
    JSR_AWAY(0xfc0c, 0x81fb34);   /* FileMenuShow */
    JSL_AWAY(0xfc0f, 0x808fc2);   /* ScreenFadeIn */
    return FileMenuRun(cpu);
    }
}

/* $81:FC13: Choose a row of the menu and continue at its routine; each comes back here or
 * ends in FileScreenPlay. */
static RecompReturn FileMenuRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Continue at the routine of the row. */
    JSR_AWAY(0xfc13, 0x81fad0);   /* FileMenuChoose */
    LdaAbs(cpu, 0xfc16, FILE_MENU_ROW);
    CmpImm(cpu, 0xfc19, 4);
    while (Bcs(cpu, 0xfc1c)) {}
    AslA(cpu, 0xfc1e);
    Tax(cpu, 0xfc1f);
    return JmpTableAway(cpu, 0xfc20, 0xfc23);
    }
}

/* $81:FC2B: End of the file screen: fade out, sort the records, with the reset buttons off
 * meanwhile, and load course and medals of the chosen file. */
static RecompReturn FileScreenPlay(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xfc2b, 0x808fd8);   /* ScreenFadeOut */
    /* A reset must not interrupt the sorting. */
    StzAbs(cpu, 0xfc2f, RESET_ALLOWED);
    GUEST_CALL(JslBody(cpu, 0xfc32, 0x81, RecordsSortSet));
    IncAbs(cpu, 0xfc36, RESET_ALLOWED);
    GUEST_CALL(JslBody(cpu, 0xfc39, 0x81, SaveCourseLoad));
    GUEST_CALL(JslBody(cpu, 0xfc3d, 0x81, SavedMedalsLoad));
    StzAbs(cpu, 0xfc41, NEW_MEDAL);
    return Rtl(cpu, 0xfc44);
    }
}

const KdcRoutine kdc_file_screen_routines[] = {
    { 0x81ea36, 0, 0, FileScreenTask, RESUMES(0xea55, 0xea61, 0xea75, 0xea89, 0xea9d, 0xeab1,
        0xeb32) },
    { 0x81eb7b, 2, 0, MedalChangesAllowed, NULL },
    { 0x81ed48, 2, 0, FileScreenLoad, RESUMES(0xed56, 0xed5d, 0xed64, 0xed6b, 0xed6e, 0xed78,
        0xed85, 0xed92, 0xed9f, 0xedaf, 0xedb6) },
    { 0x81f2d8, 3, 0, FilePlay, RESUMES(0xf2ea, 0xf2f8, 0xf309, 0xf30f, 0xf317, 0xf31a, 0xf382,
        0xf389) },
    { 0x81f38c, 0, 0, FileErase, RESUMES(0xf3a1, 0xf3af, 0xf3bb, 0xf3fd, 0xf40b, 0xf41a) },
    { 0x81f420, 2, 0, FileEraseAsk, RESUMES(0xf45f, 0xf4d5) },
    { 0x81f547, 2, 0, FileListChoose, RESUMES(0xf550, 0xf627, 0xf62b) },
    { 0x81fa49, 3, 0, FileNew, RESUMES(0xfa89, 0xfa8c, 0xfacd) },
    { 0x81fad0, 2, 0, FileMenuChoose, RESUMES(0xfb31) },
    { 0x81fb34, 2, 0, FileMenuShow, NULL },
    { 0x81fb3a, 2, 0, FileMenuColors, NULL },
    { 0x81fbf5, 3, 0, FileScreen, RESUMES(0xfc09, 0xfc0f) },
    { 0x81fc13, 0, 0, FileMenuRun, RESUMES(0xfc16) },
    { 0x81fc2b, 3, 0, FileScreenPlay, RESUMES(0xfc2f) },
};
const unsigned kdc_file_screen_routine_count =
    sizeof(kdc_file_screen_routines) / sizeof(kdc_file_screen_routines[0]);

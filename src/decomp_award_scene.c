/* The stage of the award ceremony after a course or a match, $83:BEFE-$83:C744.
 *
 * The scene loads the stage, starts the stars that bring the Kirbys
 * (src/decomp_award_ceremony.c) and waits until the last dance step makes AWARD_DANCE_STATE
 * negative. In the meantime a banner drops in, five groups of colors cycle, and the scores
 * appear with a flash when the winner lands. The dance select menu starts the same scene
 * with invented results.
 *
 * docs/dances.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, BG2_SCROLL_X = 0x8a, BG2_SCROLL_Y = 0x8c,
    TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c,
    TASK_WORD_H = 0x551c, TASK_WORD_I = 0x559c, TASK_WORD_E = 0x561c, TASK_WORD_F = 0x569c,
    TASK_WORD_J = 0x571c, TASK_LAYOUTS = 0x5e1c, CUP_SCENE_KIND = 0x691e,
    AWARD_DANCE_STATE = 0x698a, AWARD_COURSE = 0x698c, TOTAL_SCORE = 0xd7e0,
    TOTAL_SCORE_PLAYER_2 = 0xd7e2, MATCH_LEAD_WORD = 0xd7fc, SAVE_MEMBER = 0xeab7,
    MEDAL_KIND = 0xec3b, NEW_MEDAL = 0xec4b, BEST_TOTAL = 0xecb1, AWARD_SCORES_SHOWN = 0xecb7,
    DANCE_CHOSEN = 0xecb9, CUP_SCENE_STEP = 0xecc9, AWARD_STARS_BURST = 0xeccb,
    SAVED_RECORD_MEMBER = 0x700358, SAVED_RECORD_TOTAL = 0x700359, SAVED_RECORD_BEST = 0x701958,
    RECORD_COURSE_LONG = 0x81c394, RECORD_MEMBER_OFFSETS = 0x81c3b4,
    RECORD_RANK_OFFSETS = 0x81c3f4, GAME_RECORDS = 0x81cab7, GAME_RECORD_MEMBER = 0x81cad7,
    GAME_RECORD_TOTAL = 0x81cad8, MEMBER_PICTURES = 0x81cfc0, MENU_TOTALS = 0x83bf51,
    MENU_TOTALS_PLAYER_2 = 0x83bf54, AWARD_LEAD_UPLOADS = 0x83c1ca, BANNER_SHAKE_X = 0x83c32b,
    BANNER_SHAKE_Y = 0x83c333, BANNER_SHAKE_TIMES = 0x83c33b, WORD_TILE_PLACES = 0x83c60d,
    RESULT_WORDS = 0x83c631, RESULT_WORDS_PLAYER_2 = 0x83c634, DIGIT_TILES = 0x94ec9a,
    WORD_TILES = 0x94ed12,

    /* Values. */
    AWARD_LAYOUT = 8, TWO_PLAYER_DANCES = 8, NO_MEMBER = 0xa, BLANK_DIGIT = 0xa,
    FIRST_GAME_RECORD = 0x19, WORD_BYTES = 0x24, SOUND_BANNER_LANDS = 0x63, SCORE_MAX = 0x63,
    SCORE_LIMIT = 0x64, MUSIC_NONE = 0x7e, BANNER_FRAMES = 0x8a, TASK_AWARD_STAR = 0x8e,
    TASK_AWARD_BANNER = 0x90, TASK_AWARD_COLORS = 0x91, TASK_AWARD_DIGIT_FLASH = 0x93,
    SLEEP_LONG = 0x7fff,
};

static RecompReturn AwardScene(CpuState *cpu);
static RecompReturn AwardRecordLoad(CpuState *cpu);
static RecompReturn AwardColorsCopy(CpuState *cpu);
static RecompReturn AwardDigitDraw(CpuState *cpu);
static RecompReturn AwardWordDraw(CpuState *cpu);
static RecompReturn AwardNumberFlash(CpuState *cpu);

/* $83:BEFE: The dance chosen in the dance select menu: no save slot, no new medal, and
 * totals that agree with the chosen result. Then the scene as after a real course. */
static RecompReturn AwardSceneFromMenu(CpuState *cpu) {
    /* There is no result yet; the menu has set MATCH_LEAD and COURSE. */
    SetAbs(cpu, 0xbefe, 0xecb3, 0xffff);
    LdaAbs(cpu, 0xbf04, MATCH_LEAD);
    AslA(cpu, 0xbf07);
    StaAbs(cpu, 0xbf08, MATCH_LEAD_WORD);
    SetAbs(cpu, 0xbf0b, SAVE_MEMBER, NO_MEMBER);
    LdaAbs(cpu, 0xbf11, TWO_PLAYER);
    if (!Bne(cpu, 0xbf14)) {
        /* One player: a total of 1, and no new medal. */
        SetAbs(cpu, 0xbf16, TOTAL_SCORE, 1);
        SetAbs(cpu, 0xbf1c, NEW_MEDAL, 0);
        SetAbs(cpu, 0xbf22, MEDAL_KIND, 3);
        JmpAbs(cpu, 0xbf28);
        return AwardScene(cpu);
    }
    /* Two players: totals for the leader in MATCH_LEAD. */
    LdxAbs(cpu, 0xbf2b, MATCH_LEAD);
    LdaLongX(cpu, 0xbf2e, MENU_TOTALS);
    AndImm(cpu, 0xbf32, 0xff);
    StaAbs(cpu, 0xbf35, TOTAL_SCORE);
    LdaLongX(cpu, 0xbf38, MENU_TOTALS_PLAYER_2);
    AndImm(cpu, 0xbf3c, 0xff);
    StaAbs(cpu, 0xbf3f, TOTAL_SCORE_PLAYER_2);
    SetAbs(cpu, 0xbf42, NEW_MEDAL, 0);
    SetAbs(cpu, 0xbf48, MEDAL_KIND, 3);
    JmpAbs(cpu, 0xbf4e);
    return AwardScene(cpu);
}

/* $83:BF57: Show the ceremony for COURSE: load the stage and its uploads, create the tasks,
 * fade in, and return after the dance with the screen blank. For one player, the best record
 * and two pictures of members are on the stage as well. */
static RecompReturn AwardScene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* All four layers and the sprites on the main screen, without color math. */
    GUEST_CALL(JslGuest(cpu, 0xbf57, 0x80b5d6));   /* KdcHleSoundSilence */
    GUEST_CALL(JslBody(cpu, 0xbf5b, 0x80, SceneReset));
    LdaImm(cpu, 0xbf5f, AWARD_LAYOUT);
    GUEST_CALL(JslBody(cpu, 0xbf62, 0x80, DisplayLayoutLoad));
    Sep(cpu, 0xbf66, 0x20);
    LdaImm(cpu, 0xbf68, 0);
    StaLong(cpu, 0xbf6a, CGADSUB);
    StaLong(cpu, 0xbf6e, CGWSEL);
    StaLong(cpu, 0xbf72, TS);
    LdaImm(cpu, 0xbf76, 0x17);
    StaLong(cpu, 0xbf78, TM);
    Rep(cpu, 0xbf7c, 0x20);
    /* Palette, scenery and graphics of the stage. */
    LdaImm(cpu, 0xbf7e, 0xd);
    JSL_AWAY(0xbf81, 0x80d2fe);   /* PaletteLoad */
    LdaImm(cpu, 0xbf85, 6);
    JSL_AWAY(0xbf88, 0x80cc81);   /* ReloadScenery */
    LdaImm(cpu, 0xbf8c, 0);
    JSL_AWAY(0xbf8f, 0x80ce45);   /* GraphicsLoad */
    LdaImm(cpu, 0xbf93, 0x92);
    LdxImm(cpu, 0xbf96, 0xf7c1);
    JSL_AWAY(0xbf99, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xbf9d, 0xc20c));
    LdaImm(cpu, 0xbfa4, 0x91);
    LdxImm(cpu, 0xbfa7, 0xb388);
    JSL_AWAY(0xbfaa, 0x80ca9c);   /* GraphicsDecode */
    /* One player: the pictures of the record's member and of the current one. */
    LdaAbs(cpu, 0xbfae, TWO_PLAYER);
    if (!Bne(cpu, 0xbfb1)) {
        GUEST_CALL(JsrBody(cpu, 0xbfb3, AwardRecordLoad));
    }
    GUEST_CALL(QueueUpload(cpu, 0xbfb6, 0xc182));
    /* The tilemaps of the stage; the one with the scores differs for two players. */
    LdaImm(cpu, 0xbfbd, 0x94);
    LdxImm(cpu, 0xbfc0, 0xd66b);
    LdyImm(cpu, 0xbfc3, 0x39da);
    JSL_AWAY(0xbfc6, 0x809f18);   /* KdcHleCourseStreamDecode */
    GUEST_CALL(QueueUpload(cpu, 0xbfca, 0xc18b));
    LdaImm(cpu, 0xbfd1, 0xc194);
    LdxAbs(cpu, 0xbfd4, TWO_PLAYER);
    if (!Beq(cpu, 0xbfd7)) LdaImm(cpu, 0xbfd9, 0xc19d);
    GUEST_CALL(JslGuest(cpu, 0xbfdc, 0x808696));   /* KdcHleUploadListQueue */
    /* The graphics of the banner, and the uploads for the leader. */
    LdaImm(cpu, 0xbfe0, 0x90);
    LdxImm(cpu, 0xbfe3, 0xccca);
    JSL_AWAY(0xbfe6, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xbfea, 0xc1b9));
    SetAbs(cpu, 0xbff1, BG2_SCROLL_X, 0x100);
    StaAbs(cpu, 0xbff7, BG2_SCROLL_Y);
    LdxAbs(cpu, 0xbffa, MATCH_LEAD_WORD);
    LdaLongX(cpu, 0xbffd, AWARD_LEAD_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xc001, 0x808696));   /* KdcHleUploadListQueue */
    /* The last tiles. Both layers start one screen away. */
    LdaImm(cpu, 0xc005, 0x94);
    LdxImm(cpu, 0xc008, 0xd805);
    JSL_AWAY(0xc00b, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xc00f, 0xc1a6));
    StzAbs(cpu, 0xc016, BG_SCROLL_X);
    SetAbs(cpu, 0xc019, BG_SCROLL_Y, 0x100);
    GUEST_CALL(QueueUpload(cpu, 0xc01f, 0xc1eb));
    /* No music yet: AwardMusicStart plays it with the dance. */
    GUEST_CALL(PlayMusic(cpu, 0xc026, MUSIC_NONE));
    GUEST_CALL(CreateTask(cpu, 0xc02d, TASK_AWARD_COLORS));
    SetAbs(cpu, 0xc034, CUP_SCENE_KIND, 3);
    StzAbs(cpu, 0xc03a, CUP_SCENE_STEP);
    StzAbs(cpu, 0xc03d, AWARD_STARS_BURST);
    StzAbs(cpu, 0xc040, AWARD_SCORES_SHOWN);
    /* Dance number: 0-7 by course for one player, 8-11 for two, as a word offset. */
    LdaImm(cpu, 0xc043, 0);
    LdxAbs(cpu, 0xc046, TWO_PLAYER);
    if (!Beq(cpu, 0xc049)) LdaImm(cpu, 0xc04b, TWO_PLAYER_DANCES);
    StaDp(cpu, 0xc04e, 0xb0);
    LdaAbs(cpu, 0xc050, COURSE);
    AndImm(cpu, 0xc053, 7);
    AddDp(cpu, 0xc056, 0xb0);
    AslA(cpu, 0xc059);
    StaAbs(cpu, 0xc05a, AWARD_COURSE);
    /* A star at the left for player 1, and at the right for player 2. */
    LdaAbs(cpu, 0xc05d, TWO_PLAYER);
    if (!Bne(cpu, 0xc060)) {
        GUEST_CALL(CreateScreenTask(cpu, 0xc062, TASK_AWARD_STAR, 0x30, 0xff));
        SetAbsY(cpu, 0xc06f, TASK_WORD_B, 0);
        Bra(cpu, 0xc075);
    } else {
        GUEST_CALL(CreateScreenTask(cpu, 0xc077, TASK_AWARD_STAR, 0x30, 0xff));
        SetAbsY(cpu, 0xc084, TASK_WORD_B, 0);
        GUEST_CALL(CreateScreenTask(cpu, 0xc08a, TASK_AWARD_STAR, 0xd0, 0xff));
        SetAbsY(cpu, 0xc097, TASK_WORD_B, 1);
    }
    GUEST_CALL(CreateTask(cpu, 0xc09d, TASK_AWARD_BANNER));
    JSL_AWAY(0xc0a4, 0x808fc2);   /* ScreenFadeIn */
    do {
        /* The last step of the dance makes the state negative. */
        JSL_AWAY(0xc0a8, 0x808f5b);
        LdaAbs(cpu, 0xc0ac, AWARD_DANCE_STATE);
    } while (Bpl(cpu, 0xc0af));
    JSL_AWAY(0xc0b1, 0x808fd8);   /* ScreenFadeOut */
    return Rtl(cpu, 0xc0b5);
    }
}

/* $83:C0B6: One player: put the course's best total in BEST_TOTAL and decode the pictures of
 * the record's member and of the current one to $7F:0100 and $7F:0200. A record number from
 * $19 is one of the game's own records. */
static RecompReturn AwardRecordLoad(CpuState *cpu) {
    /* From the menu: a best total of 1 and the pictures without a member. */
    LdaAbs(cpu, 0xc0b6, DANCE_CHOSEN);
    if (!Beq(cpu, 0xc0b9)) {
        SetAbs(cpu, 0xc0bb, BEST_TOTAL, 1);
        SetAbs(cpu, 0xc0c1, SAVE_MEMBER, NO_MEMBER);
        JmpAbs(cpu, 0xc0c7);
    } else {
        /* Who holds the best record of this course? */
        LdxAbs(cpu, 0xc0ca, COURSE_WORD);
        LdaLongX(cpu, 0xc0cd, RECORD_RANK_OFFSETS);
        Tax(cpu, 0xc0d1);
        LdaLongX(cpu, 0xc0d2, SAVED_RECORD_BEST);
        AndImm(cpu, 0xc0d6, 0xff);
        StaDp(cpu, 0xc0d9, 0xb6);
        CmpImm(cpu, 0xc0db, FIRST_GAME_RECORD);
        if (!Bcc(cpu, 0xc0de)) {
            /* A record of the game itself, from the ROM. */
            LdxAbs(cpu, 0xc0e0, COURSE_WORD);
            LdaLongX(cpu, 0xc0e3, GAME_RECORDS);
            SubImm(cpu, 0xc0e7, 0xcad7);
            Tax(cpu, 0xc0eb);
            LdaLongX(cpu, 0xc0ec, GAME_RECORD_TOTAL);
            StaAbs(cpu, 0xc0f0, BEST_TOTAL);
            LdaDp(cpu, 0xc0f3, 0xb6);
            LdaLongX(cpu, 0xc0f5, GAME_RECORD_MEMBER);
            AndImm(cpu, 0xc0f9, 0xff);
            Bra(cpu, 0xc0fc);
        } else {
            /* A record in the save memory: course offset plus the member's offset. */
            LdxAbs(cpu, 0xc0fe, COURSE_WORD);
            LdaLongX(cpu, 0xc101, RECORD_COURSE_LONG);
            StaDp(cpu, 0xc105, 0xb0);
            LdaDp(cpu, 0xc107, 0xb6);
            LdaWordTable(cpu, 0xc109, RECORD_MEMBER_OFFSETS);
            AddDp(cpu, 0xc10f, 0xb0);
            Tax(cpu, 0xc112);
            LdaLongX(cpu, 0xc113, SAVED_RECORD_TOTAL);
            StaAbs(cpu, 0xc117, BEST_TOTAL);
            LdaLongX(cpu, 0xc11a, SAVED_RECORD_MEMBER);
            AndImm(cpu, 0xc11e, 0xff);
        }
    }
    /* Decode the picture of the record's member and copy it to $7F:0100. */
    Pha(cpu, 0xc121);
    GUEST_CALL(JslBody(cpu, 0xc122, 0x81, MemberPicturePointers));
    LdaImm(cpu, 0xc126, 2);
    LdxImm(cpu, 0xc129, 1);
    LdyImm(cpu, 0xc12c, 2);
    GUEST_CALL(JslBody(cpu, 0xc12f, 0x81, PictureExpand));
    Pla(cpu, 0xc133);
    LdaWordTable(cpu, 0xc134, MEMBER_PICTURES);
    StaDp(cpu, 0xc13a, 0x20);
    SetDp(cpu, 0xc13c, 0x22, 0x7e);
    SetDp(cpu, 0xc141, 0x24, 0x100);
    SetDp(cpu, 0xc146, 0x26, 0x7f);
    GUEST_CALL(JslBody(cpu, 0xc14b, 0x81, PictureToFourColors));
    /* The same for the current member, to $7F:0200. */
    LdaAbs(cpu, 0xc14f, SAVE_MEMBER);
    GUEST_CALL(JslBody(cpu, 0xc152, 0x81, MemberPicturePointers));
    LdaImm(cpu, 0xc156, 2);
    LdxImm(cpu, 0xc159, 1);
    LdyImm(cpu, 0xc15c, 2);
    GUEST_CALL(JslBody(cpu, 0xc15f, 0x81, PictureExpand));
    LdaAbs(cpu, 0xc163, SAVE_MEMBER);
    LdaWordTable(cpu, 0xc166, MEMBER_PICTURES);
    StaDp(cpu, 0xc16c, 0x20);
    SetDp(cpu, 0xc16e, 0x22, 0x7e);
    SetDp(cpu, 0xc173, 0x24, 0x200);
    SetDp(cpu, 0xc178, 0x26, 0x7f);
    GUEST_CALL(JslBody(cpu, 0xc17d, 0x81, PictureToFourColors));
    return Rts(cpu, 0xc181);
}

/* $83:C225: Task $90: slide a background layer into the screen by BG_SCROLL_Y, slower and
 * slower for 138 frames, then let it shake. */
static RecompReturn AwardBannerTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The layer starts $100 lines away; 16.8 speed in TASK_WORD_B, starting at 3.5 lines a
     * frame. */
    SetAbsY(cpu, 0xc225, TASK_WORD_H, 0x8c);
    StzAbsX(cpu, 0xc22b, TASK_WORD_C);
    SetAbsX(cpu, 0xc22e, TASK_WORD_D, 0x100);
    StaAbs(cpu, 0xc234, BG_SCROLL_Y);
    SetTaskUpdate(cpu, 0xc237, 0x83c2bb);   /* AwardBannerSprites */
    SetAbsY(cpu, 0xc243, TASK_WORD_B, 0x37b);
    SetAbsY(cpu, 0xc249, TASK_WORD_A, BANNER_FRAMES);
    do {
        /* Slow down by 6/256 and move the layer. */
        LdaAbsY(cpu, 0xc24f, TASK_WORD_B);
        AddImm(cpu, 0xc252, 0xfffa);
        StaAbsY(cpu, 0xc256, TASK_WORD_B);
        LdaAbsY(cpu, 0xc259, TASK_WORD_B);
        AndImm(cpu, 0xc25c, 0xff);
        Xba(cpu, 0xc25f);
        StaDp(cpu, 0xc260, 0xb2);
        LdaAbsY(cpu, 0xc262, TASK_WORD_B);
        AndImm(cpu, 0xc265, 0xff00);
        Xba(cpu, 0xc268);
        StaDp(cpu, 0xc269, 0xb4);
        LdaAbsY(cpu, 0xc26b, TASK_WORD_C);
        SubDp(cpu, 0xc26e, 0xb2);
        StaAbsY(cpu, 0xc271, TASK_WORD_C);
        LdaAbsY(cpu, 0xc274, TASK_WORD_D);
        SbcDp(cpu, 0xc277, 0xb4);
        StaAbsY(cpu, 0xc279, TASK_WORD_D);
        StaAbs(cpu, 0xc27c, BG_SCROLL_Y);
        SLEEP(0xc27f, 0);
        DecAbsX(cpu, 0xc286, TASK_WORD_A);
    } while (Bne(cpu, 0xc289));
    /* In place: the draw routine shakes the other layer from now on. */
    SetAbs(cpu, 0xc28b, BG_SCROLL_Y, 0);
    SetAbsX(cpu, 0xc291, TASK_WORD_I, 0xffff);
    StaAbsX(cpu, 0xc297, TASK_WORD_E);
    SetTaskDraw(cpu, 0xc29a, 0x83c2f0);   /* AwardBannerShake */
    LdyDp(cpu, 0xc2a6, DP_TASK);
    SetAbsY(cpu, 0xc2a8, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xc2ae, 0x83c2a6);
    return Rtl(cpu, 0xc2ba);
    }
}

/* $83:C2BB: Update of the task until it lands and after: draw two sprites that move with the
 * layer. */
static RecompReturn AwardBannerSprites(CpuState *cpu) {
    SetDp(cpu, 0xc2bb, 0xc2, 0x38);
    SetDp(cpu, 0xc2c0, 0xc0, 0xcd57);
    LdaAbsY(cpu, 0xc2c5, TASK_WORD_H);
    SubAbs(cpu, 0xc2c8, BG_SCROLL_Y);
    Tay(cpu, 0xc2cc);
    LdaImm(cpu, 0xc2cd, 9);
    GUEST_CALL(JslGuest(cpu, 0xc2d0, 0x808b09));   /* KdcSpriteQueueEnqueue */
    LdyDp(cpu, 0xc2d4, DP_TASK);
    SetDp(cpu, 0xc2d6, 0xc2, 0xc8);
    SetDp(cpu, 0xc2db, 0xc0, 0xcd84);
    LdaAbsY(cpu, 0xc2e0, TASK_WORD_H);
    SubAbs(cpu, 0xc2e3, BG_SCROLL_Y);
    Tay(cpu, 0xc2e7);
    LdaImm(cpu, 0xc2e8, 9);
    GUEST_CALL(JslGuest(cpu, 0xc2eb, 0x808b09));   /* KdcSpriteQueueEnqueue */
    return Rtl(cpu, 0xc2ef);
}

/* $83:C2F0: Play the sound of the landing once and take the offsets of the other layer from
 * the tables until the time in the table is zero. */
static RecompReturn AwardBannerShake(CpuState *cpu) {
    LdaAbsY(cpu, 0xc2f0, TASK_WORD_I);
    if (!Bpl(cpu, 0xc2f3)) {
        GUEST_CALL(PlaySound(cpu, 0xc2f5, SOUND_BANNER_LANDS));
        LdyDp(cpu, 0xc2fc, DP_TASK);
        Tyx(cpu, 0xc2fe);
    }
    DecAbsX(cpu, 0xc2ff, TASK_WORD_E);
    if (!Bpl(cpu, 0xc302)) {
        IncAbsX(cpu, 0xc304, TASK_WORD_I);
        LdaAbsY(cpu, 0xc307, TASK_WORD_I);
        LdaWordTable(cpu, 0xc30a, BANNER_SHAKE_X);
        StaAbs(cpu, 0xc310, BG2_SCROLL_X);
        LdaLongX(cpu, 0xc313, BANNER_SHAKE_Y);
        StaAbs(cpu, 0xc317, BG2_SCROLL_Y);
        LdaLongX(cpu, 0xc31a, BANNER_SHAKE_TIMES);
        DecA(cpu, 0xc31e);
        StaAbsY(cpu, 0xc31f, TASK_WORD_E);
        if (!Bpl(cpu, 0xc322)) SetAbsY(cpu, 0xc324, TASK_DRAW_PC, 0);
    }
    return Rtl(cpu, 0xc32a);
}

/* $83:C343: Task $91: start the five color cycles and sleep; AwardColorsCycle does the work. */
static RecompReturn AwardColorsTask(CpuState *cpu) {
    SetAbsY(cpu, 0xc343, TASK_WORD_B, 0xffff);
    for (unsigned i = 0; i < 9; ++i)
        StaAbsY(cpu, (uint16_t)(0xc349 + 3 * i), (uint16_t)(TASK_WORD_A + 128 * i));
    SetTaskUpdate(cpu, 0xc364, 0x83c385);   /* AwardColorsCycle */
    LdyDp(cpu, 0xc370, DP_TASK);
    SetAbsY(cpu, 0xc372, TASK_DELAY, SLEEP_LONG);
    SetTaskResume(cpu, 0xc378, 0x83c370);
    return Rtl(cpu, 0xc384);
}

/* $83:C385: Update: step five color cycles. Each has a counter and a step in the task, a
 * table of times that ends with zero, a table of color addresses, and a word with the size
 * and the first color. The fifth has its own tables for two players. */
static RecompReturn AwardColorsCycle(CpuState *cpu) {
    /* Cycle 1, four steps. */
    DecAbsX(cpu, 0xc385, TASK_WORD_B);
    if (!Bpl(cpu, 0xc388)) {
        LdaAbsY(cpu, 0xc38a, TASK_WORD_A);
        IncA(cpu, 0xc38d);
        do {
            StaAbsY(cpu, 0xc38e, TASK_WORD_A);
            /* A time of zero starts the table again. */
            LdaWordTable(cpu, 0xc391, 0x83c474);
        } while (Beq(cpu, 0xc397));
        StaAbsY(cpu, 0xc399, TASK_WORD_B);
        LdaLongX(cpu, 0xc39c, 0x83c47e);
        Tax(cpu, 0xc3a0);
        LdaLong(cpu, 0xc3a1, 0x83c472);
        GUEST_CALL(JsrBody(cpu, 0xc3a5, AwardColorsCopy));
    }
    /* Cycle 2, eight steps. */
    DecAbsX(cpu, 0xc3a8, TASK_WORD_C);
    if (!Bpl(cpu, 0xc3ab)) {
        LdaAbsY(cpu, 0xc3ad, TASK_WORD_D);
        IncA(cpu, 0xc3b0);
        do {
            StaAbsY(cpu, 0xc3b1, TASK_WORD_D);
            LdaWordTable(cpu, 0xc3b4, 0x83c488);
        } while (Beq(cpu, 0xc3ba));
        StaAbsY(cpu, 0xc3bc, TASK_WORD_C);
        LdaLongX(cpu, 0xc3bf, 0x83c49a);
        Tax(cpu, 0xc3c3);
        LdaLong(cpu, 0xc3c4, 0x83c486);
        GUEST_CALL(JsrBody(cpu, 0xc3c8, AwardColorsCopy));
    }
    /* Cycle 3, fourteen steps. */
    DecAbsX(cpu, 0xc3cb, TASK_WORD_H);
    if (!Bpl(cpu, 0xc3ce)) {
        LdaAbsY(cpu, 0xc3d0, TASK_WORD_I);
        IncA(cpu, 0xc3d3);
        do {
            StaAbsY(cpu, 0xc3d4, TASK_WORD_I);
            LdaWordTable(cpu, 0xc3d7, 0x83c4ac);
        } while (Beq(cpu, 0xc3dd));
        StaAbsY(cpu, 0xc3df, TASK_WORD_H);
        LdaLongX(cpu, 0xc3e2, 0x83c4ca);
        Tax(cpu, 0xc3e6);
        LdaLong(cpu, 0xc3e7, 0x83c4aa);
        GUEST_CALL(JsrBody(cpu, 0xc3eb, AwardColorsCopy));
    }
    /* Cycle 4, three steps. */
    DecAbsX(cpu, 0xc3ee, TASK_WORD_E);
    if (!Bpl(cpu, 0xc3f1)) {
        LdaAbsY(cpu, 0xc3f3, TASK_WORD_F);
        IncA(cpu, 0xc3f6);
        do {
            StaAbsY(cpu, 0xc3f7, TASK_WORD_F);
            LdaWordTable(cpu, 0xc3fa, 0x83c4e8);
        } while (Beq(cpu, 0xc400));
        StaAbsY(cpu, 0xc402, TASK_WORD_E);
        LdaLongX(cpu, 0xc405, 0x83c4f0);
        Tax(cpu, 0xc409);
        LdaLong(cpu, 0xc40a, 0x83c4e6);
        GUEST_CALL(JsrBody(cpu, 0xc40e, AwardColorsCopy));
    }
    /* Cycle 5 for one player, a slow one. */
    LdaAbs(cpu, 0xc411, TWO_PLAYER);
    if (!Bne(cpu, 0xc414)) {
        DecAbsX(cpu, 0xc416, TASK_WORD_J);
        if (!Bpl(cpu, 0xc419)) {
            LdaAbsY(cpu, 0xc41b, 0x579c);
            IncA(cpu, 0xc41e);
            do {
                StaAbsY(cpu, 0xc41f, 0x579c);
                LdaWordTable(cpu, 0xc422, 0x83c4f8);
            } while (Beq(cpu, 0xc428));
            StaAbsY(cpu, 0xc42a, TASK_WORD_J);
            LdaLongX(cpu, 0xc42d, 0x83c512);
            Tax(cpu, 0xc431);
            LdaLong(cpu, 0xc432, 0x83c4f6);
            GUEST_CALL(JsrBody(cpu, 0xc436, AwardColorsCopy));
        }
        return Rtl(cpu, 0xc439);
    }
    /* Cycle 5 for two players. */
    DecAbsX(cpu, 0xc43a, TASK_WORD_J);
    if (!Bpl(cpu, 0xc43d)) {
        LdaAbsY(cpu, 0xc43f, 0x579c);
        IncA(cpu, 0xc442);
        do {
            StaAbsY(cpu, 0xc443, 0x579c);
            LdaWordTable(cpu, 0xc446, 0x83c52c);
        } while (Beq(cpu, 0xc44c));
        StaAbsY(cpu, 0xc44e, TASK_WORD_J);
        LdaLongX(cpu, 0xc451, 0x83c53c);
        Tax(cpu, 0xc455);
        LdaLong(cpu, 0xc456, 0x83c52a);
        GUEST_CALL(JsrBody(cpu, 0xc45a, AwardColorsCopy));
    }
    return Rtl(cpu, 0xc45d);
}

/* $83:C45E: A = size in bytes (low) and first color (high), X = address of the colors in the
 * ROM. Returns X = Y = the current task. */
static RecompReturn AwardColorsCopy(CpuState *cpu) {
    StaDp(cpu, 0xc45e, 0xb6);
    AndImm(cpu, 0xc460, 0xff00);
    Xba(cpu, 0xc463);
    Tay(cpu, 0xc464);
    LdaDp(cpu, 0xc465, 0xb6);
    AndImm(cpu, 0xc467, 0xff);
    GUEST_CALL(JslGuest(cpu, 0xc46a, 0x8090c8));   /* KdcHlePaletteCopy */
    LdyDp(cpu, 0xc46e, DP_TASK);
    Tyx(cpu, 0xc470);
    return Rts(cpu, 0xc471);
}

/* $83:C54A: A = number, X = palette bits, Y = address of the last digit in the tilemap copy.
 * Draw three digits from right to left, without leading zeros. */
static RecompReturn AwardNumberDraw(CpuState *cpu) {
    StxDp(cpu, 0xc54a, 0xb6);
    Phy(cpu, 0xc54c);
    GUEST_CALL(JslBody(cpu, 0xc54d, 0x83, NumberToDigits));
    GUEST_CALL(JslBody(cpu, 0xc551, 0x83, NumberBlankZeros));
    Ply(cpu, 0xc555);
    /* Ones, tens, hundreds. */
    LdaDp(cpu, 0xc556, 0x44);
    GUEST_CALL(JsrBody(cpu, 0xc558, AwardDigitDraw));
    LdaDp(cpu, 0xc55b, 0x43);
    GUEST_CALL(JsrBody(cpu, 0xc55d, AwardDigitDraw));
    LdaDp(cpu, 0xc560, 0x42);
    GUEST_CALL(JsrBody(cpu, 0xc562, AwardDigitDraw));
    return Rts(cpu, 0xc565);
}

/* $83:C566: A = digit ($A = blank), Y = address, $B6 = palette bits. Draw two by three tiles
 * and move Y four bytes to the left. */
static RecompReturn AwardDigitDraw(CpuState *cpu) {
    AndImm(cpu, 0xc566, 0xff);
    CmpImm(cpu, 0xc569, BLANK_DIGIT);
    if (!Beq(cpu, 0xc56c)) {
        /* Three rows of two tiles, with the palette of the caller. */
        AslA(cpu, 0xc56e);
        LdaWordTable(cpu, 0xc56f, DIGIT_TILES);
        AndImm(cpu, 0xc575, 0xe3ff);
        OraDp(cpu, 0xc578, 0xb6);
        StaAbsY(cpu, 0xc57a, 0x00);
        LdaLongX(cpu, 0xc57d, 0x94ec9c);
        AndImm(cpu, 0xc581, 0xe3ff);
        OraDp(cpu, 0xc584, 0xb6);
        StaAbsY(cpu, 0xc586, 0x02);
        LdaLongX(cpu, 0xc589, 0x94ecc2);
        AndImm(cpu, 0xc58d, 0xe3ff);
        OraDp(cpu, 0xc590, 0xb6);
        StaAbsY(cpu, 0xc592, 0x40);
        LdaLongX(cpu, 0xc595, 0x94ecc4);
        AndImm(cpu, 0xc599, 0xe3ff);
        OraDp(cpu, 0xc59c, 0xb6);
        StaAbsY(cpu, 0xc59e, 0x42);
        LdaLongX(cpu, 0xc5a1, 0x94ecea);
        AndImm(cpu, 0xc5a5, 0xe3ff);
        OraDp(cpu, 0xc5a8, 0xb6);
        StaAbsY(cpu, 0xc5aa, 0x80);
        LdaLongX(cpu, 0xc5ad, 0x94ecec);
        AndImm(cpu, 0xc5b1, 0xe3ff);
        OraDp(cpu, 0xc5b4, 0xb6);
        StaAbsY(cpu, 0xc5b6, 0x82);
    }
    for (unsigned i = 0; i < 4; ++i)
        Dey(cpu, (uint16_t)(0xc5b9 + i));
    return Rts(cpu, 0xc5bd);
}

/* $83:C5BE: Two players: draw the result word of each player for MATCH_LEAD. */
static RecompReturn AwardResultWordsDraw(CpuState *cpu) {
    LdxAbs(cpu, 0xc5be, MATCH_LEAD);
    LdaLongX(cpu, 0xc5c1, RESULT_WORDS);
    LdyImm(cpu, 0xc5c5, 0x442a);
    GUEST_CALL(JsrBody(cpu, 0xc5c8, AwardWordDraw));
    LdxAbs(cpu, 0xc5cb, MATCH_LEAD);
    LdaLongX(cpu, 0xc5ce, RESULT_WORDS_PLAYER_2);
    LdyImm(cpu, 0xc5d2, 0x443e);
    GUEST_CALL(JsrBody(cpu, 0xc5d5, AwardWordDraw));
    return Rts(cpu, 0xc5d8);
}

/* $83:C5D9: A = word (0-2), Y = address in the tilemap copy. Draw its 18 tiles at the
 * offsets of the table at $83:C60D. 0 is the winner's word, 1 the loser's, 2 the one of a
 * tie. */
static RecompReturn AwardWordDraw(CpuState *cpu) {
    StyDp(cpu, 0xc5d9, 0xbc);
    LdyImm(cpu, 0xc5db, 0x7e);
    StyDp(cpu, 0xc5de, 0xbe);
    AndImm(cpu, 0xc5e0, 0xff);
    /* X = word * 36, two bytes for each of its 18 tiles. */
    AslA(cpu, 0xc5e3);
    StaDp(cpu, 0xc5e4, 0xb0);
    AslA(cpu, 0xc5e6);
    AslA(cpu, 0xc5e7);
    AslA(cpu, 0xc5e8);
    AddDp(cpu, 0xc5e9, 0xb0);
    AslA(cpu, 0xc5ec);
    Tax(cpu, 0xc5ed);
    StzDp(cpu, 0xc5ee, 0xba);
    do {
        /* The place of the tile, then the tile. */
        Phx(cpu, 0xc5f0);
        LdxDp(cpu, 0xc5f1, 0xba);
        LdaLongX(cpu, 0xc5f3, WORD_TILE_PLACES);
        Tay(cpu, 0xc5f7);
        Plx(cpu, 0xc5f8);
        LdaLongX(cpu, 0xc5f9, WORD_TILES);
        StaDpLongY(cpu, 0xc5fd, 0xbc);
        Inx(cpu, 0xc5ff);
        Inx(cpu, 0xc600);
        LdaDp(cpu, 0xc601, 0xba);
        IncA(cpu, 0xc603);
        IncA(cpu, 0xc604);
        StaDp(cpu, 0xc605, 0xba);
        CmpImm(cpu, 0xc607, WORD_BYTES);
    } while (Bcc(cpu, 0xc60a));
    return Rts(cpu, 0xc60c);
}

/* $83:C637: Task $92, created when a Kirby lands: draw the scores and result words into the
 * tilemap copy, flash at every digit, upload after four frames, and end. */
static RecompReturn AwardScoresTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xc637, TWO_PLAYER);
    if (!Bne(cpu, 0xc63a)) {
        /* One player: the best total above and the player's total below. */
        LdaAbs(cpu, 0xc63c, BEST_TOTAL);
        LdxImm(cpu, 0xc63f, 0x1000);
        LdyImm(cpu, 0xc642, 0x3f8c);
        GUEST_CALL(JsrBody(cpu, 0xc645, AwardNumberDraw));
        LdaAbs(cpu, 0xc648, TOTAL_SCORE);
        LdxImm(cpu, 0xc64b, 0x1400);
        LdyImm(cpu, 0xc64e, 0x408c);
        GUEST_CALL(JsrBody(cpu, 0xc651, AwardNumberDraw));
        /* A flash at each of their digits. */
        SetDp(cpu, 0xc654, 0xbc, 0xd0);
        SetDp(cpu, 0xc659, 0xbe, 0x1b);
        LdaAbs(cpu, 0xc65e, BEST_TOTAL);
        LdxImm(cpu, 0xc661, 3);
        GUEST_CALL(JsrBody(cpu, 0xc664, AwardNumberFlash));
        SetDp(cpu, 0xc667, 0xbc, 0xd0);
        SetDp(cpu, 0xc66c, 0xbe, 0x3b);
        LdaAbs(cpu, 0xc671, TOTAL_SCORE);
        LdxImm(cpu, 0xc674, 3);
        GUEST_CALL(JsrBody(cpu, 0xc677, AwardNumberFlash));
        Bra(cpu, 0xc67a);
    } else {
        /* Two players: both totals, at most 99, and the words. */
        LdaAbs(cpu, 0xc67c, TOTAL_SCORE);
        CmpImm(cpu, 0xc67f, SCORE_LIMIT);
        if (!Bcc(cpu, 0xc682)) LdaImm(cpu, 0xc684, SCORE_MAX);
        LdxImm(cpu, 0xc687, 0x1000);
        LdyImm(cpu, 0xc68a, 0x4330);
        GUEST_CALL(JsrBody(cpu, 0xc68d, AwardNumberDraw));
        LdaAbs(cpu, 0xc690, TOTAL_SCORE_PLAYER_2);
        CmpImm(cpu, 0xc693, SCORE_LIMIT);
        if (!Bcc(cpu, 0xc696)) LdaImm(cpu, 0xc698, SCORE_MAX);
        LdxImm(cpu, 0xc69b, 0x1400);
        LdyImm(cpu, 0xc69e, 0x4344);
        GUEST_CALL(JsrBody(cpu, 0xc6a1, AwardNumberDraw));
        GUEST_CALL(JsrBody(cpu, 0xc6a4, AwardResultWordsDraw));
        /* A flash at each of their digits. */
        SetDp(cpu, 0xc6a7, 0xbc, 0x60);
        SetDp(cpu, 0xc6ac, 0xbe, 0x33);
        LdaAbs(cpu, 0xc6b1, TOTAL_SCORE);
        LdxImm(cpu, 0xc6b4, 2);
        GUEST_CALL(JsrBody(cpu, 0xc6b7, AwardNumberFlash));
        SetDp(cpu, 0xc6ba, 0xbc, 0xb0);
        SetDp(cpu, 0xc6bf, 0xbe, 0x33);
        LdaAbs(cpu, 0xc6c4, TOTAL_SCORE_PLAYER_2);
        LdxImm(cpu, 0xc6c7, 2);
        GUEST_CALL(JsrBody(cpu, 0xc6ca, AwardNumberFlash));
    }
    /* The digits appear in the middle of the flash. */
    SLEEP(0xc6cd, 3);
    LdaImm(cpu, 0xc6d4, 0xc194);
    LdxAbs(cpu, 0xc6d7, TWO_PLAYER);
    if (!Beq(cpu, 0xc6da)) LdaImm(cpu, 0xc6dc, 0xc19d);
    GUEST_CALL(JslGuest(cpu, 0xc6df, 0x808696));   /* KdcHleUploadListQueue */
    LdyDp(cpu, 0xc6e3, DP_TASK);
    JmpLong(cpu, 0xc6e5, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $83:C6E9: A = number, X = count of digits, $BC and $BE = place of the last digit. Create a
 * flash task for each digit that is not blank, 16 pixels apart. */
static RecompReturn AwardNumberFlash(CpuState *cpu) {
    StxDp(cpu, 0xc6e9, 0xb6);
    GUEST_CALL(JslBody(cpu, 0xc6eb, 0x83, NumberToDigits));
    GUEST_CALL(JslBody(cpu, 0xc6ef, 0x83, NumberBlankZeros));
    /* From the last digit to the left. */
    LdxImm(cpu, 0xc6f3, 4);
    do {
        Phx(cpu, 0xc6f6);
        LdaDpX(cpu, 0xc6f7, 0x40);
        AndImm(cpu, 0xc6f9, 0xff);
        CmpImm(cpu, 0xc6fc, BLANK_DIGIT);
        if (!Beq(cpu, 0xc6ff)) {
            LdxDp(cpu, 0xc701, 0xbc);
            LdyDp(cpu, 0xc703, 0xbe);
            LdaImm(cpu, 0xc705, TASK_AWARD_DIGIT_FLASH);
            GUEST_CALL(JslGuest(cpu, 0xc708, 0x80e526));   /* KdcHleTaskCreateScreen */
        }
        LdaDp(cpu, 0xc70c, 0xbc);
        SubImm(cpu, 0xc70e, 0x10);
        StaDp(cpu, 0xc712, 0xbc);
        Plx(cpu, 0xc714);
        Dex(cpu, 0xc715);
        DecDp(cpu, 0xc716, 0xb6);
    } while (Bne(cpu, 0xc718));
    return Rts(cpu, 0xc71a);
}

/* $83:C71B: Task $93: a flash of two pictures, two frames each. */
static RecompReturn AwardDigitFlashTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xc71b, TASK_SPRITE_BUCKET, 9);
    SetAbsY(cpu, 0xc721, TASK_LAYOUTS, 0xf0fd);
    SetAbsY(cpu, 0xc727, TASK_ANIMATION, 0);
    SLEEP(0xc72d, 1);
    IncTask(cpu, 0xc734, TASK_ANIMATION);
    SLEEP(0xc738, 1);
    LdyDp(cpu, 0xc73f, DP_TASK);
    JmpLong(cpu, 0xc741, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

const KdcRoutine kdc_award_scene_routines[] = {
    { 0x83befe, 3, 0, AwardSceneFromMenu, NULL },
    { 0x83bf57, 3, 0, AwardScene, RESUMES(0xbf85, 0xbf8c, 0xbf93, 0xbf9d, 0xbfae, 0xbfca, 0xbfea,
        0xc00f, 0xc0a8, 0xc0ac, 0xc0b5) },
    { 0x83c0b6, 2, 0, AwardRecordLoad, NULL },
    { 0x83c225, 3, 0, AwardBannerTask, RESUMES(0xc286) },
    { 0x83c2bb, 3, 0, AwardBannerSprites, NULL },
    { 0x83c2f0, 3, 0, AwardBannerShake, NULL },
    { 0x83c343, 3, 0, AwardColorsTask, NULL },
    { 0x83c385, 3, 0, AwardColorsCycle, NULL },
    { 0x83c45e, 2, 0, AwardColorsCopy, NULL },
    { 0x83c54a, 2, 0, AwardNumberDraw, NULL },
    { 0x83c566, 2, 0, AwardDigitDraw, NULL },
    { 0x83c5be, 2, 0, AwardResultWordsDraw, NULL },
    { 0x83c5d9, 2, 0, AwardWordDraw, NULL },
    { 0x83c637, 3, 0, AwardScoresTask, RESUMES(0xc6d4) },
    { 0x83c6e9, 2, 0, AwardNumberFlash, NULL },
    { 0x83c71b, 3, 0, AwardDigitFlashTask, RESUMES(0xc734, 0xc73f) },
};
const unsigned kdc_award_scene_routine_count =
    sizeof(kdc_award_scene_routines) / sizeof(kdc_award_scene_routines[0]);

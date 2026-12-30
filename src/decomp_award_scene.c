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
    DECODED_SCORE_LAYER = 0x39da, RECORD_MEMBER_OFFSETS = 0x81c3b4, MENU_TOTALS = 0x83bf51,
    MENU_TOTALS_PLAYER_2 = 0x83bf54, AWARD_LEAD_UPLOADS = 0x83c1ca, BANNER_SHAKE_X = 0x83c32b,
    BANNER_SHAKE_Y = 0x83c333, BANNER_SHAKE_TIMES = 0x83c33b, WORD_TILE_PLACES = 0x83c60d,
    RESULT_WORDS = 0x83c631, RESULT_WORDS_PLAYER_2 = 0x83c634, DIGIT_TILES = 0x94ec9a,
    WORD_TILES = 0x94ed12,

    /* Color cycles: where the colors go (size and first color), the frames of each step, and
     * the colors of each step. The fifth has other colors for two players. */
    CYCLE_1_TARGET = 0x83c472, CYCLE_1_TIMES = 0x83c474, CYCLE_1_COLORS = 0x83c47e,
    CYCLE_2_TARGET = 0x83c486, CYCLE_2_TIMES = 0x83c488, CYCLE_2_COLORS = 0x83c49a,
    CYCLE_3_TARGET = 0x83c4aa, CYCLE_3_TIMES = 0x83c4ac, CYCLE_3_COLORS = 0x83c4ca,
    CYCLE_4_TARGET = 0x83c4e6, CYCLE_4_TIMES = 0x83c4e8, CYCLE_4_COLORS = 0x83c4f0,
    CYCLE_5_TARGET = 0x83c4f6, CYCLE_5_TIMES = 0x83c4f8, CYCLE_5_COLORS = 0x83c512,
    CYCLE_5_TARGET_MATCH = 0x83c52a, CYCLE_5_TIMES_MATCH = 0x83c52c,
    CYCLE_5_COLORS_MATCH = 0x83c53c,

    /* Compressed streams, and the lists that upload them. Background 1 is the banner, 3 the
     * scores, and 2 the layer that the landing of the banner shakes. */
    STAGE_SPRITES = 0xf7c1, STAGE_SPRITES_LIST = 0xc20c, MORE_SPRITES_LIST = 0xc1eb,
    SCORE_LAYER_TILES = 0xb388, SCORE_LAYER_TILES_LIST = 0xc182,
    SCORE_LAYER_MAP = 0xd66b, SCORE_LAYER_MAP_LIST = 0xc18b,
    SCORES_ONE_PLAYER_LIST = 0xc194, SCORES_TWO_PLAYERS_LIST = 0xc19d,
    BANNER_MAP = 0xd805, BANNER_MAP_LIST = 0xc1a6, BG2_MAPS = 0xccca, BG2_MAP_LIST = 0xc1b9,

    /* Places in the decoded tilemaps of the scores: of the last digit, and of the words. */
    BEST_TOTAL_PLACE = 0x3f8c, TOTAL_PLACE = 0x408c, MATCH_TOTAL_PLACE = 0x4330,
    MATCH_TOTAL_PLACE_PLAYER_2 = 0x4344, RESULT_WORD_PLACE = 0x442a,
    RESULT_WORD_PLACE_PLAYER_2 = 0x443e,

    /* Places of the two members' pictures among the tiles of the score layer. */
    RECORD_MEMBER_TILES = 0x100, MEMBER_TILES = 0x200,

    /* Direct page. */
    PICTURE_SOURCE = 0x20, PICTURE_SOURCE_BANK = 0x22, PICTURE_TARGET = 0x24,
    PICTURE_TARGET_BANK = 0x26,
    NUMBER_DIGITS = 0x40,           /* five bytes, made by NumberToDigits; the ones are last */
    PALETTE_BITS = 0xb6,            /* for AwardDigitDraw */
    FLASH_X = 0xbc, FLASH_Y = 0xbe, /* for AwardNumberFlash */
    DP_LAYOUT = 0xc0, DP_SCREEN_X = 0xc2,

    /* Values. */
    AWARD_LAYOUT = 8, TWO_PLAYER_DANCES = 8, NO_MEMBER = 0xa, BLANK_DIGIT = 0xa,
    FIRST_GAME_RECORD = 0x19, WORD_BYTES = 0x24, SOUND_BANNER_LANDS = 0x63, SCORE_MAX = 0x63,
    SCORE_LIMIT = 0x64, MUSIC_NONE = 0x7e, BANNER_FRAMES = 0x8a, TASK_AWARD_STAR = 0x8e,
    TASK_AWARD_BANNER = 0x90, TASK_AWARD_COLORS = 0x91, TASK_AWARD_DIGIT_FLASH = 0x93,
    SLEEP_LONG = 0x7fff, BANNER_SPRITE_LEFT = 0xcd57, BANNER_SPRITE_RIGHT = 0xcd84,
    PALETTE_BITS_OFF = 0xe3ff, LAYOUTS_DIGIT_FLASH = 0xf0fd,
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
        SetAbs(cpu, 0xbf1c, COURSE_NEWS, 0);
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
    SetAbs(cpu, 0xbf42, COURSE_NEWS, 0);
    SetAbs(cpu, 0xbf48, MEDAL_KIND, 3);
    JmpAbs(cpu, 0xbf4e);
    return AwardScene(cpu);
}

/* $83:BF57: Show the ceremony for COURSE: load the stage and its uploads, create the tasks,
 * fade in, and return after the dance with the screen blank. For one player, the best record
 * and two pictures of members are on the stage as well. */
static RecompReturn AwardScene(CpuState *cpu) {
    enum { FIRST_DANCE = 0xb0, STAR_PLAYER = TASK_WORD_B };
    GUEST_RESUMABLE {
    /* All four layers and the sprites on the main screen, without color math. */
    GUEST_CALL(JslGuest(cpu, 0xbf57, AT(KdcHleSoundSilence)));
    GUEST_CALL(JslBody(cpu, 0xbf5b, SceneReset));
    LdaImm(cpu, 0xbf5f, AWARD_LAYOUT);
    GUEST_CALL(JslBody(cpu, 0xbf62, DisplayLayoutLoad));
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
    JSL_AWAY(0xbf81, AT(PaletteLoad));
    LdaImm(cpu, 0xbf85, 6);
    JSL_AWAY(0xbf88, AT(ReloadScenery));
    LdaImm(cpu, 0xbf8c, 0);
    JSL_AWAY(0xbf8f, AT(GraphicsLoad));
    LdaImm(cpu, 0xbf93, 0x92);
    LdxImm(cpu, 0xbf96, STAGE_SPRITES);
    JSL_AWAY(0xbf99, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xbf9d, STAGE_SPRITES_LIST));
    LdaImm(cpu, 0xbfa4, 0x91);
    LdxImm(cpu, 0xbfa7, SCORE_LAYER_TILES);
    JSL_AWAY(0xbfaa, AT(GraphicsDecode));
    /* One player: the pictures of the record's member and of the current one. */
    LdaAbs(cpu, 0xbfae, TWO_PLAYER);
    if (!Bne(cpu, 0xbfb1)) {
        GUEST_CALL(JsrBody(cpu, 0xbfb3, AwardRecordLoad));
    }
    GUEST_CALL(QueueUpload(cpu, 0xbfb6, SCORE_LAYER_TILES_LIST));
    /* The tilemap of the scores; its upper part differs for two players. */
    LdaImm(cpu, 0xbfbd, 0x94);
    LdxImm(cpu, 0xbfc0, SCORE_LAYER_MAP);
    LdyImm(cpu, 0xbfc3, DECODED_SCORE_LAYER);
    JSL_AWAY(0xbfc6, AT(KdcHleCourseStreamDecode));
    GUEST_CALL(QueueUpload(cpu, 0xbfca, SCORE_LAYER_MAP_LIST));
    LdaImm(cpu, 0xbfd1, SCORES_ONE_PLAYER_LIST);
    LdxAbs(cpu, 0xbfd4, TWO_PLAYER);
    if (!Beq(cpu, 0xbfd7)) LdaImm(cpu, 0xbfd9, SCORES_TWO_PLAYERS_LIST);
    GUEST_CALL(JslGuest(cpu, 0xbfdc, AT(KdcHleUploadListQueue)));
    /* Background 2: one screen for all, and two for the leader. It starts at an empty one. */
    LdaImm(cpu, 0xbfe0, 0x90);
    LdxImm(cpu, 0xbfe3, BG2_MAPS);
    JSL_AWAY(0xbfe6, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xbfea, BG2_MAP_LIST));
    SetAbs(cpu, 0xbff1, BG2_SCROLL_X, 0x100);
    StaAbs(cpu, 0xbff7, BG2_SCROLL_Y);
    LdxAbs(cpu, 0xbffa, MATCH_LEAD_WORD);
    LdaLongX(cpu, 0xbffd, AWARD_LEAD_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xc001, AT(KdcHleUploadListQueue)));
    /* The banner starts one screen away as well. The last tiles. */
    LdaImm(cpu, 0xc005, 0x94);
    LdxImm(cpu, 0xc008, BANNER_MAP);
    JSL_AWAY(0xc00b, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xc00f, BANNER_MAP_LIST));
    StzAbs(cpu, 0xc016, BG_SCROLL_X);
    SetAbs(cpu, 0xc019, BG_SCROLL_Y, 0x100);
    GUEST_CALL(QueueUpload(cpu, 0xc01f, MORE_SPRITES_LIST));
    /* No music yet: AwardMusicStart plays it with the dance. */
    GUEST_CALL(PlayMusic(cpu, 0xc026, MUSIC_NONE));
    GUEST_CALL(CreateTask(cpu, 0xc02d, TASK_AWARD_COLORS));
    SetAbs(cpu, 0xc034, CUP_SCENE_KIND, 3);
    StzAbs(cpu, 0xc03a, CUP_SCENE_STEP);
    StzAbs(cpu, 0xc03d, STAR_GONE);
    StzAbs(cpu, 0xc040, AWARD_SCORES_SHOWN);
    /* Dance number: 0-7 by course for one player, 8-11 for two, as a word offset. */
    LdaImm(cpu, 0xc043, 0);
    LdxAbs(cpu, 0xc046, TWO_PLAYER);
    if (!Beq(cpu, 0xc049)) LdaImm(cpu, 0xc04b, TWO_PLAYER_DANCES);
    StaDp(cpu, 0xc04e, FIRST_DANCE);
    LdaAbs(cpu, 0xc050, COURSE);
    AndImm(cpu, 0xc053, 7);
    AddDp(cpu, 0xc056, FIRST_DANCE);
    AslA(cpu, 0xc059);
    StaAbs(cpu, 0xc05a, AWARD_COURSE);
    /* A star at the left for player 1, and at the right for player 2. */
    LdaAbs(cpu, 0xc05d, TWO_PLAYER);
    if (!Bne(cpu, 0xc060)) {
        GUEST_CALL(CreateScreenTask(cpu, 0xc062, TASK_AWARD_STAR, 0x30, 0xff));
        SetAbsY(cpu, 0xc06f, STAR_PLAYER, 0);
        Bra(cpu, 0xc075);
    } else {
        GUEST_CALL(CreateScreenTask(cpu, 0xc077, TASK_AWARD_STAR, 0x30, 0xff));
        SetAbsY(cpu, 0xc084, STAR_PLAYER, 0);
        GUEST_CALL(CreateScreenTask(cpu, 0xc08a, TASK_AWARD_STAR, 0xd0, 0xff));
        SetAbsY(cpu, 0xc097, STAR_PLAYER, 1);
    }
    GUEST_CALL(CreateTask(cpu, 0xc09d, TASK_AWARD_BANNER));
    JSL_AWAY(0xc0a4, AT(ScreenFadeIn));
    do {
        /* The last step of the dance makes the state negative. */
        JSL_AWAY(0xc0a8, AT(KdcFlowFrameStep));
        LdaAbs(cpu, 0xc0ac, AWARD_DANCE_STATE);
    } while (Bpl(cpu, 0xc0af));
    JSL_AWAY(0xc0b1, AT(ScreenFadeOut));
    return Rtl(cpu, 0xc0b5);
    }
}

/* $83:C0B6: One player: put the course's best total in BEST_TOTAL and decode the pictures of
 * the record's member and of the current one among the tiles of the score layer. A record number
 * from $19 is one of the game's own records. */
static RecompReturn AwardRecordLoad(CpuState *cpu) {
    enum { RECORD = 0xb6, COURSE_RECORDS = 0xb0 };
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
        StaDp(cpu, 0xc0d9, RECORD);
        CmpImm(cpu, 0xc0db, FIRST_GAME_RECORD);
        if (!Bcc(cpu, 0xc0de)) {
            /* A record of the game itself, from the ROM. */
            LdxAbs(cpu, 0xc0e0, COURSE_WORD);
            LdaLongX(cpu, 0xc0e3, ROM_RECORDS);
            SubImm(cpu, 0xc0e7, (uint16_t)GAME_RECORD_MEMBER);
            Tax(cpu, 0xc0eb);
            LdaLongX(cpu, 0xc0ec, GAME_RECORD_TOTAL);
            StaAbs(cpu, 0xc0f0, BEST_TOTAL);
            LdaDp(cpu, 0xc0f3, RECORD);
            LdaLongX(cpu, 0xc0f5, GAME_RECORD_MEMBER);
            AndImm(cpu, 0xc0f9, 0xff);
            Bra(cpu, 0xc0fc);
        } else {
            /* A record in the save memory: course offset plus the member's offset. */
            LdxAbs(cpu, 0xc0fe, COURSE_WORD);
            LdaLongX(cpu, 0xc101, COURSE_RECORD_OFFSETS);
            StaDp(cpu, 0xc105, COURSE_RECORDS);
            LdaDp(cpu, 0xc107, RECORD);
            LdaWordTable(cpu, 0xc109, RECORD_MEMBER_OFFSETS);
            AddDp(cpu, 0xc10f, COURSE_RECORDS);
            Tax(cpu, 0xc112);
            LdaLongX(cpu, 0xc113, SAVED_RECORD_TOTAL);
            StaAbs(cpu, 0xc117, BEST_TOTAL);
            LdaLongX(cpu, 0xc11a, SAVED_RECORD_MEMBER);
            AndImm(cpu, 0xc11e, 0xff);
        }
    }
    /* Decode the picture of the record's member and put it among the tiles. */
    Pha(cpu, 0xc121);
    GUEST_CALL(JslBody(cpu, 0xc122, MemberPicturePointers));
    LdaImm(cpu, 0xc126, 2);
    LdxImm(cpu, 0xc129, 1);
    LdyImm(cpu, 0xc12c, 2);
    GUEST_CALL(JslBody(cpu, 0xc12f, PictureExpand));
    Pla(cpu, 0xc133);
    LdaWordTable(cpu, 0xc134, MEMBER_PICTURES);
    StaDp(cpu, 0xc13a, PICTURE_SOURCE);
    SetDp(cpu, 0xc13c, PICTURE_SOURCE_BANK, 0x7e);
    SetDp(cpu, 0xc141, PICTURE_TARGET, RECORD_MEMBER_TILES);
    SetDp(cpu, 0xc146, PICTURE_TARGET_BANK, 0x7f);
    GUEST_CALL(JslBody(cpu, 0xc14b, PictureToFourColors));
    /* The same for the current member. */
    LdaAbs(cpu, 0xc14f, SAVE_MEMBER);
    GUEST_CALL(JslBody(cpu, 0xc152, MemberPicturePointers));
    LdaImm(cpu, 0xc156, 2);
    LdxImm(cpu, 0xc159, 1);
    LdyImm(cpu, 0xc15c, 2);
    GUEST_CALL(JslBody(cpu, 0xc15f, PictureExpand));
    LdaAbs(cpu, 0xc163, SAVE_MEMBER);
    LdaWordTable(cpu, 0xc166, MEMBER_PICTURES);
    StaDp(cpu, 0xc16c, PICTURE_SOURCE);
    SetDp(cpu, 0xc16e, PICTURE_SOURCE_BANK, 0x7e);
    SetDp(cpu, 0xc173, PICTURE_TARGET, MEMBER_TILES);
    SetDp(cpu, 0xc178, PICTURE_TARGET_BANK, 0x7f);
    GUEST_CALL(JslBody(cpu, 0xc17d, PictureToFourColors));
    return Rts(cpu, 0xc181);
}

/* Words of the banner. */
enum {
    BANNER_SPRITES_Y = TASK_WORD_H, BANNER_PLACE = TASK_WORD_D, BANNER_PLACE_FRACTION = TASK_WORD_C,
    BANNER_SPEED = TASK_WORD_B,     /* 8 binary places */
    BANNER_FRAMES_LEFT = TASK_WORD_A, SHAKE_STEP = TASK_WORD_I, SHAKE_FRAMES = TASK_WORD_E,
};

/* $83:C225: Task $90: slide a background layer into the screen by BG_SCROLL_Y, slower and
 * slower for 138 frames, then let it shake. */
static RecompReturn AwardBannerTask(CpuState *cpu) {
    enum { SPEED_FRACTION = 0xb2, SPEED = 0xb4 };
    GUEST_RESUMABLE {
    /* The layer starts $100 lines away and starts at 3.5 lines a frame. */
    SetAbsY(cpu, 0xc225, BANNER_SPRITES_Y, 0x8c);
    StzAbsX(cpu, 0xc22b, BANNER_PLACE_FRACTION);
    SetAbsX(cpu, 0xc22e, BANNER_PLACE, 0x100);
    StaAbs(cpu, 0xc234, BG_SCROLL_Y);
    SetTaskUpdate(cpu, 0xc237, AT(AwardBannerSprites));
    SetAbsY(cpu, 0xc243, BANNER_SPEED, 0x37b);
    SetAbsY(cpu, 0xc249, BANNER_FRAMES_LEFT, BANNER_FRAMES);
    do {
        /* Slow down by 6/256 and move the layer. */
        LdaAbsY(cpu, 0xc24f, BANNER_SPEED);
        AddImm(cpu, 0xc252, 0xfffa);
        StaAbsY(cpu, 0xc256, BANNER_SPEED);
        LdaAbsY(cpu, 0xc259, BANNER_SPEED);
        AndImm(cpu, 0xc25c, 0xff);
        Xba(cpu, 0xc25f);
        StaDp(cpu, 0xc260, SPEED_FRACTION);
        LdaAbsY(cpu, 0xc262, BANNER_SPEED);
        AndImm(cpu, 0xc265, 0xff00);
        Xba(cpu, 0xc268);
        StaDp(cpu, 0xc269, SPEED);
        LdaAbsY(cpu, 0xc26b, BANNER_PLACE_FRACTION);
        SubDp(cpu, 0xc26e, SPEED_FRACTION);
        StaAbsY(cpu, 0xc271, BANNER_PLACE_FRACTION);
        LdaAbsY(cpu, 0xc274, BANNER_PLACE);
        SbcDp(cpu, 0xc277, SPEED);
        StaAbsY(cpu, 0xc279, BANNER_PLACE);
        StaAbs(cpu, 0xc27c, BG_SCROLL_Y);
        SLEEP(0xc27f, 0);
        DecAbsX(cpu, 0xc286, BANNER_FRAMES_LEFT);
    } while (Bne(cpu, 0xc289));
    /* In place: the draw routine shakes the other layer from now on. */
    SetAbs(cpu, 0xc28b, BG_SCROLL_Y, 0);
    SetAbsX(cpu, 0xc291, SHAKE_STEP, 0xffff);
    StaAbsX(cpu, 0xc297, SHAKE_FRAMES);
    SetTaskDraw(cpu, 0xc29a, AT(AwardBannerShake));
    LdyDp(cpu, 0xc2a6, DP_TASK);
    SetAbsY(cpu, 0xc2a8, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0xc2ae, AwardBannerTask);
    return Rtl(cpu, 0xc2ba);
    }
}

/* $83:C2BB: Update of the task until it lands and after: draw two sprites that move with the
 * layer. */
static RecompReturn AwardBannerSprites(CpuState *cpu) {
    SetDp(cpu, 0xc2bb, DP_SCREEN_X, 0x38);
    SetDp(cpu, 0xc2c0, DP_LAYOUT, BANNER_SPRITE_LEFT);
    LdaAbsY(cpu, 0xc2c5, BANNER_SPRITES_Y);
    SubAbs(cpu, 0xc2c8, BG_SCROLL_Y);
    Tay(cpu, 0xc2cc);
    LdaImm(cpu, 0xc2cd, 9);
    GUEST_CALL(JslGuest(cpu, 0xc2d0, AT(KdcSpriteQueueEnqueue)));
    LdyDp(cpu, 0xc2d4, DP_TASK);
    SetDp(cpu, 0xc2d6, DP_SCREEN_X, 0xc8);
    SetDp(cpu, 0xc2db, DP_LAYOUT, BANNER_SPRITE_RIGHT);
    LdaAbsY(cpu, 0xc2e0, BANNER_SPRITES_Y);
    SubAbs(cpu, 0xc2e3, BG_SCROLL_Y);
    Tay(cpu, 0xc2e7);
    LdaImm(cpu, 0xc2e8, 9);
    GUEST_CALL(JslGuest(cpu, 0xc2eb, AT(KdcSpriteQueueEnqueue)));
    return Rtl(cpu, 0xc2ef);
}

/* $83:C2F0: Play the sound of the landing once and take the offsets of the other layer from
 * the tables until the time in the table is zero. */
static RecompReturn AwardBannerShake(CpuState *cpu) {
    LdaAbsY(cpu, 0xc2f0, SHAKE_STEP);
    if (!Bpl(cpu, 0xc2f3)) {
        GUEST_CALL(PlaySound(cpu, 0xc2f5, SOUND_BANNER_LANDS));
        LdyDp(cpu, 0xc2fc, DP_TASK);
        Tyx(cpu, 0xc2fe);
    }
    DecAbsX(cpu, 0xc2ff, SHAKE_FRAMES);
    if (!Bpl(cpu, 0xc302)) {
        IncAbsX(cpu, 0xc304, SHAKE_STEP);
        LdaAbsY(cpu, 0xc307, SHAKE_STEP);
        LdaWordTable(cpu, 0xc30a, BANNER_SHAKE_X);
        StaAbs(cpu, 0xc310, BG2_SCROLL_X);
        LdaLongX(cpu, 0xc313, BANNER_SHAKE_Y);
        StaAbs(cpu, 0xc317, BG2_SCROLL_Y);
        LdaLongX(cpu, 0xc31a, BANNER_SHAKE_TIMES);
        DecA(cpu, 0xc31e);
        StaAbsY(cpu, 0xc31f, SHAKE_FRAMES);
        if (!Bpl(cpu, 0xc322)) SetAbsY(cpu, 0xc324, TASK_DRAW_PC, 0);
    }
    return Rtl(cpu, 0xc32a);
}

/* $83:C343: Task $91: start the five color cycles and sleep; AwardColorsCycle does the work. */
static RecompReturn AwardColorsTask(CpuState *cpu) {
    SetAbsY(cpu, 0xc343, TASK_WORD_B, 0xffff);
    for (unsigned i = 0; i < 9; ++i)
        StaAbsY(cpu, (uint16_t)(0xc349 + 3 * i), (uint16_t)(TASK_WORD_A + 128 * i));
    SetTaskUpdate(cpu, 0xc364, AT(AwardColorsCycle));
    LdyDp(cpu, 0xc370, DP_TASK);
    SetAbsY(cpu, 0xc372, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0xc378, AwardColorsTask);
    return Rtl(cpu, 0xc384);
}

/* Words of the color task: the frames left and the step of each cycle. */
enum {
    CYCLE_1_FRAMES = TASK_WORD_B, CYCLE_1_STEP = TASK_WORD_A, CYCLE_2_FRAMES = TASK_WORD_C,
    CYCLE_2_STEP = TASK_WORD_D, CYCLE_3_FRAMES = TASK_WORD_H, CYCLE_3_STEP = TASK_WORD_I,
    CYCLE_4_FRAMES = TASK_WORD_E, CYCLE_4_STEP = TASK_WORD_F, CYCLE_5_FRAMES = TASK_WORD_J,
    CYCLE_5_STEP = TASK_WORD_G,
};

/* $83:C385: Update: step five color cycles. Each has a counter and a step in the task, a
 * table of times that ends with zero, a table of color addresses, and a word with the size
 * and the first color. The fifth has its own tables for two players. */
static RecompReturn AwardColorsCycle(CpuState *cpu) {
    /* Cycle 1, four steps. */
    DecAbsX(cpu, 0xc385, CYCLE_1_FRAMES);
    if (!Bpl(cpu, 0xc388)) {
        LdaAbsY(cpu, 0xc38a, CYCLE_1_STEP);
        IncA(cpu, 0xc38d);
        do {
            StaAbsY(cpu, 0xc38e, CYCLE_1_STEP);
            /* A time of zero starts the table again. */
            LdaWordTable(cpu, 0xc391, CYCLE_1_TIMES);
        } while (Beq(cpu, 0xc397));
        StaAbsY(cpu, 0xc399, CYCLE_1_FRAMES);
        LdaLongX(cpu, 0xc39c, CYCLE_1_COLORS);
        Tax(cpu, 0xc3a0);
        LdaLong(cpu, 0xc3a1, CYCLE_1_TARGET);
        GUEST_CALL(JsrBody(cpu, 0xc3a5, AwardColorsCopy));
    }
    /* Cycle 2, eight steps. */
    DecAbsX(cpu, 0xc3a8, CYCLE_2_FRAMES);
    if (!Bpl(cpu, 0xc3ab)) {
        LdaAbsY(cpu, 0xc3ad, CYCLE_2_STEP);
        IncA(cpu, 0xc3b0);
        do {
            StaAbsY(cpu, 0xc3b1, CYCLE_2_STEP);
            LdaWordTable(cpu, 0xc3b4, CYCLE_2_TIMES);
        } while (Beq(cpu, 0xc3ba));
        StaAbsY(cpu, 0xc3bc, CYCLE_2_FRAMES);
        LdaLongX(cpu, 0xc3bf, CYCLE_2_COLORS);
        Tax(cpu, 0xc3c3);
        LdaLong(cpu, 0xc3c4, CYCLE_2_TARGET);
        GUEST_CALL(JsrBody(cpu, 0xc3c8, AwardColorsCopy));
    }
    /* Cycle 3, fourteen steps. */
    DecAbsX(cpu, 0xc3cb, CYCLE_3_FRAMES);
    if (!Bpl(cpu, 0xc3ce)) {
        LdaAbsY(cpu, 0xc3d0, CYCLE_3_STEP);
        IncA(cpu, 0xc3d3);
        do {
            StaAbsY(cpu, 0xc3d4, CYCLE_3_STEP);
            LdaWordTable(cpu, 0xc3d7, CYCLE_3_TIMES);
        } while (Beq(cpu, 0xc3dd));
        StaAbsY(cpu, 0xc3df, CYCLE_3_FRAMES);
        LdaLongX(cpu, 0xc3e2, CYCLE_3_COLORS);
        Tax(cpu, 0xc3e6);
        LdaLong(cpu, 0xc3e7, CYCLE_3_TARGET);
        GUEST_CALL(JsrBody(cpu, 0xc3eb, AwardColorsCopy));
    }
    /* Cycle 4, three steps. */
    DecAbsX(cpu, 0xc3ee, CYCLE_4_FRAMES);
    if (!Bpl(cpu, 0xc3f1)) {
        LdaAbsY(cpu, 0xc3f3, CYCLE_4_STEP);
        IncA(cpu, 0xc3f6);
        do {
            StaAbsY(cpu, 0xc3f7, CYCLE_4_STEP);
            LdaWordTable(cpu, 0xc3fa, CYCLE_4_TIMES);
        } while (Beq(cpu, 0xc400));
        StaAbsY(cpu, 0xc402, CYCLE_4_FRAMES);
        LdaLongX(cpu, 0xc405, CYCLE_4_COLORS);
        Tax(cpu, 0xc409);
        LdaLong(cpu, 0xc40a, CYCLE_4_TARGET);
        GUEST_CALL(JsrBody(cpu, 0xc40e, AwardColorsCopy));
    }
    /* Cycle 5 for one player, a slow one. */
    LdaAbs(cpu, 0xc411, TWO_PLAYER);
    if (!Bne(cpu, 0xc414)) {
        DecAbsX(cpu, 0xc416, CYCLE_5_FRAMES);
        if (!Bpl(cpu, 0xc419)) {
            LdaAbsY(cpu, 0xc41b, CYCLE_5_STEP);
            IncA(cpu, 0xc41e);
            do {
                StaAbsY(cpu, 0xc41f, CYCLE_5_STEP);
                LdaWordTable(cpu, 0xc422, CYCLE_5_TIMES);
            } while (Beq(cpu, 0xc428));
            StaAbsY(cpu, 0xc42a, CYCLE_5_FRAMES);
            LdaLongX(cpu, 0xc42d, CYCLE_5_COLORS);
            Tax(cpu, 0xc431);
            LdaLong(cpu, 0xc432, CYCLE_5_TARGET);
            GUEST_CALL(JsrBody(cpu, 0xc436, AwardColorsCopy));
        }
        return Rtl(cpu, 0xc439);
    }
    /* Cycle 5 for two players. */
    DecAbsX(cpu, 0xc43a, CYCLE_5_FRAMES);
    if (!Bpl(cpu, 0xc43d)) {
        LdaAbsY(cpu, 0xc43f, CYCLE_5_STEP);
        IncA(cpu, 0xc442);
        do {
            StaAbsY(cpu, 0xc443, CYCLE_5_STEP);
            LdaWordTable(cpu, 0xc446, CYCLE_5_TIMES_MATCH);
        } while (Beq(cpu, 0xc44c));
        StaAbsY(cpu, 0xc44e, CYCLE_5_FRAMES);
        LdaLongX(cpu, 0xc451, CYCLE_5_COLORS_MATCH);
        Tax(cpu, 0xc455);
        LdaLong(cpu, 0xc456, CYCLE_5_TARGET_MATCH);
        GUEST_CALL(JsrBody(cpu, 0xc45a, AwardColorsCopy));
    }
    return Rtl(cpu, 0xc45d);
}

/* $83:C45E: A = size in bytes (low) and first color (high), X = address of the colors in the
 * ROM. Returns X = Y = the current task. */
static RecompReturn AwardColorsCopy(CpuState *cpu) {
    enum { TARGET = 0xb6 };
    StaDp(cpu, 0xc45e, TARGET);
    AndImm(cpu, 0xc460, 0xff00);
    Xba(cpu, 0xc463);
    Tay(cpu, 0xc464);
    LdaDp(cpu, 0xc465, TARGET);
    AndImm(cpu, 0xc467, 0xff);
    GUEST_CALL(JslGuest(cpu, 0xc46a, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0xc46e, DP_TASK);
    Tyx(cpu, 0xc470);
    return Rts(cpu, 0xc471);
}

/* $83:C54A: A = number, X = palette bits, Y = address of the last digit in the tilemap copy.
 * Draw three digits from right to left, without leading zeros. */
static RecompReturn AwardNumberDraw(CpuState *cpu) {
    StxDp(cpu, 0xc54a, PALETTE_BITS);
    Phy(cpu, 0xc54c);
    GUEST_CALL(JslBody(cpu, 0xc54d, NumberToDigits));
    GUEST_CALL(JslBody(cpu, 0xc551, NumberBlankZeros));
    Ply(cpu, 0xc555);
    /* Ones, tens, hundreds. */
    LdaDp(cpu, 0xc556, NUMBER_DIGITS + 4);
    GUEST_CALL(JsrBody(cpu, 0xc558, AwardDigitDraw));
    LdaDp(cpu, 0xc55b, NUMBER_DIGITS + 3);
    GUEST_CALL(JsrBody(cpu, 0xc55d, AwardDigitDraw));
    LdaDp(cpu, 0xc560, NUMBER_DIGITS + 2);
    GUEST_CALL(JsrBody(cpu, 0xc562, AwardDigitDraw));
    return Rts(cpu, 0xc565);
}

/* $83:C566: A = digit ($A = blank), Y = address, with PALETTE_BITS. Draw two by three tiles
 * and move Y four bytes to the left. */
static RecompReturn AwardDigitDraw(CpuState *cpu) {
    enum { NEXT_TILE = 2, DIGIT_ROW = 0x28, MAP_ROW = 0x40 };
    AndImm(cpu, 0xc566, 0xff);
    CmpImm(cpu, 0xc569, BLANK_DIGIT);
    if (!Beq(cpu, 0xc56c)) {
        /* Three rows of two tiles, with the palette of the caller. */
        AslA(cpu, 0xc56e);
        LdaWordTable(cpu, 0xc56f, DIGIT_TILES);
        AndImm(cpu, 0xc575, PALETTE_BITS_OFF);
        OraDp(cpu, 0xc578, PALETTE_BITS);
        StaAbsY(cpu, 0xc57a, 0x00);
        LdaLongX(cpu, 0xc57d, DIGIT_TILES + NEXT_TILE);
        AndImm(cpu, 0xc581, PALETTE_BITS_OFF);
        OraDp(cpu, 0xc584, PALETTE_BITS);
        StaAbsY(cpu, 0xc586, NEXT_TILE);
        LdaLongX(cpu, 0xc589, DIGIT_TILES + DIGIT_ROW);
        AndImm(cpu, 0xc58d, PALETTE_BITS_OFF);
        OraDp(cpu, 0xc590, PALETTE_BITS);
        StaAbsY(cpu, 0xc592, MAP_ROW);
        LdaLongX(cpu, 0xc595, DIGIT_TILES + DIGIT_ROW + NEXT_TILE);
        AndImm(cpu, 0xc599, PALETTE_BITS_OFF);
        OraDp(cpu, 0xc59c, PALETTE_BITS);
        StaAbsY(cpu, 0xc59e, MAP_ROW + NEXT_TILE);
        LdaLongX(cpu, 0xc5a1, DIGIT_TILES + 2 * DIGIT_ROW);
        AndImm(cpu, 0xc5a5, PALETTE_BITS_OFF);
        OraDp(cpu, 0xc5a8, PALETTE_BITS);
        StaAbsY(cpu, 0xc5aa, 2 * MAP_ROW);
        LdaLongX(cpu, 0xc5ad, DIGIT_TILES + 2 * DIGIT_ROW + NEXT_TILE);
        AndImm(cpu, 0xc5b1, PALETTE_BITS_OFF);
        OraDp(cpu, 0xc5b4, PALETTE_BITS);
        StaAbsY(cpu, 0xc5b6, 2 * MAP_ROW + NEXT_TILE);
    }
    for (unsigned i = 0; i < 4; ++i)
        Dey(cpu, (uint16_t)(0xc5b9 + i));
    return Rts(cpu, 0xc5bd);
}

/* $83:C5BE: Two players: draw the result word of each player for MATCH_LEAD. */
static RecompReturn AwardResultWordsDraw(CpuState *cpu) {
    LdxAbs(cpu, 0xc5be, MATCH_LEAD);
    LdaLongX(cpu, 0xc5c1, RESULT_WORDS);
    LdyImm(cpu, 0xc5c5, RESULT_WORD_PLACE);
    GUEST_CALL(JsrBody(cpu, 0xc5c8, AwardWordDraw));
    LdxAbs(cpu, 0xc5cb, MATCH_LEAD);
    LdaLongX(cpu, 0xc5ce, RESULT_WORDS_PLAYER_2);
    LdyImm(cpu, 0xc5d2, RESULT_WORD_PLACE_PLAYER_2);
    GUEST_CALL(JsrBody(cpu, 0xc5d5, AwardWordDraw));
    return Rts(cpu, 0xc5d8);
}

/* $83:C5D9: A = word (0-2), Y = address in the tilemap copy. Draw its 18 tiles at the
 * offsets in WORD_TILE_PLACES. 0 is the winner's word, 1 the loser's, 2 the one of a
 * tie. */
static RecompReturn AwardWordDraw(CpuState *cpu) {
    enum { TILEMAP = 0xbc, TILEMAP_BANK = 0xbe, WORD_TWICE = 0xb0, TILE = 0xba };
    StyDp(cpu, 0xc5d9, TILEMAP);
    LdyImm(cpu, 0xc5db, 0x7e);
    StyDp(cpu, 0xc5de, TILEMAP_BANK);
    AndImm(cpu, 0xc5e0, 0xff);
    /* X = word * 36, two bytes for each of its 18 tiles. */
    AslA(cpu, 0xc5e3);
    StaDp(cpu, 0xc5e4, WORD_TWICE);
    AslA(cpu, 0xc5e6);
    AslA(cpu, 0xc5e7);
    AslA(cpu, 0xc5e8);
    AddDp(cpu, 0xc5e9, WORD_TWICE);
    AslA(cpu, 0xc5ec);
    Tax(cpu, 0xc5ed);
    StzDp(cpu, 0xc5ee, TILE);
    do {
        /* The place of the tile, then the tile. */
        Phx(cpu, 0xc5f0);
        LdxDp(cpu, 0xc5f1, TILE);
        LdaLongX(cpu, 0xc5f3, WORD_TILE_PLACES);
        Tay(cpu, 0xc5f7);
        Plx(cpu, 0xc5f8);
        LdaLongX(cpu, 0xc5f9, WORD_TILES);
        StaDpLongY(cpu, 0xc5fd, TILEMAP);
        Inx(cpu, 0xc5ff);
        Inx(cpu, 0xc600);
        LdaDp(cpu, 0xc601, TILE);
        IncA(cpu, 0xc603);
        IncA(cpu, 0xc604);
        StaDp(cpu, 0xc605, TILE);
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
        LdyImm(cpu, 0xc642, BEST_TOTAL_PLACE);
        GUEST_CALL(JsrBody(cpu, 0xc645, AwardNumberDraw));
        LdaAbs(cpu, 0xc648, TOTAL_SCORE);
        LdxImm(cpu, 0xc64b, 0x1400);
        LdyImm(cpu, 0xc64e, TOTAL_PLACE);
        GUEST_CALL(JsrBody(cpu, 0xc651, AwardNumberDraw));
        /* A flash at each of their digits. */
        SetDp(cpu, 0xc654, FLASH_X, 0xd0);
        SetDp(cpu, 0xc659, FLASH_Y, 0x1b);
        LdaAbs(cpu, 0xc65e, BEST_TOTAL);
        LdxImm(cpu, 0xc661, 3);
        GUEST_CALL(JsrBody(cpu, 0xc664, AwardNumberFlash));
        SetDp(cpu, 0xc667, FLASH_X, 0xd0);
        SetDp(cpu, 0xc66c, FLASH_Y, 0x3b);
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
        LdyImm(cpu, 0xc68a, MATCH_TOTAL_PLACE);
        GUEST_CALL(JsrBody(cpu, 0xc68d, AwardNumberDraw));
        LdaAbs(cpu, 0xc690, TOTAL_SCORE_PLAYER_2);
        CmpImm(cpu, 0xc693, SCORE_LIMIT);
        if (!Bcc(cpu, 0xc696)) LdaImm(cpu, 0xc698, SCORE_MAX);
        LdxImm(cpu, 0xc69b, 0x1400);
        LdyImm(cpu, 0xc69e, MATCH_TOTAL_PLACE_PLAYER_2);
        GUEST_CALL(JsrBody(cpu, 0xc6a1, AwardNumberDraw));
        GUEST_CALL(JsrBody(cpu, 0xc6a4, AwardResultWordsDraw));
        /* A flash at each of their digits. */
        SetDp(cpu, 0xc6a7, FLASH_X, 0x60);
        SetDp(cpu, 0xc6ac, FLASH_Y, 0x33);
        LdaAbs(cpu, 0xc6b1, TOTAL_SCORE);
        LdxImm(cpu, 0xc6b4, 2);
        GUEST_CALL(JsrBody(cpu, 0xc6b7, AwardNumberFlash));
        SetDp(cpu, 0xc6ba, FLASH_X, 0xb0);
        SetDp(cpu, 0xc6bf, FLASH_Y, 0x33);
        LdaAbs(cpu, 0xc6c4, TOTAL_SCORE_PLAYER_2);
        LdxImm(cpu, 0xc6c7, 2);
        GUEST_CALL(JsrBody(cpu, 0xc6ca, AwardNumberFlash));
    }
    /* The digits appear in the middle of the flash. */
    SLEEP(0xc6cd, 3);
    LdaImm(cpu, 0xc6d4, SCORES_ONE_PLAYER_LIST);
    LdxAbs(cpu, 0xc6d7, TWO_PLAYER);
    if (!Beq(cpu, 0xc6da)) LdaImm(cpu, 0xc6dc, SCORES_TWO_PLAYERS_LIST);
    GUEST_CALL(JslGuest(cpu, 0xc6df, AT(KdcHleUploadListQueue)));
    LdyDp(cpu, 0xc6e3, DP_TASK);
    return JmlBody(cpu, 0xc6e5, KdcHleTaskFree);
    }
}

/* $83:C6E9: A = number, X = count of digits, FLASH_X and FLASH_Y = place of the last digit.
 * Create a flash task for each digit that is not blank, 16 pixels apart. */
static RecompReturn AwardNumberFlash(CpuState *cpu) {
    enum { DIGITS_LEFT = 0xb6 };
    StxDp(cpu, 0xc6e9, DIGITS_LEFT);
    GUEST_CALL(JslBody(cpu, 0xc6eb, NumberToDigits));
    GUEST_CALL(JslBody(cpu, 0xc6ef, NumberBlankZeros));
    /* From the last digit to the left. */
    LdxImm(cpu, 0xc6f3, 4);
    do {
        Phx(cpu, 0xc6f6);
        LdaDpX(cpu, 0xc6f7, NUMBER_DIGITS);
        AndImm(cpu, 0xc6f9, 0xff);
        CmpImm(cpu, 0xc6fc, BLANK_DIGIT);
        if (!Beq(cpu, 0xc6ff)) {
            LdxDp(cpu, 0xc701, FLASH_X);
            LdyDp(cpu, 0xc703, FLASH_Y);
            LdaImm(cpu, 0xc705, TASK_AWARD_DIGIT_FLASH);
            GUEST_CALL(JslGuest(cpu, 0xc708, AT(KdcHleTaskCreateScreen)));
        }
        LdaDp(cpu, 0xc70c, FLASH_X);
        SubImm(cpu, 0xc70e, 0x10);
        StaDp(cpu, 0xc712, FLASH_X);
        Plx(cpu, 0xc714);
        Dex(cpu, 0xc715);
        DecDp(cpu, 0xc716, DIGITS_LEFT);
    } while (Bne(cpu, 0xc718));
    return Rts(cpu, 0xc71a);
}

/* $83:C71B: Task $93: a flash of two pictures, two frames each. */
static RecompReturn AwardDigitFlashTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xc71b, TASK_SPRITE_BUCKET, 9);
    SetAbsY(cpu, 0xc721, TASK_LAYOUTS, LAYOUTS_DIGIT_FLASH);
    SetAbsY(cpu, 0xc727, TASK_ANIMATION, 0);
    SLEEP(0xc72d, 1);
    IncTask(cpu, 0xc734, TASK_ANIMATION);
    SLEEP(0xc738, 1);
    LdyDp(cpu, 0xc73f, DP_TASK);
    return JmlBody(cpu, 0xc741, KdcHleTaskFree);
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

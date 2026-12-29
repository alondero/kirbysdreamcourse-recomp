/* The award ceremony after a course or a match, $85:BBB3-$85:CE0F.
 *
 * One star per player rises with Kirby in it, bursts at the top of the screen, and Kirby
 * falls out of the burst onto the stage. The winner (or the only player) gets a new medal if
 * he won one, splits into three dancers, and they dance; the loser stands behind and pants.
 * After a tie both Kirbys split once and dance together. The dance steps themselves are in
 * bank $83 ($83:DFFE and on), one set per course: this file has the actors, their entrance
 * and the routines that set their pictures.
 *
 * A Kirby is a task of type $94 (player 1) or $95 (player 2); its clone number picks what it
 * is: 0 the Kirby that falls in, 1 his shadow, 2 and 3 the dancers to his right and left, 4
 * and 5 their shadows. The scene ($83:BF57) waits until AWARD_DANCE_STATE is negative; the
 * last dance step sets that.
 *
 * docs/award-ceremony.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BG2_SCROLL_X = 0x8a, BG2_SCROLL_Y = 0x8c, KIRBY_ONE_PARTS = 0xbe3b,
    KIRBY_ONE_RESULTS = 0xbeb9, KIRBY_TWO_PARTS = 0xbf45, KIRBY_TWO_RESULTS = 0xbfbd,
    MEDAL_SPARKS = 0xc268, SPLIT_STARS = 0xca15,
    AWARD_STAR_FACES = 0x85bce9, AWARD_SPARK_TARGETS_X = 0x85bd96,
    AWARD_SPARK_TARGETS_Y = 0x85bdb4, AWARD_LEAD_DANCES = 0x85c2d6, AWARD_LEAD_FINALES = 0x85c319,
    AWARD_LEFT_DANCES = 0x85c3c3, AWARD_LEFT_FINALES = 0x85c406, AWARD_RIGHT_DANCES = 0x85c4af,
    AWARD_RIGHT_FINALES = 0x85c4f2, AWARD_SHADOW_DANCES = 0x85c7a7,
    AWARD_SHADOW_FINALES = 0x85c7ee, AWARD_LEFT_SHADOW_DANCES = 0x85c867,
    AWARD_LEFT_SHADOW_FINALES = 0x85c8ae, AWARD_RIGHT_SHADOW_DANCES = 0x85c927,
    AWARD_RIGHT_SHADOW_FINALES = 0x85c96e, DANCER_PICTURE_PLAYERS = 0x85cd60,

    /* Priority of the sprites of many layouts, which name this word. */

    /* Direct page. */
    PLACE_IN_TABLE = 0xbc,          /* of a dance, while it is multiplied by three */
    DANCE = 0xbc,                   /* long pointer, HANDLER_ADDRESS */
    DP_LAYOUT = 0xc0, DP_SCREEN_X = 0xc2, DP_TASK_ENTRY = 0xde, DP_TASK_ENTRY_BANK = 0xe0,

    /* Words of a Kirby or dancer. */
    DANCER_PLAYER = TASK_WORD_B,    /* 0 or 2 */
    DANCER_FACING = TASK_WORD_A, DANCER_NUMBER = TASK_WORD_G,
    DANCER_SHADOW_FREE = TASK_WORD_C,   /* his shadow may move by itself */
    DANCER_MUSIC_DELAY = TASK_WORD_E, DANCER_HOME_X = TASK_WORD_F, DANCER_HOME_Y = TASK_WORD_J,

    /* Words of a shadow. */
    SHADOW_DANCER = TASK_WORD_B,    /* the task of its dancer */
    SHADOW_IN_FRONT = TASK_WORD_A,  /* 0: on the line of the loser */
    SHADOW_PLAYER = TASK_WORD_D,    /* 0 or 1 */

    /* Words of a star that bursts from a new dancer. */
    BURST_START_X = TASK_WORD_B, BURST_START_Y = TASK_WORD_A,

    /* Values. */
    CLONE_SHADOW = 1, LEAD_TIE = 2, CLONE_RIGHT_SHADOW = 4, CLONE_LEFT_SHADOW = 5,
    AWARD_COURSES = 0xc, AWARD_BURST_LINE = 0x20, MUSIC_NEW_MEDAL = 0x7f, TASK_AWARD_BURST = 0x8a,
    TASK_AWARD_SPARK = 0x8b, TASK_STAR_FLAMES = 0x8f, MUSIC_AWARD_DANCE = 0x8d,
    TASK_AWARD_SCORES = 0x92, TASK_AWARD_KIRBY_ONE = 0x94, TASK_AWARD_KIRBY_TWO = 0x95,
    TASK_AWARD_SPLIT_STAR = 0x96,
    TASK_AWARD_MEDAL = 0x97, BALL_ONE_COLOR = 0x82, BALL_TWO_COLOR = 0x92, SLEEP_LONG = 0x7fff,
    LAYOUTS_MEDAL_SPARK = 0x9485, LAYOUT_DANCER_SHADOW = 0x9cf4, STAR_SWOLLEN = 0xb315,
    SPARK_PICTURES = 0xbdd2, BALL_ONE_COLORS = 0xc77a, BALL_TWO_COLORS = 0xc788,
    LAYOUTS_BURST_SPARK = 0xf101, LAYOUTS_SPLIT_STAR = 0xf109, LAYOUTS_MEDAL = 0xf14f,
};

static RecompReturn AwardSparksCreate(CpuState *cpu);
static RecompReturn AwardMedalSparkEnd(CpuState *cpu);
static RecompReturn AwardLeadDance(CpuState *cpu);
static RecompReturn AwardFallIn(CpuState *cpu);
static RecompReturn AwardLoserPant(CpuState *cpu);
static RecompReturn AwardFallInTie(CpuState *cpu);
static RecompReturn AwardKirbyShadow(CpuState *cpu);
static RecompReturn AwardShadowPlace(CpuState *cpu);
static RecompReturn AwardShadowSet(CpuState *cpu);
static RecompReturn AwardDancersSplit(CpuState *cpu);
static RecompReturn AwardDancerSplit(CpuState *cpu);
static RecompReturn AwardPartnerCreate(CpuState *cpu);
static RecompReturn AwardShadowToParent(CpuState *cpu);
static RecompReturn AwardPlaceCopy(CpuState *cpu);
static RecompReturn AwardPoseRoll(CpuState *cpu);

/* Words of the star. */
enum {
    STAR_PLAYER = TASK_WORD_B,      /* 0 or 1 */
    STAR_FACE_FRAMES = TASK_WORD_A, STAR_FACE = TASK_WORD_C, STAR_FACE_LAYOUT = TASK_WORD_D,
};

/* $85:BBB3: Task $8E, one per player: the star with Kirby in it. After ten
 * frames it rises at 1.75 pixels a frame until its draw routine lets it burst. The first
 * player's star also loads the palettes of both Kirbys and plays the sound. */
static RecompReturn AwardStarTask(CpuState *cpu) {
    enum { FLAMES_STAR = TASK_WORD_B };
    GUEST_RESUMABLE {
    /* The first picture of the face comes with the first draw. */
    StzAbsX(cpu, 0xbbb3, STAR_FACE_FRAMES);
    StzAbsX(cpu, 0xbbb6, STAR_FACE);
    StzAbs(cpu, 0xbbb9, AWARD_DANCE_STATE);
    SetAbs(cpu, 0xbbbc, LAYOUT_PRIORITY, 3);
    SetTaskUpdate(cpu, 0xbbc2, AT(KdcHleSpriteDrawScreen));
    SetTaskDraw(cpu, 0xbbce, AT(AwardStarDraw));
    SetAbsY(cpu, 0xbbda, TASK_SPRITE_BUCKET, 1);
    SetAbsY(cpu, 0xbbe0, TASK_LAYOUTS, STAR_SWOLLEN);
    SetAbsY(cpu, 0xbbe6, TASK_ANIMATION, 1);
    /* This task makes flames under this star until a star bursts. */
    LdyImm(cpu, 0xbbec, 0xffff);
    Tyx(cpu, 0xbbef);
    LdaImm(cpu, 0xbbf0, TASK_STAR_FLAMES);
    GUEST_CALL(JslGuest(cpu, 0xbbf3, AT(KdcHleTaskCreateScreen)));
    LdaDp(cpu, 0xbbf7, DP_TASK);
    StaAbsY(cpu, 0xbbf9, FLAMES_STAR);
    Tay(cpu, 0xbbfc);
    /* The first player's star loads the colours of both Kirbys. */
    LdaAbsY(cpu, 0xbbfd, STAR_PLAYER);
    if (!Bne(cpu, 0xbc00)) {
        GUEST_CALL(CopyPalette(cpu, 0xbc02, 0xe, BALL_ONE_COLORS, BALL_ONE_COLOR));
        LdyDp(cpu, 0xbc0f, DP_TASK);
        GUEST_CALL(CopyPalette(cpu, 0xbc11, 0xe, BALL_TWO_COLORS, BALL_TWO_COLOR));
        LdyDp(cpu, 0xbc1e, DP_TASK);
        GUEST_CALL(PlaySound(cpu, 0xbc20, 0x68));
        LdyDp(cpu, 0xbc27, DP_TASK);
    }
    /* Stand for ten frames, then rise. */
    SetAbsY(cpu, 0xbc29, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xbc2f, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xbc32, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xbc35, TASK_VELOCITY_Y_FRACTION);
    SLEEP(0xbc38, 9);
    SetAbsY(cpu, 0xbc3f, TASK_VELOCITY_X_FRACTION, 0);
    SetAbsY(cpu, 0xbc45, TASK_VELOCITY_X, 0);
    SetAbsY(cpu, 0xbc4b, TASK_VELOCITY_Y_FRACTION, 0x4000);
    SetAbsY(cpu, 0xbc51, TASK_VELOCITY_Y, 0xfffe);
    /* The draw routine does the rest. */
    LdyDp(cpu, 0xbc57, DP_TASK);
    SetAbsY(cpu, 0xbc59, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0xbc5f, AwardStarTask);
    return Rtl(cpu, 0xbc6b);
    }
}

/* $85:BC6C: Draw routine of the star: Kirby's face in the window of the star, two pictures
 * of nine frames each. Above line $20 the star bursts: STAR_GONE counts it, player 1's star
 * makes the shower of sparks, each makes its player's Kirby and frees itself. */
static RecompReturn AwardStarDraw(CpuState *cpu) {
    enum { FACE_OFFSET = 0xb6 };
    LdxDp(cpu, 0xbc6c, DP_TASK);
    Txy(cpu, 0xbc6e);
    DecAbsX(cpu, 0xbc6f, STAR_FACE_FRAMES);
    if (!Bpl(cpu, 0xbc72)) {
        /* Every nine frames the other of the player's two faces. */
        SetAbsX(cpu, 0xbc74, STAR_FACE_FRAMES, 8);
        LdaAbsX(cpu, 0xbc7a, STAR_FACE);
        EorImm(cpu, 0xbc7d, 1);
        StaAbsX(cpu, 0xbc80, STAR_FACE);
        AslA(cpu, 0xbc83);
        StaDp(cpu, 0xbc84, FACE_OFFSET);
        LdaAbsX(cpu, 0xbc86, STAR_PLAYER);
        AslA(cpu, 0xbc89);
        AslA(cpu, 0xbc8a);
        AddDp(cpu, 0xbc8b, FACE_OFFSET);
        Tax(cpu, 0xbc8e);
        LdaLongX(cpu, 0xbc8f, AWARD_STAR_FACES);
        StaAbsY(cpu, 0xbc93, STAR_FACE_LAYOUT);
    }
    /* Draw the face two pixels above the place of the star. */
    LdaAbsY(cpu, 0xbc96, STAR_FACE_LAYOUT);
    StaDp(cpu, 0xbc99, DP_LAYOUT);
    LdaAbsY(cpu, 0xbc9b, TASK_SCREEN_Y);
    AddImm(cpu, 0xbc9e, 0xfffe);
    Tax(cpu, 0xbca2);
    LdaAbsY(cpu, 0xbca3, TASK_SCREEN_X);
    StaDp(cpu, 0xbca6, DP_SCREEN_X);
    Txy(cpu, 0xbca8);
    LdaImm(cpu, 0xbca9, 2);
    GUEST_CALL(JslGuest(cpu, 0xbcac, AT(KdcSpriteQueueEnqueue)));
    LdyDp(cpu, 0xbcb0, DP_TASK);
    /* Below the line where it bursts? */
    LdaAbsY(cpu, 0xbcb2, TASK_SCREEN_Y);
    CmpImm(cpu, 0xbcb5, AWARD_BURST_LINE);
    if (!Bcc(cpu, 0xbcb8)) return Rtl(cpu, 0xbcba);
    IncAbs(cpu, 0xbcbb, STAR_GONE);
    /* One shower of sparks for both stars. */
    LdaAbsY(cpu, 0xbcbe, STAR_PLAYER);
    if (!Bne(cpu, 0xbcc1)) {
        GUEST_CALL(CreateTask(cpu, 0xbcc3, TASK_AWARD_BURST));
    }
    /* This player's Kirby falls out. */
    LdyDp(cpu, 0xbcca, DP_TASK);
    LdaImm(cpu, 0xbccc, TASK_AWARD_KIRBY_ONE);
    LdxAbsY(cpu, 0xbccf, STAR_PLAYER);
    if (!Beq(cpu, 0xbcd2)) LdaImm(cpu, 0xbcd4, TASK_AWARD_KIRBY_TWO);
    GUEST_CALL(JslGuest(cpu, 0xbcd7, AT(KdcHleTaskCreate)));
    Tyx(cpu, 0xbcdb);
    StzAbsX(cpu, 0xbcdc, TASK_CLONE_NUMBER);
    /* A check of the game's own code and hardware: when it fails it wipes the save memory
     * and halts. */
    GUEST_CALL(JslBody(cpu, 0xbcdf, AwardCodeCheck));
    LdyDp(cpu, 0xbce3, DP_TASK);
    return JmlBody(cpu, 0xbce5, KdcHleTaskFree);
}

/* $85:BCF1: Task $8A: load the pictures of the sparks, send them off, and after 32 more
 * frames move a background layer to its place. */
static RecompReturn AwardBurstTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xbcf1, 15);
    /* The pictures of the sparks. */
    GUEST_CALL(QueueUpload(cpu, 0xbcf8, SPARK_PICTURES));
    GUEST_CALL(JsrBody(cpu, 0xbcff, AwardSparksCreate));
    SLEEP(0xbd02, 31);
    SetAbs(cpu, 0xbd09, BG2_SCROLL_X, 0);
    SetAbs(cpu, 0xbd0f, BG2_SCROLL_Y, 0x100);
    LdyDp(cpu, 0xbd15, DP_TASK);
    return JmlBody(cpu, 0xbd17, KdcHleTaskFree);
    }
}

/* $85:BD1B: Make 15 sparks at the place of the winner's star and give each the velocity that
 * takes it to its own target in 32 frames. After a tie the first seven start from player 1's
 * star and the rest from player 2's. */
static RecompReturn AwardSparksCreate(CpuState *cpu) {
    enum { FROM_X = 0xbc, FROM_Y = 0xbe, SPEED_FRACTION = 0xb2, SPEED = 0xb4 };
    /* The winner's star is at (48, 8) or (208, 8). */
    LdxImm(cpu, 0xbd1b, 0x30);
    LdyImm(cpu, 0xbd1e, 8);
    LdaAbs(cpu, 0xbd21, MATCH_LEAD);
    CmpImm(cpu, 0xbd24, 1);
    if (!Bne(cpu, 0xbd27)) {
        LdxImm(cpu, 0xbd29, 0xd0);
        LdyImm(cpu, 0xbd2c, 8);
    }
    StxDp(cpu, 0xbd2f, FROM_X);
    StyDp(cpu, 0xbd31, FROM_Y);
    LdxImm(cpu, 0xbd33, 0);
    do {
        Phx(cpu, 0xbd36);
        LdxDp(cpu, 0xbd37, FROM_X);
        LdyDp(cpu, 0xbd39, FROM_Y);
        LdaImm(cpu, 0xbd3b, TASK_AWARD_SPARK);
        GUEST_CALL(JslGuest(cpu, 0xbd3e, AT(KdcHleTaskCreateScreen)));
        Plx(cpu, 0xbd42);
        /* Velocity = distance / 32, as 16.16 bits: the distance times eight goes one byte
         * up. */
        LdaLongX(cpu, 0xbd43, AWARD_SPARK_TARGETS_X);
        SubDp(cpu, 0xbd47, FROM_X);
        StaDp(cpu, 0xbd4a, SPEED);
        AslA(cpu, 0xbd4c);
        AslA(cpu, 0xbd4d);
        AslA(cpu, 0xbd4e);
        StzDp(cpu, 0xbd4f, SPEED_FRACTION);
        StaDp(cpu, 0xbd51, SPEED_FRACTION + 1);
        LdaDp(cpu, 0xbd53, SPEED_FRACTION);
        StaAbsY(cpu, 0xbd55, TASK_VELOCITY_X_FRACTION);
        LdaDp(cpu, 0xbd58, SPEED);
        StaAbsY(cpu, 0xbd5a, TASK_VELOCITY_X);
        /* The same for Y. */
        LdaLongX(cpu, 0xbd5d, AWARD_SPARK_TARGETS_Y);
        SubDp(cpu, 0xbd61, FROM_Y);
        StaDp(cpu, 0xbd64, SPEED);
        AslA(cpu, 0xbd66);
        AslA(cpu, 0xbd67);
        AslA(cpu, 0xbd68);
        StzDp(cpu, 0xbd69, SPEED_FRACTION);
        StaDp(cpu, 0xbd6b, SPEED_FRACTION + 1);
        LdaDp(cpu, 0xbd6d, SPEED_FRACTION);
        StaAbsY(cpu, 0xbd6f, TASK_VELOCITY_Y_FRACTION);
        LdaDp(cpu, 0xbd72, SPEED);
        StaAbsY(cpu, 0xbd74, TASK_VELOCITY_Y);
        Inx(cpu, 0xbd77);
        Inx(cpu, 0xbd78);
        CpxImm(cpu, 0xbd79, 0xe);
        if (!Bne(cpu, 0xbd7c)) {
            /* After a tie the other eight come from the star of player 2. */
            LdaAbs(cpu, 0xbd7e, MATCH_LEAD);
            CmpImm(cpu, 0xbd81, LEAD_TIE);
            if (!Bne(cpu, 0xbd84)) {
                SetDp(cpu, 0xbd86, FROM_X, 0xd0);
                SetDp(cpu, 0xbd8b, FROM_Y, 8);
            }
        }
        CpxImm(cpu, 0xbd90, 0x1e);
    } while (Bcc(cpu, 0xbd93));
    return Rts(cpu, 0xbd95);
}

/* $85:BDDB: Task $8B: a turning star in four pictures of two frames, four times round, then
 * gone. Its velocity was set by its creator. */
static RecompReturn AwardSparkTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xbddb, TASK_LAYOUTS, LAYOUTS_BURST_SPARK);
    SetAbsY(cpu, 0xbde1, TASK_SPRITE_BUCKET, 0);
    SetAbsY(cpu, 0xbde7, TASK_LOOPS, 4);
    for (;;) {
        /* Four pictures of two frames each. */
        SetAbsY(cpu, 0xbded, TASK_ANIMATION, 0);
        SLEEP(0xbdf3, 1);
        IncTask(cpu, 0xbdfa, TASK_ANIMATION);
        SLEEP(0xbdfe, 1);
        IncTask(cpu, 0xbe05, TASK_ANIMATION);
        SLEEP(0xbe09, 1);
        IncTask(cpu, 0xbe10, TASK_ANIMATION);
        SLEEP(0xbe14, 1);
        DecTask(cpu, 0xbe1b, TASK_LOOPS);
        if (Beq(cpu, 0xbe1f)) break;
        JmpAbs(cpu, 0xbe21);
    }
    LdyDp(cpu, 0xbe24, DP_TASK);
    return JmlBody(cpu, 0xbe26, KdcHleTaskFree);
    }
}

/* $85:BE2A: Task $94: player 1's side of the stage. Jumps by the clone number: 0 Kirby, 1
 * his shadow, 2 the right dancer, 3 the left dancer, 4 and 5 their shadows. */
static RecompReturn AwardKirbyOneTask(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xbe2a, TaskMotionClear));
    LdaAbsY(cpu, 0xbe2e, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0xbe31, 6);
    while (Bcs(cpu, 0xbe34)) {}
    AslA(cpu, 0xbe36);
    Tax(cpu, 0xbe37);
    return JmpTableAway(cpu, 0xbe38, KIRBY_ONE_PARTS);
}

/* $85:BE47: Player 1's Kirby falls out of his star at the left; makes his shadow and goes on
 * by who leads: win, defeat or tie. */
static RecompReturn AwardKirbyOneEnter(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xbe47, DANCER_PLAYER, 0);
    StaAbsY(cpu, 0xbe4d, DANCER_NUMBER);
    SetAbs(cpu, 0xbe50, PLAYER_OCCLUSION, 3);
    SetAbsY(cpu, 0xbe56, DANCER_SHADOW_FREE, 0);
    SetAbsY(cpu, 0xbe5c, TASK_ANIMATION, 0);
    SetAbsY(cpu, 0xbe62, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xbe68, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xbe6b, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xbe6e, TASK_VELOCITY_Y_FRACTION);
    SetTaskDraw(cpu, 0xbe71, AT(AwardDancerDraw));
    /* Wait for the star to burst, then appear in its place. */
    SetAbsY(cpu, 0xbe7d, TASK_SPRITE_BUCKET, 3);
    SLEEP(0xbe83, 15);
    TASK_PLACE(0xbe8a, 0x30, 8);
    /* The shadow: its task needs Kirby's, and whether its line on the floor is the one
     * in front, where all stand but a loser. */
    GUEST_CALL(CreateTask(cpu, 0xbe91, TASK_AWARD_KIRBY_ONE));
    SetAbsY(cpu, 0xbe98, TASK_CLONE_NUMBER, CLONE_SHADOW);
    LdaAbs(cpu, 0xbe9e, MATCH_LEAD);
    EorImm(cpu, 0xbea1, 1);
    StaAbsY(cpu, 0xbea4, SHADOW_IN_FRONT);
    LdaDp(cpu, 0xbea7, DP_TASK);
    StaAbsY(cpu, 0xbea9, SHADOW_DANCER);
    Tay(cpu, 0xbeac);
    /* Face the middle of the stage and go on by the result. */
    SetAbsY(cpu, 0xbead, DANCER_FACING, 0);
    LdxAbs(cpu, 0xbeb3, MATCH_LEAD_WORD);
    return JmpTableAway(cpu, 0xbeb6, KIRBY_ONE_RESULTS);
    }
}

/* $85:BEBF: Player 1 won, or plays alone: fall in to the middle, take a new medal, split in
 * three, dance. The medal part ends as a task subroutine: it returns at once when
 * there is no new medal, else shows the medal for about six seconds with a jump for joy. */
static RecompReturn AwardKirbyOneWins(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Fall in to the middle of the stage. */
    TASK_DRIFT(0xbebf, 0x150, 0);
    SetTaskReturnBehindJump(cpu, 0xbec6, AwardKirbyOneWins);
    return JmlBody(cpu, 0xbed2, AwardFallIn);
    /* Then the new medal, if there is one. */
case 0xbed6:
    SetTaskReturnBehindJump(cpu, 0xbed6, AwardKirbyOneWins);
    JmpLong(cpu, 0xbee2, BANK_OF(AwardKirbyOneWins));
    goto show_new_medal;
    /* Then make the two other dancers. */
case 0xbee6:
    SetTaskReturnBehindJump(cpu, 0xbee6, AwardKirbyOneWins);
    return JmlBody(cpu, 0xbef2, AwardDancersSplit);
case 0xbef6:
    IncTask(cpu, 0xbef6, DANCER_SHADOW_FREE);
    return JmlBody(cpu, 0xbefa, AwardLeadDance);
show_new_medal:
    /* Only a player alone can win a medal here. */
    LdaAbs(cpu, 0xc028, TWO_PLAYER);
    if (!Bne(cpu, 0xc02b)) {
        LdaAbs(cpu, 0xc02d, COURSE_NEWS);
        AndImm(cpu, 0xc030, 1);
        if (Bne(cpu, 0xc033)) goto medal_appears;
    }
    LdaAbsY(cpu, 0xc035, TASK_RETURN_PC);
    StaDp(cpu, 0xc038, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0xc03a, TASK_RETURN_BANK);
    StaDp(cpu, 0xc03d, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0xc03f, TASK_ENTRY);
medal_appears:
    /* The colours of the medal, and the medal itself. */
    LdyAbs(cpu, 0xc042, MEDAL_KIND);
    LdaImm(cpu, 0xc045, 0xe);
    JSL_AWAY(0xc048, AT(PaletteLoad));
    GUEST_CALL(CreateTask(cpu, 0xc04c, TASK_AWARD_MEDAL));
    Tyx(cpu, 0xc053);
    StzAbsX(cpu, 0xc054, TASK_CLONE_NUMBER);
    TASK_HALT(0xc057);
    GUEST_CALL(PlayMusic(cpu, 0xc05a, MUSIC_NEW_MEDAL));
    LdyDp(cpu, 0xc061, DP_TASK);
    /* Watch it come down, then jump in a full roll. */
    SLEEP(0xc063, 143);
    TASK_MOVE_PULLED(0xc06a, 0x40, 0, 4, 0, 0xc0, 0x2c);
    GUEST_CALL(PlaySound(cpu, 0xc076, 0x27));
    LdyDp(cpu, 0xc07d, DP_TASK);
    LdaImm(cpu, 0xc07f, 0xe);
    GUEST_CALL(JslBody(cpu, 0xc082, AwardPoseRollFacing));
    SLEEP(0xc086, 11);
    LdaImm(cpu, 0xc08d, 0x10e);
    GUEST_CALL(JslBody(cpu, 0xc090, AwardPoseRollFacing));
    SLEEP(0xc094, 5);
    LdaImm(cpu, 0xc09b, 0x20e);
    GUEST_CALL(JslBody(cpu, 0xc09e, AwardPoseRollFacing));
    SLEEP(0xc0a2, 5);
    LdaImm(cpu, 0xc0a9, 0x30e);
    GUEST_CALL(JslBody(cpu, 0xc0ac, AwardPoseRollFacing));
    SLEEP(0xc0b0, 5);
    LdaImm(cpu, 0xc0b7, 0x40e);
    GUEST_CALL(JslBody(cpu, 0xc0ba, AwardPoseRollFacing));
    SLEEP(0xc0be, 5);
    LdaImm(cpu, 0xc0c5, 0x50e);
    GUEST_CALL(JslBody(cpu, 0xc0c8, AwardPoseRollFacing));
    SLEEP(0xc0cc, 12);
    /* Land, and stand for two and a half seconds. */
    TASK_HALT(0xc0d3);
    GUEST_CALL(JslBody(cpu, 0xc0d6, AwardPoseLand));
    GUEST_CALL(PlaySound(cpu, 0xc0da, 0x3));
    LdyDp(cpu, 0xc0e1, DP_TASK);
    SLEEP(0xc0e3, 15);
    GUEST_CALL(JslBody(cpu, 0xc0ea, AwardPoseStand));
    SLEEP(0xc0ee, 119);
    SLEEP(0xc0f5, 31);
    LdaAbsY(cpu, 0xc0fc, TASK_RETURN_PC);
    StaDp(cpu, 0xc0ff, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0xc101, TASK_RETURN_BANK);
    StaDp(cpu, 0xc104, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0xc106, TASK_ENTRY);
    }
}

/* $85:BEFE: Tie, player 1: fall in, make one partner, and dance the tie dance ($83:EFE7). */
static RecompReturn AwardKirbyOneTies(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xbefe, 0x100, 0);
    SetTaskReturnBehindJump(cpu, 0xbf05, AwardKirbyOneTies);
    return JmlBody(cpu, 0xbf11, AwardFallInTie);
    /* The one partner goes to the left. */
case 0xbf15:
    LdaImm(cpu, 0xbf15, 3);
    GUEST_CALL(JsrBody(cpu, 0xbf18, AwardPartnerCreate));
    SLEEP(0xbf1b, 87);
    IncTask(cpu, 0xbf22, DANCER_SHADOW_FREE);
    return JmlTo(cpu, 0xbf26, AT(TieDancePlayerOne));
    }
}

/* $85:BF2A: Player 1 lost: fall in a short way from the edge and pant there. */
static RecompReturn AwardKirbyOneLoses(CpuState *cpu) {
    TASK_DRIFT(0xbf2a, 0x90, 0);
    JmpAbs(cpu, 0xbf31);
    return AwardLoserPant(cpu);
}

/* $85:BF34: Task $95: player 2's side of the stage. Jumps by the clone number: 0 Kirby, 1
 * his shadow, 2 the right dancer, 3 the left dancer. */
static RecompReturn AwardKirbyTwoTask(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xbf34, TaskMotionClear));
    LdaAbsY(cpu, 0xbf38, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0xbf3b, 6);
    while (Bcs(cpu, 0xbf3e)) {}
    AslA(cpu, 0xbf40);
    Tax(cpu, 0xbf41);
    return JmpTableAway(cpu, 0xbf42, KIRBY_TWO_PARTS);
}

/* $85:BF4D: Player 2's Kirby falls out of his star at the right; makes his shadow and goes
 * on by who leads. */
static RecompReturn AwardKirbyTwoEnter(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xbf4d, DANCER_PLAYER, 2);
    LsrA(cpu, 0xbf53);
    StaAbsY(cpu, 0xbf54, DANCER_NUMBER);
    SetAbs(cpu, 0xbf57, OTHER_PLAYER_OCCLUSION, 3);
    SetAbsY(cpu, 0xbf5d, DANCER_SHADOW_FREE, 0);
    SetAbsY(cpu, 0xbf63, TASK_ANIMATION, 0);
    SetAbsY(cpu, 0xbf69, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xbf6f, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xbf72, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xbf75, TASK_VELOCITY_Y_FRACTION);
    SetTaskDraw(cpu, 0xbf78, AT(AwardDancerDraw));
    /* Wait for the star to burst, then appear in its place. */
    SetAbsY(cpu, 0xbf84, TASK_SPRITE_BUCKET, 3);
    SLEEP(0xbf8a, 15);
    TASK_PLACE(0xbf91, 0xd0, 8);
    /* The shadow. */
    GUEST_CALL(CreateTask(cpu, 0xbf98, TASK_AWARD_KIRBY_TWO));
    SetAbsY(cpu, 0xbf9f, TASK_CLONE_NUMBER, CLONE_SHADOW);
    LdaAbs(cpu, 0xbfa5, MATCH_LEAD);
    StaAbsY(cpu, 0xbfa8, SHADOW_IN_FRONT);
    LdaDp(cpu, 0xbfab, DP_TASK);
    StaAbsY(cpu, 0xbfad, SHADOW_DANCER);
    Tay(cpu, 0xbfb0);
    /* Face the middle of the stage and go on by the result. */
    SetAbsY(cpu, 0xbfb1, DANCER_FACING, 0xc);
    LdxAbs(cpu, 0xbfb7, MATCH_LEAD_WORD);
    return JmpTableAway(cpu, 0xbfba, KIRBY_TWO_RESULTS);
    }
}

/* $85:BFC3: Player 2 won: fall in to the middle, split in three, dance. */
static RecompReturn AwardKirbyTwoWins(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xbfc3, -0x150, 0);
    SetTaskReturnBehindJump(cpu, 0xbfca, AwardKirbyTwoWins);
    return JmlBody(cpu, 0xbfd6, AwardFallIn);
    /* Then make the two other dancers. */
case 0xbfda:
    SetTaskReturnBehindJump(cpu, 0xbfda, AwardKirbyTwoWins);
    return JmlBody(cpu, 0xbfe6, AwardDancersSplit);
case 0xbfea:
    IncTask(cpu, 0xbfea, DANCER_SHADOW_FREE);
    return JmlBody(cpu, 0xbfee, AwardLeadDance);
    }
}

/* $85:BFF2: Tie, player 2: fall in, make one partner, and dance the tie dance ($83:F373). */
static RecompReturn AwardKirbyTwoTies(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_DRIFT(0xbff2, -0x100, 0);
    SetTaskReturnBehindJump(cpu, 0xbff9, AwardKirbyTwoTies);
    return JmlBody(cpu, 0xc005, AwardFallInTie);
    /* The one partner goes to the right. */
case 0xc009:
    LdaImm(cpu, 0xc009, 2);
    GUEST_CALL(JsrBody(cpu, 0xc00c, AwardPartnerCreate));
    SLEEP(0xc00f, 87);
    IncTask(cpu, 0xc016, DANCER_SHADOW_FREE);
    return JmlTo(cpu, 0xc01a, AT(TieDancePlayerTwo));
    }
}

/* $85:C01E: Player 2 lost: fall in a short way from the edge and pant there. */
static RecompReturn AwardKirbyTwoLoses(CpuState *cpu) {
    TASK_DRIFT(0xc01e, -0xb8, 0);
    JmpAbs(cpu, 0xc025);
    return AwardLoserPant(cpu);
}

/* $85:C109: Task $97. Clone 0 is the medal: it sinks from the top while it spins, spins on
 * the spot, bursts into four sparks (clones 1-4), and shows twenty glints on the medal at
 * its place on the stage. The spin is a subroutine of the task. */
static RecompReturn AwardMedalTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xc109, TaskMotionClear));
    SetTaskDraw(cpu, 0xc10d, AT(TaskMotionDrawScreen));
    LdaAbsY(cpu, 0xc119, TASK_CLONE_NUMBER);
    if (!Beq(cpu, 0xc11c)) {
        JmpAbs(cpu, 0xc11e);
    } else {
        /* The medal: hidden for 16 frames, then it sinks and slows down. */
        TASK_PLACE(0xc121, 0x80, 0);
        SetAbsY(cpu, 0xc128, TASK_SPRITE_BUCKET, 5);
        SetAbsY(cpu, 0xc12e, TASK_LAYOUTS, LAYOUTS_MEDAL);
        SHOW_FRAME(0xc134, 0xff, 15);
        TASK_MOVE(0xc139, 0xc0, 0, 3, -9);
        for (;;) {
            /* Four turns on the way down. */
            SetTaskReturnBehindJump(cpu, 0xc142, AwardMedalTask);
            JmpLong(cpu, 0xc14e, BANK_OF(AwardMedalTask));
            goto one_turn;
        case 0xc152:
            LdaAbsY(cpu, 0xc152, TASK_LOOPS_A);
            if (!Bne(cpu, 0xc155)) SetAbsY(cpu, 0xc157, TASK_LOOPS_A, 4);
            DecTask(cpu, 0xc15d, TASK_LOOPS_A);
            if (Beq(cpu, 0xc161)) break;
            JmpAbs(cpu, 0xc163);
        }
        /* Three more turns on the spot. */
        TASK_MOVE(0xc166, 0, 0, 0, 0);
        for (;;) {
            SetTaskReturnBehindJump(cpu, 0xc16f, AwardMedalTask);
            JmpLong(cpu, 0xc17b, BANK_OF(AwardMedalTask));
            goto one_turn;
        case 0xc17f:
            LdaAbsY(cpu, 0xc17f, TASK_LOOPS_A);
            if (!Bne(cpu, 0xc182)) SetAbsY(cpu, 0xc184, TASK_LOOPS_A, 3);
            DecTask(cpu, 0xc18a, TASK_LOOPS_A);
            if (Beq(cpu, 0xc18e)) break;
            JmpAbs(cpu, 0xc190);
        }
        /* Burst: four sparks from the place of the medal. */
        LdaImm(cpu, 0xc193, 4);
        do {
            Pha(cpu, 0xc196);
            GUEST_CALL(JslGuest(cpu, 0xc197, AT(KdcHleTaskClone)));
            LdaAbsY(cpu, 0xc19b, TASK_SCREEN_X);
            StaAbsX(cpu, 0xc19e, TASK_SCREEN_X);
            LdaAbsY(cpu, 0xc1a1, TASK_SCREEN_Y);
            StaAbsX(cpu, 0xc1a4, TASK_SCREEN_Y);
            Pla(cpu, 0xc1a7);
            DecA(cpu, 0xc1a8);
        } while (Bne(cpu, 0xc1a9));
        GUEST_CALL(PlaySound(cpu, 0xc1ab, 0x4f));
        LdyDp(cpu, 0xc1b2, DP_TASK);
        /* Hidden while the medal appears on the stage; then twenty glints on it. */
        SHOW_FRAME(0xc1b4, 0xff, 52);
        TASK_PLACE(0xc1b9, 0x84, 0x8e);
        SetAbsY(cpu, 0xc1c0, TASK_SPRITE_BUCKET, 2);
        SetAbsY(cpu, 0xc1c6, TASK_LOOPS, 0x14);
        for (;;) {
            SHOW_FRAME(0xc1cc, 0, 4);
            SHOW_FRAME(0xc1d1, 8, 0);
            DecTask(cpu, 0xc1d6, TASK_LOOPS);
            if (Beq(cpu, 0xc1da)) break;
            JmpAbs(cpu, 0xc1dc);
        }
        LdyDp(cpu, 0xc1df, DP_TASK);
        return JmlBody(cpu, 0xc1e1, KdcHleTaskFree);
    one_turn:
        /* One turn: five pictures from the front to the edge, then the back, in reverse. */
        SHOW_FRAME(0xc1e5, 0, 1);
        IncTask(cpu, 0xc1ea, TASK_ANIMATION);
        SLEEP(0xc1ee, 1);
        IncTask(cpu, 0xc1f5, TASK_ANIMATION);
        SLEEP(0xc1f9, 1);
        IncTask(cpu, 0xc200, TASK_ANIMATION);
        SLEEP(0xc204, 1);
        IncTask(cpu, 0xc20b, TASK_ANIMATION);
        SLEEP(0xc20f, 1);
        SHOW_FRAME(0xc216, 8, 1);
        SHOW_FRAME(0xc21b, 5, 1);
        IncTask(cpu, 0xc220, TASK_ANIMATION);
        SLEEP(0xc224, 1);
        IncTask(cpu, 0xc22b, TASK_ANIMATION);
        SLEEP(0xc22f, 1);
        SHOW_FRAME(0xc236, 0, 1);
        LdaAbsY(cpu, 0xc23b, TASK_RETURN_PC);
        StaDp(cpu, 0xc23e, DP_TASK_ENTRY);
        LdaAbsY(cpu, 0xc240, TASK_RETURN_BANK);
        StaDp(cpu, 0xc243, DP_TASK_ENTRY_BANK);
        return JmlAway(cpu, 0xc245, TASK_ENTRY);
    }
    /* The sparks, by their clone number. */
    SetAbsY(cpu, 0xc248, TASK_SPRITE_BUCKET, 2);
    SetAbsY(cpu, 0xc24e, TASK_LAYOUTS, LAYOUTS_MEDAL_SPARK);
    SetAbsY(cpu, 0xc254, TASK_ANIMATION, 2);
    LdaAbsY(cpu, 0xc25a, TASK_CLONE_NUMBER);
    DecA(cpu, 0xc25d);
    CmpImm(cpu, 0xc25e, 4);
    while (Bcs(cpu, 0xc261)) {}
    AslA(cpu, 0xc263);
    Tax(cpu, 0xc264);
    return JmpTableAway(cpu, 0xc265, MEDAL_SPARKS);
    }
}

/* $85:C270: Clone 1: a spark that flies up and to the right. */
static RecompReturn AwardMedalSparkUpRight(CpuState *cpu) {
    TASK_MOVE(0xc270, 0x20, 0, 4, -0x30);
    Bra(cpu, 0xc279);
    return AwardMedalSparkEnd(cpu);
}

/* $85:C27B: Clone 2: a spark that flies up and to the left. */
static RecompReturn AwardMedalSparkUpLeft(CpuState *cpu) {
    TASK_MOVE(0xc27b, 0x60, 0, 4, -0x30);
    Bra(cpu, 0xc284);
    return AwardMedalSparkEnd(cpu);
}

/* $85:C286: Clone 3: a spark that flies down and to the left. */
static RecompReturn AwardMedalSparkDownLeft(CpuState *cpu) {
    TASK_MOVE(0xc286, 0xa0, 0, 4, -0x30);
    Bra(cpu, 0xc28f);
    return AwardMedalSparkEnd(cpu);
}

/* $85:C291: Clone 4: a spark that flies down and to the right. */
static RecompReturn AwardMedalSparkDownRight(CpuState *cpu) {
    TASK_MOVE(0xc291, 0xe0, 0, 4, -0x30);
    return AwardMedalSparkEnd(cpu);
}

/* $85:C29A: The rest of the four sparks: fly for twelve frames, then end. */
static RecompReturn AwardMedalSparkEnd(CpuState *cpu) {
    GUEST_RESUMABLE {
    SLEEP(0xc29a, 11);
    LdyDp(cpu, 0xc2a1, DP_TASK);
    return JmlBody(cpu, 0xc2a3, KdcHleTaskFree);
    }
}

/* $85:C2A7: The middle dancer: tell the shadow to follow his own steps, then run the dance
 * of this course and its finale. The finale does not return. */
static RecompReturn AwardLeadDance(CpuState *cpu) {
    enum { FINALE = 0xc2fa };
    GUEST_RESUMABLE {
    /* Dance A of the course; it comes back here. */
    IncTask(cpu, 0xc2a7, DANCER_SHADOW_FREE);
    SetTaskReturn(cpu, 0xc2ab, WITHIN(AwardLeadDance, FINALE));
    LdaAbs(cpu, 0xc2b7, AWARD_COURSE);
    LsrA(cpu, 0xc2ba);
    CmpImm(cpu, 0xc2bb, AWARD_COURSES);
    while (Bcs(cpu, 0xc2be)) {}
    StaDp(cpu, 0xc2c0, PLACE_IN_TABLE);
    AslA(cpu, 0xc2c2);
    AddDp(cpu, 0xc2c3, PLACE_IN_TABLE);
    Tax(cpu, 0xc2c6);
    LdaLongX(cpu, 0xc2c7, AWARD_LEAD_DANCES);
    StaDp(cpu, 0xc2cb, DANCE);
    LdaLongX(cpu, 0xc2cd, AWARD_LEAD_DANCES + 1);
    StaDp(cpu, 0xc2d1, DANCE + 1);
    return JmlAway(cpu, 0xc2d3, HANDLER_ADDRESS);
    /* The finale of the course. */
case 0xc2fa:
    LdaAbs(cpu, 0xc2fa, AWARD_COURSE);
    LsrA(cpu, 0xc2fd);
    CmpImm(cpu, 0xc2fe, AWARD_COURSES);
    while (Bcs(cpu, 0xc301)) {}
    StaDp(cpu, 0xc303, PLACE_IN_TABLE);
    AslA(cpu, 0xc305);
    AddDp(cpu, 0xc306, PLACE_IN_TABLE);
    Tax(cpu, 0xc309);
    LdaLongX(cpu, 0xc30a, AWARD_LEAD_FINALES);
    StaDp(cpu, 0xc30e, DANCE);
    LdaLongX(cpu, 0xc310, AWARD_LEAD_FINALES + 1);
    StaDp(cpu, 0xc314, DANCE + 1);
    return JmlAway(cpu, 0xc316, HANDLER_ADDRESS);
    }
}

/* $85:C33D: Clone 3, the dancer to the left. Splits off Kirby, makes his shadow, and after
 * 60 frames starts the dance for everybody and the music ten frames later. Then the
 * dance and the finale of this course, or the tie dance ($83:F1DE). */
static RecompReturn AwardLeftDance(CpuState *cpu) {
    enum { FINALE = 0xc3e7 };
    GUEST_RESUMABLE {
    /* Step out 24 pixels to the left. */
    SetAbsY(cpu, 0xc33d, DANCER_NUMBER, 2);
    LdaAbsY(cpu, 0xc343, TASK_SCREEN_X);
    SubImm(cpu, 0xc346, 0x18);
    StaAbsY(cpu, 0xc34a, TASK_SCREEN_X);
    SetTaskReturnBehindJump(cpu, 0xc34d, AwardLeftDance);
    return JmlBody(cpu, 0xc359, AwardDancerSplit);
    /* His shadow. */
case 0xc35d:
    GUEST_CALL(CreateTask(cpu, 0xc35d, TASK_AWARD_KIRBY_ONE));
    SetAbsY(cpu, 0xc364, TASK_CLONE_NUMBER, CLONE_LEFT_SHADOW);
    LdaDp(cpu, 0xc36a, DP_TASK);
    StaAbsY(cpu, 0xc36c, SHADOW_DANCER);
    Tay(cpu, 0xc36f);
    /* When all stand in line the dance starts for all, and the music a little later. */
    SLEEP(0xc370, 59);
    SetTaskUpdate(cpu, 0xc377, AT(AwardMusicStart));
    SetAbsY(cpu, 0xc383, DANCER_MUSIC_DELAY, 0xa);
    IncAbs(cpu, 0xc389, AWARD_DANCE_STATE);
    /* A tie has one dance for all courses. */
    LdaAbs(cpu, 0xc38c, MATCH_LEAD);
    CmpImm(cpu, 0xc38f, LEAD_TIE);
    if (!Bne(cpu, 0xc392)) {
        return JmlTo(cpu, 0xc394, AT(TieDanceLeft));
    }
    /* The dance of the course; it comes back to the finale. */
    SetTaskReturn(cpu, 0xc398, WITHIN(AwardLeftDance, FINALE));
    LdaAbs(cpu, 0xc3a4, AWARD_COURSE);
    LsrA(cpu, 0xc3a7);
    CmpImm(cpu, 0xc3a8, AWARD_COURSES);
    while (Bcs(cpu, 0xc3ab)) {}
    StaDp(cpu, 0xc3ad, PLACE_IN_TABLE);
    AslA(cpu, 0xc3af);
    AddDp(cpu, 0xc3b0, PLACE_IN_TABLE);
    Tax(cpu, 0xc3b3);
    LdaLongX(cpu, 0xc3b4, AWARD_LEFT_DANCES);
    StaDp(cpu, 0xc3b8, DANCE);
    LdaLongX(cpu, 0xc3ba, AWARD_LEFT_DANCES + 1);
    StaDp(cpu, 0xc3be, DANCE + 1);
    return JmlAway(cpu, 0xc3c0, HANDLER_ADDRESS);
    /* The finale of the course. */
case 0xc3e7:
    LdaAbs(cpu, 0xc3e7, AWARD_COURSE);
    LsrA(cpu, 0xc3ea);
    CmpImm(cpu, 0xc3eb, AWARD_COURSES);
    while (Bcs(cpu, 0xc3ee)) {}
    StaDp(cpu, 0xc3f0, PLACE_IN_TABLE);
    AslA(cpu, 0xc3f2);
    AddDp(cpu, 0xc3f3, PLACE_IN_TABLE);
    Tax(cpu, 0xc3f6);
    LdaLongX(cpu, 0xc3f7, AWARD_LEFT_FINALES);
    StaDp(cpu, 0xc3fb, DANCE);
    LdaLongX(cpu, 0xc3fd, AWARD_LEFT_FINALES + 1);
    StaDp(cpu, 0xc401, DANCE + 1);
    return JmlAway(cpu, 0xc403, HANDLER_ADDRESS);
    }
}

/* $85:C42A: Update routine that starts the music of the ceremony when DANCER_MUSIC_DELAY
 * has counted down, once. */
static RecompReturn AwardMusicStart(CpuState *cpu) {
    DecTask(cpu, 0xc42a, DANCER_MUSIC_DELAY);
    if (!Bne(cpu, 0xc42e)) {
        SetAbsY(cpu, 0xc430, TASK_CALLBACK_PC, 0);
        GUEST_CALL(PlayMusic(cpu, 0xc436, MUSIC_AWARD_DANCE));
    }
    return Rtl(cpu, 0xc43d);
}

/* $85:C43E: Clone 2, the dancer to the right: as the left one, but he does not start the
 * dance. Tie dance at $83:F55A. */
static RecompReturn AwardRightDance(CpuState *cpu) {
    enum { FINALE = 0xc4d3 };
    GUEST_RESUMABLE {
    /* Step out 24 pixels to the right. */
    SetAbsY(cpu, 0xc43e, DANCER_NUMBER, 3);
    LdaAbsY(cpu, 0xc444, TASK_SCREEN_X);
    AddImm(cpu, 0xc447, 0x18);
    StaAbsY(cpu, 0xc44b, TASK_SCREEN_X);
    SetTaskReturnBehindJump(cpu, 0xc44e, AwardRightDance);
    return JmlBody(cpu, 0xc45a, AwardDancerSplit);
    /* His shadow. */
case 0xc45e:
    GUEST_CALL(CreateTask(cpu, 0xc45e, TASK_AWARD_KIRBY_ONE));
    SetAbsY(cpu, 0xc465, TASK_CLONE_NUMBER, CLONE_RIGHT_SHADOW);
    LdaDp(cpu, 0xc46b, DP_TASK);
    StaAbsY(cpu, 0xc46d, SHADOW_DANCER);
    Tay(cpu, 0xc470);
    SLEEP(0xc471, 59);
    /* A tie has one dance for all courses. */
    LdaAbs(cpu, 0xc478, MATCH_LEAD);
    CmpImm(cpu, 0xc47b, LEAD_TIE);
    if (!Bne(cpu, 0xc47e)) {
        return JmlTo(cpu, 0xc480, AT(TieDanceRight));
    }
    /* The dance of the course; it comes back to the finale. */
    SetTaskReturn(cpu, 0xc484, WITHIN(AwardRightDance, FINALE));
    LdaAbs(cpu, 0xc490, AWARD_COURSE);
    LsrA(cpu, 0xc493);
    CmpImm(cpu, 0xc494, AWARD_COURSES);
    while (Bcs(cpu, 0xc497)) {}
    StaDp(cpu, 0xc499, PLACE_IN_TABLE);
    AslA(cpu, 0xc49b);
    AddDp(cpu, 0xc49c, PLACE_IN_TABLE);
    Tax(cpu, 0xc49f);
    LdaLongX(cpu, 0xc4a0, AWARD_RIGHT_DANCES);
    StaDp(cpu, 0xc4a4, DANCE);
    LdaLongX(cpu, 0xc4a6, AWARD_RIGHT_DANCES + 1);
    StaDp(cpu, 0xc4aa, DANCE + 1);
    return JmlAway(cpu, 0xc4ac, HANDLER_ADDRESS);
    /* The finale of the course. */
case 0xc4d3:
    LdaAbs(cpu, 0xc4d3, AWARD_COURSE);
    LsrA(cpu, 0xc4d6);
    CmpImm(cpu, 0xc4d7, AWARD_COURSES);
    while (Bcs(cpu, 0xc4da)) {}
    StaDp(cpu, 0xc4dc, PLACE_IN_TABLE);
    AslA(cpu, 0xc4de);
    AddDp(cpu, 0xc4df, PLACE_IN_TABLE);
    Tax(cpu, 0xc4e2);
    LdaLongX(cpu, 0xc4e3, AWARD_RIGHT_FINALES);
    StaDp(cpu, 0xc4e7, DANCE);
    LdaLongX(cpu, 0xc4e9, AWARD_RIGHT_FINALES + 1);
    StaDp(cpu, 0xc4ed, DANCE + 1);
    return JmlAway(cpu, 0xc4ef, HANDLER_ADDRESS);
    }
}

/* $85:C516: Task subroutine: Kirby falls onto the stage in a rolling spin,
 * lands, makes task $92, which writes the scores on the screen, and stands. The caller has
 * set his sideways drift. */
static RecompReturn AwardFallIn(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Fall and roll, a new picture every six frames. */
    TASK_PULLED(0xc516, 0xc0, 0x18);
    LdaImm(cpu, 0xc51c, 0);
    GUEST_CALL(JsrBody(cpu, 0xc51f, AwardPoseRoll));
    SLEEP(0xc522, 5);
    LdaImm(cpu, 0xc529, 0x100);
    GUEST_CALL(JsrBody(cpu, 0xc52c, AwardPoseRoll));
    SLEEP(0xc52f, 5);
    LdaImm(cpu, 0xc536, 0x200);
    GUEST_CALL(JsrBody(cpu, 0xc539, AwardPoseRoll));
    SLEEP(0xc53c, 5);
    LdaImm(cpu, 0xc543, 0x300);
    GUEST_CALL(JsrBody(cpu, 0xc546, AwardPoseRoll));
    SLEEP(0xc549, 5);
    LdaImm(cpu, 0xc550, 0x400);
    GUEST_CALL(JsrBody(cpu, 0xc553, AwardPoseRoll));
    SLEEP(0xc556, 5);
    LdaImm(cpu, 0xc55d, 0x500);
    GUEST_CALL(JsrBody(cpu, 0xc560, AwardPoseRoll));
    SLEEP(0xc563, 29);
    /* On the ground: stop, squash and thud. */
    TASK_DRIFT(0xc56a, 0, 0);
    TASK_PULLED(0xc571, 0, 0);
    LdaImm(cpu, 0xc577, 0x600);
    GUEST_CALL(JsrBody(cpu, 0xc57a, AwardPoseRoll));
    GUEST_CALL(PlaySound(cpu, 0xc57d, 0x2));
    LdyDp(cpu, 0xc584, DP_TASK);
    SLEEP(0xc586, 5);
    /* The scores appear; stand for 45 frames. */
    GUEST_CALL(CreateTask(cpu, 0xc58d, TASK_AWARD_SCORES));
    GUEST_CALL(JslBody(cpu, 0xc594, AwardPoseStand));
    SLEEP(0xc598, 44);
    LdaAbsY(cpu, 0xc59f, TASK_RETURN_PC);
    StaDp(cpu, 0xc5a2, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0xc5a4, TASK_RETURN_BANK);
    StaDp(cpu, 0xc5a7, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0xc5a9, TASK_ENTRY);
    }
}

/* $85:C5AC: The loser falls in behind the winner, rolls to a stop, and then pants without
 * end: three quick bows and a pause of 45 frames. */
static RecompReturn AwardLoserPant(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Behind the winner. */
    SetAbsY(cpu, 0xc5ac, TASK_SPRITE_BUCKET, 6);
    TASK_PULLED(0xc5b2, 0xc0, 0x18);
    LdaImm(cpu, 0xc5b8, 0);
    GUEST_CALL(JsrBody(cpu, 0xc5bb, AwardPoseRoll));
    SLEEP(0xc5be, 5);
    LdaImm(cpu, 0xc5c5, 0x100);
    GUEST_CALL(JsrBody(cpu, 0xc5c8, AwardPoseRoll));
    SLEEP(0xc5cb, 5);
    LdaImm(cpu, 0xc5d2, 0x200);
    GUEST_CALL(JsrBody(cpu, 0xc5d5, AwardPoseRoll));
    SLEEP(0xc5d8, 5);
    LdaImm(cpu, 0xc5df, 0x300);
    GUEST_CALL(JsrBody(cpu, 0xc5e2, AwardPoseRoll));
    SLEEP(0xc5e5, 5);
    /* Slower: he rolls on to a stop. */
    LdaImm(cpu, 0xc5ec, 0x400);
    GUEST_CALL(JsrBody(cpu, 0xc5ef, AwardPoseRoll));
    SLEEP(0xc5f2, 7);
    LdaImm(cpu, 0xc5f9, 0x500);
    GUEST_CALL(JsrBody(cpu, 0xc5fc, AwardPoseRoll));
    SLEEP(0xc5ff, 7);
    LdaImm(cpu, 0xc606, 0x100);
    GUEST_CALL(JsrBody(cpu, 0xc609, AwardPoseRoll));
    SLEEP(0xc60c, 7);
    LdaImm(cpu, 0xc613, 0x200);
    GUEST_CALL(JsrBody(cpu, 0xc616, AwardPoseRoll));
    SLEEP(0xc619, 7);
    /* Sit still for 16 frames. */
    TASK_DRIFT(0xc620, 0, 0);
    TASK_PULLED(0xc627, 0, 0);
    SLEEP(0xc62d, 15);
    for (;;) {
        /* Bow: a pixel down in the mirrored or plain picture of the player. */
        LdxAbsY(cpu, 0xc634, DANCER_PLAYER);
        if (!Beq(cpu, 0xc637)) {
            LdyImm(cpu, 0xc639, 0x101);
            Bra(cpu, 0xc63c);
        } else {
            LdyImm(cpu, 0xc63e, 0x100);
        }
        LdaImm(cpu, 0xc641, 3);
        GUEST_CALL(JslBody(cpu, 0xc644, AwardPoseSet));
        IncTask(cpu, 0xc648, TASK_SCREEN_Y);
        IncAbsX(cpu, 0xc64c, TASK_SCREEN_Y);
        SLEEP(0xc64f, 3);
        /* And up again. */
        DecTask(cpu, 0xc656, TASK_SCREEN_Y);
        DecAbsX(cpu, 0xc65a, TASK_SCREEN_Y);
        LdaImm(cpu, 0xc65d, 0x200);
        GUEST_CALL(JsrBody(cpu, 0xc660, AwardPoseRoll));
        SLEEP(0xc663, 3);
        /* Three bows, then a pause. */
        LdaAbsY(cpu, 0xc66a, TASK_LOOPS_A);
        if (!Bne(cpu, 0xc66d)) SetAbsY(cpu, 0xc66f, TASK_LOOPS_A, 2);
        DecTask(cpu, 0xc675, TASK_LOOPS_A);
        if (!Beq(cpu, 0xc679)) {
            JmpAbs(cpu, 0xc67b);
            continue;
        }
        SLEEP(0xc67e, 44);
        Bra(cpu, 0xc685);
    }
    }
}

/* $85:C687: Task subroutine as AwardFallIn, for a tie: both players land in the same frame,
 * so AWARD_SCORES_SHOWN lets only the first make task $92. */
static RecompReturn AwardFallInTie(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Fall and roll, a new picture every six frames. */
    TASK_PULLED(0xc687, 0xc0, 0x18);
    LdaImm(cpu, 0xc68d, 0);
    GUEST_CALL(JsrBody(cpu, 0xc690, AwardPoseRoll));
    SLEEP(0xc693, 5);
    LdaImm(cpu, 0xc69a, 0x100);
    GUEST_CALL(JsrBody(cpu, 0xc69d, AwardPoseRoll));
    SLEEP(0xc6a0, 5);
    LdaImm(cpu, 0xc6a7, 0x200);
    GUEST_CALL(JsrBody(cpu, 0xc6aa, AwardPoseRoll));
    SLEEP(0xc6ad, 5);
    LdaImm(cpu, 0xc6b4, 0x300);
    GUEST_CALL(JsrBody(cpu, 0xc6b7, AwardPoseRoll));
    SLEEP(0xc6ba, 5);
    LdaImm(cpu, 0xc6c1, 0x400);
    GUEST_CALL(JsrBody(cpu, 0xc6c4, AwardPoseRoll));
    SLEEP(0xc6c7, 5);
    LdaImm(cpu, 0xc6ce, 0x500);
    GUEST_CALL(JsrBody(cpu, 0xc6d1, AwardPoseRoll));
    SLEEP(0xc6d4, 29);
    /* On the ground: stop, squash and thud. */
    TASK_DRIFT(0xc6db, 0, 0);
    TASK_PULLED(0xc6e2, 0, 0);
    LdaImm(cpu, 0xc6e8, 0x600);
    GUEST_CALL(JsrBody(cpu, 0xc6eb, AwardPoseRoll));
    GUEST_CALL(PlaySound(cpu, 0xc6ee, 0x2));
    LdyDp(cpu, 0xc6f5, DP_TASK);
    SLEEP(0xc6f7, 15);
    GUEST_CALL(JslBody(cpu, 0xc6fe, AwardPoseStand));
    /* Only one of the two brings up the scores. */
    LdaAbs(cpu, 0xc702, AWARD_SCORES_SHOWN);
    if (!Bne(cpu, 0xc705)) {
        GUEST_CALL(CreateTask(cpu, 0xc707, TASK_AWARD_SCORES));
        IncAbs(cpu, 0xc70e, AWARD_SCORES_SHOWN);
        LdyDp(cpu, 0xc711, DP_TASK);
    }
    SLEEP(0xc713, 44);
    LdaAbsY(cpu, 0xc71a, TASK_RETURN_PC);
    StaDp(cpu, 0xc71d, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0xc71f, TASK_RETURN_BANK);
    StaDp(cpu, 0xc722, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0xc724, TASK_ENTRY);
    }
}

/* $85:C727: Clone 1 of player 1's Kirby: his shadow. */
static RecompReturn AwardKirbyOneShadow(CpuState *cpu) {
    Tyx(cpu, 0xc727);
    StzAbsX(cpu, 0xc728, SHADOW_PLAYER);
    Bra(cpu, 0xc72b);
    return AwardKirbyShadow(cpu);
}

/* $85:C72D: Clone 1 of player 2's Kirby: his shadow. */
static RecompReturn AwardKirbyTwoShadow(CpuState *cpu) {
    SetAbsY(cpu, 0xc72d, SHADOW_PLAYER, 1);
    return AwardKirbyShadow(cpu);
}

/* $85:C733: The rest of both. The shadow stays on the floor under Kirby until he is ready
 * and the dance starts; from then on it runs its own list of moves, made to fit his. */
static RecompReturn AwardKirbyShadow(CpuState *cpu) {
    enum { FINALE = 0xc7cb };
    GUEST_RESUMABLE {
    /* The loser's shadow lies further back on the floor. */
    GUEST_CALL(JsrBody(cpu, 0xc733, AwardShadowSet));
    LdaImm(cpu, 0xc736, 0xa8);
    LdxAbsY(cpu, 0xc739, SHADOW_IN_FRONT);
    if (!Bne(cpu, 0xc73c)) LdaImm(cpu, 0xc73e, 0x98);
    StaAbsY(cpu, 0xc741, TASK_SCREEN_Y);
    for (;;) {
        /* Wait until Kirby is ready and the dance starts. */
        SLEEP(0xc744, 0);
        LdxAbsY(cpu, 0xc74b, SHADOW_DANCER);
        LdaAbsX(cpu, 0xc74e, DANCER_SHADOW_FREE);
        if (!Beq(cpu, 0xc751)) {
            LdaAbs(cpu, 0xc753, AWARD_DANCE_STATE);
            if (!Beq(cpu, 0xc756)) break;
        }
    }
    /* From here it moves by itself. */
    GUEST_CALL(JsrBody(cpu, 0xc758, AwardShadowPlace));
    SetTaskDraw(cpu, 0xc75b, AT(AwardDancerDraw));
    /* A tie has its own list for each player. */
    LdaAbs(cpu, 0xc767, MATCH_LEAD);
    CmpImm(cpu, 0xc76a, LEAD_TIE);
    if (!Bne(cpu, 0xc76d)) {
        LdaAbsY(cpu, 0xc76f, SHADOW_PLAYER);
        if (!Bne(cpu, 0xc772)) {
            return JmlTo(cpu, 0xc774, AT(TieDancePlayerOneShadow));
        }
        return JmlTo(cpu, 0xc778, AT(TieDancePlayerTwoShadow));
    }
    /* The moves of the course. */
    SetTaskReturn(cpu, 0xc77c, WITHIN(AwardKirbyShadow, FINALE));
    LdaAbs(cpu, 0xc788, AWARD_COURSE);
    LsrA(cpu, 0xc78b);
    CmpImm(cpu, 0xc78c, AWARD_COURSES);
    while (Bcs(cpu, 0xc78f)) {}
    StaDp(cpu, 0xc791, PLACE_IN_TABLE);
    AslA(cpu, 0xc793);
    AddDp(cpu, 0xc794, PLACE_IN_TABLE);
    Tax(cpu, 0xc797);
    LdaLongX(cpu, 0xc798, AWARD_SHADOW_DANCES);
    StaDp(cpu, 0xc79c, DANCE);
    LdaLongX(cpu, 0xc79e, AWARD_SHADOW_DANCES + 1);
    StaDp(cpu, 0xc7a2, DANCE + 1);
    return JmlAway(cpu, 0xc7a4, HANDLER_ADDRESS);
    /* Meet the dancer again, then the moves of the finale. */
case 0xc7cb:
    GUEST_CALL(JslBody(cpu, 0xc7cb, AwardShadowToParent));
    LdaAbs(cpu, 0xc7cf, AWARD_COURSE);
    LsrA(cpu, 0xc7d2);
    CmpImm(cpu, 0xc7d3, AWARD_COURSES);
    while (Bcs(cpu, 0xc7d6)) {}
    StaDp(cpu, 0xc7d8, PLACE_IN_TABLE);
    AslA(cpu, 0xc7da);
    AddDp(cpu, 0xc7db, PLACE_IN_TABLE);
    Tax(cpu, 0xc7de);
    LdaLongX(cpu, 0xc7df, AWARD_SHADOW_FINALES);
    StaDp(cpu, 0xc7e3, DANCE);
    LdaLongX(cpu, 0xc7e5, AWARD_SHADOW_FINALES + 1);
    StaDp(cpu, 0xc7e9, DANCE + 1);
    return JmlAway(cpu, 0xc7eb, HANDLER_ADDRESS);
    }
}

/* $85:C812: Clone 5: the shadow of the left dancer. Waits for the start of the dance and
 * moves by its own list. */
static RecompReturn AwardLeftShadow(CpuState *cpu) {
    enum { FINALE = 0xc88b };
    GUEST_RESUMABLE {
    /* Lie still until the dance starts. */
    GUEST_CALL(JsrBody(cpu, 0xc812, AwardShadowPlace));
    do {
        SLEEP(0xc815, 0);
        LdaAbs(cpu, 0xc81c, AWARD_DANCE_STATE);
    } while (Beq(cpu, 0xc81f));
    GUEST_CALL(JsrBody(cpu, 0xc821, AwardShadowPlace));
    SetTaskDraw(cpu, 0xc824, AT(AwardDancerDraw));
    /* A tie has its own list. */
    LdaAbs(cpu, 0xc830, MATCH_LEAD);
    CmpImm(cpu, 0xc833, LEAD_TIE);
    if (!Bne(cpu, 0xc836)) {
        return JmlTo(cpu, 0xc838, AT(TieDanceLeftShadow));
    }
    /* The moves of the course. */
    SetTaskReturn(cpu, 0xc83c, WITHIN(AwardLeftShadow, FINALE));
    LdaAbs(cpu, 0xc848, AWARD_COURSE);
    LsrA(cpu, 0xc84b);
    CmpImm(cpu, 0xc84c, AWARD_COURSES);
    while (Bcs(cpu, 0xc84f)) {}
    StaDp(cpu, 0xc851, PLACE_IN_TABLE);
    AslA(cpu, 0xc853);
    AddDp(cpu, 0xc854, PLACE_IN_TABLE);
    Tax(cpu, 0xc857);
    LdaLongX(cpu, 0xc858, AWARD_LEFT_SHADOW_DANCES);
    StaDp(cpu, 0xc85c, DANCE);
    LdaLongX(cpu, 0xc85e, AWARD_LEFT_SHADOW_DANCES + 1);
    StaDp(cpu, 0xc862, DANCE + 1);
    return JmlAway(cpu, 0xc864, HANDLER_ADDRESS);
    /* Meet the dancer again, then the moves of the finale. */
case 0xc88b:
    GUEST_CALL(JslBody(cpu, 0xc88b, AwardShadowToParent));
    LdaAbs(cpu, 0xc88f, AWARD_COURSE);
    LsrA(cpu, 0xc892);
    CmpImm(cpu, 0xc893, AWARD_COURSES);
    while (Bcs(cpu, 0xc896)) {}
    StaDp(cpu, 0xc898, PLACE_IN_TABLE);
    AslA(cpu, 0xc89a);
    AddDp(cpu, 0xc89b, PLACE_IN_TABLE);
    Tax(cpu, 0xc89e);
    LdaLongX(cpu, 0xc89f, AWARD_LEFT_SHADOW_FINALES);
    StaDp(cpu, 0xc8a3, DANCE);
    LdaLongX(cpu, 0xc8a5, AWARD_LEFT_SHADOW_FINALES + 1);
    StaDp(cpu, 0xc8a9, DANCE + 1);
    return JmlAway(cpu, 0xc8ab, HANDLER_ADDRESS);
    }
}

/* $85:C8D2: Clone 4: the shadow of the right dancer. */
static RecompReturn AwardRightShadow(CpuState *cpu) {
    enum { FINALE = 0xc94b };
    GUEST_RESUMABLE {
    /* Lie still until the dance starts. */
    GUEST_CALL(JsrBody(cpu, 0xc8d2, AwardShadowPlace));
    do {
        SLEEP(0xc8d5, 0);
        LdaAbs(cpu, 0xc8dc, AWARD_DANCE_STATE);
    } while (Beq(cpu, 0xc8df));
    GUEST_CALL(JsrBody(cpu, 0xc8e1, AwardShadowPlace));
    SetTaskDraw(cpu, 0xc8e4, AT(AwardDancerDraw));
    /* A tie has its own list. */
    LdaAbs(cpu, 0xc8f0, MATCH_LEAD);
    CmpImm(cpu, 0xc8f3, LEAD_TIE);
    if (!Bne(cpu, 0xc8f6)) {
        return JmlTo(cpu, 0xc8f8, AT(TieDanceRightShadow));
    }
    /* The moves of the course. */
    SetTaskReturn(cpu, 0xc8fc, WITHIN(AwardRightShadow, FINALE));
    LdaAbs(cpu, 0xc908, AWARD_COURSE);
    LsrA(cpu, 0xc90b);
    CmpImm(cpu, 0xc90c, AWARD_COURSES);
    while (Bcs(cpu, 0xc90f)) {}
    StaDp(cpu, 0xc911, PLACE_IN_TABLE);
    AslA(cpu, 0xc913);
    AddDp(cpu, 0xc914, PLACE_IN_TABLE);
    Tax(cpu, 0xc917);
    LdaLongX(cpu, 0xc918, AWARD_RIGHT_SHADOW_DANCES);
    StaDp(cpu, 0xc91c, DANCE);
    LdaLongX(cpu, 0xc91e, AWARD_RIGHT_SHADOW_DANCES + 1);
    StaDp(cpu, 0xc922, DANCE + 1);
    return JmlAway(cpu, 0xc924, HANDLER_ADDRESS);
    /* Meet the dancer again, then the moves of the finale. */
case 0xc94b:
    GUEST_CALL(JslBody(cpu, 0xc94b, AwardShadowToParent));
    LdaAbs(cpu, 0xc94f, AWARD_COURSE);
    LsrA(cpu, 0xc952);
    CmpImm(cpu, 0xc953, AWARD_COURSES);
    while (Bcs(cpu, 0xc956)) {}
    StaDp(cpu, 0xc958, PLACE_IN_TABLE);
    AslA(cpu, 0xc95a);
    AddDp(cpu, 0xc95b, PLACE_IN_TABLE);
    Tax(cpu, 0xc95e);
    LdaLongX(cpu, 0xc95f, AWARD_RIGHT_SHADOW_FINALES);
    StaDp(cpu, 0xc963, DANCE);
    LdaLongX(cpu, 0xc965, AWARD_RIGHT_SHADOW_FINALES + 1);
    StaDp(cpu, 0xc969, DANCE + 1);
    return JmlAway(cpu, 0xc96b, HANDLER_ADDRESS);
    }
}

/* $85:C992: Y = shadow. Put it at the place of its dancer and give it the picture
 * and draw routine of a shadow. */
static RecompReturn AwardShadowPlace(CpuState *cpu) {
    LdxAbsY(cpu, 0xc992, SHADOW_DANCER);
    LdaAbsX(cpu, 0xc995, TASK_SCREEN_X);
    StaAbsY(cpu, 0xc998, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xc99b, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xc99e, TASK_SCREEN_Y);
    return AwardShadowSet(cpu);
}

/* $85:C9A1: Y = task. Give it the picture of a shadow, the hindmost sprite bucket, and the
 * draw routine that follows the dancer sideways only. */
static RecompReturn AwardShadowSet(CpuState *cpu) {
    SetAbsY(cpu, 0xc9a1, TASK_SPRITE_BUCKET, 8);
    SetTaskDraw(cpu, 0xc9a7, AT(AwardShadowDraw));
    SetAbsY(cpu, 0xc9b3, TASK_ANIMATION, LAYOUT_DANCER_SHADOW);
    return Rts(cpu, 0xc9b9);
}

/* $85:C9BA: Task subroutine: make the left and right dancer (clones 3 and
 * 2 of the same type) at Kirby's place and wait 88 frames while they step out. */
static RecompReturn AwardDancersSplit(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xc9ba, 3);
    LdxImm(cpu, 0xc9bd, 2);
    do {
        /* Of the same type and player as this Kirby, at his place. */
        Phx(cpu, 0xc9c0);
        Pha(cpu, 0xc9c1);
        LdaAbsY(cpu, 0xc9c2, TASK_TYPE);
        GUEST_CALL(JslGuest(cpu, 0xc9c5, AT(KdcHleTaskCreate)));
        Tyx(cpu, 0xc9c9);
        LdyDp(cpu, 0xc9ca, DP_TASK);
        LdaAbsY(cpu, 0xc9cc, DANCER_PLAYER);
        StaAbsX(cpu, 0xc9cf, DANCER_PLAYER);
        GUEST_CALL(JsrBody(cpu, 0xc9d2, AwardPlaceCopy));
        Pla(cpu, 0xc9d5);
        StaAbsX(cpu, 0xc9d6, TASK_CLONE_NUMBER);
        DecA(cpu, 0xc9d9);
        Plx(cpu, 0xc9da);
        Dex(cpu, 0xc9db);
    } while (Bne(cpu, 0xc9dc));
    SLEEP(0xc9de, 87);
    LdaAbsY(cpu, 0xc9e5, TASK_RETURN_PC);
    StaDp(cpu, 0xc9e8, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0xc9ea, TASK_RETURN_BANK);
    StaDp(cpu, 0xc9ed, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0xc9ef, TASK_ENTRY);
    }
}

/* $85:C9F2: Task $96: a small star of the split. Jumps by the clone number: 0 and 1 circle
 * beside the new dancer, 2-5 burst from him when he appears. */
static RecompReturn AwardSplitStarTask(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xc9f2, TaskMotionClear));
    SetAbsY(cpu, 0xc9f6, TASK_LAYOUTS, LAYOUTS_SPLIT_STAR);
    SetTaskDraw(cpu, 0xc9fc, AT(TaskMotionDrawScreen));
    LdaAbsY(cpu, 0xca08, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0xca0b, 6);
    while (Bcs(cpu, 0xca0e)) {}
    AslA(cpu, 0xca10);
    Tax(cpu, 0xca11);
    return JmpTableAway(cpu, 0xca12, SPLIT_STARS);
}

/* $85:CA21: Task subroutine: a new dancer appears. He and two stars circle
 * for about 30 frames, then four stars burst and Kirby stands at the place where the task
 * started. */
static RecompReturn AwardDancerSplit(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Two stars that circle with him, one bucket in front. */
    LdaImm(cpu, 0xca21, 1);
    do {
        Pha(cpu, 0xca24);
        GUEST_CALL(CreateTask(cpu, 0xca25, TASK_AWARD_SPLIT_STAR));
        Tyx(cpu, 0xca2c);
        LdyDp(cpu, 0xca2d, DP_TASK);
        GUEST_CALL(JsrBody(cpu, 0xca2f, AwardPlaceCopy));
        DecAbsX(cpu, 0xca32, TASK_SPRITE_BUCKET);
        Pla(cpu, 0xca35);
        StaAbsX(cpu, 0xca36, TASK_CLONE_NUMBER);
        DecA(cpu, 0xca39);
    } while (Bpl(cpu, 0xca3a));
    /* Remember where he shall stand. */
    LdaAbsY(cpu, 0xca3c, TASK_SCREEN_X);
    StaAbsY(cpu, 0xca3f, DANCER_HOME_X);
    LdaAbsY(cpu, 0xca42, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xca45, DANCER_HOME_Y);
    SubImm(cpu, 0xca48, 9);
    StaAbsY(cpu, 0xca4c, TASK_SCREEN_Y);
    /* He is a star as well for now, and flies a circle. */
    SetTaskDraw(cpu, 0xca4f, AT(TaskMotionDrawScreen));
    GUEST_CALL(PlaySound(cpu, 0xca5b, 0x2e));
    LdyDp(cpu, 0xca62, DP_TASK);
    SetAbsY(cpu, 0xca64, TASK_LAYOUTS, LAYOUTS_SPLIT_STAR);
    TASK_MOVE(0xca6a, 0, -0xc00, 2, -0x16);
    SHOW_FRAME(0xca73, 0x18, 1);
    SHOW_FRAME(0xca78, 0x1c, 0);
    SHOW_FRAME(0xca7d, 0x11, 2);
    SHOW_FRAME(0xca82, 0xa, 1);
    SHOW_FRAME(0xca87, 0xe, 0);
    SHOW_FRAME(0xca8c, 7, 0);
    SHOW_FRAME(0xca91, 3, 1);
    SHOW_FRAME(0xca96, 0x18, 1);
    SHOW_FRAME(0xca9b, 0x1c, 0);
    SHOW_FRAME(0xcaa0, 0x11, 2);
    SHOW_FRAME(0xcaa5, 9, 1);
    SHOW_FRAME(0xcaaa, 0xe, 0);
    SHOW_FRAME(0xcaaf, 6, 0);
    SHOW_FRAME(0xcab4, 3, 1);
    /* The flash. */
    TASK_MOVE(0xcab9, 0, 0, 0, 0);
    SHOW_FRAME(0xcac2, 0x20, 1);
    /* Four stars burst from it. */
    LdyImm(cpu, 0xcac7, 4);
    LdaImm(cpu, 0xcaca, 5);
    do {
        Phy(cpu, 0xcacd);
        Pha(cpu, 0xcace);
        GUEST_CALL(CreateTask(cpu, 0xcacf, TASK_AWARD_SPLIT_STAR));
        Tyx(cpu, 0xcad6);
        LdyDp(cpu, 0xcad7, DP_TASK);
        GUEST_CALL(JsrBody(cpu, 0xcad9, AwardPlaceCopy));
        LdaAbsX(cpu, 0xcadc, TASK_SCREEN_Y);
        SubImm(cpu, 0xcadf, 3);
        StaAbsX(cpu, 0xcae3, TASK_SCREEN_Y);
        DecAbsX(cpu, 0xcae6, TASK_SPRITE_BUCKET);
        Pla(cpu, 0xcae9);
        StaAbsX(cpu, 0xcaea, TASK_CLONE_NUMBER);
        DecA(cpu, 0xcaed);
        Ply(cpu, 0xcaee);
        Dey(cpu, 0xcaef);
    } while (Bne(cpu, 0xcaf0));
    /* Kirby stands at the place he started from. */
    LdyDp(cpu, 0xcaf2, DP_TASK);
    LdaAbsY(cpu, 0xcaf4, DANCER_HOME_X);
    StaAbsY(cpu, 0xcaf7, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xcafa, DANCER_HOME_Y);
    StaAbsY(cpu, 0xcafd, TASK_SCREEN_Y);
    SetTaskDraw(cpu, 0xcb00, AT(AwardDancerDraw));
    LdxAbsY(cpu, 0xcb0c, DANCER_PLAYER);
    LdyImm(cpu, 0xcb0f, 0);
    LdaImm(cpu, 0xcb12, 0);
    GUEST_CALL(JslBody(cpu, 0xcb15, AwardPoseSet));
    SLEEP(0xcb19, 1);
    GUEST_CALL(JslBody(cpu, 0xcb20, AwardPoseStand));
    LdaAbsY(cpu, 0xcb24, TASK_RETURN_PC);
    StaDp(cpu, 0xcb27, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0xcb29, TASK_RETURN_BANK);
    StaDp(cpu, 0xcb2c, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0xcb2e, TASK_ENTRY);
    }
}

/* $85:CB31: Clone 0: a coloured star that circles, starting at the left. */
static RecompReturn AwardSplitStarLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Start six pixels to the left; one and a half circles in colours. */
    LdaAbsY(cpu, 0xcb31, TASK_SCREEN_X);
    SubImm(cpu, 0xcb34, 6);
    StaAbsY(cpu, 0xcb38, TASK_SCREEN_X);
    DecTask(cpu, 0xcb3b, TASK_SCREEN_Y);
    TASK_MOVE(0xcb3f, 0x40, -0xc00, 2, -0x16);
    SHOW_FRAME(0xcb48, 0x10, 2);
    SHOW_FRAME(0xcb4d, 0xd, 0);
    SHOW_FRAME(0xcb52, 9, 1);
    SHOW_FRAME(0xcb57, 2, 1);
    SHOW_FRAME(0xcb5c, 6, 1);
    SHOW_FRAME(0xcb61, 0x17, 0);
    SHOW_FRAME(0xcb66, 0x18, 1);
    SHOW_FRAME(0xcb6b, 0x10, 2);
    SHOW_FRAME(0xcb70, 0xd, 0);
    SHOW_FRAME(0xcb75, 9, 1);
    SHOW_FRAME(0xcb7a, 2, 1);
    SHOW_FRAME(0xcb7f, 6, 1);
    SHOW_FRAME(0xcb84, 0x17, 0);
    SHOW_FRAME(0xcb89, 0x18, 1);
    LdyDp(cpu, 0xcb8e, DP_TASK);
    return JmlBody(cpu, 0xcb90, KdcHleTaskFree);
    }
}

/* $85:CB94: Clone 1: a coloured star that circles, starting at the right. */
static RecompReturn AwardSplitStarRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Start seven pixels to the right; one and a half circles in colours. */
    LdaAbsY(cpu, 0xcb94, TASK_SCREEN_X);
    AddImm(cpu, 0xcb97, 7);
    StaAbsY(cpu, 0xcb9b, TASK_SCREEN_X);
    DecTask(cpu, 0xcb9e, TASK_SCREEN_Y);
    TASK_MOVE(0xcba2, 0xa0, -0xc00, 2, -0x16);
    SHOW_FRAME(0xcbab, 8, 1);
    SHOW_FRAME(0xcbb0, 0xc, 0);
    SHOW_FRAME(0xcbb5, 5, 0);
    SHOW_FRAME(0xcbba, 1, 1);
    SHOW_FRAME(0xcbbf, 0x1a, 2);
    SHOW_FRAME(0xcbc4, 0x17, 0);
    SHOW_FRAME(0xcbc9, 0x13, 1);
    SHOW_FRAME(0xcbce, 9, 1);
    SHOW_FRAME(0xcbd3, 0xc, 0);
    SHOW_FRAME(0xcbd8, 5, 0);
    SHOW_FRAME(0xcbdd, 1, 1);
    SHOW_FRAME(0xcbe2, 0x1a, 2);
    SHOW_FRAME(0xcbe7, 0x17, 0);
    SHOW_FRAME(0xcbec, 0x13, 1);
    LdyDp(cpu, 0xcbf1, DP_TASK);
    return JmlBody(cpu, 0xcbf3, KdcHleTaskFree);
    }
}

/* $85:CBF7: Clone 2: a star that shoots up and falls back, then once more a little to the
 * left. */
static RecompReturn AwardSplitBurstUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Out and back, bright. */
    LdaAbsY(cpu, 0xcbf7, TASK_SCREEN_X);
    StaAbsY(cpu, 0xcbfa, BURST_START_X);
    LdaAbsY(cpu, 0xcbfd, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xcc00, BURST_START_Y);
    TASK_MOVE_PULLED(0xcc03, 0x40, 0, 6, 0, 0xc0, 0x138);
    SHOW_FRAME(0xcc0f, 0x22, 5);
    /* Again from the same place, in the next direction. */
    LdaAbsY(cpu, 0xcc14, BURST_START_X);
    StaAbsY(cpu, 0xcc17, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xcc1a, BURST_START_Y);
    StaAbsY(cpu, 0xcc1d, TASK_SCREEN_Y);
    TASK_MOVE_PULLED(0xcc20, 0x60, 0, 6, 0, 0xe0, 0x138);
    SHOW_FRAME(0xcc2c, 0x21, 5);
    TASK_HALT(0xcc31);
    SLEEP(0xcc34, 3);
    LdyDp(cpu, 0xcc3b, DP_TASK);
    return JmlBody(cpu, 0xcc3d, KdcHleTaskFree);
    }
}

/* $85:CC41: Clone 3: the same to the left, then down and left. */
static RecompReturn AwardSplitBurstLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Out and back, bright. */
    LdaAbsY(cpu, 0xcc41, TASK_SCREEN_X);
    StaAbsY(cpu, 0xcc44, BURST_START_X);
    LdaAbsY(cpu, 0xcc47, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xcc4a, BURST_START_Y);
    TASK_MOVE_PULLED(0xcc4d, 0x80, 0, 6, 0, 0, 0x138);
    SHOW_FRAME(0xcc59, 0x22, 5);
    /* Again from the same place, in the next direction. */
    LdaAbsY(cpu, 0xcc5e, BURST_START_X);
    StaAbsY(cpu, 0xcc61, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xcc64, BURST_START_Y);
    StaAbsY(cpu, 0xcc67, TASK_SCREEN_Y);
    TASK_MOVE_PULLED(0xcc6a, 0xa0, 0, 6, 0, 0x20, 0x138);
    SHOW_FRAME(0xcc76, 0x21, 5);
    TASK_HALT(0xcc7b);
    SLEEP(0xcc7e, 1);
    LdyDp(cpu, 0xcc85, DP_TASK);
    return JmlBody(cpu, 0xcc87, KdcHleTaskFree);
    }
}

/* $85:CC8B: Clone 4: the same downward, then down and right. */
static RecompReturn AwardSplitBurstDown(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Out and back, bright. */
    LdaAbsY(cpu, 0xcc8b, TASK_SCREEN_X);
    StaAbsY(cpu, 0xcc8e, BURST_START_X);
    LdaAbsY(cpu, 0xcc91, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xcc94, BURST_START_Y);
    TASK_MOVE_PULLED(0xcc97, 0xc0, 0, 6, 0, 0x40, 0x138);
    SHOW_FRAME(0xcca3, 0x22, 5);
    /* Again from the same place, in the next direction. */
    LdaAbsY(cpu, 0xcca8, BURST_START_X);
    StaAbsY(cpu, 0xccab, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xccae, BURST_START_Y);
    StaAbsY(cpu, 0xccb1, TASK_SCREEN_Y);
    TASK_MOVE_PULLED(0xccb4, 0xe0, 0, 6, 0, 0x60, 0x138);
    SHOW_FRAME(0xccc0, 0x21, 5);
    TASK_HALT(0xccc5);
    SLEEP(0xccc8, 3);
    LdyDp(cpu, 0xcccf, DP_TASK);
    return JmlBody(cpu, 0xccd1, KdcHleTaskFree);
    }
}

/* $85:CCD5: Clone 5: the same to the right, then up and right. */
static RecompReturn AwardSplitBurstRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Out and back, bright. */
    LdaAbsY(cpu, 0xccd5, TASK_SCREEN_X);
    StaAbsY(cpu, 0xccd8, BURST_START_X);
    LdaAbsY(cpu, 0xccdb, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xccde, BURST_START_Y);
    TASK_MOVE_PULLED(0xcce1, 0, 0, 6, 0, 0x80, 0x138);
    SHOW_FRAME(0xcced, 0x22, 5);
    /* Again from the same place, in the next direction. */
    LdaAbsY(cpu, 0xccf2, BURST_START_X);
    StaAbsY(cpu, 0xccf5, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xccf8, BURST_START_Y);
    StaAbsY(cpu, 0xccfb, TASK_SCREEN_Y);
    TASK_MOVE_PULLED(0xccfe, 0x20, 0, 6, 0, 0xa0, 0x138);
    SHOW_FRAME(0xcd0a, 0x21, 5);
    TASK_HALT(0xcd0f);
    SLEEP(0xcd12, 3);
    LdyDp(cpu, 0xcd19, DP_TASK);
    return JmlBody(cpu, 0xcd1b, KdcHleTaskFree);
    }
}

/* $85:CD1F: A = clone number. Make one dancer of type $95 at the place of the current Kirby,
 * for the same player. */
static RecompReturn AwardPartnerCreate(CpuState *cpu) {
    Pha(cpu, 0xcd1f);
    GUEST_CALL(CreateTask(cpu, 0xcd20, TASK_AWARD_KIRBY_TWO));
    Tyx(cpu, 0xcd27);
    LdyDp(cpu, 0xcd28, DP_TASK);
    LdaAbsY(cpu, 0xcd2a, DANCER_PLAYER);
    StaAbsX(cpu, 0xcd2d, DANCER_PLAYER);
    GUEST_CALL(JsrBody(cpu, 0xcd30, AwardPlaceCopy));
    Pla(cpu, 0xcd33);
    StaAbsX(cpu, 0xcd34, TASK_CLONE_NUMBER);
    return Rts(cpu, 0xcd37);
}

/* $85:CD38: A = set of pictures ($87:DB32), Y = facing in the low byte and picture in the
 * high byte. Build the sprite layout and queue the pictures for the current dancer; X on
 * return is the player word. Sets TASK_ANIMATION and returns
 * Y = task. */
RecompReturn AwardPoseSet(CpuState *cpu) {
    /* Each of the four dancers has pictures of his own in video memory. */
    Pha(cpu, 0xcd38);
    LdxDp(cpu, 0xcd39, DP_TASK);
    LdaAbsX(cpu, 0xcd3b, DANCER_PLAYER);
    Pha(cpu, 0xcd3e);
    LdaAbsX(cpu, 0xcd3f, DANCER_NUMBER);
    Tax(cpu, 0xcd42);
    LdaLongX(cpu, 0xcd43, DANCER_PICTURE_PLAYERS);
    AndImm(cpu, 0xcd47, 0xff);
    StaAbs(cpu, 0xcd4a, PICTURE_PLAYER);
    Plx(cpu, 0xcd4d);
    Pla(cpu, 0xcd4e);
    GUEST_CALL(JslBody(cpu, 0xcd4f, KirbyPictureBuild));
    /* Show the layout and upload the pictures. */
    LdyDp(cpu, 0xcd53, DP_TASK);
    StaAbsY(cpu, 0xcd55, TASK_ANIMATION);
    Txa(cpu, 0xcd58);
    GUEST_CALL(JslGuest(cpu, 0xcd59, AT(KdcHleUploadListQueue)));
    LdyDp(cpu, 0xcd5d, DP_TASK);
    return Rtl(cpu, 0xcd5f);
}

/* $85:CD64: Y = task. Take over the place of its dancer. */
static RecompReturn AwardShadowToParent(CpuState *cpu) {
    LdxAbsY(cpu, 0xcd64, SHADOW_DANCER);
    LdaAbsX(cpu, 0xcd67, TASK_SCREEN_X);
    StaAbsY(cpu, 0xcd6a, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xcd6d, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xcd70, TASK_SCREEN_Y);
    return Rtl(cpu, 0xcd73);
}

/* $85:CD74: Y = source, X = target. Copy sprite bucket, X and Y from one task to another. */
static RecompReturn AwardPlaceCopy(CpuState *cpu) {
    for (unsigned i = 0; i < 3; ++i) {
        LdaAbsY(cpu, (uint16_t)(0xcd74 + 6 * i), (uint16_t)(TASK_SPRITE_BUCKET + 128 * i));
        StaAbsX(cpu, (uint16_t)(0xcd77 + 6 * i), (uint16_t)(TASK_SPRITE_BUCKET + 128 * i));
    }
    return Rts(cpu, 0xcd86);
}

/* $85:CD87: Draw routine: move by the motion words and draw the layout in TASK_ANIMATION at
 * the task's place on the screen; 0 draws nothing. */
static RecompReturn AwardDancerDraw(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xcd87, TaskMotionStep));
    GUEST_CALL(JslGuest(cpu, 0xcd8b, AT(KdcHleSpritePositionUpdate)));
    LdyDp(cpu, 0xcd8f, DP_TASK);
    LdaAbsY(cpu, 0xcd91, TASK_ANIMATION);
    if (!Beq(cpu, 0xcd94)) {
        StaDp(cpu, 0xcd96, DP_LAYOUT);
        LdaAbsY(cpu, 0xcd98, TASK_SCREEN_X);
        StaDp(cpu, 0xcd9b, DP_SCREEN_X);
        LdxAbsY(cpu, 0xcd9d, TASK_SCREEN_Y);
        LdaAbsY(cpu, 0xcda0, TASK_SPRITE_BUCKET);
        Txy(cpu, 0xcda3);
        return JmlBody(cpu, 0xcda4, KdcSpriteQueueEnqueue);
    }
    return Rtl(cpu, 0xcda8);
}

/* $85:CDA9: Draw routine of a shadow on the floor: X of its dancer, its own Y. */
static RecompReturn AwardShadowDraw(CpuState *cpu) {
    LdxAbsY(cpu, 0xcda9, SHADOW_DANCER);
    LdaAbsY(cpu, 0xcdac, TASK_ANIMATION);
    if (!Beq(cpu, 0xcdaf)) {
        StaDp(cpu, 0xcdb1, DP_LAYOUT);
        LdaAbsX(cpu, 0xcdb3, TASK_SCREEN_X);
        StaDp(cpu, 0xcdb6, DP_SCREEN_X);
        LdxAbsY(cpu, 0xcdb8, TASK_SCREEN_Y);
        LdaAbsY(cpu, 0xcdbb, TASK_SPRITE_BUCKET);
        Txy(cpu, 0xcdbe);
        return JmlBody(cpu, 0xcdbf, KdcSpriteQueueEnqueue);
    }
    return Rtl(cpu, 0xcdc3);
}

/* $85:CDC4: A = picture * $100. Show that picture of rolling Kirby in the direction he
 * faces. */
static RecompReturn AwardPoseRoll(CpuState *cpu) {
    Tyx(cpu, 0xcdc4);
    OraAbsX(cpu, 0xcdc5, DANCER_FACING);
    Tay(cpu, 0xcdc8);
    LdaImm(cpu, 0xcdc9, 2);
    GUEST_CALL(JslBody(cpu, 0xcdcc, AwardPoseSet));
    return Rts(cpu, 0xcdd0);
}

/* $85:CDD1: Show Kirby squashed on the ground: the last picture of the rolling set, seen
 * from the front. */
RecompReturn AwardPoseLand(CpuState *cpu) {
    LdaImm(cpu, 0xcdd1, 0x60e);
    return AwardPoseRollFacing(cpu);
}

/* $85:CDD4: A = picture * $100 + facing. Picture set 2, rolling. */
RecompReturn AwardPoseRollFacing(CpuState *cpu) {
    Tay(cpu, 0xcdd4);
    LdaImm(cpu, 0xcdd5, 2);
    return JmlBody(cpu, 0xcdd8, AwardPoseSet);
}

/* $85:CDDC: A = picture * $100 + facing. Picture set 4, walking. */
RecompReturn AwardPoseWalk(CpuState *cpu) {
    Tay(cpu, 0xcddc);
    LdaImm(cpu, 0xcddd, 4);
    return JmlBody(cpu, 0xcde0, AwardPoseSet);
}

/* $85:CDE4: A = picture * $100 + facing. Picture set 1, standing. */
RecompReturn AwardPoseReady(CpuState *cpu) {
    Tay(cpu, 0xcde4);
    LdaImm(cpu, 0xcde5, 1);
    return JmlBody(cpu, 0xcde8, AwardPoseSet);
}

/* $85:CDEC: Show Kirby standing with his face to the player: picture 0 of set 3. */
RecompReturn AwardPoseStand(CpuState *cpu) {
    LdaImm(cpu, 0xcdec, 0);
    return AwardPoseGesture(cpu);
}

/* $85:CDEF: A = picture * $100. Picture set 3, single poses. */
RecompReturn AwardPoseGesture(CpuState *cpu) {
    Tay(cpu, 0xcdef);
    LdaImm(cpu, 0xcdf0, 3);
    return JmlBody(cpu, 0xcdf3, AwardPoseSet);
}

/* $85:CDF7: A = facing. Picture set 5. */
RecompReturn AwardPoseCrouch(CpuState *cpu) {
    Tay(cpu, 0xcdf7);
    LdaImm(cpu, 0xcdf8, 5);
    return JmlBody(cpu, 0xcdfb, AwardPoseSet);
}

/* $85:CDFF: A = facing. Picture set 6, arms up. */
RecompReturn AwardPoseArmsUp(CpuState *cpu) {
    Tay(cpu, 0xcdff);
    LdaImm(cpu, 0xce00, 6);
    return JmlBody(cpu, 0xce03, AwardPoseSet);
}

/* $85:CE07: A = facing. Picture set 8, one leg in the air. */
RecompReturn AwardPoseKick(CpuState *cpu) {
    Tay(cpu, 0xce07);
    LdaImm(cpu, 0xce08, 8);
    return JmlBody(cpu, 0xce0b, AwardPoseSet);
}

/* $85:CE0F: A = picture * $100 + facing. Picture set 9, wide-open eyes. */
RecompReturn AwardPoseDizzy(CpuState *cpu) {
    Tay(cpu, 0xce0f);
    LdaImm(cpu, 0xce10, 9);
    return JmlBody(cpu, 0xce13, AwardPoseSet);
}

const KdcRoutine kdc_award_ceremony_routines[] = {
    { 0x85bbb3, 3, 0, AwardStarTask, RESUMES(0xbc3f) },
    { 0x85bc6c, 3, 0, AwardStarDraw, NULL },
    { 0x85bcf1, 3, 0, AwardBurstTask, RESUMES(0xbcf8, 0xbd09) },
    { 0x85bd1b, 2, 0, AwardSparksCreate, NULL },
    { 0x85bddb, 3, 0, AwardSparkTask, RESUMES(0xbdfa, 0xbe05, 0xbe10, 0xbe1b) },
    { 0x85be2a, 0, 0, AwardKirbyOneTask, NULL },
    { 0x85be47, 0, 0, AwardKirbyOneEnter, RESUMES(0xbe8a) },
    { 0x85bebf, 0, 0, AwardKirbyOneWins, RESUMES(0xbed6, 0xbee6, 0xbef6, 0xc04c, 0xc06a, 0xc08d,
        0xc09b, 0xc0a9, 0xc0b7, 0xc0c5, 0xc0d3, 0xc0ea, 0xc0f5, 0xc0fc) },
    { 0x85befe, 3, 0, AwardKirbyOneTies, RESUMES(0xbf15, 0xbf22) },
    { 0x85bf2a, 0, 0, AwardKirbyOneLoses, NULL },
    { 0x85bf34, 0, 0, AwardKirbyTwoTask, NULL },
    { 0x85bf4d, 0, 0, AwardKirbyTwoEnter, RESUMES(0xbf91) },
    { 0x85bfc3, 0, 0, AwardKirbyTwoWins, RESUMES(0xbfda, 0xbfea) },
    { 0x85bff2, 3, 0, AwardKirbyTwoTies, RESUMES(0xc009, 0xc016) },
    { 0x85c01e, 0, 0, AwardKirbyTwoLoses, NULL },
    { 0x85c109, 3, 0, AwardMedalTask, RESUMES(0xc139, 0xc152, 0xc17f, 0xc1b9, 0xc1d1, 0xc1d6,
        0xc1ea, 0xc1f5, 0xc200, 0xc20b, 0xc216, 0xc21b, 0xc220, 0xc22b, 0xc236, 0xc23b) },
    { 0x85c270, 3, 0, AwardMedalSparkUpRight, NULL },
    { 0x85c27b, 3, 0, AwardMedalSparkUpLeft, NULL },
    { 0x85c286, 3, 0, AwardMedalSparkDownLeft, NULL },
    { 0x85c291, 3, 0, AwardMedalSparkDownRight, NULL },
    { 0x85c29a, 3, 0, AwardMedalSparkEnd, RESUMES(0xc2a1) },
    { 0x85c2a7, 0, 0, AwardLeadDance, RESUMES(0xc2fa) },
    { 0x85c33d, 3, 0, AwardLeftDance, RESUMES(0xc35d, 0xc377, 0xc3e7) },
    { 0x85c42a, 3, 0, AwardMusicStart, NULL },
    { 0x85c43e, 3, 0, AwardRightDance, RESUMES(0xc45e, 0xc478, 0xc4d3) },
    { 0x85c516, 0, 0, AwardFallIn, RESUMES(0xc529, 0xc536, 0xc543, 0xc550, 0xc55d, 0xc56a, 0xc58d,
        0xc59f) },
    { 0x85c5ac, 0, 0, AwardLoserPant, RESUMES(0xc5c5, 0xc5d2, 0xc5df, 0xc5ec, 0xc5f9, 0xc606,
        0xc613, 0xc620, 0xc634, 0xc656, 0xc66a, 0xc685) },
    { 0x85c687, 0, 0, AwardFallInTie, RESUMES(0xc69a, 0xc6a7, 0xc6b4, 0xc6c1, 0xc6ce, 0xc6db,
        0xc6fe, 0xc71a) },
    { 0x85c727, 3, 0, AwardKirbyOneShadow, NULL },
    { 0x85c72d, 3, 0, AwardKirbyTwoShadow, NULL },
    { 0x85c733, 3, 0, AwardKirbyShadow, RESUMES(0xc74b, 0xc7cb) },
    { 0x85c812, 3, 0, AwardLeftShadow, RESUMES(0xc81c, 0xc88b) },
    { 0x85c8d2, 3, 0, AwardRightShadow, RESUMES(0xc8dc, 0xc94b) },
    { 0x85c992, 2, 0, AwardShadowPlace, NULL },
    { 0x85c9a1, 2, 0, AwardShadowSet, NULL },
    { 0x85c9ba, 0, 0, AwardDancersSplit, RESUMES(0xc9e5) },
    { 0x85c9f2, 0, 0, AwardSplitStarTask, NULL },
    { 0x85ca21, 0, 0, AwardDancerSplit, RESUMES(0xca78, 0xca7d, 0xca82, 0xca87, 0xca8c, 0xca91,
        0xca96, 0xca9b, 0xcaa0, 0xcaa5, 0xcaaa, 0xcaaf, 0xcab4, 0xcab9, 0xcac7, 0xcb20) },
    { 0x85cb31, 3, 0, AwardSplitStarLeft, RESUMES(0xcb4d, 0xcb52, 0xcb57, 0xcb5c, 0xcb61, 0xcb66,
        0xcb6b, 0xcb70, 0xcb75, 0xcb7a, 0xcb7f, 0xcb84, 0xcb89, 0xcb8e) },
    { 0x85cb94, 3, 0, AwardSplitStarRight, RESUMES(0xcbb0, 0xcbb5, 0xcbba, 0xcbbf, 0xcbc4, 0xcbc9,
        0xcbce, 0xcbd3, 0xcbd8, 0xcbdd, 0xcbe2, 0xcbe7, 0xcbec, 0xcbf1) },
    { 0x85cbf7, 3, 0, AwardSplitBurstUp, RESUMES(0xcc14, 0xcc31, 0xcc3b) },
    { 0x85cc41, 3, 0, AwardSplitBurstLeft, RESUMES(0xcc5e, 0xcc7b, 0xcc85) },
    { 0x85cc8b, 3, 0, AwardSplitBurstDown, RESUMES(0xcca8, 0xccc5, 0xcccf) },
    { 0x85ccd5, 3, 0, AwardSplitBurstRight, RESUMES(0xccf2, 0xcd0f, 0xcd19) },
    { 0x85cd1f, 2, 0, AwardPartnerCreate, NULL },
    { 0x85cd38, 3, 0, AwardPoseSet, NULL },
    { 0x85cd64, 3, 0, AwardShadowToParent, NULL },
    { 0x85cd74, 2, 0, AwardPlaceCopy, NULL },
    { 0x85cd87, 3, 0, AwardDancerDraw, NULL },
    { 0x85cda9, 3, 0, AwardShadowDraw, NULL },
    { 0x85cdc4, 2, 0, AwardPoseRoll, NULL },
    { 0x85cdd1, 3, 0, AwardPoseLand, NULL },
    { 0x85cdd4, 3, 0, AwardPoseRollFacing, NULL },
    { 0x85cddc, 3, 0, AwardPoseWalk, NULL },
    { 0x85cde4, 3, 0, AwardPoseReady, NULL },
    { 0x85cdec, 3, 0, AwardPoseStand, NULL },
    { 0x85cdef, 3, 0, AwardPoseGesture, NULL },
    { 0x85cdf7, 3, 0, AwardPoseCrouch, NULL },
    { 0x85cdff, 3, 0, AwardPoseArmsUp, NULL },
    { 0x85ce07, 3, 0, AwardPoseKick, NULL },
    { 0x85ce0f, 3, 0, AwardPoseDizzy, NULL },
};
const unsigned kdc_award_ceremony_routine_count =
    sizeof(kdc_award_ceremony_routines) / sizeof(kdc_award_ceremony_routines[0]);

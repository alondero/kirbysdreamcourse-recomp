/* The start of the first shot: the player rides in on a star and the sign appears,
 * $84:B6DB-$84:BA91.
 *
 * Task $68 is the player's figure. It enters at the top left with a star under it and
 * trailing sparks, jumps off, rolls up into a ball in five steps of tiles and lands on the
 * course; then the ball takes its place. The star flies on by itself, breaks up and leaves a
 * sign in the middle of the screen, which shrinks away while the marker on the tee appears
 * (task $6C, src/decomp_ball_marks.c).
 *
 * docs/star-ride.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, TASK_LAYOUTS = 0x5e1c, TASK_LOOPS = 0x631c,
    TEE_X = 0x6924, TEE_Y = 0x6926, SIGN_VARIANT = 0x6928, READY_SIGN_DONE = 0x692a,
    SPARK_HEIGHTS = 0x84b8a9, SPARK_SPEEDS = 0x84b8b9,

    /* Values. */
    GRAPHICS_ROLL_UP = 0x12, SOUND_LANDING = 0x2f, SOUND_STAR_BREAKS = 0x62, SOUND_RIDE = 0x64,
    TASK_READY_STAR = 0x69, TASK_READY_SPARK = 0x6a, TASK_READY_SIGN = 0x6b,
    TASK_TEE_MARKER = 0x6c, TASK_READY_COLORS = 0x6d, SIGN_Y = 0x70, SIGN_X = 0x80,
    JUMP_GRAVITY = 0x2080, RIDE_GRAVITY = 0x2200, ROLL_UP_1 = 0x9295, ROLL_UP_2 = 0x92f3,
    FIGURE_1 = 0xb2ab, FIGURE_2 = 0xb2b3, STARS = 0xb2c3, STARS_SMALL = 0xb2dd,
    SIGN_PICTURES = 0xb2e1,
};


/* $84:B6DB: Task type $68, made at (8, 0): the figure of the player on turn rides in on a
 * star, falls onto the course as a ball and hands over to the real one. Counts
 * READY_SIGN_DONE up at the end, which its maker waits for. */
static RecompReturn ReadyFigure(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The colors that change during the ride, and the star, which follows this task. */
    GUEST_CALL(CreateTask(cpu, 0xb6db, TASK_READY_COLORS));
    LdaImm(cpu, 0xb6e2, TASK_READY_STAR);
    GUEST_CALL(JslGuest(cpu, 0xb6e5, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdaDp(cpu, 0xb6e9, DP_TASK);
    StaAbsY(cpu, 0xb6eb, TASK_WORD_B);
    /* The test for two players changes nothing; both ways lead to the next line. */
    LdaImm(cpu, 0xb6ee, 0);
    LdxAbs(cpu, 0xb6f1, TWO_PLAYER);
    if (Beq(cpu, 0xb6f4)) goto at_b6f6;
at_b6f6:
    LdyDp(cpu, 0xb6f6, DP_TASK);
    StaAbsY(cpu, 0xb6f8, TASK_SPRITE_BUCKET);
    /* The figure of the player on turn, 3 pixels a frame to the right and falling faster and
     * faster. */
    LdaImm(cpu, 0xb6fb, FIGURE_1);
    LdxAbs(cpu, 0xb6fe, TURN);
    if (!Beq(cpu, 0xb701)) LdaImm(cpu, 0xb703, FIGURE_2);
    StaAbsY(cpu, 0xb706, TASK_LAYOUTS);
    SetAbsY(cpu, 0xb709, TASK_ANIMATION, 1);
    SetAbsY(cpu, 0xb70f, TASK_VELOCITY_X_FRACTION, 0);
    SetAbsY(cpu, 0xb715, TASK_VELOCITY_X, 3);
    SetAbsY(cpu, 0xb71b, TASK_WORD_B, RIDE_GRAVITY);
    SetTaskUpdate(cpu, 0xb721, 0x84b830);   /* ReadyFigureFall */
    /* Ten sparks, one every 4 frames. */
    SetAbsY(cpu, 0xb72d, TASK_LOOPS, 0xa);
    for (;;) {
        LdxAbsY(cpu, 0xb733, TASK_X);
        LdaAbsY(cpu, 0xb736, TASK_Y);
        Tay(cpu, 0xb739);
        LdaImm(cpu, 0xb73a, TASK_READY_SPARK);
        GUEST_CALL(JslGuest(cpu, 0xb73d, 0x80e526));   /* KdcHleTaskCreateScreen */
        SLEEP(0xb741, 3);
        DecTask(cpu, 0xb748, TASK_LOOPS);
        if (Beq(cpu, 0xb74c)) break;
        JmpAbs(cpu, 0xb74e);
    }
    /* Off the star: stop, and load the first tiles of the rolling figure. */
    SetAbsY(cpu, 0xb751, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xb757, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xb75a, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xb75d, TASK_VELOCITY_Y_FRACTION);
    LdyImm(cpu, 0xb760, 0);
    LdaImm(cpu, 0xb763, GRAPHICS_ROLL_UP);
    JSL_AWAY(0xb766, 0x80ce45);   /* GraphicsLoad */
    LdyDp(cpu, 0xb76a, DP_TASK);
    LdaImm(cpu, 0xb76c, ROLL_UP_1);
    LdxAbs(cpu, 0xb76f, PLAYER_WORD);
    if (!Beq(cpu, 0xb772)) LdaImm(cpu, 0xb774, ROLL_UP_2);
    StaAbsY(cpu, 0xb777, TASK_LAYOUTS);
    SetAbsY(cpu, 0xb77a, TASK_ANIMATION, 6);
    /* Jump up 3.5 pixels a frame and fall again. */
    SetAbsY(cpu, 0xb780, TASK_VELOCITY_Y_FRACTION, 0x8000);
    SetAbsY(cpu, 0xb786, TASK_VELOCITY_Y, 0xfffc);
    SetAbsY(cpu, 0xb78c, TASK_WORD_B, JUMP_GRAVITY);
    SLEEP(0xb792, 14);
    /* After 15 frames roll up: five sets of tiles, 3 frames each. Word A counts them. */
    SetAbsY(cpu, 0xb799, TASK_WORD_A, 1);
    SetAbsY(cpu, 0xb79f, TASK_LOOPS, 5);
    for (;;) {
        LdaAbsX(cpu, 0xb7a5, TASK_WORD_A);
        Tay(cpu, 0xb7a8);
        IncA(cpu, 0xb7a9);
        StaAbsX(cpu, 0xb7aa, TASK_WORD_A);
        LdaImm(cpu, 0xb7ad, GRAPHICS_ROLL_UP);
        JSL_AWAY(0xb7b0, 0x80ce45);   /* GraphicsLoad */
        SLEEP(0xb7b4, 2);
        DecTask(cpu, 0xb7bb, TASK_LOOPS);
        if (Beq(cpu, 0xb7bf)) break;
        JmpAbs(cpu, 0xb7c1);
    }
    SLEEP(0xb7c4, 24);
    /* On the ground. */
    SetAbsY(cpu, 0xb7cb, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xb7d1, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xb7d4, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xb7d7, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xb7da, TASK_CALLBACK_PC, 0);
    DecAbsX(cpu, 0xb7e0, TASK_Y);
    /* The sixth set of tiles with the landing sound, the seventh 10 frames later. */
    LdyImm(cpu, 0xb7e3, 6);
    LdaImm(cpu, 0xb7e6, GRAPHICS_ROLL_UP);
    JSL_AWAY(0xb7e9, 0x80ce45);   /* GraphicsLoad */
    GUEST_CALL(PlaySound(cpu, 0xb7ed, SOUND_LANDING));
    SLEEP(0xb7f4, 9);
    LdyImm(cpu, 0xb7fb, 7);
    LdaImm(cpu, 0xb7fe, GRAPHICS_ROLL_UP);
    JSL_AWAY(0xb801, 0x80ce45);   /* GraphicsLoad */
    LdyDp(cpu, 0xb805, DP_TASK);
    /* Two pixels down for the last picture. */
    LdaAbsY(cpu, 0xb807, TASK_Y);
    IncA(cpu, 0xb80a);
    IncA(cpu, 0xb80b);
    StaAbsY(cpu, 0xb80c, TASK_Y);
    SetAbsY(cpu, 0xb80f, TASK_ANIMATION, 0);
    SLEEP(0xb815, 28);
    /* The real ball takes over. */
    GUEST_CALL(JslBody(cpu, 0xb81c, 0x80, BallPictureShow));
    IncAbs(cpu, 0xb820, READY_SIGN_DONE);
    SLEEP(0xb823, 0);
    LdyDp(cpu, 0xb82a, DP_TASK);
    JmpLong(cpu, 0xb82c, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:B830: Update callback of ReadyFigure, Y = task: add the gravity in word B, a fraction
 * of a pixel, to its vertical speed. */
static RecompReturn ReadyFigureFall(CpuState *cpu) {
    LdaAbsY(cpu, 0xb830, TASK_VELOCITY_Y_FRACTION);
    AddAbsY(cpu, 0xb833, TASK_WORD_B);
    StaAbsY(cpu, 0xb837, TASK_VELOCITY_Y_FRACTION);
    LdaImm(cpu, 0xb83a, 0);
    AdcAbsY(cpu, 0xb83d, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xb840, TASK_VELOCITY_Y);
    return Rtl(cpu, 0xb843);
}

/* $84:B844: Task type $6A: a small star that stays behind the ride, at one of eight heights
 * and with a speed of its own, for 60 frames. */
static RecompReturn ReadySpark(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xb844, TASK_LAYOUTS, STARS_SMALL);
    SetAbsY(cpu, 0xb84a, TASK_SPRITE_BUCKET, 3);
    /* In the color of the player on turn. */
    LdaAbs(cpu, 0xb850, TURN);
    LdaImm(cpu, 0xb853, 0);
    LdxAbs(cpu, 0xb856, TURN);
    if (!Beq(cpu, 0xb859)) LdaImm(cpu, 0xb85b, 1);
    StaAbsY(cpu, 0xb85e, TASK_ANIMATION);
    /* To the left, 3 pixels a frame. */
    SetAbsY(cpu, 0xb861, TASK_VELOCITY_X_FRACTION, 0);
    SetAbsY(cpu, 0xb867, TASK_VELOCITY_X, 0xfffd);
    /* One of eight heights and vertical speeds. */
    GUEST_CALL(JslGuest(cpu, 0xb86d, 0x8087dd));   /* KdcHleRandom */
    AndImm(cpu, 0xb871, 7);
    AslA(cpu, 0xb874);
    Tax(cpu, 0xb875);
    LdyDp(cpu, 0xb876, DP_TASK);
    LdaLongX(cpu, 0xb878, SPARK_HEIGHTS);
    AddAbsY(cpu, 0xb87c, TASK_Y);
    StaAbsY(cpu, 0xb880, TASK_Y);
    LdaLongX(cpu, 0xb883, SPARK_SPEEDS);
    /* The speed has 8 binary places; split it into pixels and fraction. */
    Tax(cpu, 0xb887);
    AndImm(cpu, 0xb888, 0xff);
    Xba(cpu, 0xb88b);
    StaAbsY(cpu, 0xb88c, TASK_VELOCITY_Y_FRACTION);
    Txa(cpu, 0xb88f);
    AndImm(cpu, 0xb890, 0xff00);
    if (!Bpl(cpu, 0xb893)) OraImm(cpu, 0xb895, 0xff);
    Xba(cpu, 0xb898);
    StaAbsY(cpu, 0xb899, TASK_VELOCITY_Y);
    SLEEP(0xb89c, 59);
    LdyDp(cpu, 0xb8a3, DP_TASK);
    JmpLong(cpu, 0xb8a5, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:B8C9: Task type $69, word B = the figure: the star under it. After 40 frames it stays
 * where it is, breaks up in twelve pictures and creates the sign. */
static RecompReturn ReadyStar(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* This test for two players changes nothing either. */
    LdaImm(cpu, 0xb8c9, 1);
    LdxAbs(cpu, 0xb8cc, TWO_PLAYER);
    if (Beq(cpu, 0xb8cf)) goto at_b8d1;
at_b8d1:
    LdyDp(cpu, 0xb8d1, DP_TASK);
    StaAbsY(cpu, 0xb8d3, TASK_SPRITE_BUCKET);
    /* The color of the player on turn. */
    SetAbsY(cpu, 0xb8d6, TASK_LAYOUTS, STARS);
    LdaImm(cpu, 0xb8dc, 0);
    LdxAbs(cpu, 0xb8df, TURN);
    if (!Beq(cpu, 0xb8e2)) LdaImm(cpu, 0xb8e4, 1);
    StaAbsY(cpu, 0xb8e7, TASK_ANIMATION);
    /* Carry the figure for 40 frames. */
    SetTaskUpdate(cpu, 0xb8ea, 0x84b9b8);   /* ReadyStarFollow */
    GUEST_CALL(PlaySound(cpu, 0xb8f6, SOUND_RIDE));
    SLEEP(0xb8fd, 39);
    /* Then stay behind and break up. */
    SetAbsY(cpu, 0xb904, TASK_CALLBACK_PC, 0);
    GUEST_CALL(PlaySound(cpu, 0xb90a, SOUND_STAR_BREAKS));
    LdyDp(cpu, 0xb911, DP_TASK);
    SetAbsY(cpu, 0xb913, TASK_ANIMATION, 2);
    SLEEP(0xb919, 2);
    IncTask(cpu, 0xb920, TASK_ANIMATION);
    SLEEP(0xb924, 2);
    IncTask(cpu, 0xb92b, TASK_ANIMATION);
    SLEEP(0xb92f, 2);
    IncTask(cpu, 0xb936, TASK_ANIMATION);
    SLEEP(0xb93a, 4);
    DecTask(cpu, 0xb941, TASK_ANIMATION);
    SLEEP(0xb945, 1);
    /* In front of everything from here. */
    SetAbsY(cpu, 0xb94c, TASK_SPRITE_BUCKET, 7);
    IncTask(cpu, 0xb952, TASK_ANIMATION);
    IncTask(cpu, 0xb956, TASK_ANIMATION);
    SLEEP(0xb95a, 1);
    IncTask(cpu, 0xb961, TASK_ANIMATION);
    SLEEP(0xb965, 1);
    /* The sign appears. */
    GUEST_CALL(CreateScreenTask(cpu, 0xb96c, TASK_READY_SIGN, SIGN_X, SIGN_Y));
    LdyDp(cpu, 0xb979, DP_TASK);
    /* The rest of the pieces. */
    IncTask(cpu, 0xb97b, TASK_ANIMATION);
    SLEEP(0xb97f, 1);
    IncTask(cpu, 0xb986, TASK_ANIMATION);
    SLEEP(0xb98a, 1);
    IncTask(cpu, 0xb991, TASK_ANIMATION);
    SLEEP(0xb995, 1);
    IncTask(cpu, 0xb99c, TASK_ANIMATION);
    SLEEP(0xb9a0, 1);
    IncTask(cpu, 0xb9a7, TASK_ANIMATION);
    SLEEP(0xb9ab, 1);
    LdyDp(cpu, 0xb9b2, DP_TASK);
    JmpLong(cpu, 0xb9b4, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $84:B9B8: Update callback of ReadyStar, Y = task: take the place of the figure in word B. */
static RecompReturn ReadyStarFollow(CpuState *cpu) {
    LdxAbsY(cpu, 0xb9b8, TASK_WORD_B);
    LdaAbsX(cpu, 0xb9bb, TASK_X);
    StaAbsY(cpu, 0xb9be, TASK_X);
    LdaAbsX(cpu, 0xb9c1, TASK_Y);
    StaAbsY(cpu, 0xb9c4, TASK_Y);
    return Rtl(cpu, 0xb9c7);
}

/* $84:B9C8: Task type $6B in the middle of the screen: fourteen pictures of the sign; at the
 * eleventh it creates the marker on the tee. Ends at once in the final battle or when
 * SIGN_VARIANT is set. */
static RecompReturn ReadySign(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Neither in the final battle nor with the other sign. */
    LdaAbs(cpu, 0xb9c8, TERRAIN_BUCKETS_ENABLED);
    if (!Beq(cpu, 0xb9cb)) {
        JmpAbs(cpu, 0xb9cd);
    } else {
        LdaAbs(cpu, 0xb9d0, SIGN_VARIANT);
        if (!Beq(cpu, 0xb9d3)) {
            JmpAbs(cpu, 0xb9d5);
        } else {
            /* The sign grows picture by picture. */
            SetAbsY(cpu, 0xb9d8, TASK_LAYOUTS, SIGN_PICTURES);
            SetAbsY(cpu, 0xb9de, TASK_SPRITE_BUCKET, 7);
            SetAbsY(cpu, 0xb9e4, TASK_ANIMATION, 0);
            SLEEP(0xb9ea, 2);
            IncTask(cpu, 0xb9f1, TASK_ANIMATION);
            SLEEP(0xb9f5, 2);
            IncTask(cpu, 0xb9fc, TASK_ANIMATION);
            SLEEP(0xba00, 3);
            IncTask(cpu, 0xba07, TASK_ANIMATION);
            SLEEP(0xba0b, 4);
            IncTask(cpu, 0xba12, TASK_ANIMATION);
            SLEEP(0xba16, 3);
            IncTask(cpu, 0xba1d, TASK_ANIMATION);
            SLEEP(0xba21, 2);
            IncTask(cpu, 0xba28, TASK_ANIMATION);
            SLEEP(0xba2c, 2);
            IncTask(cpu, 0xba33, TASK_ANIMATION);
            SLEEP(0xba37, 2);
            IncTask(cpu, 0xba3e, TASK_ANIMATION);
            SLEEP(0xba42, 2);
            IncTask(cpu, 0xba49, TASK_ANIMATION);
            SLEEP(0xba4d, 2);
            /* The marker on the tee starts while the sign goes away. */
            LdaImm(cpu, 0xba54, TASK_TEE_MARKER);
            LdxAbs(cpu, 0xba57, TEE_X);
            LdyAbs(cpu, 0xba5a, TEE_Y);
            GUEST_CALL(JslGuest(cpu, 0xba5d, 0x80e4f2));   /* KdcHleTaskCreateWorld */
            LdyDp(cpu, 0xba61, DP_TASK);
            IncTask(cpu, 0xba63, TASK_ANIMATION);
            SLEEP(0xba67, 2);
            IncTask(cpu, 0xba6e, TASK_ANIMATION);
            SLEEP(0xba72, 1);
            IncTask(cpu, 0xba79, TASK_ANIMATION);
            SLEEP(0xba7d, 1);
            IncTask(cpu, 0xba84, TASK_ANIMATION);
            SLEEP(0xba88, 1);
        }
    }
    LdyDp(cpu, 0xba8f, DP_TASK);
    JmpLong(cpu, 0xba91, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

const KdcRoutine kdc_ready_sign_routines[] = {
    { 0x84b6db, 3, 0, ReadyFigure, RESUMES(0xb748, 0xb76a, 0xb799, 0xb7b4, 0xb7bb, 0xb7cb, 0xb7ed,
        0xb7fb, 0xb805, 0xb81c, 0xb82a) },
    { 0x84b830, 3, 0, ReadyFigureFall, NULL },
    { 0x84b844, 3, 0, ReadySpark, RESUMES(0xb8a3) },
    { 0x84b8c9, 3, 0, ReadyStar, RESUMES(0xb904, 0xb920, 0xb92b, 0xb936, 0xb941, 0xb94c, 0xb961,
        0xb96c, 0xb986, 0xb991, 0xb99c, 0xb9a7, 0xb9b2) },
    { 0x84b9b8, 3, 0, ReadyStarFollow, NULL },
    { 0x84b9c8, 3, 0, ReadySign, RESUMES(0xb9f1, 0xb9fc, 0xba07, 0xba12, 0xba1d, 0xba28, 0xba33,
        0xba3e, 0xba49, 0xba54, 0xba6e, 0xba79, 0xba84, 0xba8f) },
};
const unsigned kdc_ready_sign_routine_count =
    sizeof(kdc_ready_sign_routines) / sizeof(kdc_ready_sign_routines[0]);

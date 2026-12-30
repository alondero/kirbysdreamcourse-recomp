/* The Game Over title and the choice between Continue and Quit, $85:9A68-$85:A1F0.
 *
 * The tasks of two of the three Game Over scenes that $83:D856 runs one after the other. On
 * the title, task $B1 changes the colors of the sky and task $B0 sends shooting stars and
 * ends the scene after 600 frames. In the choice scene, task $B4 is the cursor and also the
 * director: it lets the player choose, flashes the chosen row, waits half a second and
 * starts the first task of the closing scene (src/decomp_game_over_scenes.c). Tasks $B8 and
 * $B9 belong to the character that probably sleeps below the menu.
 *
 * GAME_OVER_STATE is what the scene waits for: $FFFF while the player chooses, 0 when the
 * choice is made, 1 when the scene may end. GAME_OVER_CHOICE is the answer, 0 for continue
 * and 1 for quit. If the ROM check failed (ROM_CHECK is set), only quit can be chosen.
 *
 * docs/game-over.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Words of the task that changes the title's colors. */
    FIRST_FRAMES = TASK_WORD_A, FIRST_STEP = TASK_WORD_B, SECOND_FRAMES = TASK_WORD_D,
    SECOND_STEP = TASK_WORD_C,

    /* Memory and tables. */
    BG_SCROLL_Y = 0x88, PALETTES_CHANGED = 0xa0,
    SKY_COLORS_FIRST = 0x04c2, SKY_COLORS_SECOND = 0x04e2,      /* colors $61 and $71 */
    GAME_OVER_LAST_CHOICE = 0x6982,
    SHOOTING_STAR_X = 0x859b87, SHOOTING_STAR_Y = 0x859b97, STAR_BURST_X = 0x859e04,
    STAR_BURST_Y = 0x859e14, STAR_BURST_VELOCITY_X = 0x859e24, STAR_BURST_VELOCITY_Y = 0x859e34,
    SKY_STEPS_FIRST = 0x98df1c, SKY_STEPS_SECOND = 0x98df22,    /* 12 bytes a step */

    /* Data in bank $85: the routines that move the cursor and lists of uploads. */
    CURSOR_MOVES = 0x9f20, WAKING_UPLOADS = 0xa063, BREATHED_OUT_UPLOAD = 0xa1f1,
    HALF_BREATH_UPLOAD = 0xa1fa, BREATHED_IN_UPLOAD = 0xa203,

    /* Values. */
    CHOICE_ROWS = 2, CLONE_QUIT_SCENE = 3, SOUND_WAKE = 0xf, COLOR_CONTINUE = 0x22,
    COLOR_QUIT = 0x32, SOUND_SLEEP = 0x33,
    SOUND_CHOSEN = 0x34, SOUND_CURSOR = 0x36, SOUND_BURST = 0x55, BUTTON_A = 0x80,
    TASK_SHOOTING_STAR = 0xb2, TASK_SHOOTING_STAR_TRAIL = 0xb3, TASK_CONTINUE_PICTURE = 0xb6,
    TASK_CHOICE_FLASH = 0xb7, TASK_SLEEP_BUBBLE = 0xba, TASK_GAME_OVER_SCENE = 0xbb,
    TASK_STAR_BURST_PIECE = 0xbd, TITLE_FRAMES = 0x258, BUTTONS_DOWN = 0x2400,
    BUTTONS_UP = 0x2800, LAYOUTS_SHOOTING_STAR = 0x8070, LAYOUTS_CURSOR = 0x8082,
    LAYOUTS_EFFECTS = 0x80a2, LAYOUTS_CONTINUE_PICTURE = 0x80bc, LAYOUTS_SLEEPING = 0x80be,
    BUTTONS_ANY_ACTION = 0xd0c0, COLORS_DIM = 0xdf04, COLORS_BRIGHT = 0xdf10, FALL_LANDS = 0xffd0,
    FALL_WAKES = 0xffe8, NO_PICTURE = 0xffff,
};

static RecompReturn ShootingStarMaybe(CpuState *cpu);
static RecompReturn ChoiceRowColors(CpuState *cpu);
static RecompReturn ChoiceCursorRun(CpuState *cpu);
static RecompReturn ChoiceInput(CpuState *cpu);
static RecompReturn SleepBubbleCreate(CpuState *cpu);

/* $85:9A68: Task $B1, the changing colors of the title. The update and the draw callback
 * each run a color cycle of their own; the task itself waits for A, B, X, Y or Start and
 * ends 8 frames later. */
static RecompReturn GameOverSkyColorsTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Both cycles start with their first step. */
    SetAbsY(cpu, 0x9a68, FIRST_STEP, 0);
    StaAbsY(cpu, 0x9a6e, SECOND_STEP);
    IncA(cpu, 0x9a71);
    StaAbsY(cpu, 0x9a72, FIRST_FRAMES);
    StaAbsY(cpu, 0x9a75, SECOND_FRAMES);
    SetTaskUpdate(cpu, 0x9a78, AT(GameOverSkyColorsFirst));
    SetTaskDraw(cpu, 0x9a84, AT(GameOverSkyColorsSecond));
    do {
        /* Until a button ends the scene. */
        SLEEP(0x9a90, 0);
        LdaAbs(cpu, 0x9a97, PAD_PRESSED);
        AndImm(cpu, 0x9a9a, BUTTONS_ANY_ACTION);
    } while (Beq(cpu, 0x9a9d));
    /* Keep going for 8 frames, while the screen starts to fade. */
    SLEEP(0x9a9f, 7);
    LdyDp(cpu, 0x9aa6, DP_TASK);
    return JmlBody(cpu, 0x9aa8, KdcHleTaskFree);
    }
}

/* $85:9AAC: Update: every 16 frames, write the next of six sets of three colors to colors
 * $61 to $63. */
static RecompReturn GameOverSkyColorsFirst(CpuState *cpu) {
    DecTask(cpu, 0x9aac, FIRST_FRAMES);
    if (!Bne(cpu, 0x9ab0)) {
        /* This step stays for 16 frames. */
        SetAbsY(cpu, 0x9ab2, FIRST_FRAMES, 0x10);
        LdaAbsY(cpu, 0x9ab8, FIRST_STEP);
        Tax(cpu, 0x9abb);
        /* Twelve bytes a step: three colors for each of the two cycles. */
        OraImm(cpu, 0x9abc, 0xc00);
        StaLong(cpu, 0x9abf, WRMPYA);
        Inx(cpu, 0x9ac3);
        CpxImm(cpu, 0x9ac4, 6);
        if (!Bcc(cpu, 0x9ac7)) LdxImm(cpu, 0x9ac9, 0);
        /* The next step, 0 to 5 in a circle. */
        Txa(cpu, 0x9acc);
        StaAbsY(cpu, 0x9acd, FIRST_STEP);
        LdaLong(cpu, 0x9ad0, RDMPYL);
        Tax(cpu, 0x9ad4);
        for (unsigned i = 0; i < 3; ++i) {
            LdaLongX(cpu, (uint16_t)(0x9ad5 + 7 * i), (uint32_t)(SKY_STEPS_FIRST + 2 * i));
            StaAbs(cpu, (uint16_t)(0x9ad9 + 7 * i), (uint16_t)(SKY_COLORS_FIRST + 2 * i));
        }
        /* Send the colors to the screen. */
        LdaImm(cpu, 0x9aea, 1);
        TsbAbs(cpu, 0x9aed, PALETTES_CHANGED);
    }
    return Rtl(cpu, 0x9af0);
}

/* $85:9AF1: Draw callback, which draws nothing: every 12 frames, write the next of six sets
 * of three colors to colors $71 to $73. */
static RecompReturn GameOverSkyColorsSecond(CpuState *cpu) {
    DecTask(cpu, 0x9af1, SECOND_FRAMES);
    if (!Bne(cpu, 0x9af5)) {
        /* This step stays for 12 frames. */
        SetAbsY(cpu, 0x9af7, SECOND_FRAMES, 0xc);
        LdaAbsY(cpu, 0x9afd, SECOND_STEP);
        Tax(cpu, 0x9b00);
        OraImm(cpu, 0x9b01, 0xc00);
        StaLong(cpu, 0x9b04, WRMPYA);
        Inx(cpu, 0x9b08);
        CpxImm(cpu, 0x9b09, 6);
        if (!Bcc(cpu, 0x9b0c)) LdxImm(cpu, 0x9b0e, 0);
        /* The next step, 0 to 5 in a circle. */
        Txa(cpu, 0x9b11);
        StaAbsY(cpu, 0x9b12, SECOND_STEP);
        LdaLong(cpu, 0x9b15, RDMPYL);
        Tax(cpu, 0x9b19);
        for (unsigned i = 0; i < 3; ++i) {
            LdaLongX(cpu, (uint16_t)(0x9b1a + 7 * i), (uint32_t)(SKY_STEPS_SECOND + 2 * i));
            StaAbs(cpu, (uint16_t)(0x9b1e + 7 * i), (uint16_t)(SKY_COLORS_SECOND + 2 * i));
        }
        /* Send the colors to the screen. */
        LdaImm(cpu, 0x9b2f, 1);
        TsbAbs(cpu, 0x9b32, PALETTES_CHANGED);
    }
    return Rtl(cpu, 0x9b35);
}

/* $85:9B36: Task $B0, the clock of the title: 600 frames. Once a second there
 * may be a shooting star. */
static RecompReturn GameOverTitleTask(CpuState *cpu) {
    enum { FRAMES_LEFT = TASK_WORD_B };
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x9b36, FRAMES_LEFT, TITLE_FRAMES);
    SetTaskUpdate(cpu, 0x9b3c, AT(GameOverTitleUpdate));
    for (;;) {
        /* One try a second. */
        GUEST_CALL(JsrBody(cpu, 0x9b48, ShootingStarMaybe));
        SLEEP(0x9b4b, 59);
        Bra(cpu, 0x9b52);
    }
    }
}

/* $85:9B54: Update of the title's clock: count down; at the end set GAME_OVER_STATE and end
 * the task. */
static RecompReturn GameOverTitleUpdate(CpuState *cpu) {
    enum { FRAMES_LEFT = TASK_WORD_B };
    LdaAbsY(cpu, 0x9b54, FRAMES_LEFT);
    DecA(cpu, 0x9b57);
    if (!Bpl(cpu, 0x9b58)) {
        /* $FFFF: the scene is done. */
        StaAbs(cpu, 0x9b5a, GAME_OVER_STATE);
        LdyDp(cpu, 0x9b5d, DP_TASK);
        return JmlBody(cpu, 0x9b5f, KdcHleTaskFree);
    }
    StaAbsY(cpu, 0x9b63, FRAMES_LEFT);
    return Rtl(cpu, 0x9b66);
}

/* $85:9B67: With an even chance, create a shooting star (task $B2) at one of eight places.
 * Returns Y = the running task. */
static RecompReturn ShootingStarMaybe(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0x9b67, AT(KdcHleRandom)));
    RorA(cpu, 0x9b6b);
    if (!Bcs(cpu, 0x9b6c)) {
        AndImm(cpu, 0x9b6e, 7);
        LdaWordTable(cpu, 0x9b71, SHOOTING_STAR_Y);
        Tay(cpu, 0x9b77);
        LdaLongX(cpu, 0x9b78, SHOOTING_STAR_X);
        Tax(cpu, 0x9b7c);
        LdaImm(cpu, 0x9b7d, TASK_SHOOTING_STAR);
        GUEST_CALL(JslGuest(cpu, 0x9b80, AT(KdcHleTaskCreateScreen)));
        LdyDp(cpu, 0x9b84, DP_TASK);
    }
    return Rts(cpu, 0x9b86);
}

/* $85:9BA7: Task $B2, a shooting star that flies to the left and down. Every 6 frames, 42
 * times, it leaves a piece of its trail (task $B3) one bucket further back. */
static RecompReturn ShootingStarTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x9ba7, TASK_SPRITE_BUCKET, 4);
    SetTaskUpdate(cpu, 0x9bad, AT(ShootingStarUpdate));
    SetAbsY(cpu, 0x9bb9, TASK_LAYOUTS, LAYOUTS_SHOOTING_STAR);
    SetAbsY(cpu, 0x9bbf, TASK_ANIMATION, 0);
    /* Two and a half pixels to the left and one down, each frame. */
    SetAbsY(cpu, 0x9bc5, TASK_VELOCITY_X_FRACTION, 0x8000);
    SetAbsY(cpu, 0x9bcb, TASK_VELOCITY_X, 0xfffd);
    SetAbsY(cpu, 0x9bd1, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x9bd7, TASK_VELOCITY_Y, 1);
    SetAbsY(cpu, 0x9bdd, TASK_LOOPS, 0x2a);
    for (;;) {
        /* A piece of the trail every 6 frames. */
        SLEEP(0x9be3, 5);
        LdxAbsY(cpu, 0x9bea, TASK_SCREEN_X);
        LdaAbsY(cpu, 0x9bed, TASK_SCREEN_Y);
        Tay(cpu, 0x9bf0);
        LdaImm(cpu, 0x9bf1, TASK_SHOOTING_STAR_TRAIL);
        GUEST_CALL(JslGuest(cpu, 0x9bf4, AT(KdcHleTaskCreateScreen)));
        /* The trail lies behind the star. */
        LdxDp(cpu, 0x9bf8, DP_TASK);
        LdaAbsX(cpu, 0x9bfa, TASK_SPRITE_BUCKET);
        IncA(cpu, 0x9bfd);
        StaAbsY(cpu, 0x9bfe, TASK_SPRITE_BUCKET);
        LdyDp(cpu, 0x9c01, DP_TASK);
        DecTask(cpu, 0x9c03, TASK_LOOPS);
        if (Beq(cpu, 0x9c07)) break;
        JmpAbs(cpu, 0x9c09);
    }
    LdyDp(cpu, 0x9c0c, DP_TASK);
    return JmlBody(cpu, 0x9c0e, KdcHleTaskFree);
    }
}

/* $85:9C12: Update of the shooting star: it gets faster every frame, downwards nine times as
 * much as to the left. */
static RecompReturn ShootingStarUpdate(CpuState *cpu) {
    LdaAbsY(cpu, 0x9c12, TASK_VELOCITY_X_FRACTION);
    AddImm(cpu, 0x9c15, 0xff80);
    StaAbsY(cpu, 0x9c19, TASK_VELOCITY_X_FRACTION);
    LdaAbsY(cpu, 0x9c1c, TASK_VELOCITY_X);
    AdcImm(cpu, 0x9c1f, 0xffff);
    StaAbsY(cpu, 0x9c22, TASK_VELOCITY_X);
    /* Downwards it speeds up more than to the left. */
    LdaAbsY(cpu, 0x9c25, TASK_VELOCITY_Y_FRACTION);
    AddImm(cpu, 0x9c28, 0x480);
    StaAbsY(cpu, 0x9c2c, TASK_VELOCITY_Y_FRACTION);
    LdaAbsY(cpu, 0x9c2f, TASK_VELOCITY_Y);
    AdcImm(cpu, 0x9c32, 0);
    StaAbsY(cpu, 0x9c35, TASK_VELOCITY_Y);
    return Rtl(cpu, 0x9c38);
}

/* $85:9C39: Task $B3, a piece of the trail. It stays in its place, fades through eight
 * pictures, moves back in the drawing order twice, and ends. */
static RecompReturn ShootingStarTrailTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x9c39, TASK_LAYOUTS, LAYOUTS_SHOOTING_STAR);
    SetAbsY(cpu, 0x9c3f, TASK_ANIMATION, 1);
    SLEEP(0x9c45, 0);
    IncTask(cpu, 0x9c4c, TASK_ANIMATION);
    SLEEP(0x9c50, 1);
    IncTask(cpu, 0x9c57, TASK_ANIMATION);
    SLEEP(0x9c5b, 1);
    /* Older pieces are drawn behind newer ones. */
    SetAbsY(cpu, 0x9c62, TASK_SPRITE_BUCKET, 6);
    IncTask(cpu, 0x9c68, TASK_ANIMATION);
    SLEEP(0x9c6c, 1);
    IncTask(cpu, 0x9c73, TASK_ANIMATION);
    SLEEP(0x9c77, 1);
    IncTask(cpu, 0x9c7e, TASK_ANIMATION);
    SLEEP(0x9c82, 1);
    SetAbsY(cpu, 0x9c89, TASK_SPRITE_BUCKET, 7);
    IncTask(cpu, 0x9c8f, TASK_ANIMATION);
    SLEEP(0x9c93, 1);
    IncTask(cpu, 0x9c9a, TASK_ANIMATION);
    SLEEP(0x9c9e, 1);
    LdyDp(cpu, 0x9ca5, DP_TASK);
    return JmlBody(cpu, 0x9ca7, KdcHleTaskFree);
    }
}

/* $85:9CAB: Task $B5, a picture that stands still at the right edge of the choice scene.
 * What it shows was not checked. */
static RecompReturn GameOverStillPictureTask(CpuState *cpu) {
    SetAbsY(cpu, 0x9cab, TASK_SPRITE_BUCKET, 8);
    SetAbsY(cpu, 0x9cb1, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    SetAbsY(cpu, 0x9cb7, TASK_ANIMATION, 4);
    SetAbsY(cpu, 0x9cbd, TASK_SCREEN_X, 0xd8);
    Tyx(cpu, 0x9cc3);
    StzAbsX(cpu, 0x9cc4, TASK_SCREEN_X_FRACTION);
    SetAbsY(cpu, 0x9cc7, TASK_SCREEN_Y, 0xb6);
    Tyx(cpu, 0x9ccd);
    StzAbsX(cpu, 0x9cce, TASK_SCREEN_Y_FRACTION);
    LdyDp(cpu, 0x9cd1, DP_TASK);
    SetAbsY(cpu, 0x9cd3, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0x9cd9, GameOverStillPictureTask);
    return Rtl(cpu, 0x9ce5);
}

/* $85:9CE6: Task $B6, a picture that appears where the character lay when the player chose
 * to continue. It stands still. What it shows was not checked. */
static RecompReturn ContinueStillPictureTask(CpuState *cpu) {
    SetAbsY(cpu, 0x9ce6, TASK_SPRITE_BUCKET, 0);
    SetAbsY(cpu, 0x9cec, TASK_LAYOUTS, LAYOUTS_CONTINUE_PICTURE);
    SetAbsY(cpu, 0x9cf2, TASK_ANIMATION, 0);
    SetAbsY(cpu, 0x9cf8, TASK_SCREEN_X, 0x6c);
    Tyx(cpu, 0x9cfe);
    StzAbsX(cpu, 0x9cff, TASK_SCREEN_X_FRACTION);
    SetAbsY(cpu, 0x9d02, TASK_SCREEN_Y, 0xbf);
    Tyx(cpu, 0x9d08);
    StzAbsX(cpu, 0x9d09, TASK_SCREEN_Y_FRACTION);
    LdyDp(cpu, 0x9d0c, DP_TASK);
    SetAbsY(cpu, 0x9d0e, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0x9d14, ContinueStillPictureTask);
    return Rtl(cpu, 0x9d20);
}

/* $85:9D21: Task $B7: the chosen row changes between dim and bright four times, 4 frames
 * each, and stays bright. */
static RecompReturn ChoiceFlashTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x9d21, TASK_LOOPS, 3);
    for (;;) {
        LdxImm(cpu, 0x9d27, COLORS_DIM);
        GUEST_CALL(JsrBody(cpu, 0x9d2a, ChoiceRowColors));
        SLEEP(0x9d2d, 3);
        LdxImm(cpu, 0x9d34, COLORS_BRIGHT);
        GUEST_CALL(JsrBody(cpu, 0x9d37, ChoiceRowColors));
        SLEEP(0x9d3a, 3);
        DecTask(cpu, 0x9d41, TASK_LOOPS);
        if (Beq(cpu, 0x9d45)) break;
        JmpAbs(cpu, 0x9d47);
    }
    LdxImm(cpu, 0x9d4a, COLORS_DIM);
    GUEST_CALL(JsrBody(cpu, 0x9d4d, ChoiceRowColors));
    SLEEP(0x9d50, 3);
    LdxImm(cpu, 0x9d57, COLORS_BRIGHT);
    GUEST_CALL(JsrBody(cpu, 0x9d5a, ChoiceRowColors));
    LdyDp(cpu, 0x9d5d, DP_TASK);
    return JmlBody(cpu, 0x9d5f, KdcHleTaskFree);
    }
}

/* $85:9D63: X = address in bank $98 of six colors. Copy them to the row of GAME_OVER_CHOICE:
 * color $22 for continue, $32 for quit. */
static RecompReturn ChoiceRowColors(CpuState *cpu) {
    LdaImm(cpu, 0x9d63, 0x10);
    Xba(cpu, 0x9d66);
    OraAbs(cpu, 0x9d67, GAME_OVER_CHOICE);
    StaLong(cpu, 0x9d6a, WRMPYA);
    /* Twelve bytes, six colors. */
    LdaImm(cpu, 0x9d6e, 0xc);
    Pha(cpu, 0x9d71);
    Nop(cpu, 0x9d72);
    LdaImm(cpu, 0x9d73, COLOR_CONTINUE);
    AddLong(cpu, 0x9d76, RDMPYL);
    Tay(cpu, 0x9d7b);
    Pla(cpu, 0x9d7c);
    GUEST_CALL(JslGuest(cpu, 0x9d7d, AT(KdcHlePaletteCopy)));
    return Rts(cpu, 0x9d81);
}

/* $85:9D82: Task $BC: eight pieces (task $BD) fly apart from the star GAME_OVER_STAR_TASK,
 * with a sound. GAME_OVER_LAST_CHOICE serves as the loop counter, because the choice is
 * over. */
static RecompReturn StarBurstTask(CpuState *cpu) {
    enum { STAR_X = 0x02, STAR_Y = 0x00, PIECE_VELOCITY = TASK_WORD_B };
    /* The burst starts where the star is. */
    LdxAbs(cpu, 0x9d82, GAME_OVER_STAR_TASK);
    LdaAbsX(cpu, 0x9d85, TASK_SCREEN_X);
    StaDp(cpu, 0x9d88, STAR_X);
    LdaAbsX(cpu, 0x9d8a, TASK_SCREEN_Y);
    StaDp(cpu, 0x9d8d, STAR_Y);
    LdaImm(cpu, 0x9d8f, 7);
    AslA(cpu, 0x9d92);
    StaAbs(cpu, 0x9d93, GAME_OVER_LAST_CHOICE);
    do {
        /* One piece for each of eight directions. */
        LdaImm(cpu, 0x9d96, TASK_STAR_BURST_PIECE);
        GUEST_CALL(JslGuest(cpu, 0x9d99, AT(KdcHleTaskCreateScreen)));
        LdxAbs(cpu, 0x9d9d, GAME_OVER_LAST_CHOICE);
        LdaLongX(cpu, 0x9da0, STAR_BURST_X);
        AddDp(cpu, 0x9da4, STAR_X);
        StaAbsY(cpu, 0x9da7, TASK_SCREEN_X);
        LdaLongX(cpu, 0x9daa, STAR_BURST_Y);
        AddDp(cpu, 0x9dae, STAR_Y);
        StaAbsY(cpu, 0x9db1, TASK_SCREEN_Y);
        /* Spread the velocity in x over the fraction and the whole pixels. */
        LdaLongX(cpu, 0x9db4, STAR_BURST_VELOCITY_X);
        StaAbsY(cpu, 0x9db8, PIECE_VELOCITY);
        AndImm(cpu, 0x9dbb, 0xff);
        Xba(cpu, 0x9dbe);
        StaAbsY(cpu, 0x9dbf, TASK_VELOCITY_X_FRACTION);
        LdaAbsY(cpu, 0x9dc2, PIECE_VELOCITY);
        AndImm(cpu, 0x9dc5, 0xff00);
        if (!Bpl(cpu, 0x9dc8)) OraImm(cpu, 0x9dca, 0xff);
        Xba(cpu, 0x9dcd);
        StaAbsY(cpu, 0x9dce, TASK_VELOCITY_X);
        /* The same in y. */
        LdaLongX(cpu, 0x9dd1, STAR_BURST_VELOCITY_Y);
        StaAbsY(cpu, 0x9dd5, PIECE_VELOCITY);
        AndImm(cpu, 0x9dd8, 0xff);
        Xba(cpu, 0x9ddb);
        StaAbsY(cpu, 0x9ddc, TASK_VELOCITY_Y_FRACTION);
        LdaAbsY(cpu, 0x9ddf, PIECE_VELOCITY);
        AndImm(cpu, 0x9de2, 0xff00);
        if (!Bpl(cpu, 0x9de5)) OraImm(cpu, 0x9de7, 0xff);
        Xba(cpu, 0x9dea);
        StaAbsY(cpu, 0x9deb, TASK_VELOCITY_Y);
        Dex(cpu, 0x9dee);
        Dex(cpu, 0x9def);
        StxAbs(cpu, 0x9df0, GAME_OVER_LAST_CHOICE);
    } while (Bpl(cpu, 0x9df3));
    /* One sound for all of them. */
    GUEST_CALL(PlaySound(cpu, 0x9df5, SOUND_BURST));
    LdyDp(cpu, 0x9dfc, DP_TASK);
    LdyDp(cpu, 0x9dfe, DP_TASK);
    return JmlBody(cpu, 0x9e00, KdcHleTaskFree);
}

/* $85:9E44: Task $BD, one piece of the burst. Its creator gives it place and velocity; it
 * ends after 16 frames. */
static RecompReturn StarBurstPieceTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x9e44, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0x9e4a, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    SetAbsY(cpu, 0x9e50, TASK_ANIMATION, 0xc);
    SLEEP(0x9e56, 15);
    LdyDp(cpu, 0x9e5d, DP_TASK);
    return JmlBody(cpu, 0x9e5f, KdcHleTaskFree);
    }
}

/* $85:9E63: Task $B4, the cursor and director of the choice scene. Resets the state, puts
 * the cursor at the row of GAME_OVER_CHOICE, lights this row, and goes on with
 * ChoiceCursorRun after 14 frames. */
static RecompReturn ChoiceCursorTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Not chosen, character asleep, picture not falling, and Continue as the first proposal. */
    SetAbs(cpu, 0x9e63, GAME_OVER_STATE, 0xffff);
    StaAbs(cpu, 0x9e69, GAME_OVER_SLEEP);
    StzAbs(cpu, 0x9e6c, GAME_OVER_CHOICE);
    StaAbs(cpu, 0x9e6f, GAME_OVER_FALL);
    StzAbs(cpu, 0x9e72, GAME_OVER_LAST_CHOICE);
    /* After a failed ROM check only Quit can be chosen. */
    LdaAbs(cpu, 0x9e75, ROM_CHECK);
    if (!Beq(cpu, 0x9e78)) IncAbs(cpu, 0x9e7a, GAME_OVER_CHOICE);
    SetAbsY(cpu, 0x9e7d, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0x9e83, TASK_LAYOUTS, LAYOUTS_CURSOR);
    SetAbsY(cpu, 0x9e89, TASK_ANIMATION, 0);
    /* The cursor at Continue, with this row bright and the other dim. */
    SetAbsY(cpu, 0x9e8f, TASK_SCREEN_X, 0x40);
    Tyx(cpu, 0x9e95);
    StzAbsX(cpu, 0x9e96, TASK_SCREEN_X_FRACTION);
    SetAbsY(cpu, 0x9e99, TASK_SCREEN_Y, 0x38);
    Tyx(cpu, 0x9e9f);
    StzAbsX(cpu, 0x9ea0, TASK_SCREEN_Y_FRACTION);
    GUEST_CALL(CopyPalette(cpu, 0x9ea3, 0xc, COLORS_BRIGHT, COLOR_CONTINUE));
    LdyDp(cpu, 0x9eb0, DP_TASK);
    GUEST_CALL(CopyPalette(cpu, 0x9eb2, 0xc, COLORS_DIM, COLOR_QUIT));
    LdyDp(cpu, 0x9ebf, DP_TASK);
    /* Or at Quit. */
    LdaAbs(cpu, 0x9ec1, ROM_CHECK);
    if (!Beq(cpu, 0x9ec4)) {
        SetAbsY(cpu, 0x9ec6, TASK_SCREEN_X, 0x40);
        Tyx(cpu, 0x9ecc);
        StzAbsX(cpu, 0x9ecd, TASK_SCREEN_X_FRACTION);
        SetAbsY(cpu, 0x9ed0, TASK_SCREEN_Y, 0x60);
        Tyx(cpu, 0x9ed6);
        StzAbsX(cpu, 0x9ed7, TASK_SCREEN_Y_FRACTION);
        GUEST_CALL(CopyPalette(cpu, 0x9eda, 0xc, COLORS_BRIGHT, COLOR_QUIT));
        LdyDp(cpu, 0x9ee7, DP_TASK);
        GUEST_CALL(CopyPalette(cpu, 0x9ee9, 0xc, COLORS_DIM, COLOR_CONTINUE));
        LdyDp(cpu, 0x9ef6, DP_TASK);
    }
    SLEEP(0x9ef8, 13);
    return ChoiceCursorRun(cpu);
    }
}

/* $85:9EFF: Read the buttons each frame. When the choice changed, move the cursor there.
 * When it is made, flash the row, wait 30 frames and start the closing scene: clone number 0
 * of task $BB for continue, 3 for quit. The cursor's own picture stays for continue; for
 * quit the closing scene takes over its part. */
static RecompReturn ChoiceCursorRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        GUEST_CALL(JsrBody(cpu, 0x9eff, ChoiceInput));
        SLEEP(0x9f02, 0);
        LdaAbs(cpu, 0x9f09, GAME_OVER_STATE);
        if (Beq(cpu, 0x9f0c)) goto chosen;
        /* Only a changed choice moves the cursor. */
        LdaAbs(cpu, 0x9f0e, GAME_OVER_CHOICE);
        CmpAbs(cpu, 0x9f11, GAME_OVER_LAST_CHOICE);
    } while (Beq(cpu, 0x9f14));
    CmpImm(cpu, 0x9f16, CHOICE_ROWS);
    while (Bcs(cpu, 0x9f19)) {}
    AslA(cpu, 0x9f1b);
    Tax(cpu, 0x9f1c);
    return JmpTableAway(cpu, 0x9f1d, CURSOR_MOVES);
chosen:
    /* Chosen: flash the row and wait half a second. */
    GUEST_CALL(CreateTask(cpu, 0x9f24, TASK_CHOICE_FLASH));
    LdyDp(cpu, 0x9f2b, DP_TASK);
    SLEEP(0x9f2d, 29);
    /* From here on this task moves the falling picture and watches for A. */
    SetTaskUpdate(cpu, 0x9f34, AT(GameOverClosingUpdate));
    LdaAbs(cpu, 0x9f40, GAME_OVER_CHOICE);
    if (!Bne(cpu, 0x9f43)) {
        /* Continue: the character wakes, and the scene of clone 0 starts. */
        LdaImm(cpu, 0x9f45, TASK_CONTINUE_PICTURE);
        GUEST_CALL(JslGuest(cpu, 0x9f48, AT(KdcHleTaskCreateScreen)));
        GUEST_CALL(CreateTask(cpu, 0x9f4c, TASK_GAME_OVER_SCENE));
        SetAbsY(cpu, 0x9f53, TASK_CLONE_NUMBER, 0);
        LdyDp(cpu, 0x9f59, DP_TASK);
        IncAbs(cpu, 0x9f5b, GAME_OVER_SLEEP);
        /* The cursor stays where it is. */
        LdyDp(cpu, 0x9f5e, DP_TASK);
        SetAbsY(cpu, 0x9f60, TASK_DELAY, 0x7fff);
        SetTaskResumeHere(cpu, 0x9f66, ChoiceCursorRun);
        return Rtl(cpu, 0x9f72);
    }
    /* Quit: the scene of clone 3 starts, with a figure of its own in the cursor's place. */
    GUEST_CALL(CreateTask(cpu, 0x9f73, TASK_GAME_OVER_SCENE));
    SetAbsY(cpu, 0x9f7a, TASK_CLONE_NUMBER, CLONE_QUIT_SCENE);
    LdyDp(cpu, 0x9f80, DP_TASK);
    SetAbsY(cpu, 0x9f82, TASK_ANIMATION, NO_PICTURE);
    LdyDp(cpu, 0x9f88, DP_TASK);
    SetAbsY(cpu, 0x9f8a, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0x9f90, ChoiceCursorRun);
    return Rtl(cpu, 0x9f9c);
    }
}

/* $85:9F9D: Move the cursor up to Continue in 10 frames, with a sound, and light that row.
 * Goes back to ChoiceCursorRun. */
static RecompReturn ChoiceCursorUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(PlaySound(cpu, 0x9f9d, SOUND_CURSOR));
    LdyDp(cpu, 0x9fa4, DP_TASK);
    /* Ten frames of 4 pixels up. */
    SetAbsY(cpu, 0x9fa6, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x9fac, TASK_VELOCITY_Y, 0xfffc);
    SLEEP(0x9fb2, 9);
    SetAbsY(cpu, 0x9fb9, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x9fbf, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x9fc2, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x9fc5, TASK_VELOCITY_Y_FRACTION);
    /* Continue bright, Quit dim. */
    GUEST_CALL(CopyPalette(cpu, 0x9fc8, 0xc, COLORS_BRIGHT, COLOR_CONTINUE));
    LdyDp(cpu, 0x9fd5, DP_TASK);
    GUEST_CALL(CopyPalette(cpu, 0x9fd7, 0xc, COLORS_DIM, COLOR_QUIT));
    LdyDp(cpu, 0x9fe4, DP_TASK);
    JmpAbs(cpu, 0x9fe6);
    return ChoiceCursorRun(cpu);
    }
}

/* $85:9FE9: Move the cursor down to Quit in 10 frames, with a sound, and light that row.
 * Goes back to ChoiceCursorRun. */
static RecompReturn ChoiceCursorDown(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(PlaySound(cpu, 0x9fe9, SOUND_CURSOR));
    LdyDp(cpu, 0x9ff0, DP_TASK);
    /* Ten frames of 4 pixels down. */
    SetAbsY(cpu, 0x9ff2, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0x9ff8, TASK_VELOCITY_Y, 4);
    SLEEP(0x9ffe, 9);
    SetAbsY(cpu, 0xa005, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xa00b, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xa00e, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xa011, TASK_VELOCITY_Y_FRACTION);
    /* Quit bright, Continue dim. */
    GUEST_CALL(CopyPalette(cpu, 0xa014, 0xc, COLORS_BRIGHT, COLOR_QUIT));
    LdyDp(cpu, 0xa021, DP_TASK);
    GUEST_CALL(CopyPalette(cpu, 0xa023, 0xc, COLORS_DIM, COLOR_CONTINUE));
    LdyDp(cpu, 0xa030, DP_TASK);
    JmpAbs(cpu, 0xa032);
    return ChoiceCursorRun(cpu);
    }
}

/* $85:A035: Let the background picture fall by 8 pixels, by moving BG_SCROLL_Y. Shortly
 * before it lands it wakes the character (GAME_OVER_SLEEP) with a sound and new tiles; when
 * it lands, GAME_OVER_FALL becomes 1. */
static RecompReturn GameOverPictureFall(CpuState *cpu) {
    LdaAbs(cpu, 0xa035, BG_SCROLL_Y);
    SubImm(cpu, 0xa038, 8);
    Pha(cpu, 0xa03c);
    CmpImm(cpu, 0xa03d, FALL_WAKES);
    if (!Bne(cpu, 0xa040)) {
        /* The picture is about to hit the ground: the character wakes. */
        IncAbs(cpu, 0xa042, GAME_OVER_SLEEP);
        GUEST_CALL(QueueUpload(cpu, 0xa045, WAKING_UPLOADS));
        GUEST_CALL(PlaySound(cpu, 0xa04c, SOUND_WAKE));
        LdyDp(cpu, 0xa053, DP_TASK);
    }
    /* On the ground? Then stop, and tell the other tasks. */
    Pla(cpu, 0xa055);
    CmpImm(cpu, 0xa056, FALL_LANDS);
    if (!Beq(cpu, 0xa059)) {
        StaAbs(cpu, 0xa05b, BG_SCROLL_Y);
        return Rts(cpu, 0xa05e);
    }
    IncAbs(cpu, 0xa05f, GAME_OVER_FALL);
    return Rts(cpu, 0xa062);
}

/* $85:A074: Update of the cursor task during the closing scene: move the falling picture
 * while GAME_OVER_FALL is 0, and let A end the scene early. */
static RecompReturn GameOverClosingUpdate(CpuState *cpu) {
    LdaAbs(cpu, 0xa074, GAME_OVER_FALL);
    if (!Bne(cpu, 0xa077)) {
        GUEST_CALL(JsrBody(cpu, 0xa079, GameOverPictureFall));
    }
    /* A ends the scene, once. */
    LdaAbs(cpu, 0xa07c, PAD_BUTTONS);
    AndImm(cpu, 0xa07f, BUTTON_A);
    if (!Beq(cpu, 0xa082)) {
        LdaAbs(cpu, 0xa084, GAME_OVER_STATE);
        if (!Bne(cpu, 0xa087)) {
            IncAbs(cpu, 0xa089, GAME_OVER_STATE);
            GUEST_CALL(PlaySound(cpu, 0xa08c, SOUND_CHOSEN));
        }
    }
    return Rtl(cpu, 0xa093);
}

/* $85:A094: Read the buttons. Select or Down goes from continue to quit, Select or Up back;
 * both are ignored where they do not apply. A takes the choice with a sound and makes
 * GAME_OVER_STATE 0. The choice before goes to GAME_OVER_LAST_CHOICE. */
static RecompReturn ChoiceInput(CpuState *cpu) {
    /* A comes first: take the choice. */
    LdaAbs(cpu, 0xa094, PAD_BUTTONS);
    Tax(cpu, 0xa097);
    AndImm(cpu, 0xa098, BUTTON_A);
    if (!Beq(cpu, 0xa09b)) {
        JmpAbs(cpu, 0xa09d);
    } else {
        /* Keep the choice before this frame, to see the change. */
        LdaAbs(cpu, 0xa0a0, GAME_OVER_CHOICE);
        StaAbs(cpu, 0xa0a3, GAME_OVER_LAST_CHOICE);
        if (!Bne(cpu, 0xa0a6)) {
            Txa(cpu, 0xa0a8);
            AndImm(cpu, 0xa0a9, BUTTONS_DOWN);
            if (Bne(cpu, 0xa0ac)) {
                LdaAbs(cpu, 0xa0ba, GAME_OVER_CHOICE);
                EorImm(cpu, 0xa0bd, 1);
                StaAbs(cpu, 0xa0c0, GAME_OVER_CHOICE);
                return Rts(cpu, 0xa0c3);
            }
            return Rts(cpu, 0xa0ae);
        }
        /* No way back to Continue after a failed ROM check. */
        LdaAbs(cpu, 0xa0af, ROM_CHECK);
        if (!Bne(cpu, 0xa0b2)) {
            Txa(cpu, 0xa0b4);
            AndImm(cpu, 0xa0b5, BUTTONS_UP);
            if (!Beq(cpu, 0xa0b8)) {
                LdaAbs(cpu, 0xa0ba, GAME_OVER_CHOICE);
                EorImm(cpu, 0xa0bd, 1);
                StaAbs(cpu, 0xa0c0, GAME_OVER_CHOICE);
            }
        }
        return Rts(cpu, 0xa0c3);
    }
    GUEST_CALL(PlaySound(cpu, 0xa0c4, SOUND_CHOSEN));
    LdyDp(cpu, 0xa0cb, DP_TASK);
    IncAbs(cpu, 0xa0cd, GAME_OVER_STATE);
    LdaAbs(cpu, 0xa0d0, GAME_OVER_CHOICE);
    return Rts(cpu, 0xa0d3);
}

/* $85:A0D4: Task $B9: every 32 frames, let a small picture rise from the sleeping character. */
static RecompReturn SleepBubblesTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0xa0d4, SleepBubbleCreate));
        SLEEP(0xa0d7, 31);
        Bra(cpu, 0xa0de);
    }
    }
}

/* $85:A0E0: Create task $BA unless GAME_OVER_SLEEP is 0. Returns Y = the running task. */
static RecompReturn SleepBubbleCreate(CpuState *cpu) {
    LdaAbs(cpu, 0xa0e0, GAME_OVER_SLEEP);
    if (!Beq(cpu, 0xa0e3)) {
        LdaImm(cpu, 0xa0e5, TASK_SLEEP_BUBBLE);
        GUEST_CALL(JslGuest(cpu, 0xa0e8, AT(KdcHleTaskCreateScreen)));
        LdyDp(cpu, 0xa0ec, DP_TASK);
    }
    return Rts(cpu, 0xa0ee);
}

/* $85:A0EF: Task $BA, a small picture, probably a Z, that rises from the character and grows
 * in three steps of 12 frames. */
static RecompReturn SleepBubbleTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0xa0ef, AT(SleepingCharacterUpdate));
    /* To the right a quarter of a pixel a frame, and up a bit more than a third. */
    SetAbsY(cpu, 0xa0fb, TASK_VELOCITY_X_FRACTION, 0x4000);
    SetAbsY(cpu, 0xa101, TASK_VELOCITY_X, 0);
    SetAbsY(cpu, 0xa107, TASK_VELOCITY_Y_FRACTION, 0xa000);
    SetAbsY(cpu, 0xa10d, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0xa113, TASK_SCREEN_X, 0x7b);
    Tyx(cpu, 0xa119);
    StzAbsX(cpu, 0xa11a, TASK_SCREEN_X_FRACTION);
    SetAbsY(cpu, 0xa11d, TASK_SCREEN_Y, 0x9d);
    Tyx(cpu, 0xa123);
    StzAbsX(cpu, 0xa124, TASK_SCREEN_Y_FRACTION);
    SetAbsY(cpu, 0xa127, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xa12d, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    /* It grows in three steps. */
    SetAbsY(cpu, 0xa133, TASK_ANIMATION, 1);
    SLEEP(0xa139, 11);
    IncTask(cpu, 0xa140, TASK_ANIMATION);
    SLEEP(0xa144, 11);
    IncTask(cpu, 0xa14b, TASK_ANIMATION);
    SLEEP(0xa14f, 11);
    LdyDp(cpu, 0xa156, DP_TASK);
    return JmlBody(cpu, 0xa158, KdcHleTaskFree);
    }
}

/* $85:A15C: Task $B8, the character that probably sleeps on the ground. Three sets of tiles
 * alternate in the rhythm of breathing, 128 frames for a breath, with sound $33 once in each
 * while GAME_OVER_FALL is not 0. */
static RecompReturn SleepingCharacterTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0xa15c, AT(SleepingCharacterUpdate));
    SetAbsY(cpu, 0xa168, TASK_SPRITE_BUCKET, 4);
    /* Draw the character in front of the background. */
    SetAbs(cpu, 0xa16e, PLAYER_OCCLUSION, 3);
    SetAbsY(cpu, 0xa174, TASK_LAYOUTS, LAYOUTS_SLEEPING);
    SetAbsY(cpu, 0xa17a, TASK_ANIMATION, 0);
    SetAbsY(cpu, 0xa180, TASK_SCREEN_X, 0x6a);
    Tyx(cpu, 0xa186);
    StzAbsX(cpu, 0xa187, TASK_SCREEN_X_FRACTION);
    SetAbsY(cpu, 0xa18a, TASK_SCREEN_Y, 0xac);
    Tyx(cpu, 0xa190);
    StzAbsX(cpu, 0xa191, TASK_SCREEN_Y_FRACTION);
    for (;;) {
        /* Breathed out, for 48 frames. */
        GUEST_CALL(QueueUpload(cpu, 0xa194, BREATHED_OUT_UPLOAD));
        LdyDp(cpu, 0xa19b, DP_TASK);
        SLEEP(0xa19d, 47);
        /* In between, for 8 frames. */
        GUEST_CALL(QueueUpload(cpu, 0xa1a4, HALF_BREATH_UPLOAD));
        LdyDp(cpu, 0xa1ab, DP_TASK);
        SLEEP(0xa1ad, 7);
        /* No sound while the picture falls. */
        LdaAbs(cpu, 0xa1b4, GAME_OVER_FALL);
        if (!Beq(cpu, 0xa1b7)) {
            GUEST_CALL(PlaySound(cpu, 0xa1b9, SOUND_SLEEP));
            LdyDp(cpu, 0xa1c0, DP_TASK);
        }
        /* Breathed in, for 64 frames. */
        GUEST_CALL(QueueUpload(cpu, 0xa1c2, BREATHED_IN_UPLOAD));
        LdyDp(cpu, 0xa1c9, DP_TASK);
        SLEEP(0xa1cb, 63);
        GUEST_CALL(QueueUpload(cpu, 0xa1d2, HALF_BREATH_UPLOAD));
        LdyDp(cpu, 0xa1d9, DP_TASK);
        SLEEP(0xa1db, 7);
        JmpAbs(cpu, 0xa1e2);
    }
    }
}

/* $85:A1E5: Update of the character and of its small pictures: end when it wakes, that is
 * when GAME_OVER_SLEEP is no longer negative. */
static RecompReturn SleepingCharacterUpdate(CpuState *cpu) {
    LdaAbs(cpu, 0xa1e5, GAME_OVER_SLEEP);
    if (!Bmi(cpu, 0xa1e8)) {
        LdyDp(cpu, 0xa1ea, DP_TASK);
        return JmlBody(cpu, 0xa1ec, KdcHleTaskFree);
    }
    return Rtl(cpu, 0xa1f0);
}

const KdcRoutine kdc_game_over_choice_routines[] = {
    { 0x859a68, 3, 0, GameOverSkyColorsTask, RESUMES(0x9a97, 0x9aa6) },
    { 0x859aac, 3, 0, GameOverSkyColorsFirst, NULL },
    { 0x859af1, 3, 0, GameOverSkyColorsSecond, NULL },
    { 0x859b36, 0, 0, GameOverTitleTask, RESUMES(0x9b52) },
    { 0x859b54, 3, 0, GameOverTitleUpdate, NULL },
    { 0x859b67, 2, 0, ShootingStarMaybe, NULL },
    { 0x859ba7, 3, 0, ShootingStarTask, RESUMES(0x9bea) },
    { 0x859c12, 3, 0, ShootingStarUpdate, NULL },
    { 0x859c39, 3, 0, ShootingStarTrailTask, RESUMES(0x9c4c, 0x9c57, 0x9c62, 0x9c73, 0x9c7e,
        0x9c89, 0x9c9a, 0x9ca5) },
    { 0x859cab, 3, 0, GameOverStillPictureTask, NULL },
    { 0x859ce6, 3, 0, ContinueStillPictureTask, NULL },
    { 0x859d21, 3, 0, ChoiceFlashTask, RESUMES(0x9d34, 0x9d41, 0x9d57) },
    { 0x859d63, 2, 0, ChoiceRowColors, NULL },
    { 0x859d82, 3, 0, StarBurstTask, NULL },
    { 0x859e44, 3, 0, StarBurstPieceTask, RESUMES(0x9e5d) },
    { 0x859e63, 3, 0, ChoiceCursorTask, NULL },
    { 0x859eff, 3, 0, ChoiceCursorRun, RESUMES(0x9f09, 0x9f34) },
    { 0x859f9d, 3, 0, ChoiceCursorUp, RESUMES(0x9fb9) },
    { 0x859fe9, 3, 0, ChoiceCursorDown, RESUMES(0xa005) },
    { 0x85a035, 2, 0, GameOverPictureFall, NULL },
    { 0x85a074, 3, 0, GameOverClosingUpdate, NULL },
    { 0x85a094, 2, 0, ChoiceInput, NULL },
    { 0x85a0d4, 0, 0, SleepBubblesTask, RESUMES(0xa0de) },
    { 0x85a0e0, 2, 0, SleepBubbleCreate, NULL },
    { 0x85a0ef, 3, 0, SleepBubbleTask, RESUMES(0xa140, 0xa14b, 0xa156) },
    { 0x85a15c, 0, 0, SleepingCharacterTask, RESUMES(0xa1a4, 0xa1b4, 0xa1d2, 0xa1e2) },
    { 0x85a1e5, 3, 0, SleepingCharacterUpdate, NULL },
};
const unsigned kdc_game_over_choice_routine_count =
    sizeof(kdc_game_over_choice_routines) / sizeof(kdc_game_over_choice_routines[0]);

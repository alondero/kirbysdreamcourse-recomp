/* The figure that changes day and night, and the swap of the stars, $84:F0B9-$84:F9E0.
 *
 * $82:A3C0 starts it after a ball has rolled over the sky switch. Everything is drawn on the
 * screen, not on the course. SKY_CHANGE_STEP stays set until the figure has gone.
 *
 * docs/course-actors.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    SKY_SWITCH_UPLOADS = 0x84f2f2, SKY_FLASH_COLORS = 0x84f64c, COMPANION_TIMES = 0x84f70f,
    COMPANION_UPLOADS = 0x84f737, COMPANION_UPLOADS_SKY = 0x84f73f,
    COMPANION_COLOR_ROWS = 0x84f7b1, SKY_STAR_OFFSETS = 0x84f8b8, SKY_STAR_SPEEDS = 0x84f8c8,
    ENEMY_STAR_LAYOUTS = 0x84f99e, GOAL_STAR_SWAP_LAYOUTS = 0x84f9a2,
    STARS_SWAP_UPLOADS = 0x84f9a6,
    SKY_SWITCH_ROUTINES = 0xf0d2,           /* by IS_NIGHT */
    SKY_EFFECT_ROUTINES = 0xf661,           /* by EFFECT_KIND */

    /* Values. */
    EFFECT_STAR = 2, STAR_NOT_WON = 2, STAR_WORTH = 2, OWNER_NONE = 4, TASK_STARS_SWAP = 0x60,
    TASK_SKY_EFFECT = 0x66, SOUND_SKY = 0x6c, SOUND_SKY_STARS = 0x6d, SOUND_FLIGHT = 0x6e,
    COLOR_FLASH = 0xb2, COLOR_COMPANION = 0xb5, FLIGHT_PULL = 0x1500, LAYOUTS_SKY_SWITCH = 0xc925,
    LAYOUTS_COMPANION = 0xc979, LAYOUTS_COMPANION_SKY = 0xc981, COLORS_COMPANION = 0xd4f2,
    COLORS_COMPANION_SKY = 0xd512, PICTURE_NONE = 0xffff, COMPANION_ENDS = 0xffff,
    COMPANION_AT_SKY_CHANGE = 2,
    /* The figure starts to fly with 2.5 pixels a frame to the left and about 4 up. */
    FLIGHT_SPEED_X = 0xfffd, FLIGHT_SPEED_X_FRACTION = 0x8000,
    FLIGHT_SPEED_Y = 0xfffb, FLIGHT_SPEED_Y_FRACTION = 0xd800,
};

/* Work words. */
enum {
    /* The figure. */
    FIGURE_FRAMES = TASK_WORD_A,
    FIGURE_BRINGS_NIGHT = TASK_WORD_B,
    FIGURE_LEAVES = TASK_WORD_C,            /* 1 on the way out */
    FIGURE_FLASH_SET = TASK_WORD_C,         /* during the flash: 0 or 2, one of two color sets */
    FIGURE_COMPANION = TASK_WORD_D,         /* by day: the companion's task */
    /* The effects, task $66. */
    EFFECT_KIND = TASK_WORD_B,              /* 0 companion, 1 burst, EFFECT_STAR */
    COMPANION_FIGURE = TASK_WORD_A,         /* the figure's task */
    COMPANION_STATE = TASK_WORD_D,          /* 0 to 2, or COMPANION_ENDS */
    COMPANION_LAST_STATE = TASK_WORD_H, COMPANION_PICTURE_TIME = TASK_WORD_I,
    COMPANION_COLOR_TIME = TASK_WORD_E, COMPANION_COLOR_ROW = TASK_WORD_F,
    STAR_GOES_UP = TASK_WORD_A,
    /* The swap of the stars. */
    SWAP_PICTURE = TASK_WORD_B, SWAP_PICTURE_TIME = TASK_WORD_A,
    /* Words of other tasks: a foe (decomp_course_foes.c) and the goal star. */
    FOE_HIT_BY = TASK_WORD_A, FOE_STAR_OWNER = TASK_CLONE_NUMBER,
    GOAL_STAR_OWNER = TASK_WORD_C,          /* 0 or 2, or OWNER_NONE */
};

static RecompReturn SkySwitchArtUpload(CpuState *cpu);
static RecompReturn SkyCompanionAnimate(CpuState *cpu);
static RecompReturn SkyCompanionUpload(CpuState *cpu);
static RecompReturn SkyCompanionColors(CpuState *cpu);
static RecompReturn SkySwitchStarDrift(CpuState *cpu);
static RecompReturn StarsSwapOwners(CpuState *cpu);

/* $84:F0B9: Task $65, the figure that changes day and night after a ball has pressed the
 * sky switch. FIGURE_BRINGS_NIGHT = IS_NIGHT, already changed: 0 brings the day, 1 the
 * night. Halts at larger values. */
static RecompReturn SkySwitchTask(CpuState *cpu) {
    SetAbsY(cpu, 0xf0b9, TASK_LAYOUTS, LAYOUTS_SKY_SWITCH);
    SetAbsY(cpu, 0xf0bf, TASK_SPRITE_BUCKET, 0);
    LdaAbsY(cpu, 0xf0c5, FIGURE_BRINGS_NIGHT);
    CmpImm(cpu, 0xf0c8, 2);
    while (Bcs(cpu, 0xf0cb)) {}
    AslA(cpu, 0xf0cd);
    Tax(cpu, 0xf0ce);
    return JmpTableAway(cpu, 0xf0cf, SKY_SWITCH_ROUTINES);
}

/* $84:F0D6: It becomes day. The figure flies in with a companion (task $66), changes the
 * palette, flashes, flies out and clears SKY_CHANGE_STEP. With two players it also starts
 * the task that swaps the stars. */
static RecompReturn SkySwitchDay(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The companion comes along and knows the figure. */
    LdxImm(cpu, 0xf0d6, 0xf8);
    LdyImm(cpu, 0xf0d9, 0x90);
    LdaImm(cpu, 0xf0dc, TASK_SKY_EFFECT);
    GUEST_CALL(JslGuest(cpu, 0xf0df, AT(KdcHleTaskCreateScreen)));
    LdaAbs(cpu, 0xf0e3, IS_NIGHT);
    StaAbsY(cpu, 0xf0e6, EFFECT_KIND);
    LdaDp(cpu, 0xf0e9, DP_TASK);
    StaAbsY(cpu, 0xf0eb, COMPANION_FIGURE);
    Tax(cpu, 0xf0ee);
    Tya(cpu, 0xf0ef);
    StaAbsX(cpu, 0xf0f0, FIGURE_COMPANION);
    Txy(cpu, 0xf0f3);
    /* In from the right, in an arc. */
    GUEST_CALL(PlaySound(cpu, 0xf0f4, SOUND_FLIGHT));
    LdyDp(cpu, 0xf0fb, DP_TASK);
    SetAbsY(cpu, 0xf0fd, TASK_VELOCITY_X_FRACTION, FLIGHT_SPEED_X_FRACTION);
    SetAbsY(cpu, 0xf103, TASK_VELOCITY_X, FLIGHT_SPEED_X);
    SetAbsY(cpu, 0xf109, TASK_VELOCITY_Y_FRACTION, FLIGHT_SPEED_Y_FRACTION);
    SetAbsY(cpu, 0xf10f, TASK_VELOCITY_Y, FLIGHT_SPEED_Y);
    SetAbsY(cpu, 0xf115, FIGURE_FRAMES, 0);
    StaAbsY(cpu, 0xf11b, FIGURE_LEAVES);
    SetTaskUpdate(cpu, 0xf11e, AT(SkySwitchFlight));
    SetAbsY(cpu, 0xf12a, TASK_ANIMATION, 0);
    SLEEP(0xf130, 11);
    IncTask(cpu, 0xf137, TASK_ANIMATION);
    SLEEP(0xf13b, 11);
    /* Other tiles, before the pictures need them. */
    LdaImm(cpu, 0xf142, 1);
    GUEST_CALL(JsrBody(cpu, 0xf145, SkySwitchArtUpload));
    IncTask(cpu, 0xf148, TASK_ANIMATION);
    SLEEP(0xf14c, 11);
    /* The companion's next state. */
    LdxAbsY(cpu, 0xf153, FIGURE_COMPANION);
    SetAbsX(cpu, 0xf156, COMPANION_STATE, 1);
    IncTask(cpu, 0xf15c, TASK_ANIMATION);
    SLEEP(0xf160, 13);
    /* Stop. */
    SetAbsY(cpu, 0xf167, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xf16d, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xf170, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xf173, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xf176, TASK_CALLBACK_PC, 0);
    /* With two players the stars change sides. */
    LdaAbs(cpu, 0xf17c, TWO_PLAYER);
    if (!Beq(cpu, 0xf17f)) {
        GUEST_CALL(CreateTask(cpu, 0xf181, TASK_STARS_SWAP));
        LdyDp(cpu, 0xf188, DP_TASK);
    }
    /* The gesture that changes the sky. */
    IncTask(cpu, 0xf18a, TASK_ANIMATION);
    SLEEP(0xf18e, 15);
    LdaImm(cpu, 0xf195, 2);
    GUEST_CALL(JsrBody(cpu, 0xf198, SkySwitchArtUpload));
    IncTask(cpu, 0xf19b, TASK_ANIMATION);
    SLEEP(0xf19f, 2);
    IncTask(cpu, 0xf1a6, TASK_ANIMATION);
    SLEEP(0xf1aa, 15);
    LdaImm(cpu, 0xf1b1, 3);
    GUEST_CALL(JsrBody(cpu, 0xf1b4, SkySwitchArtUpload));
    LdxAbsY(cpu, 0xf1b7, FIGURE_COMPANION);
    SetAbsX(cpu, 0xf1ba, COMPANION_STATE, COMPANION_AT_SKY_CHANGE);
    /* The day palette, with a sound; another one if stars have changed hands. */
    JSL_AWAY(0xf1c0, AT(SkyPaletteLoad));
    LdaImm(cpu, 0xf1c4, SOUND_SKY);
    LdxAbs(cpu, 0xf1c7, TWO_PLAYER);
    if (!Beq(cpu, 0xf1ca)) {
        LdxAbs(cpu, 0xf1cc, STARS_CHANGED_HANDS);
        if (!Beq(cpu, 0xf1cf)) LdaImm(cpu, 0xf1d1, SOUND_SKY_STARS);
    }
    GUEST_CALL(JslGuest(cpu, 0xf1d4, AT(KdcHleSoundEffectPlay)));
    LdyDp(cpu, 0xf1d8, DP_TASK);
    /* Flash. */
    SetTaskUpdate(cpu, 0xf1da, AT(SkySwitchFlash));
    IncTask(cpu, 0xf1e6, TASK_ANIMATION);
    SLEEP(0xf1ea, 2);
    /* Ten rounds of two pictures. */
    SetAbsY(cpu, 0xf1f1, TASK_LOOPS, 9);
    for (;;) {
        SetAbsY(cpu, 0xf1f7, TASK_ANIMATION, 8);
        SLEEP(0xf1fd, 2);
        IncTask(cpu, 0xf204, TASK_ANIMATION);
        SLEEP(0xf208, 2);
        DecTask(cpu, 0xf20f, TASK_LOOPS);
        if (Beq(cpu, 0xf213)) break;
        JmpAbs(cpu, 0xf215);
    }
    /* The flash ends. */
    SetAbsY(cpu, 0xf218, TASK_CALLBACK_PC, 0);
    LdaImm(cpu, 0xf21e, 1);
    GUEST_CALL(JsrBody(cpu, 0xf221, SkySwitchArtUpload));
    LdxAbsY(cpu, 0xf224, FIGURE_COMPANION);
    SetAbsX(cpu, 0xf227, COMPANION_STATE, 1);
    SetAbsY(cpu, 0xf22d, TASK_ANIMATION, 3);
    SLEEP(0xf233, 2);
    IncTask(cpu, 0xf23a, TASK_ANIMATION);
    SLEEP(0xf23e, 15);
    /* Out to the left, in an arc. */
    LdxAbsY(cpu, 0xf245, FIGURE_COMPANION);
    SetAbsX(cpu, 0xf248, COMPANION_STATE, 0);
    SetAbsY(cpu, 0xf24e, FIGURE_FRAMES, 0);
    SetAbsY(cpu, 0xf254, FIGURE_LEAVES, 1);
    GUEST_CALL(PlaySound(cpu, 0xf25a, SOUND_FLIGHT));
    LdyDp(cpu, 0xf261, DP_TASK);
    SetTaskUpdate(cpu, 0xf263, AT(SkySwitchFlight));
    SetAbsY(cpu, 0xf26f, TASK_VELOCITY_X_FRACTION, FLIGHT_SPEED_X_FRACTION);
    SetAbsY(cpu, 0xf275, TASK_VELOCITY_X, FLIGHT_SPEED_X);
    /* Pictures of the way out. */
    SetAbsY(cpu, 0xf27b, TASK_ANIMATION, 4);
    SLEEP(0xf281, 13);
    SetAbsY(cpu, 0xf288, TASK_ANIMATION, 0xa);
    SLEEP(0xf28e, 11);
    /* Tiles of the last pictures. */
    LdaImm(cpu, 0xf295, 4);
    GUEST_CALL(JsrBody(cpu, 0xf298, SkySwitchArtUpload));
    IncTask(cpu, 0xf29b, TASK_ANIMATION);
    SLEEP(0xf29f, 11);
    IncTask(cpu, 0xf2a6, TASK_ANIMATION);
    SLEEP(0xf2aa, 11);
    /* Out of sight; the companion ends. */
    SetAbsY(cpu, 0xf2b1, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xf2b7, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xf2ba, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xf2bd, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xf2c0, TASK_CALLBACK_PC, 0);
    SetAbsY(cpu, 0xf2c6, TASK_ANIMATION, PICTURE_NONE);
    LdxAbsY(cpu, 0xf2cc, FIGURE_COMPANION);
    SetAbsX(cpu, 0xf2cf, COMPANION_STATE, COMPANION_ENDS);
    SLEEP(0xf2d5, 47);
    /* The course may go on. */
    StzAbs(cpu, 0xf2dc, SKY_CHANGE_STEP);
    LdyDp(cpu, 0xf2df, DP_TASK);
    return JmlBody(cpu, 0xf2e1, KdcHleTaskFree);
    }
}

/* $84:F2E5: A = 1 to 4. Upload one of the sets of tiles of the figure. */
static RecompReturn SkySwitchArtUpload(CpuState *cpu) {
    LdaWordTable(cpu, 0xf2e5, SKY_SWITCH_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xf2eb, AT(KdcHleUploadListQueue)));
    LdyDp(cpu, 0xf2ef, DP_TASK);
    return Rts(cpu, 0xf2f1);
}

/* $84:F329: It becomes night. As SkySwitchDay, with other pictures, no companion but a trail
 * of stars, and a burst when the palette changes. */
static RecompReturn SkySwitchNight(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* In from the right, in an arc, with a trail of stars. */
    GUEST_CALL(PlaySound(cpu, 0xf329, SOUND_FLIGHT));
    LdyDp(cpu, 0xf330, DP_TASK);
    SetAbsY(cpu, 0xf332, TASK_VELOCITY_X_FRACTION, FLIGHT_SPEED_X_FRACTION);
    SetAbsY(cpu, 0xf338, TASK_VELOCITY_X, FLIGHT_SPEED_X);
    SetAbsY(cpu, 0xf33e, TASK_VELOCITY_Y_FRACTION, FLIGHT_SPEED_Y_FRACTION);
    SetAbsY(cpu, 0xf344, TASK_VELOCITY_Y, FLIGHT_SPEED_Y);
    SetAbsY(cpu, 0xf34a, FIGURE_FRAMES, 0);
    StaAbsY(cpu, 0xf350, FIGURE_LEAVES);
    SetTaskUpdate(cpu, 0xf353, AT(SkySwitchFlight));
    /* Four rounds of four pictures. */
    SetAbsY(cpu, 0xf35f, TASK_LOOPS, 3);
    for (;;) {
        SetAbsY(cpu, 0xf365, TASK_ANIMATION, 0xd);
        SLEEP(0xf36b, 3);
        IncTask(cpu, 0xf372, TASK_ANIMATION);
        SLEEP(0xf376, 3);
        IncTask(cpu, 0xf37d, TASK_ANIMATION);
        SLEEP(0xf381, 3);
        IncTask(cpu, 0xf388, TASK_ANIMATION);
        SLEEP(0xf38c, 3);
        DecTask(cpu, 0xf393, TASK_LOOPS);
        if (Beq(cpu, 0xf397)) break;
        JmpAbs(cpu, 0xf399);
    }
    SetAbsY(cpu, 0xf39c, TASK_ANIMATION, 0xd);
    SLEEP(0xf3a2, 1);
    /* Stop. */
    SetAbsY(cpu, 0xf3a9, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xf3af, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xf3b2, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xf3b5, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xf3b8, TASK_CALLBACK_PC, 0);
    SLEEP(0xf3be, 19);
    /* With two players the stars change sides. */
    LdaAbs(cpu, 0xf3c5, TWO_PLAYER);
    if (!Beq(cpu, 0xf3c8)) {
        GUEST_CALL(CreateTask(cpu, 0xf3ca, TASK_STARS_SWAP));
        LdyDp(cpu, 0xf3d1, DP_TASK);
    }
    /* The sound; another one if stars have changed hands. */
    LdaImm(cpu, 0xf3d3, SOUND_SKY);
    LdxAbs(cpu, 0xf3d6, TWO_PLAYER);
    if (!Beq(cpu, 0xf3d9)) {
        LdxAbs(cpu, 0xf3db, STARS_CHANGED_HANDS);
        if (!Beq(cpu, 0xf3de)) LdaImm(cpu, 0xf3e0, SOUND_SKY_STARS);
    }
    GUEST_CALL(JslGuest(cpu, 0xf3e3, AT(KdcHleSoundEffectPlay)));
    LdyDp(cpu, 0xf3e7, DP_TASK);
    /* The gesture. */
    SetAbsY(cpu, 0xf3e9, TASK_ANIMATION, 0x11);
    SLEEP(0xf3ef, 4);
    IncTask(cpu, 0xf3f6, TASK_ANIMATION);
    SLEEP(0xf3fa, 4);
    IncTask(cpu, 0xf401, TASK_ANIMATION);
    SLEEP(0xf405, 4);
    IncTask(cpu, 0xf40c, TASK_ANIMATION);
    SLEEP(0xf410, 2);
    /* The burst and the night palette. */
    LdaAbsY(cpu, 0xf417, TASK_SCREEN_X);
    Tax(cpu, 0xf41a);
    LdaAbsY(cpu, 0xf41b, TASK_SCREEN_Y);
    Tay(cpu, 0xf41e);
    LdaImm(cpu, 0xf41f, TASK_SKY_EFFECT);
    GUEST_CALL(JslGuest(cpu, 0xf422, AT(KdcHleTaskCreateScreen)));
    LdaAbs(cpu, 0xf426, IS_NIGHT);
    StaAbsY(cpu, 0xf429, EFFECT_KIND);
    JSL_AWAY(0xf42c, AT(SkyPaletteLoad));
    LdyDp(cpu, 0xf430, DP_TASK);
    /* Flash. */
    SetTaskUpdate(cpu, 0xf432, AT(SkySwitchFlash));
    IncTask(cpu, 0xf43e, TASK_ANIMATION);
    SLEEP(0xf442, 2);
    IncTask(cpu, 0xf449, TASK_ANIMATION);
    SLEEP(0xf44d, 2);
    SetAbsY(cpu, 0xf454, TASK_ANIMATION, 0x17);
    SLEEP(0xf45a, 2);
    IncTask(cpu, 0xf461, TASK_ANIMATION);
    SLEEP(0xf465, 2);
    DecTask(cpu, 0xf46c, TASK_ANIMATION);
    SLEEP(0xf470, 2);
    /* The flash ends. */
    SetAbsY(cpu, 0xf477, TASK_CALLBACK_PC, 0);
    /* Three rounds of two pictures. */
    SetAbsY(cpu, 0xf47d, TASK_LOOPS, 2);
    for (;;) {
        SetAbsY(cpu, 0xf483, TASK_ANIMATION, 0x18);
        SLEEP(0xf489, 2);
        DecTask(cpu, 0xf490, TASK_ANIMATION);
        SLEEP(0xf494, 2);
        DecTask(cpu, 0xf49b, TASK_LOOPS);
        if (Beq(cpu, 0xf49f)) break;
        JmpAbs(cpu, 0xf4a1);
    }
    /* The gesture backwards. */
    SetAbsY(cpu, 0xf4a4, TASK_ANIMATION, 0x19);
    SLEEP(0xf4aa, 2);
    IncTask(cpu, 0xf4b1, TASK_ANIMATION);
    SLEEP(0xf4b5, 31);
    DecTask(cpu, 0xf4bc, TASK_ANIMATION);
    SLEEP(0xf4c0, 2);
    /* Put the pictures back. */
    SetAbsY(cpu, 0xf4c7, TASK_ANIMATION, 0x17);
    SLEEP(0xf4cd, 5);
    DecTask(cpu, 0xf4d4, TASK_ANIMATION);
    SLEEP(0xf4d8, 2);
    DecTask(cpu, 0xf4df, TASK_ANIMATION);
    SLEEP(0xf4e3, 2);
    SetAbsY(cpu, 0xf4ea, TASK_ANIMATION, 0x13);
    SLEEP(0xf4f0, 5);
    DecTask(cpu, 0xf4f7, TASK_ANIMATION);
    SLEEP(0xf4fb, 2);
    DecTask(cpu, 0xf502, TASK_ANIMATION);
    SLEEP(0xf506, 4);
    /* Stand. */
    SetAbsY(cpu, 0xf50d, TASK_ANIMATION, 0xd);
    SLEEP(0xf513, 15);
    /* Out to the left, with stars that go up. */
    SetAbsY(cpu, 0xf51a, FIGURE_FRAMES, 0);
    SetAbsY(cpu, 0xf520, FIGURE_LEAVES, 1);
    GUEST_CALL(PlaySound(cpu, 0xf526, SOUND_FLIGHT));
    LdyDp(cpu, 0xf52d, DP_TASK);
    SetTaskUpdate(cpu, 0xf52f, AT(SkySwitchFlight));
    SetAbsY(cpu, 0xf53b, TASK_VELOCITY_X_FRACTION, FLIGHT_SPEED_X_FRACTION);
    SetAbsY(cpu, 0xf541, TASK_VELOCITY_X, FLIGHT_SPEED_X);
    /* Four rounds of four pictures. */
    SetAbsY(cpu, 0xf547, TASK_LOOPS, 3);
    for (;;) {
        SetAbsY(cpu, 0xf54d, TASK_ANIMATION, 0xd);
        SLEEP(0xf553, 3);
        IncTask(cpu, 0xf55a, TASK_ANIMATION);
        SLEEP(0xf55e, 3);
        IncTask(cpu, 0xf565, TASK_ANIMATION);
        SLEEP(0xf569, 3);
        IncTask(cpu, 0xf570, TASK_ANIMATION);
        SLEEP(0xf574, 3);
        DecTask(cpu, 0xf57b, TASK_LOOPS);
        if (Beq(cpu, 0xf57f)) break;
        JmpAbs(cpu, 0xf581);
    }
    SetAbsY(cpu, 0xf584, TASK_ANIMATION, 0xd);
    SLEEP(0xf58a, 1);
    /* Out of sight. */
    SetAbsY(cpu, 0xf591, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xf597, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xf59a, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xf59d, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xf5a0, TASK_CALLBACK_PC, 0);
    SetAbsY(cpu, 0xf5a6, TASK_ANIMATION, PICTURE_NONE);
    SLEEP(0xf5ac, 39);
    /* The course may go on. */
    StzAbs(cpu, 0xf5b3, SKY_CHANGE_STEP);
    LdyDp(cpu, 0xf5b6, DP_TASK);
    return JmlBody(cpu, 0xf5b8, KdcHleTaskFree);
    }
}

/* $84:F5BC: Y = the figure. Every fourth frame, leave a star at its place; the star goes
 * down, or up on the way out (FIGURE_LEAVES). */
static RecompReturn SkySwitchTrail(CpuState *cpu) {
    LdaAbsY(cpu, 0xf5bc, FIGURE_FRAMES);
    CmpImm(cpu, 0xf5bf, 3);
    if (!Bcs(cpu, 0xf5c2)) {
        IncTask(cpu, 0xf5c4, FIGURE_FRAMES);
        return Rts(cpu, 0xf5c8);
    }
    SetAbsY(cpu, 0xf5c9, FIGURE_FRAMES, 0);
    /* A star at this place. */
    LdaAbsY(cpu, 0xf5cf, TASK_SCREEN_X);
    Tax(cpu, 0xf5d2);
    LdaAbsY(cpu, 0xf5d3, TASK_SCREEN_Y);
    Tay(cpu, 0xf5d6);
    LdaImm(cpu, 0xf5d7, TASK_SKY_EFFECT);
    GUEST_CALL(JslGuest(cpu, 0xf5da, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xf5de, EFFECT_KIND, EFFECT_STAR);
    LdxDp(cpu, 0xf5e4, DP_TASK);
    LdaAbsX(cpu, 0xf5e6, FIGURE_LEAVES);
    StaAbsY(cpu, 0xf5e9, STAR_GOES_UP);
    Txy(cpu, 0xf5ec);
    return Rts(cpu, 0xf5ed);
}

/* $84:F5EE: Update of the figure in flight: pull it down a little more, so that it flies in
 * an arc. By night it leaves stars. */
static RecompReturn SkySwitchFlight(CpuState *cpu) {
    LdaImm(cpu, 0xf5ee, FLIGHT_PULL);
    AddAbsY(cpu, 0xf5f1, TASK_VELOCITY_Y_FRACTION);
    StaAbsY(cpu, 0xf5f5, TASK_VELOCITY_Y_FRACTION);
    LdaImm(cpu, 0xf5f8, 0);
    AdcAbsY(cpu, 0xf5fb, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xf5fe, TASK_VELOCITY_Y);
    LdaAbsY(cpu, 0xf601, FIGURE_BRINGS_NIGHT);
    if (!Beq(cpu, 0xf604)) {
        GUEST_CALL(JsrBody(cpu, 0xf606, SkySwitchTrail));
    }
    return Rtl(cpu, 0xf609);
}

/* $84:F60A: Update of the figure while the sky changes: every second frame, switch some
 * sprite colors between two sets. */
static RecompReturn SkySwitchFlash(CpuState *cpu) {
    /* Every second frame. */
    LdaAbsY(cpu, 0xf60a, FIGURE_FRAMES);
    CmpImm(cpu, 0xf60d, 1);
    if (!Bcs(cpu, 0xf610)) {
        IncTask(cpu, 0xf612, FIGURE_FRAMES);
        return Rtl(cpu, 0xf616);
    }
    SetAbsY(cpu, 0xf617, FIGURE_FRAMES, 0);
    LdaAbsY(cpu, 0xf61d, FIGURE_FLASH_SET);
    EorImm(cpu, 0xf620, 2);
    StaAbsY(cpu, 0xf623, FIGURE_FLASH_SET);
    /* Three colors by day, four by night. */
    LdaImm(cpu, 0xf626, 6);
    LdxAbsY(cpu, 0xf629, FIGURE_BRINGS_NIGHT);
    if (!Beq(cpu, 0xf62c)) LdaImm(cpu, 0xf62e, 8);
    Pha(cpu, 0xf631);
    LdaAbsY(cpu, 0xf632, FIGURE_BRINGS_NIGHT);
    AslA(cpu, 0xf635);
    AslA(cpu, 0xf636);
    AddAbsY(cpu, 0xf637, FIGURE_FLASH_SET);
    Tax(cpu, 0xf63b);
    LdaLongX(cpu, 0xf63c, SKY_FLASH_COLORS);
    Tax(cpu, 0xf640);
    Pla(cpu, 0xf641);
    LdyImm(cpu, 0xf642, COLOR_FLASH);
    GUEST_CALL(JslGuest(cpu, 0xf645, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0xf649, DP_TASK);
    return Rtl(cpu, 0xf64b);
}

/* $84:F654: Task $66. EFFECT_KIND picks the effect: 0 the companion by day, 1 the burst by
 * night, 2 a star of the trail. Halts at larger values. */
static RecompReturn SkySwitchEffectTask(CpuState *cpu) {
    LdaAbsY(cpu, 0xf654, EFFECT_KIND);
    CmpImm(cpu, 0xf657, 3);
    while (Bcs(cpu, 0xf65a)) {}
    AslA(cpu, 0xf65c);
    Tax(cpu, 0xf65d);
    return JmpTableAway(cpu, 0xf65e, SKY_EFFECT_ROUTINES);
}

/* $84:F667: Effect 0: a second sprite that stays with the figure in COMPANION_FIGURE. The
 * figure sets its state in COMPANION_STATE, 0 to 2, and ends it with a negative value. */
static RecompReturn SkyCompanion(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xf667, TASK_LAYOUTS, LAYOUTS_COMPANION);
    SetAbsY(cpu, 0xf66d, TASK_SPRITE_BUCKET, 1);
    SetAbsY(cpu, 0xf673, TASK_ANIMATION, 0);
    SetAbsY(cpu, 0xf679, COMPANION_STATE, 0);
    /* Also its last state, picture time, color time and color row. */
    for (unsigned i = 0; i < 4; ++i)
        StaAbsY(cpu, (uint16_t)(0xf67f + 3 * i), (uint16_t)(COMPANION_LAST_STATE + 128 * i));
    SetTaskUpdate(cpu, 0xf68b, AT(SkyCompanionUpdate));
    do {
        SLEEP(0xf697, 0);
        LdaAbsY(cpu, 0xf69e, COMPANION_STATE);
    } while (Bpl(cpu, 0xf6a1));
    SetAbsY(cpu, 0xf6a3, TASK_CALLBACK_PC, 0);
    LdyDp(cpu, 0xf6a9, DP_TASK);
    return JmlBody(cpu, 0xf6ab, KdcHleTaskFree);
    }
}

/* $84:F6AF: Update of the companion: go to the figure's place, animate, and turn the
 * colors. */
static RecompReturn SkyCompanionUpdate(CpuState *cpu) {
    /* To the figure. */
    LdaAbsY(cpu, 0xf6af, COMPANION_FIGURE);
    Tax(cpu, 0xf6b2);
    LdaAbsX(cpu, 0xf6b3, TASK_SCREEN_X);
    StaAbsY(cpu, 0xf6b6, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xf6b9, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xf6bc, TASK_SCREEN_Y);
    GUEST_CALL(JsrBody(cpu, 0xf6bf, SkyCompanionAnimate));
    GUEST_CALL(JsrBody(cpu, 0xf6c2, SkyCompanionColors));
    return Rtl(cpu, 0xf6c5);
}

/* $84:F6C6: Step through four pictures; the state gives the time of each and, from state 2
 * on, other layouts. */
static RecompReturn SkyCompanionAnimate(CpuState *cpu) {
    LdaAbsY(cpu, 0xf6c6, COMPANION_STATE);
    CmpAbsY(cpu, 0xf6c9, COMPANION_LAST_STATE);
    if (!Beq(cpu, 0xf6cc)) StaAbsY(cpu, 0xf6ce, COMPANION_LAST_STATE);
    AslA(cpu, 0xf6d1);
    Tax(cpu, 0xf6d2);
    /* The time of this picture. */
    LdaAbsY(cpu, 0xf6d3, COMPANION_PICTURE_TIME);
    CmpLongX(cpu, 0xf6d6, COMPANION_TIMES);
    if (!Bcs(cpu, 0xf6da)) {
        IncTask(cpu, 0xf6dc, COMPANION_PICTURE_TIME);
        return Rts(cpu, 0xf6e0);
    }
    /* Layouts by state. */
    LdxImm(cpu, 0xf6e1, LAYOUTS_COMPANION);
    LdaAbsY(cpu, 0xf6e4, COMPANION_STATE);
    CmpImm(cpu, 0xf6e7, COMPANION_AT_SKY_CHANGE);
    if (!Bcc(cpu, 0xf6ea)) LdxImm(cpu, 0xf6ec, LAYOUTS_COMPANION_SKY);
    Txa(cpu, 0xf6ef);
    StaAbsY(cpu, 0xf6f0, TASK_LAYOUTS);
    SetAbsY(cpu, 0xf6f3, COMPANION_PICTURE_TIME, 0);
    /* The next of four pictures. */
    IncTask(cpu, 0xf6f9, TASK_ANIMATION);
    LdaAbsX(cpu, 0xf6fd, TASK_ANIMATION);
    CmpImm(cpu, 0xf700, 4);
    if (!Bcc(cpu, 0xf703)) SetAbsX(cpu, 0xf705, TASK_ANIMATION, 0);
    GUEST_CALL(JsrBody(cpu, 0xf70b, SkyCompanionUpload));
    return Rts(cpu, 0xf70e);
}

/* $84:F715: Upload the tiles of the companion's picture, from the list for its state. */
static RecompReturn SkyCompanionUpload(CpuState *cpu) {
    enum { UPLOAD_LIST = 0x20 };
    LdaAbsY(cpu, 0xf715, TASK_ANIMATION);
    LdaWordTable(cpu, 0xf718, COMPANION_UPLOADS);
    StaDp(cpu, 0xf71e, UPLOAD_LIST);
    LdaAbsY(cpu, 0xf720, COMPANION_STATE);
    CmpImm(cpu, 0xf723, COMPANION_AT_SKY_CHANGE);
    if (!Bcc(cpu, 0xf726)) {
        LdaLongX(cpu, 0xf728, COMPANION_UPLOADS_SKY);
        StaDp(cpu, 0xf72c, UPLOAD_LIST);
    }
    LdaDp(cpu, 0xf72e, UPLOAD_LIST);
    GUEST_CALL(JslGuest(cpu, 0xf730, AT(KdcHleUploadListQueue)));
    LdyDp(cpu, 0xf734, DP_TASK);
    return Rts(cpu, 0xf736);
}

/* $84:F76B: Every ninth frame, copy the next of four color rows to the companion; state 2
 * has its own rows. */
static RecompReturn SkyCompanionColors(CpuState *cpu) {
    LdaAbsY(cpu, 0xf76b, COMPANION_COLOR_TIME);
    CmpImm(cpu, 0xf76e, 8);
    if (!Bcs(cpu, 0xf771)) {
        IncTask(cpu, 0xf773, COMPANION_COLOR_TIME);
        return Rts(cpu, 0xf777);
    }
    /* The colors by state. */
    SetAbsY(cpu, 0xf778, COMPANION_COLOR_TIME, 0);
    LdaImm(cpu, 0xf77e, COLORS_COMPANION);
    LdxAbsY(cpu, 0xf781, COMPANION_STATE);
    CpxImm(cpu, 0xf784, COMPANION_AT_SKY_CHANGE);
    if (!Bcc(cpu, 0xf787)) LdaImm(cpu, 0xf789, COLORS_COMPANION_SKY);
    /* The next row. */
    LdxAbsY(cpu, 0xf78c, COMPANION_COLOR_ROW);
    AddLongX(cpu, 0xf78f, COMPANION_COLOR_ROWS);
    Pha(cpu, 0xf794);
    Inx(cpu, 0xf795);
    Inx(cpu, 0xf796);
    CpxImm(cpu, 0xf797, 8);
    if (!Bcc(cpu, 0xf79a)) LdxImm(cpu, 0xf79c, 0);
    Txa(cpu, 0xf79f);
    StaAbsY(cpu, 0xf7a0, COMPANION_COLOR_ROW);
    Plx(cpu, 0xf7a3);
    LdaImm(cpu, 0xf7a4, 8);
    LdyImm(cpu, 0xf7a7, COLOR_COMPANION);
    GUEST_CALL(JslGuest(cpu, 0xf7aa, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0xf7ae, DP_TASK);
    return Rts(cpu, 0xf7b0);
}

/* $84:F7B9: Effect 1: a burst of ten pictures, then end. */
static RecompReturn SkySwitchBurst(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xf7b9, TASK_LAYOUTS, LAYOUTS_SKY_SWITCH);
    SetAbsY(cpu, 0xf7bf, TASK_SPRITE_BUCKET, 0);
    SetAbsY(cpu, 0xf7c5, TASK_ANIMATION, 0x1b);
    SetAbsY(cpu, 0xf7cb, TASK_LOOPS, 9);
    for (;;) {
        IncTask(cpu, 0xf7d1, TASK_ANIMATION);
        SLEEP(0xf7d5, 3);
        DecTask(cpu, 0xf7dc, TASK_LOOPS);
        if (Beq(cpu, 0xf7e0)) break;
        JmpAbs(cpu, 0xf7e2);
    }
    LdyDp(cpu, 0xf7e5, DP_TASK);
    return JmlBody(cpu, 0xf7e7, KdcHleTaskFree);
    }
}

/* $84:F7EB: Effect 2: a star of the trail. It drifts to the right while its pictures grow
 * bright and pale again, then ends. */
static RecompReturn SkySwitchStar(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xf7eb, TASK_LAYOUTS, LAYOUTS_SKY_SWITCH);
    SetAbsY(cpu, 0xf7f1, TASK_SPRITE_BUCKET, 1);
    /* To the right. */
    SetAbsY(cpu, 0xf7f7, TASK_VELOCITY_X_FRACTION, 0);
    SetAbsY(cpu, 0xf7fd, TASK_VELOCITY_X, 2);
    GUEST_CALL(JsrBody(cpu, 0xf803, SkySwitchStarDrift));
    /* Brighter. */
    SetAbsY(cpu, 0xf806, TASK_ANIMATION, 0x29);
    SLEEP(0xf80c, 3);
    DecTask(cpu, 0xf813, TASK_ANIMATION);
    SLEEP(0xf817, 3);
    DecTask(cpu, 0xf81e, TASK_ANIMATION);
    SLEEP(0xf822, 3);
    DecTask(cpu, 0xf829, TASK_ANIMATION);
    SLEEP(0xf82d, 3);
    DecTask(cpu, 0xf834, TASK_ANIMATION);
    SLEEP(0xf838, 3);
    /* Paler. */
    IncTask(cpu, 0xf83f, TASK_ANIMATION);
    SLEEP(0xf843, 3);
    IncTask(cpu, 0xf84a, TASK_ANIMATION);
    SLEEP(0xf84e, 3);
    IncTask(cpu, 0xf855, TASK_ANIMATION);
    SLEEP(0xf859, 3);
    IncTask(cpu, 0xf860, TASK_ANIMATION);
    SLEEP(0xf864, 3);
    LdyDp(cpu, 0xf86b, DP_TASK);
    return JmlBody(cpu, 0xf86d, KdcHleTaskFree);
    }
}

/* $84:F871: Y = the star. Start it a random distance off and give it a random slow speed,
 * down, or up if STAR_GOES_UP is set. */
static RecompReturn SkySwitchStarDrift(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0xf871, AT(KdcHleRandom)));
    AndImm(cpu, 0xf875, 7);
    AslA(cpu, 0xf878);
    Tax(cpu, 0xf879);
    LdyDp(cpu, 0xf87a, DP_TASK);
    LdaAbsY(cpu, 0xf87c, TASK_SCREEN_Y);
    AddLongX(cpu, 0xf87f, SKY_STAR_OFFSETS);
    StaAbsY(cpu, 0xf884, TASK_SCREEN_Y);
    /* Up on the way out. */
    LdaAbsY(cpu, 0xf887, STAR_GOES_UP);
    if (!Beq(cpu, 0xf88a)) {
        LdaLongX(cpu, 0xf88c, SKY_STAR_SPEEDS);
        EorImm(cpu, 0xf890, 0xffff);
        IncA(cpu, 0xf893);
        Pha(cpu, 0xf894);
        Xba(cpu, 0xf895);
        OraImm(cpu, 0xf896, 0xff00);
        StaAbsY(cpu, 0xf899, TASK_VELOCITY_Y);
        Pla(cpu, 0xf89c);
        AndImm(cpu, 0xf89d, 0xff);
        StaAbsY(cpu, 0xf8a0, TASK_VELOCITY_Y_FRACTION);
        return Rts(cpu, 0xf8a3);
    }
    /* Down on the way in. */
    LdaLongX(cpu, 0xf8a4, SKY_STAR_SPEEDS);
    Pha(cpu, 0xf8a8);
    Xba(cpu, 0xf8a9);
    AndImm(cpu, 0xf8aa, 0xff);
    StaAbsY(cpu, 0xf8ad, TASK_VELOCITY_Y);
    Pla(cpu, 0xf8b0);
    AndImm(cpu, 0xf8b1, 0xff);
    StaAbsY(cpu, 0xf8b4, TASK_VELOCITY_Y_FRACTION);
    return Rts(cpu, 0xf8b7);
}

/* $84:F8D8: Task $60, with two players: all stars that were won change their owner. The
 * colors change 16 times, every 4 frames; then the swap itself is done. */
static RecompReturn StarsSwapTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaImm(cpu, 0xf8d8, 0);
    StzAbsX(cpu, 0xf8db, SWAP_PICTURE);
    IncA(cpu, 0xf8de);
    StaAbsX(cpu, 0xf8df, SWAP_PICTURE_TIME);
    SetTaskUpdate(cpu, 0xf8e2, AT(StarsSwapUploads));
    SetAbsY(cpu, 0xf8ee, TASK_LOOPS, 0x10);
    for (;;) {
        /* Show the stars in the other player's colors and back. */
        SLEEP(0xf8f4, 3);
        LdaAbs(cpu, 0xf8fb, STAR_COLORS_SWAPPED);
        EorImm(cpu, 0xf8fe, 1);
        StaAbs(cpu, 0xf901, STAR_COLORS_SWAPPED);
        DecTask(cpu, 0xf904, TASK_LOOPS);
        if (Beq(cpu, 0xf908)) break;
        JmpAbs(cpu, 0xf90a);
    }
    GUEST_CALL(JsrBody(cpu, 0xf90d, StarsSwapOwners));
    LdyDp(cpu, 0xf910, DP_TASK);
    return JmlBody(cpu, 0xf912, KdcHleTaskFree);
    }
}

/* $84:F916: Update of StarsSwapTask: animate the stars' tiles, a picture every 2 frames. */
static RecompReturn StarsSwapUploads(CpuState *cpu) {
    DecTask(cpu, 0xf916, SWAP_PICTURE_TIME);
    if (!Bne(cpu, 0xf91a)) {
        SetAbsY(cpu, 0xf91c, SWAP_PICTURE_TIME, 2);
        LdaAbsY(cpu, 0xf922, SWAP_PICTURE);
        Tax(cpu, 0xf925);
        IncA(cpu, 0xf926);
        AndImm(cpu, 0xf927, 3);
        StaAbsY(cpu, 0xf92a, SWAP_PICTURE);
        Txa(cpu, 0xf92d);
        LdaWordTable(cpu, 0xf92e, STARS_SWAP_UPLOADS);
        GUEST_CALL(JslGuest(cpu, 0xf934, AT(KdcHleUploadListQueue)));
    }
    return Rtl(cpu, 0xf938);
}

/* $84:F939: Give every star that an enemy left, and the goal star, to the other player, and
 * count the stars of both again. An enemy that has not been hit has no owner (2). */
static RecompReturn StarsSwapOwners(CpuState *cpu) {
    StzAbs(cpu, 0xf939, PLAYER_STARS);
    StzAbs(cpu, 0xf93c, OTHER_PLAYER_STARS);
    LdyImm(cpu, 0xf93f, 0);
    for (;;) {
        /* All enemies, up to the negative end mark. */
        LdxAbsY(cpu, 0xf942, FOE_OBJECTS);
        if (Bmi(cpu, 0xf945)) break;
        LdaAbsX(cpu, 0xf947, OBJECT_TASK);
        Tax(cpu, 0xf94a);
        LdaAbsX(cpu, 0xf94b, FOE_HIT_BY);
        CmpImm(cpu, 0xf94e, STAR_NOT_WON);
        if (!Beq(cpu, 0xf951)) {
            /* To the other player. */
            StaAbsX(cpu, 0xf953, FOE_STAR_OWNER);
            EorImm(cpu, 0xf956, 1);
            StaAbsX(cpu, 0xf959, FOE_HIT_BY);
            AslA(cpu, 0xf95c);
            Phx(cpu, 0xf95d);
            Tax(cpu, 0xf95e);
            /* Count it. */
            IncAbsX(cpu, 0xf95f, PLAYER_STARS);
            LdaLongX(cpu, 0xf962, ENEMY_STAR_LAYOUTS);
            Plx(cpu, 0xf966);
            StaAbsX(cpu, 0xf967, TASK_LAYOUTS);
        }
        Iny(cpu, 0xf96a);
        Iny(cpu, 0xf96b);
        Bra(cpu, 0xf96c);
    }
    /* The goal star, if there is one and somebody owns it. */
    LdyAbs(cpu, 0xf96e, GOAL_STAR_TASK);
    if (!Bmi(cpu, 0xf971)) {
        LdaAbsY(cpu, 0xf973, GOAL_STAR_OWNER);
        CmpImm(cpu, 0xf976, OWNER_NONE);
        if (!Beq(cpu, 0xf979)) {
            /* It counts for two. */
            StzAbs(cpu, 0xf97b, GOAL_STARS);
            StzAbs(cpu, 0xf97e, OTHER_GOAL_STARS);
            EorImm(cpu, 0xf981, 2);
            StaAbsY(cpu, 0xf984, GOAL_STAR_OWNER);
            Tax(cpu, 0xf987);
            SetAbsX(cpu, 0xf988, GOAL_STARS, STAR_WORTH);
            LdaLongX(cpu, 0xf98e, GOAL_STAR_SWAP_LAYOUTS);
            StaAbsY(cpu, 0xf992, TASK_LAYOUTS);
        }
    }
    /* Show the new counts. */
    GUEST_CALL(JslBody(cpu, 0xf995, BuildTwoPlayerStarColumns));
    GUEST_CALL(JslBody(cpu, 0xf999, UploadTwoPlayerStarColumns));
    return Rts(cpu, 0xf99d);
}

const KdcRoutine kdc_sky_switch_routines[] = {
    { 0x84f0b9, 0, 0, SkySwitchTask, NULL },
    { 0x84f0d6, 3, 0, SkySwitchDay, RESUMES(0xf137, 0xf142, 0xf153, 0xf167, 0xf195, 0xf1a6, 0xf1b1,
        0xf1c4, 0xf1f1, 0xf204, 0xf20f, 0xf23a, 0xf245, 0xf288, 0xf295, 0xf2a6, 0xf2b1, 0xf2dc) },
    { 0x84f2e5, 2, 0, SkySwitchArtUpload, NULL },
    { 0x84f329, 3, 0, SkySwitchNight, RESUMES(0xf372, 0xf37d, 0xf388, 0xf393, 0xf3a9, 0xf3c5,
        0xf3f6, 0xf401, 0xf40c, 0xf417, 0xf430, 0xf449, 0xf454, 0xf461, 0xf46c, 0xf477, 0xf490,
        0xf49b, 0xf4b1, 0xf4bc, 0xf4c7, 0xf4d4, 0xf4df, 0xf4ea, 0xf4f7, 0xf502, 0xf50d, 0xf51a,
        0xf55a, 0xf565, 0xf570, 0xf57b, 0xf591, 0xf5b3) },
    { 0x84f5bc, 2, 0, SkySwitchTrail, NULL },
    { 0x84f5ee, 3, 0, SkySwitchFlight, NULL },
    { 0x84f60a, 3, 0, SkySwitchFlash, NULL },
    { 0x84f654, 0, 0, SkySwitchEffectTask, NULL },
    { 0x84f667, 3, 0, SkyCompanion, RESUMES(0xf69e) },
    { 0x84f6af, 3, 0, SkyCompanionUpdate, NULL },
    { 0x84f6c6, 2, 0, SkyCompanionAnimate, NULL },
    { 0x84f715, 2, 0, SkyCompanionUpload, NULL },
    { 0x84f76b, 2, 0, SkyCompanionColors, NULL },
    { 0x84f7b9, 3, 0, SkySwitchBurst, RESUMES(0xf7dc) },
    { 0x84f7eb, 3, 0, SkySwitchStar, RESUMES(0xf813, 0xf81e, 0xf829, 0xf834, 0xf83f, 0xf84a,
        0xf855, 0xf860, 0xf86b) },
    { 0x84f871, 2, 0, SkySwitchStarDrift, NULL },
    { 0x84f8d8, 3, 0, StarsSwapTask, RESUMES(0xf8fb) },
    { 0x84f916, 3, 0, StarsSwapUploads, NULL },
    { 0x84f939, 2, 0, StarsSwapOwners, NULL },
};
const unsigned kdc_sky_switch_routine_count =
    sizeof(kdc_sky_switch_routines) / sizeof(kdc_sky_switch_routines[0]);

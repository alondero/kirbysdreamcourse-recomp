/* Game over and the question whether to continue, $83:D856-$83:DA25.
 *
 * Three screens follow each other: the game over picture with its actors, the score card so
 * far (not after the final battle), and the choice between going on and the title screen.
 * The tasks of the screens and these routines talk through GAME_OVER_STATE: the picture's
 * task makes it nonzero when its time is over, and the choice's task sets it to 1 when the
 * player has decided and its actors are done (docs/score-cards.md).
 *
 * docs/score-cards.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PAD_BUTTONS = 0x5f, FADE_REQUEST = 0x7f, BG_SCROLL_Y = 0x88, BALL_SCRIPT = 0x17fb,
    BALL_SCRIPT_PLAYER_2 = 0x17fd, PLAYER_ENERGY = 0xd7f0, PLAYER_2_ENERGY = 0xd7f2,
    GAME_OVER_STATE = 0xece3,

    /* Values. */
    CONTINUE_DONE = 1, ENERGY_ONE_PLAYER = 4, ENERGY_TWO_PLAYERS = 6, GAME_OVER_LAYOUT = 9,
    MUSIC_CONTINUE = 0x8e, MUSIC_GAME_OVER = 0x9e, TASK_GAME_OVER_TIMER = 0xb0,
    TASK_GAME_OVER_FIGURE = 0xb1, TASK_CONTINUE_CURSOR = 0xb4, FADE_IN = 0x101,
    BUTTONS_SKIP = 0xd0c0, STATE_WAITING = 0xffff,
};


/* $83:D856: Show the three screens and give both players fresh energy, 4 for one player and
 * 6 for two. The caller reads the choice in $6980: nonzero means back to the title screen. */
static RecompReturn GameOver(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The balls are no longer drawn. */
    LdxAbs(cpu, 0xd856, BALL_SCRIPT);
    GUEST_CALL(JslGuest(cpu, 0xd859, 0x878087));   /* KdcHleScriptStop */
    LdxAbs(cpu, 0xd85d, BALL_SCRIPT_PLAYER_2);
    GUEST_CALL(JslGuest(cpu, 0xd860, 0x878087));   /* KdcHleScriptStop */
    StzAbs(cpu, 0xd864, GAME_OVER_STATE);
    JSR_AWAY(0xd867, 0x83d8cc);   /* GameOverPicture */
    /* This word is FINAL_BATTLE here: no card after the last boss. */
    LdaAbs(cpu, 0xd86a, TERRAIN_BUCKETS_ENABLED);
    if (!Bne(cpu, 0xd86d)) {
        JSR_AWAY(0xd86f, 0x83d944);   /* GameOverScoreCard */
    }
    StzAbs(cpu, 0xd872, TERRAIN_BUCKETS_ENABLED);
    JSR_AWAY(0xd875, 0x83d9ab);   /* GameOverContinue */
    LdaImm(cpu, 0xd878, ENERGY_ONE_PLAYER);
    LdxAbs(cpu, 0xd87b, TWO_PLAYER);
    if (!Beq(cpu, 0xd87e)) LdaImm(cpu, 0xd880, ENERGY_TWO_PLAYERS);
    StaAbs(cpu, 0xd883, PLAYER_ENERGY);
    StaAbs(cpu, 0xd886, PLAYER_2_ENERGY);
    StzAbs(cpu, 0xd889, CARDS_LOADING);
    return Rtl(cpu, 0xd88c);
    }
}

/* $83:D88D: Reset the screen and load the layout, graphics and palette that the picture and
 * the choice share. */
static RecompReturn GameOverGraphicsLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xd88d, 0x80, SceneReset));
    LdaImm(cpu, 0xd891, GAME_OVER_LAYOUT);
    GUEST_CALL(JslBody(cpu, 0xd894, 0x80, DisplayLayoutLoad));
    LdaImm(cpu, 0xd898, 0x8b);
    LdxImm(cpu, 0xd89b, 0xbeab);
    JSL_AWAY(0xd89e, 0x80ca9c);   /* GraphicsDecode */
    GUEST_CALL(QueueUpload(cpu, 0xd8a2, 0xd8bb));
    LdaImm(cpu, 0xd8a9, 0x91);
    LdxImm(cpu, 0xd8ac, 0x8d80);
    JSL_AWAY(0xd8af, 0x80ca9c);   /* GraphicsDecode */
    LdaImm(cpu, 0xd8b3, 0x17);
    JSL_AWAY(0xd8b6, 0x80d2fe);   /* PaletteLoad */
    return Rts(cpu, 0xd8ba);
    }
}

/* $83:D8CC: Show the game over picture with its music until a button is pressed or its task
 * ends the screen. */
static RecompReturn GameOverPicture(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSR_AWAY(0xd8cc, 0x83d88d);   /* GameOverGraphicsLoad */
    /* Background 1 in front; the sprites are added to it by color math. */
    Sep(cpu, 0xd8cf, 0x20);
    LdaImm(cpu, 0xd8d1, 1);
    StaLong(cpu, 0xd8d3, TM);
    LdaImm(cpu, 0xd8d7, 0x10);
    StaLong(cpu, 0xd8d9, TS);
    LdaImm(cpu, 0xd8dd, 2);
    StaLong(cpu, 0xd8df, CGWSEL);
    LdaImm(cpu, 0xd8e3, 0x61);
    StaLong(cpu, 0xd8e5, CGADSUB);
    LdaImm(cpu, 0xd8e9, 0xe0);
    StaLong(cpu, 0xd8eb, COLDATA);
    Rep(cpu, 0xd8ef, 0x20);
    /* The tilemap, and the two tasks of the picture. */
    GUEST_CALL(QueueUpload(cpu, 0xd8f1, 0xd93b));
    GUEST_CALL(CreateTask(cpu, 0xd8f8, TASK_GAME_OVER_TIMER));
    GUEST_CALL(CreateTask(cpu, 0xd8ff, TASK_GAME_OVER_FIGURE));
    /* Load the music while the screen fades in, and start it eight frames later. */
    SetAbs(cpu, 0xd906, FADE_REQUEST, FADE_IN);
    LdaImm(cpu, 0xd90c, MUSIC_GAME_OVER);
    GUEST_CALL(JslGuest(cpu, 0xd90f, 0x80b521));   /* KdcHleMusicLoad */
    JSL_AWAY(0xd913, 0x808fc8);   /* ScreenFadeInWait */
    LdaImm(cpu, 0xd917, 8);
    JSL_AWAY(0xd91a, 0x808faa);   /* MenuWaitFrames */
    LdaImm(cpu, 0xd91e, MUSIC_GAME_OVER);
    GUEST_CALL(JslGuest(cpu, 0xd921, 0x80b4f1));   /* KdcHleMusicStart */
    do {
        /* Until a button or the end of the picture's time. */
        JSL_AWAY(0xd925, 0x808f5b);
        LdaAbs(cpu, 0xd929, PAD_BUTTONS);
        AndImm(cpu, 0xd92c, BUTTONS_SKIP);
        if (Bne(cpu, 0xd92f)) break;
        LdaAbs(cpu, 0xd931, GAME_OVER_STATE);
    } while (Beq(cpu, 0xd934));
    JSL_AWAY(0xd936, 0x808fd8);   /* ScreenFadeOut */
    return Rts(cpu, 0xd93a);
    }
}

/* $83:D944: Show the score card of the course until a button is pressed. */
static RecompReturn GameOverScoreCard(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xd944, 0x80, SceneReset));
    /* Layout, graphics and palette as in a course, then the card. */
    LdaImm(cpu, 0xd948, 0);
    GUEST_CALL(JslBody(cpu, 0xd94b, 0x80, DisplayLayoutLoad));
    LdaImm(cpu, 0xd94f, 0);
    JSL_AWAY(0xd952, 0x80ce45);   /* GraphicsLoad */
    LdaImm(cpu, 0xd956, 0);
    JSL_AWAY(0xd959, 0x80d2fe);   /* PaletteLoad */
    SetAbs(cpu, 0xd95d, CARDS_LOADING, 1);
    JSL_AWAY(0xd963, 0x83c8dd);   /* ScoreCards */
    /* Only the card and the sprites, without color math. */
    Sep(cpu, 0xd967, 0x20);
    LdaImm(cpu, 0xd969, 0x11);
    StaLong(cpu, 0xd96b, TM);
    LdaImm(cpu, 0xd96f, 0);
    StaLong(cpu, 0xd971, BG12NBA);
    StaLong(cpu, 0xd975, TS);
    StaLong(cpu, 0xd979, CGADSUB);
    StaLong(cpu, 0xd97d, CGWSEL);
    Rep(cpu, 0xd981, 0x20);
    SetAbs(cpu, 0xd983, FADE_REQUEST, FADE_IN);
    JSL_AWAY(0xd989, 0x808fc8);   /* ScreenFadeInWait */
    LdaImm(cpu, 0xd98d, 8);
    JSL_AWAY(0xd990, 0x808faa);   /* MenuWaitFrames */
    do {
        /* Wait for a button. */
        JSL_AWAY(0xd994, 0x808f5b);
        LdaAbs(cpu, 0xd998, PAD_BUTTONS);
        AndImm(cpu, 0xd99b, BUTTONS_SKIP);
    } while (Beq(cpu, 0xd99e));
    SetAbs(cpu, 0xd9a0, GAME_OVER_STATE, STATE_WAITING);
    JSL_AWAY(0xd9a6, 0x808fd8);   /* ScreenFadeOut */
    return Rts(cpu, 0xd9aa);
    }
}

/* $83:D9AB: Show the choice to continue and wait until its task has set GAME_OVER_STATE to
 * 1. */
static RecompReturn GameOverContinue(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSR_AWAY(0xd9ab, 0x83d88d);   /* GameOverGraphicsLoad */
    /* The second screenful of the same graphics. */
    SetAbs(cpu, 0xd9ae, BG_SCROLL_Y, 0x100);
    Sep(cpu, 0xd9b4, 0x20);
    LdaImm(cpu, 0xd9b6, 0x13);
    StaLong(cpu, 0xd9b8, TM);
    LdaImm(cpu, 0xd9bc, 0);
    StaLong(cpu, 0xd9be, TS);
    StaLong(cpu, 0xd9c2, CGADSUB);
    StaLong(cpu, 0xd9c6, CGWSEL);
    Rep(cpu, 0xd9ca, 0x20);
    GUEST_CALL(QueueUpload(cpu, 0xd9cc, 0xda26));
    /* Its palette and its four tasks: the choice and the actors. */
    LdaImm(cpu, 0xd9d3, 0x1a);
    JSL_AWAY(0xd9d6, 0x80d2fe);   /* PaletteLoad */
    LdaImm(cpu, 0xd9da, TASK_CONTINUE_CURSOR);
    GUEST_CALL(JslGuest(cpu, 0xd9dd, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdaImm(cpu, 0xd9e1, 0xb5);
    GUEST_CALL(JslGuest(cpu, 0xd9e4, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdaImm(cpu, 0xd9e8, 0xb8);
    GUEST_CALL(JslGuest(cpu, 0xd9eb, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdaImm(cpu, 0xd9ef, 0xb9);
    GUEST_CALL(JslGuest(cpu, 0xd9f2, 0x80e526));   /* KdcHleTaskCreateScreen */
    /* Load the music while the screen fades in, and start it eight frames later. */
    SetAbs(cpu, 0xd9f6, FADE_REQUEST, FADE_IN);
    LdaImm(cpu, 0xd9fc, MUSIC_CONTINUE);
    GUEST_CALL(JslGuest(cpu, 0xd9ff, 0x80b521));   /* KdcHleMusicLoad */
    JSL_AWAY(0xda03, 0x808fc8);   /* ScreenFadeInWait */
    LdaImm(cpu, 0xda07, 8);
    JSL_AWAY(0xda0a, 0x808faa);   /* MenuWaitFrames */
    LdaImm(cpu, 0xda0e, MUSIC_CONTINUE);
    GUEST_CALL(JslGuest(cpu, 0xda11, 0x80b4f1));   /* KdcHleMusicStart */
    do {
        /* The task of the choice ends the screen. */
        JSL_AWAY(0xda15, 0x808f5b);
        LdaAbs(cpu, 0xda19, GAME_OVER_STATE);
        CmpImm(cpu, 0xda1c, CONTINUE_DONE);
    } while (Bne(cpu, 0xda1f));
    JSL_AWAY(0xda21, 0x808fd8);   /* ScreenFadeOut */
    return Rts(cpu, 0xda25);
    }
}

const KdcRoutine kdc_game_over_routines[] = {
    { 0x83d856, 3, 0, GameOver, RESUMES(0xd86a, 0xd872, 0xd878) },
    { 0x83d88d, 2, 0, GameOverGraphicsLoad, RESUMES(0xd8a2, 0xd8b3, 0xd8ba) },
    { 0x83d8cc, 2, 0, GameOverPicture, RESUMES(0xd8cf, 0xd917, 0xd91e, 0xd929, 0xd93a) },
    { 0x83d944, 2, 0, GameOverScoreCard, RESUMES(0xd956, 0xd95d, 0xd967, 0xd98d, 0xd994, 0xd998,
        0xd9aa) },
    { 0x83d9ab, 2, 0, GameOverContinue, RESUMES(0xd9ae, 0xd9da, 0xda07, 0xda0e, 0xda19, 0xda25) },
};
const unsigned kdc_game_over_routine_count =
    sizeof(kdc_game_over_routines) / sizeof(kdc_game_over_routines[0]);

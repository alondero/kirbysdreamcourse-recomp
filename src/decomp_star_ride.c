/* The star that carries a player away from a hole, and its sparks and flames,
 * $84:A7D2-$84:B6D7.
 *
 * After a hole a star rises out of the cup, the player's figure hops onto it and both leave
 * at the top of the screen. CUP_SCENE_KIND selects the variant: 0 after an ordinary hole; 1
 * on the score card, where one star rises for each player; 2 after the last hole, when the
 * star first swells in a flash, shakes and burns; 3 on the award stage, whose own star is in
 * src/decomp_award_ceremony.c. The tasks wait for each other through counters:
 * CUP_SCENE_STEP says how far the star is, STAR_FLASH that its colors must flash,
 * STAR_GONE that everything else has to end. A maker waits until RIDE_STATE of the star
 * is negative.
 *
 * Sparks come from one task that creates particles of type STAR_PARTICLE at the star; each
 * particle picks its place and sideways speed at random from tables of 16. The burst of four
 * small stars and the colors of a UFO at the end belong to the course introduction, which
 * also uses the sparks.
 *
 * docs/star-ride.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Direct page. */
    DP_TASK_ENTRY = 0xde, DP_TASK_ENTRY_BANK = 0xe0,

    /* Words of the star's task. */
    RIDE_STATE = TASK_WORD_B,       /* 0, negative when it is gone */

    /* Words of what goes with the star: figure, flames, sparks and their makers. */
    RIDE_STAR = TASK_WORD_B,        /* the task of the star */
    FROM_STAR_X = TASK_WORD_C, FROM_STAR_Y = TASK_WORD_D,
    SPARK_COUNT = TASK_WORD_A, PARTICLE_TYPE = TASK_WORD_H, PARTICLE_PAUSE = TASK_WORD_D,
    FLAME_GROUND = TASK_WORD_A,     /* 0 on the ground, 1 above it, 2 none in sight */

    /* Memory and tables. */
    BG_SCROLL_Y = 0x88, STAR_PARTICLE = 0x6922, CUP_SCENE_GROUND = 0xeccf,
    SPARKS_BY_SCENE = 0xae88, FLAME_ROUTINES = 0xafe3, BURST_PART_ROUTINES = 0xb37c,
    FIGURE_STEP_X = 0x84ada8, FIGURE_SPEED_X = 0x84adac, FIGURE_SPEED_X_FRACTION = 0x84adb0,
    FIGURE_STEP_Y = 0x84adb4, FIGURE_SPEED_Y = 0x84adb8, FIGURE_SPEED_Y_FRACTION = 0x84adbc,
    FIGURE_POSE_UPLOADS = 0x84addd, FLAME_PICTURES = 0x84b05c, FLAME_PLACES = 0x84b07c,
    FLAME_DRIFTS = 0x84b09c, SPARK_PLACES = 0x84b153, SPARK_DRIFTS = 0x84b173,

    /* Values. */
    SCENE_LAST_HOLE = 2, STEP_LEAVING = 2, SCENE_AWARD = 3, SCENE_KINDS = 4, BURST_PARTS = 5,
    GRAPHICS_LARGE_FIGURE = 0x1a, SOUND_STAR_RISES = 0x1d, CARD_LEFT = 0x20,
    SOUND_STAR_SWELLS = 0x61, SOUND_STAR_SHAKES = 0x65, SOUND_STAR_LEAVES = 0x67,
    SOUND_STAR_LEAVES_LAST = 0x68, BALL_COLORS = 0x80, TASK_RIDE_FIGURE = 0x81,
    TASK_STAR_SPARK = 0x84, TASK_STAR_ON_FLAME = 0x85, TASK_STAR_FLAME = 0x86,
    TASK_FLAME_COLORS = 0x87, BALL_COLORS_PLAYER_2 = 0x90, FLASH_COLOR = 0xb1, STAR_COLOR = 0xb2,
    CARD_RIGHT = 0xe0, FLAME_COLOR = 0xf2, GLITTER_A = 0x9485, UPLOAD_SWOLLEN_STAR = 0xaa8b,
    FIGURE_1 = 0xb2ab, FIGURE_2 = 0xb2b3, FIGURES_ON_CARD = 0xb2bb, STARS = 0xb2c3,
    STARS_SMALL = 0xb2dd, STAR_RISING = 0xb305, STAR_SWOLLEN = 0xb315, FLAMES = 0xb319,
    FIGURE_1_LARGE = 0xb31f, FIGURE_2_LARGE = 0xb323, GLITTER_B = 0xb337, STAR_COLORS_A = 0xce3c,
    STAR_COLORS_B = 0xce42, FLASH_COLORS_FIRST = 0xd272, FLASH_COLORS_LAST = 0xd282,
    FLASH_COLORS_A = 0xd28c, FLASH_COLORS_B = 0xd296, FLASH_COLORS_C = 0xd2a0, FASTER_UP = 0xf000,
    FLAME_COLORS = 0xd2aa, UFO_COLORS = 0xf7c4,
    UFO_COLORS_PLAYER_2 = 0xf7d6, UFO_CYCLE_COLORS = 0xf7e8, UFO_CYCLE_COLORS_PLAYER_2 = 0xf7f8,
};

static RecompReturn GoalRideFigurePose(CpuState *cpu);
static RecompReturn StarSparksSlow(CpuState *cpu);
static RecompReturn StarParticlesRepeat(CpuState *cpu);
static RecompReturn StarParticleCreate(CpuState *cpu);
static RecompReturn StarFlameFall(CpuState *cpu);
static RecompReturn StarSparkFall(CpuState *cpu);

/* $84:A7D2: Task types $88, clone number = player: his star on the score card. It rises at
 * the left or right edge; the loser's is slower and appears half a second later. After 9
 * seconds it ends the scene. */
static RecompReturn CardStar(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xa7d2, RIDE_STATE, 0);
    StzAbs(cpu, 0xa7d8, STAR_GONE);
    StzAbs(cpu, 0xa7db, CUP_SCENE_STEP);
    /* It starts below the screen, at the left for player 1 and at the right for player 2. */
    SetAbsY(cpu, 0xa7de, TASK_SPRITE_BUCKET, 2);
    SetAbsY(cpu, 0xa7e4, TASK_LAYOUTS, STARS);
    SetAbsY(cpu, 0xa7ea, TASK_VELOCITY_X_FRACTION, 0);
    SetAbsY(cpu, 0xa7f0, TASK_VELOCITY_X, 0);
    SetAbsY(cpu, 0xa7f6, TASK_SCREEN_Y, 0xff);
    LdaAbsY(cpu, 0xa7fc, TASK_CLONE_NUMBER);
    if (!Bne(cpu, 0xa7ff)) {
        LdaImm(cpu, 0xa801, CARD_LEFT);
        LdxImm(cpu, 0xa804, 0);
        Bra(cpu, 0xa807);
    } else {
        LdaImm(cpu, 0xa809, CARD_RIGHT);
        LdxImm(cpu, 0xa80c, 1);
    }
    StaAbsY(cpu, 0xa80f, TASK_SCREEN_X);
    Txa(cpu, 0xa812);
    StaAbsY(cpu, 0xa813, TASK_ANIMATION);
    /* The winner of the hole rises 2.5 pixels a frame. */
    LdyDp(cpu, 0xa816, DP_TASK);
    LdaAbsY(cpu, 0xa818, TASK_CLONE_NUMBER);
    CmpAbs(cpu, 0xa81b, HOLE_WINNER);
    if (!Bne(cpu, 0xa81e)) {
        SetAbsY(cpu, 0xa820, TASK_VELOCITY_Y_FRACTION, 0x8000);
        SetAbsY(cpu, 0xa826, TASK_VELOCITY_Y, 0xfffd);
        Bra(cpu, 0xa82c);
    } else {
        /* The other 1.5, and hidden for the first 30 frames. */
        SetAbsY(cpu, 0xa82e, TASK_VELOCITY_Y_FRACTION, 0x8000);
        SetAbsY(cpu, 0xa834, TASK_VELOCITY_Y, 0xfffe);
        SetTaskDraw(cpu, 0xa83a, AT(KdcHleSpriteDrawWorldCull));
        SLEEP(0xa846, 29);
        SetTaskDraw(cpu, 0xa84d, AT(KdcHleSpriteDrawWorld));
    }
    /* The sparks may start. 9 seconds later the scene ends. */
    IncAbs(cpu, 0xa859, CUP_SCENE_STEP);
    SLEEP(0xa85c, 541);
    IncAbs(cpu, 0xa863, STAR_GONE);
    SetAbsY(cpu, 0xa866, RIDE_STATE, 0xffff);
    LdyDp(cpu, 0xa86c, DP_TASK);
    return JmlBody(cpu, 0xa86e, KdcHleTaskFree);
    }
}

/* $84:A872: Task type $89, clone number = player: the player's figure on
 * that star, until the scene is over. */
static RecompReturn CardStarFigure(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* It sits right on the star. */
    Tyx(cpu, 0xa872);
    StzAbsX(cpu, 0xa873, FROM_STAR_X);
    StzAbsX(cpu, 0xa876, FROM_STAR_Y);
    /* The picture for this player. */
    LdaImm(cpu, 0xa879, 2);
    LdxAbsY(cpu, 0xa87c, TASK_CLONE_NUMBER);
    if (!Beq(cpu, 0xa87f)) LdaImm(cpu, 0xa881, 3);
    StaAbsY(cpu, 0xa884, TASK_ANIMATION);
    SetAbsY(cpu, 0xa887, TASK_LAYOUTS, FIGURES_ON_CARD);
    SetAbsY(cpu, 0xa88d, TASK_SPRITE_BUCKET, 1);
    SetTaskUpdate(cpu, 0xa893, AT(StarRideFollow));
    do {
        SLEEP(0xa89f, 0);
        LdaAbs(cpu, 0xa8a6, STAR_GONE);
    } while (Beq(cpu, 0xa8a9));
    LdyDp(cpu, 0xa8ab, DP_TASK);
    return JmlBody(cpu, 0xa8ad, KdcHleTaskFree);
    }
}

/* $84:A8B1: Update callback, Y = task: stay at the star, FROM_STAR_X and FROM_STAR_Y
 * pixels away. */
static RecompReturn StarRideFollow(CpuState *cpu) {
    LdaAbsY(cpu, 0xa8b1, RIDE_STAR);
    Tax(cpu, 0xa8b4);
    LdaAbsX(cpu, 0xa8b5, TASK_SCREEN_X);
    AddAbsY(cpu, 0xa8b8, FROM_STAR_X);
    StaAbsY(cpu, 0xa8bc, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xa8bf, TASK_SCREEN_Y);
    AddAbsY(cpu, 0xa8c2, FROM_STAR_Y);
    StaAbsY(cpu, 0xa8c6, TASK_SCREEN_Y);
    return Rtl(cpu, 0xa8c9);
}

/* $84:A8CA: Task type $80, made at the cup: the star that comes for the player. It rises out
 * of the cup, waits for the figure, and flies off upwards; after the last hole it swells,
 * flashes and shakes before it does. RIDE_STATE becomes negative at the end. The opening at
 * $84:AA9C is a subroutine within the task. */
static RecompReturn GoalStarRide(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xa8ca, RIDE_STATE, 0);
    StzAbs(cpu, 0xa8d0, STAR_GONE);
    /* Out of the cup first. */
    SetTaskReturnBehindJump(cpu, 0xa8d3, GoalStarRide);
    JmpLong(cpu, 0xa8df, BANK_OF(GoalStarRide));
    goto out_of_cup;
    /* How does it leave? */
case 0xa8e3:
    LdaAbs(cpu, 0xa8e3, CUP_SCENE_KIND);
    if (!Beq(cpu, 0xa8e6)) {
        JmpAbs(cpu, 0xa8e8);
    } else {
        /* As usual: it sinks a little under the figure, then shoots up. */
        SLEEP(0xa8eb, 19);
        SetAbsY(cpu, 0xa8f2, TASK_VELOCITY_Y_FRACTION, 0x6400);
        SetAbsY(cpu, 0xa8f8, TASK_VELOCITY_Y, 0);
        SLEEP(0xa8fe, 19);
        SetAbsY(cpu, 0xa905, TASK_VELOCITY_X, 0);
        StaAbsY(cpu, 0xa90b, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xa90e, TASK_VELOCITY_X_FRACTION);
        StaAbsY(cpu, 0xa911, TASK_VELOCITY_Y_FRACTION);
        /* Now the sparks start. */
        GUEST_CALL(PlaySound(cpu, 0xa914, SOUND_STAR_LEAVES));
        LdyDp(cpu, 0xa91b, DP_TASK);
        IncAbs(cpu, 0xa91d, CUP_SCENE_STEP);
        SetAbsY(cpu, 0xa920, TASK_VELOCITY_Y_FRACTION, 0);
        SetAbsY(cpu, 0xa926, TASK_VELOCITY_Y, 0xffff);
        SetAbsY(cpu, 0xa92c, TASK_LOOPS, 0x78);
        for (;;) {
            SLEEP(0xa932, 0);
            /* One sixteenth of a pixel a frame faster, for 2 seconds. */
            LdaImm(cpu, 0xa939, FASTER_UP);
            AddAbsY(cpu, 0xa93c, TASK_VELOCITY_Y_FRACTION);
            StaAbsY(cpu, 0xa940, TASK_VELOCITY_Y_FRACTION);
            LdaImm(cpu, 0xa943, 0xffff);
            AdcAbsY(cpu, 0xa946, TASK_VELOCITY_Y);
            StaAbsY(cpu, 0xa949, TASK_VELOCITY_Y);
            DecTask(cpu, 0xa94c, TASK_LOOPS);
            if (Beq(cpu, 0xa950)) break;
            JmpAbs(cpu, 0xa952);
        }
        /* The scene is over. Tell the maker as well. */
        SetAbs(cpu, 0xa955, STAR_GONE, 1);
        SetAbsY(cpu, 0xa95b, RIDE_STATE, 0xffff);
        LdyDp(cpu, 0xa961, DP_TASK);
        return JmlBody(cpu, 0xa963, KdcHleTaskFree);
    }
    /* After the last hole: a pixel a frame up for half a second. */
    SetAbs(cpu, 0xa967, CUP_SCENE_KIND, SCENE_LAST_HOLE);
    SetAbsY(cpu, 0xa96d, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xa973, TASK_VELOCITY_Y, 0xffff);
    SLEEP(0xa979, 29);
    SetAbsY(cpu, 0xa980, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xa986, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xa989, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xa98c, TASK_VELOCITY_Y_FRACTION);
    /* It swells, with a flash and another picture on top. */
    GUEST_CALL(QueueUpload(cpu, 0xa98f, UPLOAD_SWOLLEN_STAR));
    LdyDp(cpu, 0xa996, DP_TASK);
    GUEST_CALL(PlaySound(cpu, 0xa998, SOUND_STAR_SWELLS));
    LdyImm(cpu, 0xa99f, 0xffff);
    Tyx(cpu, 0xa9a2);
    LdaImm(cpu, 0xa9a3, TASK_STAR_ON_FLAME);
    GUEST_CALL(JslGuest(cpu, 0xa9a6, AT(KdcHleTaskCreateScreen)));
    LdaDp(cpu, 0xa9aa, DP_TASK);
    StaAbsY(cpu, 0xa9ac, RIDE_STAR);
    Tay(cpu, 0xa9af);
    SetAbsY(cpu, 0xa9b0, TASK_SPRITE_BUCKET, 0);
    IncAbs(cpu, 0xa9b6, STAR_FLASH);
    /* The task's own picture goes back and forth once, then stays large. */
    SetAbsY(cpu, 0xa9b9, TASK_LAYOUTS, STAR_SWOLLEN);
    SetAbsY(cpu, 0xa9bf, TASK_ANIMATION, 0);
    SLEEP(0xa9c5, 0);
    IncTask(cpu, 0xa9cc, TASK_ANIMATION);
    SLEEP(0xa9d0, 0);
    DecTask(cpu, 0xa9d7, TASK_ANIMATION);
    SLEEP(0xa9db, 1);
    IncTask(cpu, 0xa9e2, TASK_ANIMATION);
    SLEEP(0xa9e6, 47);
    /* It shakes for 168 frames; the flames start. */
    GUEST_CALL(PlaySound(cpu, 0xa9ed, SOUND_STAR_SHAKES));
    LdyDp(cpu, 0xa9f4, DP_TASK);
    IncAbs(cpu, 0xa9f6, CUP_SCENE_STEP);
    SetAbsY(cpu, 0xa9f9, TASK_LOOPS, 0x2a);
    for (;;) {
        SetAbsY(cpu, 0xa9ff, TASK_VELOCITY_Y_FRACTION, 0x4000);
        SetAbsY(cpu, 0xaa05, TASK_VELOCITY_Y, 0);
        SLEEP(0xaa0b, 1);
        SetAbsY(cpu, 0xaa12, TASK_VELOCITY_Y_FRACTION, 0x8000);
        SetAbsY(cpu, 0xaa18, TASK_VELOCITY_Y, 0xffff);
        SLEEP(0xaa1e, 1);
        DecTask(cpu, 0xaa25, TASK_LOOPS);
        if (Beq(cpu, 0xaa29)) break;
        JmpAbs(cpu, 0xaa2b);
    }
    /* It leaves; the flames come faster. Nothing reads STAR_LEFT. */
    IncAbs(cpu, 0xaa2e, STAR_LEFT);
    GUEST_CALL(PlaySound(cpu, 0xaa31, SOUND_STAR_LEAVES_LAST));
    LdyDp(cpu, 0xaa38, DP_TASK);
    IncAbs(cpu, 0xaa3a, CUP_SCENE_STEP);
    SetAbsY(cpu, 0xaa3d, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xaa43, TASK_VELOCITY_Y, 0xffff);
    SetAbsY(cpu, 0xaa49, TASK_LOOPS, 0x78);
    for (;;) {
        SLEEP(0xaa4f, 0);
        /* Faster and faster, as above. */
        LdaImm(cpu, 0xaa56, FASTER_UP);
        AddAbsY(cpu, 0xaa59, TASK_VELOCITY_Y_FRACTION);
        StaAbsY(cpu, 0xaa5d, TASK_VELOCITY_Y_FRACTION);
        LdaImm(cpu, 0xaa60, 0xffff);
        AdcAbsY(cpu, 0xaa63, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xaa66, TASK_VELOCITY_Y);
        DecTask(cpu, 0xaa69, TASK_LOOPS);
        if (Beq(cpu, 0xaa6d)) break;
        JmpAbs(cpu, 0xaa6f);
    }
    SetAbs(cpu, 0xaa72, STAR_GONE, 1);
    SetAbsY(cpu, 0xaa78, RIDE_STATE, 0xffff);
    SLEEP(0xaa7e, 0);
    LdyDp(cpu, 0xaa85, DP_TASK);
    return JmlBody(cpu, 0xaa87, KdcHleTaskFree);
out_of_cup:
    /* The way out of the cup: half a second in the cup, behind everything. */
    SetAbsY(cpu, 0xaa9c, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xaaa2, TASK_LAYOUTS, STAR_RISING);
    SLEEP(0xaaa8, 31);
    SetAbsY(cpu, 0xaaaf, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xaab5, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xaab8, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xaabb, TASK_VELOCITY_Y_FRACTION);
    GUEST_CALL(PlaySound(cpu, 0xaabe, SOUND_STAR_RISES));
    LdyDp(cpu, 0xaac5, DP_TASK);
    /* Up 4 pixels a frame for 6 frames. */
    SetAbsY(cpu, 0xaac7, TASK_ANIMATION, 0);
    SLEEP(0xaacd, 1);
    SetAbsY(cpu, 0xaad4, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xaada, TASK_VELOCITY_Y, 0xfffc);
    SetAbsY(cpu, 0xaae0, TASK_ANIMATION, 1);
    SLEEP(0xaae6, 5);
    SetAbsY(cpu, 0xaaed, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xaaf3, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xaaf6, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xaaf9, TASK_VELOCITY_Y_FRACTION);
    /* Now in front of the cup, turning. */
    SetAbsY(cpu, 0xaafc, TASK_SPRITE_BUCKET, 1);
    SetAbsY(cpu, 0xab02, TASK_ANIMATION, 2);
    SLEEP(0xab08, 1);
    SetAbsY(cpu, 0xab0f, TASK_ANIMATION, 3);
    SLEEP(0xab15, 1);
    SetAbsY(cpu, 0xab1c, TASK_ANIMATION, 4);
    SLEEP(0xab22, 11);
    SetAbsY(cpu, 0xab29, TASK_ANIMATION, 5);
    SLEEP(0xab2f, 1);
    SetAbsY(cpu, 0xab36, TASK_ANIMATION, 6);
    SLEEP(0xab3c, 1);
    /* The player's figure starts, 5 pixels to the right. */
    LdaAbsY(cpu, 0xab43, TASK_SCREEN_X);
    AddImm(cpu, 0xab46, 5);
    Tax(cpu, 0xab4a);
    LdaAbsY(cpu, 0xab4b, TASK_SCREEN_Y);
    Tay(cpu, 0xab4e);
    LdaImm(cpu, 0xab4f, TASK_RIDE_FIGURE);
    GUEST_CALL(JslGuest(cpu, 0xab52, AT(KdcHleTaskCreateScreen)));
    LdaDp(cpu, 0xab56, DP_TASK);
    StaAbsY(cpu, 0xab58, RIDE_STAR);
    Tay(cpu, 0xab5b);
    /* The star takes the color of the winner, flickering between three pictures. */
    SetAbsY(cpu, 0xab5c, TASK_LAYOUTS, STARS_SMALL);
    LdaAbs(cpu, 0xab62, HOLE_WINNER);
    if (!Bne(cpu, 0xab65)) {
        SetAbsY(cpu, 0xab67, TASK_ANIMATION, 0);
        SLEEP(0xab6d, 1);
        SetAbsY(cpu, 0xab74, TASK_LAYOUTS, STAR_RISING);
        SetAbsY(cpu, 0xab7a, TASK_ANIMATION, 7);
        SLEEP(0xab80, 1);
        SetAbsY(cpu, 0xab87, TASK_LAYOUTS, STARS);
        SetAbsY(cpu, 0xab8d, TASK_ANIMATION, 0);
        SLEEP(0xab93, 1);
        SetAbsY(cpu, 0xab9a, TASK_LAYOUTS, STAR_RISING);
        SetAbsY(cpu, 0xaba0, TASK_ANIMATION, 7);
        SLEEP(0xaba6, 1);
        SetAbsY(cpu, 0xabad, TASK_LAYOUTS, STARS);
        SetAbsY(cpu, 0xabb3, TASK_ANIMATION, 0);
        SLEEP(0xabb9, 9);
        /* Back to the ride, by the address in the task. */
        LdaAbsY(cpu, 0xabc0, TASK_RETURN_PC);
        StaDp(cpu, 0xabc3, DP_TASK_ENTRY);
        LdaAbsY(cpu, 0xabc5, TASK_RETURN_BANK);
        StaDp(cpu, 0xabc8, DP_TASK_ENTRY_BANK);
        return JmlAway(cpu, 0xabca, TASK_ENTRY);
    }
    /* The same for player 2, with his pictures. */
    SetAbsY(cpu, 0xabcd, TASK_ANIMATION, 1);
    SLEEP(0xabd3, 1);
    SetAbsY(cpu, 0xabda, TASK_LAYOUTS, STAR_RISING);
    SetAbsY(cpu, 0xabe0, TASK_ANIMATION, 7);
    SLEEP(0xabe6, 1);
    SetAbsY(cpu, 0xabed, TASK_LAYOUTS, STARS);
    SetAbsY(cpu, 0xabf3, TASK_ANIMATION, 1);
    SLEEP(0xabf9, 1);
    SetAbsY(cpu, 0xac00, TASK_LAYOUTS, STAR_RISING);
    SetAbsY(cpu, 0xac06, TASK_ANIMATION, 7);
    SLEEP(0xac0c, 1);
    SetAbsY(cpu, 0xac13, TASK_LAYOUTS, STARS);
    SetAbsY(cpu, 0xac19, TASK_ANIMATION, 1);
    SLEEP(0xac1f, 9);
    /* Back to the ride. */
    LdaAbsY(cpu, 0xac26, TASK_RETURN_PC);
    StaDp(cpu, 0xac29, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0xac2b, TASK_RETURN_BANK);
    StaDp(cpu, 0xac2e, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0xac30, TASK_ENTRY);
    }
}

/* $84:AC33: Task type $81: the player's figure. It hops from the cup onto
 * the star and stays on it. After the last hole it changes to a larger picture beside the
 * star and waves until the scene is over. */
static RecompReturn GoalRideFigure(CpuState *cpu) {
    enum { THIRD_DOWN = 0x5500, THIRD_TO_THE_LEFT = 0xab00 };
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xac33, TASK_SPRITE_BUCKET, 1);
    SetAbsY(cpu, 0xac39, TASK_ANIMATION, 3);
    /* The figure of the hole's winner. */
    LdaImm(cpu, 0xac3f, FIGURE_1);
    LdxAbs(cpu, 0xac42, HOLE_WINNER);
    if (!Beq(cpu, 0xac45)) LdaImm(cpu, 0xac47, FIGURE_2);
    StaAbsY(cpu, 0xac4a, TASK_LAYOUTS);
    Tyx(cpu, 0xac4d);
    StzAbsX(cpu, 0xac4e, FROM_STAR_X);
    StzAbsX(cpu, 0xac51, FROM_STAR_Y);
    /* Leave the ground: up and slightly to the left. */
    LdxImm(cpu, 0xac54, 1);
    GUEST_CALL(JsrBody(cpu, 0xac57, GoalRideFigurePose));
    SetAbsY(cpu, 0xac5a, TASK_VELOCITY_X_FRACTION, 0xc000);
    SetAbsY(cpu, 0xac60, TASK_VELOCITY_X, 0xffff);
    SetAbsY(cpu, 0xac66, TASK_VELOCITY_Y_FRACTION, 0x8000);
    SetAbsY(cpu, 0xac6c, TASK_VELOCITY_Y, 0xfffe);
    SLEEP(0xac72, 3);
    /* At the top. */
    LdxImm(cpu, 0xac79, 2);
    GUEST_CALL(JsrBody(cpu, 0xac7c, GoalRideFigurePose));
    SetAbsY(cpu, 0xac7f, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xac85, TASK_VELOCITY_Y, 0);
    SLEEP(0xac8b, 5);
    /* Down onto the star. */
    LdxImm(cpu, 0xac92, 2);
    GUEST_CALL(JsrBody(cpu, 0xac95, GoalRideFigurePose));
    SetAbsY(cpu, 0xac98, TASK_VELOCITY_X_FRACTION, THIRD_TO_THE_LEFT);
    SetAbsY(cpu, 0xac9e, TASK_VELOCITY_X, 0xffff);
    SetAbsY(cpu, 0xaca4, TASK_VELOCITY_Y_FRACTION, THIRD_DOWN);
    SetAbsY(cpu, 0xacaa, TASK_VELOCITY_Y, 1);
    SLEEP(0xacb0, 5);
    /* Sit on it, and go where it goes. */
    LdxImm(cpu, 0xacb7, 0);
    GUEST_CALL(JsrBody(cpu, 0xacba, GoalRideFigurePose));
    SetAbsY(cpu, 0xacbd, TASK_ANIMATION, 1);
    SetAbsY(cpu, 0xacc3, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xacc9, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xaccc, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xaccf, TASK_VELOCITY_Y_FRACTION);
    SetTaskUpdate(cpu, 0xacd2, AT(StarRideFollow));
    LdaAbs(cpu, 0xacde, CUP_SCENE_KIND);
    if (!Beq(cpu, 0xace1)) {
        Bra(cpu, 0xace3);
    } else {
        do {
            /* After an ordinary hole that is all, until the scene is over. */
            SLEEP(0xace5, 0);
            LdaAbs(cpu, 0xacec, STAR_GONE);
        } while (Beq(cpu, 0xacef));
        SetAbsY(cpu, 0xacf1, TASK_CALLBACK_PC, 0);
        LdyDp(cpu, 0xacf7, DP_TASK);
        return JmlBody(cpu, 0xacf9, KdcHleTaskFree);
    }
    /* After the last hole: another picture, larger, with its own tiles. */
    SLEEP(0xacfd, 31);
    SetAbsY(cpu, 0xad04, TASK_CALLBACK_PC, 0);
    LdaImm(cpu, 0xad0a, FIGURE_1_LARGE);
    LdxAbs(cpu, 0xad0d, HOLE_WINNER);
    if (!Beq(cpu, 0xad10)) LdaImm(cpu, 0xad12, FIGURE_2_LARGE);
    StaAbsY(cpu, 0xad15, TASK_LAYOUTS);
    LdaImm(cpu, 0xad18, GRAPHICS_LARGE_FIGURE);
    JSL_AWAY(0xad1b, AT(GraphicsLoad));
    LdyDp(cpu, 0xad1f, DP_TASK);
    /* It moves off the star's middle for 18 frames, to one side for each player. */
    LdaAbs(cpu, 0xad21, HOLE_WINNER);
    AslA(cpu, 0xad24);
    Tax(cpu, 0xad25);
    LdaAbsY(cpu, 0xad26, TASK_SCREEN_X);
    AddLongX(cpu, 0xad29, FIGURE_STEP_X);
    StaAbsY(cpu, 0xad2e, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xad31, TASK_SCREEN_Y);
    AddLongX(cpu, 0xad34, FIGURE_STEP_Y);
    StaAbsY(cpu, 0xad39, TASK_SCREEN_Y);
    LdaLongX(cpu, 0xad3c, FIGURE_SPEED_X);
    StaAbsY(cpu, 0xad40, TASK_VELOCITY_X);
    LdaLongX(cpu, 0xad43, FIGURE_SPEED_X_FRACTION);
    StaAbsY(cpu, 0xad47, TASK_VELOCITY_X_FRACTION);
    LdaLongX(cpu, 0xad4a, FIGURE_SPEED_Y);
    StaAbsY(cpu, 0xad4e, TASK_VELOCITY_Y);
    LdaLongX(cpu, 0xad51, FIGURE_SPEED_Y_FRACTION);
    StaAbsY(cpu, 0xad55, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xad58, TASK_ANIMATION, 0);
    SLEEP(0xad5e, 17);
    SetAbsY(cpu, 0xad65, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xad6b, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xad6e, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xad71, TASK_VELOCITY_Y_FRACTION);
    /* From here it follows the star again. */
    SetTaskUpdate(cpu, 0xad74, AT(StarRideFollow));
    SLEEP(0xad80, 7);
    do {
        /* Two pictures in turn. */
        IncTask(cpu, 0xad87, TASK_ANIMATION);
        SLEEP(0xad8b, 7);
        DecTask(cpu, 0xad92, TASK_ANIMATION);
        SLEEP(0xad96, 7);
        LdaAbs(cpu, 0xad9d, STAR_GONE);
    } while (Beq(cpu, 0xada0));
    LdyDp(cpu, 0xada2, DP_TASK);
    return JmlBody(cpu, 0xada4, KdcHleTaskFree);
    }
}

/* $84:ADC0: X = pose, 0-3. Queue the tiles of that pose for the winner of the hole. */
static RecompReturn GoalRideFigurePose(CpuState *cpu) {
    /* Two poses' addresses for each player: 8 bytes for each player, 2 for each pose. */
    LdaAbs(cpu, 0xadc0, HOLE_WINNER);
    OraImm(cpu, 0xadc3, 0x800);
    StaLong(cpu, 0xadc6, WRMPYA);
    Txa(cpu, 0xadca);
    AslA(cpu, 0xadcb);
    AddLong(cpu, 0xadcc, RDMPYL);
    Tax(cpu, 0xadd1);
    LdaLongX(cpu, 0xadd2, FIGURE_POSE_UPLOADS);
    GUEST_CALL(JslGuest(cpu, 0xadd6, AT(KdcHleUploadListQueue)));
    LdyDp(cpu, 0xadda, DP_TASK);
    return Rts(cpu, 0xaddc);
}

/* $84:AE35: Task type $85: a picture that stays on the star of the last
 * hole. Never ends by itself. */
static RecompReturn GoalStarFlame(CpuState *cpu) {
    SetAbsY(cpu, 0xae35, TASK_SPRITE_BUCKET, 1);
    SetAbsY(cpu, 0xae3b, TASK_LAYOUTS, FLAMES);
    SetAbsY(cpu, 0xae41, TASK_ANIMATION, 2);
    Tyx(cpu, 0xae47);
    StzAbsX(cpu, 0xae48, FROM_STAR_X);
    StzAbsX(cpu, 0xae4b, FROM_STAR_Y);
    SetTaskUpdate(cpu, 0xae4e, AT(StarRideFollow));
    LdyDp(cpu, 0xae5a, DP_TASK);
    SetAbsY(cpu, 0xae5c, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xae62, GoalStarFlame);
    return Rtl(cpu, 0xae6e);
}

/* $84:AE6F: Task type $83: wait until the star starts, then make sparks
 * by the kind of scene. A kind above 3 stops the machine. */
static RecompReturn StarSparks(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        /* Wait for the star. */
        SLEEP(0xae6f, 0);
        LdaAbs(cpu, 0xae76, CUP_SCENE_STEP);
    } while (Beq(cpu, 0xae79));
    LdaAbs(cpu, 0xae7b, CUP_SCENE_KIND);
    CmpImm(cpu, 0xae7e, SCENE_KINDS);
    while (Bcs(cpu, 0xae81)) {}
    AslA(cpu, 0xae83);
    Tax(cpu, 0xae84);
    return JmpTableAway(cpu, 0xae85, SPARKS_BY_SCENE);
    }
}

/* $84:AE90: After an ordinary hole: eight quick sparks, a pause, then the slow ones of
 * StarSparksSlow. Counts SCORE_CARD_SHOWN up, which makes the later sparks fall more slowly. */
static RecompReturn StarSparksStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        /* The task's number is already in A at the first
         * one, which does no harm. */
        StaAbsY(cpu, 0xae90, SPARK_COUNT);
        SetAbs(cpu, 0xae93, STAR_PARTICLE, TASK_STAR_SPARK);
        GUEST_CALL(JsrBody(cpu, 0xae99, StarParticleCreate));
        SLEEP(0xae9c, 2);
        LdaAbsY(cpu, 0xaea3, SPARK_COUNT);
        AddImm(cpu, 0xaea6, 1);
        CmpImm(cpu, 0xaeaa, 8);
    } while (Bcc(cpu, 0xaead));
    SLEEP(0xaeaf, 7);
    IncAbs(cpu, 0xaeb6, SCORE_CARD_SHOWN);
    return StarSparksSlow(cpu);
    }
}

/* $84:AEB9: A spark every 9 frames, until the scene is over. The score card starts here. */
static RecompReturn StarSparksSlow(CpuState *cpu) {
    SetAbsY(cpu, 0xaeb9, PARTICLE_TYPE, TASK_STAR_SPARK);
    SetAbsY(cpu, 0xaebf, PARTICLE_PAUSE, 8);
    return StarParticlesRepeat(cpu);
}

/* $84:AEC5: Task type $C0, also the rest of StarSparksSlow: a particle of PARTICLE_TYPE at the
 * star, every PARTICLE_PAUSE frames and one more, until the scene is over. */
static RecompReturn StarParticlesRepeat(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        LdaAbsY(cpu, 0xaec5, PARTICLE_TYPE);
        StaAbs(cpu, 0xaec8, STAR_PARTICLE);
        GUEST_CALL(JsrBody(cpu, 0xaecb, StarParticleCreate));
        LdaAbsY(cpu, 0xaece, PARTICLE_PAUSE);
        JSL_AWAY(0xaed1, AT(TaskSleep));
        LdaAbs(cpu, 0xaed5, STAR_GONE);
    } while (Beq(cpu, 0xaed8));
    LdyDp(cpu, 0xaeda, DP_TASK);
    return JmlBody(cpu, 0xaedc, KdcHleTaskFree);
    }
}

/* $84:AEE0: Task type $8F, also what StarSparks does after the last hole and on the award
 * stage: flames below the star every 8 frames, and every 3 frames once it leaves. Starts the
 * task for their colors. */
static RecompReturn StarFlames(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Flames, slowly while the star shakes. */
    GUEST_CALL(CreateTask(cpu, 0xaee0, TASK_FLAME_COLORS));
    LdyDp(cpu, 0xaee7, DP_TASK);
    do {
        SetAbs(cpu, 0xaee9, STAR_PARTICLE, TASK_STAR_FLAME);
        GUEST_CALL(JsrBody(cpu, 0xaeef, StarParticleCreate));
        SLEEP(0xaef2, 7);
        LdaAbs(cpu, 0xaef9, STAR_GONE);
        if (Bne(cpu, 0xaefc)) {
            LdyDp(cpu, 0xaf1b, DP_TASK);
            return JmlBody(cpu, 0xaf1d, KdcHleTaskFree);
        }
        /* Has it left? */
        LdaAbs(cpu, 0xaefe, CUP_SCENE_STEP);
        CmpImm(cpu, 0xaf01, STEP_LEAVING);
    } while (Bne(cpu, 0xaf04));
    do {
        /* Yes: every 3 frames. */
        SetAbs(cpu, 0xaf06, STAR_PARTICLE, TASK_STAR_FLAME);
        GUEST_CALL(JsrBody(cpu, 0xaf0c, StarParticleCreate));
        SLEEP(0xaf0f, 2);
        LdaAbs(cpu, 0xaf16, STAR_GONE);
    } while (Beq(cpu, 0xaf19));
    LdyDp(cpu, 0xaf1b, DP_TASK);
    return JmlBody(cpu, 0xaf1d, KdcHleTaskFree);
    }
}

/* $84:AF21: Create a task of type STAR_PARTICLE at the place of RIDE_STAR and hand
 * it that word. */
static RecompReturn StarParticleCreate(CpuState *cpu) {
    LdaAbsY(cpu, 0xaf21, RIDE_STAR);
    Pha(cpu, 0xaf24);
    Tax(cpu, 0xaf25);
    LdaAbsX(cpu, 0xaf26, TASK_SCREEN_Y);
    Tay(cpu, 0xaf29);
    LdaAbsX(cpu, 0xaf2a, TASK_SCREEN_X);
    Tax(cpu, 0xaf2d);
    LdaAbs(cpu, 0xaf2e, STAR_PARTICLE);
    GUEST_CALL(JslGuest(cpu, 0xaf31, AT(KdcHleTaskCreateScreen)));
    Pla(cpu, 0xaf35);
    StaAbsY(cpu, 0xaf36, RIDE_STAR);
    LdyDp(cpu, 0xaf39, DP_TASK);
    return Rts(cpu, 0xaf3b);
}

/* $84:AF3C: Task type $86: one flame, 32 pixels below the star, at a random
 * place across and moving sideways from there. */
static RecompReturn StarFlame(CpuState *cpu) {
    SetAbsY(cpu, 0xaf3c, TASK_SPRITE_BUCKET, 3);
    SetAbsY(cpu, 0xaf42, TASK_LAYOUTS, FLAMES);
    LdaAbsY(cpu, 0xaf48, RIDE_STAR);
    Tax(cpu, 0xaf4b);
    LdaAbsX(cpu, 0xaf4c, TASK_SCREEN_Y);
    AddImm(cpu, 0xaf4f, 0x20);
    StaAbsY(cpu, 0xaf53, TASK_SCREEN_Y);
    /* One of 16 places, each with a picture and a sideways speed. */
    GUEST_CALL(JslGuest(cpu, 0xaf56, AT(KdcHleRandom)));
    AndImm(cpu, 0xaf5a, 0xf);
    LdaWordTable(cpu, 0xaf5d, FLAME_PLACES);
    AddAbsY(cpu, 0xaf63, TASK_SCREEN_X);
    StaAbsY(cpu, 0xaf67, TASK_SCREEN_X);
    LdaLongX(cpu, 0xaf6a, FLAME_PICTURES);
    StaAbsY(cpu, 0xaf6e, TASK_ANIMATION);
    /* The speed is a number with 8 binary places; split it into pixels and fraction. */
    LdaLongX(cpu, 0xaf71, FLAME_DRIFTS);
    Tax(cpu, 0xaf75);
    AndImm(cpu, 0xaf76, 0xff);
    Xba(cpu, 0xaf79);
    StaAbsY(cpu, 0xaf7a, TASK_VELOCITY_X_FRACTION);
    Txa(cpu, 0xaf7d);
    AndImm(cpu, 0xaf7e, 0xff00);
    if (!Bpl(cpu, 0xaf81)) OraImm(cpu, 0xaf83, 0xff);
    Xba(cpu, 0xaf86);
    StaAbsY(cpu, 0xaf87, TASK_VELOCITY_X);
    /* It starts upwards, relative to the star, a little less once the star has left. */
    SetAbsY(cpu, 0xaf8a, TASK_VELOCITY_Y_FRACTION, 0x8000);
    SetAbsY(cpu, 0xaf90, TASK_VELOCITY_Y, 0xffff);
    LdaAbs(cpu, 0xaf96, CUP_SCENE_STEP);
    CmpImm(cpu, 0xaf99, STEP_LEAVING);
    if (!Bne(cpu, 0xaf9c)) {
        SetAbsY(cpu, 0xaf9e, TASK_VELOCITY_Y_FRACTION, 0xc000);
        SetAbsY(cpu, 0xafa4, TASK_VELOCITY_Y, 0xffff);
    }
    SetAbsY(cpu, 0xafaa, FLAME_GROUND, 0);
    SetTaskUpdate(cpu, 0xafb0, AT(StarFlameGroundTest));
    return StarFlameFall(cpu);
}

/* $84:AFBC: The loop of StarFlame: fall faster every frame and go on by FLAME_GROUND. */
static RecompReturn StarFlameFall(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* One eighth of a pixel a frame faster. */
    LdaImm(cpu, 0xafbc, 0x2000);
    AddAbsY(cpu, 0xafbf, TASK_VELOCITY_Y_FRACTION);
    StaAbsY(cpu, 0xafc3, TASK_VELOCITY_Y_FRACTION);
    LdaImm(cpu, 0xafc6, 0);
    AdcAbsY(cpu, 0xafc9, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xafcc, TASK_VELOCITY_Y);
    SLEEP(0xafcf, 0);
    /* What has the callback found? */
    LdaAbsY(cpu, 0xafd6, FLAME_GROUND);
    CmpImm(cpu, 0xafd9, 3);
    while (Bcs(cpu, 0xafdc)) {}
    AslA(cpu, 0xafde);
    Tax(cpu, 0xafdf);
    return JmpTableAway(cpu, 0xafe0, FLAME_ROUTINES);
    }
}

/* $84:AFE9: The flame has reached the ground: bounce up once for 24 frames and end. */
static RecompReturn StarFlameBounce(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xafe9, TASK_CALLBACK_PC, 0);
    /* Up again with 2 pixels a frame. */
    SetAbsY(cpu, 0xafef, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xaff5, TASK_VELOCITY_Y, 0xfffe);
    SetAbsY(cpu, 0xaffb, TASK_LOOPS, 0x18);
    for (;;) {
        SLEEP(0xb001, 0);
        LdaImm(cpu, 0xb008, 0x2000);
        AddAbsY(cpu, 0xb00b, TASK_VELOCITY_Y_FRACTION);
        StaAbsY(cpu, 0xb00f, TASK_VELOCITY_Y_FRACTION);
        LdaImm(cpu, 0xb012, 0);
        AdcAbsY(cpu, 0xb015, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xb018, TASK_VELOCITY_Y);
        DecTask(cpu, 0xb01b, TASK_LOOPS);
        if (Beq(cpu, 0xb01f)) break;
        JmpAbs(cpu, 0xb021);
    }
    LdyDp(cpu, 0xb024, DP_TASK);
    return JmlBody(cpu, 0xb026, KdcHleTaskFree);
    }
}

/* $84:B02A: No ground on the screen: fall out at the bottom and end. */
static RecompReturn StarFlameDrop(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xb02a, TASK_CALLBACK_PC, 0);
    /* It keeps one speed until it is out of sight. */
    SetAbsY(cpu, 0xb030, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xb036, TASK_VELOCITY_Y, 3);
    LdaImm(cpu, 0xb03c, 0x6000);
    AddAbsY(cpu, 0xb03f, TASK_VELOCITY_Y_FRACTION);
    StaAbsY(cpu, 0xb043, TASK_VELOCITY_Y_FRACTION);
    LdaImm(cpu, 0xb046, 0);
    AdcAbsY(cpu, 0xb049, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xb04c, TASK_VELOCITY_Y);
    SLEEP(0xb04f, 47);
    LdyDp(cpu, 0xb056, DP_TASK);
    return JmlBody(cpu, 0xb058, KdcHleTaskFree);
    }
}

/* $84:B0BC: Update callback of StarFlame: compare its height with the ground at the cup and
 * set FLAME_GROUND. On the award stage there is no ground. */
static RecompReturn StarFlameGroundTest(CpuState *cpu) {
    LdxImm(cpu, 0xb0bc, 2);
    LdaAbs(cpu, 0xb0bf, CUP_SCENE_KIND);
    CmpImm(cpu, 0xb0c2, SCENE_AWARD);
    if (!Beq(cpu, 0xb0c5)) {
        /* The ground on the screen; more than a screen away means none. */
        LdaAbs(cpu, 0xb0c7, CUP_SCENE_GROUND);
        SubAbs(cpu, 0xb0ca, BG_SCROLL_Y);
        CmpImm(cpu, 0xb0ce, 0x100);
        if (!Bcc(cpu, 0xb0d1)) {
            Bra(cpu, 0xb0d3);
        } else {
            Dex(cpu, 0xb0d5);
            CmpAbsY(cpu, 0xb0d6, TASK_SCREEN_Y);
            if (!Bpl(cpu, 0xb0d9)) Dex(cpu, 0xb0db);
        }
    }
    Txa(cpu, 0xb0dc);
    StaAbsY(cpu, 0xb0dd, FLAME_GROUND);
    return Rtl(cpu, 0xb0e0);
}

/* $84:B0E1: Task type $84: one small star in the color of the hole's winner that falls
 * behind the big one. */
static RecompReturn StarSpark(CpuState *cpu) {
    SetAbsY(cpu, 0xb0e1, TASK_SPRITE_BUCKET, 3);
    SetAbsY(cpu, 0xb0e7, TASK_LAYOUTS, STARS_SMALL);
    SetAbsY(cpu, 0xb0ed, TASK_ANIMATION, 0);
    /* The color of the winner. */
    LdaAbs(cpu, 0xb0f3, HOLE_WINNER);
    if (Beq(cpu, 0xb0f6)) return StarSparkFall(cpu);
    IncTask(cpu, 0xb0f8, TASK_ANIMATION);
    return StarSparkFall(cpu);
}

/* $84:B0FC: The rest of StarSpark, Y = task: fall 3 pixels a frame, or 5 before
 * SCORE_CARD_SHOWN is set, from a random place across and drifting sideways, for 80 frames. */
static RecompReturn StarSparkFall(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xb0fc, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xb102, TASK_VELOCITY_Y, 3);
    LdaAbs(cpu, 0xb108, SCORE_CARD_SHOWN);
    if (!Bne(cpu, 0xb10b)) {
        SetAbsY(cpu, 0xb10d, TASK_VELOCITY_Y_FRACTION, 0);
        SetAbsY(cpu, 0xb113, TASK_VELOCITY_Y, 5);
    }
    /* A random place and drift, as for the flames. */
    GUEST_CALL(JslGuest(cpu, 0xb119, AT(KdcHleRandom)));
    AndImm(cpu, 0xb11d, 0xf);
    LdaWordTable(cpu, 0xb120, SPARK_PLACES);
    AddAbsY(cpu, 0xb126, TASK_SCREEN_X);
    StaAbsY(cpu, 0xb12a, TASK_SCREEN_X);
    LdaLongX(cpu, 0xb12d, SPARK_DRIFTS);
    Tax(cpu, 0xb131);
    AndImm(cpu, 0xb132, 0xff);
    Xba(cpu, 0xb135);
    StaAbsY(cpu, 0xb136, TASK_VELOCITY_X_FRACTION);
    Txa(cpu, 0xb139);
    AndImm(cpu, 0xb13a, 0xff00);
    if (!Bpl(cpu, 0xb13d)) OraImm(cpu, 0xb13f, 0xff);
    Xba(cpu, 0xb142);
    StaAbsY(cpu, 0xb143, TASK_VELOCITY_X);
    SLEEP(0xb146, 79);
    LdyDp(cpu, 0xb14d, DP_TASK);
    return JmlBody(cpu, 0xb14f, KdcHleTaskFree);
    }
}

/* $84:B193: Task type $82: switch three colors of the star from $B2 every 2 frames. At
 * STAR_FLASH play the flash through the five colors from $B1 and end. */
static RecompReturn StarColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        LdaAbs(cpu, 0xb193, STAR_FLASH);
        if (Bne(cpu, 0xb196)) break;
        GUEST_CALL(CopyPalette(cpu, 0xb198, 6, STAR_COLORS_A, STAR_COLOR));
        LdyDp(cpu, 0xb1a5, DP_TASK);
        SLEEP(0xb1a7, 1);
        GUEST_CALL(CopyPalette(cpu, 0xb1ae, 6, STAR_COLORS_B, STAR_COLOR));
        LdyDp(cpu, 0xb1bb, DP_TASK);
        SLEEP(0xb1bd, 1);
        Bra(cpu, 0xb1c4);
    }
    /* The flash: eight colors, then five at a time to the brightest step and back. */
    GUEST_CALL(CopyPalette(cpu, 0xb1c6, 0x10, FLASH_COLORS_FIRST, FLASH_COLOR));
    LdyDp(cpu, 0xb1d3, DP_TASK);
    SLEEP(0xb1d5, 3);
    GUEST_CALL(CopyPalette(cpu, 0xb1dc, 0xa, FLASH_COLORS_A, FLASH_COLOR));
    LdyDp(cpu, 0xb1e9, DP_TASK);
    SLEEP(0xb1eb, 1);
    GUEST_CALL(CopyPalette(cpu, 0xb1f2, 0xa, FLASH_COLORS_B, FLASH_COLOR));
    LdyDp(cpu, 0xb1ff, DP_TASK);
    SLEEP(0xb201, 2);
    GUEST_CALL(CopyPalette(cpu, 0xb208, 0xa, FLASH_COLORS_C, FLASH_COLOR));
    LdyDp(cpu, 0xb215, DP_TASK);
    SLEEP(0xb217, 4);
    GUEST_CALL(CopyPalette(cpu, 0xb21e, 0xa, FLASH_COLORS_B, FLASH_COLOR));
    LdyDp(cpu, 0xb22b, DP_TASK);
    SLEEP(0xb22d, 2);
    GUEST_CALL(CopyPalette(cpu, 0xb234, 0xa, FLASH_COLORS_A, FLASH_COLOR));
    LdyDp(cpu, 0xb241, DP_TASK);
    SLEEP(0xb243, 1);
    GUEST_CALL(CopyPalette(cpu, 0xb24a, 0xa, FLASH_COLORS_LAST, FLASH_COLOR));
    LdyDp(cpu, 0xb257, DP_TASK);
    LdyDp(cpu, 0xb259, DP_TASK);
    return JmlBody(cpu, 0xb25b, KdcHleTaskFree);
    }
}

/* $84:B25F: Task type $87: cycle the two colors of the flames from $F2 through six steps, 8
 * frames each. Never ends by itself. */
static RecompReturn StarFlameColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        GUEST_CALL(CopyPalette(cpu, 0xb25f, 4, FLAME_COLORS, FLAME_COLOR));
        LdyDp(cpu, 0xb26c, DP_TASK);
        SLEEP(0xb26e, 7);
        GUEST_CALL(CopyPalette(cpu, 0xb275, 4, FLAME_COLORS + 4, FLAME_COLOR));
        LdyDp(cpu, 0xb282, DP_TASK);
        SLEEP(0xb284, 7);
        GUEST_CALL(CopyPalette(cpu, 0xb28b, 4, FLAME_COLORS + 8, FLAME_COLOR));
        LdyDp(cpu, 0xb298, DP_TASK);
        SLEEP(0xb29a, 7);
        GUEST_CALL(CopyPalette(cpu, 0xb2a1, 4, FLAME_COLORS + 12, FLAME_COLOR));
        LdyDp(cpu, 0xb2ae, DP_TASK);
        SLEEP(0xb2b0, 7);
        GUEST_CALL(CopyPalette(cpu, 0xb2b7, 4, FLAME_COLORS + 16, FLAME_COLOR));
        LdyDp(cpu, 0xb2c4, DP_TASK);
        SLEEP(0xb2c6, 7);
        GUEST_CALL(CopyPalette(cpu, 0xb2cd, 4, FLAME_COLORS + 20, FLAME_COLOR));
        LdyDp(cpu, 0xb2da, DP_TASK);
        SLEEP(0xb2dc, 7);
        JmpAbs(cpu, 0xb2e3);
    }
    }
}

/* $84:B2E6: Task type $BF: a falling particle like StarSpark, but it changes through three
 * pictures four times and then ends. */
static RecompReturn StarGlitter(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* A random place and drift. */
    GUEST_CALL(JslGuest(cpu, 0xb2e6, AT(KdcHleRandom)));
    AndImm(cpu, 0xb2ea, 0xf);
    LdaWordTable(cpu, 0xb2ed, SPARK_PLACES);
    AddAbsY(cpu, 0xb2f3, TASK_SCREEN_X);
    StaAbsY(cpu, 0xb2f7, TASK_SCREEN_X);
    LdaLongX(cpu, 0xb2fa, SPARK_DRIFTS);
    Tax(cpu, 0xb2fe);
    AndImm(cpu, 0xb2ff, 0xff);
    Xba(cpu, 0xb302);
    StaAbsY(cpu, 0xb303, TASK_VELOCITY_X_FRACTION);
    Txa(cpu, 0xb306);
    AndImm(cpu, 0xb307, 0xff00);
    if (!Bpl(cpu, 0xb30a)) OraImm(cpu, 0xb30c, 0xff);
    Xba(cpu, 0xb30f);
    StaAbsY(cpu, 0xb310, TASK_VELOCITY_X);
    /* Three pixels a frame down. */
    SetAbsY(cpu, 0xb313, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xb319, TASK_VELOCITY_Y, 3);
    SetAbsY(cpu, 0xb31f, TASK_SPRITE_BUCKET, 3);
    /* Three pictures, four times. */
    SetAbsY(cpu, 0xb325, TASK_LOOPS, 4);
    for (;;) {
        SetAbsY(cpu, 0xb32b, TASK_LAYOUTS, GLITTER_A);
        SetAbsY(cpu, 0xb331, TASK_ANIMATION, 2);
        SLEEP(0xb337, 5);
        SetAbsY(cpu, 0xb33e, TASK_LAYOUTS, GLITTER_B);
        SetAbsY(cpu, 0xb344, TASK_ANIMATION, 1);
        SLEEP(0xb34a, 5);
        IncTask(cpu, 0xb351, TASK_ANIMATION);
        SLEEP(0xb355, 5);
        DecTask(cpu, 0xb35c, TASK_LOOPS);
        if (Beq(cpu, 0xb360)) break;
        JmpAbs(cpu, 0xb362);
    }
    LdyDp(cpu, 0xb365, DP_TASK);
    return JmlBody(cpu, 0xb367, KdcHleTaskFree);
    }
}

/* $84:B36B: Task type $C1, where the UFO comes out of the cup in the introduction of solo
 * course 7: four small stars that fly apart diagonally from the middle of the screen, or
 * from the place (56, 136) while the course introduction runs. The clone number picks the
 * part; 5 or more stops the machine. */
static RecompReturn StarBurst(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xb36b, TaskMotionClear));
    LdaAbsY(cpu, 0xb36f, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0xb372, BURST_PARTS);
    while (Bcs(cpu, 0xb375)) {}
    AslA(cpu, 0xb377);
    Tax(cpu, 0xb378);
    return JmpTableAway(cpu, 0xb379, BURST_PART_ROUTINES);
}

/* $84:B386: Clone 0: create clones 1-4 and end. */
static RecompReturn StarBurstMake(CpuState *cpu) {
    TASK_CLONE(0xb386, 1);
    TASK_CLONE(0xb38a, 2);
    TASK_CLONE(0xb38e, 3);
    TASK_CLONE(0xb392, 4);
    LdyDp(cpu, 0xb396, DP_TASK);
    return JmlBody(cpu, 0xb398, KdcHleTaskFree);
}

/* $84:B39C: Clone 1: 2 pixels a frame to the right and down for 12 frames, then vanish on
 * the spot. */
static RecompReturn StarBurstRightDown(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xb39c, AT(TaskMotionDrawScreen));
    SetAbsY(cpu, 0xb3a8, TASK_SPRITE_BUCKET, 4);
    /* The middle of the screen, or the place for the course introduction. */
    TASK_PLACE(0xb3ae, 0x80, 0x78);
    LdaAbs(cpu, 0xb3b5, INTRO_RUNNING);
    if (!Beq(cpu, 0xb3b8)) {
        TASK_PLACE(0xb3ba, 0x38, 0x88);
    }
    SetAbsY(cpu, 0xb3c1, TASK_LAYOUTS, GLITTER_A);
    /* It flickers while it flies. */
    SHOW_FRAME(0xb3c7, 0, 1);
    TASK_DRIFT(0xb3cc, 0x200, 0x200);
    SHOW_FRAME(0xb3d3, 0, 1);
    SHOW_FRAME(0xb3d8, 1, 1);
    SHOW_FRAME(0xb3dd, 0, 1);
    SHOW_FRAME(0xb3e2, 1, 1);
    SHOW_FRAME(0xb3e7, 0, 1);
    /* Stop and vanish. */
    TASK_DRIFT(0xb3ec, 0, 0);
    SHOW_FRAME(0xb3f3, 0, 1);
    SetAbsY(cpu, 0xb3f8, TASK_LAYOUTS, GLITTER_B);
    SHOW_FRAME(0xb3fe, 3, 3);
    SHOW_FRAME(0xb403, 4, 5);
    SHOW_FRAME(0xb408, 0, 7);
    LdyDp(cpu, 0xb40d, DP_TASK);
    return JmlBody(cpu, 0xb40f, KdcHleTaskFree);
    }
}

/* $84:B413: Clone 2: the same to the right and up. */
static RecompReturn StarBurstRightUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xb413, AT(TaskMotionDrawScreen));
    SetAbsY(cpu, 0xb41f, TASK_SPRITE_BUCKET, 4);
    /* Its place, as above. */
    TASK_PLACE(0xb425, 0x80, 0x78);
    LdaAbs(cpu, 0xb42c, INTRO_RUNNING);
    if (!Beq(cpu, 0xb42f)) {
        TASK_PLACE(0xb431, 0x38, 0x88);
    }
    SetAbsY(cpu, 0xb438, TASK_LAYOUTS, GLITTER_A);
    /* Fly. */
    SHOW_FRAME(0xb43e, 0, 1);
    TASK_DRIFT(0xb443, 0x200, -0x200);
    SHOW_FRAME(0xb44a, 0, 1);
    SHOW_FRAME(0xb44f, 1, 1);
    SHOW_FRAME(0xb454, 0, 1);
    SHOW_FRAME(0xb459, 1, 1);
    SHOW_FRAME(0xb45e, 0, 1);
    /* Stop and vanish. */
    TASK_DRIFT(0xb463, 0, 0);
    SHOW_FRAME(0xb46a, 0, 1);
    SetAbsY(cpu, 0xb46f, TASK_LAYOUTS, GLITTER_B);
    SHOW_FRAME(0xb475, 3, 3);
    SHOW_FRAME(0xb47a, 4, 5);
    SHOW_FRAME(0xb47f, 0, 7);
    LdyDp(cpu, 0xb484, DP_TASK);
    return JmlBody(cpu, 0xb486, KdcHleTaskFree);
    }
}

/* $84:B48A: Clone 3: the same to the left and down. */
static RecompReturn StarBurstLeftDown(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xb48a, AT(TaskMotionDrawScreen));
    /* Its place, as above. */
    TASK_PLACE(0xb496, 0x80, 0x78);
    LdaAbs(cpu, 0xb49d, INTRO_RUNNING);
    if (!Beq(cpu, 0xb4a0)) {
        TASK_PLACE(0xb4a2, 0x38, 0x88);
    }
    SetAbsY(cpu, 0xb4a9, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xb4af, TASK_LAYOUTS, GLITTER_A);
    /* Fly. */
    SHOW_FRAME(0xb4b5, 0, 1);
    TASK_DRIFT(0xb4ba, -0x200, 0x200);
    SHOW_FRAME(0xb4c1, 0, 1);
    SHOW_FRAME(0xb4c6, 1, 1);
    SHOW_FRAME(0xb4cb, 0, 1);
    SHOW_FRAME(0xb4d0, 1, 1);
    SHOW_FRAME(0xb4d5, 0, 1);
    /* Stop and vanish. */
    TASK_DRIFT(0xb4da, 0, 0);
    SHOW_FRAME(0xb4e1, 0, 1);
    SetAbsY(cpu, 0xb4e6, TASK_LAYOUTS, GLITTER_B);
    SHOW_FRAME(0xb4ec, 3, 3);
    SHOW_FRAME(0xb4f1, 4, 5);
    SHOW_FRAME(0xb4f6, 0, 7);
    LdyDp(cpu, 0xb4fb, DP_TASK);
    return JmlBody(cpu, 0xb4fd, KdcHleTaskFree);
    }
}

/* $84:B501: Clone 4: the same to the left and up. */
static RecompReturn StarBurstLeftUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xb501, AT(TaskMotionDrawScreen));
    /* Its place, as above. */
    TASK_PLACE(0xb50d, 0x80, 0x78);
    LdaAbs(cpu, 0xb514, INTRO_RUNNING);
    if (!Beq(cpu, 0xb517)) {
        TASK_PLACE(0xb519, 0x38, 0x88);
    }
    SetAbsY(cpu, 0xb520, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xb526, TASK_LAYOUTS, GLITTER_A);
    /* Fly. */
    SHOW_FRAME(0xb52c, 0, 1);
    TASK_DRIFT(0xb531, -0x200, -0x200);
    SHOW_FRAME(0xb538, 0, 1);
    SHOW_FRAME(0xb53d, 1, 1);
    SHOW_FRAME(0xb542, 0, 1);
    SHOW_FRAME(0xb547, 1, 1);
    SHOW_FRAME(0xb54c, 0, 1);
    /* Stop and vanish. */
    TASK_DRIFT(0xb551, 0, 0);
    SHOW_FRAME(0xb558, 0, 1);
    SetAbsY(cpu, 0xb55d, TASK_LAYOUTS, GLITTER_B);
    SHOW_FRAME(0xb563, 3, 3);
    SHOW_FRAME(0xb568, 4, 5);
    SHOW_FRAME(0xb56d, 0, 7);
    LdyDp(cpu, 0xb572, DP_TASK);
    return JmlBody(cpu, 0xb574, KdcHleTaskFree);
    }
}

/* $84:B578: Task type $C2, made in the introduction of solo course 7: the nine colors of the
 * UFO, two of which cycle through four steps of 2 frames, until INTRO_RUNNING is clear.
 * Outside an introduction it would use the first palette or the second one by
 * PLAYER_SINKING, until STAR_GONE; nothing that was found starts it there. */
static RecompReturn IntroUfoColors(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xb578, INTRO_RUNNING);
    if (!Beq(cpu, 0xb57b)) {
        JmpAbs(cpu, 0xb57d);
    } else {
        /* Not in an introduction: the first palette, or the second. */
        LdaAbs(cpu, 0xb580, PLAYER_SINKING);
        if (!Beq(cpu, 0xb583)) {
            do {
                /* All nine colors, then colors 2 and 3 of them change. */
                GUEST_CALL(CopyPalette(cpu, 0xb585, 0x12, UFO_COLORS, BALL_COLORS));
                LdyDp(cpu, 0xb592, DP_TASK);
                GUEST_CALL(CopyPalette(cpu, 0xb594, 4, UFO_CYCLE_COLORS, BALL_COLORS + 2));
                LdyDp(cpu, 0xb5a1, DP_TASK);
                SLEEP(0xb5a3, 1);
                GUEST_CALL(CopyPalette(cpu, 0xb5aa, 4, UFO_CYCLE_COLORS + 4, BALL_COLORS + 2));
                LdyDp(cpu, 0xb5b7, DP_TASK);
                SLEEP(0xb5b9, 1);
                GUEST_CALL(CopyPalette(cpu, 0xb5c0, 4, UFO_CYCLE_COLORS + 8, BALL_COLORS + 2));
                LdyDp(cpu, 0xb5cd, DP_TASK);
                SLEEP(0xb5cf, 1);
                GUEST_CALL(CopyPalette(cpu, 0xb5d6, 4, UFO_CYCLE_COLORS + 12, BALL_COLORS + 2));
                LdyDp(cpu, 0xb5e3, DP_TASK);
                SLEEP(0xb5e5, 1);
                /* Until the scene is over. */
                LdaAbs(cpu, 0xb5ec, STAR_GONE);
            } while (Beq(cpu, 0xb5ef));
            LdyDp(cpu, 0xb5f1, DP_TASK);
            return JmlBody(cpu, 0xb5f3, KdcHleTaskFree);
        }
        do {
            /* The same with the second set of colors. */
            GUEST_CALL(CopyPalette(cpu, 0xb5f7, 0x12, UFO_COLORS_PLAYER_2, BALL_COLORS_PLAYER_2));
            LdyDp(cpu, 0xb604, DP_TASK);
            GUEST_CALL(CopyPalette(cpu, 0xb606, 4, UFO_CYCLE_COLORS_PLAYER_2,
                BALL_COLORS_PLAYER_2 + 2));
            LdyDp(cpu, 0xb613, DP_TASK);
            SLEEP(0xb615, 1);
            GUEST_CALL(CopyPalette(cpu, 0xb61c, 4, UFO_CYCLE_COLORS_PLAYER_2 + 4,
                BALL_COLORS_PLAYER_2 + 2));
            LdyDp(cpu, 0xb629, DP_TASK);
            SLEEP(0xb62b, 1);
            GUEST_CALL(CopyPalette(cpu, 0xb632, 4, UFO_CYCLE_COLORS_PLAYER_2 + 8,
                BALL_COLORS_PLAYER_2 + 2));
            LdyDp(cpu, 0xb63f, DP_TASK);
            SLEEP(0xb641, 1);
            GUEST_CALL(CopyPalette(cpu, 0xb648, 4, UFO_CYCLE_COLORS_PLAYER_2 + 12,
                BALL_COLORS_PLAYER_2 + 2));
            LdyDp(cpu, 0xb655, DP_TASK);
            SLEEP(0xb657, 1);
            LdaAbs(cpu, 0xb65e, STAR_GONE);
        } while (Beq(cpu, 0xb661));
        LdyDp(cpu, 0xb663, DP_TASK);
        return JmlBody(cpu, 0xb665, KdcHleTaskFree);
    }
    do {
        /* In the introduction: the first set of colors in the second palette. */
        GUEST_CALL(CopyPalette(cpu, 0xb669, 0x12, UFO_COLORS, BALL_COLORS_PLAYER_2));
        LdyDp(cpu, 0xb676, DP_TASK);
        GUEST_CALL(CopyPalette(cpu, 0xb678, 4, UFO_CYCLE_COLORS, BALL_COLORS_PLAYER_2 + 2));
        LdyDp(cpu, 0xb685, DP_TASK);
        SLEEP(0xb687, 1);
        GUEST_CALL(CopyPalette(cpu, 0xb68e, 4, UFO_CYCLE_COLORS + 4, BALL_COLORS_PLAYER_2 + 2));
        LdyDp(cpu, 0xb69b, DP_TASK);
        SLEEP(0xb69d, 1);
        GUEST_CALL(CopyPalette(cpu, 0xb6a4, 4, UFO_CYCLE_COLORS + 8, BALL_COLORS_PLAYER_2 + 2));
        LdyDp(cpu, 0xb6b1, DP_TASK);
        SLEEP(0xb6b3, 1);
        GUEST_CALL(CopyPalette(cpu, 0xb6ba, 4, UFO_CYCLE_COLORS + 12, BALL_COLORS_PLAYER_2 + 2));
        LdyDp(cpu, 0xb6c7, DP_TASK);
        SLEEP(0xb6c9, 1);
        LdaAbs(cpu, 0xb6d0, INTRO_RUNNING);
    } while (Bne(cpu, 0xb6d3));
    LdyDp(cpu, 0xb6d5, DP_TASK);
    return JmlBody(cpu, 0xb6d7, KdcHleTaskFree);
    }
}

const KdcRoutine kdc_star_ride_routines[] = {
    { 0x84a7d2, 3, 0, CardStar, RESUMES(0xa84d, 0xa863) },
    { 0x84a872, 3, 0, CardStarFigure, RESUMES(0xa8a6) },
    { 0x84a8b1, 3, 0, StarRideFollow, NULL },
    { 0x84a8ca, 3, 0, GoalStarRide, RESUMES(0xa8e3, 0xa8f2, 0xa905, 0xa939, 0xa980, 0xa9cc, 0xa9d7,
        0xa9e2, 0xa9ed, 0xaa12, 0xaa25, 0xaa56, 0xaa85, 0xaaaf, 0xaad4, 0xaaed, 0xab0f, 0xab1c,
        0xab29, 0xab36, 0xab43, 0xab74, 0xab87, 0xab9a, 0xabad, 0xabc0, 0xabda, 0xabed, 0xac00,
        0xac13, 0xac26) },
    { 0x84ac33, 3, 0, GoalRideFigure, RESUMES(0xac79, 0xac92, 0xacb7, 0xacec, 0xad04, 0xad1f,
        0xad65, 0xad87, 0xad92, 0xad9d) },
    { 0x84adc0, 2, 0, GoalRideFigurePose, NULL },
    { 0x84ae35, 3, 0, GoalStarFlame, NULL },
    { 0x84ae6f, 0, 0, StarSparks, RESUMES(0xae76) },
    { 0x84ae90, 3, 0, StarSparksStart, RESUMES(0xaea3, 0xaeb6) },
    { 0x84aeb9, 3, 0, StarSparksSlow, NULL },
    { 0x84aec5, 3, 0, StarParticlesRepeat, RESUMES(0xaed5) },
    { 0x84aee0, 3, 0, StarFlames, RESUMES(0xaef9, 0xaf16) },
    { 0x84af21, 2, 0, StarParticleCreate, NULL },
    { 0x84af3c, 0, 0, StarFlame, NULL },
    { 0x84afbc, 0, 0, StarFlameFall, RESUMES(0xafd6) },
    { 0x84afe9, 3, 0, StarFlameBounce, RESUMES(0xb008) },
    { 0x84b02a, 3, 0, StarFlameDrop, RESUMES(0xb056) },
    { 0x84b0bc, 3, 0, StarFlameGroundTest, NULL },
    { 0x84b0e1, 3, 0, StarSpark, NULL },
    { 0x84b0fc, 3, 0, StarSparkFall, RESUMES(0xb14d) },
    { 0x84b193, 3, 0, StarColors, RESUMES(0xb1ae, 0xb1c4, 0xb1dc, 0xb1f2, 0xb208, 0xb21e, 0xb234,
        0xb24a) },
    { 0x84b25f, 0, 0, StarFlameColors, RESUMES(0xb275, 0xb28b, 0xb2a1, 0xb2b7, 0xb2cd, 0xb2e3) },
    { 0x84b2e6, 3, 0, StarGlitter, RESUMES(0xb33e, 0xb351, 0xb35c) },
    { 0x84b36b, 0, 0, StarBurst, NULL },
    { 0x84b386, 3, 0, StarBurstMake, NULL },
    { 0x84b39c, 3, 0, StarBurstRightDown, RESUMES(0xb3cc, 0xb3d8, 0xb3dd, 0xb3e2, 0xb3e7, 0xb3ec,
        0xb3f8, 0xb403, 0xb408, 0xb40d) },
    { 0x84b413, 3, 0, StarBurstRightUp, RESUMES(0xb443, 0xb44f, 0xb454, 0xb459, 0xb45e, 0xb463,
        0xb46f, 0xb47a, 0xb47f, 0xb484) },
    { 0x84b48a, 3, 0, StarBurstLeftDown, RESUMES(0xb4ba, 0xb4c6, 0xb4cb, 0xb4d0, 0xb4d5, 0xb4da,
        0xb4e6, 0xb4f1, 0xb4f6, 0xb4fb) },
    { 0x84b501, 3, 0, StarBurstLeftUp, RESUMES(0xb531, 0xb53d, 0xb542, 0xb547, 0xb54c, 0xb551,
        0xb55d, 0xb568, 0xb56d, 0xb572) },
    { 0x84b578, 3, 0, IntroUfoColors, RESUMES(0xb5aa, 0xb5c0, 0xb5d6, 0xb5ec, 0xb61c, 0xb632,
        0xb648, 0xb65e, 0xb68e, 0xb6a4, 0xb6ba, 0xb6d0) },
};
const unsigned kdc_star_ride_routine_count =
    sizeof(kdc_star_ride_routines) / sizeof(kdc_star_ride_routines[0]);

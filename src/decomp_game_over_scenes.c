/* The two closing scenes of Game Over, after Continue and after Quit, $85:A225-$85:AD9A.
 *
 * All of it is task $BB. The clone number picks the part to play: number 0 starts the scene
 * after Continue, with the character waking up, a star that carries it off
 * (GAME_OVER_STAR_TASK) and four sparks. Number 3 starts the scene after Quit, with the
 * figure that was the cursor, a thing that falls from above and brings the background
 * picture down, dust, six sparks and the character's sleep.
 *
 * Each part is a list of moves: heading, speed and pull for the mover, and a picture with
 * its time. The parts of the quit scene that belong to the landing wait until GAME_OVER_FALL
 * is 1; src/decomp_game_over_choice.c moves the picture. A scene ends by setting
 * GAME_OVER_STATE to 1. What the figures are was read from the code only, not seen.
 *
 * docs/game-over.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    PICTURE_PLAYER = 0x17f9, TASK_LAYOUTS = 0x5e1c, TASK_LOOPS_A = 0x639c,
    GAME_OVER_SLEEP = 0x6984, GAME_OVER_STAR_TASK = 0x6986, GAME_OVER_FALL = 0x6988,
    GAME_OVER_STATE = 0xece3,

    /* Values. */
    PICTURE_LANDED = 1, SOUND_FIGURE_SHAKES = 2, SOUND_SPARKS = 8, POSE_JUMP = 9,
    SOUND_STAR_LEAVES = 0xf, SCENE_PARTS = 0x16, SOUND_SLEEP = 0x33, SOUND_STAR_RETURNS = 0x64,
    SOUND_STAR_AWAY = 0x68, SOUND_FIGURE_DROPS = 0x6a, SOUND_THING_LANDS = 0x6e,
    TASK_STAR_BURST = 0xbc, LAYOUTS_CURSOR = 0x8082, LAYOUTS_FALLING = 0x808e,
    LAYOUTS_EFFECTS = 0x80a2, LAYOUTS_STAR = 0x80c2,
};

static RecompReturn ContinueCharacterPose(CpuState *cpu);
static RecompReturn SparkFlyRight(CpuState *cpu);
static RecompReturn SparkFlyUpLeft(CpuState *cpu);
static RecompReturn SparkFlySlow(CpuState *cpu);
static RecompReturn SparkFlyUp(CpuState *cpu);

/* $85:A225: Task $BB: clear the mover's words and go to the part of TASK_CLONE_NUMBER, 0 to
 * 21. A higher number would hang. */
static RecompReturn GameOverSceneTask(CpuState *cpu) {
    /* Everything starts without motion. */
    GUEST_CALL(JslBody(cpu, 0xa225, 0x80, TaskMotionClear));
    LdaAbsY(cpu, 0xa229, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0xa22c, SCENE_PARTS);
    while (Bcs(cpu, 0xa22f)) {}
    AslA(cpu, 0xa231);
    Tax(cpu, 0xa232);
    return JmpTableAway(cpu, 0xa233, 0xa236);
}

/* $85:A262: Clone 0: start the three parts of the scene after Continue, the sparks, the star
 * and the character, and end. */
static RecompReturn ContinueSceneStart(CpuState *cpu) {
    TASK_CLONE(0xa262, 9);
    TASK_CLONE(0xa266, 2);
    TASK_CLONE(0xa26a, 1);
    LdyDp(cpu, 0xa26e, DP_TASK);
    JmpLong(cpu, 0xa270, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $85:A274: Draw callback of the character: move it and queue the sprite with the layout
 * number TASK_ANIMATION itself, which the pose code returned. */
static RecompReturn ContinueCharacterDraw(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xa274, 0x80, TaskMotionStep));
    GUEST_CALL(JslGuest(cpu, 0xa278, 0x80e5e2));   /* KdcHleSpritePositionUpdate */
    LdyDp(cpu, 0xa27c, DP_TASK);
    LdaAbsY(cpu, 0xa27e, TASK_ANIMATION);
    StaDp(cpu, 0xa281, 0xc0);
    /* Layout, x and y for the sprite queue; A = bucket. */
    LdaAbsY(cpu, 0xa283, TASK_X);
    StaDp(cpu, 0xa286, 0xc2);
    LdaAbsY(cpu, 0xa288, TASK_SPRITE_BUCKET);
    Pha(cpu, 0xa28b);
    LdaAbsY(cpu, 0xa28c, TASK_Y);
    Tay(cpu, 0xa28f);
    Pla(cpu, 0xa290);
    JmpLong(cpu, 0xa291, 0x80);
    return KdcSpriteQueueEnqueue(cpu);
}

/* $85:A295: Clone 1, the character: wakes with two high jumps and lower ones, moves on in
 * small steps, falls out of view, and comes back on the star. From then on it follows the
 * star; the burst (task $BC) marks the moment. */
static RecompReturn ContinueCharacter(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Its own tiles and draw callback: the poses are layouts of the ball's kind. */
    GUEST_CALL(QueueUpload(cpu, 0xa295, 0xa20c));
    LdyDp(cpu, 0xa29c, DP_TASK);
    SetTaskDraw(cpu, 0xa29e, 0x85a274);   /* ContinueCharacterDraw */
    SetAbsY(cpu, 0xa2aa, TASK_SPRITE_BUCKET, 3);
    SetAbs(cpu, 0xa2b0, 0xeceb, 3);
    /* It lay here. */
    TASK_PLACE(0xa2b6, 0x6c, 0xb8);
    /* Fast up, with a strong pull down. */
    TASK_MOVE_PULLED(0xa2bd, 0x39, 0, 0xf, 0, 0xc0, 0xca);
    for (;;) {
        /* Two steps of the pose, twice. */
        LdyImm(cpu, 0xa2c9, 0x100);
        GUEST_CALL(JsrBody(cpu, 0xa2cc, ContinueCharacterPose));
        SLEEP(0xa2cf, 1);
        LdyImm(cpu, 0xa2d6, 0x200);
        GUEST_CALL(JsrBody(cpu, 0xa2d9, ContinueCharacterPose));
        SLEEP(0xa2dc, 1);
        LdaAbsY(cpu, 0xa2e3, TASK_LOOPS_A);
        if (!Bne(cpu, 0xa2e6)) SetAbsY(cpu, 0xa2e8, TASK_LOOPS_A, 2);
        DecTask(cpu, 0xa2ee, TASK_LOOPS_A);
        if (Beq(cpu, 0xa2f2)) break;
        JmpAbs(cpu, 0xa2f4);
    }
    /* Slower now, near the top of the leap. */
    TASK_MOVE_PULLED(0xa2f7, 0x38, 0, 3, 0, 0xc0, 0x24);
    for (;;) {
        /* Three more steps, four times. */
        LdyImm(cpu, 0xa303, 1);
        GUEST_CALL(JsrBody(cpu, 0xa306, ContinueCharacterPose));
        SLEEP(0xa309, 1);
        LdyImm(cpu, 0xa310, 0x103);
        GUEST_CALL(JsrBody(cpu, 0xa313, ContinueCharacterPose));
        SLEEP(0xa316, 1);
        LdyImm(cpu, 0xa31d, 0x202);
        GUEST_CALL(JsrBody(cpu, 0xa320, ContinueCharacterPose));
        SLEEP(0xa323, 1);
        LdaAbsY(cpu, 0xa32a, TASK_LOOPS_A);
        if (!Bne(cpu, 0xa32d)) SetAbsY(cpu, 0xa32f, TASK_LOOPS_A, 4);
        DecTask(cpu, 0xa335, TASK_LOOPS_A);
        if (Beq(cpu, 0xa339)) break;
        JmpAbs(cpu, 0xa33b);
    }
    for (;;) {
        /* Drift to the side, all five steps, twice. */
        TASK_HALT(0xa33e);
        TASK_DRIFT(0xa341, 0x1a, 0x1a);
        LdyImm(cpu, 0xa348, 0x100);
        GUEST_CALL(JsrBody(cpu, 0xa34b, ContinueCharacterPose));
        SLEEP(0xa34e, 2);
        LdyImm(cpu, 0xa355, 0x200);
        GUEST_CALL(JsrBody(cpu, 0xa358, ContinueCharacterPose));
        SLEEP(0xa35b, 2);
        LdyImm(cpu, 0xa362, 1);
        GUEST_CALL(JsrBody(cpu, 0xa365, ContinueCharacterPose));
        SLEEP(0xa368, 3);
        LdyImm(cpu, 0xa36f, 0x103);
        GUEST_CALL(JsrBody(cpu, 0xa372, ContinueCharacterPose));
        SLEEP(0xa375, 3);
        LdyImm(cpu, 0xa37c, 0x202);
        GUEST_CALL(JsrBody(cpu, 0xa37f, ContinueCharacterPose));
        SLEEP(0xa382, 3);
        LdaAbsY(cpu, 0xa389, TASK_LOOPS_A);
        if (!Bne(cpu, 0xa38c)) SetAbsY(cpu, 0xa38e, TASK_LOOPS_A, 2);
        DecTask(cpu, 0xa394, TASK_LOOPS_A);
        if (Beq(cpu, 0xa398)) break;
        JmpAbs(cpu, 0xa39a);
    }
    /* Down and faster and faster, behind other sprites. */
    TASK_MOVE(0xa39d, 0xc2, 0, 2, 0x16);
    SetAbsY(cpu, 0xa3a6, TASK_SPRITE_BUCKET, 4);
    LdyImm(cpu, 0xa3ac, 0x100);
    GUEST_CALL(JsrBody(cpu, 0xa3af, ContinueCharacterPose));
    SLEEP(0xa3b2, 2);
    LdyImm(cpu, 0xa3b9, 0x200);
    GUEST_CALL(JsrBody(cpu, 0xa3bc, ContinueCharacterPose));
    SLEEP(0xa3bf, 2);
    LdyImm(cpu, 0xa3c6, 1);
    GUEST_CALL(JsrBody(cpu, 0xa3c9, ContinueCharacterPose));
    SLEEP(0xa3cc, 3);
    LdyImm(cpu, 0xa3d3, 0x103);
    GUEST_CALL(JsrBody(cpu, 0xa3d6, ContinueCharacterPose));
    SLEEP(0xa3d9, 3);
    LdyImm(cpu, 0xa3e0, 0x202);
    GUEST_CALL(JsrBody(cpu, 0xa3e3, ContinueCharacterPose));
    SLEEP(0xa3e6, 3);
    LdyImm(cpu, 0xa3ed, 0);
    GUEST_CALL(JsrBody(cpu, 0xa3f0, ContinueCharacterPose));
    SLEEP(0xa3f3, 3);
    /* Out of sight: change to the picture of the character on the star. */
    SetAbsY(cpu, 0xa3fa, TASK_SPRITE_BUCKET, 3);
    GUEST_CALL(QueueUpload(cpu, 0xa400, 0xa20c));
    LdyDp(cpu, 0xa407, DP_TASK);
    SetTaskDraw(cpu, 0xa409, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xa415, TASK_LAYOUTS, LAYOUTS_STAR);
    SetAbsY(cpu, 0xa41b, TASK_ANIMATION, 1);
    /* The burst where the star took it up. */
    GUEST_CALL(CreateTask(cpu, 0xa421, TASK_STAR_BURST));
    LdyDp(cpu, 0xa428, DP_TASK);
    TASK_HALT(0xa42a);
    TASK_DRIFT(0xa42d, 0, 0);
    /* From here on it goes where the star goes. */
    SetTaskUpdate(cpu, 0xa434, 0x85a468);   /* ContinueCharacterFollow */
    LdyDp(cpu, 0xa440, DP_TASK);
    SetAbsY(cpu, 0xa442, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0xa448, 0x85a440);
    return Rtl(cpu, 0xa454);
    }
}

/* $85:A455: Y = step of pose 9. Load the tiles of this step for player 1 and store the
 * layout number in TASK_ANIMATION. Returns Y = the task. */
static RecompReturn ContinueCharacterPose(CpuState *cpu) {
    LdaImm(cpu, 0xa455, POSE_JUMP);
    LdxImm(cpu, 0xa458, 0);
    StxAbs(cpu, 0xa45b, PICTURE_PLAYER);
    GUEST_CALL(JslBody(cpu, 0xa45e, 0x87, KirbyPictureShow));
    LdyDp(cpu, 0xa462, DP_TASK);
    StaAbsY(cpu, 0xa464, TASK_ANIMATION);
    return Rts(cpu, 0xa467);
}

/* $85:A468: Update of the character on the star: take the place of GAME_OVER_STAR_TASK. */
static RecompReturn ContinueCharacterFollow(CpuState *cpu) {
    LdxAbs(cpu, 0xa468, GAME_OVER_STAR_TASK);
    LdaAbsX(cpu, 0xa46b, TASK_X);
    StaAbsY(cpu, 0xa46e, TASK_X);
    LdaAbsX(cpu, 0xa471, TASK_Y);
    StaAbsY(cpu, 0xa474, TASK_Y);
    return Rtl(cpu, 0xa477);
}

/* $85:A478: Clone 2, the star: rises from the character's place, leaves, comes back from the
 * left and flies curves over the screen until it has picked up the character and is gone.
 * Then it ends the scene. */
static RecompReturn ContinueStar(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The character and the burst look for the star here. */
    StyAbs(cpu, 0xa478, GAME_OVER_STAR_TASK);
    GUEST_CALL(PlaySound(cpu, 0xa47b, SOUND_STAR_LEAVES));
    LdyDp(cpu, 0xa482, DP_TASK);
    SetTaskDraw(cpu, 0xa484, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xa490, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xa496, TASK_LAYOUTS, LAYOUTS_STAR);
    /* It starts where the character lay, and rises. */
    TASK_PLACE(0xa49c, 0x6c, 0xba);
    TASK_MOVE_PULLED(0xa4a3, 0x40, 0, 6, 0, 0x50, 0x20);
    SHOW_FRAME(0xa4af, 0, 30);
    TASK_HALT(0xa4b4);
    SHOW_FRAME(0xa4b7, 0, 11);
    /* Back again, from the left edge of the screen. */
    GUEST_CALL(PlaySound(cpu, 0xa4bc, SOUND_STAR_RETURNS));
    LdyDp(cpu, 0xa4c3, DP_TASK);
    TASK_PLACE(0xa4c5, 0, 0x60);
    TASK_MOVE_PULLED(0xa4cc, 0xde, 0, 3, 0xa, 0x36, 0x1a);
    SHOW_FRAME(0xa4d8, 0, 46);
    /* Down and round in a curve. */
    TASK_MOVE_PULLED(0xa4dd, 0xc4, 0, 4, 0x14, 0x40, 0x40);
    SHOW_FRAME(0xa4e9, 0, 37);
    /* Up. */
    TASK_MOVE_PULLED(0xa4ee, 0x40, 0, 4, 0, 0xc8, 0x40);
    SHOW_FRAME(0xa4fa, 0, 25);
    /* To the right, pulled back to the left. */
    TASK_MOVE_PULLED(0xa4ff, 0x10, 0, 2, 0, 0x90, 0x20);
    SHOW_FRAME(0xa50b, 0, 41);
    /* And the same the other way. */
    TASK_MOVE_PULLED(0xa510, 0x90, 0, 3, 0, 0x10, 0x40);
    SHOW_FRAME(0xa51c, 0, 25);
    /* A loop with the heading turning by itself. */
    GUEST_CALL(PlaySound(cpu, 0xa521, SOUND_STAR_AWAY));
    LdyDp(cpu, 0xa528, DP_TASK);
    TASK_MOVE_PULLED(0xa52a, 0, 0x800, 0xa, 0, 0, 0);
    SHOW_FRAME(0xa536, 0, 27);
    TASK_MOVE_PULLED(0xa53b, 0xc0, 0x800, 0xa, 4, 0, 0);
    SHOW_FRAME(0xa547, 0, 15);
    /* Off the screen at high speed. */
    TASK_MOVE_PULLED(0xa54c, 0, 0, 4, 4, 0x38, 0x500);
    SHOW_FRAME(0xa558, 0, 4);
    /* A second later the scene is over. */
    SLEEP(0xa55d, 59);
    SetAbs(cpu, 0xa564, GAME_OVER_STATE, 1);
    LdyDp(cpu, 0xa56a, DP_TASK);
    JmpLong(cpu, 0xa56c, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:A570: Clone 3: start the seven parts of the scene after Quit and end. */
static RecompReturn QuitSceneStart(CpuState *cpu) {
    TASK_CLONE(0xa570, 4);
    TASK_CLONE(0xa574, 6);
    TASK_CLONE(0xa578, 0xa);
    TASK_CLONE(0xa57c, 5);
    TASK_CLONE(0xa580, 7);
    TASK_CLONE(0xa584, 0x15);
    TASK_CLONE(0xa588, 8);
    LdyDp(cpu, 0xa58c, DP_TASK);
    JmpLong(cpu, 0xa58e, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $85:A592: Clone 4, the figure that was the cursor: a long part of drops, shakes, hops and
 * waits with six pictures. It goes away downwards and ends the scene. */
static RecompReturn QuitFigure(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* It stands exactly where the cursor stood. */
    SetTaskDraw(cpu, 0xa592, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xa59e, TASK_SPRITE_BUCKET, 5);
    SetAbsY(cpu, 0xa5a4, TASK_LAYOUTS, LAYOUTS_CURSOR);
    TASK_PLACE(0xa5aa, 0x40, 0x60);
    SHOW_FRAME(0xa5b1, 0, 79);
    /* A drop with a swing to the right. */
    TASK_MOVE_PULLED(0xa5b6, 0xc0, 0, 7, 3, 0, 0x3a);
    SHOW_FRAME(0xa5c2, 0, 6);
    TASK_MOVE_PULLED(0xa5c7, 0xc2, 0, 2, 0, 0x18, 0x8c);
    SHOW_FRAME(0xa5d3, 0, 9);
    /* It waits, then changes its picture. */
    TASK_HALT(0xa5d8);
    SHOW_FRAME(0xa5db, 0, 79);
    SHOW_FRAME(0xa5e0, 4, 15);
    for (;;) {
        /* To and fro in quick arcs, twice, with a sound. */
        GUEST_CALL(PlaySound(cpu, 0xa5e5, SOUND_FIGURE_SHAKES));
        LdyDp(cpu, 0xa5ec, DP_TASK);
        TASK_HEAD_PULLED(0xa5ee, 0xf0, 0, 0xcc, 0x8a);
        SHOW_FRAME(0xa5f7, 4, 5);
        TASK_HEAD_PULLED(0xa5fc, 0x70, 0, 0x50, 0x80);
        SHOW_FRAME(0xa605, 4, 5);
        LdaAbsY(cpu, 0xa60a, TASK_LOOPS_A);
        if (!Bne(cpu, 0xa60d)) SetAbsY(cpu, 0xa60f, TASK_LOOPS_A, 2);
        DecTask(cpu, 0xa615, TASK_LOOPS_A);
        if (Beq(cpu, 0xa619)) break;
        JmpAbs(cpu, 0xa61b);
    }
    /* A short rest. */
    TASK_HEAD_PULLED(0xa61e, 0, 0, 0, 0);
    SHOW_FRAME(0xa627, 4, 7);
    for (;;) {
        /* The same in slower arcs. */
        GUEST_CALL(PlaySound(cpu, 0xa62c, SOUND_FIGURE_SHAKES));
        LdyDp(cpu, 0xa633, DP_TASK);
        TASK_HEAD_PULLED(0xa635, 0xf0, 0, 0xd0, 0x40);
        SHOW_FRAME(0xa63e, 4, 7);
        TASK_HEAD_PULLED(0xa643, 0x70, 0, 0x50, 0x40);
        SHOW_FRAME(0xa64c, 4, 7);
        LdaAbsY(cpu, 0xa651, TASK_LOOPS_A);
        if (!Bne(cpu, 0xa654)) SetAbsY(cpu, 0xa656, TASK_LOOPS_A, 2);
        DecTask(cpu, 0xa65c, TASK_LOOPS_A);
        if (Beq(cpu, 0xa660)) break;
        JmpAbs(cpu, 0xa662);
    }
    /* Quiet again. */
    TASK_DRIFT(0xa665, 0, 0);
    TASK_HEAD_PULLED(0xa66c, 0, 0, 0, 0);
    SHOW_FRAME(0xa675, 4, 39);
    /* A slow move to the left. */
    TASK_HEAD_PULLED(0xa67a, 0x7c, 0, 0x5c, 0x1c);
    SHOW_FRAME(0xa683, 4, 22);
    TASK_RUN(0xa688, 0, 0);
    TASK_DRIFT(0xa68e, 0, 0);
    TASK_HEAD_PULLED(0xa695, 0, 0, 0, 0);
    SHOW_FRAME(0xa69e, 4, 36);
    /* Another picture, facing what comes. */
    SHOW_FRAME(0xa6a3, 1, 39);
    for (;;) {
        /* It trembles, 2 frames each way, 17 times. The marks of clone 5 appear meanwhile. */
        TASK_DRIFT(0xa6a8, 0x10, 0);
        TASK_HEAD_PULLED(0xa6af, 0x8a, 0, 0x60, 0x60);
        SHOW_FRAME(0xa6b8, 5, 1);
        TASK_DRIFT(0xa6bd, 0x10, 0);
        TASK_HEAD_PULLED(0xa6c4, 0, 0, 0xd0, 0x60);
        SHOW_FRAME(0xa6cd, 5, 1);
        LdaAbsY(cpu, 0xa6d2, TASK_LOOPS_A);
        if (!Bne(cpu, 0xa6d5)) SetAbsY(cpu, 0xa6d7, TASK_LOOPS_A, 0x11);
        DecTask(cpu, 0xa6dd, TASK_LOOPS_A);
        if (Beq(cpu, 0xa6e1)) break;
        JmpAbs(cpu, 0xa6e3);
    }
    /* It stops. */
    TASK_DRIFT(0xa6e6, 0, 0);
    TASK_HEAD_PULLED(0xa6ed, 0, 0, 0, 0);
    TASK_DRIFT(0xa6f6, 0, 0);
    TASK_HALT(0xa6fd);
    SHOW_FRAME(0xa700, 5, 15);
    SHOW_FRAME(0xa705, 2, 47);
    /* A small hop up and to the left, behind the falling thing. */
    SetAbsY(cpu, 0xa70a, TASK_SPRITE_BUCKET, 6);
    TASK_MOVE_PULLED(0xa710, 0x72, 0, 4, 0, 0x36, 0x1c0);
    SHOW_FRAME(0xa71c, 2, 9);
    TASK_MOVE_PULLED(0xa721, 0x50, 0, 1, 0, 0x20, 0x1a0);
    SHOW_FRAME(0xa72d, 2, 4);
    /* It waits for the thing to drop. */
    TASK_HALT(0xa732);
    SHOW_FRAME(0xa735, 2, 79);
    SetAbsY(cpu, 0xa73a, TASK_SPRITE_BUCKET, 5);
    TASK_DRIFT(0xa740, 0, 0);
    SHOW_FRAME(0xa747, 1, 41);
    /* A quick drop, braked at once. */
    GUEST_CALL(PlaySound(cpu, 0xa74c, SOUND_FIGURE_DROPS));
    LdyDp(cpu, 0xa753, DP_TASK);
    TASK_MOVE_PULLED(0xa755, 0xc0, 0, 6, 2, 0x40, 0x140);
    SHOW_FRAME(0xa761, 1, 11);
    TASK_HALT(0xa766);
    SHOW_FRAME(0xa769, 1, 79);
    /* It looks on while the picture falls. */
    SetAbsY(cpu, 0xa76e, TASK_SPRITE_BUCKET, 6);
    SHOW_FRAME(0xa774, 2, 63);
    /* One more hop down. */
    TASK_MOVE_PULLED(0xa779, 0xc0, 0, 0xa, 3, 0, 0x3a);
    SHOW_FRAME(0xa785, 2, 3);
    TASK_MOVE_PULLED(0xa78a, 0xd0, 0, 2, 0, 0x25, 0x70);
    SHOW_FRAME(0xa796, 2, 3);
    /* The longest wait. */
    TASK_HALT(0xa79b);
    SHOW_FRAME(0xa79e, 2, 229);
    SLEEP(0xa7a3, 49);
    /* It sinks and comes up again. */
    TASK_MOVE_PULLED(0xa7aa, 0xc0, 0, 7, 0, 0x40, 0x48);
    SHOW_FRAME(0xa7b6, 2, 19);
    SHOW_FRAME(0xa7bb, 3, 24);
    TASK_MOVE_PULLED(0xa7c0, 0x40, 0, 2, 0, 0xc0, 0x48);
    SHOW_FRAME(0xa7cc, 3, 41);
    /* A second later the scene is over. */
    SLEEP(0xa7d1, 59);
    SetAbs(cpu, 0xa7d8, GAME_OVER_STATE, 1);
    LdyDp(cpu, 0xa7de, DP_TASK);
    JmpLong(cpu, 0xa7e0, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:A7E4: Clone 5: after 399 frames, six short pictures at places left of the middle,
 * probably marks of hits, while the figure shakes. */
static RecompReturn QuitHitMarks(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xa7e4, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xa7f0, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xa7f6, TASK_LAYOUTS, LAYOUTS_FALLING);
    /* Wait 399 frames, until the figure trembles. */
    SHOW_FRAME(0xa7fc, 0xff, 254);
    SHOW_FRAME(0xa801, 0xff, 143);
    /* Six pictures at different places, each moving a little. */
    TASK_PLACE(0xa806, 0x36, 0x7d);
    TASK_MOVE(0xa80d, 0x60, 0, 4, 0);
    SHOW_FRAME(0xa816, 2, 5);
    TASK_PLACE(0xa81b, 0x49, 0x90);
    TASK_MOVE(0xa822, 0xe0, 0, 2, 0);
    SHOW_FRAME(0xa82b, 5, 5);
    TASK_PLACE(0xa830, 0x3a, 0x81);
    TASK_MOVE(0xa837, 0x60, 0, 4, 0);
    SHOW_FRAME(0xa840, 3, 7);
    TASK_PLACE(0xa845, 0x49, 0x90);
    TASK_MOVE(0xa84c, 0xe0, 0, 2, 0);
    SHOW_FRAME(0xa855, 4, 7);
    /* A gap. */
    TASK_HALT(0xa85a);
    SHOW_FRAME(0xa85d, 0xff, 5);
    /* The last two. */
    TASK_PLACE(0xa862, 0x49, 0x7b);
    TASK_MOVE(0xa869, 0x20, 0, 2, 0);
    SHOW_FRAME(0xa872, 1, 5);
    TASK_PLACE(0xa877, 0x3e, 0x86);
    TASK_MOVE(0xa87e, 0xa0, 0, 6, 0);
    SHOW_FRAME(0xa887, 6, 3);
    LdyDp(cpu, 0xa88c, DP_TASK);
    JmpLong(cpu, 0xa88e, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:A892: Clone 6: after 403 frames a picture comes down from the top, waits, and drops.
 * Its landing sets GAME_OVER_FALL to 0, so that the background picture falls. Later it rises
 * and leaves. */
static RecompReturn QuitFallingThing(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xa892, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xa89e, TASK_SPRITE_BUCKET, 5);
    SetAbsY(cpu, 0xa8a4, TASK_LAYOUTS, LAYOUTS_FALLING);
    TASK_PLACE(0xa8aa, 0x3e, 0);
    /* Wait 403 frames above the screen. */
    SHOW_FRAME(0xa8b1, 0xff, 254);
    SHOW_FRAME(0xa8b6, 0xff, 147);
    /* It comes down slowly and hangs there. */
    TASK_DRIFT(0xa8bb, 0, 0x8c);
    SHOW_FRAME(0xa8c2, 8, 31);
    SHOW_FRAME(0xa8c7, 8, 73);
    TASK_DRIFT(0xa8cc, 0, 0);
    SHOW_FRAME(0xa8d3, 8, 155);
    /* The blow. */
    TASK_MOVE_PULLED(0xa8d8, 0xc0, 0, 6, 2, 0x40, 0x140);
    SHOW_FRAME(0xa8e4, 8, 11);
    /* The background picture starts to fall. */
    StzAbs(cpu, 0xa8e9, GAME_OVER_FALL);
    GUEST_CALL(PlaySound(cpu, 0xa8ec, SOUND_THING_LANDS));
    LdyDp(cpu, 0xa8f3, DP_TASK);
    TASK_HALT(0xa8f5);
    /* It stays, then rises out of the scene. */
    SHOW_FRAME(0xa8f8, 8, 95);
    TASK_MOVE(0xa8fd, 0x40, 0, 2, 0);
    SHOW_FRAME(0xa906, 8, 63);
    LdyDp(cpu, 0xa90b, DP_TASK);
    JmpLong(cpu, 0xa90d, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:A911: Clone 7: when the picture has landed, a cloud of dust at three places, one after
 * the other. */
static RecompReturn QuitDustThree(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        /* Wait for the landing. */
        SHOW_FRAME(0xa911, 0xff, 0);
        LdaAbs(cpu, 0xa916, GAME_OVER_FALL);
        CmpImm(cpu, 0xa919, PICTURE_LANDED);
    } while (Bne(cpu, 0xa91c));
    SetTaskDraw(cpu, 0xa91e, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xa92a, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xa930, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    /* First cloud: five pictures of 4 frames that drift apart from the ground. */
    TASK_PLACE(0xa936, 0x40, 0xb0);
    TASK_DRIFT(0xa93d, 8, 8);
    TASK_HEAD(0xa944, 0x40, 0);
    SHOW_FRAME(0xa94a, 7, 3);
    SHOW_FRAME(0xa94f, 8, 3);
    SHOW_FRAME(0xa954, 9, 3);
    SHOW_FRAME(0xa959, 0xa, 3);
    SHOW_FRAME(0xa95e, 0xb, 3);
    TASK_DRIFT(0xa963, 0, 0);
    TASK_HEAD(0xa96a, 0, 0);
    SHOW_FRAME(0xa970, 0xff, 3);
    /* Second cloud. */
    TASK_PLACE(0xa975, 0x80, 0xb4);
    TASK_DRIFT(0xa97c, 8, 8);
    TASK_HEAD(0xa983, 0x40, 0);
    SHOW_FRAME(0xa989, 7, 3);
    SHOW_FRAME(0xa98e, 8, 3);
    SHOW_FRAME(0xa993, 9, 3);
    SHOW_FRAME(0xa998, 0xa, 3);
    SHOW_FRAME(0xa99d, 0xb, 3);
    TASK_DRIFT(0xa9a2, 0, 0);
    TASK_HEAD(0xa9a9, 0, 0);
    SHOW_FRAME(0xa9af, 0xff, 3);
    /* Third cloud. */
    TASK_PLACE(0xa9b4, 0x60, 0x97);
    TASK_DRIFT(0xa9bb, 8, 8);
    TASK_HEAD(0xa9c2, 0x40, 0);
    SHOW_FRAME(0xa9c8, 7, 3);
    SHOW_FRAME(0xa9cd, 8, 3);
    SHOW_FRAME(0xa9d2, 9, 3);
    SHOW_FRAME(0xa9d7, 0xa, 3);
    SHOW_FRAME(0xa9dc, 0xb, 3);
    LdyDp(cpu, 0xa9e1, DP_TASK);
    JmpLong(cpu, 0xa9e3, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:A9E7: Clone 21: the same at two other places at the same time. */
static RecompReturn QuitDustTwo(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        /* Wait for the landing. */
        SHOW_FRAME(0xa9e7, 0xff, 0);
        LdaAbs(cpu, 0xa9ec, GAME_OVER_FALL);
        CmpImm(cpu, 0xa9ef, PICTURE_LANDED);
    } while (Bne(cpu, 0xa9f2));
    SetTaskDraw(cpu, 0xa9f4, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xaa00, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xaa06, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    /* First cloud. */
    TASK_PLACE(0xaa0c, 0x70, 0xc0);
    TASK_DRIFT(0xaa13, 8, 8);
    TASK_HEAD(0xaa1a, 0x40, 0);
    SHOW_FRAME(0xaa20, 7, 3);
    SHOW_FRAME(0xaa25, 8, 3);
    SHOW_FRAME(0xaa2a, 9, 3);
    SHOW_FRAME(0xaa2f, 0xa, 3);
    SHOW_FRAME(0xaa34, 0xb, 3);
    TASK_DRIFT(0xaa39, 0, 0);
    TASK_HEAD(0xaa40, 0, 0);
    SHOW_FRAME(0xaa46, 0xff, 3);
    /* Second cloud. */
    TASK_PLACE(0xaa4b, 0x50, 0xc7);
    TASK_DRIFT(0xaa52, 8, 8);
    TASK_HEAD(0xaa59, 0x40, 0);
    SHOW_FRAME(0xaa5f, 7, 3);
    SHOW_FRAME(0xaa64, 8, 3);
    SHOW_FRAME(0xaa69, 9, 3);
    SHOW_FRAME(0xaa6e, 0xa, 3);
    SHOW_FRAME(0xaa73, 0xb, 3);
    LdyDp(cpu, 0xaa78, DP_TASK);
    JmpLong(cpu, 0xaa7a, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:AA7E: Clone 8: start the six sparks of the scene after Quit, clones 11 to 16, and end. */
static RecompReturn QuitSparksStart(CpuState *cpu) {
    TASK_CLONE(0xaa7e, 0xb);
    TASK_CLONE(0xaa82, 0xc);
    TASK_CLONE(0xaa86, 0xd);
    TASK_CLONE(0xaa8a, 0xe);
    TASK_CLONE(0xaa8e, 0xf);
    TASK_CLONE(0xaa92, 0x10);
    LdyDp(cpu, 0xaa96, DP_TASK);
    JmpLong(cpu, 0xaa98, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $85:AA9C: Clone 9: start the four sparks of the scene after Continue, clones 17 to 20, and
 * end. */
static RecompReturn ContinueSparksStart(CpuState *cpu) {
    TASK_CLONE(0xaa9c, 0x11);
    TASK_CLONE(0xaaa0, 0x12);
    TASK_CLONE(0xaaa4, 0x13);
    TASK_CLONE(0xaaa8, 0x14);
    LdyDp(cpu, 0xaaac, DP_TASK);
    JmpLong(cpu, 0xaaae, 0x80);
    return KdcHleTaskFree(cpu);
}

/* $85:AAB2: Clone 11: wait for the landing, then a spark from the right that flies as
 * SparkFlyRight. */
static RecompReturn QuitSparkRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        SHOW_FRAME(0xaab2, 0xff, 0);
        LdaAbs(cpu, 0xaab7, GAME_OVER_FALL);
        CmpImm(cpu, 0xaaba, PICTURE_LANDED);
    } while (Bne(cpu, 0xaabd));
    TASK_PLACE(0xaabf, 0x84, 0xbc);
    JmpAbs(cpu, 0xaac6);
    return SparkFlyRight(cpu);
    }
}

/* $85:AAC9: Clone 17: the first spark after Continue, with a sound. Goes on as
 * SparkFlyRight. */
static RecompReturn ContinueSparkRight(CpuState *cpu) {
    GUEST_CALL(PlaySound(cpu, 0xaac9, SOUND_SPARKS));
    LdyDp(cpu, 0xaad0, DP_TASK);
    TASK_PLACE(0xaad2, 0x70, 0xba);
    return SparkFlyRight(cpu);
}

/* $85:AAD9: The rest of clones 11 and 17: a flat arc to the right, then slower and
 * flickering five times, then the end. */
static RecompReturn SparkFlyRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xaad9, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xaae5, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xaaeb, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    /* A flat arc to the right. */
    TASK_MOVE_PULLED(0xaaf1, 0x20, 0, 3, 0, 0xc0, 0x50);
    SHOW_FRAME(0xaafd, 5, 11);
    for (;;) {
        /* It flickers, on for a frame and off for a frame, five times. */
        TASK_RUN(0xab02, 2, 0);
        SHOW_FRAME(0xab08, 5, 0);
        SHOW_FRAME(0xab0d, 0xff, 0);
        LdaAbsY(cpu, 0xab12, TASK_LOOPS_A);
        if (!Bne(cpu, 0xab15)) SetAbsY(cpu, 0xab17, TASK_LOOPS_A, 5);
        DecTask(cpu, 0xab1d, TASK_LOOPS_A);
        if (Beq(cpu, 0xab21)) break;
        JmpAbs(cpu, 0xab23);
    }
    LdyDp(cpu, 0xab26, DP_TASK);
    JmpLong(cpu, 0xab28, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:AB2C: Clone 12: wait for the landing, then a spark on the left that flies as
 * SparkFlyUpLeft. */
static RecompReturn QuitSparkLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        SHOW_FRAME(0xab2c, 0xff, 0);
        LdaAbs(cpu, 0xab31, GAME_OVER_FALL);
        CmpImm(cpu, 0xab34, PICTURE_LANDED);
    } while (Bne(cpu, 0xab37));
    TASK_PLACE(0xab39, 0x48, 0xc5);
    JmpAbs(cpu, 0xab40);
    return SparkFlyUpLeft(cpu);
    }
}

/* $85:AB43: Clone 18: a spark after Continue, 2 frames late. Goes on as SparkFlyUpLeft. */
static RecompReturn ContinueSparkLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_PLACE(0xab43, 0x60, 0xb9);
    SHOW_FRAME(0xab4a, 0xff, 1);
    return SparkFlyUpLeft(cpu);
    }
}

/* $85:AB4F: The rest of clones 12 and 18: a high arc, slightly to the left, five flickers,
 * and the end. */
static RecompReturn SparkFlyUpLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xab4f, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xab5b, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xab61, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    /* A high arc. */
    TASK_MOVE_PULLED(0xab67, 0x48, 0, 0xa, 0, 0xc0, 0xa0);
    SHOW_FRAME(0xab73, 6, 11);
    for (;;) {
        /* It flickers five times. */
        SHOW_FRAME(0xab78, 6, 0);
        SHOW_FRAME(0xab7d, 0xff, 0);
        LdaAbsY(cpu, 0xab82, TASK_LOOPS_A);
        if (!Bne(cpu, 0xab85)) SetAbsY(cpu, 0xab87, TASK_LOOPS_A, 5);
        DecTask(cpu, 0xab8d, TASK_LOOPS_A);
        if (Beq(cpu, 0xab91)) break;
        JmpAbs(cpu, 0xab93);
    }
    LdyDp(cpu, 0xab96, DP_TASK);
    JmpLong(cpu, 0xab98, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:AB9C: Clone 13: wait for the landing, then a spark in an arc up and to the right, five
 * flickers, and the end. */
static RecompReturn QuitSparkUpRight(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        /* Wait for the landing. */
        SHOW_FRAME(0xab9c, 0xff, 0);
        LdaAbs(cpu, 0xaba1, GAME_OVER_FALL);
        CmpImm(cpu, 0xaba4, PICTURE_LANDED);
    } while (Bne(cpu, 0xaba7));
    TASK_PLACE(0xaba9, 0x74, 0xc3);
    SetTaskDraw(cpu, 0xabb0, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xabbc, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xabc2, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    /* An arc up and to the right. */
    TASK_MOVE_PULLED(0xabc8, 0x30, 0, 8, 0, 0xc0, 0xa0);
    SHOW_FRAME(0xabd4, 6, 11);
    for (;;) {
        /* It flickers five times. */
        SHOW_FRAME(0xabd9, 6, 0);
        SHOW_FRAME(0xabde, 0xff, 0);
        LdaAbsY(cpu, 0xabe3, TASK_LOOPS_A);
        if (!Bne(cpu, 0xabe6)) SetAbsY(cpu, 0xabe8, TASK_LOOPS_A, 5);
        DecTask(cpu, 0xabee, TASK_LOOPS_A);
        if (Beq(cpu, 0xabf2)) break;
        JmpAbs(cpu, 0xabf4);
    }
    LdyDp(cpu, 0xabf7, DP_TASK);
    JmpLong(cpu, 0xabf9, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:ABFD: Clone 14: wait for the landing, then a spark at the far left that flies as
 * SparkFlySlow. */
static RecompReturn QuitSparkFarLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        SHOW_FRAME(0xabfd, 0xff, 0);
        LdaAbs(cpu, 0xac02, GAME_OVER_FALL);
        CmpImm(cpu, 0xac05, PICTURE_LANDED);
    } while (Bne(cpu, 0xac08));
    TASK_PLACE(0xac0a, 0x43, 0xbf);
    JmpAbs(cpu, 0xac11);
    return SparkFlySlow(cpu);
    }
}

/* $85:AC14: Clone 20: a spark after Continue, 1 frame late. Goes on as SparkFlySlow. */
static RecompReturn ContinueSparkFarLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    TASK_PLACE(0xac14, 0x5d, 0xbb);
    SHOW_FRAME(0xac1b, 0xff, 0);
    return SparkFlySlow(cpu);
    }
}

/* $85:AC20: The rest of clones 14 and 20: up and to the left with little pull, five
 * flickers, and the end. */
static RecompReturn SparkFlySlow(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xac20, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xac2c, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xac32, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    /* Up and to the left; the weak pull hardly bends the path. */
    TASK_MOVE_PULLED(0xac38, 0x4c, 0, 8, 0, 0xc0, 0x20);
    SHOW_FRAME(0xac44, 5, 11);
    for (;;) {
        /* It flickers five times. */
        SHOW_FRAME(0xac49, 5, 0);
        SHOW_FRAME(0xac4e, 0xff, 0);
        LdaAbsY(cpu, 0xac53, TASK_LOOPS_A);
        if (!Bne(cpu, 0xac56)) SetAbsY(cpu, 0xac58, TASK_LOOPS_A, 5);
        DecTask(cpu, 0xac5e, TASK_LOOPS_A);
        if (Beq(cpu, 0xac62)) break;
        JmpAbs(cpu, 0xac64);
    }
    LdyDp(cpu, 0xac67, DP_TASK);
    JmpLong(cpu, 0xac69, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:AC6D: Clone 15: wait for the landing, then a spark that flies as SparkFlyUp. */
static RecompReturn QuitSparkUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        SHOW_FRAME(0xac6d, 0xff, 0);
        LdaAbs(cpu, 0xac72, GAME_OVER_FALL);
        CmpImm(cpu, 0xac75, PICTURE_LANDED);
    } while (Bne(cpu, 0xac78));
    TASK_PLACE(0xac7a, 0x58, 0xc5);
    JmpAbs(cpu, 0xac81);
    return SparkFlyUp(cpu);
    }
}

/* $85:AC84: Clone 19: a spark after Continue. Goes on as SparkFlyUp. */
static RecompReturn ContinueSparkUp(CpuState *cpu) {
    TASK_PLACE(0xac84, 0x68, 0xbc);
    return SparkFlyUp(cpu);
}

/* $85:AC8B: The rest of clones 15 and 19: fast straight up and down again, five flickers,
 * and the end. */
static RecompReturn SparkFlyUp(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xac8b, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xac97, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xac9d, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    /* Straight up, and quickly back. */
    TASK_MOVE_PULLED(0xaca3, 0x40, 0, 0xf, 0, 0xc0, 0x100);
    SHOW_FRAME(0xacaf, 6, 15);
    for (;;) {
        /* It flickers five times. */
        SHOW_FRAME(0xacb4, 6, 0);
        SHOW_FRAME(0xacb9, 0xff, 0);
        LdaAbsY(cpu, 0xacbe, TASK_LOOPS_A);
        if (!Bne(cpu, 0xacc1)) SetAbsY(cpu, 0xacc3, TASK_LOOPS_A, 5);
        DecTask(cpu, 0xacc9, TASK_LOOPS_A);
        if (Beq(cpu, 0xaccd)) break;
        JmpAbs(cpu, 0xaccf);
    }
    LdyDp(cpu, 0xacd2, DP_TASK);
    JmpLong(cpu, 0xacd4, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:ACD8: Clone 16: wait for the landing, then a fast spark up and slightly to the left,
 * five flickers, and the end. */
static RecompReturn QuitSparkUpLeft(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        /* Wait for the landing. */
        SHOW_FRAME(0xacd8, 0xff, 0);
        LdaAbs(cpu, 0xacdd, GAME_OVER_FALL);
        CmpImm(cpu, 0xace0, PICTURE_LANDED);
    } while (Bne(cpu, 0xace3));
    TASK_PLACE(0xace5, 0x58, 0xc5);
    SetTaskDraw(cpu, 0xacec, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xacf8, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xacfe, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    /* Up and slightly to the left. */
    TASK_MOVE_PULLED(0xad04, 0x48, 0, 0xc, 0, 0xc0, 0x100);
    SHOW_FRAME(0xad10, 5, 15);
    for (;;) {
        /* It flickers five times. */
        SHOW_FRAME(0xad15, 5, 0);
        SHOW_FRAME(0xad1a, 0xff, 0);
        LdaAbsY(cpu, 0xad1f, TASK_LOOPS_A);
        if (!Bne(cpu, 0xad22)) SetAbsY(cpu, 0xad24, TASK_LOOPS_A, 5);
        DecTask(cpu, 0xad2a, TASK_LOOPS_A);
        if (Beq(cpu, 0xad2e)) break;
        JmpAbs(cpu, 0xad30);
    }
    LdyDp(cpu, 0xad33, DP_TASK);
    JmpLong(cpu, 0xad35, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:AD39: Clone 10: after about 15 seconds show a small picture for 52 frames, then set
 * GAME_OVER_SLEEP to negative again, so that the pictures of sleep rise once more, and play
 * the sleep sound for the rest of the scene. */
static RecompReturn QuitSleepAgain(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xad39, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xad45, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xad4b, TASK_LAYOUTS, LAYOUTS_EFFECTS);
    TASK_PLACE(0xad51, 0x49, 0x26);
    /* Wait 911 frames. */
    SHOW_FRAME(0xad58, 0xff, 254);
    SHOW_FRAME(0xad5d, 0xff, 254);
    SHOW_FRAME(0xad62, 0xff, 254);
    SHOW_FRAME(0xad67, 0xff, 95);
    SLEEP(0xad6c, 49);
    SHOW_FRAME(0xad73, 0, 51);
    /* Negative: the character sleeps, and task $B9 lets its pictures rise again. */
    SetAbs(cpu, 0xad78, GAME_OVER_SLEEP, 0xffff);
    StaAbsY(cpu, 0xad7e, TASK_ANIMATION);
    for (;;) {
        /* The rhythm of the sound, 128 frames. */
        SLEEP(0xad81, 55);
        GUEST_CALL(PlaySound(cpu, 0xad88, SOUND_SLEEP));
        LdyDp(cpu, 0xad8f, DP_TASK);
        SLEEP(0xad91, 71);
        Bra(cpu, 0xad98);
    }
    }
}

const KdcRoutine kdc_game_over_scenes_routines[] = {
    { 0x85a225, 0, 0, GameOverSceneTask, NULL },
    { 0x85a262, 3, 0, ContinueSceneStart, NULL },
    { 0x85a274, 3, 0, ContinueCharacterDraw, NULL },
    { 0x85a295, 3, 0, ContinueCharacter, RESUMES(0xa2d6, 0xa2e3, 0xa310, 0xa31d, 0xa32a, 0xa355,
        0xa362, 0xa36f, 0xa37c, 0xa389, 0xa3b9, 0xa3c6, 0xa3d3, 0xa3e0, 0xa3ed, 0xa3fa) },
    { 0x85a455, 2, 0, ContinueCharacterPose, NULL },
    { 0x85a468, 3, 0, ContinueCharacterFollow, NULL },
    { 0x85a478, 3, 0, ContinueStar, RESUMES(0xa4b4, 0xa4bc, 0xa4dd, 0xa4ee, 0xa4ff, 0xa510, 0xa521,
        0xa53b, 0xa54c, 0xa55d, 0xa564) },
    { 0x85a570, 3, 0, QuitSceneStart, NULL },
    { 0x85a592, 3, 0, QuitFigure, RESUMES(0xa5b6, 0xa5c7, 0xa5d8, 0xa5e0, 0xa5e5, 0xa5fc, 0xa60a,
        0xa62c, 0xa643, 0xa651, 0xa67a, 0xa688, 0xa6a3, 0xa6a8, 0xa6bd, 0xa6d2, 0xa705, 0xa70a,
        0xa721, 0xa732, 0xa73a, 0xa74c, 0xa766, 0xa76e, 0xa779, 0xa78a, 0xa79b, 0xa7a3, 0xa7aa,
        0xa7bb, 0xa7c0, 0xa7d1, 0xa7d8) },
    { 0x85a7e4, 3, 0, QuitHitMarks, RESUMES(0xa801, 0xa806, 0xa81b, 0xa830, 0xa845, 0xa85a, 0xa862,
        0xa877, 0xa88c) },
    { 0x85a892, 3, 0, QuitFallingThing, RESUMES(0xa8b6, 0xa8bb, 0xa8c7, 0xa8cc, 0xa8d8, 0xa8e9,
        0xa8fd, 0xa90b) },
    { 0x85a911, 3, 0, QuitDustThree, RESUMES(0xa916, 0xa94f, 0xa954, 0xa959, 0xa95e, 0xa963,
        0xa975, 0xa98e, 0xa993, 0xa998, 0xa99d, 0xa9a2, 0xa9b4, 0xa9cd, 0xa9d2, 0xa9d7, 0xa9dc,
        0xa9e1) },
    { 0x85a9e7, 3, 0, QuitDustTwo, RESUMES(0xa9ec, 0xaa25, 0xaa2a, 0xaa2f, 0xaa34, 0xaa39, 0xaa4b,
        0xaa64, 0xaa69, 0xaa6e, 0xaa73, 0xaa78) },
    { 0x85aa7e, 3, 0, QuitSparksStart, NULL },
    { 0x85aa9c, 3, 0, ContinueSparksStart, NULL },
    { 0x85aab2, 3, 0, QuitSparkRight, RESUMES(0xaab7) },
    { 0x85aac9, 3, 0, ContinueSparkRight, NULL },
    { 0x85aad9, 3, 0, SparkFlyRight, RESUMES(0xab02, 0xab0d, 0xab12) },
    { 0x85ab2c, 3, 0, QuitSparkLeft, RESUMES(0xab31) },
    { 0x85ab43, 3, 0, ContinueSparkLeft, NULL },
    { 0x85ab4f, 3, 0, SparkFlyUpLeft, RESUMES(0xab78, 0xab7d, 0xab82) },
    { 0x85ab9c, 3, 0, QuitSparkUpRight, RESUMES(0xaba1, 0xabd9, 0xabde, 0xabe3) },
    { 0x85abfd, 3, 0, QuitSparkFarLeft, RESUMES(0xac02) },
    { 0x85ac14, 3, 0, ContinueSparkFarLeft, NULL },
    { 0x85ac20, 3, 0, SparkFlySlow, RESUMES(0xac49, 0xac4e, 0xac53) },
    { 0x85ac6d, 3, 0, QuitSparkUp, RESUMES(0xac72) },
    { 0x85ac84, 3, 0, ContinueSparkUp, NULL },
    { 0x85ac8b, 3, 0, SparkFlyUp, RESUMES(0xacb4, 0xacb9, 0xacbe) },
    { 0x85acd8, 3, 0, QuitSparkUpLeft, RESUMES(0xacdd, 0xad15, 0xad1a, 0xad1f) },
    { 0x85ad39, 0, 0, QuitSleepAgain, RESUMES(0xad5d, 0xad62, 0xad67, 0xad6c, 0xad73, 0xad78,
        0xad88, 0xad98) },
};
const unsigned kdc_game_over_scenes_routine_count =
    sizeof(kdc_game_over_scenes_routines) / sizeof(kdc_game_over_scenes_routines[0]);

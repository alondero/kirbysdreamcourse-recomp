/* Bringing back a ball that has fallen off the course, $83:9589-$83:9653.
 *
 * The camera moves to the place where the ball goes back to. There something flies in and
 * drops Kirby (tasks $AA to $AC, src/decomp_fall_return.c). This file starts that scene and
 * cleans up after it.
 *
 * docs/lesson-script.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */

    /* Values. */
    TASK_RETURN_CARRIER = 0xaa, TASK_RETURN_KIRBY = 0xac,
};

static RecompReturn BallReturnOrderArguments(CpuState *cpu);

/* $83:9589: A = player word. Bring the player's ball back: at rest, without an effect, at
 * its last place, or at the place of the camera's goal if that place was in the cup. A
 * single player pays with a life ($80:F8C5). Returns when Kirby has landed. */
static RecompReturn BallReturnRun(CpuState *cpu) {
    enum { FOLLOWED_TASK = TASK_WORD_B };        /* of Kirby, see decomp_fall_return.c */

    GUEST_RESUMABLE {
    StaAbs(cpu, 0x9589, RETURN_PLAYER);
    StzAbs(cpu, 0x958c, RETURN_DONE);
    /* The ball is at rest and not drawn. */
    LdxAbs(cpu, 0x958f, RETURN_PLAYER);
    SetAbsX(cpu, 0x9592, PLAYER_POSE, 0);
    SetAbsX(cpu, 0x9598, ACTOR_POSE, 0xffff);
    StzAbsX(cpu, 0x959e, PLAYER_EFFECT);
    StzAbsX(cpu, 0x95a1, PLAYER_VELOCITY_X);
    StzAbsX(cpu, 0x95a4, PLAYER_VELOCITY_Y);
    StzAbsX(cpu, 0x95a7, PLAYER_VELOCITY_Z);
    /* The pictures of the scene are decoded while the camera moves. */
    LdaImm(cpu, 0x95aa, 3);
    JSL_AWAY(0x95ad, AT(BackdropDecodeStart));
    LdaImm(cpu, 0x95b1, 2);
    JSL_AWAY(0x95b4, AT(WaitFrames));
    /* He must not come down in the cup. */
    GUEST_CALL(JslBody(cpu, 0x95b8, ReturnAtCupCheck));
    if (!Bcc(cpu, 0x95bc)) {
        LdxAbs(cpu, 0x95be, RETURN_PLAYER);
        LdaAbs(cpu, 0x95c1, CAMERA_GOAL_X);
        StaAbsX(cpu, 0x95c4, PLAYER_VIEW_X);
        LdaAbs(cpu, 0x95c7, CAMERA_GOAL_Y);
        StaAbsX(cpu, 0x95ca, PLAYER_VIEW_Y);
    }
    do {
        /* Bring the camera there, one step a frame. */
        JSL_AWAY(0x95cd, AT(WaitForFrame));
        LdyAbs(cpu, 0x95d1, RETURN_PLAYER);
        LdaAbsY(cpu, 0x95d4, PLAYER_VIEW_X);
        LdxAbsY(cpu, 0x95d7, PLAYER_VIEW_Y);
        GUEST_CALL(JslGuest(cpu, 0x95da, AT(KdcHleCameraEase)));
        LdaAbs(cpu, 0x95de, CAMERA_ARRIVED);
    } while (Beq(cpu, 0x95e1));
    /* One player: it costs a life. */
    LdaAbs(cpu, 0x95e3, TWO_PLAYER);
    if (!Bne(cpu, 0x95e6)) {
        JSL_AWAY(0x95e8, AT(LifeSpendAtReturn));
    }
    /* Graphics and colors of the scene. */
    LdaImm(cpu, 0x95ec, 0x10);
    JSL_AWAY(0x95ef, AT(GraphicsLoad));
    LdaImm(cpu, 0x95f3, 0x19);
    JSL_AWAY(0x95f6, AT(PaletteLoad));
    SetAbs(cpu, 0x95fa, BALL_OCCLUSION, 3);
    /* The carrier, and Kirby who hangs from it. */
    GUEST_CALL(CreateTask(cpu, 0x9600, TASK_RETURN_CARRIER));
    Tyx(cpu, 0x9607);
    StzAbsX(cpu, 0x9608, TASK_CLONE_NUMBER);
    Phy(cpu, 0x960b);
    GUEST_CALL(CreateTask(cpu, 0x960c, TASK_RETURN_KIRBY));
    Pla(cpu, 0x9613);
    StaAbsY(cpu, 0x9614, FOLLOWED_TASK);
    do {
        /* The scene counts RETURN_DONE up when he has landed. */
        JSL_AWAY(0x9617, AT(WaitForFrame));
        LdaAbs(cpu, 0x961b, RETURN_DONE);
    } while (Beq(cpu, 0x961e));
    /* Show the ball again if he had fallen off. */
    LdxAbs(cpu, 0x9620, RETURN_PLAYER);
    LdaAbsX(cpu, 0x9623, PLAYER_FELL_OUT);
    if (!Beq(cpu, 0x9626)) {
        SetAbsX(cpu, 0x9628, PLAYER_POSE, 0);
        SetAbsX(cpu, 0x962e, ACTOR_POSE, 0);
    }
    StzAbs(cpu, 0x9634, FELL_OUT);
    StzAbsX(cpu, 0x9637, PLAYER_FELL_OUT);
    return JmlBody(cpu, 0x963a, KdcHleAimStatusHide);
    }
}

/* $83:963E: Work out the draw order of the returning ball and store it in the player's
 * words. Used by the tasks of the scene. */
RecompReturn BallReturnOrderSet(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x963e, BallReturnOrderArguments));
    GUEST_CALL(JslGuest(cpu, 0x9641, AT(KdcHleAimObjectOrder)));
    LdxAbs(cpu, 0x9645, RETURN_PLAYER);
    StaAbsX(cpu, 0x9648, PLAYER_PRIORITY);
    StaAbsX(cpu, 0x964b, BALL_BUCKET);
    Tya(cpu, 0x964e);
    StaAbsX(cpu, 0x964f, PLAYER_OCCLUDER_HITS);
    return Rtl(cpu, 0x9652);
}

/* $83:9653: Load the arguments of the draw order: place on the course, height, and X, Y =
 * place on the screen. */
static RecompReturn BallReturnOrderArguments(CpuState *cpu) {
    enum { ORDER_X = 0x40, ORDER_HEIGHT = 0x48 };      /* each a fraction and a whole word */

    LdxAbs(cpu, 0x9653, RETURN_PLAYER);
    LdaAbsX(cpu, 0x9656, PLAYER_Z_FRACTION);
    StaDp(cpu, 0x9659, ORDER_HEIGHT);
    LdaAbsX(cpu, 0x965b, PLAYER_Z_LEVEL);
    StaDp(cpu, 0x965e, ORDER_HEIGHT + 2);
    /* X fraction and cell, Y fraction and cell. */
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbsX(cpu, (uint16_t)(0x9660 + 5 * i), (uint16_t)(PLAYER_X_FRACTION + 4 * i));
        StaDp(cpu, (uint16_t)(0x9663 + 5 * i), (uint16_t)(ORDER_X + 2 * i));
    }
    LdaAbsX(cpu, 0x9674, BALL_SPRITE_Y);
    Tay(cpu, 0x9677);
    LdaAbsX(cpu, 0x9678, BALL_SPRITE_X);
    Tax(cpu, 0x967b);
    return Rts(cpu, 0x967c);
}

const KdcRoutine kdc_ball_return_routines[] = {
    { 0x839589, 3, 0, BallReturnRun, RESUMES(0x95b1, 0x95b8, 0x95d1, 0x95ec, 0x95f3, 0x95fa,
        0x961b) },
    { 0x83963e, 3, 0, BallReturnOrderSet, NULL },
    { 0x839653, 2, 0, BallReturnOrderArguments, NULL },
};
const unsigned kdc_ball_return_routine_count =
    sizeof(kdc_ball_return_routines) / sizeof(kdc_ball_return_routines[0]);

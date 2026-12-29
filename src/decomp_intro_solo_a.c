/* Kirby in the introductions of solo courses 3, 4, 7 and 8: $86:9340-$86:A538.
 *
 * The task of the first Kirby and four of its eight solo scenes. Each is a list of poses,
 * waits and moves in time order. A pose is a picture number, an upload of tiles and a number
 * of frames.
 *
 * docs/course-introduction.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"
#include "decomp_intro_pictures.h"

enum {
    /* Memory and tables. */
    DP_TASK_ENTRY = 0xde, DP_TASK_ENTRY_BANK = 0xe0,
    INTRO_SCENES = 0x93b0,                  /* by COURSE */

    /* Words of the first Kirby. */
    SHADOW_ENDS = TASK_WORD_A, SHOCKS_LEFT = TASK_WORD_D, SPINS_LEFT = TASK_WORD_B,
    ABILITY_ENDS = TASK_WORD_C,             /* IntroAbilityUpdate */
    KIRBY_IS_DIZZY = TASK_WORD_H,           /* his shadow is drawn lower */
    DIZZY_STARS_END = TASK_WORD_H, KEPT_X = TASK_WORD_I,
    RIDE_STATE = TASK_WORD_B,               /* negative: the trail of this star is over */

    /* Words of the tasks that he makes. */
    WHICH_KIRBY = TASK_WORD_A, KIRBY_TASK = TASK_WORD_B, TORNADO_PLAYER = TASK_WORD_B,
    WHISPY_REACTION = TASK_WORD_A, WHISPY_REACTION_DELAY = TASK_WORD_C,
    PARTICLE_TYPE = TASK_WORD_H, PARTICLE_PAUSE = TASK_WORD_D,
    RIDE_STAR = TASK_WORD_B, FROM_STAR_X = TASK_WORD_C, FROM_STAR_Y = TASK_WORD_D,
    FOE_WAS_HIT = TASK_WORD_E,

    /* Values. */
    TASK_TORNADO = 0x21, TASK_STAR_GLITTER = 0xbf, TASK_STAR_TRAIL = 0xc0,
    TASK_UFO_ARRIVAL = 0xc1, TASK_UFO_COLORS = 0xc2, TASK_INTRO_RIDER = 0xc6,
    TASK_INTRO_SHADOW = 0xc7, TASK_INTRO_DROP_SHADOW = 0xc8, TASK_INTRO_WHISPY = 0xce,
    TASK_INTRO_DIZZY_STARS = 0xcf, TASK_INTRO_BULB = 0xd2, TASK_INTRO_DEDEDE = 0xd4,
    SLEEP_LONG = 0x7fff, BALL_ONE_COLOR = 0x82, BALL_COLOR_BYTES = 0xe,
    BALL_ONE_COLORS = 0xc77a,
    BLACK_COLORS = 0xcc26,                  /* all black but for the outline */
    TORNADO_DUST_TILES = 0xb50f,            /* upload list in bank $86 */
    LAYOUTS_LAST_POSE = 0x8d17,             /* with a glint */
    LAYOUTS_CHARACTER = 0x9295, LAYOUTS_SAUCER = 0x94d1, LAYOUTS_LAST_BREATH = 0xb327,
    LAYOUTS_UFO = 0xb341, LAYOUTS_WHISPY = 0xcc1d,
};

/* $86:9340: Task type $C5: the first Kirby. Clears his state and that of the effects, starts
 * his shadow and jumps to the scene of COURSE (0-7 solo, 16-23 two players, the others
 * repeat them). */
static RecompReturn IntroKirbyTask(CpuState *cpu) {
    /* Clear the mover and the words of the task. */
    GUEST_CALL(JslBody(cpu, 0x9340, TaskMotionClear));
    SetAbsY(cpu, 0x9344, SHADOW_ENDS, 0);
    for (unsigned i = 0; i < 4; ++i)
        StaAbsY(cpu, (uint16_t)(0x934a + 3 * i), (uint16_t)(TASK_WORD_D + 128 * i));
    /* No ability, no star and no UFO yet. */
    StaAbs(cpu, 0x9356, STAR_GONE);
    StaAbs(cpu, 0x9359, RESULT_CARDS);
    StaAbs(cpu, 0x935c, PLAYER_MISSES);
    StaAbs(cpu, 0x935f, STAR_FLASH);
    /* Pictures and draw order; the balls' effects are drawn behind. */
    SetAbsY(cpu, 0x9362, TASK_SPRITE_BUCKET, 2);
    SetAbsY(cpu, 0x9368, TASK_LAYOUTS, LAYOUTS_CHARACTER);
    SetTaskDraw(cpu, 0x936e, AT(TaskMotionDrawScreen));
    SetAbs(cpu, 0x937a, PLAYER_OCCLUSION, 2);
    StaAbs(cpu, 0x9380, OTHER_PLAYER_OCCLUSION);
    StaAbs(cpu, 0x9383, LAYOUT_PRIORITY);
    StaAbs(cpu, 0x9386, BALL_OCCLUSION);
    LdaAbsY(cpu, 0x9389, TASK_SPRITE_BUCKET);
    DecA(cpu, 0x938c);
    StaAbs(cpu, 0x938d, BALL_BUCKET);
    /* His shadow follows its own script. */
    LdaImm(cpu, 0x9390, TASK_INTRO_SHADOW);
    GUEST_CALL(JslGuest(cpu, 0x9393, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0x9397, WHICH_KIRBY, 0);
    LdaDp(cpu, 0x939d, DP_TASK);
    StaAbsY(cpu, 0x939f, KIRBY_TASK);
    Tay(cpu, 0x93a2);
    /* One scene per course. */
    LdaAbs(cpu, 0x93a3, COURSE);
    CmpImm(cpu, 0x93a6, 0x20);
    while (Bcs(cpu, 0x93a9)) {}
    AslA(cpu, 0x93ab);
    Tax(cpu, 0x93ac);
    return JmpTableAway(cpu, 0x93ad, INTRO_SCENES);
}

/* $86:9440: Y = Kirby. Solo course 8: King Dedede falls into the scene. Kirby gets a shock,
 * waves, walks to the left and leaps up. */
static RecompReturn IntroSolo8Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    goto scene_start;
    for (;;) {
        /* One shock: a short part that is called and repeats SHOCKS_LEFT times. */
        GUEST_CALL(QueueUpload(cpu, 0x93f0, KIRBY_STANDS_FRONT));
        SLEEP(0x93f7, 3);
        GUEST_CALL(QueueUpload(cpu, 0x93fe, KIRBY_FLATTENED_1));
        SLEEP(0x9405, 1);
        GUEST_CALL(QueueUpload(cpu, 0x940c, KIRBY_FLATTENED_2));
        LdyDp(cpu, 0x9413, DP_TASK);
        SLEEP(0x9415, 9);
        GUEST_CALL(QueueUpload(cpu, 0x941c, KIRBY_FLATTENED_1));
        SLEEP(0x9423, 1);
        LdaAbsY(cpu, 0x942a, SHOCKS_LEFT);
        DecA(cpu, 0x942d);
        StaAbsY(cpu, 0x942e, SHOCKS_LEFT);
        if (!Bpl(cpu, 0x9431)) {
            /* Go back to the caller. */
            LdaAbsY(cpu, 0x9433, TASK_RETURN_PC);
            StaDp(cpu, 0x9436, DP_TASK_ENTRY);
            LdaAbsY(cpu, 0x9438, TASK_RETURN_BANK);
            StaDp(cpu, 0x943b, DP_TASK_ENTRY_BANK);
            return JmlAway(cpu, 0x943d, TASK_ENTRY);
        scene_start:
            /* King Dedede and, behind them, Whispy Woods. */
            LdaImm(cpu, 0x9440, TASK_INTRO_DEDEDE);
            GUEST_CALL(JslGuest(cpu, 0x9443, AT(KdcHleTaskCreateScreen)));
            LdaImm(cpu, 0x9447, TASK_INTRO_WHISPY);
            GUEST_CALL(JslGuest(cpu, 0x944a, AT(KdcHleTaskCreateWorld)));
            SetAbsY(cpu, 0x944e, TASK_SCREEN_X, 0x98);
            SetAbsY(cpu, 0x9454, TASK_SCREEN_Y, 0x77);
            SetAbsY(cpu, 0x945a, WHISPY_REACTION, 1);
            StaAbsY(cpu, 0x9460, WHISPY_REACTION_DELAY);
            SetAbsY(cpu, 0x9463, TASK_LAYOUTS, LAYOUTS_WHISPY);
            LdyDp(cpu, 0x9469, DP_TASK);
            SetAbsY(cpu, 0x946b, TASK_ANIMATION, 0);
            /* Kirby stands and waits. */
            TASK_PLACE(0x9471, 0x60, 0x78);
            GUEST_CALL(QueueUpload(cpu, 0x9478, KIRBY_STANDS_FRONT));
            LdyDp(cpu, 0x947f, DP_TASK);
            SLEEP(0x9481, 35);
            SLEEP(0x9488, 47);
            /* He is startled twice. */
            SetAbsY(cpu, 0x948f, SHOCKS_LEFT, 1);
            SetTaskReturnBehindJump(cpu, 0x9495, IntroSolo8Scene);
            JmpLong(cpu, 0x94a1, BANK_OF(IntroSolo8Scene));
        }
    }
    /* A third time, and this time stars turn around his head. */
case 0x94a5:
    GUEST_CALL(QueueUpload(cpu, 0x94a5, KIRBY_STANDS_FRONT));
    SLEEP(0x94ac, 3);
    GUEST_CALL(QueueUpload(cpu, 0x94b3, KIRBY_FLATTENED_1));
    SLEEP(0x94ba, 1);
    GUEST_CALL(QueueUpload(cpu, 0x94c1, KIRBY_FLATTENED_2));
    LdyDp(cpu, 0x94c8, DP_TASK);
    SLEEP(0x94ca, 11);
    LdxAbsY(cpu, 0x94d1, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x94d4, TASK_SCREEN_Y);
    Tay(cpu, 0x94d7);
    LdaImm(cpu, 0x94d8, TASK_INTRO_DIZZY_STARS);
    GUEST_CALL(JslGuest(cpu, 0x94db, AT(KdcHleTaskCreateScreen)));
    LdaDp(cpu, 0x94df, DP_TASK);
    StaAbsY(cpu, 0x94e1, KIRBY_TASK);
    Tay(cpu, 0x94e4);
    SLEEP(0x94e5, 89);
    /* The stars go away. */
    SetAbsY(cpu, 0x94ec, DIZZY_STARS_END, 1);
    SLEEP(0x94f2, 63);
    /* He looks up twice with wide eyes. */
    GUEST_CALL(QueueUpload(cpu, 0x94f9, KIRBY_STANDS_FRONT));
    LdyDp(cpu, 0x9500, DP_TASK);
    SLEEP(0x9502, 23);
    GUEST_CALL(QueueUpload(cpu, 0x9509, KIRBY_WIDE_EYES));
    SLEEP(0x9510, 3);
    GUEST_CALL(QueueUpload(cpu, 0x9517, KIRBY_STANDS_FRONT));
    SLEEP(0x951e, 7);
    GUEST_CALL(QueueUpload(cpu, 0x9525, KIRBY_WIDE_EYES));
    SLEEP(0x952c, 3);
    GUEST_CALL(QueueUpload(cpu, 0x9533, KIRBY_STANDS_FRONT));
    LdyDp(cpu, 0x953a, DP_TASK);
    SLEEP(0x953c, 23);
    /* He leans to one side and the other. */
    SetAbsY(cpu, 0x9543, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0x9549, KIRBY_JUMP_FRONT_1));
    SLEEP(0x9550, 7);
    LdaAbsY(cpu, 0x9557, TASK_SCREEN_X);
    StaAbsY(cpu, 0x955a, KEPT_X);
    AddImm(cpu, 0x955d, 4);
    StaAbsY(cpu, 0x9561, TASK_SCREEN_X);
    GUEST_CALL(QueueUpload(cpu, 0x9564, KIRBY_JUMP_FRONT_RIGHT_1));
    LdyDp(cpu, 0x956b, DP_TASK);
    SLEEP(0x956d, 15);
    LdaAbsY(cpu, 0x9574, KEPT_X);
    StaAbsY(cpu, 0x9577, TASK_SCREEN_X);
    GUEST_CALL(QueueUpload(cpu, 0x957a, KIRBY_JUMP_FRONT_1));
    SLEEP(0x9581, 3);
    LdaAbsY(cpu, 0x9588, TASK_SCREEN_X);
    SubImm(cpu, 0x958b, 4);
    StaAbsY(cpu, 0x958f, TASK_SCREEN_X);
    SetAbsY(cpu, 0x9592, TASK_ANIMATION, 7);
    GUEST_CALL(QueueUpload(cpu, 0x9598, KIRBY_JUMP_FRONT_RIGHT_1));
    LdyDp(cpu, 0x959f, DP_TASK);
    SLEEP(0x95a1, 31);
    LdaAbsY(cpu, 0x95a8, KEPT_X);
    StaAbsY(cpu, 0x95ab, TASK_SCREEN_X);
    /* He stands straight and looks around. */
    SetAbsY(cpu, 0x95ae, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0x95b4, KIRBY_JUMP_FRONT_1));
    SLEEP(0x95bb, 7);
    SetAbsY(cpu, 0x95c2, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0x95c8, KIRBY_STANDS_FRONT));
    LdyDp(cpu, 0x95cf, DP_TASK);
    SLEEP(0x95d1, 39);
    SetAbsY(cpu, 0x95d8, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0x95de, KIRBY_STANDS_FRONT_RIGHT));
    LdyDp(cpu, 0x95e5, DP_TASK);
    SLEEP(0x95e7, 15);
    SetAbsY(cpu, 0x95ee, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0x95f4, KIRBY_STANDS_FRONT));
    LdyDp(cpu, 0x95fb, DP_TASK);
    SLEEP(0x95fd, 47);
    SetAbsY(cpu, 0x9604, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0x960a, KIRBY_STANDS_FRONT_RIGHT));
    SLEEP(0x9611, 7);
    GUEST_CALL(QueueUpload(cpu, 0x9618, KIRBY_STANDS_RIGHT));
    LdyDp(cpu, 0x961f, DP_TASK);
    SLEEP(0x9621, 47);
    /* He walks to the left. */
    SetAbsY(cpu, 0x9628, TASK_ANIMATION, 0);
    TASK_DRIFT(0x962e, -0x80, 0);
    GUEST_CALL(QueueUpload(cpu, 0x9635, KIRBY_WALKS_LEFT_1));
    SLEEP(0x963c, 7);
    GUEST_CALL(QueueUpload(cpu, 0x9643, KIRBY_WALKS_LEFT_2));
    SLEEP(0x964a, 7);
    GUEST_CALL(QueueUpload(cpu, 0x9651, KIRBY_WALKS_LEFT_3));
    SLEEP(0x9658, 7);
    GUEST_CALL(QueueUpload(cpu, 0x965f, KIRBY_WALKS_LEFT_4));
    SLEEP(0x9666, 7);
    /* He stops and turns around. */
    TASK_DRIFT(0x966d, 0, 0);
    SetAbsY(cpu, 0x9674, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0x967a, KIRBY_STANDS_RIGHT));
    SLEEP(0x9681, 5);
    GUEST_CALL(QueueUpload(cpu, 0x9688, KIRBY_STANDS_FRONT_RIGHT));
    SLEEP(0x968f, 5);
    SetAbsY(cpu, 0x9696, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0x969c, KIRBY_STANDS_FRONT_RIGHT));
    SLEEP(0x96a3, 5);
    /* He winds up and leaps in an arc to the right. */
    SetAbsY(cpu, 0x96aa, TASK_ANIMATION, 0xd);
    GUEST_CALL(QueueUpload(cpu, 0x96b0, KIRBY_TWIRL_RIGHT));
    SLEEP(0x96b7, 5);
    SetAbsY(cpu, 0x96be, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0x96c4, KIRBY_JUMP_RIGHT_1));
    SLEEP(0x96cb, 5);
    TASK_MOVE_PULLED(0x96d2, 0x48, 0, 4, 0, 0xc0, 0x40);
    GUEST_CALL(QueueUpload(cpu, 0x96de, KIRBY_JUMP_RIGHT_6));
    LdyDp(cpu, 0x96e5, DP_TASK);
    SLEEP(0x96e7, 15);
    GUEST_CALL(QueueUpload(cpu, 0x96ee, KIRBY_JUMP_RIGHT_1));
    LdyDp(cpu, 0x96f5, DP_TASK);
    SLEEP(0x96f7, 15);
    /* He lands. */
    TASK_HALT(0x96fe);
    GUEST_CALL(QueueUpload(cpu, 0x9701, KIRBY_JUMP_RIGHT_7));
    SLEEP(0x9708, 5);
    SetAbsY(cpu, 0x970f, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0x9715, KIRBY_STANDS_RIGHT));
    LdyDp(cpu, 0x971c, DP_TASK);
    SLEEP(0x971e, 31);
    /* The last pose, with a glint. The scene is done after it. */
    SetAbsY(cpu, 0x9725, TASK_LAYOUTS, LAYOUTS_LAST_POSE);
    SetAbsY(cpu, 0x972b, TASK_ANIMATION, 0);
    SLEEP(0x9731, 63);
    /* Done; rest for ever. */
    IncAbs(cpu, 0x9738, INTRO_DONE);
    LdyDp(cpu, 0x973b, DP_TASK);
    SetAbsY(cpu, 0x973d, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0x9743, IntroSolo8Scene);
    return Rtl(cpu, 0x974f);
    }
}

/* $86:99E6: Y = Kirby. Makes him a tornado: clears the state of the effects, loads its
 * tiles, sets PLAYER_EFFECT and starts the task that draws it. */
static RecompReturn IntroTornadoStart(CpuState *cpu) {
    /* Player 0 has the effects of the tornado. */
    StzAbs(cpu, 0x99e6, PLAYER_STOPPED);
    StzAbs(cpu, 0x99e9, PLAYER_SINKING);
    StzAbs(cpu, 0x99ec, PLAYER_MISSES);
    StzAbs(cpu, 0x99ef, TURN);
    StzAbs(cpu, 0x99f2, TURN_PLAYER);
    SetAbsY(cpu, 0x99f5, ABILITY_ENDS, 0);
    GUEST_CALL(QueueUpload(cpu, 0x99fb, TORNADO_DUST_TILES));
    SetAbs(cpu, 0x9a02, PLAYER_EFFECT, 5);
    /* The tornado around him. */
    LdaImm(cpu, 0x9a08, TASK_TORNADO);
    GUEST_CALL(JslGuest(cpu, 0x9a0b, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0x9a0f, TORNADO_PLAYER, 0);
    LdyDp(cpu, 0x9a15, DP_TASK);
    return Rts(cpu, 0x9a17);
}

/* $86:9A18: Y = Kirby. Solo course 4 and COURSE 20: Kirby crosses as a tornado, slows down,
 * stops dizzy, takes the ability again and spins in once more. Four spins of different speed
 * are called through TASK_RETURN_PC; SPINS_LEFT = their repeats. */
static RecompReturn IntroSolo4Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    goto scene_start;
    for (;;) {
    fast_spin:
        /* First spin: fast, only the tornado itself. */
        SetAbsY(cpu, 0x9750, TASK_ANIMATION, 0xd);
        GUEST_CALL(QueueUpload(cpu, 0x9756, KIRBY_TORNADO_1));
        SLEEP(0x975d, 1);
        GUEST_CALL(QueueUpload(cpu, 0x9764, KIRBY_TORNADO_2));
        SLEEP(0x976b, 1);
        IncTask(cpu, 0x9772, TASK_ANIMATION);
        SLEEP(0x9776, 1);
        GUEST_CALL(QueueUpload(cpu, 0x977d, KIRBY_TORNADO_1));
        SLEEP(0x9784, 1);
        LdaAbsY(cpu, 0x978b, SPINS_LEFT);
        DecA(cpu, 0x978e);
        StaAbsY(cpu, 0x978f, SPINS_LEFT);
        if (!Bpl(cpu, 0x9792)) {
            /* Go back to the caller. */
            LdaAbsY(cpu, 0x9794, TASK_RETURN_PC);
            StaDp(cpu, 0x9797, DP_TASK_ENTRY);
            LdaAbsY(cpu, 0x9799, TASK_RETURN_BANK);
            StaDp(cpu, 0x979c, DP_TASK_ENTRY_BANK);
            return JmlAway(cpu, 0x979e, TASK_ENTRY);
            for (;;) {
            second_spin:
                /* Second spin: between tornado and Kirby, one frame each. */
                SetAbsY(cpu, 0x97a1, TASK_ANIMATION, 0xd);
                GUEST_CALL(QueueUpload(cpu, 0x97a7, KIRBY_TWIRL_FRONT));
                SLEEP(0x97ae, 0);
                GUEST_CALL(QueueUpload(cpu, 0x97b5, KIRBY_TORNADO_1));
                SLEEP(0x97bc, 0);
                SetAbsY(cpu, 0x97c3, TASK_ANIMATION, 0xe);
                GUEST_CALL(QueueUpload(cpu, 0x97c9, KIRBY_TWIRL_FRONT_RIGHT));
                SLEEP(0x97d0, 0);
                SetAbsY(cpu, 0x97d7, TASK_ANIMATION, 0xd);
                GUEST_CALL(QueueUpload(cpu, 0x97dd, KIRBY_TORNADO_2));
                SLEEP(0x97e4, 0);
                SetAbsY(cpu, 0x97eb, TASK_ANIMATION, 0xe);
                GUEST_CALL(QueueUpload(cpu, 0x97f1, KIRBY_TWIRL_RIGHT));
                SLEEP(0x97f8, 0);
                GUEST_CALL(QueueUpload(cpu, 0x97ff, KIRBY_TORNADO_2));
                SLEEP(0x9806, 0);
                GUEST_CALL(QueueUpload(cpu, 0x980d, KIRBY_TWIRL_BACK_RIGHT));
                SLEEP(0x9814, 0);
                GUEST_CALL(QueueUpload(cpu, 0x981b, KIRBY_TORNADO_1));
                SLEEP(0x9822, 0);
                SetAbsY(cpu, 0x9829, TASK_ANIMATION, 0xd);
                GUEST_CALL(QueueUpload(cpu, 0x982f, KIRBY_TWIRL_BACK));
                SLEEP(0x9836, 0);
                GUEST_CALL(QueueUpload(cpu, 0x983d, KIRBY_TORNADO_1));
                SLEEP(0x9844, 0);
                GUEST_CALL(QueueUpload(cpu, 0x984b, KIRBY_TWIRL_BACK_RIGHT));
                SLEEP(0x9852, 0);
                GUEST_CALL(QueueUpload(cpu, 0x9859, KIRBY_TORNADO_2));
                SLEEP(0x9860, 0);
                GUEST_CALL(QueueUpload(cpu, 0x9867, KIRBY_TWIRL_RIGHT));
                SLEEP(0x986e, 0);
                SetAbsY(cpu, 0x9875, TASK_ANIMATION, 0xe);
                GUEST_CALL(QueueUpload(cpu, 0x987b, KIRBY_TORNADO_2));
                SLEEP(0x9882, 0);
                SetAbsY(cpu, 0x9889, TASK_ANIMATION, 0xd);
                GUEST_CALL(QueueUpload(cpu, 0x988f, KIRBY_TWIRL_FRONT_RIGHT));
                SLEEP(0x9896, 0);
                SetAbsY(cpu, 0x989d, TASK_ANIMATION, 0xe);
                GUEST_CALL(QueueUpload(cpu, 0x98a3, KIRBY_TORNADO_1));
                SLEEP(0x98aa, 0);
                LdaAbsY(cpu, 0x98b1, SPINS_LEFT);
                DecA(cpu, 0x98b4);
                StaAbsY(cpu, 0x98b5, SPINS_LEFT);
                if (!Bmi(cpu, 0x98b8)) {
                    JmpAbs(cpu, 0x98ba);
                    continue;
                }
                /* Go back to the caller. */
                LdaAbsY(cpu, 0x98bd, TASK_RETURN_PC);
                StaDp(cpu, 0x98c0, DP_TASK_ENTRY);
                LdaAbsY(cpu, 0x98c2, TASK_RETURN_BANK);
                StaDp(cpu, 0x98c5, DP_TASK_ENTRY_BANK);
                return JmlAway(cpu, 0x98c7, TASK_ENTRY);
                for (;;) {
                third_spin:
                    /* Third spin: Kirby turns, two frames for each side. */
                    SetAbsY(cpu, 0x98ca, TASK_ANIMATION, 0xd);
                    GUEST_CALL(QueueUpload(cpu, 0x98d0, KIRBY_TWIRL_FRONT));
                    SLEEP(0x98d7, 1);
                    SetAbsY(cpu, 0x98de, TASK_ANIMATION, 0xe);
                    GUEST_CALL(QueueUpload(cpu, 0x98e4, KIRBY_TWIRL_FRONT_RIGHT));
                    SLEEP(0x98eb, 1);
                    GUEST_CALL(QueueUpload(cpu, 0x98f2, KIRBY_TWIRL_RIGHT));
                    SLEEP(0x98f9, 1);
                    GUEST_CALL(QueueUpload(cpu, 0x9900, KIRBY_TWIRL_BACK_RIGHT));
                    SLEEP(0x9907, 1);
                    SetAbsY(cpu, 0x990e, TASK_ANIMATION, 0xd);
                    GUEST_CALL(QueueUpload(cpu, 0x9914, KIRBY_TWIRL_BACK));
                    SLEEP(0x991b, 1);
                    GUEST_CALL(QueueUpload(cpu, 0x9922, KIRBY_TWIRL_BACK_RIGHT));
                    SLEEP(0x9929, 1);
                    GUEST_CALL(QueueUpload(cpu, 0x9930, KIRBY_TWIRL_RIGHT));
                    SLEEP(0x9937, 1);
                    GUEST_CALL(QueueUpload(cpu, 0x993e, KIRBY_TWIRL_FRONT_RIGHT));
                    SLEEP(0x9945, 1);
                    LdaAbsY(cpu, 0x994c, SPINS_LEFT);
                    DecA(cpu, 0x994f);
                    StaAbsY(cpu, 0x9950, SPINS_LEFT);
                    if (Bmi(cpu, 0x9953)) break;
                    JmpAbs(cpu, 0x9955);
                }
                /* Go back to the caller. */
                LdaAbsY(cpu, 0x9958, TASK_RETURN_PC);
                StaDp(cpu, 0x995b, DP_TASK_ENTRY);
                LdaAbsY(cpu, 0x995d, TASK_RETURN_BANK);
                StaDp(cpu, 0x9960, DP_TASK_ENTRY_BANK);
                return JmlAway(cpu, 0x9962, TASK_ENTRY);
            last_spin:
                /* Fourth spin: one slow turn that comes to a stop. */
                SetAbsY(cpu, 0x9965, TASK_ANIMATION, 0xd);
                GUEST_CALL(QueueUpload(cpu, 0x996b, KIRBY_TWIRL_FRONT));
                SLEEP(0x9972, 3);
                SetAbsY(cpu, 0x9979, TASK_ANIMATION, 0xe);
                GUEST_CALL(QueueUpload(cpu, 0x997f, KIRBY_TWIRL_FRONT_RIGHT));
                SLEEP(0x9986, 3);
                GUEST_CALL(QueueUpload(cpu, 0x998d, KIRBY_TWIRL_RIGHT));
                SLEEP(0x9994, 5);
                GUEST_CALL(QueueUpload(cpu, 0x999b, KIRBY_TWIRL_BACK_RIGHT));
                SLEEP(0x99a2, 5);
                SetAbsY(cpu, 0x99a9, TASK_ANIMATION, 0xd);
                GUEST_CALL(QueueUpload(cpu, 0x99af, KIRBY_TWIRL_BACK));
                SLEEP(0x99b6, 7);
                GUEST_CALL(QueueUpload(cpu, 0x99bd, KIRBY_TWIRL_BACK_RIGHT));
                SLEEP(0x99c4, 7);
                GUEST_CALL(QueueUpload(cpu, 0x99cb, KIRBY_TWIRL_RIGHT));
                SLEEP(0x99d2, 9);
                /* Go back to the caller. */
                LdaAbsY(cpu, 0x99d9, TASK_RETURN_PC);
                StaDp(cpu, 0x99dc, DP_TASK_ENTRY);
                LdaAbsY(cpu, 0x99de, TASK_RETURN_BANK);
                StaDp(cpu, 0x99e1, DP_TASK_ENTRY_BANK);
                return JmlAway(cpu, 0x99e3, TASK_ENTRY);
            scene_start:
                /* He comes in as a tornado; the update routine tells the effects where he
                 * is. */
                GUEST_CALL(JsrBody(cpu, 0x9a18, IntroTornadoStart));
                SetTaskUpdate(cpu, 0x9a1b, AT(IntroAbilityUpdate));
                /* Whispy Woods stands behind. */
                LdaImm(cpu, 0x9a27, TASK_INTRO_WHISPY);
                GUEST_CALL(JslGuest(cpu, 0x9a2a, AT(KdcHleTaskCreateWorld)));
                SetAbsY(cpu, 0x9a2e, TASK_SCREEN_X, 0x98);
                SetAbsY(cpu, 0x9a34, TASK_SCREEN_Y, 0x77);
                SetAbsY(cpu, 0x9a3a, WHISPY_REACTION, 1);
                StaAbsY(cpu, 0x9a40, WHISPY_REACTION_DELAY);
                SetAbsY(cpu, 0x9a43, TASK_LAYOUTS, LAYOUTS_WHISPY);
                LdyDp(cpu, 0x9a49, DP_TASK);
                /* From the right edge to the left. */
                TASK_PLACE(0x9a4b, 0xf8, 0x78);
                TASK_DRIFT(0x9a52, -0x180, 0);
                SetAbsY(cpu, 0x9a59, SPINS_LEFT, 4);
                SetTaskReturnBehindJump(cpu, 0x9a5f, IntroSolo4Scene);
                JmpLong(cpu, 0x9a6b, BANK_OF(IntroSolo4Scene));
                goto fast_spin;
                /* He turns with a wide curve and slows down. */
            case 0x9a6f:
                TASK_DRIFT(0x9a6f, 0, 0);
                TASK_MOVE(0x9a76, 0x80, 0x100, 1, -2);
                SetAbsY(cpu, 0x9a7f, SPINS_LEFT, 1);
                SetTaskReturnBehindJump(cpu, 0x9a85, IntroSolo4Scene);
                JmpLong(cpu, 0x9a91, BANK_OF(IntroSolo4Scene));
            }
            /* Slower and slower spins. */
        case 0x9a95:
            SetAbsY(cpu, 0x9a95, SPINS_LEFT, 0);
            SetTaskReturnBehindJump(cpu, 0x9a9b, IntroSolo4Scene);
            JmpLong(cpu, 0x9aa7, BANK_OF(IntroSolo4Scene));
            goto third_spin;
        case 0x9aab:
            SetTaskReturnBehindJump(cpu, 0x9aab, IntroSolo4Scene);
            JmpLong(cpu, 0x9ab7, BANK_OF(IntroSolo4Scene));
            goto last_spin;
            /* He stands; the ability is over. */
        case 0x9abb:
            GUEST_CALL(QueueUpload(cpu, 0x9abb, KIRBY_TWIRL_FRONT_RIGHT));
            SLEEP(0x9ac2, 10);
            TASK_HALT(0x9ac9);
            SetAbsY(cpu, 0x9acc, ABILITY_ENDS, 1);
            GUEST_CALL(QueueUpload(cpu, 0x9ad2, KIRBY_TWIRL_FRONT));
            LdyDp(cpu, 0x9ad9, DP_TASK);
            SLEEP(0x9adb, 31);
            /* He sits down, tired, and breathes. */
            SetAbsY(cpu, 0x9ae2, TASK_ANIMATION, 0);
            GUEST_CALL(QueueUpload(cpu, 0x9ae8, KIRBY_STANDS_FRONT));
            SLEEP(0x9aef, 7);
            GUEST_CALL(QueueUpload(cpu, 0x9af6, KIRBY_TIRED_1));
            SLEEP(0x9afd, 7);
            GUEST_CALL(QueueUpload(cpu, 0x9b04, KIRBY_TIRED_2));
            SLEEP(0x9b0b, 5);
            GUEST_CALL(QueueUpload(cpu, 0x9b12, KIRBY_TIRED_3));
            LdyDp(cpu, 0x9b19, DP_TASK);
            SLEEP(0x9b1b, 27);
            GUEST_CALL(QueueUpload(cpu, 0x9b22, KIRBY_TIRED_2));
            SLEEP(0x9b29, 5);
            GUEST_CALL(QueueUpload(cpu, 0x9b30, KIRBY_TIRED_1));
            LdyDp(cpu, 0x9b37, DP_TASK);
            SLEEP(0x9b39, 31);
            GUEST_CALL(QueueUpload(cpu, 0x9b40, KIRBY_TIRED_2));
            SLEEP(0x9b47, 5);
            GUEST_CALL(QueueUpload(cpu, 0x9b4e, KIRBY_TIRED_3));
            LdyDp(cpu, 0x9b55, DP_TASK);
            SLEEP(0x9b57, 15);
            GUEST_CALL(QueueUpload(cpu, 0x9b5e, KIRBY_TIRED_2));
            SLEEP(0x9b65, 5);
            GUEST_CALL(QueueUpload(cpu, 0x9b6c, KIRBY_TIRED_1));
            SLEEP(0x9b73, 7);
            /* He gets up and looks around. */
            SetAbsY(cpu, 0x9b7a, TASK_ANIMATION, 0);
            GUEST_CALL(QueueUpload(cpu, 0x9b80, KIRBY_STANDS_FRONT));
            SLEEP(0x9b87, 7);
            SetAbsY(cpu, 0x9b8e, TASK_ANIMATION, 1);
            GUEST_CALL(QueueUpload(cpu, 0x9b94, KIRBY_STANDS_FRONT_RIGHT));
            SLEEP(0x9b9b, 5);
            GUEST_CALL(QueueUpload(cpu, 0x9ba2, KIRBY_STANDS_RIGHT));
            LdyDp(cpu, 0x9ba9, DP_TASK);
            SLEEP(0x9bab, 15);
            /* A star: he takes the ability again. His colors flash black. */
            LdaImm(cpu, 0x9bb2, 0);
            GUEST_CALL(JsrBody(cpu, 0x9bb5, IntroAbilityStart));
            SLEEP(0x9bb8, 3);
            GUEST_CALL(CopyPalette(cpu, 0x9bbf, BALL_COLOR_BYTES, BLACK_COLORS, BALL_ONE_COLOR));
            LdyDp(cpu, 0x9bcc, DP_TASK);
            SLEEP(0x9bce, 3);
            GUEST_CALL(CopyPalette(cpu, 0x9bd5, BALL_COLOR_BYTES, BALL_ONE_COLORS, BALL_ONE_COLOR));
            LdyDp(cpu, 0x9be2, DP_TASK);
            SLEEP(0x9be4, 3);
            GUEST_CALL(CopyPalette(cpu, 0x9beb, BALL_COLOR_BYTES, BLACK_COLORS, BALL_ONE_COLOR));
            LdyDp(cpu, 0x9bf8, DP_TASK);
            SLEEP(0x9bfa, 3);
            /* The tornado and the round Kirby in turn. */
            SetAbsY(cpu, 0x9c01, TASK_ANIMATION, 0xd);
            GUEST_CALL(QueueUpload(cpu, 0x9c07, KIRBY_TORNADO_1));
            SLEEP(0x9c0e, 3);
            SetAbsY(cpu, 0x9c15, TASK_ANIMATION, 0);
            GUEST_CALL(QueueUpload(cpu, 0x9c1b, KIRBY_BALL));
            SLEEP(0x9c22, 3);
            SetAbsY(cpu, 0x9c29, TASK_ANIMATION, 0xd);
            GUEST_CALL(QueueUpload(cpu, 0x9c2f, KIRBY_TORNADO_1));
            SLEEP(0x9c36, 3);
            SetAbsY(cpu, 0x9c3d, TASK_ANIMATION, 0);
            GUEST_CALL(QueueUpload(cpu, 0x9c43, KIRBY_BALL));
            SLEEP(0x9c4a, 3);
            SetAbsY(cpu, 0x9c51, TASK_ANIMATION, 0xd);
            GUEST_CALL(QueueUpload(cpu, 0x9c57, KIRBY_TORNADO_1));
            SLEEP(0x9c5e, 3);
            /* More flashes until the colors are back. */
            GUEST_CALL(CopyPalette(cpu, 0x9c65, BALL_COLOR_BYTES, BALL_ONE_COLORS, BALL_ONE_COLOR));
            LdyDp(cpu, 0x9c72, DP_TASK);
            SLEEP(0x9c74, 3);
            GUEST_CALL(CopyPalette(cpu, 0x9c7b, BALL_COLOR_BYTES, BLACK_COLORS, BALL_ONE_COLOR));
            LdyDp(cpu, 0x9c88, DP_TASK);
            SLEEP(0x9c8a, 3);
            GUEST_CALL(CopyPalette(cpu, 0x9c91, BALL_COLOR_BYTES, BALL_ONE_COLORS, BALL_ONE_COLOR));
            LdyDp(cpu, 0x9c9e, DP_TASK);
            SLEEP(0x9ca0, 3);
            /* He is a tornado again and leaves to the left. */
            GUEST_CALL(JsrBody(cpu, 0x9ca7, IntroTornadoStart));
            TASK_DRIFT(0x9caa, -0x180, 0);
            SetAbsY(cpu, 0x9cb1, SPINS_LEFT, 5);
            SetTaskReturnBehindJump(cpu, 0x9cb7, IntroSolo4Scene);
            JmpLong(cpu, 0x9cc3, BANK_OF(IntroSolo4Scene));
            continue;
            /* A big curve upwards; it goes on in the next call. */
        case 0x9cc7:
            TASK_DRIFT(0x9cc7, 0, 0);
            TASK_MOVE(0x9cce, 0x80, -0x130, 1, 0);
            SetAbsY(cpu, 0x9cd7, SPINS_LEFT, 0xd);
            SetTaskReturnBehindJump(cpu, 0x9cdd, IntroSolo4Scene);
            JmpLong(cpu, 0x9ce9, BANK_OF(IntroSolo4Scene));
            continue;
            /* The curve ends to the right, slowing down. */
        case 0x9ced:
            TASK_MOVE(0x9ced, 0, -0x130, 1, -2);
            SetAbsY(cpu, 0x9cf6, SPINS_LEFT, 1);
            SetTaskReturnBehindJump(cpu, 0x9cfc, IntroSolo4Scene);
            JmpLong(cpu, 0x9d08, BANK_OF(IntroSolo4Scene));
        }
    }
    /* He goes in front of everything and slows down. */
case 0x9d0c:
    SetAbsY(cpu, 0x9d0c, TASK_SPRITE_BUCKET, 5);
    SetAbs(cpu, 0x9d12, BALL_BUCKET, 4);
    SetAbsY(cpu, 0x9d18, SPINS_LEFT, 1);
    SetTaskReturnBehindJump(cpu, 0x9d1e, IntroSolo4Scene);
    JmpLong(cpu, 0x9d2a, BANK_OF(IntroSolo4Scene));
    goto second_spin;
    /* The last turns. */
case 0x9d2e:
    SetAbsY(cpu, 0x9d2e, SPINS_LEFT, 1);
    SetTaskReturnBehindJump(cpu, 0x9d34, IntroSolo4Scene);
    JmpLong(cpu, 0x9d40, BANK_OF(IntroSolo4Scene));
    goto third_spin;
case 0x9d44:
    SetTaskReturnBehindJump(cpu, 0x9d44, IntroSolo4Scene);
    JmpLong(cpu, 0x9d50, BANK_OF(IntroSolo4Scene));
    goto last_spin;
    /* The ability is over; the shadow goes lower. */
case 0x9d54:
    TASK_HALT(0x9d54);
    SetAbsY(cpu, 0x9d57, ABILITY_ENDS, 1);
    GUEST_CALL(QueueUpload(cpu, 0x9d5d, KIRBY_TWIRL_FRONT_RIGHT));
    SLEEP(0x9d64, 9);
    GUEST_CALL(QueueUpload(cpu, 0x9d6b, KIRBY_TWIRL_FRONT));
    SLEEP(0x9d72, 3);
    SetAbsY(cpu, 0x9d79, KIRBY_IS_DIZZY, 1);
    /* He is dizzy: wide eyes, and tips over. */
    LdaAbsY(cpu, 0x9d7f, TASK_SCREEN_Y);
    SubImm(cpu, 0x9d82, 6);
    StaAbsY(cpu, 0x9d86, TASK_SCREEN_Y);
    SetAbsY(cpu, 0x9d89, TASK_LAYOUTS, LAYOUTS_LAST_BREATH);
    SetAbsY(cpu, 0x9d8f, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0x9d95, KIRBY_WIDE_EYES));
    LdyDp(cpu, 0x9d9c, DP_TASK);
    SLEEP(0x9d9e, 47);
    LdaAbsY(cpu, 0x9da5, TASK_SCREEN_X);
    AddImm(cpu, 0x9da8, 8);
    StaAbsY(cpu, 0x9dac, TASK_SCREEN_X);
    GUEST_CALL(QueueUpload(cpu, 0x9daf, KIRBY_DIZZY_TILTED));
    SLEEP(0x9db6, 7);
    LdaAbsY(cpu, 0x9dbd, TASK_SCREEN_X);
    AddImm(cpu, 0x9dc0, 8);
    StaAbsY(cpu, 0x9dc4, TASK_SCREEN_X);
    GUEST_CALL(QueueUpload(cpu, 0x9dc7, KIRBY_DIZZY_SIDEWAYS));
    LdyDp(cpu, 0x9dce, DP_TASK);
    SLEEP(0x9dd0, 95);
    /* Done; rest for ever. */
    IncAbs(cpu, 0x9dd7, INTRO_DONE);
    LdyDp(cpu, 0x9dda, DP_TASK);
    SetAbsY(cpu, 0x9ddc, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0x9de2, IntroSolo4Scene);
    return Rtl(cpu, 0x9dee);
    }
}

/* $86:9DEF: Y = Kirby. Solo course 7: Kirby hops on a foe, which becomes the cup, and falls
 * in. He comes back as a UFO that flies through the scene while he falls out of it. */
static RecompReturn IntroSolo7Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Whispy Woods stands behind. */
    LdaImm(cpu, 0x9def, TASK_INTRO_WHISPY);
    GUEST_CALL(JslGuest(cpu, 0x9df2, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0x9df6, TASK_SCREEN_X, 0x78);
    SetAbsY(cpu, 0x9dfc, TASK_SCREEN_Y, 0x64);
    SetAbsY(cpu, 0x9e02, WHISPY_REACTION, 1);
    StaAbsY(cpu, 0x9e08, WHISPY_REACTION_DELAY);
    SetAbsY(cpu, 0x9e0b, TASK_LAYOUTS, LAYOUTS_WHISPY);
    LdyDp(cpu, 0x9e11, DP_TASK);
    SetAbsY(cpu, 0x9e13, TASK_ANIMATION, 1);
    /* Kirby stands at the bottom and looks around. */
    TASK_PLACE(0x9e19, 0x78, 0x88);
    GUEST_CALL(QueueUpload(cpu, 0x9e20, KIRBY_STANDS_RIGHT));
    LdyDp(cpu, 0x9e27, DP_TASK);
    SLEEP(0x9e29, 31);
    SetAbsY(cpu, 0x9e30, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0x9e36, KIRBY_STANDS_BACK_RIGHT));
    SLEEP(0x9e3d, 3);
    GUEST_CALL(QueueUpload(cpu, 0x9e44, KIRBY_STANDS_BACK));
    SLEEP(0x9e4b, 3);
    SetAbsY(cpu, 0x9e52, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0x9e58, KIRBY_STANDS_BACK_RIGHT));
    SLEEP(0x9e5f, 5);
    SetAbsY(cpu, 0x9e66, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0x9e6c, KIRBY_STANDS_RIGHT));
    LdyDp(cpu, 0x9e73, DP_TASK);
    SLEEP(0x9e75, 15);
    SetAbsY(cpu, 0x9e7c, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0x9e82, KIRBY_STANDS_BACK_RIGHT));
    SLEEP(0x9e89, 5);
    SetAbsY(cpu, 0x9e90, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0x9e96, KIRBY_STANDS_BACK));
    SLEEP(0x9e9d, 5);
    GUEST_CALL(QueueUpload(cpu, 0x9ea4, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0x9eab, DP_TASK);
    SLEEP(0x9ead, 31);
    GUEST_CALL(QueueUpload(cpu, 0x9eb4, KIRBY_STANDS_BACK));
    SLEEP(0x9ebb, 3);
    SetAbsY(cpu, 0x9ec2, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0x9ec8, KIRBY_STANDS_BACK_RIGHT));
    SLEEP(0x9ecf, 3);
    SetAbsY(cpu, 0x9ed6, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0x9edc, KIRBY_STANDS_RIGHT));
    LdyDp(cpu, 0x9ee3, DP_TASK);
    SLEEP(0x9ee5, 15);
    /* First hop, onto the foe. */
    TASK_MOVE_PULLED(0x9eec, 0x30, 0, 3, 0, 0xc0, 0x19);
    GUEST_CALL(QueueUpload(cpu, 0x9ef8, KIRBY_BALL));
    LdyDp(cpu, 0x9eff, DP_TASK);
    SLEEP(0x9f01, 59);
    /* He sinks one step; the foe is hit and becomes the cup. */
    TASK_DRIFT(0x9f08, 0, 1);
    SLEEP(0x9f0f, 0);
    LdxAbs(cpu, 0x9f16, FOE_OBJECTS);
    SetAbsX(cpu, 0x9f19, FOE_WAS_HIT, 1);
    StaAbs(cpu, 0x9f1f, CUP_OPEN);
    /* Squashed and thrown back up. */
    TASK_HALT(0x9f22);
    GUEST_CALL(QueueUpload(cpu, 0x9f25, KIRBY_BALL_SQUASHED));
    SLEEP(0x9f2c, 5);
    GUEST_CALL(QueueUpload(cpu, 0x9f33, KIRBY_BALL));
    SLEEP(0x9f3a, 0);
    TASK_DRIFT(0x9f41, 0, -4);
    SLEEP(0x9f48, 1);
    /* Second hop. */
    TASK_MOVE_PULLED(0x9f4f, 0x4c, 0, 3, 0, 0xc0, 0x17);
    GUEST_CALL(QueueUpload(cpu, 0x9f5b, KIRBY_BALL));
    LdyDp(cpu, 0x9f62, DP_TASK);
    SLEEP(0x9f64, 67);
    TASK_HALT(0x9f6b);
    GUEST_CALL(QueueUpload(cpu, 0x9f6e, KIRBY_BALL_SQUASHED));
    SLEEP(0x9f75, 4);
    GUEST_CALL(QueueUpload(cpu, 0x9f7c, KIRBY_BALL));
    SLEEP(0x9f83, 0);
    /* Third hop, and a short one. */
    TASK_MOVE_PULLED(0x9f8a, 0x4c, 0, 2, 0, 0xc0, 0x11);
    GUEST_CALL(QueueUpload(cpu, 0x9f96, KIRBY_BALL));
    LdyDp(cpu, 0x9f9d, DP_TASK);
    SLEEP(0x9f9f, 59);
    TASK_DRIFT(0x9fa6, 0, 2);
    SLEEP(0x9fad, 1);
    TASK_HALT(0x9fb4);
    GUEST_CALL(QueueUpload(cpu, 0x9fb7, KIRBY_BALL_SQUASHED));
    SLEEP(0x9fbe, 4);
    GUEST_CALL(QueueUpload(cpu, 0x9fc5, KIRBY_BALL));
    SLEEP(0x9fcc, 0);
    TASK_DRIFT(0x9fd3, 0, -2);
    SLEEP(0x9fda, 1);
    /* The last hop, into the cup. The shadow ends and he goes behind the rim. */
    TASK_MOVE_PULLED(0x9fe1, 0x4f, 0, 2, 0, 0xc0, 0x17);
    GUEST_CALL(QueueUpload(cpu, 0x9fed, KIRBY_BALL));
    LdyDp(cpu, 0x9ff4, DP_TASK);
    SLEEP(0x9ff6, 43);
    SetAbsY(cpu, 0x9ffd, SHADOW_ENDS, 1);
    SetAbsY(cpu, 0xa003, TASK_SPRITE_BUCKET, 8);
    SLEEP(0xa009, 11);
    /* The cup is closed; an empty scene. */
    StzAbs(cpu, 0xa010, CUP_OPEN);
    TASK_HALT(0xa013);
    SLEEP(0xa016, 79);
    /* The UFO will come out of the cup: its colors flicker. */
    TASK_PLACE(0xa01d, 0x38, 0x90);
    TASK_DRIFT(0xa024, 0, 0);
    StzAbs(cpu, 0xa02b, PLAYER_SINKING);
    GUEST_CALL(CreateTask(cpu, 0xa02e, TASK_UFO_COLORS));
    LdyDp(cpu, 0xa035, DP_TASK);
    GUEST_CALL(QueueUpload(cpu, 0xa037, KIRBY_IN_UFO));
    LdyDp(cpu, 0xa03e, DP_TASK);
    /* First only his head shows in it. */
    SetAbsY(cpu, 0xa040, TASK_SPRITE_BUCKET, 8);
    SetAbsY(cpu, 0xa046, TASK_LAYOUTS, LAYOUTS_UFO);
    SetAbsY(cpu, 0xa04c, TASK_ANIMATION, 0);
    SLEEP(0xa052, 23);
    SetAbsY(cpu, 0xa059, TASK_ANIMATION, 0);
    SLEEP(0xa05f, 3);
    /* The light under the UFO. */
    LdaAbsY(cpu, 0xa066, TASK_SCREEN_X);
    Tax(cpu, 0xa069);
    LdaAbsY(cpu, 0xa06a, TASK_SCREEN_Y);
    Tay(cpu, 0xa06d);
    LdaImm(cpu, 0xa06e, TASK_UFO_ARRIVAL);
    GUEST_CALL(JslGuest(cpu, 0xa071, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xa075, TASK_CLONE_NUMBER, 0);
    LdyDp(cpu, 0xa07b, DP_TASK);
    /* It shoots up and stops. */
    TASK_DRIFT(0xa07d, 0, -0x400);
    IncTask(cpu, 0xa084, TASK_ANIMATION);
    SLEEP(0xa088, 5);
    /* It is in front from here. */
    SetAbs(cpu, 0xa08f, RESULT_CARDS, 1);
    SetAbsY(cpu, 0xa095, TASK_SPRITE_BUCKET, 2);
    TASK_HALT(0xa09b);
    TASK_DRIFT(0xa09e, 0, 0);
    /* The UFO opens. */
    IncTask(cpu, 0xa0a5, TASK_ANIMATION);
    SLEEP(0xa0a9, 1);
    IncTask(cpu, 0xa0b0, TASK_ANIMATION);
    SLEEP(0xa0b4, 1);
    /* Kirby's face becomes a task of its own, so that he can fall out. */
    LdxAbsY(cpu, 0xa0bb, TASK_SCREEN_X);
    LdaAbsY(cpu, 0xa0be, TASK_SCREEN_Y);
    Tay(cpu, 0xa0c1);
    LdaImm(cpu, 0xa0c2, TASK_INTRO_RIDER);
    GUEST_CALL(JslGuest(cpu, 0xa0c5, AT(KdcHleTaskCreateScreen)));
    LdaDp(cpu, 0xa0c9, DP_TASK);
    StaAbsY(cpu, 0xa0cb, RIDE_STAR);
    Tay(cpu, 0xa0ce);
    /* The empty saucer and Kirby in it, in turn. */
    GUEST_CALL(QueueUpload(cpu, 0xa0cf, SAUCER_AND_FACE_TILES));
    LdyDp(cpu, 0xa0d6, DP_TASK);
    SetAbsY(cpu, 0xa0d8, TASK_LAYOUTS, LAYOUTS_SAUCER);
    SetAbsY(cpu, 0xa0de, TASK_ANIMATION, 0);
    SLEEP(0xa0e4, 3);
    GUEST_CALL(QueueUpload(cpu, 0xa0eb, KIRBY_IN_UFO));
    LdyDp(cpu, 0xa0f2, DP_TASK);
    SetAbsY(cpu, 0xa0f4, TASK_LAYOUTS, LAYOUTS_UFO);
    SetAbsY(cpu, 0xa0fa, TASK_ANIMATION, 4);
    SLEEP(0xa100, 3);
    GUEST_CALL(QueueUpload(cpu, 0xa107, SAUCER_AND_FACE_TILES));
    LdyDp(cpu, 0xa10e, DP_TASK);
    SetAbsY(cpu, 0xa110, TASK_LAYOUTS, LAYOUTS_SAUCER);
    SetAbsY(cpu, 0xa116, TASK_ANIMATION, 0);
    SLEEP(0xa11c, 49);
    /* The trail of stars behind it. */
    StzAbs(cpu, 0xa123, HOLE_WINNER);
    LdaImm(cpu, 0xa126, TASK_STAR_TRAIL);
    GUEST_CALL(JslGuest(cpu, 0xa129, AT(KdcHleTaskCreateScreen)));
    LdaDp(cpu, 0xa12d, DP_TASK);
    StaAbsY(cpu, 0xa12f, RIDE_STAR);
    SetAbsY(cpu, 0xa132, PARTICLE_TYPE, TASK_STAR_GLITTER);
    SetAbsY(cpu, 0xa138, PARTICLE_PAUSE, 3);
    LdyDp(cpu, 0xa13e, DP_TASK);
    /* It leaves upwards. */
    TASK_MOVE_PULLED(0xa140, 0x40, 0, 0, 0x20, 0, 0);
    SLEEP(0xa14c, 91);
    /* A shadow at the bottom of the scene. */
    SetAbsY(cpu, 0xa153, SHADOW_ENDS, 0);
    LdaImm(cpu, 0xa159, TASK_INTRO_DROP_SHADOW);
    GUEST_CALL(JslGuest(cpu, 0xa15c, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xa160, TASK_SCREEN_Y, 0x8b);
    SetAbsY(cpu, 0xa166, WHICH_KIRBY, 0);
    LdaDp(cpu, 0xa16c, DP_TASK);
    StaAbsY(cpu, 0xa16e, KIRBY_TASK);
    Tay(cpu, 0xa171);
    /* It comes back from the upper left and flies in an arc over the scene. */
    TASK_PLACE(0xa172, 0, 0x4e);
    TASK_MOVE_PULLED(0xa179, 0xe0, 0, 4, 0, 0x40, 0x11);
    SLEEP(0xa185, 87);
    /* It is gone: end the trail and the shadow. */
    SetAbs(cpu, 0xa18c, STAR_GONE, 1);
    SetAbsY(cpu, 0xa192, RIDE_STATE, 0xffff);
    TASK_HALT(0xa198);
    SetAbsY(cpu, 0xa19b, TASK_ANIMATION, 0xffff);
    SLEEP(0xa1a1, 77);
    /* Done. */
    IncAbs(cpu, 0xa1a8, INTRO_DONE);
    StzAbs(cpu, 0xa1ab, STAR_GONE);
    LdyDp(cpu, 0xa1ae, DP_TASK);
    return JmlBody(cpu, 0xa1b0, KdcHleTaskFree);
    }
}

/* $86:A1B4: Y = rider (task type $C6 in solo course 7). Kirby's face in the UFO: it follows
 * the UFO, then drops out, spins to the ground, sits up dizzy and is picked up again. */
static RecompReturn IntroUfoRider(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Follow the UFO. */
    SetAbsY(cpu, 0xa1b4, FROM_STAR_X, 0);
    StaAbsY(cpu, 0xa1ba, FROM_STAR_Y);
    SetTaskDraw(cpu, 0xa1bd, AT(TaskMotionDrawScreen));
    SetAbsY(cpu, 0xa1c9, TASK_SPRITE_BUCKET, 2);
    SetAbsY(cpu, 0xa1cf, TASK_LAYOUTS, LAYOUTS_CHARACTER);
    SetAbsY(cpu, 0xa1d5, TASK_ANIMATION, 0x26);
    /* Blink with it. */
    SLEEP(0xa1db, 3);
    SetAbsY(cpu, 0xa1e2, TASK_ANIMATION, 0xffff);
    SLEEP(0xa1e8, 3);
    SetAbsY(cpu, 0xa1ef, TASK_ANIMATION, 0x26);
    /* Copy its place for 70 frames. */
    SetTaskUpdate(cpu, 0xa1f5, AT(StarRideFollow));
    SLEEP(0xa201, 69);
    /* Now he falls out. His shadow waits below. */
    SetAbsY(cpu, 0xa208, TASK_CALLBACK_PC, 0);
    SetAbsY(cpu, 0xa20e, SHADOW_ENDS, 0);
    LdaImm(cpu, 0xa214, TASK_INTRO_DROP_SHADOW);
    GUEST_CALL(JslGuest(cpu, 0xa217, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0xa21b, TASK_SCREEN_Y, 0x88);
    SetAbsY(cpu, 0xa221, WHICH_KIRBY, 0);
    LdaDp(cpu, 0xa227, DP_TASK);
    StaAbsY(cpu, 0xa229, KIRBY_TASK);
    Tay(cpu, 0xa22c);
    /* The fall, in an arc; he spins with dizzy eyes. */
    TASK_MOVE_PULLED(0xa22d, 0x38, 0, 2, 0, 0xc0, 0x10);
    for (;;) {
        SetAbsY(cpu, 0xa239, TASK_ANIMATION, 0x29);
        SLEEP(0xa23f, 3);
        SetAbsY(cpu, 0xa246, TASK_ANIMATION, 0x2a);
        SLEEP(0xa24c, 3);
        LdaAbsY(cpu, 0xa253, TASK_LOOPS_A);
        if (!Bne(cpu, 0xa256)) SetAbsY(cpu, 0xa258, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0xa25e, TASK_LOOPS_A);
        if (Beq(cpu, 0xa262)) break;
        JmpAbs(cpu, 0xa264);
    }
    /* He hits the ground. */
    TASK_HALT(0xa267);
    SetAbsY(cpu, 0xa26a, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xa270, KIRBY_BALL_SQUASHED));
    SLEEP(0xa277, 3);
    /* He sits up. */
    SetAbsY(cpu, 0xa27e, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xa284, KIRBY_JUMP_FRONT_7));
    SLEEP(0xa28b, 0);
    /* Wide eyes. */
    GUEST_CALL(QueueUpload(cpu, 0xa292, KIRBY_WIDE_EYES));
    LdyDp(cpu, 0xa299, DP_TASK);
    SetAbsY(cpu, 0xa29b, TASK_LAYOUTS, LAYOUTS_LAST_BREATH);
    SetAbsY(cpu, 0xa2a1, TASK_ANIMATION, 0);
    SLEEP(0xa2a7, 14);
    /* The UFO takes him again: he follows it from here, and his shadow ends. */
    GUEST_CALL(QueueUpload(cpu, 0xa2ae, SAUCER_TILES));
    LdyDp(cpu, 0xa2b5, DP_TASK);
    SetAbsY(cpu, 0xa2b7, SHADOW_ENDS, 1);
    SetAbsY(cpu, 0xa2bd, TASK_LAYOUTS, LAYOUTS_CHARACTER);
    SetAbsY(cpu, 0xa2c3, TASK_ANIMATION, 0x26);
    SetTaskUpdate(cpu, 0xa2c9, AT(StarRideFollow));
    LdyDp(cpu, 0xa2d5, DP_TASK);
    SetAbsY(cpu, 0xa2d7, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0xa2dd, IntroUfoRider);
    return Rtl(cpu, 0xa2e9);
    }
}

/* $86:A2EA: Y = Kirby. Solo course 3: Kirby walks in, sees the small thing in the air,
 * watches it until it has gone, jumps after it and hops three times. */
static RecompReturn IntroSolo3Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Whispy Woods stands behind. */
    LdaImm(cpu, 0xa2ea, TASK_INTRO_WHISPY);
    GUEST_CALL(JslGuest(cpu, 0xa2ed, AT(KdcHleTaskCreateWorld)));
    SetAbsY(cpu, 0xa2f1, TASK_SCREEN_X, 0x78);
    SetAbsY(cpu, 0xa2f7, TASK_SCREEN_Y, 0x67);
    SetAbsY(cpu, 0xa2fd, WHISPY_REACTION, 1);
    StaAbsY(cpu, 0xa303, WHISPY_REACTION_DELAY);
    SetAbsY(cpu, 0xa306, TASK_LAYOUTS, LAYOUTS_WHISPY);
    LdyDp(cpu, 0xa30c, DP_TASK);
    SetAbsY(cpu, 0xa30e, TASK_ANIMATION, 0);
    /* Kirby walks in from the right. */
    TASK_PLACE(0xa314, 0xc8, 0x88);
    GUEST_CALL(QueueUpload(cpu, 0xa31b, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xa322, DP_TASK);
    SLEEP(0xa324, 15);
    TASK_MOVE(0xa32b, 0x74, 0, 1, 0);
    for (;;) {
        /* Six pictures of a walk, three times. */
        GUEST_CALL(QueueUpload(cpu, 0xa334, KIRBY_WALKS_AWAY_1));
        SLEEP(0xa33b, 3);
        GUEST_CALL(QueueUpload(cpu, 0xa342, KIRBY_WALKS_AWAY_2));
        SLEEP(0xa349, 3);
        GUEST_CALL(QueueUpload(cpu, 0xa350, KIRBY_WALKS_AWAY_3));
        SLEEP(0xa357, 3);
        GUEST_CALL(QueueUpload(cpu, 0xa35e, KIRBY_WALKS_AWAY_4));
        SLEEP(0xa365, 3);
        GUEST_CALL(QueueUpload(cpu, 0xa36c, KIRBY_WALKS_AWAY_5));
        SLEEP(0xa373, 3);
        GUEST_CALL(QueueUpload(cpu, 0xa37a, KIRBY_WALKS_AWAY_6));
        SLEEP(0xa381, 3);
        LdaAbsY(cpu, 0xa388, TASK_LOOPS_A);
        if (!Bne(cpu, 0xa38b)) SetAbsY(cpu, 0xa38d, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xa393, TASK_LOOPS_A);
        if (Beq(cpu, 0xa397)) break;
        JmpAbs(cpu, 0xa399);
    }
    /* He stops and looks. */
    TASK_HALT(0xa39c);
    GUEST_CALL(QueueUpload(cpu, 0xa39f, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xa3a6, DP_TASK);
    SLEEP(0xa3a8, 31);
    /* Some steps back. */
    TASK_MOVE(0xa3af, 0xf4, 0, 1, 0);
    GUEST_CALL(QueueUpload(cpu, 0xa3b8, KIRBY_WALKS_AWAY_6));
    SLEEP(0xa3bf, 3);
    GUEST_CALL(QueueUpload(cpu, 0xa3c6, KIRBY_WALKS_AWAY_5));
    SLEEP(0xa3cd, 3);
    GUEST_CALL(QueueUpload(cpu, 0xa3d4, KIRBY_WALKS_AWAY_4));
    SLEEP(0xa3db, 3);
    TASK_HALT(0xa3e2);
    GUEST_CALL(QueueUpload(cpu, 0xa3e5, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xa3ec, DP_TASK);
    SLEEP(0xa3ee, 15);
    /* He looks around and turns. */
    GUEST_CALL(QueueUpload(cpu, 0xa3f5, KIRBY_STANDS_BACK));
    SLEEP(0xa3fc, 5);
    SetAbsY(cpu, 0xa403, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xa409, KIRBY_STANDS_BACK_RIGHT));
    LdyDp(cpu, 0xa410, DP_TASK);
    SLEEP(0xa412, 31);
    SetAbsY(cpu, 0xa419, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xa41f, KIRBY_STANDS_RIGHT));
    SLEEP(0xa426, 5);
    GUEST_CALL(QueueUpload(cpu, 0xa42d, KIRBY_STANDS_FRONT_RIGHT));
    LdyDp(cpu, 0xa434, DP_TASK);
    SLEEP(0xa436, 15);
    /* A run-up. */
    TASK_MOVE(0xa43d, 0xf4, 0, 2, 0);
    GUEST_CALL(QueueUpload(cpu, 0xa446, KIRBY_BALL));
    LdyDp(cpu, 0xa44d, DP_TASK);
    SLEEP(0xa44f, 27);
    SLEEP(0xa456, 1);
    /* He stops; the small thing appears in the air. */
    TASK_HALT(0xa45d);
    GUEST_CALL(QueueUpload(cpu, 0xa460, KIRBY_STANDS_BACK_RIGHT));
    SLEEP(0xa467, 7);
    LdaImm(cpu, 0xa46e, TASK_INTRO_BULB);
    GUEST_CALL(JslGuest(cpu, 0xa471, AT(KdcHleTaskCreateScreen)));
    LdyDp(cpu, 0xa475, DP_TASK);
    /* He watches it until it is gone. */
    SLEEP(0xa477, 223);
    /* He jumps up in a curve, behind the others. */
    TASK_MOVE(0xa47e, 0x50, 0x140, 2, 0);
    SetAbsY(cpu, 0xa487, TASK_SPRITE_BUCKET, 5);
    GUEST_CALL(QueueUpload(cpu, 0xa48d, KIRBY_BALL));
    LdyDp(cpu, 0xa494, DP_TASK);
    SLEEP(0xa496, 75);
    /* He is back on the ground. */
    TASK_HALT(0xa49d);
    SetAbsY(cpu, 0xa4a0, TASK_SPRITE_BUCKET, 2);
    GUEST_CALL(QueueUpload(cpu, 0xa4a6, KIRBY_STANDS_FRONT));
    LdyDp(cpu, 0xa4ad, DP_TASK);
    SLEEP(0xa4af, 25);
    for (;;) {
        /* Three happy hops. */
        TASK_MOVE(0xa4b6, 0x40, 0, 4, -0x84);
        SetAbsY(cpu, 0xa4bf, TASK_ANIMATION, 6);
        GUEST_CALL(QueueUpload(cpu, 0xa4c5, KIRBY_JUMP_FRONT_1));
        SLEEP(0xa4cc, 7);
        GUEST_CALL(QueueUpload(cpu, 0xa4d3, KIRBY_JUMP_FRONT_6));
        SLEEP(0xa4da, 7);
        TASK_HALT(0xa4e1);
        GUEST_CALL(QueueUpload(cpu, 0xa4e4, KIRBY_JUMP_FRONT_7));
        SLEEP(0xa4eb, 5);
        SetAbsY(cpu, 0xa4f2, TASK_ANIMATION, 0);
        GUEST_CALL(QueueUpload(cpu, 0xa4f8, KIRBY_STANDS_FRONT));
        SLEEP(0xa4ff, 7);
        LdaAbsY(cpu, 0xa506, TASK_LOOPS_A);
        if (!Bne(cpu, 0xa509)) SetAbsY(cpu, 0xa50b, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xa511, TASK_LOOPS_A);
        if (Beq(cpu, 0xa515)) break;
        JmpAbs(cpu, 0xa517);
    }
    /* Done after a pause; rest for ever. */
    SLEEP(0xa51a, 95);
    IncAbs(cpu, 0xa521, INTRO_DONE);
    LdyDp(cpu, 0xa524, DP_TASK);
    SetAbsY(cpu, 0xa526, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0xa52c, IntroSolo3Scene);
    return Rtl(cpu, 0xa538);
    }
}

const KdcRoutine kdc_intro_solo_a_routines[] = {
    { 0x869340, 0, 0, IntroKirbyTask, NULL },
    { 0x869440, 3, 0, IntroSolo8Scene, RESUMES(0x93fe, 0x940c, 0x941c, 0x942a, 0x9488, 0x948f,
        0x94a5, 0x94b3, 0x94c1, 0x94d1, 0x94ec, 0x94f9, 0x9509, 0x9517, 0x9525, 0x9533, 0x9543,
        0x9557, 0x9574, 0x9588, 0x95a8, 0x95c2, 0x95d8, 0x95ee, 0x9604, 0x9618, 0x9628, 0x9643,
        0x9651, 0x965f, 0x966d, 0x9688, 0x9696, 0x96aa, 0x96be, 0x96d2, 0x96ee, 0x96fe, 0x970f,
        0x9725, 0x9738) },
    { 0x8699e6, 2, 0, IntroTornadoStart, NULL },
    { 0x869a18, 3, 0, IntroSolo4Scene, RESUMES(0x9764, 0x9772, 0x977d, 0x978b, 0x97b5, 0x97c3,
        0x97d7, 0x97eb, 0x97ff, 0x980d, 0x981b, 0x9829, 0x983d, 0x984b, 0x9859, 0x9867, 0x9875,
        0x9889, 0x989d, 0x98b1, 0x98de, 0x98f2, 0x9900, 0x990e, 0x9922, 0x9930, 0x993e, 0x994c,
        0x9979, 0x998d, 0x999b, 0x99a9, 0x99bd, 0x99cb, 0x99d9, 0x9a6f, 0x9a95, 0x9aab, 0x9abb,
        0x9ac9, 0x9ae2, 0x9af6, 0x9b04, 0x9b12, 0x9b22, 0x9b30, 0x9b40, 0x9b4e, 0x9b5e, 0x9b6c,
        0x9b7a, 0x9b8e, 0x9ba2, 0x9bb2, 0x9bbf, 0x9bd5, 0x9beb, 0x9c01, 0x9c15, 0x9c29, 0x9c3d,
        0x9c51, 0x9c65, 0x9c7b, 0x9c91, 0x9ca7, 0x9cc7, 0x9ced, 0x9d0c, 0x9d2e, 0x9d44, 0x9d54,
        0x9d6b, 0x9d79, 0x9da5, 0x9dbd, 0x9dd7) },
    { 0x869def, 3, 0, IntroSolo7Scene, RESUMES(0x9e30, 0x9e44, 0x9e52, 0x9e66, 0x9e7c, 0x9e90,
        0x9ea4, 0x9eb4, 0x9ec2, 0x9ed6, 0x9eec, 0x9f08, 0x9f16, 0x9f33, 0x9f41, 0x9f4f, 0x9f6b,
        0x9f7c, 0x9f8a, 0x9fa6, 0x9fb4, 0x9fc5, 0x9fd3, 0x9fe1, 0x9ffd, 0xa010, 0xa01d, 0xa059,
        0xa066, 0xa08f, 0xa0b0, 0xa0bb, 0xa0eb, 0xa107, 0xa123, 0xa153, 0xa18c, 0xa1a8) },
    { 0x86a1b4, 3, 0, IntroUfoRider, RESUMES(0xa1e2, 0xa1ef, 0xa208, 0xa246, 0xa253, 0xa27e,
        0xa292, 0xa2ae) },
    { 0x86a2ea, 3, 0, IntroSolo3Scene, RESUMES(0xa32b, 0xa342, 0xa350, 0xa35e, 0xa36c, 0xa37a,
        0xa388, 0xa3af, 0xa3c6, 0xa3d4, 0xa3e2, 0xa3f5, 0xa403, 0xa419, 0xa42d, 0xa43d, 0xa456,
        0xa45d, 0xa46e, 0xa47e, 0xa49d, 0xa4b6, 0xa4d3, 0xa4e1, 0xa4f2, 0xa506, 0xa521) },
};
const unsigned kdc_intro_solo_a_routine_count =
    sizeof(kdc_intro_solo_a_routines) / sizeof(kdc_intro_solo_a_routines[0]);

/* Where the ball and its shadow are drawn, when a shot is over, and the star at an edge,
 * $81:A121-$81:A618.
 *
 * ShotRun (src/decomp_shot.c) calls these routines for each ball in every step, after the
 * physics. They work on the live ball record that the player-state copy has loaded. $81:A4C6
 * projects a course position to a screen position. The results go to the sprite records of
 * the ball ($091E, $093E, $0B7E, $0B1E) and of its shadow four bytes behind them (names in
 * _B), which the end of the sprite path draws.
 *
 * The unit also holds the direction in which the waiting ball looks, and the places where
 * maintained C hands a wait or an endless loop back to the interpreter.
 *
 * docs/ball-picture.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"
#include "haptic_points.h"

enum {
    /* Memory and tables. */
    EDGE_STAR_PICTURES = 0x81a3ad, EDGE_STAR_BUCKETS = 0x81a3b2, EDGE_STAR_X_CELLS = 0x81a3b5,
    EDGE_STAR_X_FRACTIONS = 0x81a3b6, EDGE_STAR_Y_CELLS = 0x81a3b7,
    EDGE_STAR_Y_FRACTIONS = 0x81a3b8,
    IDLE_STAGES = 0xa2b4, NOTHING_STAGES = 0xa2c8,       /* code by SHOT_STARTED */

    /* Direct page: the course position to project, the screen point to test for occluders. */
    PLACE_X_FRACTION = 0x40, PLACE_X_CELL = 0x42, PLACE_Y_FRACTION = 0x44,
    PLACE_Y_CELL = 0x46, PLACE_Z_FRACTION = 0x48, PLACE_Z_LEVEL = 0x4a,
    DP_POINT_X = 0x48, DP_POINT_Y = 0x4a, DP_BUCKET = 0x4c,

    /* Values. */
    SOUND_EDGE = 7, EFFECT_UFO = 0xa, SLOW_FRAMES_TO_STOP = 0x1e, SOUND_FELL = 0x32,
    FALL_FRAMES_BATTLE = 0x3c, TASK_EDGE_STAR = 0x46, SONG_UFO_FELL = 0x8f, SONG_FELL = 0x90,
    FALL_STARTS = 0xf0, DEGREES = 0x168, FALL_DEPTH = 0xffe8,
};

static RecompReturn BallOrderArguments(CpuState *cpu);
static RecompReturn BallShadowKeep(CpuState *cpu);
static RecompReturn BallProject(CpuState *cpu);
static RecompReturn BallShadowProject(CpuState *cpu);

/* $81:9595: An endless loop: the surface number of the floor under the ball is outside the
 * jump table at $81:9583. */
static RecompReturn BallSurfaceTrap(CpuState *cpu) {
    return Halt(cpu, 0x9595);
}

/* $81:9748: An endless loop like BallSurfaceTrap, behind the second jump of the floor code. */
static RecompReturn BallCellTrap(CpuState *cpu) {
    return Halt(cpu, 0x9748);
}

/* $81:A121: Project the live ball and write the place, layer and drawing order of its
 * sprite. A ball that fell off the course keeps falling until it is 24 levels down or its
 * time is up; then the shot of this ball is over. In the final battle it waits 60 frames
 * instead. */
RecompReturn BallPictureUpdate(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xa121, BallProject));
    GUEST_CALL(JslGuest(cpu, 0xa125, AT(KdcHleFloorCameraGoalFromWorld)));
    LdaAbs(cpu, 0xa129, FELL_OUT);
    AndImm(cpu, 0xa12c, 1);
    if (!Bne(cpu, 0xa12f)) {
        JmpAbs(cpu, 0xa131);
    } else {
        /* It fell off the course. In the final battle: a sound, then 60 frames until the
         * ball counts as stopped. */
        LdaAbs(cpu, 0xa134, FINAL_BATTLE);
        if (!Beq(cpu, 0xa137)) {
            LdaAbs(cpu, 0xa139, FALL_TIME);
            CmpImm(cpu, 0xa13c, FALL_STARTS);
            if (!Beq(cpu, 0xa13f)) {
                DecAbs(cpu, 0xa141, FALL_TIME);
                if (!Bne(cpu, 0xa144)) SetAbs(cpu, 0xa146, STOPPED, 1);
                JmpAbs(cpu, 0xa14c);
                goto write_sprite;
            }
            KDC_HAPTIC(cpu, KDC_HAPTIC_OOB_FALL);
            SetAbs(cpu, 0xa14f, FALL_TIME, FALL_FRAMES_BATTLE);
            LdaImm(cpu, 0xa155, SOUND_FELL);
            return JmlBody(cpu, 0xa158, KdcHleSoundEffectPlay);
        }
        /* The first frame of the fall. The ball on turn plays a tune and thaws frozen water;
         * the other only makes a sound. */
        LdxAbs(cpu, 0xa15c, LIVE_PLAYER);
        LdaAbsX(cpu, 0xa15f, FALL_TIME);
        CmpImm(cpu, 0xa162, FALL_STARTS);
        if (!Bne(cpu, 0xa165)) {
            KDC_HAPTIC(cpu, KDC_HAPTIC_OOB_FALL);   /* the music below can wait a frame */
            CpxAbs(cpu, 0xa167, TURN_PLAYER);
            if (!Bne(cpu, 0xa16a)) {
                LdaAbs(cpu, 0xa16c, WATER_FROZEN);
                if (!Beq(cpu, 0xa16f)) {
                    GUEST_CALL(JslBody(cpu, 0xa171, IceMelts));
                }
                LdaImm(cpu, 0xa175, SONG_FELL);
                LdxAbs(cpu, 0xa178, ACTIVE_EFFECT);
                CpxImm(cpu, 0xa17b, EFFECT_UFO);
                if (!Bne(cpu, 0xa17e)) LdaImm(cpu, 0xa180, SONG_UFO_FELL);
                GUEST_CALL(JslGuest(cpu, 0xa183, AT(KdcHleMusicPlay)));
                Bra(cpu, 0xa187);
            } else {
                GUEST_CALL(PlaySound(cpu, 0xa189, SOUND_FELL));
            }
            SetAbs(cpu, 0xa190, FELL_OUT, 1);
        }
        /* Fall until the time is up or the ball is 24 levels below the course. */
        LdxAbs(cpu, 0xa196, LIVE_PLAYER);
        LdaAbsX(cpu, 0xa199, FALL_TIME);
        if (!Beq(cpu, 0xa19c)) {
            DecAbsX(cpu, 0xa19e, FALL_TIME);
            LdaAbs(cpu, 0xa1a1, Z_LEVEL);
            CmpImm(cpu, 0xa1a4, FALL_DEPTH);
            if (Bcs(cpu, 0xa1a7)) goto write_sprite;
        }
        /* The fall is over. The mark $F0 makes the next one start with its tune. */
        SetAbsX(cpu, 0xa1a9, FALL_TIME, FALL_STARTS);
        SetAbs(cpu, 0xa1af, STOPPED, 1);
        JmpAbs(cpu, 0xa1b5);
        return Rtl(cpu, 0xa23d);
    }
    /* Still on the course. */
    LdaAbs(cpu, 0xa1b8, FINAL_BATTLE);
    if (!Beq(cpu, 0xa1bb)) SetAbs(cpu, 0xa1bd, FALL_TIME, FALL_STARTS);
    GUEST_CALL(JslBody(cpu, 0xa1c3, CameraFollowBall));
    GUEST_CALL(JslBody(cpu, 0xa1c7, BallPictureKeepOld));
    /* In the cup and at rest: no sprite. */
    LdaAbs(cpu, 0xa1cb, SINKING);
    if (!Beq(cpu, 0xa1ce)) {
        LdaAbs(cpu, 0xa1d0, VELOCITY_X);
        OraAbs(cpu, 0xa1d3, VELOCITY_Y);
        OraAbs(cpu, 0xa1d6, VELOCITY_Z);
        if (!Bne(cpu, 0xa1d9)) {
            LdxAbs(cpu, 0xa1db, LIVE_PLAYER);
            SetAbs(cpu, 0xa1de, BALL_LAYER, 0xffff);
            Bra(cpu, 0xa1e4);
        }
    } else {
        /* Find the ball's place in the drawing order among the objects near it, then behind
         * scenery that covers it. */
        LdaAbs(cpu, 0xa1e6, BEHIND_TERRAIN);
        if (!Bne(cpu, 0xa1e9)) {
            GUEST_CALL(JsrBody(cpu, 0xa1eb, BallOrderArguments));
            GUEST_CALL(JslGuest(cpu, 0xa1ee, AT(KdcHleAimObjectOrder)));
            StaAbs(cpu, 0xa1f2, BALL_PRIORITY);
            StaDp(cpu, 0xa1f5, DP_BUCKET);
            LdxAbs(cpu, 0xa1f7, LIVE_PLAYER);
            Tya(cpu, 0xa1fa);
            StaAbsX(cpu, 0xa1fb, PLAYER_OCCLUDER_HITS);
            LdaAbs(cpu, 0xa1fe, BALL_PICTURE_X);
            StaDp(cpu, 0xa201, DP_POINT_X);
            LdaAbs(cpu, 0xa203, COURSE_PIXEL_HEIGHT);
            SubAbs(cpu, 0xa206, BALL_PICTURE_Y);
            StaDp(cpu, 0xa20a, DP_POINT_Y);
            GUEST_CALL(JslGuest(cpu, 0xa20c, AT(KdcHleOccluderBucket)));
            if (!Bcc(cpu, 0xa210)) {
                StaAbs(cpu, 0xa212, BALL_PRIORITY);
                LdxAbs(cpu, 0xa215, LIVE_PLAYER);
                LdaAbs(cpu, 0xa218, OCCLUDER_HIT_COUNT);
                StaAbsX(cpu, 0xa21b, PLAYER_OCCLUDER_HITS);
            }
        }
    }
write_sprite:
    /* Write the sprite. The picture's Y axis points up, that of the screen down. */
    LdxAbs(cpu, 0xa21e, LIVE_PLAYER);
    LdaAbs(cpu, 0xa221, BALL_PICTURE_X);
    StaAbsX(cpu, 0xa224, BALL_SPRITE_X);
    LdaAbs(cpu, 0xa227, COURSE_PIXEL_HEIGHT);
    SubAbs(cpu, 0xa22a, BALL_PICTURE_Y);
    StaAbsX(cpu, 0xa22e, BALL_SPRITE_Y);
    LdaAbs(cpu, 0xa231, BALL_LAYER);
    StaAbsX(cpu, 0xa234, ACTOR_POSE);
    LdaAbs(cpu, 0xa237, BALL_PRIORITY);
    StaAbsX(cpu, 0xa23a, BALL_BUCKET);
    return Rtl(cpu, 0xa23d);
}

/* $81:A23E: Write the sprite of the live ball's shadow: the shape of the floor under the
 * ball, at the place of that floor. No shadow while the ball falls off the course, sinks, is
 * in the cup, or is over floor level 0. */
RecompReturn BallShadowUpdate(CpuState *cpu) {
    /* Cases without a shadow. */
    LdxAbs(cpu, 0xa23e, LIVE_PLAYER);
    LdaAbs(cpu, 0xa241, FELL_OUT);
    AndImm(cpu, 0xa244, 1);
    if (!Bne(cpu, 0xa247)) {
        LdaAbs(cpu, 0xa249, SINKING);
        if (!Bne(cpu, 0xa24c)) {
            LdaAbs(cpu, 0xa24e, CUP_DEPTH);
            if (!Bne(cpu, 0xa251)) {
                LdaAbs(cpu, 0xa253, FLOOR_LEVEL);
                OraAbs(cpu, 0xa256, FLOOR_FRACTION);
                if (Bne(cpu, 0xa259)) goto cast_shadow;
            }
        }
    }
    /* Hide the shadow. */
    SetAbsX(cpu, 0xa25b, SHADOW_SHAPE, 0xffff);
    Bra(cpu, 0xa261);
    LdaAbsX(cpu, 0xa2a0, SHADOW_SHAPE);
    StaAbsX(cpu, 0xa2a3, SPRITE_FRAME_B);
    return Rtl(cpu, 0xa2a6);
cast_shadow:
    /* The shadow lies on the slope of the floor. Under open water that is the bed. */
    LdaAbs(cpu, 0xa263, SURFACE);
    LdyAbs(cpu, 0xa266, WATER_FROZEN);
    if (!Bne(cpu, 0xa269)) {
        LdyAbs(cpu, 0xa26b, FLOOR_STATE);
        if (!Beq(cpu, 0xa26e)) LdaAbs(cpu, 0xa270, BED_SURFACE);
    }
    AndImm(cpu, 0xa273, 0xff);
    StaAbsX(cpu, 0xa276, SHADOW_SHAPE);
    /* Project the floor below the ball and write the sprite. */
    SetAbs(cpu, 0xa279, SHADOW_PRIORITY, 6);
    GUEST_CALL(JslBody(cpu, 0xa27f, BallShadowProject));
    GUEST_CALL(JslBody(cpu, 0xa283, BallShadowKeep));
    LdxAbs(cpu, 0xa287, LIVE_PLAYER);
    LdaAbs(cpu, 0xa28a, WORLD_X);
    StaAbsX(cpu, 0xa28d, SPRITE_X_B);
    LdaAbs(cpu, 0xa290, COURSE_PIXEL_HEIGHT);
    SubAbs(cpu, 0xa293, WORLD_Y);
    StaAbsX(cpu, 0xa297, SPRITE_Y_B);
    LdaAbs(cpu, 0xa29a, SHADOW_PRIORITY);
    StaAbsX(cpu, 0xa29d, SHADOW_BUCKET);
    LdaAbsX(cpu, 0xa2a0, SHADOW_SHAPE);
    StaAbsX(cpu, 0xa2a3, SPRITE_FRAME_B);
    return Rtl(cpu, 0xa2a6);
}

/* $81:A2A7: Jump through a table by the stage of the shot, 0-2; halts above that. All three
 * entries are the RTL at $81:A2BA. Nothing is known to call it. */
static RecompReturn BallShotStageIdle(CpuState *cpu) {
    LdaAbs(cpu, 0xa2a7, SHOT_STARTED);
    CmpImm(cpu, 0xa2aa, 3);
    while (Bcs(cpu, 0xa2ad)) {}
    AslA(cpu, 0xa2af);
    Tax(cpu, 0xa2b0);
    return JmpTableAway(cpu, 0xa2b1, IDLE_STAGES);
}

/* $81:A2BA: The three entries of that table: nothing to do. */
static RecompReturn BallShotStageIdleEnd(CpuState *cpu) {
    return Rtl(cpu, 0xa2ba);
}

/* $81:A2BB: Jump through a table by the stage of the shot, 0-2. All three entries are an
 * RTS, and no caller is known: left over. */
static RecompReturn BallShotStageNothing(CpuState *cpu) {
    LdaAbs(cpu, 0xa2bb, SHOT_STARTED);
    CmpImm(cpu, 0xa2be, 3);
    while (Bcs(cpu, 0xa2c1)) {}
    AslA(cpu, 0xa2c3);
    Tax(cpu, 0xa2c4);
    return JmpTableAway(cpu, 0xa2c5, NOTHING_STAGES);
}

/* $81:A2CE: The return that all entries of BallShotStageNothing's table point at. */
static RecompReturn BallShotStageDone(CpuState *cpu) {
    return Rtl(cpu, 0xa2ce);
}

/* $81:A2CF: Load the arguments of the drawing-order search at $82:E26B: the ball's course
 * position at PLACE, and X and Y = the place of its sprite in the frame before. */
static RecompReturn BallOrderArguments(CpuState *cpu) {
    LdaAbs(cpu, 0xa2cf, Z_FRACTION);
    StaDp(cpu, 0xa2d2, PLACE_Z_FRACTION);
    LdaAbs(cpu, 0xa2d4, Z_LEVEL);
    StaDp(cpu, 0xa2d7, PLACE_Z_LEVEL);
    LdaAbs(cpu, 0xa2d9, LIVE_PLAYER);
    AddImm(cpu, 0xa2dc, 0);
    Tax(cpu, 0xa2e0);
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbs(cpu, (uint16_t)(0xa2e1 + 5 * i), (uint16_t)(X_FRACTION + 2 * i));
        StaDp(cpu, (uint16_t)(0xa2e4 + 5 * i), (uint16_t)(PLACE_X_FRACTION + 2 * i));
    }
    LdaAbsX(cpu, 0xa2f5, BALL_SPRITE_Y);
    Tay(cpu, 0xa2f8);
    LdaAbsX(cpu, 0xa2f9, BALL_SPRITE_X);
    Tax(cpu, 0xa2fc);
    return Rts(cpu, 0xa2fd);
}

/* $81:A406: If the ball touched a fence or edge in this step, show a star (task type $46) at
 * that edge of its cell with a sound, and clear the contact. EDGE_SIDE is the edge, negative
 * for none; FENCE_RESPONSE chooses the picture and the place. */
RecompReturn BallEdgeStar(CpuState *cpu) {
    goto entry;
    for (;;) {
        /* Nothing to do without a contact. */
        LdaAbs(cpu, 0xa2fe, EDGE_SIDE);
        if (!Bpl(cpu, 0xa301)) return Rtl(cpu, 0xa303);
        /* The middle of the star: the ball's cell and the height of the block above its
         * floor. */
        LdaAbs(cpu, 0xa304, X_CELL);
        StaDp(cpu, 0xa307, PLACE_X_CELL);
        LdaAbs(cpu, 0xa309, Y_CELL);
        StaDp(cpu, 0xa30c, PLACE_Y_CELL);
        LdaAbs(cpu, 0xa30e, ELEVATION);
        IncA(cpu, 0xa311);
        LdaWordTable(cpu, 0xa312, ELEVATION_LEVELS);
        StaDp(cpu, 0xa318, PLACE_Z_LEVEL);
        LdaLongX(cpu, 0xa31a, ELEVATION_FRACTIONS);
        StaDp(cpu, 0xa31e, PLACE_Z_FRACTION);
        /* Entry of the offset table: 20 bytes per edge, one per response, four bytes each. A
         * cell part is signed. */
        LdaAbs(cpu, 0xa320, EDGE_SIDE);
        OraImm(cpu, 0xa323, 0x1400);
        StaLong(cpu, 0xa326, WRMPYA);
        LdaAbs(cpu, 0xa32a, FENCE_RESPONSE);
        AslA(cpu, 0xa32d);
        AslA(cpu, 0xa32e);
        AddLong(cpu, 0xa32f, RDMPYL);
        Tax(cpu, 0xa334);
        LdaLongX(cpu, 0xa335, EDGE_STAR_X_CELLS);
        AndImm(cpu, 0xa339, 0xff00);
        OraImm(cpu, 0xa33c, 0xff);
        if (!Bmi(cpu, 0xa33f)) {
            Xba(cpu, 0xa341);
            AndImm(cpu, 0xa342, 0xff);
        }
        AddDp(cpu, 0xa345, PLACE_X_CELL);
        StaDp(cpu, 0xa348, PLACE_X_CELL);
        LdaLongX(cpu, 0xa34a, EDGE_STAR_X_FRACTIONS);
        AndImm(cpu, 0xa34e, 0xff00);
        StaDp(cpu, 0xa351, PLACE_X_FRACTION);
        LdaLongX(cpu, 0xa353, EDGE_STAR_Y_CELLS);
        AndImm(cpu, 0xa357, 0xff00);
        OraImm(cpu, 0xa35a, 0xff);
        if (!Bmi(cpu, 0xa35d)) {
            Xba(cpu, 0xa35f);
            AndImm(cpu, 0xa360, 0xff);
        }
        AddDp(cpu, 0xa363, PLACE_Y_CELL);
        StaDp(cpu, 0xa366, PLACE_Y_CELL);
        /* Project the point and create the star there. */
        LdaLongX(cpu, 0xa368, EDGE_STAR_Y_FRACTIONS);
        AndImm(cpu, 0xa36c, 0xff00);
        StaDp(cpu, 0xa36f, PLACE_Y_FRACTION);
        GUEST_CALL(JslGuest(cpu, 0xa371, AT(KdcHleProjectPosition)));
        LdaImm(cpu, 0xa375, TASK_EDGE_STAR);
        LdxAbs(cpu, 0xa378, WORLD_X);
        LdyAbs(cpu, 0xa37b, WORLD_Y);
        GUEST_CALL(JslGuest(cpu, 0xa37e, AT(KdcHleTaskCreateWorldFlipped)));
        LdxAbs(cpu, 0xa382, EDGE_SIDE);
        LdaLongX(cpu, 0xa385, EDGE_STAR_BUCKETS);
        AndImm(cpu, 0xa389, 0xff);
        StaAbsY(cpu, 0xa38c, TASK_SPRITE_BUCKET);
        /* The response chooses the picture. Then the contact is used up. */
        LdxAbs(cpu, 0xa38f, FENCE_RESPONSE);
        LdaLongX(cpu, 0xa392, EDGE_STAR_PICTURES);
        AndImm(cpu, 0xa396, 0xff);
        StaAbsY(cpu, 0xa399, TASK_ANIMATION);
        SetAbs(cpu, 0xa39c, EDGE_SIDE, 0xffff);
        StzAbs(cpu, 0xa3a2, FENCE_RESPONSE);
        GUEST_CALL(PlaySound(cpu, 0xa3a5, SOUND_EDGE));
        return Rtl(cpu, 0xa3ac);
    entry:
        JmpLong(cpu, 0xa406, BANK_OF(BallEdgeStar));
    }
}

/* $81:A40A: A = script in the low byte and drawing bucket in the high byte, X and Y = place,
 * Y counted from the bottom of the picture. Make an actor in slots $14-$1D. Nothing is known
 * to call it. */
static RecompReturn BallActorAtHeight(CpuState *cpu) {
    enum { HEIGHT = 0xb6 };
    Pha(cpu, 0xa40a);
    Xba(cpu, 0xa40b);
    AndImm(cpu, 0xa40c, 0xff);
    StaAbs(cpu, 0xa40f, ACTOR_NEW_BUCKET);
    SetAbs(cpu, 0xa412, ACTOR_SLOT_FIRST, 0x14);
    SetAbs(cpu, 0xa418, ACTOR_SLOT_LIMIT, 0x1e);
    StyDp(cpu, 0xa41e, HEIGHT);
    LdaAbs(cpu, 0xa420, COURSE_PIXEL_HEIGHT);
    SubDp(cpu, 0xa423, HEIGHT);
    Tay(cpu, 0xa426);
    Pla(cpu, 0xa427);
    AndImm(cpu, 0xa428, 0xff);
    GUEST_CALL(JslBody(cpu, 0xa42b, ActorCreate));
    return Rtl(cpu, 0xa42f);
}

/* $81:A449: Copy the projected position of the ball to that of the step before. */
RecompReturn BallPictureKeepOld(CpuState *cpu) {
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbs(cpu, (uint16_t)(0xa449 + 6 * i), (uint16_t)(BALL_PICTURE_X_FRACTION + 2 * i));
        StaAbs(cpu, (uint16_t)(0xa44c + 6 * i), (uint16_t)(OLD_PICTURE_X_FRACTION + 2 * i));
    }
    return Rtl(cpu, 0xa461);
}

/* $81:A462: Keep the projected position as the place of the shadow in the ball's record. */
static RecompReturn BallShadowKeep(CpuState *cpu) {
    LdaAbs(cpu, 0xa462, WORLD_X);
    StaAbs(cpu, 0xa465, SHADOW_PICTURE_X);
    LdaAbs(cpu, 0xa468, WORLD_Y);
    StaAbs(cpu, 0xa46b, SHADOW_PICTURE_Y);
    return Rtl(cpu, 0xa46e);
}

/* $81:A46F: Project the live ball's position. The result is in WORLD_X, WORLD_Y. */
static RecompReturn BallProject(CpuState *cpu) {
    for (unsigned i = 0; i < 6; ++i) {
        LdaAbs(cpu, (uint16_t)(0xa46f + 5 * i), (uint16_t)(X_FRACTION + 2 * i));
        StaDp(cpu, (uint16_t)(0xa472 + 5 * i), (uint16_t)(PLACE_X_FRACTION + 2 * i));
    }
    GUEST_CALL(JslGuest(cpu, 0xa48d, AT(KdcHleProjectPosition)));
    return Rtl(cpu, 0xa491);
}

/* $81:A492: Project the point of the floor below the live ball. Over open water that is the
 * bed, not the surface. */
static RecompReturn BallShadowProject(CpuState *cpu) {
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbs(cpu, (uint16_t)(0xa492 + 5 * i), (uint16_t)(X_FRACTION + 2 * i));
        StaDp(cpu, (uint16_t)(0xa495 + 5 * i), (uint16_t)(PLACE_X_FRACTION + 2 * i));
    }
    LdxAbs(cpu, 0xa4a6, FLOOR_FRACTION);
    LdyAbs(cpu, 0xa4a9, FLOOR_LEVEL);
    LdaAbs(cpu, 0xa4ac, WATER_FROZEN);
    if (!Bne(cpu, 0xa4af)) {
        GUEST_CALL(JslGuest(cpu, 0xa4b1, AT(KdcHleFloorOverWater)));
        if (!Bcc(cpu, 0xa4b5)) {
            LdxAbs(cpu, 0xa4b7, BED_FRACTION);
            LdyAbs(cpu, 0xa4ba, BED_LEVEL);
        }
    }
    StxDp(cpu, 0xa4bd, PLACE_Z_FRACTION);
    StyDp(cpu, 0xa4bf, PLACE_Z_LEVEL);
    GUEST_CALL(JslGuest(cpu, 0xa4c1, AT(KdcHleProjectPosition)));
    return Rtl(cpu, 0xa4c5);
}

/* $81:A5CD: Set STOPPED when the ball has rolled slower than STOP_SPEED for 30 frames, at
 * once in the final battle, or when it lies in the cup. In the air or in contact with an
 * object the count of slow frames starts again. */
RecompReturn BallStopTest(CpuState *cpu) {
    enum { SPEED_ACROSS = 0x00 };                /* the size of VELOCITY_X */
    /* At rest in the cup. */
    LdaAbs(cpu, 0xa5cd, SINKING);
    if (!Beq(cpu, 0xa5d0)) {
        CmpImm(cpu, 0xa5d2, 2);
        if (Bcs(cpu, 0xa5d5)) {
            LdaImm(cpu, 0xa612, 1);
            StaAbs(cpu, 0xa615, STOPPED);
            return Rtl(cpu, 0xa618);
        }
    }
    /* On the floor and touching no object: compare the sum of both speeds with the limit. */
    LdyAbs(cpu, 0xa5d7, AIRBORNE);
    if (!Bne(cpu, 0xa5da)) {
        LdaAbs(cpu, 0xa5dc, HIT_EFFECT_OBJECT);
        if (!Bne(cpu, 0xa5df)) {
            LdaAbs(cpu, 0xa5e1, VELOCITY_X);
            if (!Bpl(cpu, 0xa5e4)) {
                EorImm(cpu, 0xa5e6, 0xffff);
                IncA(cpu, 0xa5e9);
            }
            StaDp(cpu, 0xa5ea, SPEED_ACROSS);
            LdaAbs(cpu, 0xa5ec, VELOCITY_Y);
            if (!Bpl(cpu, 0xa5ef)) {
                EorImm(cpu, 0xa5f1, 0xffff);
                IncA(cpu, 0xa5f4);
            }
            AddDp(cpu, 0xa5f5, SPEED_ACROSS);
            CmpAbs(cpu, 0xa5f8, STOP_SPEED);
            if (Bcc(cpu, 0xa5fb)) goto slow;
        }
        /* Fast enough: start counting again. */
        StzAbs(cpu, 0xa5fd, SLOW_FRAMES);
        Bra(cpu, 0xa600);
        return Rtl(cpu, 0xa618);
    slow:
        /* Slow. It must stay so for 30 frames, but not in the final battle. */
        LdaAbs(cpu, 0xa602, FINAL_BATTLE);
        if (!Bne(cpu, 0xa605)) {
            IncAbs(cpu, 0xa607, SLOW_FRAMES);
            LdaAbs(cpu, 0xa60a, SLOW_FRAMES);
            CmpImm(cpu, 0xa60d, SLOW_FRAMES_TO_STOP);
            if (Bcc(cpu, 0xa610)) return Rtl(cpu, 0xa618);
        }
        SetAbs(cpu, 0xa612, STOPPED, 1);
    }
    return Rtl(cpu, 0xa618);
}

/* $81:A646: The wait in the start of a turn for the status bar's text;
 * src/decomp_aim_controls.c continues at $81:A64A. */
static RecompReturn TurnBeginStatusText(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xa646, AT(StatusBarText));
    return JumpAway(cpu, AT(TurnBeginPath));
    }
}

/* $81:A80E: The wait for the next frame at the end of a frame of aiming;
 * src/decomp_aim_controls.c continues at $81:A812. */
static RecompReturn AimFrameEndWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xa80e, AT(WaitForFrame));
    return JumpAway(cpu, AT(AimFrameNext));
    }
}

/* $81:A936: The wait for the next frame in the aiming loop of the final battle;
 * src/decomp_aim_controls.c continues at $81:A93A. */
static RecompReturn BattleAimFrameEndWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xa936, AT(WaitForFrame));
    return JumpAway(cpu, AT(BossFrameNext));
    }
}

/* $81:BBC5: Turn the ball of the player who does not shoot towards the ball on turn. The
 * direction is rounded to 45 degrees and stored in both forms of that player's facing. */
RecompReturn WaitingBallFaceOther(CpuState *cpu) {
    enum {
        WAITING_X_FRACTION = 0x00, WAITING_X = 0x02, WAITING_Y_FRACTION = 0x04, WAITING_Y = 0x06,
        TURN_X_FRACTION = 0x08, TURN_X = 0x0a, TURN_Y_FRACTION = 0x0c, TURN_Y = 0x0e,
        TURNED_PLAYER = 0x10,            /* word offset of the player whose ball turns */
        ROUNDED = 0x12,                  /* a coordinate as a byte, then the direction */
    };
    /* Both saved positions. */
    LdyAbs(cpu, 0xbbc5, TURN_PLAYER);
    LdaAbs(cpu, 0xbbc8, TURN);
    EorImm(cpu, 0xbbcb, 1);
    AslA(cpu, 0xbbce);
    Tax(cpu, 0xbbcf);
    StaDp(cpu, 0xbbd0, TURNED_PLAYER);
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbsX(cpu, (uint16_t)(0xbbd2 + 10 * i), (uint16_t)(PLAYER_X_FRACTION + 4 * i));
        StaDp(cpu, (uint16_t)(0xbbd5 + 10 * i), (uint16_t)(WAITING_X_FRACTION + 2 * i));
        LdaAbsY(cpu, (uint16_t)(0xbbd7 + 10 * i), (uint16_t)(PLAYER_X_FRACTION + 4 * i));
        StaDp(cpu, (uint16_t)(0xbbda + 10 * i), (uint16_t)(TURN_X_FRACTION + 2 * i));
    }
    /* Difference in Y, then in X, in rounded cell units; the direction between them in
     * degrees. */
    LdxDp(cpu, 0xbbfa, WAITING_Y);
    LdaDp(cpu, 0xbbfc, WAITING_Y_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0xbbfe, AT(KdcHleRoundToByte)));
    StaDp(cpu, 0xbc02, ROUNDED);
    LdxDp(cpu, 0xbc04, TURN_Y);
    LdaDp(cpu, 0xbc06, TURN_Y_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0xbc08, AT(KdcHleRoundToByte)));
    SubDp(cpu, 0xbc0c, ROUNDED);
    Pha(cpu, 0xbc0f);
    LdxDp(cpu, 0xbc10, WAITING_X);
    LdaDp(cpu, 0xbc12, WAITING_X_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0xbc14, AT(KdcHleRoundToByte)));
    StaDp(cpu, 0xbc18, ROUNDED);
    LdxDp(cpu, 0xbc1a, TURN_X);
    LdaDp(cpu, 0xbc1c, TURN_X_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0xbc1e, AT(KdcHleRoundToByte)));
    SubDp(cpu, 0xbc22, ROUNDED);
    Plx(cpu, 0xbc25);
    GUEST_CALL(JslGuest(cpu, 0xbc26, AT(KdcHleDirection)));
    /* Round to the nearest multiple of 45 degrees. */
    CmpImm(cpu, 0xbc2a, 0x17);
    if (!Bcc(cpu, 0xbc2d)) {
        CmpImm(cpu, 0xbc2f, 0x44);
        if (!Bcs(cpu, 0xbc32)) {
            LdaImm(cpu, 0xbc34, 0x2d);
            Bra(cpu, 0xbc37);
        } else {
            CmpImm(cpu, 0xbc39, 0x71);
            if (!Bcs(cpu, 0xbc3c)) {
                LdaImm(cpu, 0xbc3e, 0x5a);
                Bra(cpu, 0xbc41);
            } else {
                CmpImm(cpu, 0xbc43, 0x9e);
                if (!Bcs(cpu, 0xbc46)) {
                    LdaImm(cpu, 0xbc48, 0x87);
                    Bra(cpu, 0xbc4b);
                } else {
                    CmpImm(cpu, 0xbc4d, 0xcb);
                    if (!Bcs(cpu, 0xbc50)) {
                        LdaImm(cpu, 0xbc52, 0xb4);
                        Bra(cpu, 0xbc55);
                    } else {
                        CmpImm(cpu, 0xbc57, 0xf8);
                        if (!Bcs(cpu, 0xbc5a)) {
                            LdaImm(cpu, 0xbc5c, 0xe1);
                            Bra(cpu, 0xbc5f);
                        } else {
                            CmpImm(cpu, 0xbc61, 0x125);
                            if (!Bcs(cpu, 0xbc64)) {
                                LdaImm(cpu, 0xbc66, 0x10e);
                                Bra(cpu, 0xbc69);
                            } else {
                                CmpImm(cpu, 0xbc6b, 0x152);
                                if (Bcs(cpu, 0xbc6e)) goto east;
                                LdaImm(cpu, 0xbc70, 0x13b);
                                Bra(cpu, 0xbc73);
                            }
                        }
                    }
                }
            }
        }
    } else {
    east:
        LdaImm(cpu, 0xbc75, 0);
    }
    /* From the direction on the course to that on the screen, then to a picture number. */
    StaDp(cpu, 0xbc78, ROUNDED);
    LdaImm(cpu, 0xbc7a, DEGREES);
    SubDp(cpu, 0xbc7d, ROUNDED);
    AddImm(cpu, 0xbc80, 0x70);
    CmpImm(cpu, 0xbc84, DEGREES);
    if (!Bcc(cpu, 0xbc87)) SubImm(cpu, 0xbc89, DEGREES);
    Tax(cpu, 0xbc8d);
    LdaLongX(cpu, 0xbc8e, HEADING_SIXTEENTHS);
    AndImm(cpu, 0xbc92, 0xff);
    LdxDp(cpu, 0xbc95, TURNED_PLAYER);
    LsrA(cpu, 0xbc97);
    StaAbsX(cpu, 0xbc98, PLAYER_FACING_FINE);
    LsrA(cpu, 0xbc9b);
    StaAbsX(cpu, 0xbc9c, PLAYER_FACING);
    return Rtl(cpu, 0xbc9f);
}

/* $81:C2E6: A = the speed of a shot for the power at which the meter stopped. */
static RecompReturn TakeShotStrength(CpuState *cpu) {
    LdaAbs(cpu, 0xc2e6, POWER);
    return KdcHleAimShotSpeed(cpu);
}

const KdcRoutine kdc_ball_picture_routines[] = {
    { 0x819595, 0, 0, BallSurfaceTrap, NULL },
    { 0x819748, 0, 0, BallCellTrap, NULL },
    { 0x81a121, 3, 0, BallPictureUpdate, NULL },
    { 0x81a23e, 3, 0, BallShadowUpdate, NULL },
    { 0x81a2a7, 0, 0, BallShotStageIdle, NULL },
    { 0x81a2ba, 3, 0, BallShotStageIdleEnd, NULL },
    { 0x81a2bb, 0, 0, BallShotStageNothing, NULL },
    { 0x81a2ce, 3, 0, BallShotStageDone, NULL },
    { 0x81a2cf, 2, 0, BallOrderArguments, NULL },
    { 0x81a406, 3, 0, BallEdgeStar, NULL },
    { 0x81a40a, 3, 0, BallActorAtHeight, NULL },
    { 0x81a449, 3, 0, BallPictureKeepOld, NULL },
    { 0x81a462, 3, 0, BallShadowKeep, NULL },
    { 0x81a46f, 3, 0, BallProject, NULL },
    { 0x81a492, 3, 0, BallShadowProject, NULL },
    { 0x81a5cd, 3, 0, BallStopTest, NULL },
    { 0x81a646, 0, 0, TurnBeginStatusText, NULL },
    { 0x81a80e, 0, 0, AimFrameEndWait, NULL },
    { 0x81a936, 0, 0, BattleAimFrameEndWait, NULL },
    { 0x81bbc5, 3, 0, WaitingBallFaceOther, NULL },
    { 0x81c2e6, 3, 0, TakeShotStrength, NULL },
};
const unsigned kdc_ball_picture_routine_count =
    sizeof(kdc_ball_picture_routines) / sizeof(kdc_ball_picture_routines[0]);

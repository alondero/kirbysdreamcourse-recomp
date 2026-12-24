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

enum {
    /* Memory and tables. */
    BALL_SPRITE_X = 0x091e, SPRITE_X_B = 0x0922, BALL_SPRITE_Y = 0x093e, SPRITE_Y_B = 0x0942,
    SHADOW_BUCKET = 0x0b22, SPRITE_FRAME_B = 0x0b82, BED_FRACTION = 0x69d2, BED_LEVEL = 0x69d4,
    BED_SURFACE = 0x69d6, FLOOR_STATE = 0x69d8, WATER_FROZEN = 0x69da, WORLD_X = 0x6a82,
    WORLD_Y = 0x6a86, FALL_TIME = 0x6a88, PLAYER_OCCLUDER_HITS = 0x6a94, CUP_DEPTH = 0x6b7e,
    PLAYER_X_FRACTION = 0xd8aa, SHADOW_SHAPE = 0xd996, STOPPED = 0xd9be, SLOW_FRAMES = 0xd9c0,
    HIT_EFFECT_OBJECT = 0xd9c2, ACTIVE_EFFECT = 0xd9c8, FELL_OUT = 0xd9d2, VELOCITY_X = 0xd9d4,
    VELOCITY_Y = 0xd9d6, VELOCITY_Z = 0xd9d8, EDGE_SIDE = 0xd9e6, FENCE_RESPONSE = 0xd9e8,
    AIRBORNE = 0xd9ec, X_FRACTION = 0xd9f0, X_CELL = 0xd9f2, Y_CELL = 0xd9f6, Z_FRACTION = 0xd9f8,
    Z_LEVEL = 0xd9fa, ELEVATION = 0xda00, SURFACE = 0xda04, FLOOR_FRACTION = 0xda06,
    FLOOR_LEVEL = 0xda08, STOP_SPEED = 0xda46, SINKING = 0xda4a, BALL_PICTURE_X_FRACTION = 0xda56,
    BALL_PICTURE_X = 0xda58, BALL_PICTURE_Y = 0xda5c, OLD_PICTURE_X_FRACTION = 0xda5e,
    SHADOW_PICTURE_X = 0xda66, SHADOW_PICTURE_Y = 0xda68, BALL_LAYER = 0xda6a,
    BALL_PRIORITY = 0xda6c, SHADOW_PRIORITY = 0xda70, FACING_BY_DEGREE = 0x818e98,
    EDGE_STAR_PICTURES = 0x81a3ad, EDGE_STAR_BUCKETS = 0x81a3b2, EDGE_STAR_X_CELLS = 0x81a3b5,
    EDGE_STAR_X_FRACTIONS = 0x81a3b6, EDGE_STAR_Y_CELLS = 0x81a3b7,
    EDGE_STAR_Y_FRACTIONS = 0x81a3b8, ELEVATION_HEIGHTS = 0x888000, ELEVATION_WORDS = 0x8880c8,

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
    GUEST_CALL(JslBody(cpu, 0xa121, 0x81, BallProject));
    GUEST_CALL(JslGuest(cpu, 0xa125, 0x81a430));   /* KdcHleFloorCameraGoalFromWorld */
    LdaAbs(cpu, 0xa129, FELL_OUT);
    AndImm(cpu, 0xa12c, 1);
    if (!Bne(cpu, 0xa12f)) {
        JmpAbs(cpu, 0xa131);
    } else {
        /* It fell off the course. In the final battle: a sound, then 60 frames until the
         * ball counts as stopped. */
        LdaAbs(cpu, 0xa134, TERRAIN_BUCKETS_ENABLED);
        if (!Beq(cpu, 0xa137)) {
            LdaAbs(cpu, 0xa139, FALL_TIME);
            CmpImm(cpu, 0xa13c, FALL_STARTS);
            if (!Beq(cpu, 0xa13f)) {
                DecAbs(cpu, 0xa141, FALL_TIME);
                if (!Bne(cpu, 0xa144)) SetAbs(cpu, 0xa146, STOPPED, 1);
                JmpAbs(cpu, 0xa14c);
                goto at_a21e;
            }
            SetAbs(cpu, 0xa14f, FALL_TIME, FALL_FRAMES_BATTLE);
            LdaImm(cpu, 0xa155, SOUND_FELL);
            JmpLong(cpu, 0xa158, 0x80);
            return KdcHleSoundEffectPlay(cpu);
        }
        /* The first frame of the fall. The ball on turn plays a tune and thaws frozen water;
         * the other only makes a sound. */
        LdxAbs(cpu, 0xa15c, MARSHALLED_PLAYER);
        LdaAbsX(cpu, 0xa15f, FALL_TIME);
        CmpImm(cpu, 0xa162, FALL_STARTS);
        if (!Bne(cpu, 0xa165)) {
            CpxAbs(cpu, 0xa167, PLAYER_WORD);
            if (!Bne(cpu, 0xa16a)) {
                LdaAbs(cpu, 0xa16c, WATER_FROZEN);
                if (!Beq(cpu, 0xa16f)) {
                    GUEST_CALL(JslBody(cpu, 0xa171, 0x82, IceMelts));
                }
                LdaImm(cpu, 0xa175, SONG_FELL);
                LdxAbs(cpu, 0xa178, ACTIVE_EFFECT);
                CpxImm(cpu, 0xa17b, EFFECT_UFO);
                if (!Bne(cpu, 0xa17e)) LdaImm(cpu, 0xa180, SONG_UFO_FELL);
                GUEST_CALL(JslGuest(cpu, 0xa183, 0x80b4ac));   /* KdcHleMusicPlay */
                Bra(cpu, 0xa187);
            } else {
                GUEST_CALL(PlaySound(cpu, 0xa189, SOUND_FELL));
            }
            SetAbs(cpu, 0xa190, FELL_OUT, 1);
        }
        /* Fall until the time is up or the ball is 24 levels below the course. */
        LdxAbs(cpu, 0xa196, MARSHALLED_PLAYER);
        LdaAbsX(cpu, 0xa199, FALL_TIME);
        if (!Beq(cpu, 0xa19c)) {
            DecAbsX(cpu, 0xa19e, FALL_TIME);
            LdaAbs(cpu, 0xa1a1, Z_LEVEL);
            CmpImm(cpu, 0xa1a4, FALL_DEPTH);
            if (Bcs(cpu, 0xa1a7)) goto at_a21e;
        }
        /* The fall is over. The mark $F0 makes the next one start with its tune. */
        SetAbsX(cpu, 0xa1a9, FALL_TIME, FALL_STARTS);
        SetAbs(cpu, 0xa1af, STOPPED, 1);
        JmpAbs(cpu, 0xa1b5);
        return Rtl(cpu, 0xa23d);
    }
    /* Still on the course. */
    LdaAbs(cpu, 0xa1b8, TERRAIN_BUCKETS_ENABLED);
    if (!Beq(cpu, 0xa1bb)) SetAbs(cpu, 0xa1bd, FALL_TIME, FALL_STARTS);
    GUEST_CALL(JslBody(cpu, 0xa1c3, 0x80, CameraFollowBall));
    GUEST_CALL(JslBody(cpu, 0xa1c7, 0x81, BallPictureKeepOld));
    /* In the cup and at rest: no sprite. */
    LdaAbs(cpu, 0xa1cb, SINKING);
    if (!Beq(cpu, 0xa1ce)) {
        LdaAbs(cpu, 0xa1d0, VELOCITY_X);
        OraAbs(cpu, 0xa1d3, VELOCITY_Y);
        OraAbs(cpu, 0xa1d6, VELOCITY_Z);
        if (!Bne(cpu, 0xa1d9)) {
            LdxAbs(cpu, 0xa1db, MARSHALLED_PLAYER);
            SetAbs(cpu, 0xa1de, BALL_LAYER, 0xffff);
            Bra(cpu, 0xa1e4);
        }
    } else {
        /* Find the ball's place in the drawing order among the objects near it, then behind
         * scenery that covers it. */
        LdaAbs(cpu, 0xa1e6, 0xecdd);
        if (!Bne(cpu, 0xa1e9)) {
            GUEST_CALL(JsrBody(cpu, 0xa1eb, BallOrderArguments));
            GUEST_CALL(JslGuest(cpu, 0xa1ee, 0x82e26b));   /* KdcHleAimObjectOrder */
            StaAbs(cpu, 0xa1f2, BALL_PRIORITY);
            StaDp(cpu, 0xa1f5, 0x4c);
            LdxAbs(cpu, 0xa1f7, MARSHALLED_PLAYER);
            Tya(cpu, 0xa1fa);
            StaAbsX(cpu, 0xa1fb, PLAYER_OCCLUDER_HITS);
            LdaAbs(cpu, 0xa1fe, BALL_PICTURE_X);
            StaDp(cpu, 0xa201, 0x48);
            LdaAbs(cpu, 0xa203, SCREEN_FLIP_HEIGHT);
            SubAbs(cpu, 0xa206, BALL_PICTURE_Y);
            StaDp(cpu, 0xa20a, 0x4a);
            GUEST_CALL(JslGuest(cpu, 0xa20c, 0x82e658));   /* KdcHleOccluderBucket */
            if (!Bcc(cpu, 0xa210)) {
                StaAbs(cpu, 0xa212, BALL_PRIORITY);
                LdxAbs(cpu, 0xa215, MARSHALLED_PLAYER);
                LdaAbs(cpu, 0xa218, OCCLUDER_HIT_COUNT);
                StaAbsX(cpu, 0xa21b, PLAYER_OCCLUDER_HITS);
            }
        }
    }
at_a21e:
    /* Write the sprite. The picture's Y axis points up, that of the screen down. */
    LdxAbs(cpu, 0xa21e, MARSHALLED_PLAYER);
    LdaAbs(cpu, 0xa221, BALL_PICTURE_X);
    StaAbsX(cpu, 0xa224, BALL_SPRITE_X);
    LdaAbs(cpu, 0xa227, SCREEN_FLIP_HEIGHT);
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
    LdxAbs(cpu, 0xa23e, MARSHALLED_PLAYER);
    LdaAbs(cpu, 0xa241, FELL_OUT);
    AndImm(cpu, 0xa244, 1);
    if (!Bne(cpu, 0xa247)) {
        LdaAbs(cpu, 0xa249, SINKING);
        if (!Bne(cpu, 0xa24c)) {
            LdaAbs(cpu, 0xa24e, CUP_DEPTH);
            if (!Bne(cpu, 0xa251)) {
                LdaAbs(cpu, 0xa253, FLOOR_LEVEL);
                OraAbs(cpu, 0xa256, FLOOR_FRACTION);
                if (Bne(cpu, 0xa259)) goto at_a263;
            }
        }
    }
    /* Hide the shadow. */
    SetAbsX(cpu, 0xa25b, SHADOW_SHAPE, 0xffff);
    Bra(cpu, 0xa261);
    LdaAbsX(cpu, 0xa2a0, SHADOW_SHAPE);
    StaAbsX(cpu, 0xa2a3, SPRITE_FRAME_B);
    return Rtl(cpu, 0xa2a6);
at_a263:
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
    GUEST_CALL(JslBody(cpu, 0xa27f, 0x81, BallShadowProject));
    GUEST_CALL(JslBody(cpu, 0xa283, 0x81, BallShadowKeep));
    LdxAbs(cpu, 0xa287, MARSHALLED_PLAYER);
    LdaAbs(cpu, 0xa28a, WORLD_X);
    StaAbsX(cpu, 0xa28d, SPRITE_X_B);
    LdaAbs(cpu, 0xa290, SCREEN_FLIP_HEIGHT);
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
    return JmpTableAway(cpu, 0xa2b1, 0xa2b4);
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
    return JmpTableAway(cpu, 0xa2c5, 0xa2c8);
}

/* $81:A2CE: The return that all entries of BallShotStageNothing's table point at. */
static RecompReturn BallShotStageDone(CpuState *cpu) {
    return Rtl(cpu, 0xa2ce);
}

/* $81:A2CF: Load the arguments of the drawing-order search at $82:E26B: the ball's course
 * position in $40-$4B, and X and Y = the place of its sprite in the frame before. */
static RecompReturn BallOrderArguments(CpuState *cpu) {
    LdaAbs(cpu, 0xa2cf, Z_FRACTION);
    StaDp(cpu, 0xa2d2, 0x48);
    LdaAbs(cpu, 0xa2d4, Z_LEVEL);
    StaDp(cpu, 0xa2d7, 0x4a);
    LdaAbs(cpu, 0xa2d9, MARSHALLED_PLAYER);
    AddImm(cpu, 0xa2dc, 0);
    Tax(cpu, 0xa2e0);
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbs(cpu, (uint16_t)(0xa2e1 + 5 * i), (uint16_t)(X_FRACTION + 2 * i));
        StaDp(cpu, (uint16_t)(0xa2e4 + 5 * i), (uint16_t)(0x40 + 2 * i));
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
    goto at_a406;
    for (;;) {
        /* Nothing to do without a contact. */
        LdaAbs(cpu, 0xa2fe, EDGE_SIDE);
        if (!Bpl(cpu, 0xa301)) return Rtl(cpu, 0xa303);
        /* The middle of the star: the ball's cell and the height of the block above its
         * floor. */
        LdaAbs(cpu, 0xa304, X_CELL);
        StaDp(cpu, 0xa307, 0x42);
        LdaAbs(cpu, 0xa309, Y_CELL);
        StaDp(cpu, 0xa30c, 0x46);
        LdaAbs(cpu, 0xa30e, ELEVATION);
        IncA(cpu, 0xa311);
        LdaWordTable(cpu, 0xa312, ELEVATION_WORDS);
        StaDp(cpu, 0xa318, 0x4a);
        LdaLongX(cpu, 0xa31a, ELEVATION_HEIGHTS);
        StaDp(cpu, 0xa31e, 0x48);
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
        AddDp(cpu, 0xa345, 0x42);
        StaDp(cpu, 0xa348, 0x42);
        LdaLongX(cpu, 0xa34a, EDGE_STAR_X_FRACTIONS);
        AndImm(cpu, 0xa34e, 0xff00);
        StaDp(cpu, 0xa351, 0x40);
        LdaLongX(cpu, 0xa353, EDGE_STAR_Y_CELLS);
        AndImm(cpu, 0xa357, 0xff00);
        OraImm(cpu, 0xa35a, 0xff);
        if (!Bmi(cpu, 0xa35d)) {
            Xba(cpu, 0xa35f);
            AndImm(cpu, 0xa360, 0xff);
        }
        AddDp(cpu, 0xa363, 0x46);
        StaDp(cpu, 0xa366, 0x46);
        /* Project the point and create the star there. */
        LdaLongX(cpu, 0xa368, EDGE_STAR_Y_FRACTIONS);
        AndImm(cpu, 0xa36c, 0xff00);
        StaDp(cpu, 0xa36f, 0x44);
        GUEST_CALL(JslGuest(cpu, 0xa371, 0x81a4c6));   /* KdcHleProjectPosition */
        LdaImm(cpu, 0xa375, TASK_EDGE_STAR);
        LdxAbs(cpu, 0xa378, WORLD_X);
        LdyAbs(cpu, 0xa37b, WORLD_Y);
        GUEST_CALL(JslGuest(cpu, 0xa37e, 0x80e4b6));   /* KdcHleTaskCreateWorldFlipped */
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
    at_a406:
        JmpLong(cpu, 0xa406, 0x81);
    }
}

/* $81:A40A: A = script in the low byte and drawing bucket in the high byte, X and Y = place,
 * Y counted from the bottom of the picture. Make an actor in slots $14-$1D. Nothing is known
 * to call it. */
static RecompReturn BallActorAtHeight(CpuState *cpu) {
    Pha(cpu, 0xa40a);
    Xba(cpu, 0xa40b);
    AndImm(cpu, 0xa40c, 0xff);
    StaAbs(cpu, 0xa40f, 0x0866);
    SetAbs(cpu, 0xa412, 0x0868, 0x14);
    SetAbs(cpu, 0xa418, 0x086a, 0x1e);
    StyDp(cpu, 0xa41e, 0xb6);
    LdaAbs(cpu, 0xa420, SCREEN_FLIP_HEIGHT);
    SubDp(cpu, 0xa423, 0xb6);
    Tay(cpu, 0xa426);
    Pla(cpu, 0xa427);
    AndImm(cpu, 0xa428, 0xff);
    GUEST_CALL(JslBody(cpu, 0xa42b, 0x80, ActorCreate));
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
        StaDp(cpu, (uint16_t)(0xa472 + 5 * i), (uint16_t)(0x40 + 2 * i));
    }
    GUEST_CALL(JslGuest(cpu, 0xa48d, 0x81a4c6));   /* KdcHleProjectPosition */
    return Rtl(cpu, 0xa491);
}

/* $81:A492: Project the point of the floor below the live ball. Over open water that is the
 * bed, not the surface. */
static RecompReturn BallShadowProject(CpuState *cpu) {
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbs(cpu, (uint16_t)(0xa492 + 5 * i), (uint16_t)(X_FRACTION + 2 * i));
        StaDp(cpu, (uint16_t)(0xa495 + 5 * i), (uint16_t)(0x40 + 2 * i));
    }
    LdxAbs(cpu, 0xa4a6, FLOOR_FRACTION);
    LdyAbs(cpu, 0xa4a9, FLOOR_LEVEL);
    LdaAbs(cpu, 0xa4ac, WATER_FROZEN);
    if (!Bne(cpu, 0xa4af)) {
        GUEST_CALL(JslGuest(cpu, 0xa4b1, 0x82c85f));   /* KdcHleFloorOverWater */
        if (!Bcc(cpu, 0xa4b5)) {
            LdxAbs(cpu, 0xa4b7, BED_FRACTION);
            LdyAbs(cpu, 0xa4ba, BED_LEVEL);
        }
    }
    StxDp(cpu, 0xa4bd, 0x48);
    StyDp(cpu, 0xa4bf, 0x4a);
    GUEST_CALL(JslGuest(cpu, 0xa4c1, 0x81a4c6));   /* KdcHleProjectPosition */
    return Rtl(cpu, 0xa4c5);
}

/* $81:A5CD: Set STOPPED when the ball has rolled slower than STOP_SPEED for 30 frames, at
 * once in the final battle, or when it lies in the cup. In the air or in contact with an
 * object the count of slow frames starts again. */
RecompReturn BallStopTest(CpuState *cpu) {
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
            StaDp(cpu, 0xa5ea, 0x00);
            LdaAbs(cpu, 0xa5ec, VELOCITY_Y);
            if (!Bpl(cpu, 0xa5ef)) {
                EorImm(cpu, 0xa5f1, 0xffff);
                IncA(cpu, 0xa5f4);
            }
            AddDp(cpu, 0xa5f5, 0x00);
            CmpAbs(cpu, 0xa5f8, STOP_SPEED);
            if (Bcc(cpu, 0xa5fb)) goto at_a602;
        }
        /* Fast enough: start counting again. */
        StzAbs(cpu, 0xa5fd, SLOW_FRAMES);
        Bra(cpu, 0xa600);
        return Rtl(cpu, 0xa618);
    at_a602:
        /* Slow. It must stay so for 30 frames, but not in the final battle. */
        LdaAbs(cpu, 0xa602, TERRAIN_BUCKETS_ENABLED);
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
    JSL_AWAY(0xa646, 0x83ae80);   /* StatusBarText */
    return JumpAway(cpu, 0x81a64a);
    }
}

/* $81:A80E: The wait for the next frame at the end of a frame of aiming;
 * src/decomp_aim_controls.c continues at $81:A812. */
static RecompReturn AimFrameEndWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xa80e, 0x808f78);   /* WaitForFrame */
    return JumpAway(cpu, 0x81a812);
    }
}

/* $81:A936: The wait for the next frame in the aiming loop of the final battle;
 * src/decomp_aim_controls.c continues at $81:A93A. */
static RecompReturn BattleAimFrameEndWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    JSL_AWAY(0xa936, 0x808f78);   /* WaitForFrame */
    return JumpAway(cpu, 0x81a93a);
    }
}

/* $81:BBC5: Turn the ball of the player who does not shoot towards the ball on turn. The
 * direction is rounded to 45 degrees and stored in both forms of that player's facing. */
RecompReturn WaitingBallFaceOther(CpuState *cpu) {
    /* Both saved positions: $00-$07 the waiting ball, $08-$0F the one on turn. */
    LdyAbs(cpu, 0xbbc5, PLAYER_WORD);
    LdaAbs(cpu, 0xbbc8, TURN);
    EorImm(cpu, 0xbbcb, 1);
    AslA(cpu, 0xbbce);
    Tax(cpu, 0xbbcf);
    StaDp(cpu, 0xbbd0, 0x10);
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbsX(cpu, (uint16_t)(0xbbd2 + 10 * i), (uint16_t)(PLAYER_X_FRACTION + 4 * i));
        StaDp(cpu, (uint16_t)(0xbbd5 + 10 * i), (uint16_t)(0x00 + 2 * i));
        LdaAbsY(cpu, (uint16_t)(0xbbd7 + 10 * i), (uint16_t)(PLAYER_X_FRACTION + 4 * i));
        StaDp(cpu, (uint16_t)(0xbbda + 10 * i), (uint16_t)(0x08 + 2 * i));
    }
    /* Difference in Y, then in X, in rounded cell units; the direction between them in
     * degrees. */
    LdxDp(cpu, 0xbbfa, 0x06);
    LdaDp(cpu, 0xbbfc, 0x04);
    GUEST_CALL(JslGuest(cpu, 0xbbfe, 0x80a594));   /* KdcHleRoundToByte */
    StaDp(cpu, 0xbc02, 0x12);
    LdxDp(cpu, 0xbc04, 0x0e);
    LdaDp(cpu, 0xbc06, 0x0c);
    GUEST_CALL(JslGuest(cpu, 0xbc08, 0x80a594));   /* KdcHleRoundToByte */
    SubDp(cpu, 0xbc0c, 0x12);
    Pha(cpu, 0xbc0f);
    LdxDp(cpu, 0xbc10, 0x02);
    LdaDp(cpu, 0xbc12, 0x00);
    GUEST_CALL(JslGuest(cpu, 0xbc14, 0x80a594));   /* KdcHleRoundToByte */
    StaDp(cpu, 0xbc18, 0x12);
    LdxDp(cpu, 0xbc1a, 0x0a);
    LdaDp(cpu, 0xbc1c, 0x08);
    GUEST_CALL(JslGuest(cpu, 0xbc1e, 0x80a594));   /* KdcHleRoundToByte */
    SubDp(cpu, 0xbc22, 0x12);
    Plx(cpu, 0xbc25);
    GUEST_CALL(JslGuest(cpu, 0xbc26, 0x80a4c1));   /* KdcHleDirection */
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
                                if (Bcs(cpu, 0xbc6e)) goto at_bc75;
                                LdaImm(cpu, 0xbc70, 0x13b);
                                Bra(cpu, 0xbc73);
                            }
                        }
                    }
                }
            }
        }
    } else {
    at_bc75:
        LdaImm(cpu, 0xbc75, 0);
    }
    /* From the direction on the course to that on the screen, then to a picture number. */
    StaDp(cpu, 0xbc78, 0x12);
    LdaImm(cpu, 0xbc7a, DEGREES);
    SubDp(cpu, 0xbc7d, 0x12);
    AddImm(cpu, 0xbc80, 0x70);
    CmpImm(cpu, 0xbc84, DEGREES);
    if (!Bcc(cpu, 0xbc87)) SubImm(cpu, 0xbc89, DEGREES);
    Tax(cpu, 0xbc8d);
    LdaLongX(cpu, 0xbc8e, FACING_BY_DEGREE);
    AndImm(cpu, 0xbc92, 0xff);
    LdxDp(cpu, 0xbc95, 0x10);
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

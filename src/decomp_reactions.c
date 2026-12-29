/* What abilities and foes do to the other ball, $82:DB79-$82:E1ED.
 *
 * Each ability has a reaction, effects 12 to 21 in the same words as the abilities. It has a
 * start and an update for a ball in the air or on the ground, like an ability.
 * docs/shot-and-abilities.md. */
#include "decomp_course_scenes.h"
#include "decomp_player_state.h"
#include "decomp_shot_state.h"
#include "decomp_scene_memory.h"

enum {
    /* Direct page, while a reaction starts: the player hit, and the reaction, which nothing
     * reads. */
    HIT_PLAYER = 0x80, REACTION_STARTED = 0x82,

    REACTION_KINDS = 10,                         /* BURNT to ICED_IN */

    /* Routines by reaction, in bank $82: start, update in the air and on the ground. */
    START_ROUTINES = 0xdbde, AIR_ROUTINES = 0xde5e, GROUND_ROUTINES = 0xdfd2,
    FLATTENED_ROUTINES = 0xe020,                 /* by FLAT_STEP */
};

/* Reaction by the ability of the player on turn, whose ball is in the air or rolls. Rolling
 * stone only knocks the other ball away. */
#define REACTIONS_IN_AIR 0x80df29u
#define REACTIONS_ON_GROUND 0x80df55u
#define RUN_OVER_ARTS 0x82dca1u
#define FROZEN_BOUNCE_SPEED 0x82dcf7u
#define FROZEN_BOUNCE_HEIGHT 0x82dcf9u
#define FROZEN_WALL_RESTITUTION_Z 0x82dcfbu
#define FLAT_JUMP_HOLDS 0x82e158u                /* frames that each of 11 pictures stays */

/* In another unit without a header for it. */
RecompReturn KdcHleSoundEffectPlay(CpuState *cpu);

static RecompReturn ReactionStart(CpuState *cpu);
static RecompReturn BlownAwayStart(CpuState *cpu);
static RecompReturn LaunchAlong(CpuState *cpu);
static RecompReturn ReactionDrowns(CpuState *cpu);
static RecompReturn FlattenedStays(CpuState *cpu);
static RecompReturn FlattenedDone(CpuState *cpu);
static RecompReturn BallOcclusionAgain(CpuState *cpu);

/* An ordinary ball again. */
static void ReactionOver(CpuState *cpu, uint16_t pc) {
    SetAbs(cpu, pc, BALL_LAYER, 0);
    SetAbs(cpu, (uint16_t)(pc + 6), ACTIVE_EFFECT, NO_EFFECT);
    StaAbs(cpu, (uint16_t)(pc + 12), LAST_EFFECT);
}

/* $82:DB79: the waiting player's ball reacts to the ability of the ball on turn, if there is a
 * reaction to it. */
static RecompReturn ReactionStartByAbility(CpuState *cpu) {
    LdyAbs(cpu, 0xdb79, TURN_PLAYER);
    LdaAbsY(cpu, 0xdb7c, PLAYER_EFFECT);
    AslA(cpu, 0xdb7f);
    Tax(cpu, 0xdb80);
    LdaAbsY(cpu, 0xdb81, PLAYER_AIRBORNE);
    if (!Beq(cpu, 0xdb84)) {
        LdaLongX(cpu, 0xdb86, REACTIONS_IN_AIR);
        if (Bne(cpu, 0xdb8a)) goto reacts;
        return Rtl(cpu, 0xdb8c);
    }
    LdaLongX(cpu, 0xdb8d, REACTIONS_ON_GROUND);
    if (!Bne(cpu, 0xdb91)) return Rtl(cpu, 0xdb93);
reacts:
    LdxAbs(cpu, 0xdb94, WAITING_PLAYER);
    StzAbsX(cpu, 0xdb97, KNOCKED_OUT);
    return ReactionStart(cpu);
}

/* $82:DB9A: A = reaction, X = player. */
static RecompReturn ReactionStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    Pha(cpu, 0xdb9a);
    Phx(cpu, 0xdb9b);
    JSR_AWAY(0xdb9c, AT(ThawWait));
    Plx(cpu, 0xdb9f);
    StxDp(cpu, 0xdba0, HIT_PLAYER);
    /* The ball on turn is the one hit: the ice around the other one melts. */
    CpxAbs(cpu, 0xdba2, TURN_PLAYER);
    if (!Bne(cpu, 0xdba5)) {
        LdaAbs(cpu, 0xdba7, WATER_FROZEN);
        if (!Beq(cpu, 0xdbaa)) {
            LdxAbs(cpu, 0xdbac, WAITING_PLAYER);
            StzAbsX(cpu, 0xdbaf, PLAYER_HIT_EFFECT_OBJECT);
            GUEST_CALL(JslBody(cpu, 0xdbb2, IceMelts));
            LdxDp(cpu, 0xdbb6, HIT_PLAYER);
        }
    }
    Pla(cpu, 0xdbb8);
    StaDp(cpu, 0xdbb9, REACTION_STARTED);
    StaAbsX(cpu, 0xdbbb, PLAYER_EFFECT);
    StaAbsX(cpu, 0xdbbe, PLAYER_LAST_EFFECT);
    /* The bounce control stops. */
    StzAbs(cpu, 0xdbc1, ROLL_MODE);
    DecAbs(cpu, 0xdbc4, ROLL_MODE);
    StzAbs(cpu, 0xdbc7, ROLL_MODE_WAIT);
    StzAbs(cpu, 0xdbca, CONTACTS_OFF);
    SubImm(cpu, 0xdbcd, BURNT);
    StaAbsX(cpu, 0xdbd1, REACTION_NUMBER);
    CmpImm(cpu, 0xdbd4, REACTION_KINDS);
    while (Bcs(cpu, 0xdbd7)) {}
    AslA(cpu, 0xdbd9);
    Tax(cpu, 0xdbda);
    return JmpTableAway(cpu, 0xdbdb, START_ROUTINES);
    }
}

/* $82:DBF3: thrown high, still burning. */
static RecompReturn BurntStart(CpuState *cpu) {
    LdaImm(cpu, 0xdbf3, 0x79);
    Pha(cpu, 0xdbf6);
    LdaImm(cpu, 0xdbf7, 0x900);
    LdxImm(cpu, 0xdbfa, 0x680);
    Bra(cpu, 0xdbfd);
    return BlownAwayStart(cpu);
}

/* $82:DBFF: thrown a little less high. */
static RecompReturn ShockedStart(CpuState *cpu) {
    LdaImm(cpu, 0xdbff, 0x7b);
    Pha(cpu, 0xdc02);
    LdaImm(cpu, 0xdc03, 0x800);
    LdxImm(cpu, 0xdc06, 0x500);
    return BlownAwayStart(cpu);
}

/* $82:DC09: A = lift, X = speed; the sound is on the stack. */
static RecompReturn BlownAwayStart(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xdc09, LaunchAlong));
    LdxDp(cpu, 0xdc0c, HIT_PLAYER);
    SetAbsX(cpu, 0xdc0e, PLAYER_POSE, POSE_BLOWN);
    StzAbsX(cpu, 0xdc14, REACTION_LANDED);
    LdaLong(cpu, 0xdc17, EFFECT_GRAVITY);
    StaAbsX(cpu, 0xdc1b, PLAYER_GRAVITY);
    Pla(cpu, 0xdc1e);
    return JmlBody(cpu, 0xdc1f, KdcHleSoundEffectPlay);
}

/* $82:DC23: thrown very high. */
static RecompReturn WhirledStart(CpuState *cpu) {
    LdaImm(cpu, 0xdc23, 0x1000);
    LdxImm(cpu, 0xdc26, 0x3e8);
    GUEST_CALL(JsrBody(cpu, 0xdc29, LaunchAlong));
    LdxDp(cpu, 0xdc2c, HIT_PLAYER);
    SetAbsX(cpu, 0xdc2e, PLAYER_POSE, POSE_WHIRLED);
    SetAbsX(cpu, 0xdc34, PLAYER_LAYER, 6);
    LdaLong(cpu, 0xdc3a, EFFECT_GRAVITY);
    StaAbsX(cpu, 0xdc3e, PLAYER_GRAVITY);
    LdaImm(cpu, 0xdc41, 0x7d);
    return JmlBody(cpu, 0xdc44, KdcHleSoundEffectPlay);
}

/* $82:DC48: it lies there and nothing touches it. Its picture turns with the direction of the
 * wheel. */
static RecompReturn RunOverStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    IncAbs(cpu, 0xdc48, CONTACTS_OFF);
    LdxDp(cpu, 0xdc4b, HIT_PLAYER);
    StzAbsX(cpu, 0xdc4d, PLAYER_VELOCITY_X);
    StzAbsX(cpu, 0xdc50, PLAYER_VELOCITY_Y);
    StzAbsX(cpu, 0xdc53, PLAYER_VELOCITY_Z);
    SetAbsX(cpu, 0xdc56, PLAYER_STOPPED, 1);
    LdaLong(cpu, 0xdc5c, EFFECT_GRAVITY);
    StaAbsX(cpu, 0xdc60, PLAYER_GRAVITY);
    SetAbsX(cpu, 0xdc63, PLAYER_POSE, POSE_RUN_OVER);
    /* Direction of the other ball. */
    Txa(cpu, 0xdc69);
    EorImm(cpu, 0xdc6a, 2);
    Tax(cpu, 0xdc6d);
    LdaAbsX(cpu, 0xdc6e, PLAYER_HEADING);
    Tax(cpu, 0xdc71);
    LdaLongX(cpu, 0xdc72, HEADING_SIXTEENTHS);
    AndImm(cpu, 0xdc76, 0xff);
    LsrA(cpu, 0xdc79);
    Tax(cpu, 0xdc7a);
    LdaLongX(cpu, 0xdc7b, RUN_OVER_ARTS);
    AndImm(cpu, 0xdc7f, 0xff);
    LdxDp(cpu, 0xdc82, HIT_PLAYER);
    StaAbsX(cpu, 0xdc84, SPRITE_FRAME_A);
    SetAbsX(cpu, 0xdc87, SPRITE_FRAME_B, 0xffff);
    SetAbsX(cpu, 0xdc8d, SPRITE_BUCKET, 6);
    StaAbs(cpu, 0xdc93, BALL_PRIORITY);
    StaAbsX(cpu, 0xdc96, PLAYER_PRIORITY);
    LdaImm(cpu, 0xdc99, 2);
    JSL_AWAY(0xdc9c, AT(WaitFrames));
    return Rtl(cpu, 0xdca0);
    }
}

/* $82:DCB1: a block of ice: a small hop, then it slides and hardly bounces. */
static RecompReturn FrozenStart(CpuState *cpu) {
    LdaImm(cpu, 0xdcb1, 0x480);
    LdxImm(cpu, 0xdcb4, 0x340);
    GUEST_CALL(JsrBody(cpu, 0xdcb7, LaunchAlong));
    LdxDp(cpu, 0xdcba, HIT_PLAYER);
    SetAbsX(cpu, 0xdcbc, PLAYER_POSE, POSE_FROZEN);
    SetAbsX(cpu, 0xdcc2, PLAYER_LAYER, 0x17);
    StaAbsX(cpu, 0xdcc8, SPRITE_FRAME_A);
    SetAbsX(cpu, 0xdccb, SPRITE_FRAME_B, 0xffff);
    IncAbsX(cpu, 0xdcd1, IN_ICE_BLOCK);
    LdaLong(cpu, 0xdcd4, EFFECT_GRAVITY);
    StaAbsX(cpu, 0xdcd8, PLAYER_GRAVITY);
    LdaLong(cpu, 0xdcdb, FROZEN_BOUNCE_SPEED);
    StaAbsX(cpu, 0xdcdf, PLAYER_DEFAULT_BOUNCE_SPEED);
    LdaLong(cpu, 0xdce2, FROZEN_BOUNCE_HEIGHT);
    StaAbsX(cpu, 0xdce6, PLAYER_DEFAULT_BOUNCE_HEIGHT);
    LdaLong(cpu, 0xdce9, FROZEN_WALL_RESTITUTION_Z);
    StaAbsX(cpu, 0xdced, PLAYER_DEFAULT_WALL_RESTITUTION_Z);
    LdaImm(cpu, 0xdcf0, 0x7a);
    return JmlBody(cpu, 0xdcf3, KdcHleSoundEffectPlay);
}

/* $82:DCFD: it lies flat under the stone. */
static RecompReturn FlattenedStart(CpuState *cpu) {
    LdxDp(cpu, 0xdcfd, HIT_PLAYER);
    StzAbsX(cpu, 0xdcff, PLAYER_VELOCITY_X);
    StzAbsX(cpu, 0xdd02, PLAYER_VELOCITY_Y);
    StzAbsX(cpu, 0xdd05, PLAYER_VELOCITY_Z);
    SetAbsX(cpu, 0xdd08, PLAYER_POSE, POSE_FLATTENED);
    /* Direction of the other ball. */
    Txa(cpu, 0xdd0e);
    EorImm(cpu, 0xdd0f, 2);
    Tax(cpu, 0xdd12);
    LdaAbsX(cpu, 0xdd13, PLAYER_HEADING);
    Tax(cpu, 0xdd16);
    LdaLongX(cpu, 0xdd17, HEADING_SIXTEENTHS);
    AndImm(cpu, 0xdd1b, 0xff);
    LsrA(cpu, 0xdd1e);
    LsrA(cpu, 0xdd1f);
    LdxDp(cpu, 0xdd20, HIT_PLAYER);
    StaAbsX(cpu, 0xdd22, FLAT_FACING);
    StzAbsX(cpu, 0xdd25, REACTION_LANDED);
    StzAbs(cpu, 0xdd28, FLAT_STEP);
    SetAbs(cpu, 0xdd2b, CONTACTS_OFF, 1);
    SetAbsX(cpu, 0xdd31, PLAYER_PRIORITY, 6);
    return Rtl(cpu, 0xdd37);
}

/* $82:DD38: no ability leads here. */
static RecompReturn UnusedStart(CpuState *cpu) {
    return Rtl(cpu, 0xdd38);
}

/* $82:DD39: a foe throws the ball along its heading. */
static RecompReturn FlungStart(CpuState *cpu) {
    enum { DIRECTION = 0x00, NEW_VELOCITY_X = 0xb6 };
    LdxDp(cpu, 0xdd39, HIT_PLAYER);
    LdaAbsX(cpu, 0xdd3b, PLAYER_HEADING);
    StaDp(cpu, 0xdd3e, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xdd40, AT(KdcHleCosine)));
    LdxImm(cpu, 0xdd44, 0x474);
    GUEST_CALL(JslGuest(cpu, 0xdd47, AT(KdcHleBallFixedMultiply)));
    StaDp(cpu, 0xdd4b, NEW_VELOCITY_X);
    LdaDp(cpu, 0xdd4d, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xdd4f, AT(KdcHleSine)));
    LdxImm(cpu, 0xdd53, 0x474);
    GUEST_CALL(JslGuest(cpu, 0xdd56, AT(KdcHleBallFixedMultiply)));
    LdxDp(cpu, 0xdd5a, HIT_PLAYER);
    StaAbsX(cpu, 0xdd5c, PLAYER_VELOCITY_Y);
    LdaDp(cpu, 0xdd5f, NEW_VELOCITY_X);
    StaAbsX(cpu, 0xdd61, PLAYER_VELOCITY_X);
    SetAbsX(cpu, 0xdd64, PLAYER_VELOCITY_Z, 0x880);
    SetAbsX(cpu, 0xdd6a, PLAYER_AIRBORNE, 1);
    SetAbsX(cpu, 0xdd70, PLAYER_POSE, POSE_KNOCKED);
    LdaLong(cpu, 0xdd76, EFFECT_GRAVITY);
    StaAbs(cpu, 0xdd7a, GRAVITY);
    StaAbsX(cpu, 0xdd7d, PLAYER_GRAVITY);
    StzAbsX(cpu, 0xdd80, PLAYER_HIT_EFFECT_OBJECT);
    SetAbsX(cpu, 0xdd83, REACTION_TIME, 1);
    SetAbsX(cpu, 0xdd89, SPRITE_FRAME_A, 0);
    StaAbsX(cpu, 0xdd8f, PLAYER_LAYER);
    return Rtl(cpu, 0xdd92);
}

/* $82:DD93: by a ball without an ability: it only shows. A needle makes a sound. */
static RecompReturn KnockedStart(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxDp(cpu, 0xdd93, HIT_PLAYER);
    IncAbsX(cpu, 0xdd95, PLAYER_MISSES);
    SetAbsX(cpu, 0xdd98, PLAYER_LAYER, 0);
    SetAbsX(cpu, 0xdd9e, PLAYER_POSE, POSE_KNOCKED);
    LdaLong(cpu, 0xdda4, EFFECT_GRAVITY);
    StaAbs(cpu, 0xdda8, GRAVITY);
    StaAbsX(cpu, 0xddab, PLAYER_GRAVITY);
    StzAbsX(cpu, 0xddae, PLAYER_HIT_EFFECT_OBJECT);
    /* Palette 3 or 4: the player's own color. */
    Txa(cpu, 0xddb1);
    LsrA(cpu, 0xddb2);
    AddImm(cpu, 0xddb3, 3);
    JSL_AWAY(0xddb7, AT(PaletteLoad));
    LdaAbs(cpu, 0xddbb, PLAYER_EFFECT);
    CmpImm(cpu, 0xddbe, NEEDLE);
    if (!Beq(cpu, 0xddc1)) {
        LdaAbs(cpu, 0xddc3, PLAYER_EFFECT + PLAYER_2);
        CmpImm(cpu, 0xddc6, NEEDLE);
        if (Bne(cpu, 0xddc9)) return Rtl(cpu, 0xddd2);
    }
    GUEST_CALL(PlaySound(cpu, 0xddcb, 0x6f));
    return Rtl(cpu, 0xddd2);
    }
}

/* $82:DDD3: the water around the ball froze: it stays there. */
static RecompReturn IcedInStart(CpuState *cpu) {
    LdxDp(cpu, 0xddd3, HIT_PLAYER);
    StzAbsX(cpu, 0xddd5, PLAYER_GRAVITY);
    StzAbsX(cpu, 0xddd8, PLAYER_VELOCITY_X);
    StzAbsX(cpu, 0xdddb, PLAYER_VELOCITY_Y);
    StzAbsX(cpu, 0xddde, PLAYER_VELOCITY_Z);
    IncAbsX(cpu, 0xdde1, PLAYER_HIT_EFFECT_OBJECT);
    SetAbsX(cpu, 0xdde4, PLAYER_POSE, POSE_ICED_IN);
    SetAbsX(cpu, 0xddea, PLAYER_LAYER, 0);
    return Rtl(cpu, 0xddf0);
}

/* $82:DDF1: A = lift, X = speed: throw the ball of HIT_PLAYER the way it moves. */
static RecompReturn LaunchAlong(CpuState *cpu) {
    enum { DIRECTION = 0x00, LIFT = 0x02, SPEED = 0x04, NEW_VELOCITY_X = 0xb6 };
    StxDp(cpu, 0xddf1, SPEED);
    StaDp(cpu, 0xddf3, LIFT);
    LdxDp(cpu, 0xddf5, HIT_PLAYER);
    LdaAbsX(cpu, 0xddf7, PLAYER_VELOCITY_X);
    LdyAbsX(cpu, 0xddfa, PLAYER_VELOCITY_Y);
    Tyx(cpu, 0xddfd);
    GUEST_CALL(JslGuest(cpu, 0xddfe, AT(KdcHleDirection)));
    StaDp(cpu, 0xde02, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xde04, AT(KdcHleCosine)));
    LdxDp(cpu, 0xde08, SPEED);
    GUEST_CALL(JslGuest(cpu, 0xde0a, AT(KdcHleBallFixedMultiply)));
    StaDp(cpu, 0xde0e, NEW_VELOCITY_X);
    LdaDp(cpu, 0xde10, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xde12, AT(KdcHleSine)));
    LdxDp(cpu, 0xde16, SPEED);
    GUEST_CALL(JslGuest(cpu, 0xde18, AT(KdcHleBallFixedMultiply)));
    LdxDp(cpu, 0xde1c, HIT_PLAYER);
    StaAbsX(cpu, 0xde1e, PLAYER_VELOCITY_Y);
    LdaDp(cpu, 0xde21, NEW_VELOCITY_X);
    StaAbsX(cpu, 0xde23, PLAYER_VELOCITY_X);
    LdaDp(cpu, 0xde26, LIFT);
    StaAbsX(cpu, 0xde28, PLAYER_VELOCITY_Z);
    SetAbsX(cpu, 0xde2b, PLAYER_AIRBORNE, 1);
    return Rts(cpu, 0xde31);
}

/* $82:DE32: one frame of the reaction in LAST_EFFECT, after the ball's step. One that has just
 * gone under water is over. */
static RecompReturn ReactionUpdate(CpuState *cpu) {
    LdaAbs(cpu, 0xde32, LAST_EFFECT);
    SubImm(cpu, 0xde35, BURNT);
    if (!Bmi(cpu, 0xde39)) {
        LdxAbs(cpu, 0xde3b, IN_WATER);
        if (!Beq(cpu, 0xde3e)) {
            LdxAbs(cpu, 0xde40, OLD_IN_WATER);
            if (!Bne(cpu, 0xde43)) {
                GUEST_CALL(JsrBody(cpu, 0xde45, ReactionDrowns));
                LdaAbs(cpu, 0xde48, LAST_EFFECT);
            }
        }
        LdxAbs(cpu, 0xde4b, AIRBORNE);
        if (Bne(cpu, 0xde4e)) goto in_the_air;
        JmpAbs(cpu, 0xde50);
    } else {
        return Rtl(cpu, 0xde53);
    in_the_air:
        CmpImm(cpu, 0xde54, REACTION_KINDS);
        while (Bcs(cpu, 0xde57)) {}
        AslA(cpu, 0xde59);
        Tax(cpu, 0xde5a);
        return JmpTableAway(cpu, 0xde5b, AIR_ROUTINES);
    }
    CmpImm(cpu, 0xdfc8, REACTION_KINDS);
    while (Bcs(cpu, 0xdfcb)) {}
    AslA(cpu, 0xdfcd);
    Tax(cpu, 0xdfce);
    return JmpTableAway(cpu, 0xdfcf, GROUND_ROUTINES);
}

/* $82:DE73: burnt or shocked: 40 frames on the ground after landing, then it gets up.
 * REACTION_LANDED: landed. */
static RecompReturn BlownAwayFlies(CpuState *cpu) {
    LdaAbs(cpu, 0xde73, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xde76)) {
        return JmlBody(cpu, 0xde78, AirbornePlain);
    }
    LdxAbs(cpu, 0xde7c, LIVE_PLAYER);
    LdaAbsX(cpu, 0xde7f, REACTION_LANDED);
    if (!Bne(cpu, 0xde82)) {
        LdaAbs(cpu, 0xde84, LANDED);
        if (!Beq(cpu, 0xde87)) {
            StaAbsX(cpu, 0xde89, REACTION_LANDED);
            SetAbsX(cpu, 0xde8c, PLAYER_POSE, POSE_BLOWN_DOWN);
            GUEST_CALL(CreateTask(cpu, 0xde92, TASK_COOL_DOWN));
            LdaAbs(cpu, 0xde99, LIVE_PLAYER);
            StaAbsY(cpu, 0xde9c, TASK_WORD_B);
            LdaImm(cpu, 0xde9f, TASK_LANDING_PUFF);
            GUEST_CALL(JslGuest(cpu, 0xdea2, AT(KdcHleTaskCreateWorld)));
            LdaAbs(cpu, 0xdea6, LIVE_PLAYER);
            StaAbsY(cpu, 0xdea9, TASK_PLAYER);
            Tax(cpu, 0xdeac);
            SetAbsX(cpu, 0xdead, REACTION_TIME, 0x28);
            Bra(cpu, 0xdeb3);
        }
    } else {
        DecAbsX(cpu, 0xdeb5, REACTION_TIME);
        if (!Bpl(cpu, 0xdeb8)) {
            SetAbsX(cpu, 0xdeba, PLAYER_POSE, POSE_ROLLING);
            ReactionOver(cpu, 0xdec0);
        }
    }
    return Rtl(cpu, 0xdecf);
}

/* $82:DED0: over when it lands or meets a special floor. */
static RecompReturn WhirledFlies(CpuState *cpu) {
    LdaAbs(cpu, 0xded0, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xded3)) {
        return JmlBody(cpu, 0xded5, AirbornePlain);
    }
    LdaAbs(cpu, 0xded9, LANDED);
    OraAbs(cpu, 0xdedc, SPECIAL_FLOOR_EVENT);
    if (!Beq(cpu, 0xdedf)) {
        LdxAbs(cpu, 0xdee1, LIVE_PLAYER);
        SetAbsX(cpu, 0xdee4, PLAYER_POSE, POSE_ROLLING);
        ReactionOver(cpu, 0xdeea);
    }
    return Rtl(cpu, 0xdef9);
}

/* $82:DEFA: nothing. */
static RecompReturn RunOverFlies(CpuState *cpu) {
    return Rtl(cpu, 0xdefa);
}

/* $82:DEFB: nothing. */
static RecompReturn FrozenFlies(CpuState *cpu) {
    return Rtl(cpu, 0xdefb);
}

/* $82:DEFC: it falls along with the stone. Afterwards it is an ordinary ball that cannot be
 * touched for 30 frames. */
static RecompReturn FlattenedFlies(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xdefc, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xdeff)) {
        LdaAbs(cpu, 0xdf01, AIRBORNE);
        CmpAbs(cpu, 0xdf04, OLD_AIRBORNE);
        if (!Bne(cpu, 0xdf07)) {
            LdxAbs(cpu, 0xdf09, LIVE_PLAYER);
            DecAbsX(cpu, 0xdf0c, REACTION_TIME);
            if (!Bne(cpu, 0xdf0f)) {
                StzAbs(cpu, 0xdf11, CONTACTS_OFF);
                StzAbs(cpu, 0xdf14, LAST_EFFECT);
            }
            return JmlTo(cpu, 0xdf17, AT(AirbornePlain));
        }
        /* The ball leaves the ground: the reaction ends here. */
        LdaLong(cpu, 0xdf1b, EFFECT_GRAVITY);
        StaAbs(cpu, 0xdf1f, GRAVITY);
        SetAbs(cpu, 0xdf22, ACTIVE_EFFECT, NO_EFFECT);
        LdxAbs(cpu, 0xdf28, LIVE_PLAYER);
        SetAbsX(cpu, 0xdf2b, PLAYER_POSE, POSE_ROLLING);
        StzAbsX(cpu, 0xdf31, PLAYER_REACTION);
        SetAbs(cpu, 0xdf34, BALL_LAYER, 0);
        SetAbsX(cpu, 0xdf3a, REACTION_TIME, 0x1e);
        LdaImm(cpu, 0xdf40, 3);
        LdxAbs(cpu, 0xdf43, WAITING_INDEX);
        if (!Beq(cpu, 0xdf46)) LdaImm(cpu, 0xdf48, 4);
        JSL_AWAY(0xdf4b, AT(PaletteLoad));
        return JmlTo(cpu, 0xdf4f, AT(AirbornePlain));
    }
    LdaAbs(cpu, 0xdf53, LANDED);
    if (!Beq(cpu, 0xdf56)) {
        StzAbs(cpu, 0xdf58, VELOCITY_Z);
        StzAbs(cpu, 0xdf5b, AIRBORNE);
        return Rtl(cpu, 0xdf5e);
    }
    /* The stone is the ball on turn. */
    LdxAbs(cpu, 0xdf5f, TURN_PLAYER);
    LdyAbs(cpu, 0xdf62, LIVE_PLAYER);
    LdaAbsX(cpu, 0xdf65, PLAYER_VELOCITY_Z);
    StaAbsY(cpu, 0xdf68, VELOCITY_Z);
    return Rtl(cpu, 0xdf6b);
    }
}

/* $82:DF6C: nothing. */
static RecompReturn UnusedFlies(CpuState *cpu) {
    return Rtl(cpu, 0xdf6c);
}

/* $82:DF6D: over when it lands. */
static RecompReturn FlungFlies(CpuState *cpu) {
    LdxAbs(cpu, 0xdf6d, LIVE_PLAYER);
    LdaAbsX(cpu, 0xdf70, REACTION_TIME);
    if (!Beq(cpu, 0xdf73)) {
        DecAbsX(cpu, 0xdf75, REACTION_TIME);
        Bra(cpu, 0xdf78);
    } else {
        LdaAbs(cpu, 0xdf7a, LANDED);
        if (!Beq(cpu, 0xdf7d)) {
            SetAbsX(cpu, 0xdf7f, PLAYER_POSE, POSE_ROLLING);
            SetAbs(cpu, 0xdf85, BALL_LAYER, 0);
            SetAbs(cpu, 0xdf8b, LAST_EFFECT, NO_EFFECT);
            StaAbs(cpu, 0xdf91, ACTIVE_EFFECT);
        }
    }
    return Rtl(cpu, 0xdf94);
}

/* $82:DF95: over at once. */
static RecompReturn KnockedFlies(CpuState *cpu) {
    SetAbs(cpu, 0xdf95, LAST_EFFECT, NO_EFFECT);
    StaAbs(cpu, 0xdf9b, ACTIVE_EFFECT);
    return Rtl(cpu, 0xdf9e);
}

/* $82:DF9F: until the ice melts. */
static RecompReturn IcedInFlies(CpuState *cpu) {
    LdaAbs(cpu, 0xdf9f, WATER_FROZEN);
    if (!Bne(cpu, 0xdfa2)) {
        LdaLong(cpu, 0xdfa4, EFFECT_GRAVITY);
        StaAbs(cpu, 0xdfa8, GRAVITY);
        StzAbs(cpu, 0xdfab, HIT_EFFECT_OBJECT);
        SetAbs(cpu, 0xdfae, LAST_EFFECT, NO_EFFECT);
        StaAbs(cpu, 0xdfb4, ACTIVE_EFFECT);
        LdxAbs(cpu, 0xdfb7, LIVE_PLAYER);
        SetAbsX(cpu, 0xdfba, PLAYER_POSE, POSE_ROLLING);
        StzAbsX(cpu, 0xdfc0, PLAYER_REACTION);
        return JmlBody(cpu, 0xdfc3, AirbornePlain);
    }
    return Rtl(cpu, 0xdfc7);
}

/* $82:DFE6: it gets up when its time is over. */
static RecompReturn BlownAwayOnGround(CpuState *cpu) {
    LdaAbs(cpu, 0xdfe6, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xdfe9)) return Rtl(cpu, 0xdfeb);
    LdxAbs(cpu, 0xdfec, LIVE_PLAYER);
    DecAbsX(cpu, 0xdfef, REACTION_TIME);
    if (!Bpl(cpu, 0xdff2)) {
        SetAbsX(cpu, 0xdff4, PLAYER_POSE, POSE_ROLLING);
        ReactionOver(cpu, 0xdffa);
    }
    return Rtl(cpu, 0xe009);
}

/* $82:E00A: nothing. */
static RecompReturn WhirledOnGround(CpuState *cpu) {
    return Rtl(cpu, 0xe00a);
}

/* $82:E00B: nothing. */
static RecompReturn RunOverOnGround(CpuState *cpu) {
    return Rtl(cpu, 0xe00b);
}

/* $82:E00C: nothing. */
static RecompReturn FrozenOnGround(CpuState *cpu) {
    return Rtl(cpu, 0xe00c);
}

/* $82:E00D: by step: under the stone, the stone leaps off, the ball comes free. */
static RecompReturn FlattenedOnGround(CpuState *cpu) {
    LdaAbs(cpu, 0xe00d, ACTIVE_EFFECT);
    if (!Bne(cpu, 0xe010)) return Rtl(cpu, 0xe012);
    LdaAbs(cpu, 0xe013, FLAT_STEP);
    CmpImm(cpu, 0xe016, 4);
    while (Bcs(cpu, 0xe019)) {}
    AslA(cpu, 0xe01b);
    Tax(cpu, 0xe01c);
    return JmpTableAway(cpu, 0xe01d, FLATTENED_ROUTINES);
}

/* $82:E028: once the stone has landed all stands still for 90 frames, then the stone leaps up. */
static RecompReturn FlattenedStoneLands(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdxAbs(cpu, 0xe028, LIVE_PLAYER);
    LdaAbsX(cpu, 0xe02b, REACTION_LANDED);
    /* Not landed yet. */
    if (!Bne(cpu, 0xe02e)) {
        JmpAbs(cpu, 0xe030);
        return FlattenedStays(cpu);
    }
    LdaImm(cpu, 0xe033, 0x5a);
    JSR_AWAY(0xe036, AT(FlatHold));
    LdxAbs(cpu, 0xe039, LIVE_PLAYER);
    SetAbsX(cpu, 0xe03c, PLAYER_POSE, POSE_FLAT_JUMP);
    SetAbsX(cpu, 0xe042, REACTION_TIME, 0xb);
    LdxAbs(cpu, 0xe048, TURN_PLAYER);
    /* The ball on turn is the stone. */
    SetAbsX(cpu, 0xe04b, PLAYER_VELOCITY_Z, 0xa00);
    IncAbsX(cpu, 0xe051, PLAYER_AIRBORNE);
    IncAbs(cpu, 0xe054, FLAT_STEP);
    Bra(cpu, 0xe057);
    return FlattenedStays(cpu);
    }
}

/* $82:E059: slow motion while the stone rises, then it hops on along its heading. If the ball
 * moves again it is free at once. */
static RecompReturn FlattenedStoneLeaps(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xe059, VELOCITY_X);
    OraAbs(cpu, 0xe05c, VELOCITY_Y);
    if (!Beq(cpu, 0xe05f)) {
        JmpAbs(cpu, 0xe061);
    } else {
        LdyAbs(cpu, 0xe064, LIVE_PLAYER);
        LdaAbsY(cpu, 0xe067, REACTION_TIME);
        Tax(cpu, 0xe06a);
        LdaLongX(cpu, 0xe06b, FLAT_JUMP_HOLDS);
        AndImm(cpu, 0xe06f, 0xff);
        if (!Beq(cpu, 0xe072)) {
            JSR_AWAY(0xe074, AT(FlatHold));
            LdyAbs(cpu, 0xe077, LIVE_PLAYER);
        }
        DecTask(cpu, 0xe07a, REACTION_TIME);
        if (Bne(cpu, 0xe07e)) return FlattenedStays(cpu);
        LdaImm(cpu, 0xe080, 0x10);
        JSR_AWAY(0xe083, AT(FlatHold));
        LdxAbs(cpu, 0xe086, TURN_PLAYER);
        LdaAbsX(cpu, 0xe089, PLAYER_HEADING);
        GUEST_CALL(JslGuest(cpu, 0xe08c, AT(KdcHleCosine)));
        LdxImm(cpu, 0xe090, 0x44c);
        GUEST_CALL(JslGuest(cpu, 0xe093, AT(KdcHleBallFixedMultiply)));
        LdxAbs(cpu, 0xe097, TURN_PLAYER);
        StaAbsX(cpu, 0xe09a, PLAYER_VELOCITY_X);
        LdaAbsX(cpu, 0xe09d, PLAYER_HEADING);
        GUEST_CALL(JslGuest(cpu, 0xe0a0, AT(KdcHleSine)));
        LdxImm(cpu, 0xe0a4, 0x44c);
        GUEST_CALL(JslGuest(cpu, 0xe0a7, AT(KdcHleBallFixedMultiply)));
        LdxAbs(cpu, 0xe0ab, TURN_PLAYER);
        StaAbsX(cpu, 0xe0ae, PLAYER_VELOCITY_Y);
        IncAbs(cpu, 0xe0b1, FLAT_STEP);
        LdxAbs(cpu, 0xe0b4, LIVE_PLAYER);
        SetAbsX(cpu, 0xe0b7, PLAYER_POSE, POSE_FLAT_LAND);
        return FlattenedStays(cpu);
    }
    /* Free: an ordinary ball in its own color. */
    LdaLong(cpu, 0xe0c1, EFFECT_GRAVITY);
    StaAbs(cpu, 0xe0c5, GRAVITY);
    SetAbs(cpu, 0xe0c8, ACTIVE_EFFECT, NO_EFFECT);
    StaAbs(cpu, 0xe0ce, LAST_EFFECT);
    LdxAbs(cpu, 0xe0d1, LIVE_PLAYER);
    SetAbsX(cpu, 0xe0d4, PLAYER_POSE, POSE_ROLLING);
    StzAbsX(cpu, 0xe0da, PLAYER_REACTION);
    SetAbs(cpu, 0xe0dd, BALL_LAYER, 0);
    LdaImm(cpu, 0xe0e3, 3);
    LdxAbs(cpu, 0xe0e6, WAITING_INDEX);
    if (!Beq(cpu, 0xe0e9)) LdaImm(cpu, 0xe0eb, 4);
    return JmlTo(cpu, 0xe0ee, AT(PaletteLoad));
    }
}

/* $82:E0BD: the shot goes on. */
static RecompReturn FlattenedStays(CpuState *cpu) {
    StzAbs(cpu, 0xe0bd, STOPPED);
    return FlattenedDone(cpu);
}

/* $82:E0C0: nothing. */
static RecompReturn FlattenedDone(CpuState *cpu) {
    return Rtl(cpu, 0xe0c0);
}

/* $82:E0F2: A frames in which only pictures move. */
static RecompReturn FlatHold(CpuState *cpu) {
    GUEST_RESUMABLE {
    do {
        Pha(cpu, 0xe0f2);
        LdxAbs(cpu, 0xe0f3, TURN_PLAYER);
        GUEST_CALL(JsrBody(cpu, 0xe0f6, BallOcclusionAgain));
        LdxAbs(cpu, 0xe0f9, WAITING_PLAYER);
        GUEST_CALL(JsrBody(cpu, 0xe0fc, BallOcclusionAgain));
        JSL_AWAY(0xe0ff, AT(WaitForFrame));
        Pla(cpu, 0xe103);
        DecA(cpu, 0xe104);
    } while (Bne(cpu, 0xe105));
    return Rts(cpu, 0xe107);
    }
}

/* $82:E108: X = player: is the ball hidden by something? The height is replaced by the place
 * on the screen before it is used. */
static RecompReturn BallOcclusionAgain(CpuState *cpu) {
    enum {
        DP_COURSE_X = 0x40, DP_COURSE_Y = 0x44, DP_POINT_X = 0x48, DP_POINT_Y = 0x4a, DP_BUCKET = 0x4c,
        HEIGHT_FRACTION = 0x48, HEIGHT_LEVEL = 0x4a,
    };
    LdaAbsX(cpu, 0xe108, PLAYER_Z_FRACTION);
    StaDp(cpu, 0xe10b, HEIGHT_FRACTION);
    LdaAbsX(cpu, 0xe10d, PLAYER_Z_LEVEL);
    StaDp(cpu, 0xe110, HEIGHT_LEVEL);
    Txa(cpu, 0xe112);
    AddImm(cpu, 0xe113, 0);
    Tax(cpu, 0xe117);
    LdaAbsX(cpu, 0xe118, PLAYER_X_FRACTION);
    StaDp(cpu, 0xe11b, DP_COURSE_X);
    LdaAbsX(cpu, 0xe11d, PLAYER_X_CELL);
    StaDp(cpu, 0xe120, DP_COURSE_X + 2);
    LdaAbsX(cpu, 0xe122, PLAYER_Y_FRACTION);
    StaDp(cpu, 0xe125, DP_COURSE_Y);
    LdaAbsX(cpu, 0xe127, PLAYER_Y_CELL);
    StaDp(cpu, 0xe12a, DP_COURSE_Y + 2);
    LdaAbsX(cpu, 0xe12c, PLAYER_PRIORITY);
    StaDp(cpu, 0xe12f, DP_BUCKET);
    LdaAbsX(cpu, 0xe131, PLAYER_VIEW_X);
    StaDp(cpu, 0xe134, DP_POINT_X);
    LdaAbs(cpu, 0xe136, COURSE_PIXEL_HEIGHT);
    SubAbsX(cpu, 0xe139, PLAYER_VIEW_Y);
    StaDp(cpu, 0xe13d, DP_POINT_Y);
    Phx(cpu, 0xe13f);
    GUEST_CALL(JslGuest(cpu, 0xe140, AT(KdcHleOccluderBucket)));
    if (!Bcc(cpu, 0xe144)) {
        Plx(cpu, 0xe146);
        Pha(cpu, 0xe147);
        LdaAbs(cpu, 0xe148, OCCLUDER_HIT_COUNT);
        StaAbsX(cpu, 0xe14b, PLAYER_OCCLUDER_HITS);
        Pla(cpu, 0xe14e);
        StaAbsX(cpu, 0xe14f, PLAYER_PRIORITY);
        StaAbsX(cpu, 0xe152, SPRITE_BUCKET);
        return Rts(cpu, 0xe155);
    }
    Plx(cpu, 0xe156);
    return Rts(cpu, 0xe157);
}

/* $82:E164: over. */
static RecompReturn UnusedOnGround(CpuState *cpu) {
    SetAbs(cpu, 0xe164, ACTIVE_EFFECT, NO_EFFECT);
    StaAbs(cpu, 0xe16a, LAST_EFFECT);
    return Rtl(cpu, 0xe16d);
}

/* $82:E16E: over. */
static RecompReturn FlungOnGround(CpuState *cpu) {
    SetAbs(cpu, 0xe16e, ACTIVE_EFFECT, NO_EFFECT);
    StaAbs(cpu, 0xe174, LAST_EFFECT);
    return Rtl(cpu, 0xe177);
}

/* $82:E178: over. */
static RecompReturn KnockedOnGround(CpuState *cpu) {
    SetAbs(cpu, 0xe178, ACTIVE_EFFECT, NO_EFFECT);
    StaAbs(cpu, 0xe17e, LAST_EFFECT);
    return Rtl(cpu, 0xe181);
}

/* $82:E182: until the ice melts. */
static RecompReturn IcedInOnGround(CpuState *cpu) {
    LdaAbs(cpu, 0xe182, WATER_FROZEN);
    if (!Bne(cpu, 0xe185)) {
        LdaLong(cpu, 0xe187, EFFECT_GRAVITY);
        StaAbs(cpu, 0xe18b, GRAVITY);
        StzAbs(cpu, 0xe18e, HIT_EFFECT_OBJECT);
        SetAbs(cpu, 0xe191, ACTIVE_EFFECT, NO_EFFECT);
        StaAbs(cpu, 0xe197, LAST_EFFECT);
        LdxAbs(cpu, 0xe19a, LIVE_PLAYER);
        SetAbsX(cpu, 0xe19d, PLAYER_POSE, POSE_ROLLING);
        StzAbsX(cpu, 0xe1a3, PLAYER_REACTION);
    }
    return Rtl(cpu, 0xe1a6);
}

/* $82:E1A7: over, under water. */
static RecompReturn ReactionDrowns(CpuState *cpu) {
    LdxAbs(cpu, 0xe1a7, LIVE_PLAYER);
    IncAbsX(cpu, 0xe1aa, PLAYER_MISSES);
    StzAbsX(cpu, 0xe1ad, IN_ICE_BLOCK);
    SetAbsX(cpu, 0xe1b0, PLAYER_POSE, POSE_IN_WATER);
    ReactionOver(cpu, 0xe1b6);
    return Rts(cpu, 0xe1c5);
}

/* $82:E1C6: a frozen ball that is hit by fire or a spark thaws first. X = player, A = reaction. */
static RecompReturn ThawWait(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdyAbsX(cpu, 0xe1c6, PLAYER_EFFECT);
    CpyImm(cpu, 0xe1c9, FROZEN);
    if (!Bne(cpu, 0xe1cc)) {
        CmpImm(cpu, 0xe1ce, BURNT);
        if (!Beq(cpu, 0xe1d1)) {
            CmpImm(cpu, 0xe1d3, SHOCKED);
            if (Bne(cpu, 0xe1d6)) return Rts(cpu, 0xe1ed);
        }
        SetAbsX(cpu, 0xe1d8, PLAYER_POSE, POSE_THAWING);
        /* FLAT_STEP is set when the ice has gone. */
        StzAbs(cpu, 0xe1de, FLAT_STEP);
        StzAbsX(cpu, 0xe1e1, IN_ICE_BLOCK);
        do {
            JSL_AWAY(0xe1e4, AT(WaitForFrame));
            LdaAbs(cpu, 0xe1e8, FLAT_STEP);
        } while (Beq(cpu, 0xe1eb));
    }
    return Rts(cpu, 0xe1ed);
    }
}

const KdcRoutine kdc_reactions_routines[] = {
    { 0x82db79, 3, 0, ReactionStartByAbility, NULL },
    { 0x82db9a, 0, 0, ReactionStart, RESUMES(0xdb9f) },
    { 0x82dbf3, 3, 0, BurntStart, NULL },
    { 0x82dbff, 3, 0, ShockedStart, NULL },
    { 0x82dc09, 3, 0, BlownAwayStart, NULL },
    { 0x82dc23, 3, 0, WhirledStart, NULL },
    { 0x82dc48, 3, 0, RunOverStart, RESUMES(0xdca0) },
    { 0x82dcb1, 3, 0, FrozenStart, NULL },
    { 0x82dcfd, 3, 0, FlattenedStart, NULL },
    { 0x82dd38, 3, 0, UnusedStart, NULL },
    { 0x82dd39, 3, 0, FlungStart, NULL },
    { 0x82dd93, 3, 0, KnockedStart, RESUMES(0xddbb) },
    { 0x82ddd3, 3, 0, IcedInStart, NULL },
    { 0x82ddf1, 2, 0, LaunchAlong, NULL },
    { 0x82de32, 3, 0, ReactionUpdate, NULL },
    { 0x82de73, 3, 0, BlownAwayFlies, NULL },
    { 0x82ded0, 3, 0, WhirledFlies, NULL },
    { 0x82defa, 3, 0, RunOverFlies, NULL },
    { 0x82defb, 3, 0, FrozenFlies, NULL },
    { 0x82defc, 3, 0, FlattenedFlies, RESUMES(0xdf4f) },
    { 0x82df6c, 3, 0, UnusedFlies, NULL },
    { 0x82df6d, 3, 0, FlungFlies, NULL },
    { 0x82df95, 3, 0, KnockedFlies, NULL },
    { 0x82df9f, 3, 0, IcedInFlies, NULL },
    { 0x82dfe6, 3, 0, BlownAwayOnGround, NULL },
    { 0x82e00a, 3, 0, WhirledOnGround, NULL },
    { 0x82e00b, 3, 0, RunOverOnGround, NULL },
    { 0x82e00c, 3, 0, FrozenOnGround, NULL },
    { 0x82e00d, 3, 0, FlattenedOnGround, NULL },
    { 0x82e028, 3, 0, FlattenedStoneLands, RESUMES(0xe039) },
    { 0x82e059, 3, 0, FlattenedStoneLeaps, RESUMES(0xe077, 0xe086) },
    { 0x82e0bd, 3, 0, FlattenedStays, NULL },
    { 0x82e0c0, 3, 0, FlattenedDone, NULL },
    { 0x82e0f2, 2, 0, FlatHold, RESUMES(0xe103) },
    { 0x82e108, 2, 0, BallOcclusionAgain, NULL },
    { 0x82e164, 3, 0, UnusedOnGround, NULL },
    { 0x82e16e, 3, 0, FlungOnGround, NULL },
    { 0x82e178, 3, 0, KnockedOnGround, NULL },
    { 0x82e182, 3, 0, IcedInOnGround, NULL },
    { 0x82e1a7, 2, 0, ReactionDrowns, NULL },
    { 0x82e1c6, 2, 0, ThawWait, RESUMES(0xe1e8) },
};
const unsigned kdc_reactions_routine_count =
    sizeof(kdc_reactions_routines) / sizeof(kdc_reactions_routines[0]);

/* The rest of the per-frame sprite path: OAM finish ($80:8866), ball and
 * course-object submission ($81:9FC3-$81:AF81) and occluder lookup
 * ($82:E608-$82:E69F). They sit on either side of the recovered sprite queue
 * and call its recovered entries through ordinary guest frames. */
#include "decomp_sprite_finish.h"

#include "course_sprites.h"
#include "decomp_65816.h"

#define SPRITE_ENQUEUE 0x808b09u
#define SPRITE_QUEUE_CONSUME 0x808c08u
#define COURSE_ACTOR_SUBMIT 0x809ebdu
#define TERRAIN_OCCLUSION 0x8798c9u      /* returns A = queue bucket */

enum {
    SCREEN_FLIP_HEIGHT = 0x8b9a,
    CAMERA_X = 0x38ac,
    CAMERA_Y = 0x38ae,
    TERRAIN_BUCKETS_ENABLED = 0xed07,

    /* Direct page shared with the queue and the occlusion classifier. */
    DP_LAYOUT = 0xc0,
    DP_SCREEN_X = 0xc2,
    DP_COURSE_X = 0x40, DP_COURSE_X_HIGH = 0x42,
    DP_COURSE_Y = 0x44, DP_COURSE_Y_HIGH = 0x46,
};

static void ObserveSubmit(CpuState *cpu, uint16_t pc) {
    GuestBoundary(cpu, pc);
    KdcObserveProjection(cpu, 0x810000u | pc);
}

/* ---- Terrain occlusion ----------------------------------------------------- */

/* $87:99DE. A = 1 if the course point at $40 has X below $48 and Y at or above $4C. */
static RecompReturn IsBeforeCorner(CpuState *cpu) {
    enum { CORNER_X = 0x48, CORNER_X_HIGH = 0x4a, CORNER_Y = 0x4c, CORNER_Y_HIGH = 0x4e };
    LdaDp(cpu, 0x99de, DP_COURSE_X_HIGH);
    CmpDp(cpu, 0x99e0, CORNER_X_HIGH);
    if (!Bne(cpu, 0x99e2)) {
        LdaDp(cpu, 0x99e4, DP_COURSE_X);
        CmpDp(cpu, 0x99e6, CORNER_X);
    }
    if (!Bcs(cpu, 0x99e8)) {
        LdaDp(cpu, 0x99ea, DP_COURSE_Y_HIGH);
        CmpDp(cpu, 0x99ec, CORNER_Y_HIGH);
        if (!Bne(cpu, 0x99ee)) {
            LdaDp(cpu, 0x99f0, DP_COURSE_Y);
            CmpDp(cpu, 0x99f2, CORNER_Y);
        }
        if (!Bcc(cpu, 0x99f4)) {
            LdaImm(cpu, 0x99f6, 1);
            return Rts(cpu, 0x99f9);
        }
    }
    LdaImm(cpu, 0x99fa, 0);
    return Rts(cpu, 0x99fd);
}

/* The corner of the object whose task offset is at `task`: 0.15625 cells to the side
 * of its center; 37 bytes. */
static RecompReturn IsBeforeObject(CpuState *cpu, uint16_t pc, uint16_t task) {
    LdyAbs(cpu, pc, task);
    LdaAbsY(cpu, (uint16_t)(pc + 0x03), 0x581c);
    Clc(cpu, (uint16_t)(pc + 0x06));
    AdcImm(cpu, (uint16_t)(pc + 0x07), 0x2800);
    StaDp(cpu, (uint16_t)(pc + 0x0a), 0x48);
    LdaAbsY(cpu, (uint16_t)(pc + 0x0c), 0x589c);
    AdcImm(cpu, (uint16_t)(pc + 0x0f), 0);
    StaDp(cpu, (uint16_t)(pc + 0x12), 0x4a);
    LdaAbsY(cpu, (uint16_t)(pc + 0x14), 0x591c);
    Sec(cpu, (uint16_t)(pc + 0x17));
    SbcImm(cpu, (uint16_t)(pc + 0x18), 0x2800);
    StaDp(cpu, (uint16_t)(pc + 0x1b), 0x4c);
    LdaAbsY(cpu, (uint16_t)(pc + 0x1d), 0x599c);
    SbcImm(cpu, (uint16_t)(pc + 0x20), 0);
    StaDp(cpu, (uint16_t)(pc + 0x23), 0x4e);
    GUEST_CALL(JsrBody(cpu, (uint16_t)(pc + 0x25), IsBeforeCorner));
    return RECOMP_RETURN_NORMAL;
}

/* $87:98C9. A = the bucket for the course point at $40 on a map with terrain buckets, by
 * its side of three corners: a base point and two moving objects. */
static RecompReturn TerrainOcclusion(CpuState *cpu) {
    enum { DP_SIDES = 0xb8, BASE = 0xed2f, FIRST_TASK = 0xed51, SECOND_TASK = 0xed53 };
    LdaDp(cpu, 0x98c9, DP_COURSE_X_HIGH);
    bool outside = Bmi(cpu, 0x98cb);
    if (!outside) {
        LdaDp(cpu, 0x98cd, DP_COURSE_Y_HIGH);
        outside = !Bpl(cpu, 0x98cf);
    }
    if (outside) {
        LdaImm(cpu, 0x98d1, 7);
        return Rtl(cpu, 0x98d4);
    }
    LdaAbs(cpu, 0x98d5, BASE);
    Clc(cpu, 0x98d8);
    AdcLong(cpu, 0x98d9, 0x87eee8);
    StaDp(cpu, 0x98dd, 0x48);
    LdaAbs(cpu, 0x98df, BASE + 2);
    AdcImm(cpu, 0x98e2, 0);
    StaDp(cpu, 0x98e5, 0x4a);
    LdaAbs(cpu, 0x98e7, BASE + 4);
    Sec(cpu, 0x98ea);
    SbcLong(cpu, 0x98eb, 0x87eee4);
    StaDp(cpu, 0x98ef, 0x4c);
    LdaAbs(cpu, 0x98f1, BASE + 6);
    SbcImm(cpu, 0x98f4, 0);
    StaDp(cpu, 0x98f7, 0x4e);
    GUEST_CALL(JsrBody(cpu, 0x98f9, IsBeforeCorner));
    StaDp(cpu, 0x98fc, DP_SIDES);                /* three for the base point */
    AslA(cpu, 0x98fe);
    Clc(cpu, 0x98ff);
    AdcDp(cpu, 0x9900, DP_SIDES);
    StaDp(cpu, 0x9902, DP_SIDES);
    GUEST_STEP(IsBeforeObject(cpu, 0x9904, FIRST_TASK));
    Clc(cpu, 0x992c);
    AdcDp(cpu, 0x992d, DP_SIDES);
    StaDp(cpu, 0x992f, DP_SIDES);
    GUEST_STEP(IsBeforeObject(cpu, 0x9931, SECOND_TASK));
    Clc(cpu, 0x9959);
    AdcDp(cpu, 0x995a, DP_SIDES);
    Tax(cpu, 0x995c);
    LdaLongX(cpu, 0x995d, 0x879965);
    AndImm(cpu, 0x9961, 0x00ff);
    return Rtl(cpu, 0x9964);
}

/* ---- OAM finish ---------------------------------------------------------- */

/* $80:8866. Drain the queue, park every unused OAM entry at Y=$E0, and flush
 * the partly filled byte of the high table. */
static RecompReturn OamFinish(CpuState *cpu) {
    enum {
        OAM_SHADOW = 0x0600, OAM_SHADOW_END = 0x0800,
        DP_OAM_NEXT = 0x2c, DP_HIGH_POINTER = 0x2e, DP_HIGH_BITS = 0x31,
        DP_OAM_NEXT_INITIAL = 0x32,
        STORES = 0x8887, STORES_END = 0x8a07,
    };
    Php(cpu, 0x8866);
    GUEST_CALL(JsrGuest(cpu, 0x8867, SPRITE_QUEUE_CONSUME));
    Phd(cpu, 0x886a);
    Pea(cpu, 0x886b, 0);
    Pld(cpu, 0x886e);

    /* The original jumps into a run of 128 stores, one per entry, by pushing
     * the address and executing RTS. */
    LdaDp(cpu, 0x886f, DP_OAM_NEXT);
    Sec(cpu, 0x8871);
    SbcImm(cpu, 0x8872, OAM_SHADOW);
    LsrA(cpu, 0x8875);
    LsrA(cpu, 0x8876);
    StaDp(cpu, 0x8877, DP_OAM_NEXT);
    AslA(cpu, 0x8879);
    AdcDp(cpu, 0x887a, DP_OAM_NEXT);
    AdcImm(cpu, 0x887c, STORES - 1);
    uint16_t pc = (uint16_t)(cpu->A + 1);
    Pha(cpu, 0x887f);
    Sep(cpu, 0x8880, 0x20);
    Rep(cpu, 0x8882, 0x10);
    LdaImm(cpu, 0x8884, 0xe0);
    (void)Rts(cpu, 0x8886);
    if (pc < STORES || pc > STORES_END || (pc - STORES) % 3 != 0)
        return GuestResumeOriginal(cpu, pc);
    for (; pc < STORES_END; pc += 3)
        StaAbs(cpu, pc, (uint16_t)(OAM_SHADOW + 1 + (pc - STORES) / 3 * 4));

    LdxDp(cpu, 0x8a07, DP_OAM_NEXT_INITIAL);
    StxDp(cpu, 0x8a09, DP_OAM_NEXT);
    /* A sentinel bit walks out of the accumulator when four entries are in. */
    LdaDp(cpu, 0x8a0b, DP_HIGH_BITS);
    CmpImm(cpu, 0x8a0d, 0x80);
    if (!Beq(cpu, 0x8a0f)) {
        do {
            LsrA(cpu, 0x8a11);
            LsrA(cpu, 0x8a12);
        } while (Bcc(cpu, 0x8a13));
        StaDpLong(cpu, 0x8a15, DP_HIGH_POINTER);
    }
    Pld(cpu, 0x8a17);
    Plp(cpu, 0x8a18);
    return Rtl(cpu, 0x8a19);
}

/* ---- Balls ---------------------------------------------------------------- */

/* Per-ball words, indexed by the player's word offset in X. */
enum {
    BALL_BUCKET = 0x0b1e,
    OVERLAY_SIDE = 0x6a98,           /* 0: before the ball, positive: after */
    OVERLAY_X = 0x6a9c, OVERLAY_Y = 0x6aa0, OVERLAY_LAYOUT = 0x6aa4,
};

/* $81:A0A0. Submit the overlay once and mark it consumed. */
static RecompReturn BallOverlaySubmit(CpuState *cpu) {
    LdaImm(cpu, 0xa0a0, 0xffff);
    StaAbsX(cpu, 0xa0a3, OVERLAY_SIDE);
    LdaAbsX(cpu, 0xa0a6, OVERLAY_X);
    StaDp(cpu, 0xa0a9, DP_SCREEN_X);
    LdaAbsX(cpu, 0xa0ab, OVERLAY_LAYOUT);
    StaDp(cpu, 0xa0ae, DP_LAYOUT);
    LdyAbsX(cpu, 0xa0b0, OVERLAY_Y);
    LdaAbsX(cpu, 0xa0b3, BALL_BUCKET);
    GUEST_CALL(JslGuest(cpu, 0xa0b6, SPRITE_ENQUEUE));
    return Rts(cpu, 0xa0ba);
}

/* $81:A08A */
static RecompReturn BallOverlayBefore(CpuState *cpu) {
    LdaAbsX(cpu, 0xa08a, OVERLAY_SIDE);
    if (!Bmi(cpu, 0xa08d) && !Bne(cpu, 0xa08f))
        GUEST_CALL(JsrBody(cpu, 0xa091, BallOverlaySubmit));
    return Rts(cpu, 0xa094);
}

/* $81:A095 */
static RecompReturn BallOverlayAfter(CpuState *cpu) {
    LdaAbsX(cpu, 0xa095, OVERLAY_SIDE);
    if (!Bmi(cpu, 0xa098) && !Beq(cpu, 0xa09a))
        GUEST_CALL(JsrBody(cpu, 0xa09c, BallOverlaySubmit));
    return Rts(cpu, 0xa09f);
}

/* $81:A0C7. Returns A = 0 or 2, an offset into the order table: which ball is
 * nearer the camera, by course Y - X. $D85A = $11 selects a fixed order. */
static RecompReturn BallDrawOrder(CpuState *cpu) {
    enum { DP_FIRST = 0xb0, DP_FIRST_LOW = 0xb6, DP_SECOND_LOW = 0xb8 };
    LdxAbs(cpu, 0xa0c7, 0x1807);
    LdaAbsX(cpu, 0xa0ca, 0xd85a);
    CmpImm(cpu, 0xa0cd, 0x0011);
    if (!Bne(cpu, 0xa0d0)) {
        LdaAbs(cpu, 0xa0d2, 0x1801);
        AslA(cpu, 0xa0d5);
        return Rts(cpu, 0xa0d6);
    }
    LdaAbs(cpu, 0xa0d7, 0xd8b2);
    Sec(cpu, 0xa0da);
    SbcAbs(cpu, 0xa0db, 0xd8aa);
    StaDp(cpu, 0xa0de, DP_FIRST_LOW);
    LdaAbs(cpu, 0xa0e0, 0xd8b6);
    SbcAbs(cpu, 0xa0e3, 0xd8ae);
    Clc(cpu, 0xa0e6);
    AdcImm(cpu, 0xa0e7, 0x4000);
    StaDp(cpu, 0xa0ea, DP_FIRST);
    LdaAbs(cpu, 0xa0ec, 0xd8b4);
    Sec(cpu, 0xa0ef);
    SbcAbs(cpu, 0xa0f0, 0xd8ac);
    StaDp(cpu, 0xa0f3, DP_SECOND_LOW);
    LdaAbs(cpu, 0xa0f5, 0xd8b8);
    SbcAbs(cpu, 0xa0f8, 0xd8b0);
    Clc(cpu, 0xa0fb);
    AdcImm(cpu, 0xa0fc, 0x4000);
    CmpDp(cpu, 0xa0ff, DP_FIRST);
    bool second_is_less = Bcc(cpu, 0xa101);
    if (!second_is_less && !Bne(cpu, 0xa103)) {
        LdaDp(cpu, 0xa105, DP_SECOND_LOW);
        CmpDp(cpu, 0xa107, DP_FIRST_LOW);
        second_is_less = Bcc(cpu, 0xa109);
    }
    if (!second_is_less) {
        LdaImm(cpu, 0xa10b, 1);
        StaAbs(cpu, 0xa10e, 0x6a92);
        StzAbs(cpu, 0xa111, 0x6a90);
        DecA(cpu, 0xa114);
        return Rts(cpu, 0xa115);
    }
    LdaImm(cpu, 0xa116, 1);
    StaAbs(cpu, 0xa119, 0x6a90);
    StzAbs(cpu, 0xa11c, 0x6a92);
    IncA(cpu, 0xa11f);
    return Rts(cpu, 0xa120);
}

/* With two balls close enough to interact, both must share a bucket. */
static void ShareBallBucket(CpuState *cpu) {
    LdaAbs(cpu, 0xa005, 0x17ff);
    if (Beq(cpu, 0xa008)) return;
    LdaAbs(cpu, 0xa00a, 0xd96a);
    DecA(cpu, 0xa00d);
    if (Beq(cpu, 0xa00e)) return;
    LdaAbs(cpu, 0xa010, 0xd96c);
    DecA(cpu, 0xa013);
    if (Beq(cpu, 0xa014)) return;
    LdaAbs(cpu, 0xa016, 0xd956);
    OraAbs(cpu, 0xa019, 0xd958);
    if (Bne(cpu, 0xa01c)) return;
    LdaAbs(cpu, 0xa01e, 0x6a94);
    CmpAbs(cpu, 0xa021, 0x6a96);
    if (!Beq(cpu, 0xa024)) {
        DecA(cpu, 0xa026);
        if (!Beq(cpu, 0xa027)) {
            LdaAbs(cpu, 0xa029, BALL_BUCKET + 2);
            StaAbs(cpu, 0xa02c, BALL_BUCKET);
            Bra(cpu, 0xa02f);
        } else {
            LdaAbs(cpu, 0xa031, BALL_BUCKET);
            StaAbs(cpu, 0xa034, BALL_BUCKET + 2);
            Bra(cpu, 0xa037);
        }
        return;
    }
    DecA(cpu, 0xa039);
    if (Beq(cpu, 0xa03a)) return;
    LdaImm(cpu, 0xa03c, 1);
    StaAbs(cpu, 0xa03f, BALL_BUCKET);
    StaAbs(cpu, 0xa042, BALL_BUCKET + 2);
}

/* One ball with its overlay on the side the overlay asks for. */
static RecompReturn SubmitBallWithOverlay(CpuState *cpu, uint16_t pc) {
    Tax(cpu, pc);
    Phx(cpu, (uint16_t)(pc + 0x1));
    GUEST_STEP(JsrBody(cpu, (uint16_t)(pc + 0x2), BallOverlayBefore));
    Plx(cpu, (uint16_t)(pc + 0x5));
    Phx(cpu, (uint16_t)(pc + 0x6));
    GUEST_STEP(JslGuest(cpu, (uint16_t)(pc + 0x7), COURSE_ACTOR_SUBMIT));
    Plx(cpu, (uint16_t)(pc + 0xb));
    return JsrBody(cpu, (uint16_t)(pc + 0xc), BallOverlayAfter);
}

/* $81:9FC3 */
static RecompReturn BallsSubmit(CpuState *cpu) {
    enum { DP_ORDER = 0x0a };
    static const struct { uint16_t source; uint8_t dest; } kPosition[] = {
        { 0xd8aa, DP_COURSE_X }, { 0xd8ae, DP_COURSE_X_HIGH },
        { 0xd8b2, DP_COURSE_Y }, { 0xd8b6, DP_COURSE_Y_HIGH },
    };
    LdaAbs(cpu, 0x9fc3, TERRAIN_BUCKETS_ENABLED);
    if (!Beq(cpu, 0x9fc6)) {
        for (unsigned i = 0; i < 4; ++i) {
            uint16_t pc = (uint16_t)(0x9fc8 + 5 * i);
            LdaAbs(cpu, pc, kPosition[i].source);
            StaDp(cpu, (uint16_t)(pc + 3), kPosition[i].dest);
        }
        GUEST_CALL(JslGuest(cpu, 0x9fdc, TERRAIN_OCCLUSION));
        DecA(cpu, 0x9fe0);
        StaAbs(cpu, 0x9fe1, BALL_BUCKET);
        StaAbs(cpu, 0x9fe4, 0xd962);
        StaAbs(cpu, 0x9fe7, 0xda6c);
        LdaImm(cpu, 0x9fea, 8);
        StaAbs(cpu, 0x9fed, BALL_BUCKET + 4);
        StaAbs(cpu, 0x9ff0, 0xd99a);
        StaAbs(cpu, 0x9ff3, 0xda70);
        LdxImm(cpu, 0x9ff6, 0);
        GUEST_CALL(JslGuest(cpu, 0x9ff9, COURSE_ACTOR_SUBMIT));
        LdxImm(cpu, 0x9ffd, 4);
        GUEST_CALL(JslGuest(cpu, 0xa000, COURSE_ACTOR_SUBMIT));
        return Rtl(cpu, 0xa004);
    }

    ShareBallBucket(cpu);
    /* $81:A0BB is {0,2,0},{4,6,4}: from the order offset, two consecutive words
     * name the balls and then their second actors, in draw order. */
    GUEST_CALL(JsrBody(cpu, 0xa045, BallDrawOrder));
    StaDp(cpu, 0xa048, DP_ORDER);
    Tax(cpu, 0xa04a);
    LdaLongX(cpu, 0xa04b, 0x81a0bb);
    GUEST_CALL(SubmitBallWithOverlay(cpu, 0xa04f));
    LdxDp(cpu, 0xa05e, DP_ORDER);
    LdaLongX(cpu, 0xa060, 0x81a0bd);
    GUEST_CALL(SubmitBallWithOverlay(cpu, 0xa064));
    LdxDp(cpu, 0xa073, DP_ORDER);
    LdaLongX(cpu, 0xa075, 0x81a0c1);
    Tax(cpu, 0xa079);
    GUEST_CALL(JslGuest(cpu, 0xa07a, COURSE_ACTOR_SUBMIT));
    LdxDp(cpu, 0xa07e, DP_ORDER);
    LdaLongX(cpu, 0xa080, 0x81a0c3);
    Tax(cpu, 0xa084);
    GUEST_CALL(JslGuest(cpu, 0xa085, COURSE_ACTOR_SUBMIT));
    return Rtl(cpu, 0xa089);
}

/* ---- Occluders -------------------------------------------------------------- */

enum {
    OCCLUDER_COUNT = 0xb6b8,
    OCCLUDER_LIST = 0xb6ba,          /* offsets; negative terminates */
    OCCLUDER_HIT_COUNT = 0xd7a0,
    DP_POINT_X = 0x48, DP_POINT_Y = 0x4a, DP_BUCKET = 0x4c,
    DP_OCCLUDER = 0x4e,
    DP_BOX_X = 0x50, DP_BOX_Y = 0x52, DP_BOX_WIDTH = 0x54, DP_BOX_HEIGHT = 0x56,
};

/* $82:E608. Carry set when the point is inside the box; then DP $4C is 5 if
 * it is also in front of the occluder, and A = 1 with $4C kept otherwise. */
static RecompReturn OccluderTest(CpuState *cpu) {
    LdaDp(cpu, 0xe608, DP_BOX_X);
    CmpDp(cpu, 0xe60a, DP_POINT_X);
    if (Bcs(cpu, 0xe60c)) goto outside;
    Clc(cpu, 0xe60e);
    AdcDp(cpu, 0xe60f, DP_BOX_WIDTH);
    CmpDp(cpu, 0xe611, DP_POINT_X);
    if (Bcc(cpu, 0xe613)) goto outside;
    LdaDp(cpu, 0xe615, DP_BOX_Y);
    CmpDp(cpu, 0xe617, DP_POINT_Y);
    if (Bcc(cpu, 0xe619)) goto outside;
    Sec(cpu, 0xe61b);
    SbcDp(cpu, 0xe61c, DP_BOX_HEIGHT);
    CmpDp(cpu, 0xe61e, DP_POINT_Y);
    if (Bcs(cpu, 0xe620)) goto outside;

    /* Depth is course Y - X, biased to compare unsigned. */
    LdaDp(cpu, 0xe622, DP_COURSE_Y);
    Sec(cpu, 0xe624);
    SbcDp(cpu, 0xe625, DP_COURSE_X);
    LdaDp(cpu, 0xe627, DP_COURSE_Y_HIGH);
    SbcDp(cpu, 0xe629, DP_COURSE_X_HIGH);
    Clc(cpu, 0xe62b);
    AdcImm(cpu, 0xe62c, 0x4000);
    StaDp(cpu, 0xe62f, 0xb0);
    LdxDp(cpu, 0xe631, DP_OCCLUDER);
    LdaAbsX(cpu, 0xe633, 0x591c);
    Sec(cpu, 0xe636);
    SbcAbsX(cpu, 0xe637, 0x581c);
    LdaAbsX(cpu, 0xe63a, 0x599c);
    SbcAbsX(cpu, 0xe63d, 0x589c);
    Clc(cpu, 0xe640);
    AdcImm(cpu, 0xe641, 0x4000);
    CmpDp(cpu, 0xe644, 0xb0);
    if (Beq(cpu, 0xe646) || !Bcs(cpu, 0xe648)) {
        LdaImm(cpu, 0xe64a, 5);
        StaDp(cpu, 0xe64d, DP_BUCKET);
        Sec(cpu, 0xe64f);
        return Rtl(cpu, 0xe650);
    }
    LdaImm(cpu, 0xe651, 1);
    Sec(cpu, 0xe654);
    return Rtl(cpu, 0xe655);

outside:
    Clc(cpu, 0xe656);
    return Rtl(cpu, 0xe657);
}

/* $82:E658. Try occluders in list order; returns A = bucket and carry set on
 * the first whose box holds the point. Preserves Y. */
static RecompReturn OccluderBucket(CpuState *cpu) {
    LdxAbs(cpu, 0xe658, OCCLUDER_COUNT);
    if (!Beq(cpu, 0xe65b)) {
        Phy(cpu, 0xe65d);
        LdaImm(cpu, 0xe65e, 0x30);
        StaDp(cpu, 0xe661, DP_BOX_WIDTH);
        LdaImm(cpu, 0xe663, 0x20);
        StaDp(cpu, 0xe666, DP_BOX_HEIGHT);
        LdxImm(cpu, 0xe668, 0);
        StxAbs(cpu, 0xe66b, OCCLUDER_HIT_COUNT);
        for (;;) {
            Phx(cpu, 0xe66e);
            LdyAbsX(cpu, 0xe66f, OCCLUDER_LIST);
            if (Bmi(cpu, 0xe672)) break;
            LdaAbsY(cpu, 0xe674, 0xb4f8);
            StaDp(cpu, 0xe677, DP_OCCLUDER);
            LdaAbsY(cpu, 0xe679, 0xb638);
            Sec(cpu, 0xe67c);
            SbcImm(cpu, 0xe67d, 0x18);
            StaDp(cpu, 0xe680, DP_BOX_X);
            LdaAbsY(cpu, 0xe682, 0xb678);
            StaDp(cpu, 0xe685, DP_BOX_Y);
            GUEST_CALL(JslBody(cpu, 0xe687, 0x82, OccluderTest));
            if (Bcs(cpu, 0xe68b)) {
                IncAbs(cpu, 0xe692, OCCLUDER_HIT_COUNT);
                Plx(cpu, 0xe695);
                Ply(cpu, 0xe696);
                LdaDp(cpu, 0xe697, DP_BUCKET);
                return Rtl(cpu, 0xe699);
            }
            Plx(cpu, 0xe68d);
            Inx(cpu, 0xe68e);
            Inx(cpu, 0xe68f);
            Bra(cpu, 0xe690);
        }
        Plx(cpu, 0xe69a);
        Ply(cpu, 0xe69b);
    }
    LdaDp(cpu, 0xe69c, DP_BUCKET);
    Clc(cpu, 0xe69e);
    return Rtl(cpu, 0xe69f);
}

/* ---- Course objects ----------------------------------------------------------- */

/* One screen-placed layout. Both loops below unroll to these two shapes; X is
 * the object's word offset. Each shape stages a layout, position and bucket, then
 * calls the queue from an observed PC where the loop can also be resumed. */
typedef struct ObjectArrays {
    uint16_t layout, x, y, bucket;
} ObjectArrays;

/* Bucket from the terrain classifier. */
static RecompReturn StageTerrainBucketed(CpuState *cpu, uint16_t pc,
                                         const ObjectArrays *o) {
    LdaAbsX(cpu, pc, o->layout);
    StaDp(cpu, (uint16_t)(pc + 0x3), DP_LAYOUT);
    LdaAbsX(cpu, (uint16_t)(pc + 0x5), o->x);
    Sec(cpu, (uint16_t)(pc + 0x8));
    SbcAbs(cpu, (uint16_t)(pc + 0x9), CAMERA_X);
    StaDp(cpu, (uint16_t)(pc + 0xc), DP_SCREEN_X);
    LdaAbs(cpu, (uint16_t)(pc + 0xe), CAMERA_Y);
    Sec(cpu, (uint16_t)(pc + 0x11));
    SbcAbsX(cpu, (uint16_t)(pc + 0x12), o->y);
    Pha(cpu, (uint16_t)(pc + 0x15));
    GUEST_STEP(JslGuest(cpu, (uint16_t)(pc + 0x16), TERRAIN_OCCLUSION));
    Ply(cpu, (uint16_t)(pc + 0x1a));
    return RECOMP_RETURN_NORMAL;
}

/* Bucket from the object, raised behind an occluder. */
static RecompReturn StageOccluderBucketed(CpuState *cpu, uint16_t pc,
                                          const ObjectArrays *o) {
    LdaAbsX(cpu, pc, o->layout);
    StaDp(cpu, (uint16_t)(pc + 0x3), DP_LAYOUT);
    LdaAbsX(cpu, (uint16_t)(pc + 0x5), o->x);
    StaDp(cpu, (uint16_t)(pc + 0x8), DP_POINT_X);
    Sec(cpu, (uint16_t)(pc + 0xa));
    SbcAbs(cpu, (uint16_t)(pc + 0xb), CAMERA_X);
    StaDp(cpu, (uint16_t)(pc + 0xe), DP_SCREEN_X);
    LdaAbs(cpu, (uint16_t)(pc + 0x10), CAMERA_Y);
    Sec(cpu, (uint16_t)(pc + 0x13));
    SbcAbsX(cpu, (uint16_t)(pc + 0x14), o->y);
    Tay(cpu, (uint16_t)(pc + 0x17));
    LdaAbs(cpu, (uint16_t)(pc + 0x18), SCREEN_FLIP_HEIGHT);
    Sec(cpu, (uint16_t)(pc + 0x1b));
    SbcAbsX(cpu, (uint16_t)(pc + 0x1c), o->y);
    StaDp(cpu, (uint16_t)(pc + 0x1f), DP_POINT_Y);
    LdaAbsX(cpu, (uint16_t)(pc + 0x21), o->bucket);
    StaDp(cpu, (uint16_t)(pc + 0x24), DP_BUCKET);
    GUEST_STEP(JslGuest(cpu, (uint16_t)(pc + 0x26), 0x82e658));
    IncA(cpu, (uint16_t)(pc + 0x2a));
    return RECOMP_RETURN_NORMAL;
}

/* Copy an object's course position to the classifier's direct page. */
static void StageCoursePosition(CpuState *cpu, uint16_t pc,
                                const uint16_t arrays[4]) {
    for (unsigned i = 0; i < 4; ++i) {
        LdaAbsX(cpu, (uint16_t)(pc + 5 * i), arrays[i]);
        StaDp(cpu, (uint16_t)(pc + 5 * i + 3), (uint8_t)(DP_COURSE_X + 2 * i));
    }
}

/* Queue the staged layout at pc. */
static RecompReturn Submit(CpuState *cpu, uint16_t pc) {
    ObserveSubmit(cpu, pc);
    if (!GuestNative16(cpu)) return GuestDecline(cpu, pc);
    return JslGuest(cpu, pc, SPRITE_ENQUEUE);
}

/* Where a loop below starts: its top, or a submission it was interrupted at. */
enum {
    LOOP_TOP = 0,
    MARKER_TERRAIN = 0xae70, MARKER_OCCLUDER = 0xaea1,
    TRAIL_TERRAIN = 0xaefc, TRAIL_OCCLUDER = 0xaf2d, TRAIL_EXTRA = 0xaf58,
};

/* $81:AE36: the $6ACA objects of the $6AF4 arrays. */
static RecompReturn CourseMarkersFrom(CpuState *cpu, uint16_t at) {
    static const uint16_t kPosition[4] = { 0x6b0c, 0x6b12, 0x6b18, 0x6b1e };
    static const ObjectArrays kObjects = { 0x6af4, 0x6afa, 0x6b00, 0x6b06 };
    enum { DP_INDEX = 0x00, OBJECT_COUNT = 0x6aca };
    if (at == LOOP_TOP) StzDp(cpu, 0xae36, DP_INDEX);
    do {
        if (at == LOOP_TOP) {
            LdaDp(cpu, 0xae38, DP_INDEX);
            AslA(cpu, 0xae3a);
            Tax(cpu, 0xae3b);
            StageCoursePosition(cpu, 0xae3c, kPosition);
            LdaAbs(cpu, 0xae50, TERRAIN_BUCKETS_ENABLED);
            if (!Beq(cpu, 0xae53)) {
                GUEST_CALL(StageTerrainBucketed(cpu, 0xae55, &kObjects));
                at = MARKER_TERRAIN;
            } else {
                GUEST_CALL(StageOccluderBucketed(cpu, 0xae76, &kObjects));
                at = MARKER_OCCLUDER;
            }
        }
        GUEST_CALL(Submit(cpu, at));
        if (at == MARKER_TERRAIN) Bra(cpu, 0xae74);
        at = LOOP_TOP;
        IncDp(cpu, 0xaea5, DP_INDEX);
        LdaDp(cpu, 0xaea7, DP_INDEX);
        CmpAbs(cpu, 0xaea9, OBJECT_COUNT);
    } while (Bne(cpu, 0xaeac));
    return Rtl(cpu, 0xaeae);
}

/* $81:AEAF: every fourth $6AEE point, starting at a phase that advances every
 * five calls, each with an optional second layout. */
static RecompReturn TrailFrom(CpuState *cpu, uint16_t at) {
    static const uint16_t kPosition[4] = { 0xb746, 0xbb46, 0xbf46, 0xc346 };
    static const ObjectArrays kPoints = { 0x3dda, 0x39da, 0x3bda, 0x3fda };
    enum {
        DP_UNUSED = 0x00, DP_INDEX = 0x02,
        POINT_COUNT = 0x6aee, PHASE_TIMER = 0x6af0, PHASE = 0x6af2,
        EXTRA_LAYOUT = 0x45da, EXTRA_X = 0x41da, EXTRA_Y = 0x43da,
    };
    if (at == LOOP_TOP) {
        StzDp(cpu, 0xaeaf, DP_UNUSED);
        LdxAbs(cpu, 0xaeb1, PHASE);
        StxDp(cpu, 0xaeb4, DP_INDEX);
        LdaAbs(cpu, 0xaeb6, POINT_COUNT);
        if (!Bne(cpu, 0xaeb9)) return Rtl(cpu, 0xaebb);
    }
    for (;;) {
        if (at == LOOP_TOP) {
            LdaDp(cpu, 0xaebc, DP_INDEX);
            CmpAbs(cpu, 0xaebe, POINT_COUNT);
            if (!Bcc(cpu, 0xaec1)) {
                JmpAbs(cpu, 0xaec3);
                break;
            }
            AslA(cpu, 0xaec6);
            Tax(cpu, 0xaec7);
            StageCoursePosition(cpu, 0xaec8, kPosition);
            LdaAbs(cpu, 0xaedc, TERRAIN_BUCKETS_ENABLED);
            if (!Beq(cpu, 0xaedf)) {
                GUEST_CALL(StageTerrainBucketed(cpu, 0xaee1, &kPoints));
                at = TRAIL_TERRAIN;
            } else {
                GUEST_CALL(StageOccluderBucketed(cpu, 0xaf02, &kPoints));
                at = TRAIL_OCCLUDER;
            }
        }
        if (at != TRAIL_EXTRA) {
            GUEST_CALL(Submit(cpu, at));
            if (at == TRAIL_TERRAIN) Bra(cpu, 0xaf00);
            LdaDp(cpu, 0xaf31, DP_INDEX);
            AslA(cpu, 0xaf33);
            Tax(cpu, 0xaf34);
            LdaAbsX(cpu, 0xaf35, EXTRA_LAYOUT);
            if (!Beq(cpu, 0xaf38)) {
                StaDp(cpu, 0xaf3a, DP_LAYOUT);
                LdaAbsX(cpu, 0xaf3c, EXTRA_X);
                Sec(cpu, 0xaf3f);
                SbcAbs(cpu, 0xaf40, CAMERA_X);
                StaDp(cpu, 0xaf43, DP_SCREEN_X);
                LdaAbs(cpu, 0xaf45, CAMERA_Y);
                Sec(cpu, 0xaf48);
                SbcAbsX(cpu, 0xaf49, EXTRA_Y);
                Tay(cpu, 0xaf4c);
                LdaImm(cpu, 0xaf4d, 6);
                LdxAbs(cpu, 0xaf50, TERRAIN_BUCKETS_ENABLED);
                if (!Beq(cpu, 0xaf53)) LdaImm(cpu, 0xaf55, 8);
                at = TRAIL_EXTRA;
            }
        }
        if (at == TRAIL_EXTRA) GUEST_CALL(Submit(cpu, TRAIL_EXTRA));
        at = LOOP_TOP;
        LdaDp(cpu, 0xaf5c, DP_INDEX);
        Clc(cpu, 0xaf5e);
        AdcImm(cpu, 0xaf5f, 4);
        StaDp(cpu, 0xaf62, DP_INDEX);
        CmpAbs(cpu, 0xaf64, POINT_COUNT);
        if (Bcs(cpu, 0xaf67)) break;
        JmpAbs(cpu, 0xaf69);
    }
    DecAbs(cpu, 0xaf6c, PHASE_TIMER);
    if (!Bne(cpu, 0xaf6f)) {
        LdaImm(cpu, 0xaf71, 5);
        StaAbs(cpu, 0xaf74, PHASE_TIMER);
        LdaAbs(cpu, 0xaf77, PHASE);
        IncA(cpu, 0xaf7a);
        AndImm(cpu, 0xaf7b, 3);
        StaAbs(cpu, 0xaf7e, PHASE);
    }
    return Rtl(cpu, 0xaf81);
}

static RecompReturn CourseMarkersSubmit(CpuState *cpu) { return CourseMarkersFrom(cpu, LOOP_TOP); }
static RecompReturn MarkerTerrain(CpuState *cpu) { return CourseMarkersFrom(cpu, MARKER_TERRAIN); }
static RecompReturn MarkerOccluder(CpuState *cpu) { return CourseMarkersFrom(cpu, MARKER_OCCLUDER); }
static RecompReturn TrailSubmit(CpuState *cpu) { return TrailFrom(cpu, LOOP_TOP); }
static RecompReturn TrailTerrain(CpuState *cpu) { return TrailFrom(cpu, TRAIL_TERRAIN); }
static RecompReturn TrailOccluder(CpuState *cpu) { return TrailFrom(cpu, TRAIL_OCCLUDER); }
static RecompReturn TrailExtra(CpuState *cpu) { return TrailFrom(cpu, TRAIL_EXTRA); }

/* ---- OAM upload ---------------------------------------------------------- */

/* $80:82CA. The transfer is set up on channel 0; this store runs it. */
static RecompReturn OamUploadStart(CpuState *cpu) {
    GuestBoundary(cpu, 0x82ca);
    KdcObserveSprites(cpu, 0x8082ca);
    if (!GuestNative(cpu) || cpu->m_flag || !cpu->x_flag) return GuestDecline(cpu, 0x82ca);
    StxAbs(cpu, 0x82ca, 0x420b);
    return Rts(cpu, 0x82cd);
}

/* $80:82A8, from the NMI handler: DMA the $0220-byte OAM shadow at $00:0600.
 * Returns with 16-bit A and 8-bit X and Y. */
static RecompReturn OamUpload(CpuState *cpu) {
    Rep(cpu, 0x82a8, 0x20);
    Sep(cpu, 0x82aa, 0x10);
    StzAbs(cpu, 0x82ac, 0x2102);
    LdxImm(cpu, 0x82af, 0);
    StxAbs(cpu, 0x82b1, 0x4300);
    StxAbs(cpu, 0x82b4, 0x4304);
    LdxImm(cpu, 0x82b7, 4);
    StxAbs(cpu, 0x82b9, 0x4301);
    LdaImm(cpu, 0x82bc, 0x0600);
    StaAbs(cpu, 0x82bf, 0x4302);
    LdaImm(cpu, 0x82c2, 0x0220);
    StaAbs(cpu, 0x82c5, 0x4305);
    LdxImm(cpu, 0x82c8, 1);
    return OamUploadStart(cpu);
}

RecompReturn KdcHleOamUpload(CpuState *cpu) {
    return GuestEnter(cpu, 0x82a8, 2, GuestNative(cpu), OamUpload);
}
RecompReturn KdcHleOamUploadStart(CpuState *cpu) {
    return GuestContinue(cpu, 0x82ca, OamUploadStart);
}
RecompReturn KdcHleMarkerTerrain(CpuState *cpu) {
    return GuestContinue(cpu, MARKER_TERRAIN, MarkerTerrain);
}
RecompReturn KdcHleMarkerOccluder(CpuState *cpu) {
    return GuestContinue(cpu, MARKER_OCCLUDER, MarkerOccluder);
}
RecompReturn KdcHleTrailTerrain(CpuState *cpu) {
    return GuestContinue(cpu, TRAIL_TERRAIN, TrailTerrain);
}
RecompReturn KdcHleTrailOccluder(CpuState *cpu) {
    return GuestContinue(cpu, TRAIL_OCCLUDER, TrailOccluder);
}
RecompReturn KdcHleTrailExtra(CpuState *cpu) {
    return GuestContinue(cpu, TRAIL_EXTRA, TrailExtra);
}

RecompReturn KdcHleOamFinish(CpuState *cpu) {
    return GuestEnter(cpu, 0x8866, 3, GuestNative16(cpu), OamFinish);
}

RecompReturn KdcHleBallsSubmit(CpuState *cpu) {
    return GuestEnter(cpu, 0x9fc3, 3, GuestNative16(cpu), BallsSubmit);
}

/* $80:8ED8, called at the start of the queue's consumer. */
static RecompReturn BallsSubmitNear(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0x8ed8, 0x81, BallsSubmit));
    return Rts(cpu, 0x8edc);
}
RecompReturn KdcHleBallsSubmitNear(CpuState *cpu) {
    return GuestEnter(cpu, 0x8ed8, 2, GuestNative16(cpu), BallsSubmitNear);
}

RecompReturn KdcHleBallOverlayBefore(CpuState *cpu) {
    return GuestEnter(cpu, 0xa08a, 2, GuestNative16(cpu), BallOverlayBefore);
}

RecompReturn KdcHleBallOverlayAfter(CpuState *cpu) {
    return GuestEnter(cpu, 0xa095, 2, GuestNative16(cpu), BallOverlayAfter);
}

RecompReturn KdcHleBallOverlaySubmit(CpuState *cpu) {
    return GuestEnter(cpu, 0xa0a0, 2, GuestNative16(cpu), BallOverlaySubmit);
}

RecompReturn KdcHleBallDrawOrder(CpuState *cpu) {
    return GuestEnter(cpu, 0xa0c7, 2, GuestNative16(cpu), BallDrawOrder);
}

RecompReturn KdcHleCourseMarkersSubmit(CpuState *cpu) {
    return GuestEnter(cpu, 0xae36, 3, GuestNative16(cpu), CourseMarkersSubmit);
}

RecompReturn KdcHleTrailSubmit(CpuState *cpu) {
    return GuestEnter(cpu, 0xaeaf, 3, GuestNative16(cpu), TrailSubmit);
}

RecompReturn KdcHleOccluderTest(CpuState *cpu) {
    return GuestEnter(cpu, 0xe608, 3, GuestNative16(cpu), OccluderTest);
}

RecompReturn KdcHleOccluderBucket(CpuState *cpu) {
    return GuestEnter(cpu, 0xe658, 3, GuestNative16(cpu), OccluderBucket);
}
RecompReturn KdcHleTerrainOcclusion(CpuState *cpu) {
    return GuestEnter(cpu, 0x98c9, 3, GuestNative16(cpu), TerrainOcclusion);
}

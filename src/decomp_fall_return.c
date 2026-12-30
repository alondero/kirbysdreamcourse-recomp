/* The flight back to the course after a fall, $85:EA4F-$85:F1F0.
 *
 * A player who fell off the course is brought back to where the shot began. $83:9589 stores
 * the player word in RETURN_PLAYER and makes the carrier (task $AA) and the Kirby below it
 * (task $AC), then waits for RETURN_DONE. The carrier looks like a round eye with spikes on
 * courses in daylight and like a crescent moon with a face on courses at night. It flies in
 * from the right, lets go of Kirby after 55 frames and leaves to the left. Kirby spins down
 * to the middle of the screen, where the camera shows his old place: he bounces and stands,
 * does the same with a splash in water, or drops into the cup when the shot had begun right
 * at it.
 *
 * The tasks here do not use the mover. They set their velocity words directly.
 *
 * docs/fall-return.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    SPRITE_LAYOUT = 0xc0, SPRITE_X = 0xc2,                     /* for the sprite queue */
    CARRIER_PICTURE_COUNTS = 0x85eb85,
    CARRIER_ARRIVE_DAY = 0x85eb89, CARRIER_ARRIVE_NIGHT = 0x85eb91,
    CARRIER_LEAVE_NIGHT = 0x85ebce, CARRIER_SPIKES = 0x85eca6,

    /* Values. */
    FLOOR_CUP = 8, RETURN_HANG_FRAMES = 0x37, TASK_DIZZY_SOUND = 0x7d, TASK_RETURN_CARRIER = 0xaa,
    TASK_RETURN_FEATURE = 0xab, TASK_RETURN_DIZZY = 0xad, TASK_RETURN_SPLASH = 0xae,
    TASK_RETURN_DROPS = 0xaf, FLOOR_FIRST_WARP = 0xb0, FLOOR_AFTER_WARPS = 0xba,
    LAYOUTS_DIZZY = 0x9445, LAYOUTS_DIZZY_TWO = 0x945d, LAYOUTS_SPLASH = 0x94db,
    LAYOUT_CARRIER_LEAVES = 0xbd17, LAYOUT_CARRIER_PART = 0xbdbc, LAYOUT_KIRBY_HANGS = 0xbdd5,
    LAYOUT_KIRBY_TWO_HANGS = 0xbdf3,
    COURSE_COLORS = 0xc000, CARRIER_COLOR = 0xb1,              /* palette of a course, bank $98 */

    /* Fractions of velocities, in 1/65536 pixel per frame; the whole pixels go next to them. */
    TO_WATER_FRACTION = 0xcc00, LET_GO_FRACTION = 0x9800, BOUNCE_FRACTION = 0xbe00,
};

/* Words of the tasks. */
enum {
    CARRIER_PICTURE = TASK_WORD_A, CARRIER_PICTURE_TIME = TASK_WORD_C,
    CARRIER_GONE = TASK_WORD_B,                  /* the carrier frees its parts with it */
    FOLLOWED_TASK = TASK_WORD_B,                 /* parts and Kirby: carrier; dizzy stars: Kirby */
    SPIKES_PICTURE = TASK_WORD_A,
    INTO_CUP = TASK_WORD_A,                      /* Kirby: he goes back into the cup */
    DIZZY_HANG_TIME = TASK_WORD_A,               /* frames that Kirby still hangs */
    GOAL_STAR_PLAYER = TASK_WORD_A, GOAL_STAR_TOUCHED = TASK_WORD_B,    /* of GOAL_STAR_TASK */
};

static RecompReturn ReturnPoseRoll(CpuState *cpu);
static RecompReturn ReturnFollow(CpuState *cpu);
static RecompReturn ReturnFollowOrEnd(CpuState *cpu);
static RecompReturn ReturnPlaceCopy(CpuState *cpu);
static RecompReturn ReturnCellFloorKind(CpuState *cpu);

/* $85:EA4F: Task $AA. Clone 0 is the carrier: it makes its second part and task $AB, flies
 * in for 55 frames, then flies off for 70 and sets CARRIER_GONE, which frees the parts. Clone 1
 * is the second part, a picture that stays at the carrier (FOLLOWED_TASK). */
static RecompReturn ReturnCarrierTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xea4f, TASK_SPRITE_BUCKET, 1);
    LdaAbsY(cpu, 0xea55, TASK_CLONE_NUMBER);
    if (!Beq(cpu, 0xea58)) {
        JmpAbs(cpu, 0xea5a);
    } else {
        /* The carrier starts at the right edge. */
        SetAbsY(cpu, 0xea5d, TASK_SCREEN_X, 0x100);
        SetAbsY(cpu, 0xea63, TASK_SCREEN_Y, 0xa0);
        /* Its second part, and the spikes or the sound. */
        GUEST_CALL(CreateTask(cpu, 0xea69, TASK_RETURN_CARRIER));
        LdaDp(cpu, 0xea70, DP_TASK);
        StaAbsY(cpu, 0xea72, FOLLOWED_TASK);
        SetAbsY(cpu, 0xea75, TASK_CLONE_NUMBER, 1);
        GUEST_CALL(CreateTask(cpu, 0xea7b, TASK_RETURN_FEATURE));
        LdaDp(cpu, 0xea82, DP_TASK);
        StaAbsY(cpu, 0xea84, FOLLOWED_TASK);
        Tax(cpu, 0xea87);
        /* CARRIER_GONE stays 0 until then; the picture list starts at its beginning. */
        StzAbsX(cpu, 0xea88, CARRIER_GONE);
        SetAbsX(cpu, 0xea8b, CARRIER_PICTURE_TIME, 1);
        StzAbsX(cpu, 0xea91, CARRIER_PICTURE);
        Txy(cpu, 0xea94);
        SetAbsY(cpu, 0xea95, TASK_SPRITE_BUCKET, 1);
        SetTaskUpdate(cpu, 0xea9b, AT(ReturnCarrierArrive));
        SetTaskDraw(cpu, 0xeaa7, AT(ReturnDraw));
        /* To the left and up, and the climb gets slower and turns into a dive. */
        SetAbsY(cpu, 0xeab3, TASK_VELOCITY_X_FRACTION, 0x2000);
        SetAbsY(cpu, 0xeab9, TASK_VELOCITY_X, 0xfffe);
        SetAbsY(cpu, 0xeabf, TASK_VELOCITY_Y_FRACTION, 0x400);
        SetAbsY(cpu, 0xeac5, TASK_VELOCITY_Y, 0xfffd);
        SetAbsY(cpu, 0xeacb, TASK_LOOPS, RETURN_HANG_FRAMES);
        for (;;) {
            /* The vertical speed changes by $0900 a frame, as 16.16 bits. */
            LdaImm(cpu, 0xead1, 0x900);
            AddAbsY(cpu, 0xead4, TASK_VELOCITY_Y_FRACTION);
            StaAbsY(cpu, 0xead8, TASK_VELOCITY_Y_FRACTION);
            LdaImm(cpu, 0xeadb, 0);
            AdcAbsY(cpu, 0xeade, TASK_VELOCITY_Y);
            StaAbsY(cpu, 0xeae1, TASK_VELOCITY_Y);
            SLEEP(0xeae4, 0);
            DecTask(cpu, 0xeaeb, TASK_LOOPS);
            if (Beq(cpu, 0xeaef)) break;
            JmpAbs(cpu, 0xeaf1);
        }
        /* Kirby has let go: other pictures, and faster to the left. */
        SetAbsY(cpu, 0xeaf4, CARRIER_PICTURE_TIME, 1);
        DecA(cpu, 0xeafa);
        StaAbsY(cpu, 0xeafb, CARRIER_PICTURE);
        SetTaskUpdate(cpu, 0xeafe, AT(ReturnCarrierLeave));
        SetAbsY(cpu, 0xeb0a, TASK_VELOCITY_X_FRACTION, 0x8000);
        SetAbsY(cpu, 0xeb10, TASK_VELOCITY_X, 0xfffd);
        SetAbsY(cpu, 0xeb16, TASK_LOOPS, 0x46);
        for (;;) {
            /* The same curve, a little flatter. */
            LdaImm(cpu, 0xeb1c, 0x800);
            AddAbsY(cpu, 0xeb1f, TASK_VELOCITY_Y_FRACTION);
            StaAbsY(cpu, 0xeb23, TASK_VELOCITY_Y_FRACTION);
            LdaImm(cpu, 0xeb26, 0);
            AdcAbsY(cpu, 0xeb29, TASK_VELOCITY_Y);
            StaAbsY(cpu, 0xeb2c, TASK_VELOCITY_Y);
            SLEEP(0xeb2f, 0);
            DecTask(cpu, 0xeb36, TASK_LOOPS);
            if (Beq(cpu, 0xeb3a)) break;
            JmpAbs(cpu, 0xeb3c);
        }
        /* Tell the parts that it is over. */
        SetAbsY(cpu, 0xeb3f, CARRIER_GONE, 1);
        LdyDp(cpu, 0xeb45, DP_TASK);
        return JmlBody(cpu, 0xeb47, KdcHleTaskFree);
    }
    /* The second part has no motion of its own. */
    SetAbsY(cpu, 0xebd8, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xebde, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xebe1, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xebe4, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xebe7, TASK_ANIMATION, LAYOUT_CARRIER_PART);
    SetTaskUpdate(cpu, 0xebed, AT(ReturnFollowOrEnd));
    SetTaskDraw(cpu, 0xebf9, AT(ReturnDraw));
    LdyDp(cpu, 0xec05, DP_TASK);
    SetAbsY(cpu, 0xec07, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xec0d, ReturnCarrierTask);
    return Rtl(cpu, 0xec19);
    }
}

/* $85:EB4B: Update of the carrier on its way in: step the list of pictures for daylight or
 * night. */
static RecompReturn ReturnCarrierArrive(CpuState *cpu) {
    DecTask(cpu, 0xeb4b, CARRIER_PICTURE_TIME);
    if (!Bne(cpu, 0xeb4f)) {
        /* The next picture of the list for day or night, round at its end. */
        LdaAbs(cpu, 0xeb51, IS_NIGHT);
        AslA(cpu, 0xeb54);
        Tax(cpu, 0xeb55);
        LdaAbsY(cpu, 0xeb56, CARRIER_PICTURE);
        IncA(cpu, 0xeb59);
        CmpLongX(cpu, 0xeb5a, CARRIER_PICTURE_COUNTS);
        if (!Bcc(cpu, 0xeb5e)) LdaImm(cpu, 0xeb60, 0);
        StaAbsY(cpu, 0xeb63, CARRIER_PICTURE);
        AslA(cpu, 0xeb66);
        Tax(cpu, 0xeb67);
        /* Three frames a picture by day, four by night. */
        LdaAbs(cpu, 0xeb68, IS_NIGHT);
        if (!Bne(cpu, 0xeb6b)) {
            LdaLongX(cpu, 0xeb6d, CARRIER_ARRIVE_DAY);
            LdxImm(cpu, 0xeb71, 3);
            Bra(cpu, 0xeb74);
        } else {
            LdaLongX(cpu, 0xeb76, CARRIER_ARRIVE_NIGHT);
            LdxImm(cpu, 0xeb7a, 4);
        }
        StaAbsY(cpu, 0xeb7d, TASK_ANIMATION);
        Txa(cpu, 0xeb80);
        StaAbsY(cpu, 0xeb81, CARRIER_PICTURE_TIME);
    }
    return Rtl(cpu, 0xeb84);
}

/* $85:EB9B: Update of the carrier on its way out: one picture by day, a list of five by
 * night. */
static RecompReturn ReturnCarrierLeave(CpuState *cpu) {
    DecTask(cpu, 0xeb9b, CARRIER_PICTURE_TIME);
    if (!Bne(cpu, 0xeb9f)) {
        /* One picture by day; by night a list of five. */
        LdaAbs(cpu, 0xeba1, IS_NIGHT);
        if (!Bne(cpu, 0xeba4)) {
            LdaImm(cpu, 0xeba6, LAYOUT_CARRIER_LEAVES);
            LdxImm(cpu, 0xeba9, 3);
            Bra(cpu, 0xebac);
        } else {
            LdaAbsY(cpu, 0xebae, CARRIER_PICTURE);
            IncA(cpu, 0xebb1);
            CmpImm(cpu, 0xebb2, 5);
            if (!Bcc(cpu, 0xebb5)) LdaImm(cpu, 0xebb7, 0);
            StaAbsY(cpu, 0xebba, CARRIER_PICTURE);
            LdaWordTable(cpu, 0xebbd, CARRIER_LEAVE_NIGHT);
            LdxImm(cpu, 0xebc3, 4);
        }
        StaAbsY(cpu, 0xebc6, TASK_ANIMATION);
        Txa(cpu, 0xebc9);
        StaAbsY(cpu, 0xebca, CARRIER_PICTURE_TIME);
    }
    return Rtl(cpu, 0xebcd);
}

/* $85:EC1A: Task $AB, FOLLOWED_TASK = carrier. By day the turning spikes of the carrier with
 * a sound every two frames; by night only a sound every eight frames. */
static RecompReturn ReturnCarrierFeatureTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xec1a, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xec20, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xec23, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xec26, TASK_VELOCITY_Y_FRACTION);
    /* By day: turning spikes, and their sound. */
    LdaAbs(cpu, 0xec29, IS_NIGHT);
    if (!Bne(cpu, 0xec2c)) {
        SetAbsY(cpu, 0xec2e, TASK_SPRITE_BUCKET, 1);
        SetTaskUpdate(cpu, 0xec34, AT(ReturnSpikesTurn));
        SetTaskDraw(cpu, 0xec40, AT(ReturnDraw));
        for (;;) {
            SLEEP(0xec4c, 1);
            GUEST_CALL(PlaySound(cpu, 0xec53, 0x16));
            LdyDp(cpu, 0xec5a, DP_TASK);
            Bra(cpu, 0xec5c);
        }
    }
    /* By night: only the sound. */
    SetTaskUpdate(cpu, 0xec5e, AT(ReturnFeatureEndCheck));
    for (;;) {
        SLEEP(0xec6a, 7);
        GUEST_CALL(PlaySound(cpu, 0xec71, 0x17));
        LdyDp(cpu, 0xec78, DP_TASK);
        Bra(cpu, 0xec7a);
    }
    }
}

/* $85:EC7C: Update of the night task: free it when the carrier has gone. */
static RecompReturn ReturnFeatureEndCheck(CpuState *cpu) {
    LdxAbsY(cpu, 0xec7c, FOLLOWED_TASK);
    LdaAbsX(cpu, 0xec7f, CARRIER_GONE);
    if (!Beq(cpu, 0xec82)) {
        LdyDp(cpu, 0xec84, DP_TASK);
        return JmlBody(cpu, 0xec86, KdcHleTaskFree);
    }
    return Rtl(cpu, 0xec8a);
}

/* $85:EC8B: Update of the spikes: the next of six pictures every frame, at the place of the
 * carrier. */
static RecompReturn ReturnSpikesTurn(CpuState *cpu) {
    LdaAbsY(cpu, 0xec8b, SPIKES_PICTURE);
    IncA(cpu, 0xec8e);
    CmpImm(cpu, 0xec8f, 6);
    if (!Bcc(cpu, 0xec92)) LdaImm(cpu, 0xec94, 0);
    StaAbsY(cpu, 0xec97, SPIKES_PICTURE);
    LdaWordTable(cpu, 0xec9a, CARRIER_SPIKES);
    StaAbsY(cpu, 0xeca0, TASK_ANIMATION);
    JmpAbs(cpu, 0xeca3);
    return ReturnFollowOrEnd(cpu);
}

/* $85:ECB2: Task $AC, FOLLOWED_TASK = carrier. Kirby hangs below the carrier for 55 frames, then
 * falls for about 70 frames, and lands: on the floor, in water with a splash, or in the cup.
 * Adds one to RETURN_DONE when the game may go on; on a warp it sets PLAYER_ON_WARP so that
 * he is not taken away at once. */
static RecompReturn ReturnKirbyTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xecb2, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xecb8, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xecbb, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xecbe, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xecc1, TASK_SPRITE_BUCKET, 0);
    /* Without energy he comes back with the stars around his head. */
    LdxAbs(cpu, 0xecc7, RETURN_PLAYER);
    LdaAbsX(cpu, 0xecca, PLAYER_ENERGY);
    if (!Bne(cpu, 0xeccd)) {
        LdaAbsX(cpu, 0xeccf, OUT_OF_ACTION);
        if (!Bne(cpu, 0xecd2)) {
            LdaImm(cpu, 0xecd4, TASK_RETURN_DIZZY);
            GUEST_CALL(JslGuest(cpu, 0xecd7, AT(KdcHleTaskCreateScreen)));
            Tyx(cpu, 0xecdb);
            LdaDp(cpu, 0xecdc, DP_TASK);
            StaAbsX(cpu, 0xecde, FOLLOWED_TASK);
        }
    }
    /* His pictures for the flight. */
    LdxAbs(cpu, 0xece1, RETURN_PLAYER);
    StxAbs(cpu, 0xece4, PICTURE_PLAYER);
    LdaImm(cpu, 0xece7, 7);
    LdyImm(cpu, 0xecea, 0x10e);
    GUEST_CALL(JslBody(cpu, 0xeced, KirbyPictureShow));
    LdyDp(cpu, 0xecf1, DP_TASK);
    LdaImm(cpu, 0xecf3, LAYOUT_KIRBY_HANGS);
    LdxAbs(cpu, 0xecf6, RETURN_PLAYER);
    if (!Beq(cpu, 0xecf9)) LdaImm(cpu, 0xecfb, LAYOUT_KIRBY_TWO_HANGS);
    StaAbsY(cpu, 0xecfe, TASK_ANIMATION);
    /* Hang below the carrier until it is close to the middle. */
    SetTaskUpdate(cpu, 0xed01, AT(ReturnFollow));
    SetTaskDraw(cpu, 0xed0d, AT(ReturnDraw));
    SLEEP(0xed19, 54);
    /* Let go: ten pixels to the left of it and ten below. */
    LdxAbsY(cpu, 0xed20, FOLLOWED_TASK);
    LdaAbsX(cpu, 0xed23, TASK_SCREEN_X);
    AddImm(cpu, 0xed26, 0xfff6);
    StaAbsY(cpu, 0xed2a, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xed2d, TASK_SCREEN_Y);
    AddImm(cpu, 0xed30, 0xa);
    StaAbsY(cpu, 0xed34, TASK_SCREEN_Y);
    /* INTO_CUP = 1 when he goes back into the cup. */
    GUEST_CALL(JslBody(cpu, 0xed37, ReturnAtCupCheck));
    LdaImm(cpu, 0xed3b, 0);
    if (!Bcc(cpu, 0xed3e)) IncA(cpu, 0xed40);
    LdyDp(cpu, 0xed41, DP_TASK);
    StaAbsY(cpu, 0xed43, INTO_CUP);
    SetTaskUpdate(cpu, 0xed46, AT(ReturnGravity));
    LdaAbsY(cpu, 0xed52, INTO_CUP);
    if (!Bne(cpu, 0xed55)) {
        /* Otherwise his shadow is on the course already, at his old place. */
        LdxAbs(cpu, 0xed57, RETURN_PLAYER);
        StzAbsX(cpu, 0xed5a, SPRITE_FRAME_B);
        LdaAbsX(cpu, 0xed5d, PLAYER_VIEW_X);
        StaAbsX(cpu, 0xed60, SPRITE_X_B);
        LdaAbs(cpu, 0xed63, COURSE_PIXEL_HEIGHT);
        SubAbsX(cpu, 0xed66, PLAYER_VIEW_Y);
        StaAbsX(cpu, 0xed6a, SPRITE_Y_B);
    }
    /* To water he drifts a little faster to the left. */
    LdxAbs(cpu, 0xed6d, RETURN_PLAYER);
    LdaAbsX(cpu, 0xed70, PLAYER_IN_WATER);
    if (!Beq(cpu, 0xed73)) {
        SetAbsY(cpu, 0xed75, TASK_VELOCITY_X_FRACTION, TO_WATER_FRACTION);
        SetAbsY(cpu, 0xed7b, TASK_VELOCITY_X, 0xffff);
        Bra(cpu, 0xed81);
    } else {
        SetAbsY(cpu, 0xed83, TASK_VELOCITY_X_FRACTION, 0xd000);
        SetAbsY(cpu, 0xed89, TASK_VELOCITY_X, 0xffff);
    }
    /* Up at first: gravity turns it. */
    SetAbsY(cpu, 0xed8f, TASK_VELOCITY_Y_FRACTION, LET_GO_FRACTION);
    SetAbsY(cpu, 0xed95, TASK_VELOCITY_Y, 0xfffe);
    SetAbsY(cpu, 0xed9b, TASK_LOOPS, 2);
    for (;;) {
        /* Two turns, four frames a picture. */
        LdyImm(cpu, 0xeda1, 0x20d);
        GUEST_CALL(JsrBody(cpu, 0xeda4, ReturnPoseRoll));
        SLEEP(0xeda7, 3);
        LdyImm(cpu, 0xedae, 0x10d);
        GUEST_CALL(JsrBody(cpu, 0xedb1, ReturnPoseRoll));
        SLEEP(0xedb4, 3);
        LdyImm(cpu, 0xedbb, 0xd);
        GUEST_CALL(JsrBody(cpu, 0xedbe, ReturnPoseRoll));
        SLEEP(0xedc1, 3);
        LdyImm(cpu, 0xedc8, 0x40d);
        GUEST_CALL(JsrBody(cpu, 0xedcb, ReturnPoseRoll));
        SLEEP(0xedce, 3);
        LdyImm(cpu, 0xedd5, 0x30d);
        GUEST_CALL(JsrBody(cpu, 0xedd8, ReturnPoseRoll));
        SLEEP(0xeddb, 3);
        DecTask(cpu, 0xede2, TASK_LOOPS);
        if (Beq(cpu, 0xede6)) break;
        JmpAbs(cpu, 0xede8);
    }
    /* Near the ground: from here the course can cover him. */
    SetTaskDraw(cpu, 0xedeb, AT(ReturnKirbyDraw));
    LdyImm(cpu, 0xedf7, 0x20d);
    GUEST_CALL(JsrBody(cpu, 0xedfa, ReturnPoseRoll));
    SLEEP(0xedfd, 3);
    LdaAbsY(cpu, 0xee04, TASK_SCREEN_Y);
    AddImm(cpu, 0xee07, 4);
    StaAbsY(cpu, 0xee0b, TASK_SCREEN_Y);
    LdyImm(cpu, 0xee0e, 0x30e);
    GUEST_CALL(JsrBody(cpu, 0xee11, ReturnPoseRoll));
    SLEEP(0xee14, 12);
    /* Water, floor or cup? */
    LdxAbs(cpu, 0xee1b, RETURN_PLAYER);
    LdaAbsX(cpu, 0xee1e, PLAYER_IN_WATER);
    if (!Bne(cpu, 0xee21)) {
        LdaAbsY(cpu, 0xee23, INTO_CUP);
        if (Beq(cpu, 0xee26)) goto floor;
        JmpAbs(cpu, 0xee28);
    } else {
        /* Water: the palette of the player's splash, the splash itself, and then on as on
         * the floor. */
        SLEEP(0xee2b, 7);
        LdaImm(cpu, 0xee32, 3);
        LdxAbs(cpu, 0xee35, RETURN_PLAYER);
        if (!Beq(cpu, 0xee38)) LdaImm(cpu, 0xee3a, 4);
        JSL_AWAY(0xee3d, AT(PaletteLoad));
        LdaImm(cpu, 0xee41, TASK_RETURN_SPLASH);
        GUEST_CALL(JslGuest(cpu, 0xee44, AT(KdcHleTaskCreateScreen)));
        LdyDp(cpu, 0xee48, DP_TASK);
        SLEEP(0xee4a, 5);
        Bra(cpu, 0xee51);
        goto touch_down;
    floor:
        /* Floor: fall on for 14 frames. */
        SLEEP(0xee53, 13);
    touch_down:
        /* Touch down in the middle of the screen, and bounce. */
        SetAbsY(cpu, 0xee5a, TASK_VELOCITY_X, 0);
        StaAbsY(cpu, 0xee60, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xee63, TASK_VELOCITY_X_FRACTION);
        StaAbsY(cpu, 0xee66, TASK_VELOCITY_Y_FRACTION);
        LdxAbs(cpu, 0xee69, RETURN_PLAYER);
        SetAbsY(cpu, 0xee6c, TASK_SCREEN_X, 0x80);
        GUEST_CALL(PlaySound(cpu, 0xee72, 0x2));
        LdyDp(cpu, 0xee79, DP_TASK);
        SetTaskUpdate(cpu, 0xee7b, AT(ReturnBounceGravity));
        SetAbsY(cpu, 0xee87, TASK_VELOCITY_Y_FRACTION, BOUNCE_FRACTION);
        SetAbsY(cpu, 0xee8d, TASK_VELOCITY_Y, 0xfffd);
        SLEEP(0xee93, 5);
        LdyImm(cpu, 0xee9a, 0x20e);
        GUEST_CALL(JsrBody(cpu, 0xee9d, ReturnPoseRoll));
        SLEEP(0xeea0, 3);
        LdyImm(cpu, 0xeea7, 0x10e);
        GUEST_CALL(JsrBody(cpu, 0xeeaa, ReturnPoseRoll));
        SLEEP(0xeead, 3);
        LdyImm(cpu, 0xeeb4, 0xe);
        GUEST_CALL(JsrBody(cpu, 0xeeb7, ReturnPoseRoll));
        SLEEP(0xeeba, 3);
        LdyImm(cpu, 0xeec1, 0x50e);
        GUEST_CALL(JsrBody(cpu, 0xeec4, ReturnPoseRoll));
        SLEEP(0xeec7, 3);
        /* Second landing: squashed for 15 frames. */
        SetAbsY(cpu, 0xeece, TASK_VELOCITY_X, 0);
        StaAbsY(cpu, 0xeed4, TASK_VELOCITY_Y);
        StaAbsY(cpu, 0xeed7, TASK_VELOCITY_X_FRACTION);
        StaAbsY(cpu, 0xeeda, TASK_VELOCITY_Y_FRACTION);
        SetAbsY(cpu, 0xeedd, TASK_CALLBACK_PC, 0);
        LdyImm(cpu, 0xeee3, 0x60e);
        GUEST_CALL(JsrBody(cpu, 0xeee6, ReturnPoseRoll));
        GUEST_CALL(PlaySound(cpu, 0xeee9, 0x3b));
        LdyDp(cpu, 0xeef0, DP_TASK);
        SLEEP(0xeef2, 14);
        /* Stand at his old place. */
        LdaImm(cpu, 0xeef9, 1);
        LdxAbs(cpu, 0xeefc, RETURN_PLAYER);
        StxAbs(cpu, 0xeeff, PICTURE_PLAYER);
        LdyImm(cpu, 0xef02, 0xe);
        GUEST_CALL(JslBody(cpu, 0xef05, KirbyPictureShow));
        LdyDp(cpu, 0xef09, DP_TASK);
        StaAbsY(cpu, 0xef0b, TASK_ANIMATION);
        LdxAbs(cpu, 0xef0e, RETURN_PLAYER);
        SetAbsY(cpu, 0xef11, TASK_SCREEN_Y, 0x70);
        SLEEP(0xef17, 29);
        /* The game goes on; the graphics of the carrier make room for the usual ones. */
        IncAbs(cpu, 0xef1e, RETURN_DONE);
        LdaImm(cpu, 0xef21, 3);
        JSL_AWAY(0xef24, AT(GraphicsLoad));
        SLEEP(0xef28, 0);
        /* On a warp: he is there already and is not to be taken along. */
        GUEST_CALL(JsrBody(cpu, 0xef2f, ReturnCellFloorKind));
        CmpImm(cpu, 0xef32, FLOOR_FIRST_WARP);
        if (!Bcc(cpu, 0xef35)) {
            CmpImm(cpu, 0xef37, FLOOR_AFTER_WARPS);
            if (!Bcs(cpu, 0xef3a)) {
                LdxAbs(cpu, 0xef3c, RETURN_PLAYER);
                SetAbsX(cpu, 0xef3f, PLAYER_ON_WARP, 1);
            }
        }
        LdyDp(cpu, 0xef45, DP_TASK);
        return JmlBody(cpu, 0xef47, KdcHleTaskFree);
    }
    /* The cup: the flag rises as for a ball that rolls in. */
    GUEST_CALL(JslGuest(cpu, 0xef4b, AT(KdcHleFloorCupBallTask)));
    LdyDp(cpu, 0xef4f, DP_TASK);
    SLEEP(0xef51, 5);
    /* In a match the flag gets the colours of the player who is back. */
    LdaAbs(cpu, 0xef58, TWO_PLAYER);
    if (!Beq(cpu, 0xef5b)) {
        LdxAbs(cpu, 0xef5d, GOAL_STAR_TASK);
        if (!Bmi(cpu, 0xef60)) {
            LdaAbs(cpu, 0xef62, TURN_PLAYER);
            Tay(cpu, 0xef65);
            StaAbsX(cpu, 0xef66, GOAL_STAR_PLAYER);
            IncAbsX(cpu, 0xef69, GOAL_STAR_TOUCHED);
            SetAbsY(cpu, 0xef6c, PLAYER_VELOCITY_X, 0x800);
        }
    }
    SLEEP(0xef72, 5);
    /* Fall behind everything, then out of sight. */
    SetTaskDraw(cpu, 0xef79, AT(ReturnDraw));
    SetAbsY(cpu, 0xef85, TASK_SPRITE_BUCKET, 8);
    SLEEP(0xef8b, 5);
    Tyx(cpu, 0xef92);
    StzAbsX(cpu, 0xef93, TASK_ANIMATION);
    SetAbsY(cpu, 0xef96, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xef9c, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xef9f, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xefa2, TASK_VELOCITY_Y_FRACTION);
    SetTaskUpdate(cpu, 0xefa5, AT(ReturnFollow));
    /* The sound of the cup. */
    GUEST_CALL(PlaySound(cpu, 0xefb1, 0x21));
    LdyDp(cpu, 0xefb8, DP_TASK);
    SLEEP(0xefba, 29);
    /* The player counts as holed out: sinking, and no longer fallen. */
    LdxAbs(cpu, 0xefc1, RETURN_PLAYER);
    SetAbs(cpu, 0xefc4, SINKING, 2);
    StaAbsX(cpu, 0xefca, PLAYER_SINKING);
    StaAbsX(cpu, 0xefcd, RETURN_FELL_OUT);
    StzAbsX(cpu, 0xefd0, PLAYER_FELL_OUT);
    /* The colors of the course again where the carrier had its own. */
    LdxImm(cpu, 0xefd3, COURSE_COLORS + 2 * CARRIER_COLOR);
    LdaImm(cpu, 0xefd6, 0x10);
    LdyImm(cpu, 0xefd9, CARRIER_COLOR);
    GUEST_CALL(JslGuest(cpu, 0xefdc, AT(KdcHlePaletteCopy)));
    IncAbs(cpu, 0xefe0, RETURN_DONE);
    LdyDp(cpu, 0xefe3, DP_TASK);
    return JmlBody(cpu, 0xefe5, KdcHleTaskFree);
    }
}

/* $85:EFE9: Update: add $0F00/65536 pixel per frame to the fall. */
static RecompReturn ReturnGravity(CpuState *cpu) {
    LdaImm(cpu, 0xefe9, 0xf00);
    AddAbsY(cpu, 0xefec, TASK_VELOCITY_Y_FRACTION);
    StaAbsY(cpu, 0xeff0, TASK_VELOCITY_Y_FRACTION);
    LdaImm(cpu, 0xeff3, 0);
    AdcAbsY(cpu, 0xeff6, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xeff9, TASK_VELOCITY_Y);
    return Rtl(cpu, 0xeffc);
}

/* $85:EFFD: Update: add $2E00/65536 pixel per frame, for the short bounce. */
static RecompReturn ReturnBounceGravity(CpuState *cpu) {
    LdaImm(cpu, 0xeffd, 0x2e00);
    AddAbsY(cpu, 0xf000, TASK_VELOCITY_Y_FRACTION);
    StaAbsY(cpu, 0xf004, TASK_VELOCITY_Y_FRACTION);
    LdaImm(cpu, 0xf007, 0);
    AdcAbsY(cpu, 0xf00a, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xf00d, TASK_VELOCITY_Y);
    return Rtl(cpu, 0xf010);
}

/* $85:F011: Y = picture * $100 + facing. Show that picture of rolling Kirby (set 2) for the
 * returning player. */
static RecompReturn ReturnPoseRoll(CpuState *cpu) {
    LdaImm(cpu, 0xf011, 2);
    LdxAbs(cpu, 0xf014, RETURN_PLAYER);
    GUEST_CALL(JslBody(cpu, 0xf017, KirbyPictureShow));
    LdyDp(cpu, 0xf01b, DP_TASK);
    StaAbsY(cpu, 0xf01d, TASK_ANIMATION);
    return Rts(cpu, 0xf020);
}

/* $85:F021: Task $AE: the splash where Kirby falls into water; column and ring of water,
 * four pictures. Makes task $AF for the drops. */
static RecompReturn ReturnSplashTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* In the middle of the screen; the drops start at the same time. */
    SetAbsY(cpu, 0xf021, TASK_SCREEN_X, 0x80);
    Tax(cpu, 0xf027);
    SetAbsY(cpu, 0xf028, TASK_SCREEN_Y, 0x60);
    Tay(cpu, 0xf02e);
    LdaImm(cpu, 0xf02f, TASK_RETURN_DROPS);
    GUEST_CALL(JslGuest(cpu, 0xf032, AT(KdcHleTaskCreateScreen)));
    GUEST_CALL(PlaySound(cpu, 0xf036, 0x4c));
    LdyDp(cpu, 0xf03d, DP_TASK);
    SetAbsY(cpu, 0xf03f, TASK_SPRITE_BUCKET, 0);
    SetAbsY(cpu, 0xf045, TASK_LAYOUTS, LAYOUTS_SPLASH);
    SetAbsY(cpu, 0xf04b, TASK_ANIMATION, 0);
    SLEEP(0xf051, 5);
    /* Three more pictures of the column and the ring. */
    IncTask(cpu, 0xf058, TASK_ANIMATION);
    SLEEP(0xf05c, 4);
    IncTask(cpu, 0xf063, TASK_ANIMATION);
    SLEEP(0xf067, 4);
    IncTask(cpu, 0xf06e, TASK_ANIMATION);
    SLEEP(0xf072, 4);
    LdyDp(cpu, 0xf079, DP_TASK);
    return JmlBody(cpu, 0xf07b, KdcHleTaskFree);
    }
}

/* $85:F07F: Task $AF: the drops of the splash, seven pictures. */
static RecompReturn ReturnSplashDropsTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Pictures 6 to 12. */
    SetAbsY(cpu, 0xf07f, TASK_SPRITE_BUCKET, 0);
    SetAbsY(cpu, 0xf085, TASK_LAYOUTS, LAYOUTS_SPLASH);
    SetAbsY(cpu, 0xf08b, TASK_ANIMATION, 6);
    SLEEP(0xf091, 2);
    IncTask(cpu, 0xf098, TASK_ANIMATION);
    SLEEP(0xf09c, 4);
    IncTask(cpu, 0xf0a3, TASK_ANIMATION);
    SLEEP(0xf0a7, 4);
    IncTask(cpu, 0xf0ae, TASK_ANIMATION);
    SLEEP(0xf0b2, 4);
    IncTask(cpu, 0xf0b9, TASK_ANIMATION);
    SLEEP(0xf0bd, 4);
    IncTask(cpu, 0xf0c4, TASK_ANIMATION);
    SLEEP(0xf0c8, 4);
    IncTask(cpu, 0xf0cf, TASK_ANIMATION);
    SLEEP(0xf0d3, 4);
    LdyDp(cpu, 0xf0da, DP_TASK);
    return JmlBody(cpu, 0xf0dc, KdcHleTaskFree);
    }
}

/* $85:F0E0: Task $AD, FOLLOWED_TASK = Kirby's task: the stars that circle over a player without
 * energy, as in play, with their sound task $7D. It has eleven pictures after the first,
 * four frames each, without end. */
static RecompReturn ReturnDizzyTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The set of stars of the player. */
    LdaImm(cpu, 0xf0e0, LAYOUTS_DIZZY);
    LdxAbsY(cpu, 0xf0e3, FOLLOWED_TASK);
    if (!Beq(cpu, 0xf0e6)) LdaImm(cpu, 0xf0e8, LAYOUTS_DIZZY_TWO);
    StaAbsY(cpu, 0xf0eb, TASK_LAYOUTS);
    SetAbsY(cpu, 0xf0ee, TASK_SPRITE_BUCKET, 0);
    SetAbsY(cpu, 0xf0f4, DIZZY_HANG_TIME, RETURN_HANG_FRAMES);
    SetTaskUpdate(cpu, 0xf0fa, AT(ReturnDizzyFollow));
    /* The sound belongs to the same player. */
    GUEST_CALL(CreateTask(cpu, 0xf106, TASK_DIZZY_SOUND));
    LdxDp(cpu, 0xf10d, DP_TASK);
    LdaAbsX(cpu, 0xf10f, FOLLOWED_TASK);
    StaAbsY(cpu, 0xf112, FOLLOWED_TASK);
    Txy(cpu, 0xf115);
    for (;;) {
        /* Round and round. */
        SetAbsY(cpu, 0xf116, TASK_ANIMATION, 0);
        SLEEP(0xf11c, 3);
        SetAbsY(cpu, 0xf123, TASK_LOOPS, 0xb);
        for (;;) {
            IncTask(cpu, 0xf129, TASK_ANIMATION);
            SLEEP(0xf12d, 3);
            DecTask(cpu, 0xf134, TASK_LOOPS);
            if (Beq(cpu, 0xf138)) break;
            JmpAbs(cpu, 0xf13a);
        }
        Bra(cpu, 0xf13d);
    }
    }
}

/* $85:F13F: Update of the circling stars: stay at Kirby, 26 pixels lower while he hangs;
 * free the task when RETURN_DONE is set. */
static RecompReturn ReturnDizzyFollow(CpuState *cpu) {
    LdaAbs(cpu, 0xf13f, RETURN_DONE);
    if (!Bne(cpu, 0xf142)) {
        /* At Kirby's place and in his bucket. */
        GUEST_CALL(JslBody(cpu, 0xf144, ReturnFollow));
        LdaAbsX(cpu, 0xf148, TASK_SPRITE_BUCKET);
        StaAbsY(cpu, 0xf14b, TASK_SPRITE_BUCKET);
        /* Lower while he hangs below the carrier. */
        LdxDp(cpu, 0xf14e, DP_TASK);
        LdaAbsX(cpu, 0xf150, DIZZY_HANG_TIME);
        if (!Beq(cpu, 0xf153)) {
            DecAbsX(cpu, 0xf155, DIZZY_HANG_TIME);
            LdaAbsX(cpu, 0xf158, TASK_SCREEN_Y);
            AddImm(cpu, 0xf15b, 0x1a);
            StaAbsX(cpu, 0xf15f, TASK_SCREEN_Y);
        }
        return Rtl(cpu, 0xf162);
    }
    LdyDp(cpu, 0xf163, DP_TASK);
    return JmlBody(cpu, 0xf165, KdcHleTaskFree);
}

/* $85:F169: Carry set on return when the place the returning player goes back to is a cup
 * cell and lies in the cup itself. Copies his place within the cell to X_FRACTION and
 * Y_FRACTION. */
RecompReturn ReturnAtCupCheck(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xf169, ReturnCellFloorKind));
    CmpImm(cpu, 0xf16c, FLOOR_CUP);
    if (!Bne(cpu, 0xf16f)) {
        LdaAbsY(cpu, 0xf171, PLAYER_X_FRACTION);
        StaAbs(cpu, 0xf174, X_FRACTION);
        LdaAbsY(cpu, 0xf177, PLAYER_Y_FRACTION);
        StaAbs(cpu, 0xf17a, Y_FRACTION);
        GUEST_CALL(JslGuest(cpu, 0xf17d, AT(KdcHleFloorCupDepthAt)));
        if (Bne(cpu, 0xf181)) {
            Sec(cpu, 0xf185);
            return Rtl(cpu, 0xf186);
        }
    }
    Clc(cpu, 0xf183);
    return Rtl(cpu, 0xf184);
}

/* $85:F187: Update: take the place of the task in FOLLOWED_TASK. */
static RecompReturn ReturnFollow(CpuState *cpu) {
    LdxAbsY(cpu, 0xf187, FOLLOWED_TASK);
    Bra(cpu, 0xf18a);
    return ReturnPlaceCopy(cpu);
}

/* $85:F18C: Update: take the place of the carrier, or free the task when the carrier has
 * gone. */
static RecompReturn ReturnFollowOrEnd(CpuState *cpu) {
    LdxAbsY(cpu, 0xf18c, FOLLOWED_TASK);
    LdaAbsX(cpu, 0xf18f, CARRIER_GONE);
    if (Beq(cpu, 0xf192)) return ReturnPlaceCopy(cpu);
    LdyDp(cpu, 0xf194, DP_TASK);
    return JmlBody(cpu, 0xf196, KdcHleTaskFree);
}

/* $85:F19A: X = source, Y = target: copy X and Y. The end of both routines above. */
static RecompReturn ReturnPlaceCopy(CpuState *cpu) {
    LdaAbsX(cpu, 0xf19a, TASK_SCREEN_X);
    StaAbsY(cpu, 0xf19d, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xf1a0, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xf1a3, TASK_SCREEN_Y);
    return Rtl(cpu, 0xf1a6);
}

/* $85:F1A7: Draw routine for the last part of the fall: hand Kirby to the ball's sprite as
 * an overlay, so that hills in front of his place cover him. $83:963E finds his sprite
 * bucket. */
static RecompReturn ReturnKirbyDraw(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xf1a7, BallReturnOrderSet));
    LdyDp(cpu, 0xf1ab, DP_TASK);
    GUEST_CALL(JslGuest(cpu, 0xf1ad, AT(KdcHleSpritePositionUpdate)));
    /* In the bucket of the ball's place. */
    LdxAbs(cpu, 0xf1b1, TURN_PLAYER);
    LdaAbsX(cpu, 0xf1b4, BALL_BUCKET);
    StaAbsY(cpu, 0xf1b7, TASK_SPRITE_BUCKET);
    LdaAbsY(cpu, 0xf1ba, TASK_ANIMATION);
    if (!Beq(cpu, 0xf1bd)) {
        /* The ball's sprite draws this layout too. */
        StaAbsX(cpu, 0xf1bf, OVERLAY_LAYOUT);
        LdaAbsY(cpu, 0xf1c2, TASK_SCREEN_X);
        StaAbsX(cpu, 0xf1c5, OVERLAY_X);
        LdaAbsY(cpu, 0xf1c8, TASK_SCREEN_Y);
        StaAbsX(cpu, 0xf1cb, OVERLAY_Y);
        StzAbsX(cpu, 0xf1ce, OVERLAY_SIDE);
    }
    return Rtl(cpu, 0xf1d1);
}

/* $85:F1D2: Draw routine: move and draw the layout in TASK_ANIMATION on the screen; 0 draws
 * nothing. */
static RecompReturn ReturnDraw(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0xf1d2, AT(KdcHleSpritePositionUpdate)));
    LdaAbsY(cpu, 0xf1d6, TASK_ANIMATION);
    if (!Beq(cpu, 0xf1d9)) {
        StaDp(cpu, 0xf1db, SPRITE_LAYOUT);
        LdaAbsY(cpu, 0xf1dd, TASK_SCREEN_X);
        StaDp(cpu, 0xf1e0, SPRITE_X);
        LdaAbsY(cpu, 0xf1e2, TASK_SPRITE_BUCKET);
        Pha(cpu, 0xf1e5);
        LdaAbsY(cpu, 0xf1e6, TASK_SCREEN_Y);
        Tay(cpu, 0xf1e9);
        Pla(cpu, 0xf1ea);
        return JmlBody(cpu, 0xf1eb, KdcSpriteQueueEnqueue);
    }
    return Rtl(cpu, 0xf1ef);
}

/* $85:F1F0: A = floor kind of the cell the returning player goes back to; Y = his player
 * word. */
static RecompReturn ReturnCellFloorKind(CpuState *cpu) {
    LdyAbs(cpu, 0xf1f0, RETURN_PLAYER);
    /* Cell = Y * width of the course + X, with his saved place. */
    LdaAbsY(cpu, 0xf1f3, PLAYER_Y_CELL);
    Xba(cpu, 0xf1f6);
    OraAbs(cpu, 0xf1f7, COURSE_WIDTH);
    StaLong(cpu, 0xf1fa, WRMPYA);
    LdaAbsY(cpu, 0xf1fe, PLAYER_X_CELL);
    AddLong(cpu, 0xf201, RDMPYL);
    Tax(cpu, 0xf206);
    LdaAbsX(cpu, 0xf207, CELL_FLOOR_KINDS);
    AndImm(cpu, 0xf20a, 0xff);
    return Rts(cpu, 0xf20d);
}

const KdcRoutine kdc_fall_return_routines[] = {
    { 0x85ea4f, 3, 0, ReturnCarrierTask, RESUMES(0xeaeb, 0xeb36) },
    { 0x85eb4b, 3, 0, ReturnCarrierArrive, NULL },
    { 0x85eb9b, 3, 0, ReturnCarrierLeave, NULL },
    { 0x85ec1a, 0, 0, ReturnCarrierFeatureTask, RESUMES(0xec53, 0xec71) },
    { 0x85ec7c, 3, 0, ReturnFeatureEndCheck, NULL },
    { 0x85ec8b, 3, 0, ReturnSpikesTurn, NULL },
    { 0x85ecb2, 3, 0, ReturnKirbyTask, RESUMES(0xed20, 0xedae, 0xedbb, 0xedc8, 0xedd5, 0xede2,
        0xee04, 0xee1b, 0xee32, 0xee41, 0xee51, 0xee5a, 0xee9a, 0xeea7, 0xeeb4, 0xeec1, 0xeece,
        0xeef9, 0xef1e, 0xef28, 0xef2f, 0xef58, 0xef79, 0xef92, 0xefc1) },
    { 0x85efe9, 3, 0, ReturnGravity, NULL },
    { 0x85effd, 3, 0, ReturnBounceGravity, NULL },
    { 0x85f011, 2, 0, ReturnPoseRoll, NULL },
    { 0x85f021, 3, 0, ReturnSplashTask, RESUMES(0xf058, 0xf063, 0xf06e, 0xf079) },
    { 0x85f07f, 3, 0, ReturnSplashDropsTask, RESUMES(0xf098, 0xf0a3, 0xf0ae, 0xf0b9, 0xf0c4,
        0xf0cf, 0xf0da) },
    { 0x85f0e0, 0, 0, ReturnDizzyTask, RESUMES(0xf123, 0xf134) },
    { 0x85f13f, 3, 0, ReturnDizzyFollow, NULL },
    { 0x85f169, 3, 0, ReturnAtCupCheck, NULL },
    { 0x85f187, 3, 0, ReturnFollow, NULL },
    { 0x85f18c, 3, 0, ReturnFollowOrEnd, NULL },
    { 0x85f19a, 3, 0, ReturnPlaceCopy, NULL },
    { 0x85f1a7, 3, 0, ReturnKirbyDraw, NULL },
    { 0x85f1d2, 3, 0, ReturnDraw, NULL },
    { 0x85f1f0, 2, 0, ReturnCellFloorKind, NULL },
};
const unsigned kdc_fall_return_routine_count =
    sizeof(kdc_fall_return_routines) / sizeof(kdc_fall_return_routines[0]);

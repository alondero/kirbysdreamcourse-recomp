/* The foes on the course and the stars they turn into, $85:90AD-$85:9A63.
 *
 * src/decomp_course_objects.c creates a task $49 for each foe, with its kind (0 to 23) in
 * FOE_KIND and its height above the ground in FOE_HEIGHT. The task stands and animates until
 * the shot code (src/decomp_special_floors.c) changes one of its words: a negative
 * TASK_WORD_E means that a ball hit it, and it turns into a star of the player in
 * TASK_WORD_A; a TASK_WORD_C other than 0 means that it is the last foe and becomes the cup.
 *
 * All foes of a kind share their tiles. The first task of a kind that gets to a new picture
 * queues the uploads and sets the kind's byte in FOE_IMAGES_QUEUED, so that the others do
 * not queue them again. The step lists of most kinds sit in this bank; four kinds have an
 * update of their own. Once hit, the task uses the clone words for the star:
 * TASK_CLONE_PARENT is the direction of the spin, TASK_CLONE_NUMBER the owner, with 2 for
 * nobody yet.
 *
 * docs/course-foes.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BG_SCROLL_X = 0x86, BG_SCROLL_Y = 0x88, FOE_UPLOAD_FIRST = 0x1550, FOE_UPLOAD_SECOND = 0x1558,
    FOE_KIND_EIGHT_UPLOAD_FIRST = 0x15d0, FOE_KIND_EIGHT_UPLOAD_SECOND = 0x15d8,
    FOE_KIND_NINE_UPLOAD_FIRST = 0x15e0, FOE_KIND_NINE_UPLOAD_SECOND = 0x15e8,
    FOE_KIND_TWELVE_UPLOAD_FIRST = 0x1610, FOE_KIND_TWELVE_UPLOAD_SECOND = 0x1618,
    TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c, TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c,
    TASK_WORD_H = 0x551c, TASK_WORD_I = 0x559c, TASK_WORD_E = 0x561c, TASK_WORD_F = 0x569c,
    TASK_WORD_J = 0x571c, TASK_WORD_G = 0x579c, FOE_KIND = 0x591c, FOE_CELL_SHAPE = 0x599c,
    FOE_HOME_X = 0x5a1c, FOE_HOME_Y = 0x5a9c, FOE_HEIGHT = 0x5b1c, FOE_SHADOW_Y = 0x5b9c,
    TASK_LAYOUTS = 0x5e1c, TASK_LOOPS = 0x631c, READY_SIGN_DONE = 0x692a,
    FOE_IMAGES_QUEUED = 0x6942, FOE_KIND_EIGHT_QUEUED = 0x694a, FOE_KIND_NINE_QUEUED = 0x694b,
    FOE_KIND_TWELVE_QUEUED = 0x694e, FOE_ART_NUMBER = 0x695a, SCENE_HOLD_B = 0x6976,
    STAR_COLORS_SWAPPED = 0x6978, STARS_CHANGED_HANDS = 0x697c, SHOT_HOLD = 0x697e,
    LAST_FOE_TASK = 0x69fe, CUP_SHAPE = 0x6b86, CUP_SCENE_A = 0x6b88, PLAYER_VELOCITY_X = 0xd87a,
    PLAYER_VELOCITY_Y = 0xd87e, PLAYER_X_FRACTION = 0xd8aa, PLAYER_Y_FRACTION = 0xd8b2,
    FOE_COLOR_TIMES = 0x859119, FOE_FIRST_LAYOUTS = 0x859220, FOE_UPDATES = 0x859238,
    CUP_LAYOUTS = 0x859268, FOE_SHAPE_OFFSETS = 0x85926e, FOE_KIND_ZERO_TIMES = 0x859394,
    FOE_KIND_ZERO_IMAGES_FIRST = 0x859399, FOE_KIND_ZERO_IMAGES_SECOND = 0x8593a3,
    FOE_KIND_EIGHT_TIMES = 0x85940e, FOE_KIND_EIGHT_LAYOUTS = 0x859412,
    FOE_KIND_EIGHT_IMAGES_FIRST = 0x859416, FOE_KIND_EIGHT_IMAGES_SECOND = 0x85941e,
    FOE_KIND_NINE_TIMES = 0x859485, FOE_KIND_NINE_LAYOUTS = 0x859489,
    FOE_KIND_NINE_IMAGES_FIRST = 0x85948d, FOE_KIND_NINE_IMAGES_SECOND = 0x859495,
    FOE_KIND_TWELVE_LAYOUTS = 0x8594fc, FOE_KIND_TWELVE_TIMES = 0x859504,
    FOE_KIND_TWELVE_IMAGES_FIRST = 0x85950c, FOE_KIND_TWELVE_IMAGES_SECOND = 0x85951c,
    FOE_STEP_LISTS = 0x8596f3, FOE_IMAGE_LISTS = 0x859723, FOE_STAR_LAYOUTS = 0x85987a,
    FOE_STAR_LEVEL_TIMES = 0x859931, FOE_STAR_PICTURE_TIMES = 0x85993f,
    FOE_STAR_SHADOW_LAYOUTS = 0x859945, CUP_FLASH_TIMES = 0x859a64,

    /* Values. */
    SOUND_NONE = 0, STAR_WITHOUT_OWNER = 2, STAR_SLOWEST = 6, BUCKET_CUP = 9,
    TASK_FOE_FLASH = 0x5f, SPEED_SLOW = 0xa0, SPEED_MIDDLE = 0x200, SPEED_FAST = 0x400,
    SPEED_FASTEST = 0xa00, LAYOUTS_FOES = 0xc833, LAYOUTS_CUP_FLASH = 0xcbf5, NO_PICTURE = 0xffff,
};

static RecompReturn FoeStarShadow(CpuState *cpu);
static RecompReturn FoeStarSpinBack(CpuState *cpu);

/* $85:90AD: Task $77: the changing colors of the foes. Draws nothing; it sleeps while the
 * update works. TASK_WORD_B = step, TASK_WORD_A = frames left of it. */
static RecompReturn FoeColorsTask(CpuState *cpu) {
    Tyx(cpu, 0x90ad);
    StzAbsX(cpu, 0x90ae, TASK_WORD_B);
    StzAbsX(cpu, 0x90b1, TASK_WORD_A);
    SetTaskUpdate(cpu, 0x90b4, 0x8590d5);   /* FoeColorsUpdate */
    LdyDp(cpu, 0x90c0, DP_TASK);
    SetAbsY(cpu, 0x90c2, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0x90c8, 0x8590c0);
    return Rtl(cpu, 0x90d4);
}

/* $85:90D5: Update of the foe colors: when the step is over, copy the 16 colors of the next
 * one to color $F0. The list of times ends with $FF. Ends the task when only the cup is left
 * (LAST_FOE_TASK is set). */
static RecompReturn FoeColorsUpdate(CpuState *cpu) {
    /* The last foe became the cup: no colors are needed any more. */
    LdaAbs(cpu, 0x90d5, LAST_FOE_TASK);
    if (!Bmi(cpu, 0x90d8)) {
        LdyDp(cpu, 0x90da, DP_TASK);
        JmpLong(cpu, 0x90dc, 0x80);
        return KdcHleTaskFree(cpu);
    }
    DecTask(cpu, 0x90e0, TASK_WORD_A);
    if (!Bpl(cpu, 0x90e4)) {
        /* The next step; $FF starts over. */
        LdaAbsY(cpu, 0x90e6, TASK_WORD_B);
        IncA(cpu, 0x90e9);
        for (;;) {
            StaAbsY(cpu, 0x90ea, TASK_WORD_B);
            Tax(cpu, 0x90ed);
            LdaLongX(cpu, 0x90ee, FOE_COLOR_TIMES);
            AndImm(cpu, 0x90f2, 0xff);
            CmpImm(cpu, 0x90f5, 0xff);
            if (Bne(cpu, 0x90f8)) break;
            LdaImm(cpu, 0x90fa, 0);
            Bra(cpu, 0x90fd);
        }
        DecA(cpu, 0x90ff);
        StaAbsY(cpu, 0x9100, TASK_WORD_A);
        /* 32 bytes for each step, from $98:C922. */
        Txa(cpu, 0x9103);
        for (unsigned i = 0; i < 5; ++i)
            AslA(cpu, (uint16_t)(0x9104 + i));
        AddImm(cpu, 0x9109, 0xc922);
        Tax(cpu, 0x910d);
        LdyImm(cpu, 0x910e, 0xf0);
        LdaImm(cpu, 0x9111, 0x20);
        JmpLong(cpu, 0x9114, 0x80);
        return KdcHlePaletteCopy(cpu);
    }
    return Rtl(cpu, 0x9118);
}

/* $85:9126: Task $49, a foe for its whole life. It starts with FOE_KIND, FOE_CELL_SHAPE and
 * FOE_HEIGHT set by its creator. It rises if it floats, waits, turns into a star when a ball
 * hits it, and becomes the cup when it was the last one. */
static RecompReturn FoeTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x9126, TASK_LAYOUTS, LAYOUTS_FOES);
    /* The cup will stand here. */
    LdaAbsY(cpu, 0x912c, TASK_X);
    StaAbsY(cpu, 0x912f, FOE_HOME_X);
    LdaAbsY(cpu, 0x9132, TASK_Y);
    StaAbsY(cpu, 0x9135, FOE_HOME_Y);
    SetAbsY(cpu, 0x9138, TASK_WORD_H, 0);
    StaAbsY(cpu, 0x913e, TASK_WORD_I);
    IncA(cpu, 0x9141);
    StaAbsY(cpu, 0x9142, TASK_WORD_D);
    /* On a slope the foe stands higher or lower in its cell. */
    LdaAbsY(cpu, 0x9145, FOE_CELL_SHAPE);
    AslA(cpu, 0x9148);
    Tax(cpu, 0x9149);
    LdaAbsY(cpu, 0x914a, TASK_Y);
    AddLongX(cpu, 0x914d, FOE_SHAPE_OFFSETS);
    StaAbsY(cpu, 0x9152, TASK_Y);
    StaAbsY(cpu, 0x9155, FOE_SHADOW_Y);
    LdaAbsY(cpu, 0x9158, TASK_WORD_A);
    StaAbsY(cpu, 0x915b, TASK_WORD_E);
    /* The first layout of its kind. */
    LdaAbsY(cpu, 0x915e, FOE_KIND);
    Tax(cpu, 0x9161);
    LdaLongX(cpu, 0x9162, FOE_FIRST_LAYOUTS);
    AndImm(cpu, 0x9166, 0xff);
    StaAbsY(cpu, 0x9169, TASK_ANIMATION);
    /* Wait a few frames that depend on the kind, so that the kinds do not all upload in the
     * same frame. */
    LdaAbsX(cpu, 0x916c, FOE_ART_NUMBER);
    AndImm(cpu, 0x916f, 0xff);
    JSL_AWAY(0x9172, 0x80e445);   /* TaskSleep */
    /* From here on the update of its kind animates it. */
    LdaAbsY(cpu, 0x9176, FOE_KIND);
    LdaWordTable(cpu, 0x9179, FOE_UPDATES);
    StaAbsY(cpu, 0x917f, TASK_CALLBACK_PC);
    SetAbsY(cpu, 0x9182, TASK_CALLBACK_BANK, 0x85);
    /* A floating foe rises first; SHOT_HOLD keeps the player from shooting meanwhile. */
    LdaAbsY(cpu, 0x9188, FOE_HEIGHT);
    if (!Beq(cpu, 0x918b)) {
        IncAbs(cpu, 0x918d, SHOT_HOLD);
        SetTaskReturn(cpu, 0x9190, 0x8591a0);
        JmpLong(cpu, 0x919c, 0x85);
        goto at_927a;
    }
    for (;;) {
        /* Look once a frame: is it the last foe, or was it hit? */
    case 0x91a0:
        SLEEP(0x91a0, 0);
        LdaAbsY(cpu, 0x91a7, TASK_WORD_C);
        if (!Beq(cpu, 0x91aa)) {
            Bra(cpu, 0x91ac);
            break;
        }
        LdaAbsY(cpu, 0x91ae, TASK_WORD_E);
        if (!Bmi(cpu, 0x91b1)) {
            Bra(cpu, 0x91b3);
            continue;
        }
        /* Hit: a star from now on. A later hit comes here again. */
        JSR_AWAY(0x91b5, 0x8597dc);   /* FoeHitStar */
        SetTaskUpdate(cpu, 0x91b8, 0x859892);   /* FoeStarUpdate */
        Bra(cpu, 0x91c4);
    }
    /* The last foe hides, with only its shadow, as long as the cup scene keeps TASK_WORD_C
     * at 1. */
    SetAbsY(cpu, 0x91c6, TASK_CALLBACK_PC, 0);
    SetAbsY(cpu, 0x91cc, TASK_ANIMATION, NO_PICTURE);
    for (;;) {
        LdaAbsY(cpu, 0x91d2, TASK_WORD_C);
        DecA(cpu, 0x91d5);
        if (Bne(cpu, 0x91d6)) break;
        GUEST_CALL(JslGuest(cpu, 0x91d8, 0x859753));   /* KdcHleEnemyShadow */
        LdyDp(cpu, 0x91dc, DP_TASK);
        SLEEP(0x91de, 0);
        Bra(cpu, 0x91e5);
    }
    /* Then it is the cup, on the ground of the cell. */
    LdaAbsY(cpu, 0x91e7, FOE_HOME_X);
    StaAbsX(cpu, 0x91ea, TASK_X);
    LdaAbsY(cpu, 0x91ed, FOE_HOME_Y);
    StaAbsX(cpu, 0x91f0, TASK_Y);
    /* Three shapes of the cup, for flat ground and two slopes. */
    LdaAbs(cpu, 0x91f3, CUP_SHAPE);
    LdaWordTable(cpu, 0x91f6, CUP_LAYOUTS);
    StaAbsY(cpu, 0x91fc, TASK_LAYOUTS);
    SetAbsY(cpu, 0x91ff, TASK_SPRITE_BUCKET, BUCKET_CUP);
    SetAbsY(cpu, 0x9205, TASK_ANIMATION, 0);
    /* It stays like this for the rest of the hole. */
    LdyDp(cpu, 0x920b, DP_TASK);
    SetAbsY(cpu, 0x920d, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0x9213, 0x85920b);
    return Rtl(cpu, 0x921f);
    for (;;) {
    at_927a:
        /* Rise: not before the READY sign is gone. */
        LdaAbs(cpu, 0x927a, READY_SIGN_DONE);
        if (Bne(cpu, 0x927d)) break;
        SLEEP(0x927f, 0);
        Bra(cpu, 0x9286);
    }
    do {
        /* FOE_HEIGHT times 16 is the way up in pixels. */
        LdyDp(cpu, 0x9288, DP_TASK);
        LdaAbsY(cpu, 0x928a, FOE_HEIGHT);
        OraImm(cpu, 0x928d, 0x1000);
        StaLong(cpu, 0x9290, WRMPYA);
        /* Is the foe on the screen? With a screen place 1 to 3 pixels above the top this
         * test repeats without a pause. */
        LdaAbsY(cpu, 0x9294, TASK_X);
        SubAbs(cpu, 0x9297, BG_SCROLL_X);
        CmpImm(cpu, 0x929b, 0xffd6);
        if (!Bcs(cpu, 0x929e)) {
            CmpImm(cpu, 0x92a0, 0xe8);
            if (Bcs(cpu, 0x92a3)) goto at_92e6;
        }
        LdaAbsY(cpu, 0x92a5, TASK_Y);
        SubAbs(cpu, 0x92a8, BG_SCROLL_Y);
        CmpImm(cpu, 0x92ac, 0xfffd);
    } while (Bcs(cpu, 0x92af));
    CmpImm(cpu, 0x92b1, 0xf4);
    if (!Bcs(cpu, 0x92b4)) {
        /* On the screen: rise half a pixel a frame, with the shadow on the ground. */
        SetAbsY(cpu, 0x92b6, TASK_VELOCITY_Y_FRACTION, 0x8000);
        SetAbsY(cpu, 0x92bc, TASK_VELOCITY_Y, 0xffff);
        LdaLong(cpu, 0x92c2, RDMPYL);
        AslA(cpu, 0x92c6);
        StaAbsY(cpu, 0x92c7, TASK_LOOPS);
        do {
            GUEST_CALL(JslGuest(cpu, 0x92ca, 0x859753));   /* KdcHleEnemyShadow */
            SLEEP(0x92ce, 0);
            DecTask(cpu, 0x92d5, TASK_LOOPS);
        } while (Bne(cpu, 0x92d9));
        /* It is up. */
        StzAbsX(cpu, 0x92db, TASK_VELOCITY_Y_FRACTION);
        StzAbsX(cpu, 0x92de, TASK_VELOCITY_Y);
        DecAbs(cpu, 0x92e1, SHOT_HOLD);
        Bra(cpu, 0x92e4);
    } else {
    at_92e6:
        /* Off the screen: it is up at once. */
        LdaAbsY(cpu, 0x92e6, TASK_Y);
        SubLong(cpu, 0x92e9, RDMPYL);
        StaAbsY(cpu, 0x92ee, TASK_Y);
        DecAbs(cpu, 0x92f1, SHOT_HOLD);
    }
    /* The last one that rises ends the sound. */
    LdaAbs(cpu, 0x92f4, SHOT_HOLD);
    if (!Bne(cpu, 0x92f7)) {
        GUEST_CALL(PlaySound(cpu, 0x92f9, SOUND_NONE));
    }
    LdyDp(cpu, 0x9300, DP_TASK);
    /* Go on at the return address. */
    LdaAbsY(cpu, 0x9302, 0x641c);
    StaDp(cpu, 0x9305, 0xde);
    LdaAbsY(cpu, 0x9307, 0x649c);
    StaDp(cpu, 0x930a, 0xe0);
    return JmlAway(cpu, 0x930c, 0x1ede);
    }
}

/* $85:930F: Update of a foe while SCENE_HOLD_B is set: only its shadow. Afterwards the
 * update of its kind goes on. */
static RecompReturn FoeHeldUpdate(CpuState *cpu) {
    LdaAbs(cpu, 0x930f, SCENE_HOLD_B);
    if (!Beq(cpu, 0x9312)) {
        JmpAbs(cpu, 0x9314);
        return KdcHleEnemyShadow(cpu);
    }
    LdaAbsY(cpu, 0x9317, FOE_KIND);
    LdaWordTable(cpu, 0x931a, FOE_UPDATES);
    StaAbsY(cpu, 0x9320, TASK_CALLBACK_PC);
    SetAbsY(cpu, 0x9323, TASK_CALLBACK_BANK, 0x85);
    return Rtl(cpu, 0x9329);
}

/* $85:932A: Update of a foe of kind 0: five tile images with their own times. Its layout
 * changes between 0 and 1 each time the five are through. TASK_WORD_H = step, TASK_WORD_D =
 * frames left, TASK_WORD_I = layout. */
static RecompReturn FoeKindZeroUpdate(CpuState *cpu) {
    /* The scene holds the course: only the shadow until it is over. */
    LdaAbs(cpu, 0x932a, SCENE_HOLD_B);
    if (!Beq(cpu, 0x932d)) {
        SetTaskUpdate(cpu, 0x932f, 0x85930f);   /* FoeHeldUpdate */
        JmpAbs(cpu, 0x933b);
        return KdcHleEnemyShadow(cpu);
    }
    /* The time of the step is over. */
    DecTask(cpu, 0x933e, TASK_WORD_D);
    if (!Bne(cpu, 0x9342)) {
        LdaAbsY(cpu, 0x9344, TASK_WORD_H);
        IncA(cpu, 0x9347);
        CmpImm(cpu, 0x9348, 5);
        if (!Bcc(cpu, 0x934b)) {
            /* All five shown: change the layout and start again. */
            LdaAbsY(cpu, 0x934d, TASK_WORD_I);
            EorImm(cpu, 0x9350, 1);
            StaAbsY(cpu, 0x9353, TASK_WORD_I);
            AddImm(cpu, 0x9356, 0);
            StaAbsY(cpu, 0x935a, TASK_ANIMATION);
            LdaImm(cpu, 0x935d, 0);
        }
        StaAbsY(cpu, 0x9360, TASK_WORD_H);
        Tax(cpu, 0x9363);
        LdaLongX(cpu, 0x9364, FOE_KIND_ZERO_TIMES);
        AndImm(cpu, 0x9368, 0xff);
        StaAbsY(cpu, 0x936b, TASK_WORD_D);
        /* The first foe of the kind uploads the tiles for all of them. */
        LdaAbs(cpu, 0x936e, FOE_IMAGES_QUEUED);
        AndImm(cpu, 0x9371, 0xff);
        if (!Bne(cpu, 0x9374)) {
            IncAbs(cpu, 0x9376, FOE_IMAGES_QUEUED);
            Txa(cpu, 0x9379);
            LdaWordTable(cpu, 0x937a, FOE_KIND_ZERO_IMAGES_FIRST);
            StaAbs(cpu, 0x9380, FOE_UPLOAD_FIRST);
            LdaLongX(cpu, 0x9383, FOE_KIND_ZERO_IMAGES_SECOND);
            StaAbs(cpu, 0x9387, FOE_UPLOAD_SECOND);
            LdaImm(cpu, 0x938a, 0x154d);
            GUEST_CALL(JslBody(cpu, 0x938d, 0x85, FoeImageUpload));
        }
    }
    JmpAbs(cpu, 0x9391);
    return KdcHleEnemyShadow(cpu);
}

/* $85:93AD: Update of a foe of kind 8: four steps with a layout and a time each. A step
 * without an upload in the list keeps the tiles. */
static RecompReturn FoeKindEightUpdate(CpuState *cpu) {
    /* The scene holds the course: only the shadow until it is over. */
    LdaAbs(cpu, 0x93ad, SCENE_HOLD_B);
    if (!Beq(cpu, 0x93b0)) {
        SetTaskUpdate(cpu, 0x93b2, 0x85930f);   /* FoeHeldUpdate */
        JmpAbs(cpu, 0x93be);
        return KdcHleEnemyShadow(cpu);
    }
    DecTask(cpu, 0x93c1, TASK_WORD_D);
    if (!Bne(cpu, 0x93c5)) {
        /* The next of four steps. */
        LdaAbsY(cpu, 0x93c7, TASK_WORD_H);
        IncA(cpu, 0x93ca);
        AndImm(cpu, 0x93cb, 3);
        StaAbsY(cpu, 0x93ce, TASK_WORD_H);
        Tax(cpu, 0x93d1);
        LdaLongX(cpu, 0x93d2, FOE_KIND_EIGHT_LAYOUTS);
        AndImm(cpu, 0x93d6, 0xff);
        StaAbsY(cpu, 0x93d9, TASK_ANIMATION);
        LdaLongX(cpu, 0x93dc, FOE_KIND_EIGHT_TIMES);
        AndImm(cpu, 0x93e0, 0xff);
        StaAbsY(cpu, 0x93e3, TASK_WORD_D);
        /* The first foe of the kind uploads the tiles for all of them. */
        LdaAbs(cpu, 0x93e6, FOE_KIND_EIGHT_QUEUED);
        AndImm(cpu, 0x93e9, 0xff);
        if (!Bne(cpu, 0x93ec)) {
            IncAbs(cpu, 0x93ee, FOE_KIND_EIGHT_QUEUED);
            Txa(cpu, 0x93f1);
            LdaWordTable(cpu, 0x93f2, FOE_KIND_EIGHT_IMAGES_FIRST);
            if (!Beq(cpu, 0x93f8)) {
                StaAbs(cpu, 0x93fa, FOE_KIND_EIGHT_UPLOAD_FIRST);
                LdaLongX(cpu, 0x93fd, FOE_KIND_EIGHT_IMAGES_SECOND);
                StaAbs(cpu, 0x9401, FOE_KIND_EIGHT_UPLOAD_SECOND);
                LdaImm(cpu, 0x9404, 0x15cd);
                GUEST_CALL(JslBody(cpu, 0x9407, 0x85, FoeImageUpload));
            }
        }
    }
    JmpAbs(cpu, 0x940b);
    return KdcHleEnemyShadow(cpu);
}

/* $85:9426: Update of a foe of kind 9: four steps with a layout, a time and two uploads
 * each. */
static RecompReturn FoeKindNineUpdate(CpuState *cpu) {
    /* The scene holds the course: only the shadow until it is over. */
    LdaAbs(cpu, 0x9426, SCENE_HOLD_B);
    if (!Beq(cpu, 0x9429)) {
        SetTaskUpdate(cpu, 0x942b, 0x85930f);   /* FoeHeldUpdate */
        JmpAbs(cpu, 0x9437);
        return KdcHleEnemyShadow(cpu);
    }
    DecTask(cpu, 0x943a, TASK_WORD_D);
    if (!Bne(cpu, 0x943e)) {
        /* The next of four steps. */
        LdaAbsY(cpu, 0x9440, TASK_WORD_H);
        IncA(cpu, 0x9443);
        AndImm(cpu, 0x9444, 3);
        StaAbsY(cpu, 0x9447, TASK_WORD_H);
        Tax(cpu, 0x944a);
        LdaLongX(cpu, 0x944b, FOE_KIND_NINE_TIMES);
        AndImm(cpu, 0x944f, 0xff);
        StaAbsY(cpu, 0x9452, TASK_WORD_D);
        LdaLongX(cpu, 0x9455, FOE_KIND_NINE_LAYOUTS);
        AndImm(cpu, 0x9459, 0xff);
        StaAbsY(cpu, 0x945c, TASK_ANIMATION);
        /* The first foe of the kind uploads the tiles for all of them. */
        LdaAbs(cpu, 0x945f, FOE_KIND_NINE_QUEUED);
        AndImm(cpu, 0x9462, 0xff);
        if (!Bne(cpu, 0x9465)) {
            IncAbs(cpu, 0x9467, FOE_KIND_NINE_QUEUED);
            Txa(cpu, 0x946a);
            LdaWordTable(cpu, 0x946b, FOE_KIND_NINE_IMAGES_FIRST);
            StaAbs(cpu, 0x9471, FOE_KIND_NINE_UPLOAD_FIRST);
            LdaLongX(cpu, 0x9474, FOE_KIND_NINE_IMAGES_SECOND);
            StaAbs(cpu, 0x9478, FOE_KIND_NINE_UPLOAD_SECOND);
            LdaImm(cpu, 0x947b, 0x15dd);
            GUEST_CALL(JslBody(cpu, 0x947e, 0x85, FoeImageUpload));
        }
    }
    JmpAbs(cpu, 0x9482);
    return KdcHleEnemyShadow(cpu);
}

/* $85:949D: Update of a foe of kind 12: eight steps with a layout, a time and two uploads
 * each. */
static RecompReturn FoeKindTwelveUpdate(CpuState *cpu) {
    /* The scene holds the course: only the shadow until it is over. */
    LdaAbs(cpu, 0x949d, SCENE_HOLD_B);
    if (!Beq(cpu, 0x94a0)) {
        SetTaskUpdate(cpu, 0x94a2, 0x85930f);   /* FoeHeldUpdate */
        JmpAbs(cpu, 0x94ae);
        return KdcHleEnemyShadow(cpu);
    }
    DecTask(cpu, 0x94b1, TASK_WORD_D);
    if (!Bne(cpu, 0x94b5)) {
        /* The next of eight steps. */
        LdaAbsY(cpu, 0x94b7, TASK_WORD_H);
        IncA(cpu, 0x94ba);
        AndImm(cpu, 0x94bb, 7);
        StaAbsY(cpu, 0x94be, TASK_WORD_H);
        Tax(cpu, 0x94c1);
        LdaLongX(cpu, 0x94c2, FOE_KIND_TWELVE_LAYOUTS);
        AndImm(cpu, 0x94c6, 0xff);
        StaAbsY(cpu, 0x94c9, TASK_ANIMATION);
        LdaLongX(cpu, 0x94cc, FOE_KIND_TWELVE_TIMES);
        AndImm(cpu, 0x94d0, 0xff);
        StaAbsY(cpu, 0x94d3, TASK_WORD_D);
        /* The first foe of the kind uploads the tiles for all of them. */
        LdaAbs(cpu, 0x94d6, FOE_KIND_TWELVE_QUEUED);
        AndImm(cpu, 0x94d9, 0xff);
        if (!Bne(cpu, 0x94dc)) {
            IncAbs(cpu, 0x94de, FOE_KIND_TWELVE_QUEUED);
            Txa(cpu, 0x94e1);
            LdaWordTable(cpu, 0x94e2, FOE_KIND_TWELVE_IMAGES_FIRST);
            StaAbs(cpu, 0x94e8, FOE_KIND_TWELVE_UPLOAD_FIRST);
            LdaLongX(cpu, 0x94eb, FOE_KIND_TWELVE_IMAGES_SECOND);
            StaAbs(cpu, 0x94ef, FOE_KIND_TWELVE_UPLOAD_SECOND);
            LdaImm(cpu, 0x94f2, 0x160d);
            GUEST_CALL(JslBody(cpu, 0x94f5, 0x85, FoeImageUpload));
        }
    }
    JmpAbs(cpu, 0x94f9);
    return KdcHleEnemyShadow(cpu);
}

/* $85:952C: Update of a foe of any other kind: four steps from the lists of its kind,
 * FOE_STEP_LISTS for layout and time and FOE_IMAGE_LISTS for the two uploads. */
static RecompReturn FoeUpdate(CpuState *cpu) {
    /* The scene holds the course: only the shadow until it is over. */
    LdaAbs(cpu, 0x952c, SCENE_HOLD_B);
    if (!Beq(cpu, 0x952f)) {
        SetTaskUpdate(cpu, 0x9531, 0x85930f);   /* FoeHeldUpdate */
        JmpAbs(cpu, 0x953d);
        return KdcHleEnemyShadow(cpu);
    }
    DecTask(cpu, 0x9540, TASK_WORD_D);
    if (!Bne(cpu, 0x9544)) {
        /* The next of four steps; direct page $00 = its offset, $04 = the kind as a word
         * offset. */
        LdaAbsY(cpu, 0x9546, TASK_WORD_H);
        IncA(cpu, 0x9549);
        AndImm(cpu, 0x954a, 3);
        StaAbsY(cpu, 0x954d, TASK_WORD_H);
        AslA(cpu, 0x9550);
        StaDp(cpu, 0x9551, 0x00);
        LdaAbsY(cpu, 0x9553, FOE_KIND);
        StaDp(cpu, 0x9556, 0x02);
        AslA(cpu, 0x9558);
        Tax(cpu, 0x9559);
        StaDp(cpu, 0x955a, 0x04);
        /* A pointer into this bank for the lists. */
        StzDp(cpu, 0x955c, 0xbc);
        SetDp(cpu, 0x955e, 0xbe, 0x85);
        /* Two bytes a step: layout and time. */
        LdaLongX(cpu, 0x9563, FOE_STEP_LISTS);
        AddDp(cpu, 0x9567, 0x00);
        Tay(cpu, 0x956a);
        LdxDp(cpu, 0x956b, DP_TASK);
        Sep(cpu, 0x956d, 0x20);
        LdaDpLongY(cpu, 0x956f, 0xbc);
        StaAbsX(cpu, 0x9571, TASK_ANIMATION);
        Iny(cpu, 0x9574);
        LdaDpLongY(cpu, 0x9575, 0xbc);
        StaAbsX(cpu, 0x9577, TASK_WORD_D);
        Rep(cpu, 0x957a, 0x20);
        /* The first foe of the kind uploads the tiles for all of them. */
        LdxDp(cpu, 0x957c, 0x02);
        LdaAbsX(cpu, 0x957e, FOE_IMAGES_QUEUED);
        AndImm(cpu, 0x9581, 0xff);
        if (!Bne(cpu, 0x9584)) {
            IncAbsX(cpu, 0x9586, FOE_IMAGES_QUEUED);
            /* The kind times 16 finds its upload records. */
            LdaDp(cpu, 0x9589, 0x04);
            Xba(cpu, 0x958b);
            OraImm(cpu, 0x958c, 8);
            StaLong(cpu, 0x958f, WRMPYA);
            LdxDp(cpu, 0x9593, 0x04);
            /* Four bytes a step: the sources of the two uploads. */
            LdaDp(cpu, 0x9595, 0x00);
            AslA(cpu, 0x9597);
            AddLongX(cpu, 0x9598, FOE_IMAGE_LISTS);
            Tay(cpu, 0x959d);
            LdaLong(cpu, 0x959e, RDMPYL);
            Tax(cpu, 0x95a2);
            LdaDpLongY(cpu, 0x95a3, 0xbc);
            StaAbsX(cpu, 0x95a5, FOE_UPLOAD_FIRST);
            Iny(cpu, 0x95a8);
            Iny(cpu, 0x95a9);
            LdaDpLongY(cpu, 0x95aa, 0xbc);
            StaAbsX(cpu, 0x95ac, FOE_UPLOAD_SECOND);
            Txa(cpu, 0x95af);
            AddImm(cpu, 0x95b0, 0x154d);
            GUEST_CALL(JslBody(cpu, 0x95b4, 0x85, FoeImageUpload));
        }
    }
    JmpAbs(cpu, 0x95b8);
    return KdcHleEnemyShadow(cpu);
}

/* $85:97BA: A = address in bank $00 of two upload records of 8 bytes. Queue both. Keeps the
 * direct page and the data bank. */
RecompReturn FoeImageUpload(CpuState *cpu) {
    Phb(cpu, 0x97ba);
    Phd(cpu, 0x97bb);
    Pha(cpu, 0x97bc);
    Pha(cpu, 0x97bd);
    Pld(cpu, 0x97be);
    Pea(cpu, 0x97bf, 0x0000);
    Plb(cpu, 0x97c2);
    Plb(cpu, 0x97c3);
    LdaImm(cpu, 0x97c4, 0);
    GUEST_CALL(JslGuest(cpu, 0x97c7, 0x8086e6));   /* KdcHleUploadQueue */
    Pla(cpu, 0x97cb);
    AddImm(cpu, 0x97cc, 8);
    Pha(cpu, 0x97d0);
    Pld(cpu, 0x97d1);
    LdaImm(cpu, 0x97d2, 0);
    GUEST_CALL(JslGuest(cpu, 0x97d5, 0x8086e6));   /* KdcHleUploadQueue */
    Pld(cpu, 0x97d9);
    Plb(cpu, 0x97da);
    return Rtl(cpu, 0x97db);
}

/* $85:97DC: Y = a foe that was just hit by the ball of player TASK_WORD_A. Turn it into a
 * star of that player, or hand the star over. The first hit creates the flash (task $5F) and
 * counts STARS_CHANGED_HANDS; later ones play a sound by the speed. The speed of the ball
 * also sets how fast the star spins, its direction how it turns. */
static RecompReturn FoeHitStar(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Direct page $06 = 1 for the first hit, which has a sound of its own elsewhere. */
    StzDp(cpu, 0x97dc, 0x06);
    LdaAbsY(cpu, 0x97de, TASK_CLONE_NUMBER);
    CmpImm(cpu, 0x97e1, STAR_WITHOUT_OWNER);
    if (!Bne(cpu, 0x97e4)) {
        IncDp(cpu, 0x97e6, 0x06);
        SetAbsY(cpu, 0x97e8, TASK_ANIMATION, 0);
        LdaAbsY(cpu, 0x97ee, TASK_X);
        Tax(cpu, 0x97f1);
        LdaAbsY(cpu, 0x97f2, TASK_Y);
        Tay(cpu, 0x97f5);
        LdaImm(cpu, 0x97f6, TASK_FOE_FLASH);
        GUEST_CALL(JslGuest(cpu, 0x97f9, 0x80e4f2));   /* KdcHleTaskCreateWorld */
        IncAbs(cpu, 0x97fd, STARS_CHANGED_HANDS);
        LdyDp(cpu, 0x9800, DP_TASK);
    }
    /* The first update starts a level and a picture. */
    SetAbsY(cpu, 0x9802, TASK_WORD_J, 1);
    StaAbsY(cpu, 0x9808, TASK_WORD_G);
    /* The larger of the two speeds along x and y; direct page $04 tells which. */
    LdaAbsY(cpu, 0x980b, TASK_WORD_A);
    AslA(cpu, 0x980e);
    Tax(cpu, 0x980f);
    StzDp(cpu, 0x9810, 0x04);
    LdaAbsX(cpu, 0x9812, PLAYER_VELOCITY_X);
    if (!Bpl(cpu, 0x9815)) {
        EorImm(cpu, 0x9817, 0xffff);
        IncA(cpu, 0x981a);
    }
    StaDp(cpu, 0x981b, 0xb0);
    LdaAbsX(cpu, 0x981d, PLAYER_VELOCITY_Y);
    if (!Bpl(cpu, 0x9820)) {
        EorImm(cpu, 0x9822, 0xffff);
        IncA(cpu, 0x9825);
    }
    CmpDp(cpu, 0x9826, 0xb0);
    if (!Bcs(cpu, 0x9828)) {
        LdaDp(cpu, 0x982a, 0xb0);
        IncDp(cpu, 0x982c, 0x04);
    }
    /* Speed to level: 0 is the fastest. */
    Tax(cpu, 0x982e);
    LdaImm(cpu, 0x982f, 0);
    CpxImm(cpu, 0x9832, SPEED_FASTEST);
    if (!Bcs(cpu, 0x9835)) {
        IncA(cpu, 0x9837);
        CpxImm(cpu, 0x9838, SPEED_FAST);
        if (!Bcs(cpu, 0x983b)) {
            IncA(cpu, 0x983d);
            CpxImm(cpu, 0x983e, SPEED_MIDDLE);
            if (!Bcs(cpu, 0x9841)) {
                IncA(cpu, 0x9843);
                CpxImm(cpu, 0x9844, SPEED_SLOW);
                if (!Bcs(cpu, 0x9847)) IncA(cpu, 0x9849);
            }
        }
    }
    StaAbsY(cpu, 0x984a, TASK_WORD_F);
    /* A star that changes hands: sounds $28 to $2C by the level. */
    LdxDp(cpu, 0x984d, 0x06);
    if (!Bne(cpu, 0x984f)) {
        AddImm(cpu, 0x9851, 0x28);
        GUEST_CALL(JslGuest(cpu, 0x9855, 0x80b542));   /* KdcHleSoundEffectPlay */
    }
    /* Which way it turns, and the new owner. */
    LdaAbsY(cpu, 0x9859, TASK_WORD_A);
    AslA(cpu, 0x985c);
    Tax(cpu, 0x985d);
    JSL_AWAY(0x985e, 0x859951);   /* FoeStarSpinDirection */
    LdyDp(cpu, 0x9862, DP_TASK);
    StaAbsY(cpu, 0x9864, TASK_CLONE_PARENT);
    LdaAbsY(cpu, 0x9867, TASK_WORD_A);
    StaAbsY(cpu, 0x986a, TASK_CLONE_NUMBER);
    StaAbsY(cpu, 0x986d, TASK_WORD_E);
    /* The layouts of that player's stars. */
    LdaWordTable(cpu, 0x9870, FOE_STAR_LAYOUTS);
    StaAbsY(cpu, 0x9876, TASK_LAYOUTS);
    return Rts(cpu, 0x9879);
    }
}

/* $85:987E: Update of a star while SCENE_HOLD_B is set: it does not turn. Afterwards
 * FoeStarUpdate goes on. */
static RecompReturn FoeStarHeldUpdate(CpuState *cpu) {
    LdaAbs(cpu, 0x987e, SCENE_HOLD_B);
    if (!Bne(cpu, 0x9881)) {
        SetTaskUpdate(cpu, 0x9883, 0x859892);   /* FoeStarUpdate */
    }
    JmpAbs(cpu, 0x988f);
    return FoeStarShadow(cpu);
}

/* $85:9892: Update of a star: turn through its eight pictures, slower and slower.
 * TASK_WORD_F = level from 0 (fast) to 6, TASK_WORD_J = frames left on the level,
 * TASK_WORD_G = frames left of the picture. STAR_COLORS_SWAPPED shows it in the other
 * player's color. */
static RecompReturn FoeStarUpdate(CpuState *cpu) {
    /* Stand still while the scene holds the course. */
    LdaAbs(cpu, 0x9892, SCENE_HOLD_B);
    if (!Beq(cpu, 0x9895)) {
        SetTaskUpdate(cpu, 0x9897, 0x85987e);   /* FoeStarHeldUpdate */
        JmpAbs(cpu, 0x98a3);
        return FoeStarShadow(cpu);
    }
    /* While all stars change their owners, both colors alternate. */
    LdaAbsY(cpu, 0x98a6, TASK_WORD_A);
    EorAbs(cpu, 0x98a9, STAR_COLORS_SWAPPED);
    LdaWordTable(cpu, 0x98ac, FOE_STAR_LAYOUTS);
    StaAbsY(cpu, 0x98b2, TASK_LAYOUTS);
    /* The level is over: one slower, and a new picture at once. */
    DecTask(cpu, 0x98b5, TASK_WORD_J);
    if (!Bne(cpu, 0x98b9)) {
        LdaAbsX(cpu, 0x98bb, TASK_WORD_F);
        CmpImm(cpu, 0x98be, STAR_SLOWEST);
        if (!Beq(cpu, 0x98c1)) IncAbsX(cpu, 0x98c3, TASK_WORD_F);
        LdaWordTable(cpu, 0x98c6, FOE_STAR_LEVEL_TIMES);
        StaAbsY(cpu, 0x98cc, TASK_WORD_J);
        SetAbsY(cpu, 0x98cf, TASK_WORD_G, 1);
    }
    /* The picture is over: the next one in the direction of the spin, 0 to 7 in a circle. */
    DecTask(cpu, 0x98d5, TASK_WORD_G);
    if (Bne(cpu, 0x98d9)) return FoeStarShadow(cpu);
    LdaAbsY(cpu, 0x98db, TASK_WORD_F);
    DecA(cpu, 0x98de);
    Tax(cpu, 0x98df);
    LdaLongX(cpu, 0x98e0, FOE_STAR_PICTURE_TIMES);
    AndImm(cpu, 0x98e4, 0xff);
    Tyx(cpu, 0x98e7);
    StaAbsX(cpu, 0x98e8, TASK_WORD_G);
    LdaAbsY(cpu, 0x98eb, TASK_ANIMATION);
    AddAbsX(cpu, 0x98ee, TASK_CLONE_PARENT);
    if (!Bpl(cpu, 0x98f2)) {
        LdaImm(cpu, 0x98f4, 7);
        Bra(cpu, 0x98f7);
    } else {
        CmpImm(cpu, 0x98f9, 8);
        if (!Bcc(cpu, 0x98fc)) LdaImm(cpu, 0x98fe, 0);
    }
    StaAbsY(cpu, 0x9901, TASK_ANIMATION);
    return FoeStarShadow(cpu);
}

/* $85:9904: Y = the star. Draw its shadow on the ground below it, FOE_HEIGHT steps of 16
 * pixels down, with the layout for the shape of its cell. */
static RecompReturn FoeStarShadow(CpuState *cpu) {
    LdaAbsY(cpu, 0x9904, FOE_CELL_SHAPE);
    LdaWordTable(cpu, 0x9907, FOE_STAR_SHADOW_LAYOUTS);
    StaDp(cpu, 0x990d, 0xc0);
    /* FOE_HEIGHT times 16: the distance to the ground. */
    LdaAbsY(cpu, 0x990f, FOE_HEIGHT);
    Xba(cpu, 0x9912);
    Sep(cpu, 0x9913, 0x20);
    LdaImm(cpu, 0x9915, 0x10);
    Rep(cpu, 0x9917, 0x20);
    StaLong(cpu, 0x9919, WRMPYA);
    LdaAbsY(cpu, 0x991d, TASK_X);
    Tax(cpu, 0x9920);
    LdaAbsY(cpu, 0x9921, TASK_Y);
    AddLong(cpu, 0x9924, RDMPYL);
    Tay(cpu, 0x9929);
    LdaImm(cpu, 0x992a, 8);
    JmpLong(cpu, 0x992d, 0x80);
    return KdcHleSpriteSubmitWorld(cpu);
}

/* $85:9951: X = player word of the ball, direct page $04 = 1 when it moves more along x than
 * along y. Returns A = 1 or -1, the way a star turns that this ball hit. It depends on the
 * quarter of the cell the ball is in and the quarter it moves to. Also used by the task that
 * catches a star, in bank $84. */
static RecompReturn FoeStarSpinDirection(CpuState *cpu) {
    /* Direct page $02 = signs of the velocity. */
    StzDp(cpu, 0x9951, 0x02);
    LdaAbsX(cpu, 0x9953, PLAYER_VELOCITY_X);
    if (!Bmi(cpu, 0x9956)) SetDp(cpu, 0x9958, 0x02, 2);
    LdaAbsX(cpu, 0x995d, PLAYER_VELOCITY_Y);
    if (!Bmi(cpu, 0x9960)) IncDp(cpu, 0x9962, 0x02);
    /* Direct page $00 = quarter of the cell: 1 for high x, 2 for high y. */
    StzDp(cpu, 0x9964, 0x00);
    LdaAbsX(cpu, 0x9966, PLAYER_X_FRACTION);
    if (!Bpl(cpu, 0x9969)) IncDp(cpu, 0x996b, 0x00);
    LdaAbsX(cpu, 0x996d, PLAYER_Y_FRACTION);
    if (!Bpl(cpu, 0x9970)) {
        IncDp(cpu, 0x9972, 0x00);
        IncDp(cpu, 0x9974, 0x00);
    }
    /* Any other value would hang here. */
    LdaDp(cpu, 0x9976, 0x00);
    CmpImm(cpu, 0x9978, 4);
    while (Bcs(cpu, 0x997b)) {}
    AslA(cpu, 0x997d);
    Tax(cpu, 0x997e);
    return JmpTableAway(cpu, 0x997f, 0x9982);
}

/* $85:998A: The ball is in the quarter of the cell with low x and low y. Direct page $02 =
 * signs of the velocity: 2 for x and 1 for y when not negative. Returns A = 1 or -1. */
static RecompReturn FoeStarSpinLowXLowY(CpuState *cpu) {
    LdaDp(cpu, 0x998a, 0x02);
    CmpImm(cpu, 0x998c, 2);
    if (Beq(cpu, 0x998f)) return FoeStarSpinBack(cpu);
    if (!Bcc(cpu, 0x9991)) {
        LdaDp(cpu, 0x9993, 0x04);
        if (Beq(cpu, 0x9995)) return FoeStarSpinBack(cpu);
        Bra(cpu, 0x9997);
    }
    LdaImm(cpu, 0x99cc, 1);
    return Rtl(cpu, 0x99cf);
}

/* $85:9999: The same for the quarter with high x and low y. */
static RecompReturn FoeStarSpinHighXLowY(CpuState *cpu) {
    LdaDp(cpu, 0x9999, 0x02);
    if (Beq(cpu, 0x999b)) {
        LdaImm(cpu, 0x99cc, 1);
        return Rtl(cpu, 0x99cf);
    }
    CmpImm(cpu, 0x999d, 2);
    if (Bcs(cpu, 0x99a0)) return FoeStarSpinBack(cpu);
    LdaDp(cpu, 0x99a2, 0x04);
    if (Beq(cpu, 0x99a4)) return FoeStarSpinBack(cpu);
    Bra(cpu, 0x99a6);
    LdaImm(cpu, 0x99cc, 1);
    return Rtl(cpu, 0x99cf);
}

/* $85:99A8: The same for the quarter with low x and high y. */
static RecompReturn FoeStarSpinLowXHighY(CpuState *cpu) {
    LdaDp(cpu, 0x99a8, 0x02);
    if (Beq(cpu, 0x99aa)) return FoeStarSpinBack(cpu);
    CmpImm(cpu, 0x99ac, 2);
    if (!Beq(cpu, 0x99af)) {
        Bra(cpu, 0x99b1);
        LdaImm(cpu, 0x99cc, 1);
        return Rtl(cpu, 0x99cf);
    }
    LdaDp(cpu, 0x99b3, 0x04);
    if (Beq(cpu, 0x99b5)) return FoeStarSpinBack(cpu);
    Bra(cpu, 0x99b7);
    LdaImm(cpu, 0x99cc, 1);
    return Rtl(cpu, 0x99cf);
}

/* $85:99B9: The same for the quarter with high x and high y. */
static RecompReturn FoeStarSpinHighXHighY(CpuState *cpu) {
    LdaDp(cpu, 0x99b9, 0x02);
    if (!Beq(cpu, 0x99bb)) {
        CmpImm(cpu, 0x99bd, 2);
        if (Beq(cpu, 0x99c0)) {
            LdaImm(cpu, 0x99cc, 1);
            return Rtl(cpu, 0x99cf);
        }
        Bra(cpu, 0x99c2);
        return FoeStarSpinBack(cpu);
    }
    LdaDp(cpu, 0x99c4, 0x04);
    if (Beq(cpu, 0x99c6)) {
        LdaImm(cpu, 0x99cc, 1);
        return Rtl(cpu, 0x99cf);
    }
    return FoeStarSpinBack(cpu);
}

/* $85:99C8: Return A = -1; the shared end of the four quarters. */
static RecompReturn FoeStarSpinBack(CpuState *cpu) {
    LdaImm(cpu, 0x99c8, 0xffff);
    return Rtl(cpu, 0x99cb);
}

/* $85:99D0: Task $5C of the cup scene: a flash that falls from the last foe to the ground.
 * TASK_WORD_A = number of steps of 5 pixels, TASK_WORD_C = TASK_Y at the end. Clears
 * CUP_SCENE_A when it is there, and ends. */
static RecompReturn CupFlashFallTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x99d0, TASK_LAYOUTS, LAYOUTS_CUP_FLASH);
    /* The flash appears. */
    SetAbsY(cpu, 0x99d6, TASK_ANIMATION, 0);
    SLEEP(0x99dc, 1);
    IncTask(cpu, 0x99e3, TASK_ANIMATION);
    SLEEP(0x99e7, 3);
    /* It flickers while it falls. */
    SetTaskUpdate(cpu, 0x99ee, 0x859a43);   /* CupFlashFallUpdate */
    for (;;) {
        /* Five pixels a frame, TASK_WORD_A times. */
        SLEEP(0x99fa, 0);
        LdaAbsY(cpu, 0x9a01, TASK_WORD_A);
        if (Beq(cpu, 0x9a04)) break;
        Tax(cpu, 0x9a06);
        LdaAbsY(cpu, 0x9a07, TASK_Y);
        AddImm(cpu, 0x9a0a, 5);
        StaAbsY(cpu, 0x9a0e, TASK_Y);
        Dex(cpu, 0x9a11);
        Txa(cpu, 0x9a12);
        StaAbsY(cpu, 0x9a13, TASK_WORD_A);
        Bra(cpu, 0x9a16);
    }
    /* Exactly on the ground. */
    LdaAbsY(cpu, 0x9a18, TASK_WORD_C);
    StaAbsY(cpu, 0x9a1b, TASK_Y);
    SLEEP(0x9a1e, 0);
    /* Tell the cup scene, and leave a frame later. */
    SetAbsY(cpu, 0x9a25, TASK_CALLBACK_PC, 0);
    StzAbs(cpu, 0x9a2b, CUP_SCENE_A);
    SLEEP(0x9a2e, 0);
    LdyDp(cpu, 0x9a35, DP_TASK);
    JmpLong(cpu, 0x9a37, 0x80);
    return KdcHleTaskFree(cpu);
    }
}

/* $85:9A43: Update of the falling flash: change between its two pictures, which have their
 * own times. TASK_WORD_D counts the frames. */
static RecompReturn CupFlashFallUpdate(CpuState *cpu) {
    LdaAbsY(cpu, 0x9a43, TASK_ANIMATION);
    AslA(cpu, 0x9a46);
    Tax(cpu, 0x9a47);
    LdaAbsY(cpu, 0x9a48, TASK_WORD_D);
    CmpLongX(cpu, 0x9a4b, CUP_FLASH_TIMES);
    if (!Bcs(cpu, 0x9a4f)) {
        IncTask(cpu, 0x9a51, TASK_WORD_D);
        return Rtl(cpu, 0x9a55);
    }
    Tyx(cpu, 0x9a56);
    StzAbsX(cpu, 0x9a57, TASK_WORD_D);
    LdaAbsY(cpu, 0x9a5a, TASK_ANIMATION);
    EorImm(cpu, 0x9a5d, 1);
    StaAbsY(cpu, 0x9a60, TASK_ANIMATION);
    return Rtl(cpu, 0x9a63);
}

const KdcRoutine kdc_course_foes_routines[] = {
    { 0x8590ad, 3, 0, FoeColorsTask, NULL },
    { 0x8590d5, 3, 0, FoeColorsUpdate, NULL },
    { 0x859126, 3, 0, FoeTask, RESUMES(0x9176, 0x91a0, 0x91a7, 0x91b8, 0x91e5, 0x9286, 0x92d5) },
    { 0x85930f, 3, 0, FoeHeldUpdate, NULL },
    { 0x85932a, 3, 0, FoeKindZeroUpdate, NULL },
    { 0x8593ad, 3, 0, FoeKindEightUpdate, NULL },
    { 0x859426, 3, 0, FoeKindNineUpdate, NULL },
    { 0x85949d, 3, 0, FoeKindTwelveUpdate, NULL },
    { 0x85952c, 3, 0, FoeUpdate, NULL },
    { 0x8597ba, 3, 0, FoeImageUpload, NULL },
    { 0x8597dc, 2, 0, FoeHitStar, RESUMES(0x9862) },
    { 0x85987e, 3, 0, FoeStarHeldUpdate, NULL },
    { 0x859892, 3, 0, FoeStarUpdate, NULL },
    { 0x859904, 3, 0, FoeStarShadow, NULL },
    { 0x859951, 0, 0, FoeStarSpinDirection, NULL },
    { 0x85998a, 3, 0, FoeStarSpinLowXLowY, NULL },
    { 0x859999, 3, 0, FoeStarSpinHighXLowY, NULL },
    { 0x8599a8, 3, 0, FoeStarSpinLowXHighY, NULL },
    { 0x8599b9, 3, 0, FoeStarSpinHighXHighY, NULL },
    { 0x8599c8, 3, 0, FoeStarSpinBack, NULL },
    { 0x8599d0, 3, 0, CupFlashFallTask, RESUMES(0x99e3, 0x99ee, 0x9a01, 0x9a25, 0x9a35) },
    { 0x859a43, 3, 0, CupFlashFallUpdate, NULL },
};
const unsigned kdc_course_foes_routine_count =
    sizeof(kdc_course_foes_routines) / sizeof(kdc_course_foes_routines[0]);

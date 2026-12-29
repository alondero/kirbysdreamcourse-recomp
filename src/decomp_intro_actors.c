/* Actors of the course introduction: $86:8046-$86:933F.
 *
 * The foes, Gordos, Whispy Woods, Kracko, King Dedede and small effects around the Kirbys.
 * These tasks play a fixed part and end or rest; the Kirbys tell them when. See
 * src/decomp_intro_solo_a.c for the Kirbys.
 *
 * docs/course-introduction.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"
#include "decomp_intro_pictures.h"

enum {
    /* Direct page. */
    STEP_TIMES_TWO = 0x00,
    UNREAD_WORD = 0x80,                     /* nothing reads this place */
    SPARK_OFFSET_X = 0xbc, SPARK_OFFSET_Y = 0xbe, LAYER_TABLE = 0xbc,   /* three bytes */
    DP_LAYOUT = 0xc0, DP_SCREEN_X = 0xc2, LAYOUT_ENTRY = 0xde, LAYOUT_ENTRY_BANK = 0xe0,
    DP_TASK_ENTRY = 0xde, DP_TASK_ENTRY_BANK = 0xe0,

    /* Memory and tables. */
    LAYOUT_BANK = 0x9e, BOSS_LAYER_A = 0xed11, BOSS_LAYER_B = 0xed13, BOSS_LAYER_C = 0xed15,
    BOSS_ORDER_BC = 0xed19, BOSS_ORDER_A = 0xed1b,
    GORDO_PATHS = 0x89c4,                   /* the seven routines */
    GORDO_BOB_STEPS = 0x84de0f, SPARK_SCATTER_Y = 0x8588ac, FOE_UPDATES = 0x859238,
    CUP_LAYOUTS = 0x859268, FOE_STAR_LAYOUTS = 0x85987a,
    FOE_CUP_SHAPES = 0x8681c8,              /* by the variant of the foe */
    WHISPY_STEPS = 0x8688b2,                /* picture, frames, next step */
    SPECK_PATHS = 0x868e1a,                 /* X and Y of 12 points for each of three places */

    /* Words of a foe and of the star that it becomes (src/decomp_course_foes.c). */
    FOE_HIT_BY = TASK_WORD_A, FOE_WAS_HIT = TASK_WORD_E, FOE_TIME_LEFT = TASK_WORD_C,
    FOE_STEP = TASK_WORD_H, FOE_STEP_TIME = TASK_WORD_D, FOE_LAYOUT = TASK_WORD_I,
    STAR_LEVEL = TASK_WORD_F, STAR_LEVEL_TIME = TASK_WORD_J, STAR_PICTURE_TIME = TASK_WORD_G,
    STAR_SPIN = TASK_CLONE_PARENT,
    FLASH_STEPS_LEFT = TASK_WORD_A, FLASH_HEIGHT = TASK_WORD_B, FLASH_END_Y = TASK_WORD_C,
    FLASH_PICTURE_TIME = TASK_WORD_D,

    /* Words of a Kirby that the other tasks look at. */
    SCREEN_MOTION = TASK_WORD_H, KRACKO_SIGNAL = TASK_WORD_D, DIZZY_STARS_END = TASK_WORD_H,
    FLAMES_END = TASK_WORD_D,

    /* The scroller: speed, and the fractions of the place of the screen. */
    SCROLL_X_FRACTION = TASK_WORD_A, SCROLL_X = TASK_WORD_D, SCROLL_Y_FRACTION = TASK_WORD_C,
    SCROLL_Y = TASK_WORD_H, SCROLL_OWNER = TASK_WORD_B, LEFT_FRACTION = TASK_WORD_I,
    TOP_FRACTION = TASK_WORD_E,

    /* Kracko and his lightning (src/decomp_kracko.c). */
    KRACKO_OWNER = TASK_WORD_B, KRACKO_STATE = TASK_WORD_D, KRACKO_SHADOW_SHOWN = TASK_WORD_H,
    KRACKO_SPARES_PLAYER_1 = TASK_WORD_I, KRACKO_SPARES_PLAYER_2 = TASK_WORD_E,
    KRACKO_DESTROYED = TASK_WORD_G, ITS_KRACKO = TASK_WORD_G,
    LIGHTNING_STEP_A = TASK_WORD_B, LIGHTNING_TIME_A = TASK_WORD_A,
    LIGHTNING_LAYOUT_A = TASK_WORD_C, LIGHTNING_STEP_B = TASK_WORD_H,
    LIGHTNING_TIME_B = TASK_WORD_I, LIGHTNING_LAYOUT_B = TASK_WORD_E,
    LIGHTNING_SOUND_TIME = TASK_CLONE_PARENT,

    /* Whispy Woods. */
    WHISPY_REACTION = TASK_WORD_A, WHISPY_REACTION_DELAY = TASK_WORD_C,
    WHISPY_FACE = TASK_WORD_I, WHISPY_FACE_TIME = TASK_WORD_D, WHISPY_NEXT_STEP = TASK_WORD_H,
    WHISPY_VANISHES = TASK_WORD_B,

    /* The Gordos. */
    GORDO_FRAMES_LEFT = TASK_WORD_A, GORDO_PATH = TASK_WORD_A, GORDO_STEP = TASK_WORD_H,
    GORDO_DIRECTION = TASK_WORD_D, GORDO_SHADOW = TASK_WORD_I,

    /* The others. */
    KIRBY_TASK = TASK_WORD_B, SPECK_POINT = TASK_WORD_B, SPECK_PATH_END = TASK_WORD_A,
    SWINGS_LEFT = TASK_WORD_B, FLAME_DELAY = TASK_WORD_B, FLAME_KIRBY = TASK_WORD_H,
    FLAME_ON_BALL = TASK_WORD_I, FLAME_PLAYER = TASK_WORD_D,

    /* Values. */
    TASK_SPARK_BIT = 0x27, TASK_PUFF_BURST = 0x3b, TASK_CUP_RIM = 0x4a, TASK_CUP_PART = 0x4b,
    TASK_CUP_MAKER = 0x4e, TASK_CUP_COVER = 0x4f, TASK_SPARK_UP = 0x55, TASK_SPARK_UP_LEFT = 0x56,
    TASK_SPARK_UP_RIGHT = 0x57, TASK_SPARK_LEFT = 0x58, TASK_SPARK_RIGHT = 0x59,
    TASK_SPARK_DOWN_LEFT = 0x5a, TASK_SPARK_DOWN_RIGHT = 0x5b, TASK_LAST_FOE_FALLS = 0x5c,
    TASK_ENEMY_PUFF = 0x5f, TASK_CUP_GLOW = 0x6e, TASK_INTRO_LIGHTNING = 0xcc,
    TASK_INTRO_GORDO = 0xd0, TASK_INTRO_SPECK = 0xd3, SLEEP_LONG = 0x7fff, BULB_COLOR = 0xb2,
    AIMING_COLORS = 0xd3d6,
    PARASOL_TILES_AGAIN = 0x8410,           /* upload list: the same as PARASOL_OPEN_TILES */
    LAYOUTS_DEDEDE_BANK = 0x89,
    LAYOUTS_BULB = 0x8d19,                  /* 0 the speck, 1 the bulb */
    LAYOUT_GAME_LOGO = 0x90ba, LAYOUTS_PARASOL_GONE = 0x9381, LAYOUTS_FLAME = 0x93e9,
    LAYOUTS_DIZZY = 0x9445, LAYOUTS_LANDING_DUST = 0x9475, LAYOUT_PARASOL_OPEN = 0xa144,
    LAYOUTS_DEDEDE = 0xb34b, LAYOUT_TOP_BLOCK = 0xc3fb, LAYOUTS_FOES = 0xc833,
    LAYOUTS_WHISPY_BURST = 0xcc27, LAYOUTS_GORDO_LEFT = 0xcca7, LAYOUTS_GORDO_RIGHT = 0xccab,
    LAYOUTS_GORDO_SHADOW = 0xccb7, LAYOUTS_KRACKO = 0xccd3,
};

static RecompReturn IntroCupFoeDrop(CpuState *cpu);
static RecompReturn IntroGordoShadowDraw(CpuState *cpu);
static RecompReturn IntroSpeckNextPoint(CpuState *cpu);
static RecompReturn IntroDededeLayerDraw(CpuState *cpu);

/* $86:8046: Task type $C3, made by IntroFoesBuild: a foe of the scene. TASK_DRIFT_X = its
 * picture, TASK_DRIFT_Y = its variant, TASK_SPEED = height, FOE_TIME_LEFT = frames it
 * acts. Kirby hits it by setting FOE_WAS_HIT, and it turns into the cup. If its time runs out
 * first it is knocked away. */
static RecompReturn IntroFoeTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Place the foe: its height moves it up on the screen. */
    SetAbsY(cpu, 0x8046, TASK_LAYOUTS, LAYOUTS_FOES);
    SetAbsY(cpu, 0x804c, TASK_SPRITE_BUCKET, 4);
    LdaAbsY(cpu, 0x8052, TASK_SCREEN_Y);
    StaAbsY(cpu, 0x8055, TASK_VELOCITY_Y_FRACTION);
    StaAbsY(cpu, 0x8058, TASK_ACCELERATION);
    LdaAbsY(cpu, 0x805b, TASK_SPEED);
    OraImm(cpu, 0x805e, 0x1000);
    StaLong(cpu, 0x8061, WRMPYA);
    LdaAbsY(cpu, 0x8065, TASK_SCREEN_Y);
    SubLong(cpu, 0x8068, RDMPYL);
    StaAbsY(cpu, 0x806d, TASK_SCREEN_Y);
    /* A correction for its variant. */
    LdaAbsY(cpu, 0x8070, TASK_DRIFT_Y);
    AslA(cpu, 0x8073);
    Tax(cpu, 0x8074);
    LdaAbsY(cpu, 0x8075, TASK_SCREEN_Y);
    AddLongX(cpu, 0x8078, FOE_SHAPE_OFFSETS);
    StaAbsY(cpu, 0x807d, TASK_SCREEN_Y);
    /* Its first picture; wait until its pictures are loaded. */
    LdaAbsY(cpu, 0x8080, TASK_DRIFT_X);
    Tax(cpu, 0x8083);
    LdaLongX(cpu, 0x8084, FOE_FIRST_LAYOUTS);
    AndImm(cpu, 0x8088, 0xff);
    StaAbsY(cpu, 0x808b, TASK_ANIMATION);
    LdaAbsX(cpu, 0x808e, FOE_ART_NUMBER);
    AndImm(cpu, 0x8091, 0xff);
    JSL_AWAY(0x8094, AT(TaskSleep));
    /* Clear its state and start its movement script. */
    SetAbsY(cpu, 0x8098, FOE_WAS_HIT, 0);
    StaAbsY(cpu, 0x809e, FOE_STEP);
    StaAbsY(cpu, 0x80a1, FOE_LAYOUT);
    IncA(cpu, 0x80a4);
    StaAbsY(cpu, 0x80a5, FOE_STEP_TIME);
    LdaAbsY(cpu, 0x80a8, TASK_DRIFT_X);
    LdaWordTable(cpu, 0x80ab, FOE_UPDATES);
    StaAbsY(cpu, 0x80b1, TASK_CALLBACK_PC);
    SetAbsY(cpu, 0x80b4, TASK_CALLBACK_BANK, 0x85);
    do {
        /* Act until Kirby hits it or its time is over. */
        SLEEP(0x80ba, 0);
        Tyx(cpu, 0x80c1);
        LdaAbsY(cpu, 0x80c2, FOE_WAS_HIT);
        if (Bne(cpu, 0x80c5)) goto hit;
        DecAbsX(cpu, 0x80c7, FOE_TIME_LEFT);
    } while (Bne(cpu, 0x80ca));
    JmpAbs(cpu, 0x80cc);
    goto time_over;
hit:
    /* Hit: load the cup pictures for its slope and let it fall. */
    LdaImm(cpu, 0x80cf, 0xe);
    JSL_AWAY(0x80d2, AT(GraphicsLoad));
    LdyDp(cpu, 0x80d6, DP_TASK);
    LdaAbsY(cpu, 0x80d8, TASK_DRIFT_Y);
    LdaWordTable(cpu, 0x80db, FOE_CUP_SHAPES);
    StaAbs(cpu, 0x80e1, CUP_SHAPE);
    LdaImm(cpu, 0x80e4, 0);
    JSL_AWAY(0x80e7, AT(BackdropDecodeStart));
    LdyDp(cpu, 0x80eb, DP_TASK);
    /* It stops acting; wait until it is on the ground. */
    SetAbsY(cpu, 0x80ed, TASK_CALLBACK_PC, 0);
    GUEST_CALL(JsrBody(cpu, 0x80f3, IntroCupFoeDrop));
    do {
        GUEST_CALL(JslGuest(cpu, 0x80f6, AT(KdcHleEnemyShadow)));
        LdyDp(cpu, 0x80fa, DP_TASK);
        SLEEP(0x80fc, 0);
        LdaAbs(cpu, 0x8103, CUP_SCENE_A);
    } while (Bne(cpu, 0x8106));
    /* Open the cup there. This task draws the cup from now on. */
    JSR_AWAY(0x8108, AT(IntroCupAppear));
    LdaAbs(cpu, 0x810b, CUP_SHAPE);
    LdaWordTable(cpu, 0x810e, CUP_LAYOUTS);
    StaAbsY(cpu, 0x8114, TASK_LAYOUTS);
    SetAbsY(cpu, 0x8117, TASK_SPRITE_BUCKET, 9);
    SetAbsY(cpu, 0x811d, TASK_ANIMATION, 0);
    /* The cup is open: tell the others. */
    GUEST_CALL(CreateTask(cpu, 0x8123, TASK_CUP_GLOW));
    StyAbs(cpu, 0x812a, CUP_SCENE_TASK);
    LdyDp(cpu, 0x812d, DP_TASK);
    IncAbs(cpu, 0x812f, CUP_SCENE_C);
    SetAbs(cpu, 0x8132, CUP_OPEN, 1);
    StaAbs(cpu, 0x8138, LAST_FOE_TASK);
    StzAbs(cpu, 0x813b, SCENE_HOLD_A);
    /* Rest for ever. */
    SetAbsY(cpu, 0x813e, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x8144, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x8147, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x814a, TASK_VELOCITY_Y_FRACTION);
    LdyDp(cpu, 0x814d, DP_TASK);
    SetAbsY(cpu, 0x814f, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0x8155, IntroFoeTask);
    return Rtl(cpu, 0x8161);
time_over:
    /* Time is over: a puff, and it flies off. */
    SetAbsY(cpu, 0x8162, TASK_ANIMATION, 0);
    LdaAbsY(cpu, 0x8168, TASK_SCREEN_X);
    Tax(cpu, 0x816b);
    LdaAbsY(cpu, 0x816c, TASK_SCREEN_Y);
    Tay(cpu, 0x816f);
    LdaImm(cpu, 0x8170, TASK_ENEMY_PUFF);
    GUEST_CALL(JslGuest(cpu, 0x8173, AT(KdcHleTaskCreateWorld)));
    LdyDp(cpu, 0x8177, DP_TASK);
    LdaAbsY(cpu, 0x8179, FOE_HIT_BY);
    LdaWordTable(cpu, 0x817c, FOE_STAR_LAYOUTS);
    StaAbsY(cpu, 0x8182, TASK_LAYOUTS);
    SetAbsY(cpu, 0x8185, STAR_LEVEL, 0);
    IncA(cpu, 0x818b);
    StaAbsY(cpu, 0x818c, STAR_LEVEL_TIME);
    StaAbsY(cpu, 0x818f, STAR_PICTURE_TIME);
    SetAbsY(cpu, 0x8192, STAR_SPIN, 0xffff);
    SetAbsY(cpu, 0x8198, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x819e, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x81a1, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x81a4, TASK_VELOCITY_Y_FRACTION);
    /* The knocked foe moves by itself. */
    SetTaskUpdate(cpu, 0x81a7, AT(FoeStarUpdate));
    LdyDp(cpu, 0x81b3, DP_TASK);
    SetAbsY(cpu, 0x81b5, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0x81bb, IntroFoeTask);
    return Rtl(cpu, 0x81c7);
    }
}

/* $86:81D4: Starts the fall of the hit foe that turns into the cup: a task draws it from its
 * height to the ground and CUP_SCENE_A is 1 until it lands. A foe on the ground clears
 * CUP_SCENE_A at once. */
static RecompReturn IntroCupFoeDrop(CpuState *cpu) {
    LdyAbs(cpu, 0x81d4, FOE_OBJECTS);
    LdaAbsY(cpu, 0x81d7, TASK_SPEED);
    if (!Bne(cpu, 0x81da)) {
        StzAbs(cpu, 0x81dc, CUP_SCENE_A);
        return Rts(cpu, 0x81df);
    }
    /* It falls: wait for it, and make a task that draws it. */
    LdxImm(cpu, 0x81e0, 1);
    StxAbs(cpu, 0x81e3, CUP_SCENE_A);
    LdaImm(cpu, 0x81e6, TASK_LAST_FOE_FALLS);
    GUEST_CALL(JslGuest(cpu, 0x81e9, AT(KdcHleTaskCreateWorld)));
    LdxAbs(cpu, 0x81ed, FOE_OBJECTS);
    LdaAbsX(cpu, 0x81f0, TASK_SCREEN_X);
    StaAbsY(cpu, 0x81f3, TASK_SCREEN_X);
    LdaAbsX(cpu, 0x81f6, TASK_SCREEN_Y);
    StaAbsY(cpu, 0x81f9, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0x81fc, TASK_SPEED);
    StaAbsY(cpu, 0x81ff, FLASH_HEIGHT);
    Xba(cpu, 0x8202);
    Sep(cpu, 0x8203, 0x20);
    /* Its height in pixels, 16 for each level. */
    LdaImm(cpu, 0x8205, 0x10);
    Rep(cpu, 0x8207, 0x20);
    StaLong(cpu, 0x8209, WRMPYA);
    LdaAbsX(cpu, 0x820d, TASK_SCREEN_Y);
    AddLong(cpu, 0x8210, RDMPYL);
    StaAbsY(cpu, 0x8215, FLASH_END_Y);
    LdaAbsY(cpu, 0x8218, FLASH_HEIGHT);
    Tax(cpu, 0x821b);
    LdaLongX(cpu, 0x821c, CUP_FLASH_FRAMES);
    AndImm(cpu, 0x8220, 0xff);
    StaAbsY(cpu, 0x8223, FLASH_STEPS_LEFT);
    /* Hide the foe itself. */
    SetAbsY(cpu, 0x8226, FLASH_PICTURE_TIME, 0);
    LdxAbs(cpu, 0x822c, FOE_OBJECTS);
    SetAbsX(cpu, 0x822f, TASK_ANIMATION, 0xffff);
    LdxAbs(cpu, 0x8235, FOE_OBJECTS);
    LdaAbsX(cpu, 0x8238, TASK_SPRITE_BUCKET);
    StaAbsY(cpu, 0x823b, TASK_SPRITE_BUCKET);
    LdaAbsY(cpu, 0x823e, TASK_SCREEN_Y);
    SubImm(cpu, 0x8241, 4);
    StaAbsY(cpu, 0x8245, TASK_SCREEN_Y);
    LdyDp(cpu, 0x8248, DP_TASK);
    return Rts(cpu, 0x824a);
}

/* $86:824B: Y = foe. Puts it on the ground and starts the four tasks that open the cup
 * there. */
static RecompReturn IntroCupAppear(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0x824b, TASK_VELOCITY_Y_FRACTION);
    StaAbsY(cpu, 0x824e, TASK_SCREEN_Y);
    /* Hold the scene and clear the cup's progress. */
    IncAbs(cpu, 0x8251, SCENE_HOLD_A);
    for (unsigned i = 0; i < 4; ++i)
        StzAbs(cpu, (uint16_t)(0x8254 + 3 * i), (uint16_t)(CUP_SCENE_A + 2 * i));
    /* Pictures of the cup, then the four tasks that open it. */
    LdaImm(cpu, 0x8260, 0xd);
    JSL_AWAY(0x8263, AT(GraphicsLoad));
    LdaImm(cpu, 0x8267, TASK_CUP_RIM);
    GUEST_CALL(JslGuest(cpu, 0x826a, AT(KdcHleTaskCreateWorld)));
    LdxAbs(cpu, 0x826e, FOE_OBJECTS);
    LdaAbsX(cpu, 0x8271, TASK_SCREEN_X);
    StaAbsY(cpu, 0x8274, TASK_SCREEN_X);
    LdaAbsX(cpu, 0x8277, TASK_SCREEN_Y);
    StaAbsY(cpu, 0x827a, TASK_SCREEN_Y);
    LdxAbs(cpu, 0x827d, FOE_OBJECTS);
    LdyAbsX(cpu, 0x8280, TASK_SCREEN_Y);
    Phy(cpu, 0x8283);
    LdaAbsX(cpu, 0x8284, TASK_SCREEN_X);
    Pha(cpu, 0x8287);
    Tax(cpu, 0x8288);
    LdaImm(cpu, 0x8289, TASK_CUP_MAKER);
    GUEST_CALL(JslGuest(cpu, 0x828c, AT(KdcHleTaskCreateWorld)));
    Plx(cpu, 0x8290);
    Ply(cpu, 0x8291);
    LdaImm(cpu, 0x8292, TASK_CUP_COVER);
    GUEST_CALL(JslGuest(cpu, 0x8295, AT(KdcHleTaskCreateWorld)));
    LdaImm(cpu, 0x8299, TASK_CUP_PART);
    GUEST_CALL(JslGuest(cpu, 0x829c, AT(KdcHleTaskCreateWorld)));
    LdxAbs(cpu, 0x82a0, FOE_OBJECTS);
    LdaAbsX(cpu, 0x82a3, TASK_SCREEN_X);
    StaAbsY(cpu, 0x82a6, TASK_SCREEN_X);
    LdaAbsX(cpu, 0x82a9, TASK_SCREEN_Y);
    StaAbsY(cpu, 0x82ac, TASK_SCREEN_Y);
    LdyDp(cpu, 0x82af, DP_TASK);
    return Rts(cpu, 0x82b1);
    }
}

/* $86:82B2: Task type $CA. Scrolls the screen by SCROLL_X and SCROLL_Y pixels per frame,
 * each with a fraction. The task in SCROLL_OWNER controls it with its SCREEN_MOTION: 0 ends
 * it, 1 pauses it, 2 scrolls. */
static RecompReturn IntroScrollerTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x82b2, LEFT_FRACTION, 0);
    StaAbsY(cpu, 0x82b8, TOP_FRACTION);
    for (;;) {
        /* What does the owner want? */
        LdxAbsY(cpu, 0x82bb, SCROLL_OWNER);
        LdaAbsX(cpu, 0x82be, SCREEN_MOTION);
        if (Beq(cpu, 0x82c1)) break;
        CmpImm(cpu, 0x82c3, 1);
        if (!Beq(cpu, 0x82c6)) {
            /* Move both layers of the screen. */
            LdaAbsY(cpu, 0x82c8, LEFT_FRACTION);
            SubAbsY(cpu, 0x82cb, SCROLL_X_FRACTION);
            StaAbsY(cpu, 0x82cf, LEFT_FRACTION);
            LdaAbs(cpu, 0x82d2, SCREEN_LEFT);
            SbcAbsY(cpu, 0x82d5, SCROLL_X);
            StaAbs(cpu, 0x82d8, SCREEN_LEFT);
            LdaAbsY(cpu, 0x82db, TOP_FRACTION);
            SubAbsY(cpu, 0x82de, SCROLL_Y_FRACTION);
            StaAbsY(cpu, 0x82e2, TOP_FRACTION);
            LdaAbs(cpu, 0x82e5, SCREEN_TOP);
            SbcAbsY(cpu, 0x82e8, SCROLL_Y);
            StaAbs(cpu, 0x82eb, SCREEN_TOP);
        }
        SLEEP(0x82ee, 0);
        Bra(cpu, 0x82f5);
    }
    LdyDp(cpu, 0x82f7, DP_TASK);
    return JmlBody(cpu, 0x82f9, KdcHleTaskFree);
    }
}

/* $86:82FD: Task type $C4. Draws the logo of the game, "Kirby's Dream Course", at the lower
 * right of the screen for the whole scene. */
static RecompReturn IntroPictureTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        SetDp(cpu, 0x82fd, DP_LAYOUT, LAYOUT_GAME_LOGO);
        LdaImm(cpu, 0x8302, 0);
        LdxImm(cpu, 0x8305, 0xd8);
        LdyImm(cpu, 0x8308, 0xc2);
        GUEST_CALL(JslGuest(cpu, 0x830b, AT(KdcHleSpriteSubmitScreen)));
        LdyDp(cpu, 0x830f, DP_TASK);
        SLEEP(0x8311, 0);
        Bra(cpu, 0x8318);
    }
    }
}

/* $86:831A: Task type $C9. Every eight frames four small sparks at random places around the
 * ball of the player. Ends with the ability. */
static RecompReturn IntroSparksTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskUpdate(cpu, 0x831a, AT(SparkScatterUpdate));
    for (;;) {
        SetAbsY(cpu, 0x8326, TASK_LOOPS, 4);
        for (;;) {
            GUEST_CALL(JslGuest(cpu, 0x832c, AT(KdcHleRandom)));
            /* One of 16 places around the ball. */
            AndImm(cpu, 0x8330, 0xf);
            LdaWordTable(cpu, 0x8333, SPARK_SCATTER_Y);
            StaDp(cpu, 0x8339, SPARK_OFFSET_Y);
            LdaLongX(cpu, 0x833b, SPARK_SCATTER_X);
            StaDp(cpu, 0x833f, SPARK_OFFSET_X);
            LdxAbs(cpu, 0x8341, TURN_PLAYER);
            LdaAbsX(cpu, 0x8344, BALL_SPRITE_Y);
            SubImm(cpu, 0x8347, 6);
            AddDp(cpu, 0x834b, SPARK_OFFSET_Y);
            Tay(cpu, 0x834e);
            LdaAbsX(cpu, 0x834f, BALL_SPRITE_X);
            AddDp(cpu, 0x8352, SPARK_OFFSET_X);
            Tax(cpu, 0x8355);
            LdaImm(cpu, 0x8356, TASK_SPARK_BIT);
            GUEST_CALL(JslGuest(cpu, 0x8359, AT(KdcHleTaskCreateScreen)));
            LdyDp(cpu, 0x835d, DP_TASK);
            DecTask(cpu, 0x835f, TASK_LOOPS);
            if (Beq(cpu, 0x8363)) break;
            JmpAbs(cpu, 0x8365);
        }
        /* Four more after eight frames. */
        SLEEP(0x8368, 7);
        Bra(cpu, 0x836f);
    }
    }
}

/* $86:8371: Task type $D1. The parasol above Kirby bursts into stars in four pictures, after
 * he has landed. */
static RecompReturn IntroParasolClosesTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8371, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x8377, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x837a, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x837d, TASK_VELOCITY_Y_FRACTION);
    /* The parasol is above and a little left of Kirby. */
    LdaAbsY(cpu, 0x8380, TASK_SCREEN_X);
    AddImm(cpu, 0x8383, 0xffff);
    StaAbsY(cpu, 0x8387, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x838a, TASK_SCREEN_Y);
    AddImm(cpu, 0x838d, 0xffec);
    StaAbsY(cpu, 0x8391, TASK_SCREEN_Y);
    GUEST_CALL(QueueUpload(cpu, 0x8394, PARASOL_TILES_AGAIN));
    LdyDp(cpu, 0x839b, DP_TASK);
    /* For the first picture the parasol is still drawn. */
    SetTaskUpdate(cpu, 0x839d, AT(KdcHleSpriteDrawScreen));
    SetTaskDraw(cpu, 0x83a9, AT(IntroParasolDraw));
    SetAbsY(cpu, 0x83b5, TASK_LAYOUTS, LAYOUTS_PARASOL_GONE);
    SetAbsY(cpu, 0x83bb, TASK_ANIMATION, 0);
    SLEEP(0x83c1, 3);
    /* Now only the stars. */
    SetAbsY(cpu, 0x83c8, TASK_DRAW_PC, 0);
    SetAbs(cpu, 0x83ce, PLAYER_POSE, 0);
    IncTask(cpu, 0x83d4, TASK_ANIMATION);
    SLEEP(0x83d8, 1);
    IncTask(cpu, 0x83df, TASK_ANIMATION);
    SLEEP(0x83e3, 1);
    IncTask(cpu, 0x83ea, TASK_ANIMATION);
    SLEEP(0x83ee, 1);
    LdyDp(cpu, 0x83f5, DP_TASK);
    return JmlBody(cpu, 0x83f7, KdcHleTaskFree);
    }
}

/* $86:83FB: Y = task, a draw routine. Draws the open parasol at the place of the task. */
static RecompReturn IntroParasolDraw(CpuState *cpu) {
    SetDp(cpu, 0x83fb, DP_LAYOUT, LAYOUT_PARASOL_OPEN);
    LdaAbsY(cpu, 0x8400, TASK_SPRITE_BUCKET);
    Pha(cpu, 0x8403);
    LdxAbsY(cpu, 0x8404, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x8407, TASK_SCREEN_Y);
    Tay(cpu, 0x840a);
    Pla(cpu, 0x840b);
    return JmlBody(cpu, 0x840c, KdcHleSpriteSubmitScreen);
}

/* $86:8421: Y = task. Sets the pictures of Kracko and clears the state of his script. */
static RecompReturn IntroKrackoInit(CpuState *cpu) {
    SetTaskDraw(cpu, 0x8421, AT(KrackoDraw));
    SetAbsY(cpu, 0x842d, TASK_LAYOUTS, LAYOUTS_KRACKO);
    SetAbsY(cpu, 0x8433, KRACKO_SHADOW_SHOWN, 1);
    SetAbsY(cpu, 0x8439, KRACKO_STATE, 0);
    StaAbsY(cpu, 0x843f, KRACKO_SPARES_PLAYER_1);
    StaAbsY(cpu, 0x8442, KRACKO_SPARES_PLAYER_2);
    StaAbsY(cpu, 0x8445, TASK_ANIMATION);
    StaAbsY(cpu, 0x8448, KRACKO_DESTROYED);
    return Rts(cpu, 0x844b);
}

/* $86:844C: Y = task. Draw callback: the picture TASK_ANIMATION of the list in TASK_LAYOUTS,
 * and a second fixed layout under it if KRACKO_SHADOW_SHOWN is not zero. Nothing is known to call
 * it. */
static RecompReturn IntroDrawWithShade(CpuState *cpu) {
    LdaAbsY(cpu, 0x844c, TASK_ANIMATION);
    AslA(cpu, 0x844f);
    AddAbsY(cpu, 0x8450, TASK_LAYOUTS);
    StaDp(cpu, 0x8454, LAYOUT_ENTRY);
    LdaAbs(cpu, 0x8456, LAYOUT_BANK);
    StaDp(cpu, 0x8459, LAYOUT_ENTRY_BANK);
    LdaDpLong(cpu, 0x845b, LAYOUT_ENTRY);
    StaDp(cpu, 0x845d, DP_LAYOUT);
    LdxAbsY(cpu, 0x845f, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x8462, TASK_SCREEN_Y);
    Tay(cpu, 0x8465);
    LdaImm(cpu, 0x8466, 4);
    GUEST_CALL(JslGuest(cpu, 0x8469, AT(KdcHleSpriteSubmitWorld)));
    LdyDp(cpu, 0x846d, DP_TASK);
    LdaAbsY(cpu, 0x846f, KRACKO_SHADOW_SHOWN);
    if (!Bne(cpu, 0x8472)) return Rtl(cpu, 0x8474);
    LdaLong(cpu, 0x8475, KRACKO_SHADOW_LAYOUT);
    StaDp(cpu, 0x8479, DP_LAYOUT);
    LdxAbsY(cpu, 0x847b, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x847e, TASK_SCREEN_Y);
    Tay(cpu, 0x8481);
    LdaImm(cpu, 0x8482, 8);
    return JmlBody(cpu, 0x8485, KdcHleSpriteSubmitWorld);
}

/* $86:8489: Task type $CB: Kracko. He moves his eye until the task in KRACKO_OWNER sets its
 * KRACKO_SIGNAL; then he throws lightning and clears that word again. */
static RecompReturn IntroKrackoTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JsrBody(cpu, 0x8489, IntroKrackoInit));
    for (;;) {
        /* Look around; check twice for the signal to strike. */
        SetAbsY(cpu, 0x848c, TASK_ANIMATION, 0);
        SLEEP(0x8492, 5);
        SetAbsY(cpu, 0x8499, TASK_ANIMATION, 1);
        SLEEP(0x849f, 5);
        LdxAbsY(cpu, 0x84a6, KRACKO_OWNER);
        LdaAbsX(cpu, 0x84a9, KRACKO_SIGNAL);
        if (!Beq(cpu, 0x84ac)) {
            JmpAbs(cpu, 0x84ae);
        } else {
            SetAbsY(cpu, 0x84b1, TASK_ANIMATION, 2);
            SLEEP(0x84b7, 5);
            SetAbsY(cpu, 0x84be, TASK_ANIMATION, 1);
            SLEEP(0x84c4, 5);
            LdxAbsY(cpu, 0x84cb, KRACKO_OWNER);
            LdaAbsX(cpu, 0x84ce, KRACKO_SIGNAL);
            if (!Bne(cpu, 0x84d1)) {
                JmpAbs(cpu, 0x84d3);
                continue;
            }
        }
        /* The strike is called like a subroutine. */
        SetTaskReturnBehindJump(cpu, 0x84d6, IntroKrackoTask);
        JmpLong(cpu, 0x84e2, BANK_OF(IntroKrackoTask));
        break;
    case 0x84e6:
        JmpAbs(cpu, 0x84e6);
    }
    /* Get ready, then make the lightning. */
    SetAbsY(cpu, 0x84e9, TASK_ANIMATION, 2);
    SLEEP(0x84ef, 39);
    SetAbsY(cpu, 0x84f6, TASK_ANIMATION, 3);
    SLEEP(0x84fc, 1);
    LdxAbsY(cpu, 0x8503, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x8506, TASK_SCREEN_Y);
    Tay(cpu, 0x8509);
    GUEST_CALL(CreateTask(cpu, 0x850a, TASK_INTRO_LIGHTNING));
    LdxDp(cpu, 0x8511, DP_TASK);
    LdaAbsX(cpu, 0x8513, TASK_SCREEN_X);
    StaAbsY(cpu, 0x8516, TASK_SCREEN_X);
    LdaAbsX(cpu, 0x8519, TASK_SCREEN_Y);
    StaAbsY(cpu, 0x851c, TASK_SCREEN_Y);
    Txa(cpu, 0x851f);
    StaAbsY(cpu, 0x8520, ITS_KRACKO);
    Txy(cpu, 0x8523);
    SetAbsY(cpu, 0x8524, TASK_LOOPS, 0xc);
    for (;;) {
        /* Thirteen flashes between two pictures. */
        SetAbsY(cpu, 0x852a, KRACKO_SHADOW_SHOWN, 1);
        SetAbsY(cpu, 0x8530, TASK_ANIMATION, 0);
        SLEEP(0x8536, 0);
        SetAbsY(cpu, 0x853d, KRACKO_SHADOW_SHOWN, 0);
        SetAbsY(cpu, 0x8543, TASK_ANIMATION, 0);
        SLEEP(0x8549, 0);
        SetAbsY(cpu, 0x8550, TASK_ANIMATION, 3);
        SLEEP(0x8556, 1);
        SetAbsY(cpu, 0x855d, KRACKO_SHADOW_SHOWN, 1);
        SetAbsY(cpu, 0x8563, TASK_ANIMATION, 2);
        SLEEP(0x8569, 0);
        SetAbsY(cpu, 0x8570, KRACKO_SHADOW_SHOWN, 0);
        SetAbsY(cpu, 0x8576, TASK_ANIMATION, 2);
        SLEEP(0x857c, 0);
        SetAbsY(cpu, 0x8583, TASK_ANIMATION, 3);
        SLEEP(0x8589, 1);
        DecTask(cpu, 0x8590, TASK_LOOPS);
        if (Beq(cpu, 0x8594)) break;
        JmpAbs(cpu, 0x8596);
    }
    /* Done: tell the owner and go back to looking around. */
    SetAbsY(cpu, 0x8599, KRACKO_SHADOW_SHOWN, 1);
    LdxAbsY(cpu, 0x859f, KRACKO_OWNER);
    SetAbsX(cpu, 0x85a2, KRACKO_SIGNAL, 0);
    LdaAbsY(cpu, 0x85a8, TASK_RETURN_PC);
    StaDp(cpu, 0x85ab, DP_TASK_ENTRY);
    LdaAbsY(cpu, 0x85ad, TASK_RETURN_BANK);
    StaDp(cpu, 0x85b0, DP_TASK_ENTRY_BANK);
    return JmlAway(cpu, 0x85b2, TASK_ENTRY);
    }
}

/* $86:85B5: Task type $CC, made by Kracko. Makes the seven sparks around him and draws the
 * flashes for 96 frames. */
static RecompReturn IntroLightningTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Both lists start at their first step. */
    SetTaskDraw(cpu, 0x85b5, AT(IntroLightningDraw));
    SetAbsX(cpu, 0x85c1, LIGHTNING_STEP_A, 0xffff);
    StaAbsX(cpu, 0x85c7, LIGHTNING_STEP_B);
    SetAbsX(cpu, 0x85ca, LIGHTNING_TIME_A, 1);
    StaAbsX(cpu, 0x85d0, LIGHTNING_TIME_B);
    StaAbsX(cpu, 0x85d3, LIGHTNING_SOUND_TIME);
    StzAbsX(cpu, 0x85d6, LIGHTNING_LAYOUT_A);
    StzAbsX(cpu, 0x85d9, LIGHTNING_LAYOUT_B);
    LdyDp(cpu, 0x85dc, DP_TASK);
    /* The seven sparks, all at the same place and with the same owner. */
    LdxAbsY(cpu, 0x85de, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x85e1, TASK_SCREEN_Y);
    Tay(cpu, 0x85e4);
    LdaImm(cpu, 0x85e5, TASK_SPARK_UP);
    GUEST_CALL(JslGuest(cpu, 0x85e8, AT(KdcHleTaskCreateWorld)));
    LdxDp(cpu, 0x85ec, DP_TASK);
    LdaAbsX(cpu, 0x85ee, ITS_KRACKO);
    StaAbsY(cpu, 0x85f1, ITS_KRACKO);
    LdyDp(cpu, 0x85f4, DP_TASK);
    LdxAbsY(cpu, 0x85f6, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x85f9, TASK_SCREEN_Y);
    Tay(cpu, 0x85fc);
    LdaImm(cpu, 0x85fd, TASK_SPARK_UP_LEFT);
    GUEST_CALL(JslGuest(cpu, 0x8600, AT(KdcHleTaskCreateWorld)));
    LdxDp(cpu, 0x8604, DP_TASK);
    LdaAbsX(cpu, 0x8606, ITS_KRACKO);
    StaAbsY(cpu, 0x8609, ITS_KRACKO);
    LdyDp(cpu, 0x860c, DP_TASK);
    LdxAbsY(cpu, 0x860e, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x8611, TASK_SCREEN_Y);
    Tay(cpu, 0x8614);
    LdaImm(cpu, 0x8615, TASK_SPARK_UP_RIGHT);
    GUEST_CALL(JslGuest(cpu, 0x8618, AT(KdcHleTaskCreateWorld)));
    LdxDp(cpu, 0x861c, DP_TASK);
    LdaAbsX(cpu, 0x861e, ITS_KRACKO);
    StaAbsY(cpu, 0x8621, ITS_KRACKO);
    LdyDp(cpu, 0x8624, DP_TASK);
    LdxAbsY(cpu, 0x8626, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x8629, TASK_SCREEN_Y);
    Tay(cpu, 0x862c);
    LdaImm(cpu, 0x862d, TASK_SPARK_LEFT);
    GUEST_CALL(JslGuest(cpu, 0x8630, AT(KdcHleTaskCreateWorld)));
    LdxDp(cpu, 0x8634, DP_TASK);
    LdaAbsX(cpu, 0x8636, ITS_KRACKO);
    StaAbsY(cpu, 0x8639, ITS_KRACKO);
    LdyDp(cpu, 0x863c, DP_TASK);
    LdxAbsY(cpu, 0x863e, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x8641, TASK_SCREEN_Y);
    Tay(cpu, 0x8644);
    LdaImm(cpu, 0x8645, TASK_SPARK_RIGHT);
    GUEST_CALL(JslGuest(cpu, 0x8648, AT(KdcHleTaskCreateWorld)));
    LdxDp(cpu, 0x864c, DP_TASK);
    LdaAbsX(cpu, 0x864e, ITS_KRACKO);
    StaAbsY(cpu, 0x8651, ITS_KRACKO);
    LdyDp(cpu, 0x8654, DP_TASK);
    LdxAbsY(cpu, 0x8656, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x8659, TASK_SCREEN_Y);
    Tay(cpu, 0x865c);
    LdaImm(cpu, 0x865d, TASK_SPARK_DOWN_LEFT);
    GUEST_CALL(JslGuest(cpu, 0x8660, AT(KdcHleTaskCreateWorld)));
    LdxDp(cpu, 0x8664, DP_TASK);
    LdaAbsX(cpu, 0x8666, ITS_KRACKO);
    StaAbsY(cpu, 0x8669, ITS_KRACKO);
    LdyDp(cpu, 0x866c, DP_TASK);
    LdxAbsY(cpu, 0x866e, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x8671, TASK_SCREEN_Y);
    Tay(cpu, 0x8674);
    LdaImm(cpu, 0x8675, TASK_SPARK_DOWN_RIGHT);
    GUEST_CALL(JslGuest(cpu, 0x8678, AT(KdcHleTaskCreateWorld)));
    LdxDp(cpu, 0x867c, DP_TASK);
    LdaAbsX(cpu, 0x867e, ITS_KRACKO);
    StaAbsY(cpu, 0x8681, ITS_KRACKO);
    /* It ends after this time. */
    SLEEP(0x8684, 95);
    LdyDp(cpu, 0x868b, DP_TASK);
    return JmlBody(cpu, 0x868d, KdcHleTaskFree);
    }
}

/* $86:8691: X = task, a draw routine. Steps two endless lists of picture and time,
 * LIGHTNING_LAYOUTS_A and LIGHTNING_LAYOUTS_B, and draws the current picture of both. */
static RecompReturn IntroLightningDraw(CpuState *cpu) {
    /* The first list: next step when its time is over. */
    DecTask(cpu, 0x8691, LIGHTNING_TIME_A);
    if (!Bne(cpu, 0x8695)) {
        IncAbsX(cpu, 0x8697, LIGHTNING_STEP_A);
        LdaAbsX(cpu, 0x869a, LIGHTNING_STEP_A);
        AslA(cpu, 0x869d);
        AslA(cpu, 0x869e);
        Tax(cpu, 0x869f);
        for (;;) {
            LdaLongX(cpu, 0x86a0, LIGHTNING_LAYOUTS_A);
            CmpImm(cpu, 0x86a4, 0xffff);
            if (Bne(cpu, 0x86a7)) break;
            SetAbsY(cpu, 0x86a9, LIGHTNING_STEP_A, 0);
            Tax(cpu, 0x86af);
            Bra(cpu, 0x86b0);
        }
        StaAbsY(cpu, 0x86b2, LIGHTNING_LAYOUT_A);
        LdaLongX(cpu, 0x86b5, LIGHTNING_TIMES_A);
        StaAbsY(cpu, 0x86b9, LIGHTNING_TIME_A);
    }
    /* The second list, the same way. */
    LdxDp(cpu, 0x86bc, DP_TASK);
    DecAbsX(cpu, 0x86be, LIGHTNING_TIME_B);
    if (!Bne(cpu, 0x86c1)) {
        IncAbsX(cpu, 0x86c3, LIGHTNING_STEP_B);
        LdaAbsX(cpu, 0x86c6, LIGHTNING_STEP_B);
        AslA(cpu, 0x86c9);
        AslA(cpu, 0x86ca);
        Tax(cpu, 0x86cb);
        for (;;) {
            LdaLongX(cpu, 0x86cc, LIGHTNING_LAYOUTS_B);
            CmpImm(cpu, 0x86d0, 0xffff);
            if (Bne(cpu, 0x86d3)) break;
            SetAbsY(cpu, 0x86d5, LIGHTNING_STEP_B, 0);
            Tax(cpu, 0x86db);
            Bra(cpu, 0x86dc);
        }
        StaAbsY(cpu, 0x86de, LIGHTNING_LAYOUT_B);
        LdaLongX(cpu, 0x86e1, LIGHTNING_TIMES_B);
        StaAbsY(cpu, 0x86e5, LIGHTNING_TIME_B);
    }
    /* Draw the first picture if there is one, then the second. */
    LdaAbsY(cpu, 0x86e8, LIGHTNING_LAYOUT_A);
    if (!Beq(cpu, 0x86eb)) {
        StaDp(cpu, 0x86ed, DP_LAYOUT);
        LdxAbsY(cpu, 0x86ef, TASK_SCREEN_X);
        LdaAbsY(cpu, 0x86f2, TASK_SCREEN_Y);
        Tay(cpu, 0x86f5);
        LdaImm(cpu, 0x86f6, 4);
        GUEST_CALL(JslGuest(cpu, 0x86f9, AT(KdcHleSpriteSubmitWorld)));
    }
    LdyDp(cpu, 0x86fd, DP_TASK);
    LdaAbsY(cpu, 0x86ff, LIGHTNING_LAYOUT_B);
    StaDp(cpu, 0x8702, DP_LAYOUT);
    LdxAbsY(cpu, 0x8704, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x8707, TASK_SCREEN_Y);
    Tay(cpu, 0x870a);
    LdaImm(cpu, 0x870b, 4);
    return JmlBody(cpu, 0x870e, KdcHleSpriteSubmitWorld);
}

/* $86:8712: Task type $CD: a Gordo that turns on the spot, by the list GORDO_BOB_STEPS.
 * GORDO_STEP = first step, TASK_LAYOUTS = side it faces, GORDO_FRAMES_LEFT = frames to live
 * or negative. Stands still while GORDOS_STOPPED is set. */
static RecompReturn IntroTurningGordoTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8712, GORDO_DIRECTION, 0);
    SetTaskDraw(cpu, 0x8718, AT(IntroTurningGordoDraw));
    do {
        /* Next step of the turn; the list ends with a negative word. */
        LdaAbsY(cpu, 0x8724, GORDO_STEP);
        IncA(cpu, 0x8727);
        for (;;) {
            StaAbsY(cpu, 0x8728, GORDO_STEP);
            AslA(cpu, 0x872b);
            LdaWordTable(cpu, 0x872c, GORDO_BOB_STEPS);
            if (Bpl(cpu, 0x8732)) break;
            LdaImm(cpu, 0x8734, 0);
            Bra(cpu, 0x8737);
        }
        AndImm(cpu, 0x8739, 0xff);
        StaAbsY(cpu, 0x873c, TASK_ANIMATION);
        /* Size of the shadow, its next height and the time. */
        LdaLongX(cpu, 0x873f, GORDO_BOB_SHADOWS);
        AndImm(cpu, 0x8743, 0xff);
        StaAbsY(cpu, 0x8746, GORDO_SHADOW);
        LdaLongX(cpu, 0x8749, GORDO_BOB_WAYS);
        AndImm(cpu, 0x874d, 0xff);
        StaAbsY(cpu, 0x8750, GORDO_DIRECTION);
        LdaLongX(cpu, 0x8753, GORDO_BOB_TIMES);
        AndImm(cpu, 0x8757, 0xff);
        JSL_AWAY(0x875a, AT(TaskSleep));
    hold_the_pose:
        /* Hold the pose while the Gordos are stopped. */
        LdaAbs(cpu, 0x875e, GORDOS_STOPPED);
    } while (Beq(cpu, 0x8761));
    SLEEP(0x8763, 1);
    Bra(cpu, 0x876a);
    goto hold_the_pose;
    }
}

/* $86:876C: Y = task, a draw routine. Counts GORDO_FRAMES_LEFT down and bursts into a puff at its
 * end. Otherwise draws the Gordo and its shadow. */
static RecompReturn IntroTurningGordoDraw(CpuState *cpu) {
    /* A negative count never ends. */
    LdaAbsY(cpu, 0x876c, GORDO_FRAMES_LEFT);
    if (!Bmi(cpu, 0x876f)) {
        DecA(cpu, 0x8771);
        if (!Bne(cpu, 0x8772)) {
            /* Time is over: burst. */
            LdxAbsY(cpu, 0x8774, TASK_SCREEN_X);
            LdaAbsY(cpu, 0x8777, TASK_SCREEN_Y);
            Tay(cpu, 0x877a);
            LdaImm(cpu, 0x877b, TASK_PUFF_BURST);
            GUEST_CALL(JslGuest(cpu, 0x877e, AT(KdcHleTaskCreateWorld)));
            LdyDp(cpu, 0x8782, DP_TASK);
            return JmlBody(cpu, 0x8784, KdcHleTaskFree);
        }
    }
    StaAbsY(cpu, 0x8788, GORDO_FRAMES_LEFT);
    /* Draw the Gordo; the shadow follows. */
    LdaAbsY(cpu, 0x878b, TASK_ANIMATION);
    AslA(cpu, 0x878e);
    AddAbsY(cpu, 0x878f, TASK_LAYOUTS);
    StaDp(cpu, 0x8793, LAYOUT_ENTRY);
    LdaAbs(cpu, 0x8795, LAYOUT_BANK);
    StaDp(cpu, 0x8798, LAYOUT_ENTRY_BANK);
    LdaDpLong(cpu, 0x879a, LAYOUT_ENTRY);
    StaDp(cpu, 0x879c, DP_LAYOUT);
    LdxAbsY(cpu, 0x879e, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x87a1, TASK_SCREEN_Y);
    Tay(cpu, 0x87a4);
    LdaImm(cpu, 0x87a5, 4);
    GUEST_CALL(JslGuest(cpu, 0x87a8, AT(KdcHleSpriteSubmitWorld)));
    LdyDp(cpu, 0x87ac, DP_TASK);
    return IntroGordoShadowDraw(cpu);
}

/* $86:87AE: Y = task, a draw routine. GORDO_SHADOW = size of the shadow. Draws the
 * shadow of a Gordo at its place. */
static RecompReturn IntroGordoShadowDraw(CpuState *cpu) {
    LdaAbsY(cpu, 0x87ae, GORDO_SHADOW);
    AslA(cpu, 0x87b1);
    AddImm(cpu, 0x87b2, LAYOUTS_GORDO_SHADOW);
    StaDp(cpu, 0x87b6, LAYOUT_ENTRY);
    LdaAbs(cpu, 0x87b8, LAYOUT_BANK);
    StaDp(cpu, 0x87bb, LAYOUT_ENTRY_BANK);
    LdaDpLong(cpu, 0x87bd, LAYOUT_ENTRY);
    StaDp(cpu, 0x87bf, DP_LAYOUT);
    LdxAbsY(cpu, 0x87c1, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x87c4, TASK_SCREEN_Y);
    Tay(cpu, 0x87c7);
    LdaImm(cpu, 0x87c8, 8);
    return JmlBody(cpu, 0x87cb, KdcHleSpriteSubmitWorld);
}

/* $86:87CF: Task type $CE: Whispy Woods, 32 pixels left of the given place.
 * WHISPY_REACTION = the step of his faces that he goes to after WHISPY_REACTION_DELAY frames;
 * negative: he then vanishes in stars. */
static RecompReturn IntroWhispyTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x87cf, TASK_SPRITE_BUCKET, 4);
    /* Show the first face from the next frame on. */
    SetAbsY(cpu, 0x87d5, WHISPY_FACE_TIME, 1);
    StaAbsY(cpu, 0x87db, WHISPY_NEXT_STEP);
    DecA(cpu, 0x87de);
    StaAbsY(cpu, 0x87df, WHISPY_VANISHES);
    LdaAbsY(cpu, 0x87e2, TASK_SCREEN_X);
    SubImm(cpu, 0x87e5, 0x20);
    StaAbsY(cpu, 0x87e9, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x87ec, TASK_SCREEN_Y);
    IncA(cpu, 0x87ef);
    StaAbsY(cpu, 0x87f0, TASK_SCREEN_Y);
    /* He plays his faces until he has to vanish. */
    SetTaskUpdate(cpu, 0x87f3, AT(IntroWhispyDraw));
    SetAbsY(cpu, 0x87ff, TASK_ANIMATION, 4);
    do {
        SLEEP(0x8805, 0);
        LdaAbsY(cpu, 0x880c, WHISPY_VANISHES);
    } while (Beq(cpu, 0x880f));
    /* Eleven pictures of flying stars, then the end. */
    SetAbsY(cpu, 0x8811, TASK_CALLBACK_PC, 0);
    SetAbsY(cpu, 0x8817, TASK_LAYOUTS, LAYOUTS_WHISPY_BURST);
    SetAbsY(cpu, 0x881d, TASK_ANIMATION, 0);
    SLEEP(0x8823, 3);
    SetAbsY(cpu, 0x882a, TASK_LOOPS, 0xa);
    for (;;) {
        IncTask(cpu, 0x8830, TASK_ANIMATION);
        SLEEP(0x8834, 3);
        DecTask(cpu, 0x883b, TASK_LOOPS);
        if (Beq(cpu, 0x883f)) break;
        JmpAbs(cpu, 0x8841);
    }
    LdyDp(cpu, 0x8844, DP_TASK);
    return JmlBody(cpu, 0x8846, KdcHleTaskFree);
    }
}

/* $86:884A: Y = task, an update routine. Plays the faces from the list WHISPY_STEPS (picture,
 * frames, next step), changes to step WHISPY_REACTION at the end of the countdown and draws.
 * Sets WHISPY_VANISHES when he has to vanish. */
static RecompReturn IntroWhispyDraw(CpuState *cpu) {
    /* The countdown to his reaction. */
    LdaAbsY(cpu, 0x884a, WHISPY_REACTION_DELAY);
    if (!Bmi(cpu, 0x884d)) {
        DecA(cpu, 0x884f);
        StaAbsY(cpu, 0x8850, WHISPY_REACTION_DELAY);
        if (Beq(cpu, 0x8853)) goto reaction;
    }
    /* Time for the next face? */
    LdaAbsY(cpu, 0x8855, WHISPY_FACE_TIME);
    DecA(cpu, 0x8858);
    StaAbsY(cpu, 0x8859, WHISPY_FACE_TIME);
    if (!Bne(cpu, 0x885c)) {
        LdaAbsY(cpu, 0x885e, WHISPY_NEXT_STEP);
        Bra(cpu, 0x8861);
        goto read_step;
    reaction:
        /* The reaction: vanish if negative, otherwise change the face. */
        LdaAbsY(cpu, 0x8863, WHISPY_REACTION);
        if (!Bpl(cpu, 0x8866)) {
            LdaAbsY(cpu, 0x8868, WHISPY_VANISHES);
            IncA(cpu, 0x886b);
            StaAbsY(cpu, 0x886c, WHISPY_VANISHES);
            Bra(cpu, 0x886f);
        } else {
        read_step:
            /* Read the step of the list: six bytes each. */
            AslA(cpu, 0x8871);
            StaDp(cpu, 0x8872, STEP_TIMES_TWO);
            AslA(cpu, 0x8874);
            AddDp(cpu, 0x8875, STEP_TIMES_TWO);
            Tax(cpu, 0x8878);
            LdaLongX(cpu, 0x8879, WHISPY_STEPS + 2);
            StaAbsY(cpu, 0x887d, WHISPY_FACE_TIME);
            LdaLongX(cpu, 0x8880, WHISPY_STEPS + 4);
            StaAbsY(cpu, 0x8884, WHISPY_NEXT_STEP);
            LdaLongX(cpu, 0x8887, WHISPY_STEPS);
            StaAbsY(cpu, 0x888b, WHISPY_FACE);
        }
    }
    /* Draw the face. */
    LdaAbsY(cpu, 0x888e, WHISPY_FACE);
    AslA(cpu, 0x8891);
    AddAbsY(cpu, 0x8892, TASK_LAYOUTS);
    StaDp(cpu, 0x8896, LAYOUT_ENTRY);
    LdaAbs(cpu, 0x8898, LAYOUT_BANK);
    StaDp(cpu, 0x889b, LAYOUT_ENTRY_BANK);
    LdaDpLong(cpu, 0x889d, LAYOUT_ENTRY);
    StaDp(cpu, 0x889f, DP_LAYOUT);
    LdxAbsY(cpu, 0x88a1, TASK_SCREEN_X);
    LdaAbsY(cpu, 0x88a4, TASK_SCREEN_Y);
    Tay(cpu, 0x88a7);
    LdaImm(cpu, 0x88a8, 4);
    GUEST_CALL(JslGuest(cpu, 0x88ab, AT(KdcHleSpriteSubmitWorld)));
    LdyDp(cpu, 0x88af, DP_TASK);
    return Rtl(cpu, 0x88b1);
}

/* $86:88D6: Task type $CF. Twelve pictures of small stars at a Kirby, repeated until the
 * task in KIRBY_TASK sets its DIZZY_STARS_END. */
static RecompReturn IntroDizzyStarsTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x88d6, TASK_SPRITE_BUCKET, 1);
    SetAbsY(cpu, 0x88dc, TASK_LAYOUTS, LAYOUTS_DIZZY);
    SetAbs(cpu, 0x88e2, PLAYER_OCCLUSION, 3);
    SetTaskUpdate(cpu, 0x88e8, AT(IntroDizzyStarsCheck));
    for (;;) {
        /* Twelve pictures, four frames each. */
        SetAbsY(cpu, 0x88f4, TASK_ANIMATION, 0);
        SLEEP(0x88fa, 3);
        IncTask(cpu, 0x8901, TASK_ANIMATION);
        SLEEP(0x8905, 3);
        IncTask(cpu, 0x890c, TASK_ANIMATION);
        SLEEP(0x8910, 3);
        IncTask(cpu, 0x8917, TASK_ANIMATION);
        SLEEP(0x891b, 3);
        IncTask(cpu, 0x8922, TASK_ANIMATION);
        SLEEP(0x8926, 3);
        IncTask(cpu, 0x892d, TASK_ANIMATION);
        SLEEP(0x8931, 3);
        IncTask(cpu, 0x8938, TASK_ANIMATION);
        SLEEP(0x893c, 3);
        IncTask(cpu, 0x8943, TASK_ANIMATION);
        SLEEP(0x8947, 3);
        IncTask(cpu, 0x894e, TASK_ANIMATION);
        SLEEP(0x8952, 3);
        IncTask(cpu, 0x8959, TASK_ANIMATION);
        SLEEP(0x895d, 3);
        IncTask(cpu, 0x8964, TASK_ANIMATION);
        SLEEP(0x8968, 3);
        IncTask(cpu, 0x896f, TASK_ANIMATION);
        SLEEP(0x8973, 3);
        JmpAbs(cpu, 0x897a);
    }
    }
}

/* $86:897D: Y = task, an update routine. Ends the stars when the DIZZY_STARS_END of their
 * Kirby is set. */
static RecompReturn IntroDizzyStarsCheck(CpuState *cpu) {
    LdxAbsY(cpu, 0x897d, KIRBY_TASK);
    LdaAbsX(cpu, 0x8980, DIZZY_STARS_END);
    if (!Bne(cpu, 0x8983)) return Rtl(cpu, 0x8985);
    LdyDp(cpu, 0x8986, DP_TASK);
    return JmlBody(cpu, 0x8988, KdcHleTaskFree);
}

/* $86:898C: Task type $D0: a Gordo that floats along a path. GORDO_PATH = 0-6. */
static RecompReturn IntroGordoTask(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0x898c, TaskMotionClear));
    SetAbsY(cpu, 0x8990, TASK_SPRITE_BUCKET, 4);
    /* It moves and draws itself; the shadow comes from the draw routine. */
    SetTaskUpdate(cpu, 0x8996, AT(TaskMotionDrawWorld));
    SetTaskDraw(cpu, 0x89a2, AT(IntroGordoShadowDraw));
    LdaImm(cpu, 0x89ae, 2);
    AndImm(cpu, 0x89b1, 0xff);
    StaAbsY(cpu, 0x89b4, GORDO_SHADOW);
    /* Seven paths. */
    LdaAbsY(cpu, 0x89b7, GORDO_PATH);
    CmpImm(cpu, 0x89ba, 7);
    while (Bcs(cpu, 0x89bd)) {}
    AslA(cpu, 0x89bf);
    Tax(cpu, 0x89c0);
    return JmpTableAway(cpu, 0x89c1, GORDO_PATHS);
}

/* $86:89D2: Path 6: up and to the right, for ever. */
static RecompReturn IntroGordoFlyAway(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x89d2, TASK_LAYOUTS, LAYOUTS_GORDO_RIGHT);
    SetAbsY(cpu, 0x89d8, TASK_ANIMATION, 0);
    TASK_MOVE(0x89de, 0x16, 0, 1, 0);
    for (;;) {
        SetAbsY(cpu, 0x89e7, TASK_ANIMATION, 0);
        SLEEP(0x89ed, 7);
        IncTask(cpu, 0x89f4, TASK_ANIMATION);
        SLEEP(0x89f8, 7);
        Bra(cpu, 0x89ff);
    }
    }
}

/* $86:8A01: Path 5: 14 flaps down and to the right, 14 back. */
static RecompReturn IntroGordoFlySlope(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8a01, TASK_LAYOUTS, LAYOUTS_GORDO_RIGHT);
    SetAbsY(cpu, 0x8a07, TASK_ANIMATION, 0);
    for (;;) {
        /* Down to the right. */
        TASK_MOVE(0x8a0d, 0xea, 0, 1, 0);
        SetAbsY(cpu, 0x8a16, TASK_LOOPS, 6);
        for (;;) {
            SetAbsY(cpu, 0x8a1c, TASK_ANIMATION, 0);
            SLEEP(0x8a22, 7);
            IncTask(cpu, 0x8a29, TASK_ANIMATION);
            SLEEP(0x8a2d, 7);
            DecTask(cpu, 0x8a34, TASK_LOOPS);
            if (Beq(cpu, 0x8a38)) break;
            JmpAbs(cpu, 0x8a3a);
        }
        /* Back up to the left. */
        TASK_MOVE(0x8a3d, 0x6a, 0, 1, 0);
        SetAbsY(cpu, 0x8a46, TASK_LOOPS, 6);
        for (;;) {
            SetAbsY(cpu, 0x8a4c, TASK_ANIMATION, 0);
            SLEEP(0x8a52, 7);
            IncTask(cpu, 0x8a59, TASK_ANIMATION);
            SLEEP(0x8a5d, 7);
            DecTask(cpu, 0x8a64, TASK_LOOPS);
            if (Beq(cpu, 0x8a68)) break;
            JmpAbs(cpu, 0x8a6a);
        }
        Bra(cpu, 0x8a6d);
    }
    }
}

/* $86:8A6F: Path 4: 32 frames up, 32 frames down, on the spot. */
static RecompReturn IntroGordoBob(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Moved by its velocity, not by the heading. */
    SetTaskUpdate(cpu, 0x8a6f, AT(KdcHleSpriteDrawWorld));
    SetAbsY(cpu, 0x8a7b, TASK_LAYOUTS, LAYOUTS_GORDO_LEFT);
    SetAbsY(cpu, 0x8a81, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0x8a87, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0x8a8a, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0x8a8d, TASK_VELOCITY_Y_FRACTION);
    for (;;) {
        /* Up. */
        SetAbsY(cpu, 0x8a90, TASK_VELOCITY_Y_FRACTION, 0);
        SetAbsY(cpu, 0x8a96, TASK_VELOCITY_Y, 0xffff);
        SetAbsY(cpu, 0x8a9c, TASK_LOOPS, 2);
        for (;;) {
            SetAbsY(cpu, 0x8aa2, TASK_ANIMATION, 0);
            SLEEP(0x8aa8, 7);
            IncTask(cpu, 0x8aaf, TASK_ANIMATION);
            SLEEP(0x8ab3, 7);
            DecTask(cpu, 0x8aba, TASK_LOOPS);
            if (Beq(cpu, 0x8abe)) break;
            JmpAbs(cpu, 0x8ac0);
        }
        /* Down. */
        SetAbsY(cpu, 0x8ac3, TASK_VELOCITY_Y_FRACTION, 0);
        SetAbsY(cpu, 0x8ac9, TASK_VELOCITY_Y, 1);
        SetAbsY(cpu, 0x8acf, TASK_LOOPS, 2);
        for (;;) {
            SetAbsY(cpu, 0x8ad5, TASK_ANIMATION, 0);
            SLEEP(0x8adb, 7);
            IncTask(cpu, 0x8ae2, TASK_ANIMATION);
            SLEEP(0x8ae6, 7);
            DecTask(cpu, 0x8aed, TASK_LOOPS);
            if (Beq(cpu, 0x8af1)) break;
            JmpAbs(cpu, 0x8af3);
        }
        Bra(cpu, 0x8af6);
    }
    }
}

/* $86:8AF8: Path 3: 160 frames to the right, then to the left. */
static RecompReturn IntroGordoFlyLevel(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        /* Facing right. */
        SetAbsY(cpu, 0x8af8, TASK_LAYOUTS, LAYOUTS_GORDO_RIGHT);
        TASK_MOVE(0x8afe, 0, 0, 1, 0);
        SetAbsY(cpu, 0x8b07, TASK_LOOPS, 0xa);
        for (;;) {
            SetAbsY(cpu, 0x8b0d, TASK_ANIMATION, 0);
            SLEEP(0x8b13, 7);
            IncTask(cpu, 0x8b1a, TASK_ANIMATION);
            SLEEP(0x8b1e, 7);
            DecTask(cpu, 0x8b25, TASK_LOOPS);
            if (Beq(cpu, 0x8b29)) break;
            JmpAbs(cpu, 0x8b2b);
        }
        /* Facing left. */
        SetAbsY(cpu, 0x8b2e, TASK_LAYOUTS, LAYOUTS_GORDO_LEFT);
        TASK_MOVE(0x8b34, 0x80, 0, 1, 0);
        SetAbsY(cpu, 0x8b3d, TASK_LOOPS, 0xa);
        for (;;) {
            SetAbsY(cpu, 0x8b43, TASK_ANIMATION, 0);
            SLEEP(0x8b49, 7);
            IncTask(cpu, 0x8b50, TASK_ANIMATION);
            SLEEP(0x8b54, 7);
            DecTask(cpu, 0x8b5b, TASK_LOOPS);
            if (Beq(cpu, 0x8b5f)) break;
            JmpAbs(cpu, 0x8b61);
        }
        Bra(cpu, 0x8b64);
    }
    }
}

/* $86:8B66: Path 0: starts at ($80,$78) and goes 48 frames up and to the right, then back. */
static RecompReturn IntroGordoFlySlant(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8b66, TASK_LAYOUTS, LAYOUTS_GORDO_RIGHT);
    SetAbsY(cpu, 0x8b6c, TASK_ANIMATION, 0);
    /* Its fixed start. */
    TASK_PLACE(0x8b72, 0x80, 0x78);
    for (;;) {
        TASK_MOVE(0x8b79, 0x16, 0, 1, 0);
        SetAbsY(cpu, 0x8b82, TASK_LOOPS, 3);
        for (;;) {
            SetAbsY(cpu, 0x8b88, TASK_ANIMATION, 0);
            SLEEP(0x8b8e, 7);
            IncTask(cpu, 0x8b95, TASK_ANIMATION);
            SLEEP(0x8b99, 7);
            DecTask(cpu, 0x8ba0, TASK_LOOPS);
            if (Beq(cpu, 0x8ba4)) break;
            JmpAbs(cpu, 0x8ba6);
        }
        /* The way back. */
        TASK_MOVE(0x8ba9, 0x96, 0, 1, 0);
        SetAbsY(cpu, 0x8bb2, TASK_LOOPS, 3);
        for (;;) {
            SetAbsY(cpu, 0x8bb8, TASK_ANIMATION, 0);
            SLEEP(0x8bbe, 7);
            IncTask(cpu, 0x8bc5, TASK_ANIMATION);
            SLEEP(0x8bc9, 7);
            DecTask(cpu, 0x8bd0, TASK_LOOPS);
            if (Beq(cpu, 0x8bd4)) break;
            JmpAbs(cpu, 0x8bd6);
        }
        Bra(cpu, 0x8bd9);
    }
    }
}

/* $86:8BDB: Path 1: 240 frames to the right, then it ends. */
static RecompReturn IntroGordoFlyOnce(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0x8bdb, TASK_LAYOUTS, LAYOUTS_GORDO_RIGHT);
    SetAbsY(cpu, 0x8be1, TASK_ANIMATION, 0);
    TASK_MOVE(0x8be7, 0, 0, 1, 0);
    SetAbsY(cpu, 0x8bf0, TASK_LOOPS, 0xf);
    for (;;) {
        /* Flap 16 times and leave. */
        SetAbsY(cpu, 0x8bf6, TASK_ANIMATION, 0);
        SLEEP(0x8bfc, 7);
        IncTask(cpu, 0x8c03, TASK_ANIMATION);
        SLEEP(0x8c07, 7);
        DecTask(cpu, 0x8c0e, TASK_LOOPS);
        if (Beq(cpu, 0x8c12)) break;
        JmpAbs(cpu, 0x8c14);
    }
    LdyDp(cpu, 0x8c17, DP_TASK);
    return JmlBody(cpu, 0x8c19, KdcHleTaskFree);
    }
}

/* $86:8C1D: Path 2: crosses the screen to the left, then nearer and lower to the right, with
 * a pause before each. */
static RecompReturn IntroGordoFlyBehind(CpuState *cpu) {
    GUEST_RESUMABLE {
    for (;;) {
        /* Hidden for a while. */
        SetAbsY(cpu, 0x8c1d, TASK_SPRITE_BUCKET, 4);
        SetAbsY(cpu, 0x8c23, TASK_ANIMATION, 0xffff);
        SLEEP(0x8c29, 55);
        /* From the right edge to the left. */
        TASK_PLACE(0x8c30, 0x100, 0x48);
        TASK_MOVE(0x8c37, 0x80, 0, 1, 0);
        SetAbsY(cpu, 0x8c40, TASK_LAYOUTS, LAYOUTS_GORDO_LEFT);
        SetAbsY(cpu, 0x8c46, TASK_LOOPS, 0x20);
        for (;;) {
            SetAbsY(cpu, 0x8c4c, TASK_ANIMATION, 0);
            SLEEP(0x8c52, 7);
            IncTask(cpu, 0x8c59, TASK_ANIMATION);
            SLEEP(0x8c5d, 7);
            DecTask(cpu, 0x8c64, TASK_LOOPS);
            if (Beq(cpu, 0x8c68)) break;
            JmpAbs(cpu, 0x8c6a);
        }
        /* Hidden again, then in front of the others. */
        SetAbsY(cpu, 0x8c6d, TASK_LAYOUTS, LAYOUTS_GORDO_RIGHT);
        SetAbsY(cpu, 0x8c73, TASK_SPRITE_BUCKET, 3);
        SetAbsY(cpu, 0x8c79, TASK_ANIMATION, 0xffff);
        SLEEP(0x8c7f, 55);
        /* From the left edge to the right. */
        TASK_PLACE(0x8c86, 0, 0x68);
        TASK_MOVE(0x8c8d, 0, 0, 1, 0);
        SetAbsY(cpu, 0x8c96, TASK_LOOPS, 0x20);
        for (;;) {
            SetAbsY(cpu, 0x8c9c, TASK_ANIMATION, 0);
            SLEEP(0x8ca2, 7);
            IncTask(cpu, 0x8ca9, TASK_ANIMATION);
            SLEEP(0x8cad, 7);
            DecTask(cpu, 0x8cb4, TASK_LOOPS);
            if (Beq(cpu, 0x8cb8)) break;
            JmpAbs(cpu, 0x8cba);
        }
        JmpAbs(cpu, 0x8cbd);
    }
    }
}

/* $86:8CC0: Task type $D2. A small bulb-shaped object that hangs at three places, lower each
 * time, with three specks around it. Kirby watches it in solo course 3. Its identity is
 * unknown. */
static RecompReturn IntroBulbTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Its colors. */
    GUEST_CALL(CopyPalette(cpu, 0x8cc0, 0x10, AIMING_COLORS, BULB_COLOR));
    LdyDp(cpu, 0x8ccd, DP_TASK);
    /* Its first place. */
    GUEST_CALL(JslBody(cpu, 0x8ccf, TaskMotionClear));
    SetTaskDraw(cpu, 0x8cd3, AT(TaskMotionDrawScreen));
    TASK_PLACE(0x8cdf, 0xa0, 0x38);
    SetAbsY(cpu, 0x8ce6, TASK_LAYOUTS, LAYOUTS_BULB);
    SetAbsY(cpu, 0x8cec, TASK_ANIMATION, 1);
    SetAbsY(cpu, 0x8cf2, TASK_SPRITE_BUCKET, 5);
    /* Three specks, a third of the path apart. */
    LdaImm(cpu, 0x8cf8, TASK_INTRO_SPECK);
    GUEST_CALL(JslGuest(cpu, 0x8cfb, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0x8cff, SPECK_POINT, 0);
    LdaImm(cpu, 0x8d05, TASK_INTRO_SPECK);
    GUEST_CALL(JslGuest(cpu, 0x8d08, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0x8d0c, SPECK_POINT, 4);
    LdaImm(cpu, 0x8d12, TASK_INTRO_SPECK);
    GUEST_CALL(JslGuest(cpu, 0x8d15, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0x8d19, SPECK_POINT, 8);
    LdyDp(cpu, 0x8d1f, DP_TASK);
    SLEEP(0x8d21, 79);
    /* It drops twice. */
    TASK_PLACE(0x8d28, 0x8a, 0x4c);
    SLEEP(0x8d2f, 63);
    TASK_PLACE(0x8d36, 0x84, 0x60);
    SLEEP(0x8d3d, 71);
    LdyDp(cpu, 0x8d44, DP_TASK);
    return JmlBody(cpu, 0x8d46, KdcHleTaskFree);
    }
}

/* $86:8D4A: Task type $D3. A small orange speck, dark below, that goes around the
 * bulb-shaped object. SPECK_POINT = 0, 4 or 8, its first point. It uses a path
 * of 12 points for each of the three places. */
static RecompReturn IntroSpeckTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0x8d4a, TaskMotionClear));
    SetTaskDraw(cpu, 0x8d4e, AT(TaskMotionDrawScreen));
    SetAbsY(cpu, 0x8d5a, TASK_LAYOUTS, LAYOUTS_BULB);
    SetAbsY(cpu, 0x8d60, TASK_ANIMATION, 0);
    SetAbsY(cpu, 0x8d66, TASK_SPRITE_BUCKET, 5);
    /* Ten steps around the first place. */
    SetAbsY(cpu, 0x8d6c, SPECK_PATH_END, 0xc);
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0x8d72, IntroSpeckNextPoint));
        SLEEP(0x8d75, 7);
        LdaAbsY(cpu, 0x8d7c, TASK_LOOPS_A);
        if (!Bne(cpu, 0x8d7f)) SetAbsY(cpu, 0x8d81, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0x8d87, TASK_LOOPS_A);
        if (Beq(cpu, 0x8d8b)) break;
        JmpAbs(cpu, 0x8d8d);
    }
    /* On to the second path: the same point, 12 further. */
    LdaAbsY(cpu, 0x8d90, SPECK_POINT);
    AddImm(cpu, 0x8d93, 0xc);
    StaAbsY(cpu, 0x8d97, SPECK_POINT);
    SetAbsY(cpu, 0x8d9a, SPECK_PATH_END, 0x18);
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0x8da0, IntroSpeckNextPoint));
        SLEEP(0x8da3, 7);
        LdaAbsY(cpu, 0x8daa, TASK_LOOPS_A);
        if (!Bne(cpu, 0x8dad)) SetAbsY(cpu, 0x8daf, TASK_LOOPS_A, 8);
        DecTask(cpu, 0x8db5, TASK_LOOPS_A);
        if (Beq(cpu, 0x8db9)) break;
        JmpAbs(cpu, 0x8dbb);
    }
    /* And to the third. */
    LdaAbsY(cpu, 0x8dbe, SPECK_POINT);
    AddImm(cpu, 0x8dc1, 0xc);
    StaAbsY(cpu, 0x8dc5, SPECK_POINT);
    SetAbsY(cpu, 0x8dc8, SPECK_PATH_END, 0x24);
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0x8dce, IntroSpeckNextPoint));
        SLEEP(0x8dd1, 7);
        LdaAbsY(cpu, 0x8dd8, TASK_LOOPS_A);
        if (!Bne(cpu, 0x8ddb)) SetAbsY(cpu, 0x8ddd, TASK_LOOPS_A, 9);
        DecTask(cpu, 0x8de3, TASK_LOOPS_A);
        if (Beq(cpu, 0x8de7)) break;
        JmpAbs(cpu, 0x8de9);
    }
    LdyDp(cpu, 0x8dec, DP_TASK);
    return JmlBody(cpu, 0x8dee, KdcHleTaskFree);
    }
}

/* $86:8DF2: Y = speck. Goes to point SPECK_POINT of SPECK_PATHS and advances it.
 * SPECK_PATH_END = end of the current path, where it goes back 12 points. */
static RecompReturn IntroSpeckNextPoint(CpuState *cpu) {
    /* At the end go back to the start of this path. */
    LdaAbsY(cpu, 0x8df2, SPECK_POINT);
    CmpAbsY(cpu, 0x8df5, SPECK_PATH_END);
    if (!Bcc(cpu, 0x8df8)) {
        SubImm(cpu, 0x8dfa, 0xc);
        StaAbsY(cpu, 0x8dfe, SPECK_POINT);
    }
    AslA(cpu, 0x8e01);
    LdaWordTable(cpu, 0x8e02, SPECK_PATHS);
    StaAbsY(cpu, 0x8e08, TASK_SCREEN_X);
    LdaLongX(cpu, 0x8e0b, SPECK_PATHS + 2);
    StaAbsY(cpu, 0x8e0f, TASK_SCREEN_Y);
    LdaAbsY(cpu, 0x8e12, SPECK_POINT);
    IncA(cpu, 0x8e15);
    StaAbsY(cpu, 0x8e16, SPECK_POINT);
    return Rts(cpu, 0x8e19);
}

/* $86:8EAA: Task type $D4: King Dedede in the scene of the eighth course. He falls onto his
 * place, repeats a quick movement three times (probably a swing of his hammer), leaps to the
 * right, walks back to the left in two parts and stops. */
static RecompReturn IntroDededeTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0x8eaa, TaskMotionClear));
    /* His own update and draw routines. */
    SetTaskUpdate(cpu, 0x8eae, AT(IntroDededeUpdate));
    SetTaskDraw(cpu, 0x8eba, AT(IntroDededeDraw));
    /* He falls in from above. */
    TASK_PLACE(0x8ec6, 0x60, 0);
    TASK_MOVE_PULLED(0x8ecd, 0, 0, 0, 0, 0xc0, 0x40);
    /* Draw order of his layers and his first picture. */
    SetAbs(cpu, 0x8ed9, BOSS_ORDER_BC, 5);
    StaAbs(cpu, 0x8edf, BOSS_ORDER_A);
    SetAbs(cpu, 0x8ee2, BOSS_PICTURE_WANTED, 0xe);
    IncA(cpu, 0x8ee8);
    StaAbs(cpu, 0x8ee9, BOSS_PICTURE_SHOWN);
    SLEEP(0x8eec, 29);
    /* He has landed. */
    TASK_HALT(0x8ef3);
    SetAbs(cpu, 0x8ef6, BOSS_PICTURE_WANTED, 0xd);
    SLEEP(0x8efc, 5);
    SetAbs(cpu, 0x8f03, BOSS_PICTURE_WANTED, 4);
    SLEEP(0x8f09, 47);
    /* Three times the same quick movement, probably a swing of his hammer. */
    SetAbsY(cpu, 0x8f10, SWINGS_LEFT, 2);
    do {
        SetAbs(cpu, 0x8f16, BOSS_PICTURE_WANTED, 5);
        SLEEP(0x8f1c, 3);
        SetAbs(cpu, 0x8f23, BOSS_PICTURE_WANTED, 6);
        SLEEP(0x8f29, 1);
        /* For these pictures his first layer is drawn in front. */
        SetAbs(cpu, 0x8f30, BOSS_ORDER_A, 1);
        SetAbs(cpu, 0x8f36, BOSS_PICTURE_WANTED, 8);
        SLEEP(0x8f3c, 1);
        SetAbs(cpu, 0x8f43, BOSS_PICTURE_WANTED, 9);
        SLEEP(0x8f49, 1);
        SetAbs(cpu, 0x8f50, BOSS_PICTURE_WANTED, 0xa);
        SLEEP(0x8f56, 1);
        SetAbs(cpu, 0x8f5d, BOSS_PICTURE_WANTED, 7);
        SLEEP(0x8f63, 1);
        SetAbs(cpu, 0x8f6a, BOSS_ORDER_A, 5);
        SetAbs(cpu, 0x8f70, BOSS_PICTURE_WANTED, 6);
        SLEEP(0x8f76, 3);
        LdaAbsY(cpu, 0x8f7d, SWINGS_LEFT);
        DecA(cpu, 0x8f80);
        StaAbsY(cpu, 0x8f81, SWINGS_LEFT);
    } while (Bpl(cpu, 0x8f84));
    /* A row of single poses. */
    SetAbs(cpu, 0x8f86, BOSS_PICTURE_WANTED, 5);
    SLEEP(0x8f8c, 15);
    SetAbs(cpu, 0x8f93, BOSS_PICTURE_WANTED, 4);
    SLEEP(0x8f99, 31);
    SetAbs(cpu, 0x8fa0, BOSS_PICTURE_WANTED, 0xb);
    SLEEP(0x8fa6, 31);
    SetAbs(cpu, 0x8fad, BOSS_PICTURE_WANTED, 0xc);
    SLEEP(0x8fb3, 7);
    SetAbs(cpu, 0x8fba, BOSS_PICTURE_WANTED, 1);
    SLEEP(0x8fc0, 5);
    SetAbs(cpu, 0x8fc7, BOSS_PICTURE_WANTED, 2);
    SLEEP(0x8fcd, 5);
    SetAbs(cpu, 0x8fd4, BOSS_PICTURE_WANTED, 1);
    SLEEP(0x8fda, 5);
    SetAbs(cpu, 0x8fe1, BOSS_PICTURE_WANTED, 0xc);
    SLEEP(0x8fe7, 47);
    /* Two pictures of getting ready. */
    SetAbs(cpu, 0x8fee, BOSS_PICTURE_WANTED, 0x110);
    SLEEP(0x8ff4, 3);
    SetAbs(cpu, 0x8ffb, BOSS_PICTURE_WANTED, 0x111);
    SLEEP(0x9001, 3);
    /* He leaps to the right. */
    TASK_MOVE_PULLED(0x9008, 0x30, 0, 4, 0, 0xc0, 0x28);
    SetAbs(cpu, 0x9014, BOSS_PICTURE_WANTED, 0x113);
    SLEEP(0x901a, 3);
    SetAbs(cpu, 0x9021, BOSS_PICTURE_WANTED, 0x112);
    SLEEP(0x9027, 35);
    SetAbs(cpu, 0x902e, BOSS_PICTURE_WANTED, 0x113);
    SLEEP(0x9034, 3);
    SetAbs(cpu, 0x903b, BOSS_PICTURE_WANTED, 0x114);
    SLEEP(0x9041, 3);
    /* He lands. */
    TASK_HALT(0x9048);
    SetAbs(cpu, 0x904b, BOSS_PICTURE_WANTED, 0x10d);
    SLEEP(0x9051, 3);
    SetAbs(cpu, 0x9058, BOSS_PICTURE_WANTED, 0x110);
    SLEEP(0x905e, 7);
    /* A Gordo flies along. */
    LdxImm(cpu, 0x9065, 8);
    LdyImm(cpu, 0x9068, 0x46);
    LdaImm(cpu, 0x906b, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0x906e, AT(KdcHleTaskCreateScreen)));
    SetAbsY(cpu, 0x9072, GORDO_PATH, 1);
    LdyDp(cpu, 0x9078, DP_TASK);
    /* After a wait he walks to the left. */
    SetAbs(cpu, 0x907a, BOSS_PICTURE_WANTED, 0x10);
    SLEEP(0x9080, 123);
    TASK_DRIFT(0x9087, -0x60, 0);
    SetAbs(cpu, 0x908e, BOSS_PICTURE_WANTED, 0x11);
    SLEEP(0x9094, 3);
    for (;;) {
        /* Four pictures, two rounds. */
        SetAbs(cpu, 0x909b, BOSS_PICTURE_WANTED, 0x12);
        SLEEP(0x90a1, 11);
        SetAbs(cpu, 0x90a8, BOSS_PICTURE_WANTED, 0x13);
        SLEEP(0x90ae, 11);
        SetAbs(cpu, 0x90b5, BOSS_PICTURE_WANTED, 0x14);
        SLEEP(0x90bb, 11);
        SetAbs(cpu, 0x90c2, BOSS_PICTURE_WANTED, 0x13);
        SLEEP(0x90c8, 11);
        LdaAbsY(cpu, 0x90cf, TASK_LOOPS_A);
        if (!Bne(cpu, 0x90d2)) SetAbsY(cpu, 0x90d4, TASK_LOOPS_A, 2);
        DecTask(cpu, 0x90da, TASK_LOOPS_A);
        if (Beq(cpu, 0x90de)) break;
        JmpAbs(cpu, 0x90e0);
    }
    TASK_DRIFT(0x90e3, 0, 0);
    SLEEP(0x90ea, 31);
    /* He walks on, to the left and a little down. */
    TASK_DRIFT(0x90f1, -0x80, 0x20);
    SetAbs(cpu, 0x90f8, BOSS_PICTURE_WANTED, 0x12);
    SLEEP(0x90fe, 5);
    SetAbs(cpu, 0x9105, BOSS_PICTURE_WANTED, 0x13);
    SLEEP(0x910b, 5);
    SetAbs(cpu, 0x9112, BOSS_PICTURE_WANTED, 0x14);
    SLEEP(0x9118, 5);
    SetAbs(cpu, 0x911f, BOSS_PICTURE_WANTED, 0x13);
    SLEEP(0x9125, 5);
    /* He stops there and stays. */
    TASK_DRIFT(0x912c, 0, 0);
    SetAbs(cpu, 0x9133, BOSS_PICTURE_WANTED, 4);
    SLEEP(0x9139, 75);
    SetAbs(cpu, 0x9140, BOSS_PICTURE_WANTED, 3);
    LdyDp(cpu, 0x9146, DP_TASK);
    SetAbsY(cpu, 0x9148, TASK_DELAY, SLEEP_LONG);
    SetTaskResumeHere(cpu, 0x914e, IntroDededeTask);
    return Rtl(cpu, 0x915a);
    }
}

/* $86:915B: Y = task, an update routine. Draws a dark block of 48 by 24 pixels at the top of
 * the screen, where he falls in, and his shadow. */
static RecompReturn IntroDededeUpdate(CpuState *cpu) {
    /* The block, always at the same place. The first store does nothing: the routine takes
     * its priority from SPRITE_PRIORITY. */
    SetDp(cpu, 0x915b, UNREAD_WORD, 0);
    LdaImm(cpu, 0x9160, LAYOUT_TOP_BLOCK);
    LdxImm(cpu, 0x9163, 0x60);
    LdyImm(cpu, 0x9166, 0xffff);
    GUEST_CALL(JslGuest(cpu, 0x9169, AT(KdcSpriteQueueEnqueueStaged)));
    LdyDp(cpu, 0x916d, DP_TASK);
    /* His shadow stays on the ground. */
    LdaImm(cpu, 0x916f, 2);
    AslA(cpu, 0x9172);
    AddImm(cpu, 0x9173, LAYOUTS_GORDO_SHADOW);
    StaDp(cpu, 0x9177, LAYOUT_ENTRY);
    LdaAbs(cpu, 0x9179, LAYOUT_BANK);
    StaDp(cpu, 0x917c, LAYOUT_ENTRY_BANK);
    LdaDpLong(cpu, 0x917e, LAYOUT_ENTRY);
    StaDp(cpu, 0x9180, DP_LAYOUT);
    LdxAbsY(cpu, 0x9182, TASK_SCREEN_X);
    LdaImm(cpu, 0x9185, 0x6d);
    Tay(cpu, 0x9188);
    LdaImm(cpu, 0x9189, 8);
    return JmlBody(cpu, 0x918c, KdcHleSpriteSubmitWorld);
}

/* $86:9190: Y = task, a draw routine. Moves him, uploads his picture if BOSS_PICTURE_WANTED
 * changed and draws its layers. */
static RecompReturn IntroDededeDraw(CpuState *cpu) {
    /* The sprite of the task itself is hidden. */
    GUEST_CALL(JslBody(cpu, 0x9190, TaskMotionStep));
    LdxDp(cpu, 0x9194, DP_TASK);
    SetAbsX(cpu, 0x9196, TASK_ANIMATION, 0xffff);
    GUEST_CALL(JslGuest(cpu, 0x919c, AT(KdcHleSpriteDrawScreen)));
    /* Upload the new picture once. */
    LdaAbs(cpu, 0x91a0, BOSS_PICTURE_WANTED);
    CmpAbs(cpu, 0x91a3, BOSS_PICTURE_SHOWN);
    if (!Beq(cpu, 0x91a6)) {
        GUEST_CALL(JslBody(cpu, 0x91a8, BattleDededePoseLoad));
        LdaAbs(cpu, 0x91ac, BOSS_PICTURE_WANTED);
        StaAbs(cpu, 0x91af, BOSS_PICTURE_SHOWN);
    }
    /* Up to three layers. */
    SetDp(cpu, 0x91b2, LAYER_TABLE, LAYOUTS_DEDEDE);
    SetDp(cpu, 0x91b7, LAYER_TABLE + 2, LAYOUTS_DEDEDE_BANK);
    LdaAbs(cpu, 0x91bc, BOSS_LAYER_A);
    LdxAbs(cpu, 0x91bf, BOSS_ORDER_A);
    GUEST_CALL(JsrBody(cpu, 0x91c2, IntroDededeLayerDraw));
    LdaAbs(cpu, 0x91c5, BOSS_LAYER_B);
    if (!Beq(cpu, 0x91c8)) {
        LdxAbs(cpu, 0x91ca, BOSS_ORDER_BC);
        GUEST_CALL(JsrBody(cpu, 0x91cd, IntroDededeLayerDraw));
    }
    LdaAbs(cpu, 0x91d0, BOSS_LAYER_C);
    if (!Beq(cpu, 0x91d3)) {
        LdxAbs(cpu, 0x91d5, BOSS_ORDER_BC);
        GUEST_CALL(JsrBody(cpu, 0x91d8, IntroDededeLayerDraw));
    }
    return Rtl(cpu, 0x91db);
}

/* $86:91DC: A = number in LAYOUTS_DEDEDE, X = draw order. Draws it at the place of
 * the current task. */
static RecompReturn IntroDededeLayerDraw(CpuState *cpu) {
    Phx(cpu, 0x91dc);
    LdxDp(cpu, 0x91dd, DP_TASK);
    AslA(cpu, 0x91df);
    Tay(cpu, 0x91e0);
    LdaDpLongY(cpu, 0x91e1, LAYER_TABLE);
    StaDp(cpu, 0x91e3, DP_LAYOUT);
    LdaAbsX(cpu, 0x91e5, TASK_SCREEN_X);
    StaDp(cpu, 0x91e8, DP_SCREEN_X);
    LdyAbsX(cpu, 0x91ea, TASK_SCREEN_Y);
    Pla(cpu, 0x91ed);
    GUEST_CALL(JslGuest(cpu, 0x91ee, AT(KdcSpriteQueueEnqueue)));
    return Rts(cpu, 0x91f2);
}

/* $86:91F3: Task type $D6: one of the flames a fireball leaves behind. FLAME_DELAY = frames
 * to wait first. With FLAME_ON_BALL 0 it follows the task in FLAME_KIRBY; otherwise the ball
 * sprite of FLAME_PLAYER. */
static RecompReturn IntroFlameTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Hidden until its turn: the flames are spaced in time. */
    SetAbsY(cpu, 0x91f3, TASK_ANIMATION, 0xffff);
    SetAbsY(cpu, 0x91f9, TASK_SPRITE_BUCKET, 3);
    LdaAbsY(cpu, 0x91ff, FLAME_DELAY);
    JSL_AWAY(0x9202, AT(TaskSleep));
    /* Which Kirby does it follow? */
    SetAbsY(cpu, 0x9206, TASK_LAYOUTS, LAYOUTS_FLAME);
    LdaAbsY(cpu, 0x920c, FLAME_ON_BALL);
    if (!Bne(cpu, 0x920f)) {
        SetTaskUpdate(cpu, 0x9211, AT(IntroFlameCheckAbility));
        for (;;) {
            /* Jump to the Kirby, then burn out there; repeat. */
            LdxAbsY(cpu, 0x921d, FLAME_KIRBY);
            LdaAbsX(cpu, 0x9220, TASK_SCREEN_X);
            StaAbsY(cpu, 0x9223, TASK_SCREEN_X);
            LdaAbsX(cpu, 0x9226, TASK_SCREEN_Y);
            StaAbsY(cpu, 0x9229, TASK_SCREEN_Y);
            SetAbsY(cpu, 0x922c, TASK_ANIMATION, 0);
            SLEEP(0x9232, 1);
            IncTask(cpu, 0x9239, TASK_ANIMATION);
            SLEEP(0x923d, 1);
            IncTask(cpu, 0x9244, TASK_ANIMATION);
            SLEEP(0x9248, 1);
            IncTask(cpu, 0x924f, TASK_ANIMATION);
            SLEEP(0x9253, 1);
            SetAbsY(cpu, 0x925a, TASK_ANIMATION, 0xffff);
            SLEEP(0x9260, 1);
            Bra(cpu, 0x9267);
        }
    }
    SetTaskUpdate(cpu, 0x9275, AT(IntroFlameCheckOwner));
    for (;;) {
        /* The same with the ball sprite of a player. */
        LdaAbsY(cpu, 0x9281, FLAME_PLAYER);
        Tax(cpu, 0x9284);
        LdaAbsX(cpu, 0x9285, BALL_SPRITE_X);
        StaAbsY(cpu, 0x9288, TASK_SCREEN_X);
        LdaAbsX(cpu, 0x928b, BALL_SPRITE_Y);
        StaAbsY(cpu, 0x928e, TASK_SCREEN_Y);
        SetAbsY(cpu, 0x9291, TASK_ANIMATION, 0);
        SLEEP(0x9297, 1);
        IncTask(cpu, 0x929e, TASK_ANIMATION);
        SLEEP(0x92a2, 1);
        IncTask(cpu, 0x92a9, TASK_ANIMATION);
        SLEEP(0x92ad, 1);
        IncTask(cpu, 0x92b4, TASK_ANIMATION);
        SLEEP(0x92b8, 1);
        SetAbsY(cpu, 0x92bf, TASK_ANIMATION, 0xffff);
        SLEEP(0x92c5, 1);
        Bra(cpu, 0x92cc);
    }
    }
}

/* $86:9269: Update routine: ends the flame when the ability of Kirby ends. */
static RecompReturn IntroFlameCheckAbility(CpuState *cpu) {
    LdaAbs(cpu, 0x9269, PLAYER_MISSES);
    if (!Beq(cpu, 0x926c)) {
        LdyDp(cpu, 0x926e, DP_TASK);
        return JmlBody(cpu, 0x9270, KdcHleTaskFree);
    }
    return Rtl(cpu, 0x9274);
}

/* $86:92CE: Y = task, an update routine. Ends the flame when its Kirby sets FLAMES_END. */
static RecompReturn IntroFlameCheckOwner(CpuState *cpu) {
    LdxAbsY(cpu, 0x92ce, FLAME_KIRBY);
    LdaAbsX(cpu, 0x92d1, FLAMES_END);
    if (!Bne(cpu, 0x92d4)) return Rtl(cpu, 0x92d6);
    LdyDp(cpu, 0x92d7, DP_TASK);
    return JmlBody(cpu, 0x92d9, KdcHleTaskFree);
}

/* $86:92DD: Task type $D8. One spark where Kirby slides as a stone, or runs after it.
 * TASK_PLAYER = twice the player whose draw order it takes. Seven pictures. */
static RecompReturn IntroStoneSparkTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Seven pictures, then the end. */
    LdxAbsY(cpu, 0x92dd, TASK_PLAYER);
    LdaAbsX(cpu, 0x92e0, BALL_BUCKET);
    StaAbsY(cpu, 0x92e3, TASK_SPRITE_BUCKET);
    SetAbsY(cpu, 0x92e6, TASK_LAYOUTS, LAYOUTS_LANDING_DUST);
    SetAbsY(cpu, 0x92ec, TASK_ANIMATION, 3);
    SLEEP(0x92f2, 3);
    SetAbsY(cpu, 0x92f9, TASK_ANIMATION, 0);
    SLEEP(0x92ff, 5);
    SetAbsY(cpu, 0x9306, TASK_ANIMATION, 5);
    SLEEP(0x930c, 5);
    SetAbsY(cpu, 0x9313, TASK_ANIMATION, 6);
    SLEEP(0x9319, 5);
    SetAbsY(cpu, 0x9320, TASK_ANIMATION, 2);
    SLEEP(0x9326, 5);
    SetAbsY(cpu, 0x932d, TASK_ANIMATION, 7);
    SLEEP(0x9333, 5);
    LdyDp(cpu, 0x933a, DP_TASK);
    return JmlBody(cpu, 0x933c, KdcHleTaskFree);
    }
}

const KdcRoutine kdc_intro_actors_routines[] = {
    { 0x868046, 3, 0, IntroFoeTask, RESUMES(0x8098, 0x80c1, 0x80d6, 0x80eb, 0x8103, 0x810b) },
    { 0x8681d4, 2, 0, IntroCupFoeDrop, NULL },
    { 0x86824b, 2, 0, IntroCupAppear, RESUMES(0x8267) },
    { 0x8682b2, 3, 0, IntroScrollerTask, RESUMES(0x82f5) },
    { 0x8682fd, 0, 0, IntroPictureTask, RESUMES(0x8318) },
    { 0x86831a, 0, 0, IntroSparksTask, RESUMES(0x836f) },
    { 0x868371, 3, 0, IntroParasolClosesTask, RESUMES(0x83c8, 0x83df, 0x83ea, 0x83f5) },
    { 0x8683fb, 3, 0, IntroParasolDraw, NULL },
    { 0x868421, 2, 0, IntroKrackoInit, NULL },
    { 0x86844c, 3, 0, IntroDrawWithShade, NULL },
    { 0x868489, 0, 0, IntroKrackoTask, RESUMES(0x8499, 0x84a6, 0x84be, 0x84cb, 0x84e6, 0x84f6,
        0x8503, 0x853d, 0x8550, 0x855d, 0x8570, 0x8583, 0x8590) },
    { 0x8685b5, 3, 0, IntroLightningTask, RESUMES(0x868b) },
    { 0x868691, 3, 0, IntroLightningDraw, NULL },
    { 0x868712, 0, 0, IntroTurningGordoTask, RESUMES(0x875e, 0x876a) },
    { 0x86876c, 3, 0, IntroTurningGordoDraw, NULL },
    { 0x8687ae, 3, 0, IntroGordoShadowDraw, NULL },
    { 0x8687cf, 3, 0, IntroWhispyTask, RESUMES(0x880c, 0x882a, 0x883b) },
    { 0x86884a, 3, 0, IntroWhispyDraw, NULL },
    { 0x8688d6, 0, 0, IntroDizzyStarsTask, RESUMES(0x8901, 0x890c, 0x8917, 0x8922, 0x892d, 0x8938,
        0x8943, 0x894e, 0x8959, 0x8964, 0x896f, 0x897a) },
    { 0x86897d, 3, 0, IntroDizzyStarsCheck, NULL },
    { 0x86898c, 0, 0, IntroGordoTask, NULL },
    { 0x8689d2, 0, 0, IntroGordoFlyAway, RESUMES(0x89f4, 0x89ff) },
    { 0x868a01, 0, 0, IntroGordoFlySlope, RESUMES(0x8a29, 0x8a34, 0x8a59, 0x8a64) },
    { 0x868a6f, 0, 0, IntroGordoBob, RESUMES(0x8aaf, 0x8aba, 0x8ae2, 0x8aed) },
    { 0x868af8, 0, 0, IntroGordoFlyLevel, RESUMES(0x8b1a, 0x8b25, 0x8b50, 0x8b5b) },
    { 0x868b66, 0, 0, IntroGordoFlySlant, RESUMES(0x8b95, 0x8ba0, 0x8bc5, 0x8bd0) },
    { 0x868bdb, 3, 0, IntroGordoFlyOnce, RESUMES(0x8c03, 0x8c0e) },
    { 0x868c1d, 0, 0, IntroGordoFlyBehind, RESUMES(0x8c30, 0x8c59, 0x8c64, 0x8c86, 0x8ca9,
        0x8cb4) },
    { 0x868cc0, 3, 0, IntroBulbTask, RESUMES(0x8d28, 0x8d36, 0x8d44) },
    { 0x868d4a, 3, 0, IntroSpeckTask, RESUMES(0x8d7c, 0x8daa, 0x8dd8) },
    { 0x868df2, 2, 0, IntroSpeckNextPoint, NULL },
    { 0x868eaa, 3, 0, IntroDededeTask, RESUMES(0x8ef3, 0x8f03, 0x8f10, 0x8f23, 0x8f30, 0x8f43,
        0x8f50, 0x8f5d, 0x8f6a, 0x8f7d, 0x8f93, 0x8fa0, 0x8fad, 0x8fba, 0x8fc7, 0x8fd4, 0x8fe1,
        0x8fee, 0x8ffb, 0x9008, 0x9021, 0x902e, 0x903b, 0x9048, 0x9058, 0x9065, 0x9087, 0x909b,
        0x90a8, 0x90b5, 0x90c2, 0x90cf, 0x90f1, 0x9105, 0x9112, 0x911f, 0x912c, 0x9140) },
    { 0x86915b, 3, 0, IntroDededeUpdate, NULL },
    { 0x869190, 3, 0, IntroDededeDraw, NULL },
    { 0x8691dc, 2, 0, IntroDededeLayerDraw, NULL },
    { 0x8691f3, 0, 0, IntroFlameTask, RESUMES(0x9206, 0x9239, 0x9244, 0x924f, 0x925a, 0x9267,
        0x929e, 0x92a9, 0x92b4, 0x92bf, 0x92cc) },
    { 0x869269, 3, 0, IntroFlameCheckAbility, NULL },
    { 0x8692ce, 3, 0, IntroFlameCheckOwner, NULL },
    { 0x8692dd, 3, 0, IntroStoneSparkTask, RESUMES(0x92f9, 0x9306, 0x9313, 0x9320, 0x932d,
        0x933a) },
};
const unsigned kdc_intro_actors_routine_count =
    sizeof(kdc_intro_actors_routines) / sizeof(kdc_intro_actors_routines[0]);

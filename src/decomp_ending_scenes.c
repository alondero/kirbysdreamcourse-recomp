/* The actors of the two ending scenes, $85:F20E-$85:F7F0.
 *
 * First scene ($87:F020), after the last battle: the loser of the battle hangs in the sky in
 * his basket; the colours fade, a light flickers and 48 stars burst from the middle of the
 * screen, and all goes dark.
 *
 * Second scene ($84:FB26), without end: a night sky. Kirby flies in on a star and hovers.
 * Then he is seen from behind and puts stars into the sky one by one; the eight pages of
 * places make eight pictures. After each page he flies off to the right, the sky scrolls to
 * the next half of the tilemap, and he comes in again from the left. Meanwhile captions come
 * and go on their own layer.
 *
 * The two tasks that share the sky talk through SKY_STATE: 1 the page is done and the flyer
 * goes (also the start), 0 he hovers and stars are being set, $FFFF he hovers while Kirby
 * climbs off or on, $FFFE the last page is done.
 *
 * docs/ending-scenes.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Direct page. */
    DP_LAYOUT = 0xc0, DP_SCREEN_X = 0xc2,

    /* Words of the first scene's tasks. */
    FADE_STEP = TASK_WORD_A,
    BURST_RUNS = TASK_WORD_B,       /* 0 when the first scene may end */
    STAR_DIRECTION = TASK_WORD_B,   /* 0-15 */

    /* Words of the second scene's colors: the twinkling stars and the drifting layer. */
    FAST_TWINKLE_FRAMES = TASK_WORD_A, FAST_TWINKLE_PHASE = TASK_WORD_B,
    SLOW_TWINKLE_FRAMES = TASK_WORD_D, SLOW_TWINKLE_PHASE = TASK_WORD_C,
    DRIFT_FRACTION = TASK_WORD_H,

    /* Memory and tables. */
    BG_SCROLL_X = 0x86, BG2_SCROLL_X = 0x8a, PALETTES_CHANGED = 0xa0,
    TWINKLE_FAST_COLORS = 0x044e, TWINKLE_SLOW_COLORS = 0x046e, STAR_UPPER_PLACE = 0x1553,
    STAR_LOWER_PLACE = 0x155b, SKY_PAGE_SOURCE = 0x1570, SKY_PAGE_PLACE = 0x1573,
    SKY_CLEAR_PLACE = 0x157b, CAPTION_SOURCE_A = 0x15a0, CAPTION_SOURCE_B = 0x15a8,
    CAPTION_SOURCE_C = 0x15b0, CAPTION_SOURCE_D = 0x15b8, SKY_PAGES = 0x84fc75,
    ENDING_FADE_TIMES = 0x85f2ee, ENDING_STAR_HEADINGS = 0x85f45b, TWINKLE_PHASES = 0x85f7e8,
    CAPTION_TIMES = 0x85f86f, CAPTION_PAUSES = 0x85f871, SKY_STAR_PLACES = 0x88eaa3,
    TWINKLE_COLORS = 0x98fd92,
    /* Priority of the sprites of many layouts, which name this word. */

    /* Lists of uploads in the work RAM. */
    SKY_STAR_UPLOADS = 0x154d, SKY_PAGE_UPLOADS = 0x156d, CAPTION_UPLOADS = 0x159d,

    /* Colors in bank $98. */
    LIGHT_COLORS_1 = 0xf962, LIGHT_COLORS_2 = 0xf97e, LIGHT_COLORS_3 = 0xf99a,
    LIGHT_COLORS_LAST = 0xf9b6, FADE_COLORS = 0xf9d2, SPRITE_COLORS_BRIGHT = 0xfdb0,
    SPRITE_COLORS_DARK = 0xfdb8,

    /* Values. */
    SKY_PAGE_DONE = 1, SKY_PAGE_COUNT = 8, SCREEN_WITHOUT_CAPTIONS = 0x13,
    SCREEN_WITH_CAPTIONS = 0x17, TASK_ENDING_STAR = 0xe4, TASK_ENDING_FLICKER = 0xe5,
    SCREEN_WITHOUT_LIGHT = 0x214, SCREEN_WITH_LIGHT = 0x215, SKY_OTHER_HALF = 0x400,
    SKY_TILEMAP = 0x2000, LAYOUTS_ENDING_STAR = 0x80c6, LAYOUT_LOSER = 0x85f5,
    LAYOUT_SETTER_A = 0x8c6d, LAYOUT_SETTER_B = 0x8c86, LAYOUT_SETTER_C = 0x8c9f,
    LAYOUT_KIRBY_ON_STAR = 0x8cb3, LAYOUT_STAR_ALONE = 0xb65c, SKY_LAST_PAGE_DONE = 0xfffe,
    SKY_BUSY = 0xffff, LIST_END = 0xffff,
};

static RecompReturn EndingFadeStep(CpuState *cpu);
static RecompReturn EndingFlickerColors(CpuState *cpu);

/* $85:F20E: Task $E2: show the loser of the last battle in his basket in the middle of the
 * screen for 181 frames. */
static RecompReturn EndingLoserTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xf20e, AT(EndingLoserDraw));
    SLEEP(0xf21a, 180);
    LdyDp(cpu, 0xf221, DP_TASK);
    return JmlBody(cpu, 0xf223, KdcHleTaskFree);
    }
}

/* $85:F227: Draw routine of that picture: layout $85F5 at (128, 112). */
static RecompReturn EndingLoserDraw(CpuState *cpu) {
    SetDp(cpu, 0xf227, DP_LAYOUT, LAYOUT_LOSER);
    LdxImm(cpu, 0xf22c, 0x80);
    LdyImm(cpu, 0xf22f, 0x70);
    LdaImm(cpu, 0xf232, 5);
    return JmlBody(cpu, 0xf235, KdcHleSpriteSubmitScreen);
}

/* $85:F239: Task $E3, the course of the first scene: after a second fade the background by
 * 25 steps, switch on the light, make the flicker and the 16 emitters of stars, switch it
 * off again after 66 frames, take the last seven steps and wait 90 frames. BURST_RUNS = 0 at the
 * end tells the scene to go on. */
static RecompReturn EndingBurstTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* One second of the picture, then 25 steps with a time each. */
    SLEEP(0xf239, 59);
    SetAbsY(cpu, 0xf240, FADE_STEP, 0);
    SetAbsY(cpu, 0xf246, TASK_LOOPS, 0x19);
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0xf24c, EndingFadeStep));
        LdxAbsY(cpu, 0xf24f, FADE_STEP);
        LdaLongX(cpu, 0xf252, ENDING_FADE_TIMES);
        AndImm(cpu, 0xf256, 0xff);
        JSL_AWAY(0xf259, AT(TaskSleep));
        IncTask(cpu, 0xf25d, FADE_STEP);
        DecTask(cpu, 0xf261, TASK_LOOPS);
        if (Beq(cpu, 0xf265)) break;
        JmpAbs(cpu, 0xf267);
    }
    /* Another layer on the main screen: the light. */
    LdaImm(cpu, 0xf26a, SCREEN_WITH_LIGHT);
    StaLong(cpu, 0xf26d, TM);
    GUEST_CALL(CreateTask(cpu, 0xf271, TASK_ENDING_FLICKER));
    /* Sixteen directions of stars. */
    LdaImm(cpu, 0xf278, 0xf);
    do {
        Pha(cpu, 0xf27b);
        GUEST_CALL(CreateTask(cpu, 0xf27c, TASK_ENDING_STAR));
        SetAbsY(cpu, 0xf283, TASK_CLONE_NUMBER, 0);
        Pla(cpu, 0xf289);
        StaAbsY(cpu, 0xf28a, STAR_DIRECTION);
        DecA(cpu, 0xf28d);
    } while (Bpl(cpu, 0xf28e));
    /* Let them fly. */
    LdyDp(cpu, 0xf290, DP_TASK);
    SLEEP(0xf292, 65);
    /* The light goes out; the last steps, one a frame. */
    LdaImm(cpu, 0xf299, SCREEN_WITHOUT_LIGHT);
    StaLong(cpu, 0xf29c, TM);
    SetAbsY(cpu, 0xf2a0, TASK_LOOPS, 7);
    for (;;) {
        GUEST_CALL(JsrBody(cpu, 0xf2a6, EndingFadeStep));
        SLEEP(0xf2a9, 0);
        IncTask(cpu, 0xf2b0, FADE_STEP);
        DecTask(cpu, 0xf2b4, TASK_LOOPS);
        if (Beq(cpu, 0xf2b8)) break;
        JmpAbs(cpu, 0xf2ba);
    }
    /* Dark for a second and a half; then the scene may end. */
    SLEEP(0xf2bd, 89);
    Tyx(cpu, 0xf2c4);
    StzAbsX(cpu, 0xf2c5, BURST_RUNS);
    LdyDp(cpu, 0xf2c8, DP_TASK);
    return JmlBody(cpu, 0xf2ca, KdcHleTaskFree);
    }
}

/* $85:F2CE: Y = task. Copy the 15 colours of FADE_STEP to palette entry $21. */
static RecompReturn EndingFadeStep(CpuState *cpu) {
    /* 30 bytes for each step. */
    LdaAbsY(cpu, 0xf2ce, FADE_STEP);
    OraImm(cpu, 0xf2d1, 0x1e00);
    StaLong(cpu, 0xf2d4, WRMPYA);
    LdaImm(cpu, 0xf2d8, FADE_COLORS);
    AddLong(cpu, 0xf2db, RDMPYL);
    Tax(cpu, 0xf2e0);
    LdyImm(cpu, 0xf2e1, 0x21);
    LdaImm(cpu, 0xf2e4, 0x1e);
    GUEST_CALL(JslGuest(cpu, 0xf2e7, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0xf2eb, DP_TASK);
    return Rts(cpu, 0xf2ed);
}

/* $85:F307: Task $E5: four times three palettes for the light, then the last one, about a
 * second in all. */
static RecompReturn EndingFlickerTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    SetAbsY(cpu, 0xf307, TASK_LOOPS, 4);
    for (;;) {
        /* Three palettes: two short, one long. */
        LdxImm(cpu, 0xf30d, LIGHT_COLORS_1);
        GUEST_CALL(JsrBody(cpu, 0xf310, EndingFlickerColors));
        SLEEP(0xf313, 3);
        LdxImm(cpu, 0xf31a, LIGHT_COLORS_2);
        GUEST_CALL(JsrBody(cpu, 0xf31d, EndingFlickerColors));
        SLEEP(0xf320, 3);
        LdxImm(cpu, 0xf327, LIGHT_COLORS_3);
        GUEST_CALL(JsrBody(cpu, 0xf32a, EndingFlickerColors));
        SLEEP(0xf32d, 7);
        DecTask(cpu, 0xf334, TASK_LOOPS);
        if (Beq(cpu, 0xf338)) break;
        JmpAbs(cpu, 0xf33a);
    }
    /* It ends with the fourth. */
    LdxImm(cpu, 0xf33d, LIGHT_COLORS_LAST);
    GUEST_CALL(JsrBody(cpu, 0xf340, EndingFlickerColors));
    LdyDp(cpu, 0xf343, DP_TASK);
    return JmlBody(cpu, 0xf345, KdcHleTaskFree);
    }
}

/* $85:F349: X = address in bank $98. Copy 14 colours to palette entry $32. */
static RecompReturn EndingFlickerColors(CpuState *cpu) {
    LdyImm(cpu, 0xf349, 0x32);
    LdaImm(cpu, 0xf34c, 0x1c);
    GUEST_CALL(JslGuest(cpu, 0xf34f, AT(KdcHlePaletteCopy)));
    LdyDp(cpu, 0xf353, DP_TASK);
    return Rts(cpu, 0xf355);
}

/* $85:F356: Task $E4. Clone 0 is an emitter: three stars 24
 * frames apart, the odd directions 16 frames later than the even ones. Clone 1 is a star
 * that flies from the middle in its direction, faster for 16 frames and then steadily, for
 * 56 frames in all. */
static RecompReturn EndingStarTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* An emitter or a star? */
    LdaAbsY(cpu, 0xf356, TASK_CLONE_NUMBER);
    if (!Bne(cpu, 0xf359)) {
        /* The odd directions begin a little later. */
        LdaAbsY(cpu, 0xf35b, STAR_DIRECTION);
        AndImm(cpu, 0xf35e, 1);
        if (!Beq(cpu, 0xf361)) {
            SLEEP(0xf363, 15);
        }
        SetAbsY(cpu, 0xf36a, TASK_LOOPS, 3);
        for (;;) {
            /* A star in the same direction. */
            LdaImm(cpu, 0xf370, TASK_ENDING_STAR);
            GUEST_CALL(JslGuest(cpu, 0xf373, AT(KdcHleTaskCreateScreen)));
            SetAbsY(cpu, 0xf377, TASK_CLONE_NUMBER, 1);
            LdxDp(cpu, 0xf37d, DP_TASK);
            LdaAbsX(cpu, 0xf37f, STAR_DIRECTION);
            StaAbsY(cpu, 0xf382, STAR_DIRECTION);
            Txy(cpu, 0xf385);
            SLEEP(0xf386, 23);
            DecTask(cpu, 0xf38d, TASK_LOOPS);
            if (Beq(cpu, 0xf391)) break;
            JmpAbs(cpu, 0xf393);
        }
        LdyDp(cpu, 0xf396, DP_TASK);
        return JmlBody(cpu, 0xf398, KdcHleTaskFree);
    }
    /* A star: from the middle of the screen. */
    GUEST_CALL(JslBody(cpu, 0xf39c, TaskMotionClear));
    SetTaskDraw(cpu, 0xf3a0, AT(TaskMotionDrawScreen));
    SetAbsY(cpu, 0xf3ac, TASK_LAYOUTS, LAYOUTS_ENDING_STAR);
    SetAbsY(cpu, 0xf3b2, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xf3b8, TASK_SCREEN_X, 0x80);
    SetAbsY(cpu, 0xf3be, TASK_SCREEN_Y, 0x70);
    /* Its heading, 16 steps of the circle, comes from a table. */
    LdxAbsY(cpu, 0xf3c4, STAR_DIRECTION);
    LdaLongX(cpu, 0xf3c7, ENDING_STAR_HEADINGS);
    AndImm(cpu, 0xf3cb, 0xff);
    Xba(cpu, 0xf3ce);
    StaAbsY(cpu, 0xf3cf, TASK_HEADING);
    SetAbsY(cpu, 0xf3d2, TASK_SPEED, 6);
    SetAbsY(cpu, 0xf3d8, TASK_TURN, 0);
    SetAbsY(cpu, 0xf3de, TASK_ACCELERATION, 0x40);
    /* Small at first, two pictures of eight frames, while it speeds up. */
    SetAbsY(cpu, 0xf3e4, TASK_ANIMATION, 0);
    SLEEP(0xf3ea, 7);
    IncTask(cpu, 0xf3f1, TASK_ANIMATION);
    SLEEP(0xf3f5, 7);
    /* Now steady and turning, four pictures of four frames. */
    Tyx(cpu, 0xf3fc);
    StzAbsX(cpu, 0xf3fd, TASK_ACCELERATION);
    SetAbsY(cpu, 0xf400, TASK_LOOPS, 1);
    for (;;) {
        SetAbsY(cpu, 0xf406, TASK_ANIMATION, 2);
        SLEEP(0xf40c, 3);
        IncTask(cpu, 0xf413, TASK_ANIMATION);
        SLEEP(0xf417, 3);
        IncTask(cpu, 0xf41e, TASK_ANIMATION);
        SLEEP(0xf422, 3);
        IncTask(cpu, 0xf429, TASK_ANIMATION);
        SLEEP(0xf42d, 3);
        DecTask(cpu, 0xf434, TASK_LOOPS);
        if (Beq(cpu, 0xf438)) break;
        JmpAbs(cpu, 0xf43a);
    }
    /* Two more pictures, by then it is off the screen. */
    SetAbsY(cpu, 0xf43d, TASK_ANIMATION, 2);
    SLEEP(0xf443, 3);
    IncTask(cpu, 0xf44a, TASK_ANIMATION);
    SLEEP(0xf44e, 3);
    LdyDp(cpu, 0xf455, DP_TASK);
    return JmlBody(cpu, 0xf457, KdcHleTaskFree);
    }
}

/* $85:F46B: Task $E7: Kirby on his star. Flies in from the left, hovers until the page of
 * stars is done, flies off to the right and scrolls the sky by one page; after the last page
 * he hovers for 15 more times and leaves for good. */
static RecompReturn EndingFlyerTask(CpuState *cpu) {
    enum { SCROLL_FRACTION = TASK_WORD_A };
    GUEST_RESUMABLE {
    /* A second of empty sky. */
    GUEST_CALL(JslBody(cpu, 0xf46b, TaskMotionClear));
    SLEEP(0xf46f, 59);
    SetAbs(cpu, 0xf476, LAYOUT_PRIORITY, 3);
    Tyx(cpu, 0xf47c);
    StzAbsX(cpu, 0xf47d, TASK_WORD_B);
    StzAbsX(cpu, 0xf480, SCROLL_FRACTION);
    SetTaskDraw(cpu, 0xf483, AT(EndingFlyerDraw));
    for (;;) {
        /* Fly in from the left, and slow down near the middle. */
        TASK_PLACE(0xf48f, 0, 0xa0);
        TASK_MOVE_PULLED(0xf496, 0xf8, 0, 3, 0, 0x40, 5);
        SLEEP(0xf4a2, 67);
        TASK_MOVE_PULLED(0xf4a9, 0x10, 0, 3, 0, 0x80, 0x50);
        SLEEP(0xf4b5, 7);
        /* Here. The stars may be set. */
        TASK_PULLED(0xf4bc, 0, 0);
        StzAbs(cpu, 0xf4c2, SKY_STATE);
        for (;;) {
            /* Hover: up and down, 16 frames each. */
            TASK_MOVE(0xf4c5, 0x40, 0, 2, -0x50);
            SLEEP(0xf4ce, 15);
            TASK_MOVE(0xf4d5, 0xc0, 0, 2, -0x50);
            SLEEP(0xf4de, 15);
            /* Go on hovering while stars are set. */
            LdaAbs(cpu, 0xf4e5, SKY_STATE);
            if (!Beq(cpu, 0xf4e8)) {
                if (Bpl(cpu, 0xf4ea)) break;
                CmpImm(cpu, 0xf4ec, SKY_LAST_PAGE_DONE);
                if (Beq(cpu, 0xf4ef)) goto last_page;
                Bra(cpu, 0xf4f1);
            }
        }
        /* The page is done: up in a curve and off to the right. */
        TASK_MOVE_PULLED(0xf4f3, 0x40, 0x500, 2, 0, 0, 0xc);
        SLEEP(0xf4ff, 53);
        /* Scroll the sky by one page of 256 pixels while he is away. */
        TASK_HALT(0xf506);
        SetTaskUpdate(cpu, 0xf509, AT(EndingSkyScroll));
        SLEEP(0xf515, 0);
        SLEEP(0xf51c, 170);
        /* Drop the rest that is less than a page. */
        SetAbsY(cpu, 0xf523, TASK_CALLBACK_PC, 0);
        LdaAbs(cpu, 0xf529, BG_SCROLL_X);
        AndImm(cpu, 0xf52c, 0xff00);
        StaAbs(cpu, 0xf52f, BG_SCROLL_X);
        JmpAbs(cpu, 0xf532);
    }
last_page:
    /* The last page: hover fifteen times more, then leave. */
    SetAbsY(cpu, 0xf535, TASK_LOOPS, 0xf);
    for (;;) {
        TASK_MOVE(0xf53b, 0x40, 0, 2, -0x50);
        SLEEP(0xf544, 15);
        TASK_MOVE(0xf54b, 0xc0, 0, 2, -0x50);
        SLEEP(0xf554, 15);
        DecTask(cpu, 0xf55b, TASK_LOOPS);
        if (Beq(cpu, 0xf55f)) break;
        JmpAbs(cpu, 0xf561);
    }
    TASK_MOVE_PULLED(0xf564, 0x40, 0x500, 2, 0, 0, 0xc);
    SLEEP(0xf570, 53);
    LdyDp(cpu, 0xf577, DP_TASK);
    return JmlBody(cpu, 0xf579, KdcHleTaskFree);
    }
}

/* $85:F57D: Draw routine: move, and draw the star with Kirby on it; the star alone while he
 * is off it to set stars (SKY_STATE is 0). */
static RecompReturn EndingFlyerDraw(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0xf57d, TaskMotionStep));
    GUEST_CALL(JslGuest(cpu, 0xf581, AT(KdcHleSpritePositionUpdate)));
    LdxDp(cpu, 0xf585, DP_TASK);
    /* He is off the star only while the state is 0. */
    LdaImm(cpu, 0xf587, LAYOUT_STAR_ALONE);
    LdyAbs(cpu, 0xf58a, SKY_STATE);
    if (!Beq(cpu, 0xf58d)) LdaImm(cpu, 0xf58f, LAYOUT_KIRBY_ON_STAR);
    StaDp(cpu, 0xf592, DP_LAYOUT);
    LdaAbsX(cpu, 0xf594, TASK_SCREEN_X);
    StaDp(cpu, 0xf597, DP_SCREEN_X);
    LdyAbsX(cpu, 0xf599, TASK_SCREEN_Y);
    LdaImm(cpu, 0xf59c, 2);
    return JmlBody(cpu, 0xf59f, KdcSpriteQueueEnqueue);
}

/* $85:F5A3: Update: scroll the sky to the left by one and a half pixels a frame. */
static RecompReturn EndingSkyScroll(CpuState *cpu) {
    enum { SCROLL_FRACTION = TASK_WORD_A };
    /* One pixel, and a half from the fraction. */
    IncAbs(cpu, 0xf5a3, BG_SCROLL_X);
    LdaAbsY(cpu, 0xf5a6, SCROLL_FRACTION);
    AddImm(cpu, 0xf5a9, 0x8000);
    StaAbsY(cpu, 0xf5ad, SCROLL_FRACTION);
    LdaImm(cpu, 0xf5b0, 0);
    AdcAbs(cpu, 0xf5b3, BG_SCROLL_X);
    StaAbs(cpu, 0xf5b6, BG_SCROLL_X);
    return Rtl(cpu, 0xf5b9);
}

/* $85:F5BA: Task $E8: Kirby from behind, who sets the stars of a page one after the other:
 * 24 frames each, then the star is written into the tilemap. Afterwards it
 * loads the next page into the hidden half of the tilemap and frees itself after the eighth. */
static RecompReturn EndingSkyStarsTask(CpuState *cpu) {
    enum { STAR_PLACES = 0xb0 /* pointer */, SKY_PAGE = TASK_WORD_B };
    GUEST_RESUMABLE {
    SetTaskDraw(cpu, 0xf5ba, AT(EndingSetterDraw));
    Tyx(cpu, 0xf5c6);
    StzAbsX(cpu, 0xf5c7, TASK_ANIMATION);
    StzAbsX(cpu, 0xf5ca, SKY_PAGE);
    for (;;) {
        /* Wait for the flyer to hover. */
        SLEEP(0xf5cd, 0);
        LdaAbs(cpu, 0xf5d4, SKY_STATE);
        if (!Bne(cpu, 0xf5d7)) {
            /* Another second, then he climbs off. */
            SetAbs(cpu, 0xf5d9, SKY_STATE, SKY_BUSY);
            SLEEP(0xf5df, 63);
            StzAbs(cpu, 0xf5e6, SKY_STATE);
            /* The list of places of this page: X and Y in cells of 8 pixels. */
            LdaAbsY(cpu, 0xf5e9, SKY_PAGE);
            LdaWordTable(cpu, 0xf5ec, SKY_STAR_PLACES);
            StaDp(cpu, 0xf5f2, STAR_PLACES);
            SetDp(cpu, 0xf5f4, STAR_PLACES + 2, 0x88);
            for (;;) {
                LdaDpLong(cpu, 0xf5f9, STAR_PLACES);
                CmpImm(cpu, 0xf5fb, LIST_END);
                if (Beq(cpu, 0xf5fe)) break;
                /* Go to the place of the star. */
                Tax(cpu, 0xf600);
                AndImm(cpu, 0xf601, 0xff);
                AslA(cpu, 0xf604);
                AslA(cpu, 0xf605);
                AslA(cpu, 0xf606);
                StaAbsY(cpu, 0xf607, TASK_SCREEN_X);
                Txa(cpu, 0xf60a);
                Xba(cpu, 0xf60b);
                AndImm(cpu, 0xf60c, 0xff);
                AslA(cpu, 0xf60f);
                AslA(cpu, 0xf610);
                AslA(cpu, 0xf611);
                StaAbsY(cpu, 0xf612, TASK_SCREEN_Y);
                /* Hold up a star, bright and brighter, and let go. */
                SetAbsY(cpu, 0xf615, TASK_ANIMATION, LAYOUT_SETTER_A);
                SLEEP(0xf61b, 7);
                SetAbsY(cpu, 0xf622, TASK_ANIMATION, LAYOUT_SETTER_B);
                SLEEP(0xf628, 7);
                SetAbsY(cpu, 0xf62f, TASK_ANIMATION, LAYOUT_SETTER_C);
                /* Write the two rows of the star's tiles at Y * 32 + X of the half on view. */
                LdaDpLong(cpu, 0xf635, STAR_PLACES);
                Tax(cpu, 0xf637);
                Xba(cpu, 0xf638);
                AndImm(cpu, 0xf639, 0xff);
                OraImm(cpu, 0xf63c, 0x2000);
                StaLong(cpu, 0xf63f, WRMPYA);
                Txa(cpu, 0xf643);
                AndImm(cpu, 0xf644, 0xff);
                AddLong(cpu, 0xf647, RDMPYL);
                OraAbs(cpu, 0xf64c, SKY_HALF);
                OraImm(cpu, 0xf64f, SKY_TILEMAP);
                StaAbs(cpu, 0xf652, STAR_UPPER_PLACE);
                AddImm(cpu, 0xf655, 0x20);
                StaAbs(cpu, 0xf659, STAR_LOWER_PLACE);
                GUEST_CALL(QueueUpload(cpu, 0xf65c, SKY_STAR_UPLOADS));
                SLEEP(0xf663, 7);
                IncDp(cpu, 0xf66a, STAR_PLACES);
                IncDp(cpu, 0xf66c, STAR_PLACES);
                JmpAbs(cpu, 0xf66e);
            }
            /* Back to the flyer. */
            SetAbs(cpu, 0xf671, SKY_STATE, SKY_BUSY);
            Tyx(cpu, 0xf677);
            StzAbsX(cpu, 0xf678, TASK_ANIMATION);
            SLEEP(0xf67b, 29);
            /* Load the next picture behind the finished one into the half on view, and clear
             * the other. */
            LdaAbsY(cpu, 0xf682, SKY_PAGE);
            LdaWordTable(cpu, 0xf685, SKY_PAGES);
            AddImm(cpu, 0xf68b, 0);
            StaAbs(cpu, 0xf68f, SKY_PAGE_SOURCE);
            LdaAbs(cpu, 0xf692, SKY_HALF);
            OraImm(cpu, 0xf695, SKY_TILEMAP);
            StaAbs(cpu, 0xf698, SKY_PAGE_PLACE);
            LdaAbs(cpu, 0xf69b, SKY_HALF);
            EorImm(cpu, 0xf69e, SKY_OTHER_HALF);
            StaAbs(cpu, 0xf6a1, SKY_HALF);
            OraImm(cpu, 0xf6a4, SKY_TILEMAP);
            StaAbs(cpu, 0xf6a7, SKY_CLEAR_PLACE);
            GUEST_CALL(QueueUpload(cpu, 0xf6aa, SKY_PAGE_UPLOADS));
            LdyDp(cpu, 0xf6b1, DP_TASK);
            /* Eight pages. */
            LdaAbsY(cpu, 0xf6b3, SKY_PAGE);
            IncA(cpu, 0xf6b6);
            CmpImm(cpu, 0xf6b7, SKY_PAGE_COUNT);
            if (!Bcc(cpu, 0xf6ba)) {
                SetAbs(cpu, 0xf6bc, SKY_STATE, SKY_LAST_PAGE_DONE);
                LdyDp(cpu, 0xf6c2, DP_TASK);
                return JmlBody(cpu, 0xf6c4, KdcHleTaskFree);
            }
            /* The flyer may turn the page. */
            StaAbsY(cpu, 0xf6c8, SKY_PAGE);
            SetAbs(cpu, 0xf6cb, SKY_STATE, SKY_PAGE_DONE);
            JmpAbs(cpu, 0xf6d1);
        }
    }
    }
}

/* $85:F6D4: Draw routine: the layout in TASK_ANIMATION at the task's place; 0 draws nothing. */
static RecompReturn EndingSetterDraw(CpuState *cpu) {
    LdaAbsY(cpu, 0xf6d4, TASK_ANIMATION);
    if (!Beq(cpu, 0xf6d7)) {
        StaDp(cpu, 0xf6d9, DP_LAYOUT);
        Tyx(cpu, 0xf6db);
        LdaAbsX(cpu, 0xf6dc, TASK_SCREEN_X);
        StaDp(cpu, 0xf6df, DP_SCREEN_X);
        LdyAbsX(cpu, 0xf6e1, TASK_SCREEN_Y);
        LdaImm(cpu, 0xf6e4, 4);
        return JmlBody(cpu, 0xf6e7, KdcSpriteQueueEnqueue);
    }
    return Rtl(cpu, 0xf6eb);
}

/* $85:F6EC: Task $E6: the colours of the second scene. Itself swaps two sets of four sprite
 * colours every four frames; its update makes the stars of the sky twinkle and its draw
 * routine lets a layer drift. */
static RecompReturn EndingColorsTask(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Both counters of the twinkling start at once. */
    SetAbsY(cpu, 0xf6ec, FAST_TWINKLE_FRAMES, 1);
    StaAbsY(cpu, 0xf6f2, SLOW_TWINKLE_FRAMES);
    Tyx(cpu, 0xf6f5);
    StzAbsX(cpu, 0xf6f6, FAST_TWINKLE_PHASE);
    StzAbsX(cpu, 0xf6f9, SLOW_TWINKLE_PHASE);
    StzAbsX(cpu, 0xf6fc, DRIFT_FRACTION);
    SetTaskUpdate(cpu, 0xf6ff, AT(EndingTwinkle));
    SetTaskDraw(cpu, 0xf70b, AT(EndingLayerDrift));
    for (;;) {
        /* Two sprite palettes, the brighter colours. */
        GUEST_CALL(CopyPalette(cpu, 0xf717, 8, SPRITE_COLORS_BRIGHT, 0xa2));
        LdyDp(cpu, 0xf724, DP_TASK);
        GUEST_CALL(CopyPalette(cpu, 0xf726, 8, SPRITE_COLORS_BRIGHT, 0xb2));
        LdyDp(cpu, 0xf733, DP_TASK);
        SLEEP(0xf735, 3);
        /* And the darker ones. */
        GUEST_CALL(CopyPalette(cpu, 0xf73c, 8, SPRITE_COLORS_DARK, 0xa2));
        LdyDp(cpu, 0xf749, DP_TASK);
        GUEST_CALL(CopyPalette(cpu, 0xf74b, 8, SPRITE_COLORS_DARK, 0xb2));
        LdyDp(cpu, 0xf758, DP_TASK);
        SLEEP(0xf75a, 3);
        Bra(cpu, 0xf761);
    }
    }
}

/* $85:F763: Draw routine, but draws nothing: move a background layer by one pixel every 102
 * frames or so. */
static RecompReturn EndingLayerDrift(CpuState *cpu) {
    LdaAbsY(cpu, 0xf763, DRIFT_FRACTION);
    AddImm(cpu, 0xf766, 0x280);
    StaAbsY(cpu, 0xf76a, DRIFT_FRACTION);
    if (!Bcc(cpu, 0xf76d)) IncAbs(cpu, 0xf76f, BG2_SCROLL_X);
    return Rtl(cpu, 0xf772);
}

/* $85:F773: Update: two groups of three background colours run through eight phases, light
 * to dark and back: one every two frames, the other backwards every six. */
static RecompReturn EndingTwinkle(CpuState *cpu) {
    DecTask(cpu, 0xf773, FAST_TWINKLE_FRAMES);
    if (!Bne(cpu, 0xf777)) {
        SetAbsY(cpu, 0xf779, FAST_TWINKLE_FRAMES, 2);
        /* The next phase of the fast group. */
        LdaAbsY(cpu, 0xf77f, FAST_TWINKLE_PHASE);
        IncA(cpu, 0xf782);
        AndImm(cpu, 0xf783, 7);
        StaAbsY(cpu, 0xf786, FAST_TWINKLE_PHASE);
        Tax(cpu, 0xf789);
        LdaLongX(cpu, 0xf78a, TWINKLE_PHASES);
        AndImm(cpu, 0xf78e, 0xff);
        Tax(cpu, 0xf791);
        for (unsigned i = 0; i < 3; ++i) {
            LdaLongX(cpu, (uint16_t)(0xf792 + 7 * i), (uint32_t)(TWINKLE_COLORS + 2 * i));
            StaAbs(cpu, (uint16_t)(0xf796 + 7 * i), (uint16_t)(TWINKLE_FAST_COLORS + 2 * i));
        }
        /* Send the palette in the next blank. */
        LdaImm(cpu, 0xf7a7, 1);
        TsbAbs(cpu, 0xf7aa, PALETTES_CHANGED);
    }
    DecTask(cpu, 0xf7ad, SLOW_TWINKLE_FRAMES);
    if (!Bne(cpu, 0xf7b1)) {
        SetAbsY(cpu, 0xf7b3, SLOW_TWINKLE_FRAMES, 6);
        /* The phase before, for the slow group. */
        LdaAbsY(cpu, 0xf7b9, SLOW_TWINKLE_PHASE);
        DecA(cpu, 0xf7bc);
        AndImm(cpu, 0xf7bd, 7);
        StaAbsY(cpu, 0xf7c0, SLOW_TWINKLE_PHASE);
        Tax(cpu, 0xf7c3);
        LdaLongX(cpu, 0xf7c4, TWINKLE_PHASES);
        AndImm(cpu, 0xf7c8, 0xff);
        Tax(cpu, 0xf7cb);
        for (unsigned i = 0; i < 3; ++i) {
            LdaLongX(cpu, (uint16_t)(0xf7cc + 7 * i), (uint32_t)(TWINKLE_COLORS + 2 * i));
            StaAbs(cpu, (uint16_t)(0xf7d0 + 7 * i), (uint16_t)(TWINKLE_SLOW_COLORS + 2 * i));
        }
        /* Send the palette in the next blank. */
        LdaImm(cpu, 0xf7e1, 1);
        TsbAbs(cpu, 0xf7e4, PALETTES_CHANGED);
    }
    return Rtl(cpu, 0xf7e7);
}

/* $85:F7F0: Task $E9: show the captions one after the other on their layer, each for its own
 * time and with its own pause after it. Each has four rows of tiles in $7F, $140 bytes on
 * from the last. Probably the staff list. */
static RecompReturn EndingCaptionsTask(CpuState *cpu) {
    enum { CAPTION_NUMBER = TASK_WORD_A, CAPTION_TILES = TASK_WORD_B, CAPTION_TIME = TASK_WORD_C,
        CAPTION_PAUSE = TASK_WORD_D };
    GUEST_RESUMABLE {
    /* Two seconds, then from the first caption. */
    SLEEP(0xf7f0, 119);
    SetAbsX(cpu, 0xf7f7, CAPTION_TILES, 0x4000);
    Tyx(cpu, 0xf7fd);
    StzAbsX(cpu, 0xf7fe, CAPTION_NUMBER);
    for (;;) {
        /* The time of this caption, or the end of the list. */
        LdaAbsY(cpu, 0xf801, CAPTION_NUMBER);
        AslA(cpu, 0xf804);
        LdaWordTable(cpu, 0xf805, CAPTION_TIMES);
        CmpImm(cpu, 0xf80b, LIST_END);
        if (!Bne(cpu, 0xf80e)) {
            LdyDp(cpu, 0xf810, DP_TASK);
            return JmlBody(cpu, 0xf812, KdcHleTaskFree);
        }
        StaAbsY(cpu, 0xf816, CAPTION_TIME);
        LdaLongX(cpu, 0xf819, CAPTION_PAUSES);
        StaAbsY(cpu, 0xf81d, CAPTION_PAUSE);
        /* Its four rows lie one after the other, and the next caption behind them. */
        LdaAbsY(cpu, 0xf820, CAPTION_TILES);
        StaAbs(cpu, 0xf823, CAPTION_SOURCE_A);
        AddImm(cpu, 0xf826, 0x40);
        StaAbs(cpu, 0xf82a, CAPTION_SOURCE_B);
        AdcImm(cpu, 0xf82d, 0x40);
        StaAbs(cpu, 0xf830, CAPTION_SOURCE_C);
        AdcImm(cpu, 0xf833, 0x40);
        StaAbs(cpu, 0xf836, CAPTION_SOURCE_D);
        AdcImm(cpu, 0xf839, 0x80);
        StaAbsY(cpu, 0xf83c, CAPTION_TILES);
        GUEST_CALL(QueueUpload(cpu, 0xf83f, CAPTION_UPLOADS));
        SLEEP(0xf846, 0);
        /* Show the layer for this time. */
        LdaImm(cpu, 0xf84d, SCREEN_WITH_CAPTIONS);
        StaLong(cpu, 0xf850, TM);
        LdaAbsY(cpu, 0xf854, CAPTION_TIME);
        JSL_AWAY(0xf857, AT(TaskSleep));
        /* And hide it for the pause. */
        LdaImm(cpu, 0xf85b, SCREEN_WITHOUT_CAPTIONS);
        StaLong(cpu, 0xf85e, TM);
        LdaAbsY(cpu, 0xf862, CAPTION_PAUSE);
        JSL_AWAY(0xf865, AT(TaskSleep));
        IncTask(cpu, 0xf869, CAPTION_NUMBER);
        Bra(cpu, 0xf86d);
    }
    }
}

const KdcRoutine kdc_ending_scenes_routines[] = {
    { 0x85f20e, 3, 0, EndingLoserTask, RESUMES(0xf221) },
    { 0x85f227, 3, 0, EndingLoserDraw, NULL },
    { 0x85f239, 3, 0, EndingBurstTask, RESUMES(0xf240, 0xf25d, 0xf299, 0xf2b0, 0xf2c4) },
    { 0x85f2ce, 2, 0, EndingFadeStep, NULL },
    { 0x85f307, 3, 0, EndingFlickerTask, RESUMES(0xf31a, 0xf327, 0xf334) },
    { 0x85f349, 2, 0, EndingFlickerColors, NULL },
    { 0x85f356, 3, 0, EndingStarTask, RESUMES(0xf36a, 0xf38d, 0xf3f1, 0xf3fc, 0xf413, 0xf41e,
        0xf429, 0xf434, 0xf44a, 0xf455) },
    { 0x85f46b, 3, 0, EndingFlyerTask, RESUMES(0xf476, 0xf4a9, 0xf4bc, 0xf4d5, 0xf4e5, 0xf506,
        0xf51c, 0xf523, 0xf54b, 0xf55b, 0xf577) },
    { 0x85f57d, 3, 0, EndingFlyerDraw, NULL },
    { 0x85f5a3, 3, 0, EndingSkyScroll, NULL },
    { 0x85f5ba, 3, 0, EndingSkyStarsTask, RESUMES(0xf5d4, 0xf5e6, 0xf622, 0xf62f, 0xf66a, 0xf682) },
    { 0x85f6d4, 3, 0, EndingSetterDraw, NULL },
    { 0x85f6ec, 0, 0, EndingColorsTask, RESUMES(0xf73c, 0xf761) },
    { 0x85f763, 3, 0, EndingLayerDrift, NULL },
    { 0x85f773, 3, 0, EndingTwinkle, NULL },
    { 0x85f7f0, 3, 0, EndingCaptionsTask, RESUMES(0xf7f7, 0xf84d, 0xf85b, 0xf869) },
};
const unsigned kdc_ending_scenes_routine_count =
    sizeof(kdc_ending_scenes_routines) / sizeof(kdc_ending_scenes_routines[0]);

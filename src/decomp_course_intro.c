/* The course introduction: $86:8000 and $86:F16D-$86:FE63.
 *
 * The scene before the first hole of a course: loading it, its title, its foes, the wait for
 * its end or a button, and the shadows under the Kirbys. Also the screen for a console of
 * the wrong region.
 *
 * docs/course-introduction.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    FADE_REQUEST = 0x7f,
    /* Priority of the sprites of many layouts, which name one of these words. */
    LETTERS = 0x7f1800, LETTERS_LOWER = 0x7f1810,   /* tile numbers, one row for each half */
    TITLE = SCREEN_TILES, TITLE_LOWER = SCREEN_TILES + 0x20,
    MESSAGE_COLORS = 0x98f858,
    /* Task words of a shadow. */
    WHICH_KIRBY = TASK_WORD_A,              /* 0: the first, 1: the second */
    KIRBY_TASK = TASK_WORD_B,

    /* Tables in this bank, one word for each course. */
    SHADOW_HEIGHTS = 0x86f8fe, SHADOW_SCRIPTS = 0xf1b7, FOE_LISTS = 0x86fe75,

    /* Compressed pictures. */
    MESSAGE_PICTURE = 0xeaca, MESSAGE_PICTURE_BANK = 0x93,
    INTRO_TILES = 0xc57d, INTRO_TILES_BANK = 0x91,
    BACKGROUND_MAPS = 0xd85c, BACKGROUND_MAPS_BANK = 0x93,

    /* Upload lists in this bank. */
    MESSAGE_UPLOAD = 0x8035,
    TILES_UPLOAD = 0xfda5,                  /* for the backgrounds and the sprites */
    MAPS_UPLOAD = 0xfdd6,                   /* map of layer 2, and an empty title */
    FRONT_MAP_UPLOAD = 0xfde9, FRONT_MAP_LARGE_UPLOAD = 0xfdf2,
    EFFECTS_UPLOAD = 0xfd9c,                /* the stars and puffs of every scene */
    TITLE_UPLOAD = 0xfe64,

    /* Sprite layouts. */
    LAYOUTS_SHADOW = 0x9351, LAYOUTS_SHADOW_2 = 0x9365,

    /* Values. */
    FADE_IN = 0x101, FOURTH_TWO_PLAYER_COURSE = 0x13, FOURTH_TWO_PLAYER_EXTRA = 0x1b,
    COURSE_WITH_DEDEDE = 7, TASK_INTRO_PICTURE = 0xc4, TASK_INTRO_KIRBY = 0xc5,
    INTRO_SKIP_BUTTONS = 0xd0c0,
};

static RecompReturn CourseIntroTitle(CpuState *cpu);
static RecompReturn CourseIntroTitleWord(CpuState *cpu);

/* $86:8000: Reached from reset when the video region of the console is wrong. Loads the
 * picture and colors of the message and goes on in the shared code that shows it for ever. */
static RecompReturn RegionErrorShow(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Mode 1 with the text layer at $5000 and $5800 of video memory. */
    LdaImm(cpu, 0x8000, 1);
    StaLong(cpu, 0x8003, BGMODE);
    LdxImm(cpu, 0x8007, 0x5000);
    LdyImm(cpu, 0x800a, 0x5800);
    GUEST_CALL(JslBody(cpu, 0x800d, Layer3Setup));
    /* Decode the message and upload it. */
    LdaImm(cpu, 0x8011, MESSAGE_PICTURE_BANK);
    LdxImm(cpu, 0x8014, MESSAGE_PICTURE);
    JSL_AWAY(0x8017, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0x801b, MESSAGE_UPLOAD));
    /* Five colors, written straight into the palette copy. */
    LdxImm(cpu, 0x8022, 8);
    do {
        Pha(cpu, 0x8025);
        LdaLongX(cpu, 0x8026, MESSAGE_COLORS);
        StaAbsX(cpu, 0x802a, PALETTE_COLORS);
        Dex(cpu, 0x802d);
        Dex(cpu, 0x802e);
    } while (Bpl(cpu, 0x802f));
    /* The rest is shared: turn the screen on and stop. */
    return JmlTo(cpu, 0x8031, AT(BootWarningShow));
    }
}

/* $86:F16D: Task type $C7: the shadow of a Kirby, on the ground. WHICH_KIRBY and
 * KIRBY_TASK are set by the creator. Takes its height from a table and jumps to the script
 * of COURSE. */
static RecompReturn IntroShadowTask(CpuState *cpu) {
    SetAbsY(cpu, 0xf16d, TASK_SPRITE_BUCKET, 6);
    SetAbsY(cpu, 0xf173, TASK_LAYOUTS, LAYOUTS_SHADOW);
    /* The second Kirby has his own shadow shape. */
    LdaAbsY(cpu, 0xf179, WHICH_KIRBY);
    if (!Beq(cpu, 0xf17c)) SetAbsY(cpu, 0xf17e, TASK_LAYOUTS, LAYOUTS_SHADOW_2);
    SetAbsY(cpu, 0xf184, TASK_ANIMATION, 0);
    GUEST_CALL(JslBody(cpu, 0xf18a, TaskMotionClear));
    SetTaskDraw(cpu, 0xf18e, AT(TaskMotionDrawScreen));
    /* The ground is at another height in each course. */
    LdxAbs(cpu, 0xf19a, COURSE_WORD);
    LdaLongX(cpu, 0xf19d, SHADOW_HEIGHTS);
    StaAbsY(cpu, 0xf1a1, TASK_SCREEN_Y);
    SetAbsY(cpu, 0xf1a4, TASK_SCREEN_Y_FRACTION, 0);
    /* One script per course. */
    LdaAbs(cpu, 0xf1aa, COURSE);
    CmpImm(cpu, 0xf1ad, 0x20);
    while (Bcs(cpu, 0xf1b0)) {}
    AslA(cpu, 0xf1b2);
    Tax(cpu, 0xf1b3);
    return JmpTableAway(cpu, 0xf1b4, SHADOW_SCRIPTS);
}

/* $86:F1F7: Y = shadow. The path of both shadows in the two-player scene of course 3 (COURSE
 * 18). It repeats the ground track and the waits of the Kirbys by hand; each half is for one
 * Kirby. */
static RecompReturn IntroShadowCourse2P3(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0xf1f7, WHICH_KIRBY);
    if (!Beq(cpu, 0xf1fa)) {
        JmpAbs(cpu, 0xf1fc);
    } else {
        /* First Kirby: he waits, then walks a little up. */
        TASK_PLACE(0xf1ff, 0x78, 0x91);
        SLEEP(0xf206, 55);
        TASK_MOVE(0xf20d, 0x40, 0, 1, 0);
        SLEEP(0xf216, 11);
        TASK_MOVE(0xf21d, 0, 0, 0, 0);
        SLEEP(0xf226, 109);
        /* The run to the right, and the walk back. */
        TASK_DRIFT(0xf22d, 0x100, -0xc0);
        SLEEP(0xf234, 35);
        TASK_DRIFT(0xf23b, 0, 0);
        SLEEP(0xf242, 37);
        TASK_MOVE(0xf249, 0x86, 0, 2, 0);
        SLEEP(0xf252, 15);
        TASK_MOVE(0xf259, 0, 0, 0, 0);
        /* Rolls to the left in two bounces. */
        TASK_DRIFT(0xf262, -0x64, 0);
        SLEEP(0xf269, 55);
        TASK_DRIFT(0xf270, 0, 0);
        SLEEP(0xf277, 5);
        TASK_DRIFT(0xf27e, -0x4c, 0x16);
        SLEEP(0xf285, 47);
        TASK_DRIFT(0xf28c, 0, 0);
        SLEEP(0xf293, 27);
        /* Runs, jumps, and the shadow ends when he falls into the cup. */
        TASK_MOVE(0xf29a, 0x70, 0, 2, 0);
        SLEEP(0xf2a3, 11);
        TASK_MOVE(0xf2aa, 0, 0, 0, 0);
        TASK_DRIFT(0xf2b3, -0x44, -8);
        SLEEP(0xf2ba, 27);
        TASK_DRIFT(0xf2c1, 0, 0);
        SLEEP(0xf2c8, 23);
        LdyDp(cpu, 0xf2cf, DP_TASK);
        return JmlBody(cpu, 0xf2d1, KdcHleTaskFree);
    }
    /* Second Kirby: a jump that knocks a foe away. */
    TASK_PLACE(0xf2d5, 0x38, 0xb7);
    SLEEP(0xf2dc, 31);
    TASK_MOVE(0xf2e3, 0x20, 0, 2, 0);
    SLEEP(0xf2ec, 47);
    TASK_MOVE(0xf2f3, 0, 0, 0, 0);
    TASK_DRIFT(0xf2fc, 0xf0, -0x60);
    SLEEP(0xf303, 31);
    TASK_DRIFT(0xf30a, 0, 0);
    SLEEP(0xf311, 89);
    /* As a wheel he leaves on the right. */
    TASK_DRIFT(0xf318, 0x300, 0);
    SLEEP(0xf31f, 34);
    TASK_DRIFT(0xf326, 0, 0);
    SLEEP(0xf32d, 5);
    /* The wheel comes back along the slope. */
    TASK_PLACE(0xf334, 0x50, 0xb1);
    TASK_MOVE(0xf33b, 0x28, 0, 3, 0);
    SLEEP(0xf344, 76);
    TASK_MOVE(0xf34b, 0, 0, 0, 0);
    SetAbsY(cpu, 0xf354, TASK_ANIMATION, 0xffff);
    SLEEP(0xf35a, 71);
    /* And once more, straight up. */
    TASK_PLACE(0xf361, 0x58, 0xb1);
    TASK_DRIFT(0xf368, 0, -0x300);
    SetAbsY(cpu, 0xf36f, TASK_ANIMATION, 0);
    SLEEP(0xf375, 62);
    TASK_DRIFT(0xf37c, 0, 0);
    SetAbsY(cpu, 0xf383, TASK_ANIMATION, 0xffff);
    SLEEP(0xf389, 23);
    /* And from the right to the left. */
    TASK_PLACE(0xf390, 0xea, 0x67);
    TASK_DRIFT(0xf397, -0x300, 0);
    SetAbsY(cpu, 0xf39e, TASK_ANIMATION, 0);
    SLEEP(0xf3a4, 55);
    /* He is thrown back and bounces to a rest. */
    TASK_DRIFT(0xf3ab, 0x1d8, 0x20);
    SLEEP(0xf3b2, 47);
    TASK_DRIFT(0xf3b9, 0, 0);
    SLEEP(0xf3c0, 5);
    TASK_DRIFT(0xf3c7, 0xa0, 0);
    SLEEP(0xf3ce, 27);
    TASK_DRIFT(0xf3d5, -0x94, 0x1c);
    SLEEP(0xf3dc, 55);
    TASK_DRIFT(0xf3e3, 0, 0);
    LdyDp(cpu, 0xf3ea, DP_TASK);
    SetAbsY(cpu, 0xf3ec, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xf3f2, IntroShadowCourse2P3);
    return Rtl(cpu, 0xf3fe);
    }
}

/* $86:F3FF: Y = shadow. The path of both shadows in the two-player scene of course 4 (COURSE
 * 19), in places on the course because that scene scrolls. */
static RecompReturn IntroShadowCourse2P4(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0xf3ff, WHICH_KIRBY);
    if (!Beq(cpu, 0xf402)) {
        JmpAbs(cpu, 0xf404);
    } else {
        /* First Kirby: one turn around the start, then a long wait. */
        SetTaskDraw(cpu, 0xf407, AT(TaskMotionDrawWorld));
        TASK_PLACE(0xf413, 0x50, 0x71);
        SLEEP(0xf41a, 47);
        TASK_MOVE(0xf421, 0x30, -0x180, 2, -3);
        SLEEP(0xf42a, 135);
        TASK_MOVE(0xf431, 0, 0, 0, 0);
        SLEEP(0xf43a, 254);
        SLEEP(0xf441, 254);
        SLEEP(0xf448, 112);
        /* The hop at the end. */
        TASK_DRIFT(0xf44f, -0xc, 0x26);
        SLEEP(0xf456, 72);
        TASK_DRIFT(0xf45d, 0, 0);
        LdyDp(cpu, 0xf464, DP_TASK);
        SetAbsY(cpu, 0xf466, TASK_DELAY, 0x7fff);
        SetTaskResumeHere(cpu, 0xf46c, IntroShadowCourse2P4);
        return Rtl(cpu, 0xf478);
    }
    /* Second Kirby: the walk and the roll. */
    SetTaskDraw(cpu, 0xf479, AT(TaskMotionDrawWorld));
    TASK_PLACE(0xf485, 0x80, 0x89);
    SLEEP(0xf48c, 159);
    TASK_MOVE(0xf493, 0x76, 0, 1, -2);
    SLEEP(0xf49c, 55);
    TASK_HALT(0xf4a3);
    SLEEP(0xf4a6, 83);
    /* The jump that turns him into a stone. */
    TASK_DRIFT(0xf4ad, 0xb8, 0x1c);
    SLEEP(0xf4b4, 51);
    TASK_DRIFT(0xf4bb, 0, 0);
    SLEEP(0xf4c2, 163);
    /* The slide down; the shadow is hidden while he is over the edge. */
    TASK_DRIFT(0xf4c9, 0x180, 0);
    SLEEP(0xf4d0, 21);
    SetAbsY(cpu, 0xf4d7, TASK_ANIMATION, 0xffff);
    SLEEP(0xf4dd, 27);
    TASK_DRIFT(0xf4e4, 0, 0);
    SLEEP(0xf4eb, 29);
    /* The jump onto the edge. */
    TASK_DRIFT(0xf4f2, -0x98, -0x16);
    SLEEP(0xf4f9, 47);
    SetAbsY(cpu, 0xf500, TASK_ANIMATION, 0);
    SLEEP(0xf506, 15);
    TASK_DRIFT(0xf50d, 0, 0);
    SLEEP(0xf514, 5);
    /* The run to the left. */
    TASK_DRIFT(0xf51b, -0x200, -0xc0);
    SLEEP(0xf522, 47);
    TASK_DRIFT(0xf529, 0, 0);
    LdyDp(cpu, 0xf530, DP_TASK);
    SetAbsY(cpu, 0xf532, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xf538, IntroShadowCourse2P4);
    return Rtl(cpu, 0xf544);
    }
}

/* $86:F545: Y = shadow. The path of both shadows in the two-player scene of course 2 (COURSE
 * 17). */
static RecompReturn IntroShadowCourse2P2(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0xf545, WHICH_KIRBY);
    if (!Beq(cpu, 0xf548)) {
        JmpAbs(cpu, 0xf54a);
    } else {
        /* First Kirby: a half circle, then the roll into the first foe. */
        TASK_PLACE(0xf54d, 0x58, 0x89);
        SLEEP(0xf554, 15);
        TASK_MOVE(0xf55b, 0xe0, 0x180, 2, -3);
        SLEEP(0xf564, 115);
        TASK_HALT(0xf56b);
        SLEEP(0xf56e, 7);
        TASK_MOVE(0xf575, 0x7c, 0x90, 1, 0);
        SLEEP(0xf57e, 15);
        TASK_MOVE(0xf585, 0x88, 0x90, 1, -1);
        SLEEP(0xf58e, 59);
        TASK_HALT(0xf595);
        SLEEP(0xf598, 79);
        /* Three bounces to the left. */
        TASK_DRIFT(0xf59f, -0x90, 0x40);
        SLEEP(0xf5a6, 31);
        TASK_DRIFT(0xf5ad, 0x1e, 0x24);
        SLEEP(0xf5b4, 55);
        TASK_DRIFT(0xf5bb, -0xc, 0x24);
        SLEEP(0xf5c2, 59);
        TASK_DRIFT(0xf5c9, 0, 0);
        SLEEP(0xf5d0, 37);
        /* Two jumps in the other direction. */
        TASK_DRIFT(0xf5d7, 0xe4, 0);
        SLEEP(0xf5de, 47);
        TASK_DRIFT(0xf5e5, 0, 0);
        SLEEP(0xf5ec, 43);
        TASK_DRIFT(0xf5f3, -0xc3, -0x10);
        SLEEP(0xf5fa, 31);
        TASK_DRIFT(0xf601, 0, 0);
        LdyDp(cpu, 0xf608, DP_TASK);
        SetAbsY(cpu, 0xf60a, TASK_DELAY, 0x7fff);
        SetTaskResumeHere(cpu, 0xf610, IntroShadowCourse2P2);
        return Rtl(cpu, 0xf61c);
    }
    /* Second Kirby: three bounces, then he looks around. */
    TASK_PLACE(0xf61d, 0x98, 0x89);
    SLEEP(0xf624, 55);
    TASK_DRIFT(0xf62b, 0x60, -0x40);
    SLEEP(0xf632, 59);
    TASK_DRIFT(0xf639, -0x148, -0xf0);
    SLEEP(0xf640, 27);
    TASK_DRIFT(0xf647, 0x70, 0x70);
    SLEEP(0xf64e, 43);
    TASK_DRIFT(0xf655, 0, 0);
    SLEEP(0xf65c, 55);
    /* The curve through two foes. */
    TASK_MOVE(0xf663, 0x58, 0x190, 2, -2);
    SLEEP(0xf66c, 67);
    TASK_HALT(0xf673);
    SLEEP(0xf676, 71);
    /* The roll into the cup, where the shadow ends. */
    TASK_MOVE(0xf67d, 0xfa, 0, 2, -9);
    SLEEP(0xf686, 27);
    LdyDp(cpu, 0xf68d, DP_TASK);
    return JmlBody(cpu, 0xf68f, KdcHleTaskFree);
    }
}

/* $86:F693: Y = shadow. The path of both shadows in the two-player scene of course 1 (COURSE
 * 16). */
static RecompReturn IntroShadowCourse2P1(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbsY(cpu, 0xf693, WHICH_KIRBY);
    if (!Beq(cpu, 0xf696)) {
        JmpAbs(cpu, 0xf698);
    } else {
        /* First Kirby: the fireball crosses to the left. */
        TASK_PLACE(0xf69b, 0xf8, 0x83);
        SHOW_FRAME(0xf6a2, 0xff, 133);
        TASK_DRIFT(0xf6a7, -0x200, 0);
        SetAbsY(cpu, 0xf6ae, TASK_ANIMATION, 0);
        SLEEP(0xf6b4, 130);
        TASK_DRIFT(0xf6bb, 0, 0);
        SHOW_FRAME(0xf6c2, 0xff, 143);
        /* It comes back from the left and stops at the foe. */
        TASK_PLACE(0xf6c7, 0xfff8, 0x6f);
        TASK_DRIFT(0xf6ce, 0x200, 0);
        SetAbsY(cpu, 0xf6d5, TASK_ANIMATION, 0);
        SLEEP(0xf6db, 59);
        TASK_DRIFT(0xf6e2, 0, 0);
        TASK_MOVE(0xf6e9, 0, 0, 2, -8);
        SLEEP(0xf6f2, 0);
        LdaAbsY(cpu, 0xf6f9, TASK_SCREEN_Y);
        AddImm(cpu, 0xf6fc, 8);
        StaAbsY(cpu, 0xf700, TASK_SCREEN_Y);
        SLEEP(0xf703, 26);
        TASK_HALT(0xf70a);
        SLEEP(0xf70d, 231);
        /* Two bounces backwards. */
        TASK_DRIFT(0xf714, 0, -0x20);
        SLEEP(0xf71b, 47);
        TASK_DRIFT(0xf722, -0x16a, 0xa2);
        SLEEP(0xf729, 47);
        TASK_DRIFT(0xf730, 0, 0);
        LdyDp(cpu, 0xf737, DP_TASK);
        SetAbsY(cpu, 0xf739, TASK_DELAY, 0x7fff);
        SetTaskResumeHere(cpu, 0xf73f, IntroShadowCourse2P1);
        return Rtl(cpu, 0xf74b);
    }
    /* Second Kirby: he rolls in from the left. */
    TASK_PLACE(0xf74c, 0, 0x8a);
    TASK_MOVE(0xf753, 0, 0, 3, -7);
    SLEEP(0xf75c, 111);
    TASK_HALT(0xf763);
    SLEEP(0xf766, 63);
    /* Three bounces, each shorter. */
    TASK_DRIFT(0xf76d, -0x64, -0x38);
    SLEEP(0xf774, 55);
    TASK_DRIFT(0xf77b, 0, 0);
    SLEEP(0xf782, 5);
    TASK_DRIFT(0xf789, -0x64, -0x24);
    SLEEP(0xf790, 27);
    TASK_DRIFT(0xf797, 0, 0);
    SLEEP(0xf79e, 5);
    TASK_DRIFT(0xf7a5, -0x64, -0x10);
    SLEEP(0xf7ac, 11);
    TASK_DRIFT(0xf7b3, 0, 0);
    SLEEP(0xf7ba, 1);
    /* Two short rolls. */
    TASK_MOVE(0xf7c1, 0x6c, 0, 1, -0xc);
    SLEEP(0xf7ca, 23);
    TASK_HALT(0xf7d1);
    SLEEP(0xf7d4, 27);
    TASK_MOVE(0xf7db, 0x80, 0, 2, -8);
    SLEEP(0xf7e4, 23);
    TASK_HALT(0xf7eb);
    SLEEP(0xf7ee, 75);
    /* The same bounces to the right. */
    TASK_DRIFT(0xf7f5, 0xb6, 0x16);
    SLEEP(0xf7fc, 55);
    TASK_DRIFT(0xf803, 0, 0);
    SLEEP(0xf80a, 5);
    LdaAbsY(cpu, 0xf811, TASK_SCREEN_Y);
    SubImm(cpu, 0xf814, 1);
    StaAbsY(cpu, 0xf818, TASK_SCREEN_Y);
    TASK_DRIFT(0xf81b, 0x60, -6);
    SLEEP(0xf822, 27);
    TASK_DRIFT(0xf829, 0, 0);
    SLEEP(0xf830, 5);
    TASK_DRIFT(0xf837, 0x49, 0);
    SLEEP(0xf83e, 11);
    TASK_DRIFT(0xf845, 0, 0);
    SLEEP(0xf84c, 1);
    /* A roll, a jump and the attack as a needle ball. */
    TASK_MOVE(0xf853, 0, 0, 1, -0xc);
    SLEEP(0xf85c, 21);
    TASK_HALT(0xf863);
    SLEEP(0xf866, 55);
    TASK_DRIFT(0xf86d, 0x48, 0);
    SLEEP(0xf874, 31);
    TASK_DRIFT(0xf87b, 0, 0);
    SLEEP(0xf882, 47);
    TASK_DRIFT(0xf889, 0x48, -0x10);
    SLEEP(0xf890, 32);
    TASK_DRIFT(0xf897, 0, 0);
    LdyDp(cpu, 0xf89e, DP_TASK);
    SetAbsY(cpu, 0xf8a0, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xf8a6, IntroShadowCourse2P1);
    return Rtl(cpu, 0xf8b2);
    }
}

/* $86:F8B3: Task type $C8, and the shadow script of solo courses 1, 7 and 8: a shadow that
 * keeps its height and copies the X of KIRBY_TASK, until that task sets its own word
 * SHADOW_ENDS. WHICH_KIRBY selects the shape. */
static RecompReturn IntroDropShadowTask(CpuState *cpu) {
    enum { SHADOW_ENDS = TASK_WORD_A };
    GUEST_RESUMABLE {
    GUEST_CALL(JslBody(cpu, 0xf8b3, TaskMotionClear));
    SetTaskDraw(cpu, 0xf8b7, AT(TaskMotionDrawScreen));
    SetAbsY(cpu, 0xf8c3, TASK_SPRITE_BUCKET, 4);
    SetAbsY(cpu, 0xf8c9, TASK_LAYOUTS, LAYOUTS_SHADOW);
    /* The second Kirby has his own shape. */
    LdaAbsY(cpu, 0xf8cf, WHICH_KIRBY);
    if (!Beq(cpu, 0xf8d2)) SetAbsY(cpu, 0xf8d4, TASK_LAYOUTS, LAYOUTS_SHADOW_2);
    SetAbsY(cpu, 0xf8da, TASK_ANIMATION, 0);
    /* Only the horizontal place follows. */
    LdxAbsY(cpu, 0xf8e0, KIRBY_TASK);
    do {
        LdaAbsX(cpu, 0xf8e3, TASK_SCREEN_X);
        StaAbsY(cpu, 0xf8e6, TASK_SCREEN_X);
        SLEEP(0xf8e9, 0);
        LdxAbsY(cpu, 0xf8f0, KIRBY_TASK);
        LdaAbsX(cpu, 0xf8f3, SHADOW_ENDS);
    } while (Beq(cpu, 0xf8f6));
    LdyDp(cpu, 0xf8f8, DP_TASK);
    return JmlBody(cpu, 0xf8fa, KdcHleTaskFree);
    }
}

/* $86:F93E: Y = shadow. The path of the shadow in the solo scene of course 3. */
static RecompReturn IntroShadowSolo3(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* He walks in from the right. */
    SetAbsY(cpu, 0xf93e, TASK_SCREEN_X, 0xc8);
    Tyx(cpu, 0xf944);
    StzAbsX(cpu, 0xf945, TASK_SCREEN_X_FRACTION);
    SLEEP(0xf948, 15);
    TASK_MOVE(0xf94f, 0x74, 0, 1, 0);
    SLEEP(0xf958, 71);
    TASK_HALT(0xf95f);
    SLEEP(0xf962, 31);
    /* A step back. */
    TASK_MOVE(0xf969, 0xf4, 0, 1, 0);
    SLEEP(0xf972, 11);
    TASK_HALT(0xf979);
    SLEEP(0xf97c, 75);
    LdaAbsY(cpu, 0xf983, TASK_SCREEN_Y);
    SubImm(cpu, 0xf986, 1);
    StaAbsY(cpu, 0xf98a, TASK_SCREEN_Y);
    /* The short run, then the wait while he watches. */
    TASK_MOVE(0xf98d, 0xf4, 0, 2, 0);
    SLEEP(0xf996, 29);
    TASK_HALT(0xf99d);
    SLEEP(0xf9a0, 231);
    /* The last jump. */
    TASK_MOVE(0xf9a7, 0x50, 0x140, 2, 0);
    SLEEP(0xf9b0, 75);
    TASK_HALT(0xf9b7);
    LdyDp(cpu, 0xf9ba, DP_TASK);
    SetAbsY(cpu, 0xf9bc, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xf9c2, IntroShadowSolo3);
    return Rtl(cpu, 0xf9ce);
    }
}

/* $86:F9CF: Y = shadow. The path of the shadow in the solo scene of course 6, where Kirby
 * crosses as a fireball. */
static RecompReturn IntroShadowSolo6(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The bounces before he takes the ability. */
    TASK_PLACE(0xf9cf, 0x100, 0x7e);
    TASK_DRIFT(0xf9d6, -0x200, 0);
    SLEEP(0xf9dd, 27);
    TASK_DRIFT(0xf9e4, 0, 0);
    SLEEP(0xf9eb, 5);
    TASK_DRIFT(0xf9f2, -0x80, 0);
    SLEEP(0xf9f9, 3);
    TASK_DRIFT(0xfa00, 0, 0);
    SLEEP(0xfa07, 47);
    /* The fireball crosses to the left. */
    TASK_DRIFT(0xfa0e, -0x300, 0);
    SLEEP(0xfa15, 65);
    TASK_DRIFT(0xfa1c, 0, 0);
    SLEEP(0xfa23, 31);
    /* It comes back from the left. */
    TASK_PLACE(0xfa2a, 0xfff8, 0x59);
    TASK_DRIFT(0xfa31, 0x300, 0);
    SLEEP(0xfa38, 59);
    /* Two bounces, then the jump that ends the scene. */
    TASK_DRIFT(0xfa3f, -0xac, 0);
    SLEEP(0xfa46, 51);
    TASK_DRIFT(0xfa4d, 0, 0);
    SLEEP(0xfa54, 5);
    TASK_DRIFT(0xfa5b, -0xf0, 0);
    SLEEP(0xfa62, 39);
    TASK_DRIFT(0xfa69, 0, 0);
    SLEEP(0xfa70, 5);
    TASK_DRIFT(0xfa77, -0xd0, 0);
    SLEEP(0xfa7e, 9);
    TASK_DRIFT(0xfa85, 0, 0);
    TASK_MOVE_PULLED(0xfa8c, 0x80, 0, 1, -8, 0, 0);
    SLEEP(0xfa98, 29);
    TASK_HALT(0xfa9f);
    TASK_DRIFT(0xfaa2, 0, 0);
    SLEEP(0xfaa9, 173);
    LdyDp(cpu, 0xfab0, DP_TASK);
    SetAbsY(cpu, 0xfab2, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xfab8, IntroShadowSolo6);
    return Rtl(cpu, 0xfac4);
    }
}

/* $86:FAC5: Y = shadow. The path of the shadow in the solo scene of course 2. */
static RecompReturn IntroShadowSolo2(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Two bounces before the ability. */
    SetAbsY(cpu, 0xfac5, TASK_SCREEN_X, 0xd0);
    Tyx(cpu, 0xfacb);
    StzAbsX(cpu, 0xfacc, TASK_SCREEN_X_FRACTION);
    TASK_DRIFT(0xfacf, -0x130, -0xd0);
    SLEEP(0xfad6, 43);
    TASK_DRIFT(0xfadd, 0, 0);
    SLEEP(0xfae4, 4);
    TASK_DRIFT(0xfaeb, -0x20, -0x10);
    SLEEP(0xfaf2, 11);
    TASK_DRIFT(0xfaf9, 0, 0);
    SLEEP(0xfb00, 59);
    /* The first bounce with the spark. */
    TASK_DRIFT(0xfb07, -0x30, -0x58);
    SLEEP(0xfb0e, 31);
    for (;;) {
        /* Four equal bounces while the screen scrolls. */
        TASK_DRIFT(0xfb15, 0, 0);
        SLEEP(0xfb1c, 5);
        TASK_DRIFT(0xfb23, -0x1a, -0xe);
        SLEEP(0xfb2a, 31);
        LdaAbsY(cpu, 0xfb31, TASK_LOOPS_A);
        if (!Bne(cpu, 0xfb34)) SetAbsY(cpu, 0xfb36, TASK_LOOPS_A, 4);
        DecTask(cpu, 0xfb3c, TASK_LOOPS_A);
        if (Beq(cpu, 0xfb40)) break;
        JmpAbs(cpu, 0xfb42);
    }
    TASK_DRIFT(0xfb45, 0, 0);
    SLEEP(0xfb4c, 5);
    TASK_DRIFT(0xfb53, -0x28, -0x10);
    SLEEP(0xfb5a, 31);
    TASK_DRIFT(0xfb61, 0, 0);
    SLEEP(0xfb68, 5);
    TASK_DRIFT(0xfb6f, -0x40, 0x20);
    SLEEP(0xfb76, 31);
    /* He falls off and bounces once more. */
    TASK_DRIFT(0xfb7d, 0x138, 0x198);
    SLEEP(0xfb84, 21);
    TASK_DRIFT(0xfb8b, 0, 0);
    SLEEP(0xfb92, 5);
    TASK_DRIFT(0xfb99, 0xb8, 0x40);
    SLEEP(0xfba0, 35);
    TASK_DRIFT(0xfba7, 0, 0);
    LdyDp(cpu, 0xfbae, DP_TASK);
    SetAbsY(cpu, 0xfbb0, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xfbb6, IntroShadowSolo2);
    return Rtl(cpu, 0xfbc2);
    }
}

/* $86:FBC3: Y = shadow. Solo course 4: stay one pixel under Kirby, and six pixels under him
 * once he sets KIRBY_IS_DIZZY. */
static RecompReturn IntroShadowSolo4(CpuState *cpu) {
    enum { PIXELS_BELOW = TASK_WORD_A, KIRBY_IS_DIZZY = TASK_WORD_H };
    GUEST_RESUMABLE {
    /* One pixel under Kirby while he is a tornado. */
    SetAbsY(cpu, 0xfbc3, PIXELS_BELOW, 1);
    SetTaskUpdate(cpu, 0xfbc9, AT(IntroShadowFollow));
    do {
        SLEEP(0xfbd5, 0);
        LdxAbsY(cpu, 0xfbdc, KIRBY_TASK);
        LdaAbsX(cpu, 0xfbdf, KIRBY_IS_DIZZY);
    } while (Beq(cpu, 0xfbe2));
    /* He now draws six pixels higher, so go lower. */
    SetAbsY(cpu, 0xfbe4, PIXELS_BELOW, 6);
    LdyDp(cpu, 0xfbea, DP_TASK);
    SetAbsY(cpu, 0xfbec, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xfbf2, IntroShadowSolo4);
    return Rtl(cpu, 0xfbfe);
    }
}

/* $86:FBFF: Y = shadow. Solo course 5: follow Kirby while he hops, then take the path of his
 * last three bounces. */
static RecompReturn IntroShadowSolo5(CpuState *cpu) {
    enum { PIXELS_BELOW = TASK_WORD_A };
    GUEST_RESUMABLE {
    /* Follow him through the hops. */
    SetAbsY(cpu, 0xfbff, PIXELS_BELOW, 1);
    SetTaskUpdate(cpu, 0xfc05, AT(IntroShadowFollow));
    SLEEP(0xfc11, 67);
    SLEEP(0xfc18, 199);
    /* From here his height no longer shows the ground. */
    SetAbsY(cpu, 0xfc1f, TASK_CALLBACK_PC, 0);
    SLEEP(0xfc25, 71);
    TASK_DRIFT(0xfc2c, 0, 0);
    SLEEP(0xfc33, 7);
    TASK_DRIFT(0xfc3a, 0x1e0, 0x180);
    SLEEP(0xfc41, 29);
    TASK_DRIFT(0xfc48, -0x40, -0x140);
    SLEEP(0xfc4f, 31);
    TASK_DRIFT(0xfc56, -0xc0, 0xf8);
    SLEEP(0xfc5d, 45);
    TASK_DRIFT(0xfc64, 0, 0);
    LdyDp(cpu, 0xfc6b, DP_TASK);
    SetAbsY(cpu, 0xfc6d, TASK_DELAY, 0x7fff);
    SetTaskResumeHere(cpu, 0xfc73, IntroShadowSolo5);
    return Rtl(cpu, 0xfc7f);
    }
}

/* $86:FC80: Y = shadow, an update routine. Copies the place of KIRBY_TASK, PIXELS_BELOW
 * lower. */
static RecompReturn IntroShadowFollow(CpuState *cpu) {
    enum { PIXELS_BELOW = TASK_WORD_A };
    LdaAbsY(cpu, 0xfc80, KIRBY_TASK);
    Tax(cpu, 0xfc83);
    LdaAbsX(cpu, 0xfc84, TASK_SCREEN_Y);
    AddAbsY(cpu, 0xfc87, PIXELS_BELOW);
    StaAbsY(cpu, 0xfc8b, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xfc8e, TASK_SCREEN_X);
    StaAbsY(cpu, 0xfc91, TASK_SCREEN_X);
    return Rtl(cpu, 0xfc94);
}

/* $86:FC98: Builds the title, the foes and the actors of COURSE, fades in and runs the scene
 * until it says it is done or the player presses a button. Then fades out. The scene must be
 * loaded ($86:FD00). */
static RecompReturn CourseIntroRun(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The title and the foes of this course. */
    GUEST_CALL(JsrBody(cpu, 0xfc98, CourseIntroTitle));
    LdxAbs(cpu, 0xfc9b, COURSE_WORD);
    LdaLongX(cpu, 0xfc9e, FOE_LISTS);
    LdyImm(cpu, 0xfca2, BANK_OF(CourseIntroRun));
    GUEST_CALL(JslBody(cpu, 0xfca5, IntroFoesBuild));
    /* No last foe yet. */
    SetAbs(cpu, 0xfca9, LAST_FOE_TASK, 0xffff);
    SetAbs(cpu, 0xfcaf, FOE_STAR_PRIORITY, 2);
    /* The fixed picture and the first Kirby; he starts the other actors. */
    GUEST_CALL(CreateTask(cpu, 0xfcb5, TASK_INTRO_PICTURE));
    LdaImm(cpu, 0xfcbc, TASK_INTRO_KIRBY);
    GUEST_CALL(JslGuest(cpu, 0xfcbf, AT(KdcHleTaskCreateScreen)));
    SetAbs(cpu, 0xfcc3, FADE_REQUEST, FADE_IN);
    /* Music, cup pictures, fade in. */
    GUEST_CALL(PlayMusic(cpu, 0xfcc9, 0x93));
    LdaImm(cpu, 0xfcd0, 0);
    JSL_AWAY(0xfcd3, AT(BackdropDecodeStart));
    LdaImm(cpu, 0xfcd7, 0x1e);
    JSL_AWAY(0xfcda, AT(MenuWaitFrames));
    do {
        /* Run until the scene is done or a button is pressed. */
        LdaAbs(cpu, 0xfcde, INTRO_DONE);
        if (Bne(cpu, 0xfce1)) break;
        JSL_AWAY(0xfce3, AT(KdcFlowFrameStep));
        LdaAbs(cpu, 0xfce7, PAD_PRESSED);
        AndImm(cpu, 0xfcea, INTRO_SKIP_BUTTONS);
    } while (Beq(cpu, 0xfced));
    /* Fade out and clean up. */
    JSL_AWAY(0xfcef, AT(ScreenFadeOut));
    SetAbs(cpu, 0xfcf3, LAYOUT_PRIORITY, 3);
    StzAbs(cpu, 0xfcf9, INTRO_DONE);
    StzAbs(cpu, 0xfcfc, INTRO_RUNNING);
    return Rtl(cpu, 0xfcff);
    }
}

/* $86:FD00: Loads scenery, tiles, colors and screen settings of the introduction. Marks it
 * as running. For the last course of a set it also loads the pictures of King Dedede. */
static RecompReturn CourseIntroLoad(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Start from an empty scene. */
    GUEST_CALL(JslBody(cpu, 0xfd00, SceneReset));
    /* Scenery and tiles that every introduction uses. */
    LdaImm(cpu, 0xfd04, 0xb);
    GUEST_CALL(JslBody(cpu, 0xfd07, DisplayLayoutLoad));
    LdaImm(cpu, 0xfd0b, 0);
    JSL_AWAY(0xfd0e, AT(ReloadScenery));
    LdaImm(cpu, 0xfd12, 0);
    JSL_AWAY(0xfd15, AT(PaletteLoad));
    LdaImm(cpu, 0xfd19, 0);
    JSL_AWAY(0xfd1c, AT(GraphicsLoad));
    /* The pictures of the actors. */
    LdaImm(cpu, 0xfd20, INTRO_TILES_BANK);
    LdxImm(cpu, 0xfd23, INTRO_TILES);
    JSL_AWAY(0xfd26, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xfd2a, TILES_UPLOAD));
    /* The background and its map. */
    LdaImm(cpu, 0xfd31, BACKGROUND_MAPS_BANK);
    LdxImm(cpu, 0xfd34, BACKGROUND_MAPS);
    JSL_AWAY(0xfd37, AT(GraphicsDecode));
    GUEST_CALL(QueueUpload(cpu, 0xfd3b, MAPS_UPLOAD));
    /* The scene of the fourth two-player course scrolls: its front map is twice as large. */
    LdaImm(cpu, 0xfd42, FRONT_MAP_UPLOAD);
    LdxAbs(cpu, 0xfd45, COURSE);
    CpxImm(cpu, 0xfd48, FOURTH_TWO_PLAYER_EXTRA);
    if (!Beq(cpu, 0xfd4b)) {
        CpxImm(cpu, 0xfd4d, FOURTH_TWO_PLAYER_COURSE);
        if (Bne(cpu, 0xfd50)) goto upload_front_map;
    }
    LdaImm(cpu, 0xfd52, FRONT_MAP_LARGE_UPLOAD);
upload_front_map:
    GUEST_CALL(JslGuest(cpu, 0xfd55, AT(KdcHleUploadListQueue)));
    /* The introduction is running and not done. */
    LdaImm(cpu, 0xfd59, 0);
    JSL_AWAY(0xfd5c, AT(CourseSkyPaletteLoad));
    IncAbs(cpu, 0xfd60, INTRO_RUNNING);
    StzAbs(cpu, 0xfd63, INTRO_DONE);
    /* The eighth course of a set shows King Dedede. */
    LdaAbs(cpu, 0xfd66, COURSE);
    AndImm(cpu, 0xfd69, 7);
    CmpImm(cpu, 0xfd6c, COURSE_WITH_DEDEDE);
    if (!Bne(cpu, 0xfd6f)) {
        LdaImm(cpu, 0xfd71, 1);
        JSL_AWAY(0xfd74, AT(BattleBossGraphicsDecode));
    }
    /* All four picture layers and sprites, no color math. */
    Sep(cpu, 0xfd78, 0x20);
    LdaImm(cpu, 0xfd7a, 0x17);
    StaLong(cpu, 0xfd7c, TM);
    LdaImm(cpu, 0xfd80, 2);
    StaLong(cpu, 0xfd82, CGADSUB);
    LdaImm(cpu, 0xfd86, 0);
    StaLong(cpu, 0xfd88, CGADSUB);
    LdaImm(cpu, 0xfd8c, 0xe0);
    StaLong(cpu, 0xfd8e, COLDATA);
    Rep(cpu, 0xfd92, 0x20);
    /* The effects that every scene uses. */
    GUEST_CALL(QueueUpload(cpu, 0xfd94, EFFECTS_UPLOAD));
    return Rts(cpu, 0xfd9b);
    }
}

/* $86:FDFB: Solo courses only: puts the name of the course together from the letter tiles in
 * LETTERS and uploads it. Extra courses get one more word in front. */
static RecompReturn CourseIntroTitle(CpuState *cpu) {
    /* Two-player courses have no title. */
    LdaAbs(cpu, 0xfdfb, TWO_PLAYER);
    if (!Beq(cpu, 0xfdfe)) return Rts(cpu, 0xfe00);
    /* Clear the title. */
    LdxImm(cpu, 0xfe01, 0x38);
    do {
        StzAbsX(cpu, 0xfe04, TITLE);
        Dex(cpu, 0xfe07);
        Dex(cpu, 0xfe08);
    } while (Bpl(cpu, 0xfe09));
    LdxImm(cpu, 0xfe0b, 0x20);
    LdyImm(cpu, 0xfe0e, 6);
    /* Extra courses have one more word. */
    LdaAbs(cpu, 0xfe11, EXTRA_COURSES);
    if (!Beq(cpu, 0xfe14)) {
        LdaImm(cpu, 0xfe16, 5);
        LdxImm(cpu, 0xfe19, 0x40);
        LdyImm(cpu, 0xfe1c, 0);
        GUEST_CALL(JsrBody(cpu, 0xfe1f, CourseIntroTitleWord));
    }
    /* The word for course, then the number. */
    LdaImm(cpu, 0xfe22, 6);
    LdxImm(cpu, 0xfe25, 0x20);
    GUEST_CALL(JsrBody(cpu, 0xfe28, CourseIntroTitleWord));
    LdaAbs(cpu, 0xfe2b, COURSE);
    AndImm(cpu, 0xfe2e, 7);
    AslA(cpu, 0xfe31);
    Tax(cpu, 0xfe32);
    LdaImm(cpu, 0xfe33, 1);
    GUEST_CALL(JsrBody(cpu, 0xfe36, CourseIntroTitleWord));
    GUEST_CALL(QueueUpload(cpu, 0xfe39, TITLE_UPLOAD));
    return Rts(cpu, 0xfe40);
}

/* $86:FE41: A = letters to copy, X = offset of the first in LETTERS, Y = offset
 * in the title. Copies the two rows of a word and a blank. Returns Y after it. */
static RecompReturn CourseIntroTitleWord(CpuState *cpu) {
    do {
        /* The upper and the lower half of the letter. */
        Pha(cpu, 0xfe41);
        LdaLongX(cpu, 0xfe42, LETTERS);
        StaAbsY(cpu, 0xfe46, TITLE);
        LdaLongX(cpu, 0xfe49, LETTERS_LOWER);
        StaAbsY(cpu, 0xfe4d, TITLE_LOWER);
        Inx(cpu, 0xfe50);
        Inx(cpu, 0xfe51);
        Iny(cpu, 0xfe52);
        Iny(cpu, 0xfe53);
        Pla(cpu, 0xfe54);
        DecA(cpu, 0xfe55);
    } while (Bne(cpu, 0xfe56));
    /* A blank after the word. */
    SetAbsY(cpu, 0xfe58, TITLE, 0);
    StaAbsY(cpu, 0xfe5e, TITLE_LOWER);
    Iny(cpu, 0xfe61);
    Iny(cpu, 0xfe62);
    return Rts(cpu, 0xfe63);
}

const KdcRoutine kdc_course_intro_routines[] = {
    { 0x868000, 0, 0, RegionErrorShow, RESUMES(0x801b) },
    { 0x86f16d, 0, 0, IntroShadowTask, NULL },
    { 0x86f1f7, 3, 0, IntroShadowCourse2P3, RESUMES(0xf20d, 0xf21d, 0xf22d, 0xf23b, 0xf249, 0xf259,
        0xf270, 0xf27e, 0xf28c, 0xf29a, 0xf2aa, 0xf2c1, 0xf2cf, 0xf2e3, 0xf2f3, 0xf30a, 0xf318,
        0xf326, 0xf334, 0xf34b, 0xf361, 0xf37c, 0xf390, 0xf3ab, 0xf3b9, 0xf3c7, 0xf3d5, 0xf3e3) },
    { 0x86f3ff, 3, 0, IntroShadowCourse2P4, RESUMES(0xf421, 0xf431, 0xf441, 0xf448, 0xf44f, 0xf45d,
        0xf493, 0xf4a3, 0xf4ad, 0xf4bb, 0xf4c9, 0xf4d7, 0xf4e4, 0xf4f2, 0xf500, 0xf50d, 0xf51b,
        0xf529) },
    { 0x86f545, 3, 0, IntroShadowCourse2P2, RESUMES(0xf55b, 0xf56b, 0xf575, 0xf585, 0xf595, 0xf59f,
        0xf5ad, 0xf5bb, 0xf5c9, 0xf5d7, 0xf5e5, 0xf5f3, 0xf601, 0xf62b, 0xf639, 0xf647, 0xf655,
        0xf663, 0xf673, 0xf67d, 0xf68d) },
    { 0x86f693, 3, 0, IntroShadowCourse2P1, RESUMES(0xf6a7, 0xf6bb, 0xf6c7, 0xf6e2, 0xf6f9, 0xf70a,
        0xf714, 0xf722, 0xf730, 0xf763, 0xf76d, 0xf77b, 0xf789, 0xf797, 0xf7a5, 0xf7b3, 0xf7c1,
        0xf7d1, 0xf7db, 0xf7eb, 0xf7f5, 0xf803, 0xf811, 0xf829, 0xf837, 0xf845, 0xf853, 0xf863,
        0xf86d, 0xf87b, 0xf889, 0xf897) },
    { 0x86f8b3, 3, 0, IntroDropShadowTask, RESUMES(0xf8f0) },
    { 0x86f93e, 3, 0, IntroShadowSolo3, RESUMES(0xf94f, 0xf95f, 0xf969, 0xf979, 0xf983, 0xf99d,
        0xf9a7, 0xf9b7) },
    { 0x86f9cf, 3, 0, IntroShadowSolo6, RESUMES(0xf9e4, 0xf9f2, 0xfa00, 0xfa0e, 0xfa1c, 0xfa2a,
        0xfa3f, 0xfa4d, 0xfa5b, 0xfa69, 0xfa77, 0xfa85, 0xfa9f, 0xfab0) },
    { 0x86fac5, 3, 0, IntroShadowSolo2, RESUMES(0xfadd, 0xfaeb, 0xfaf9, 0xfb07, 0xfb15, 0xfb23,
        0xfb31, 0xfb53, 0xfb61, 0xfb6f, 0xfb7d, 0xfb8b, 0xfb99, 0xfba7) },
    { 0x86fbc3, 3, 0, IntroShadowSolo4, RESUMES(0xfbdc) },
    { 0x86fbff, 3, 0, IntroShadowSolo5, RESUMES(0xfc18, 0xfc1f, 0xfc2c, 0xfc3a, 0xfc48, 0xfc56,
        0xfc64) },
    { 0x86fc80, 3, 0, IntroShadowFollow, NULL },
    { 0x86fc98, 3, 0, CourseIntroRun, RESUMES(0xfcd7, 0xfcde, 0xfce7, 0xfcf3) },
    { 0x86fd00, 2, 0, CourseIntroLoad, RESUMES(0xfd12, 0xfd19, 0xfd20, 0xfd2a, 0xfd3b, 0xfd60,
        0xfd78) },
    { 0x86fdfb, 2, 0, CourseIntroTitle, NULL },
    { 0x86fe41, 2, 0, CourseIntroTitleWord, NULL },
};
const unsigned kdc_course_intro_routine_count =
    sizeof(kdc_course_intro_routines) / sizeof(kdc_course_intro_routines[0]);

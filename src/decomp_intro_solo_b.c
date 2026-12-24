/* Kirby in the introductions of solo courses 1, 2, 5 and 6: $86:A539-$86:BEDE.
 *
 * The other four solo scenes, the start of the abilities that all scenes use, and the Kirby
 * who comes out of the cup on a star.
 *
 * docs/course-introduction.md. */
#include "decomp_course_scenes.h"
#include "decomp_scene_memory.h"
#include "decomp_scene_ops.h"

enum {
    /* Memory and tables. */
    BALL_SPRITE_X = 0x091e, BALL_SPRITE_Y = 0x093e, TASK_WORD_B = 0x531c, TASK_WORD_A = 0x539c,
    TASK_WORD_C = 0x541c, TASK_WORD_D = 0x549c, TASK_WORD_H = 0x551c, TASK_WORD_E = 0x561c,
    TASK_LAYOUTS = 0x5e1c, TASK_LOOPS = 0x631c, TASK_LOOPS_A = 0x639c, TASK_RETURN_PC = 0x641c,
    TASK_RETURN_BANK = 0x649c, ROLL_DUST_COUNT = 0x6940, FOE_OBJECTS = 0x69de, CUP_OPEN = 0x6a02,
    INTRO_DONE = 0xeced,

    /* Values. */
    TASK_ABILITY_STAR = 0x15, TASK_JUMP_STAR = 0x23, TASK_SPARK_A = 0x24, TASK_SPARK_B = 0x25,
    TASK_ROLL_DUST = 0x30, TASK_INTRO_DROP_SHADOW = 0xc8, TASK_INTRO_SPARKS = 0xc9,
    TASK_INTRO_SCROLLER = 0xca, TASK_INTRO_KRACKO = 0xcb, TASK_INTRO_TURNING_GORDO = 0xcd,
    TASK_INTRO_WHISPY = 0xce, TASK_INTRO_DIZZY_STARS = 0xcf, TASK_INTRO_GORDO = 0xd0,
    TASK_INTRO_PARASOL_CLOSES = 0xd1, TASK_INTRO_FLAME = 0xd6,
};

static RecompReturn IntroHighJumpStart(CpuState *cpu);
static RecompReturn IntroSparkStart(CpuState *cpu);

/* $86:A539: Y = Kirby. Solo course 1: Kirby bounces in, takes the high jump, hits the foe
 * from above, takes the parasol and floats to the ground. */
static RecompReturn IntroSolo1Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Whispy Woods stands behind and will be blown away. */
    LdaImm(cpu, 0xa539, TASK_INTRO_WHISPY);
    GUEST_CALL(JslGuest(cpu, 0xa53c, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xa540, TASK_X, 0x38);
    SetAbsY(cpu, 0xa546, TASK_Y, 0x88);
    SetAbsY(cpu, 0xa54c, TASK_WORD_A, 4);
    SetAbsY(cpu, 0xa552, TASK_WORD_C, 0x124);
    SetAbsY(cpu, 0xa558, TASK_LAYOUTS, 0xcc1d);
    LdyDp(cpu, 0xa55e, DP_TASK);
    /* Kirby comes in from the right in a high arc. */
    TASK_PLACE(0xa560, 0xf8, 0x58);
    TASK_MOVE_PULLED(0xa567, 0x60, 0, 2, 0, 0xc0, 0x1f);
    GUEST_CALL(QueueUpload(cpu, 0xa573, 0xbf37));
    LdyDp(cpu, 0xa57a, DP_TASK);
    SetAbsY(cpu, 0xa57c, TASK_ANIMATION, 0);
    SLEEP(0xa582, 43);
    /* Squashed for a moment at each bounce. */
    TASK_HALT(0xa589);
    GUEST_CALL(QueueUpload(cpu, 0xa58c, 0xbf40));
    SLEEP(0xa593, 4);
    GUEST_CALL(QueueUpload(cpu, 0xa59a, 0xbf37));
    SLEEP(0xa5a1, 0);
    /* Two more bounces to the left. */
    TASK_MOVE_PULLED(0xa5a8, 0x46, 0, 3, 0, 0xc0, 0x1b);
    GUEST_CALL(QueueUpload(cpu, 0xa5b4, 0xbf37));
    LdyDp(cpu, 0xa5bb, DP_TASK);
    SLEEP(0xa5bd, 59);
    TASK_HALT(0xa5c4);
    GUEST_CALL(QueueUpload(cpu, 0xa5c7, 0xbf40));
    SLEEP(0xa5ce, 4);
    GUEST_CALL(QueueUpload(cpu, 0xa5d5, 0xbf37));
    SLEEP(0xa5dc, 0);
    TASK_MOVE_PULLED(0xa5e3, 0x46, 0, 3, 0, 0xc0, 0x1a);
    GUEST_CALL(QueueUpload(cpu, 0xa5ef, 0xbf37));
    LdyDp(cpu, 0xa5f6, DP_TASK);
    SLEEP(0xa5f8, 51);
    TASK_HALT(0xa5ff);
    /* A star: he takes an ability, and his colors flash white. */
    LdaImm(cpu, 0xa602, 0);
    GUEST_CALL(JsrBody(cpu, 0xa605, IntroAbilityStart));
    SLEEP(0xa608, 3);
    GUEST_CALL(CopyPalette(cpu, 0xa60f, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xa61c, DP_TASK);
    SLEEP(0xa61e, 3);
    GUEST_CALL(CopyPalette(cpu, 0xa625, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xa632, DP_TASK);
    SLEEP(0xa634, 3);
    GUEST_CALL(CopyPalette(cpu, 0xa63b, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xa648, DP_TASK);
    SLEEP(0xa64a, 3);
    /* The round Kirby and the jumping one, in turn. */
    SetAbsY(cpu, 0xa651, TASK_ANIMATION, 7);
    GUEST_CALL(QueueUpload(cpu, 0xa657, 0xc06e));
    SLEEP(0xa65e, 3);
    SetAbsY(cpu, 0xa665, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xa66b, 0xbf37));
    SLEEP(0xa672, 3);
    SetAbsY(cpu, 0xa679, TASK_ANIMATION, 7);
    GUEST_CALL(QueueUpload(cpu, 0xa67f, 0xc06e));
    SLEEP(0xa686, 3);
    SetAbsY(cpu, 0xa68d, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xa693, 0xbf37));
    SLEEP(0xa69a, 3);
    SetAbsY(cpu, 0xa6a1, TASK_ANIMATION, 7);
    GUEST_CALL(QueueUpload(cpu, 0xa6a7, 0xc06e));
    SLEEP(0xa6ae, 3);
    /* More flashes until the colors are back. */
    GUEST_CALL(CopyPalette(cpu, 0xa6b5, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xa6c2, DP_TASK);
    SLEEP(0xa6c4, 3);
    GUEST_CALL(CopyPalette(cpu, 0xa6cb, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xa6d8, DP_TASK);
    SLEEP(0xa6da, 3);
    GUEST_CALL(CopyPalette(cpu, 0xa6e1, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xa6ee, DP_TASK);
    SLEEP(0xa6f0, 3);
    /* The stars of the high jump; the update routine tells them where he is. */
    GUEST_CALL(JsrBody(cpu, 0xa6f7, IntroHighJumpStart));
    SetTaskUpdate(cpu, 0xa6fa, 0x86b520);   /* IntroAbilityUpdate */
    /* The high jump, with a turn in the air. */
    TASK_MOVE_PULLED(0xa706, 0x4d, 0, 3, 0, 0xc0, 0x1c);
    SLEEP(0xa712, 23);
    GUEST_CALL(QueueUpload(cpu, 0xa719, 0xc07f));
    SLEEP(0xa720, 3);
    GUEST_CALL(QueueUpload(cpu, 0xa727, 0xc090));
    SLEEP(0xa72e, 3);
    GUEST_CALL(QueueUpload(cpu, 0xa735, 0xc0a1));
    SLEEP(0xa73c, 3);
    GUEST_CALL(QueueUpload(cpu, 0xa743, 0xc0b2));
    SLEEP(0xa74a, 3);
    GUEST_CALL(QueueUpload(cpu, 0xa751, 0xc0c3));
    LdyDp(cpu, 0xa758, DP_TASK);
    SLEEP(0xa75a, 21);
    /* He hits the foe from above; it becomes the cup. */
    TASK_HALT(0xa761);
    LdxAbs(cpu, 0xa764, FOE_OBJECTS);
    SetAbsX(cpu, 0xa767, TASK_WORD_E, 1);
    StaAbs(cpu, 0xa76d, CUP_OPEN);
    SetAbsY(cpu, 0xa770, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xa776, 0xbf40));
    SLEEP(0xa77d, 4);
    GUEST_CALL(QueueUpload(cpu, 0xa784, 0xbf37));
    SLEEP(0xa78b, 0);
    /* Thrown back up. */
    TASK_MOVE_PULLED(0xa792, 0x5c, 0, 3, 0, 0xc0, 0x17);
    GUEST_CALL(QueueUpload(cpu, 0xa79e, 0xbf37));
    LdyDp(cpu, 0xa7a5, DP_TASK);
    SLEEP(0xa7a7, 7);
    /* He is blown to the right, with a cloud of dust. */
    TASK_MOVE_PULLED(0xa7ae, 0x34, 0, 3, 0, 0xc0, 0x14);
    SetAbsY(cpu, 0xa7ba, TASK_CALLBACK_PC, 0);
    LdaImm(cpu, 0xa7c0, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xa7c3, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xa7c7, TASK_WORD_H, 0);
    StzAbs(cpu, 0xa7cd, ROLL_DUST_COUNT);
    LdxDp(cpu, 0xa7d0, DP_TASK);
    LdaAbsX(cpu, 0xa7d2, TASK_Y);
    SubImm(cpu, 0xa7d5, 6);
    StaAbsY(cpu, 0xa7d9, TASK_Y);
    LdaAbsX(cpu, 0xa7dc, TASK_X);
    SubImm(cpu, 0xa7df, 6);
    StaAbsY(cpu, 0xa7e3, TASK_X);
    Txy(cpu, 0xa7e6);
    SLEEP(0xa7e7, 5);
    SLEEP(0xa7ee, 47);
    /* In the air he takes the next ability. */
    TASK_HALT(0xa7f5);
    LdaImm(cpu, 0xa7f8, 0);
    GUEST_CALL(JsrBody(cpu, 0xa7fb, IntroAbilityStart));
    /* No more high jump; he holds a parasol that is drawn with him. */
    SetTaskUpdate(cpu, 0xa7fe, 0x80e974);   /* TaskMotionDrawScreen */
    SetTaskDraw(cpu, 0xa80a, 0x86aa48);   /* IntroParasolHeldDraw */
    GUEST_CALL(QueueUpload(cpu, 0xa816, 0xc17e));
    SLEEP(0xa81d, 3);
    /* Kirby and the parasol flash white. */
    GUEST_CALL(CopyPalette(cpu, 0xa824, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xa831, DP_TASK);
    SLEEP(0xa833, 3);
    GUEST_CALL(CopyPalette(cpu, 0xa83a, 0xa, 0xcc34, 0xa2));
    LdyDp(cpu, 0xa847, DP_TASK);
    GUEST_CALL(CopyPalette(cpu, 0xa849, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xa856, DP_TASK);
    SLEEP(0xa858, 3);
    GUEST_CALL(CopyPalette(cpu, 0xa85f, 0xa, 0xcc26, 0xa2));
    LdyDp(cpu, 0xa86c, DP_TASK);
    GUEST_CALL(CopyPalette(cpu, 0xa86e, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xa87b, DP_TASK);
    SLEEP(0xa87d, 3);
    /* Kirby with and without raised arms, in turn. */
    SetAbsY(cpu, 0xa884, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xa88a, 0xc1a2));
    LdyDp(cpu, 0xa891, DP_TASK);
    GUEST_CALL(QueueUpload(cpu, 0xa893, 0xc15c));
    SLEEP(0xa89a, 3);
    SetAbsY(cpu, 0xa8a1, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xa8a7, 0xc17e));
    LdyDp(cpu, 0xa8ae, DP_TASK);
    GUEST_CALL(QueueUpload(cpu, 0xa8b0, 0xbf37));
    SLEEP(0xa8b7, 3);
    SetAbsY(cpu, 0xa8be, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xa8c4, 0xc1a2));
    LdyDp(cpu, 0xa8cb, DP_TASK);
    GUEST_CALL(QueueUpload(cpu, 0xa8cd, 0xc15c));
    SLEEP(0xa8d4, 3);
    SetAbsY(cpu, 0xa8db, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xa8e1, 0xc17e));
    LdyDp(cpu, 0xa8e8, DP_TASK);
    GUEST_CALL(QueueUpload(cpu, 0xa8ea, 0xbf37));
    SLEEP(0xa8f1, 3);
    SetAbsY(cpu, 0xa8f8, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xa8fe, 0xc1a2));
    LdyDp(cpu, 0xa905, DP_TASK);
    GUEST_CALL(QueueUpload(cpu, 0xa907, 0xc15c));
    SLEEP(0xa90e, 3);
    /* More flashes until the colors are back. */
    GUEST_CALL(CopyPalette(cpu, 0xa915, 0xa, 0xcc34, 0xa2));
    LdyDp(cpu, 0xa922, DP_TASK);
    GUEST_CALL(CopyPalette(cpu, 0xa924, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xa931, DP_TASK);
    SLEEP(0xa933, 3);
    GUEST_CALL(CopyPalette(cpu, 0xa93a, 0xa, 0xcc26, 0xa2));
    LdyDp(cpu, 0xa947, DP_TASK);
    GUEST_CALL(CopyPalette(cpu, 0xa949, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xa956, DP_TASK);
    SLEEP(0xa958, 3);
    GUEST_CALL(CopyPalette(cpu, 0xa95f, 0xa, 0xcc34, 0xa2));
    LdyDp(cpu, 0xa96c, DP_TASK);
    GUEST_CALL(CopyPalette(cpu, 0xa96e, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xa97b, DP_TASK);
    SLEEP(0xa97d, 3);
    /* A script moves the pose of the ball while he floats. */
    LdaImm(cpu, 0xa984, 0x9ad8);
    GUEST_CALL(JslGuest(cpu, 0xa987, 0x87804c));   /* KdcHleScriptStart */
    StxAbs(cpu, 0xa98b, 0x17fb);
    SetAbs(cpu, 0xa98e, 0xd7d4, 0x1e);
    /* He floats down. */
    GUEST_CALL(QueueUpload(cpu, 0xa994, 0xc191));
    LdyDp(cpu, 0xa99b, DP_TASK);
    GUEST_CALL(QueueUpload(cpu, 0xa99d, 0xc16d));
    LdyDp(cpu, 0xa9a4, DP_TASK);
    TASK_DRIFT(0xa9a6, 0x10, 0xc0);
    SLEEP(0xa9ad, 29);
    SLEEP(0xa9b4, 32);
    SLEEP(0xa9bb, 20);
    /* On the ground: the parasol bursts into stars. */
    TASK_DRIFT(0xa9c2, 0, 0);
    SetAbsY(cpu, 0xa9c9, TASK_DRAW_PC, 0);
    GUEST_CALL(CreateTask(cpu, 0xa9cf, TASK_INTRO_PARASOL_CLOSES));
    LdxDp(cpu, 0xa9d6, DP_TASK);
    LdaAbsX(cpu, 0xa9d8, TASK_X);
    StaAbsY(cpu, 0xa9db, TASK_X);
    LdaAbsX(cpu, 0xa9de, TASK_Y);
    StaAbsY(cpu, 0xa9e1, TASK_Y);
    LdaAbsX(cpu, 0xa9e4, TASK_SPRITE_BUCKET);
    StaAbsY(cpu, 0xa9e7, TASK_SPRITE_BUCKET);
    Txy(cpu, 0xa9ea);
    /* He lets go of it. */
    GUEST_CALL(QueueUpload(cpu, 0xa9eb, 0xc15c));
    LdyDp(cpu, 0xa9f2, DP_TASK);
    SetAbsY(cpu, 0xa9f4, TASK_ANIMATION, 6);
    SLEEP(0xa9fa, 41);
    /* He stands; then the last pose, with a glint. */
    GUEST_CALL(QueueUpload(cpu, 0xaa01, 0xbf7d));
    LdyDp(cpu, 0xaa08, DP_TASK);
    SetAbsY(cpu, 0xaa0a, TASK_LAYOUTS, 0x9295);
    SetAbsY(cpu, 0xaa10, TASK_ANIMATION, 0);
    SLEEP(0xaa16, 31);
    SetAbsY(cpu, 0xaa1d, TASK_LAYOUTS, 0x8d17);
    SetAbsY(cpu, 0xaa23, TASK_ANIMATION, 0);
    SLEEP(0xaa29, 127);
    /* Done; rest for ever. */
    IncAbs(cpu, 0xaa30, INTRO_DONE);
    LdyDp(cpu, 0xaa33, DP_TASK);
    SetAbsY(cpu, 0xaa35, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0xaa3b, 0x86aa33);
    return Rtl(cpu, 0xaa47);
    }
}

/* $86:AA48: Y = Kirby, a draw routine. Draws the open parasol 20 pixels above him. */
static RecompReturn IntroParasolHeldDraw(CpuState *cpu) {
    SetDp(cpu, 0xaa48, 0xc0, 0xa144);
    LdaAbsY(cpu, 0xaa4d, TASK_SPRITE_BUCKET);
    Pha(cpu, 0xaa50);
    LdxAbsY(cpu, 0xaa51, TASK_X);
    LdaAbsY(cpu, 0xaa54, TASK_Y);
    AddImm(cpu, 0xaa57, 0xffec);
    Tay(cpu, 0xaa5b);
    Pla(cpu, 0xaa5c);
    JmpLong(cpu, 0xaa5d, 0x80);
    return KdcHleSpriteSubmitScreen(cpu);
}

/* $86:AA61: Y = Kirby. Solo course 5: he walks and hops around, is hit by a Gordo, bounces
 * three times and gets stuck in the ground with his head. */
static RecompReturn IntroSolo5Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* A Gordo flies up and down behind him. */
    LdaImm(cpu, 0xaa61, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xaa64, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xaa68, TASK_WORD_A, 0);
    LdyDp(cpu, 0xaa6e, DP_TASK);
    /* Kirby stands on the right, then runs a little. */
    TASK_PLACE(0xaa70, 0xac, 0x8c);
    TASK_HALT(0xaa77);
    SetAbsY(cpu, 0xaa7a, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xaa80, 0xbf74));
    LdyDp(cpu, 0xaa87, DP_TASK);
    SLEEP(0xaa89, 31);
    TASK_MOVE(0xaa90, 0x68, 0, 1, 0);
    GUEST_CALL(QueueUpload(cpu, 0xaa99, 0xbf37));
    LdyDp(cpu, 0xaaa0, DP_TASK);
    SLEEP(0xaaa2, 27);
    TASK_HALT(0xaaa9);
    GUEST_CALL(QueueUpload(cpu, 0xaaac, 0xbf74));
    LdyDp(cpu, 0xaab3, DP_TASK);
    SLEEP(0xaab5, 31);
    /* He walks back, six pictures. */
    TASK_MOVE(0xaabc, 0xe8, 0, 1, 0);
    GUEST_CALL(QueueUpload(cpu, 0xaac5, 0xc28f));
    SLEEP(0xaacc, 3);
    GUEST_CALL(QueueUpload(cpu, 0xaad3, 0xc286));
    SLEEP(0xaada, 3);
    GUEST_CALL(QueueUpload(cpu, 0xaae1, 0xc27d));
    SLEEP(0xaae8, 3);
    GUEST_CALL(QueueUpload(cpu, 0xaaef, 0xc274));
    SLEEP(0xaaf6, 3);
    GUEST_CALL(QueueUpload(cpu, 0xaafd, 0xc26b));
    SLEEP(0xab04, 3);
    GUEST_CALL(QueueUpload(cpu, 0xab0b, 0xc262));
    SLEEP(0xab12, 3);
    GUEST_CALL(QueueUpload(cpu, 0xab19, 0xc27d));
    SLEEP(0xab20, 3);
    TASK_HALT(0xab27);
    GUEST_CALL(QueueUpload(cpu, 0xab2a, 0xbf74));
    LdyDp(cpu, 0xab31, DP_TASK);
    SLEEP(0xab33, 47);
    for (;;) {
        /* The same steps on the spot, faster: he runs without moving. */
        GUEST_CALL(QueueUpload(cpu, 0xab3a, 0xc262));
        SLEEP(0xab41, 1);
        GUEST_CALL(QueueUpload(cpu, 0xab48, 0xc26b));
        SLEEP(0xab4f, 1);
        GUEST_CALL(QueueUpload(cpu, 0xab56, 0xc274));
        SLEEP(0xab5d, 1);
        GUEST_CALL(QueueUpload(cpu, 0xab64, 0xc27d));
        SLEEP(0xab6b, 1);
        GUEST_CALL(QueueUpload(cpu, 0xab72, 0xc286));
        SLEEP(0xab79, 1);
        GUEST_CALL(QueueUpload(cpu, 0xab80, 0xc28f));
        SLEEP(0xab87, 1);
        LdaAbsY(cpu, 0xab8e, TASK_LOOPS_A);
        if (!Bne(cpu, 0xab91)) SetAbsY(cpu, 0xab93, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xab99, TASK_LOOPS_A);
        if (Beq(cpu, 0xab9d)) break;
        JmpAbs(cpu, 0xab9f);
    }
    /* He dashes off to the left. */
    TASK_MOVE(0xaba2, 0x68, 0, 3, 0);
    GUEST_CALL(QueueUpload(cpu, 0xabab, 0xbf37));
    LdyDp(cpu, 0xabb2, DP_TASK);
    SLEEP(0xabb4, 31);
    /* He slides and stops. */
    SetAbsY(cpu, 0xabbb, TASK_ANIMATION, 7);
    GUEST_CALL(QueueUpload(cpu, 0xabc1, 0xbf5a));
    SLEEP(0xabc8, 7);
    TASK_HALT(0xabcf);
    GUEST_CALL(QueueUpload(cpu, 0xabd2, 0xbf49));
    SLEEP(0xabd9, 7);
    SetAbsY(cpu, 0xabe0, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xabe6, 0xbf6b));
    LdyDp(cpu, 0xabed, DP_TASK);
    SLEEP(0xabef, 15);
    /* He hops on the spot. */
    SetAbsY(cpu, 0xabf6, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xabfc, 0xbf49));
    SLEEP(0xac03, 5);
    TASK_MOVE(0xac0a, 0x40, 0, 2, -0x40);
    GUEST_CALL(QueueUpload(cpu, 0xac13, 0xc008));
    SLEEP(0xac1a, 7);
    GUEST_CALL(QueueUpload(cpu, 0xac21, 0xc019));
    SLEEP(0xac28, 7);
    TASK_HALT(0xac2f);
    GUEST_CALL(QueueUpload(cpu, 0xac32, 0xbf49));
    SLEEP(0xac39, 5);
    /* A second Gordo comes from the left. */
    LdxImm(cpu, 0xac40, 8);
    LdyImm(cpu, 0xac43, 0x46);
    LdaImm(cpu, 0xac46, TASK_INTRO_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xac49, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xac4d, TASK_WORD_A, 1);
    LdyDp(cpu, 0xac53, DP_TASK);
    for (;;) {
        /* Two more hops, higher. */
        TASK_MOVE(0xac55, 0x40, 0, 2, -0x40);
        GUEST_CALL(QueueUpload(cpu, 0xac5e, 0xc008));
        SLEEP(0xac65, 7);
        GUEST_CALL(QueueUpload(cpu, 0xac6c, 0xc019));
        SLEEP(0xac73, 7);
        TASK_HALT(0xac7a);
        GUEST_CALL(QueueUpload(cpu, 0xac7d, 0xbf49));
        SLEEP(0xac84, 5);
        LdaAbsY(cpu, 0xac8b, TASK_LOOPS_A);
        if (!Bne(cpu, 0xac8e)) SetAbsY(cpu, 0xac90, TASK_LOOPS_A, 2);
        DecTask(cpu, 0xac96, TASK_LOOPS_A);
        if (Beq(cpu, 0xac9a)) break;
        JmpAbs(cpu, 0xac9c);
    }
    /* The Gordo hits him. */
    TASK_MOVE(0xac9f, 0x40, 0, 2, -0x40);
    GUEST_CALL(QueueUpload(cpu, 0xaca8, 0xc008));
    SLEEP(0xacaf, 7);
    /* He is thrown to the right, with a cloud of dust. */
    TASK_MOVE_PULLED(0xacb6, 0x10, 0, 2, 0, 0xc0, 0x20);
    SetAbsY(cpu, 0xacc2, TASK_ANIMATION, 0);
    LdaImm(cpu, 0xacc8, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xaccb, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xaccf, TASK_WORD_H, 0);
    StzAbs(cpu, 0xacd5, ROLL_DUST_COUNT);
    LdxDp(cpu, 0xacd8, DP_TASK);
    LdaAbsX(cpu, 0xacda, TASK_Y);
    SubImm(cpu, 0xacdd, 6);
    StaAbsY(cpu, 0xace1, TASK_Y);
    LdaAbsX(cpu, 0xace4, TASK_X);
    SubImm(cpu, 0xace7, 6);
    StaAbsY(cpu, 0xaceb, TASK_X);
    Txy(cpu, 0xacee);
    GUEST_CALL(QueueUpload(cpu, 0xacef, 0xbf98));
    SLEEP(0xacf6, 5);
    for (;;) {
        /* He rolls with his eyes shut. */
        GUEST_CALL(QueueUpload(cpu, 0xacfd, 0xbfa1));
        SLEEP(0xad04, 3);
        GUEST_CALL(QueueUpload(cpu, 0xad0b, 0xbfaa));
        SLEEP(0xad12, 3);
        LdaAbsY(cpu, 0xad19, TASK_LOOPS_A);
        if (!Bne(cpu, 0xad1c)) SetAbsY(cpu, 0xad1e, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xad24, TASK_LOOPS_A);
        if (Beq(cpu, 0xad28)) break;
        JmpAbs(cpu, 0xad2a);
    }
    /* First bounce, with dust. */
    TASK_MOVE_PULLED(0xad2d, 0x44, 0, 2, 0, 0xc0, 0x13);
    LdaImm(cpu, 0xad39, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xad3c, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xad40, TASK_WORD_H, 0);
    StzAbs(cpu, 0xad46, ROLL_DUST_COUNT);
    LdxDp(cpu, 0xad49, DP_TASK);
    LdaAbsX(cpu, 0xad4b, TASK_Y);
    StaAbsY(cpu, 0xad4e, TASK_Y);
    LdaAbsX(cpu, 0xad51, TASK_X);
    StaAbsY(cpu, 0xad54, TASK_X);
    Txy(cpu, 0xad57);
    GUEST_CALL(QueueUpload(cpu, 0xad58, 0xbf98));
    SLEEP(0xad5f, 7);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xad66, 0xbfa1));
        SLEEP(0xad6d, 3);
        GUEST_CALL(QueueUpload(cpu, 0xad74, 0xbfaa));
        SLEEP(0xad7b, 3);
        LdaAbsY(cpu, 0xad82, TASK_LOOPS_A);
        if (!Bne(cpu, 0xad85)) SetAbsY(cpu, 0xad87, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xad8d, TASK_LOOPS_A);
        if (Beq(cpu, 0xad91)) break;
        JmpAbs(cpu, 0xad93);
    }
    /* Second bounce, high. */
    TASK_MOVE_PULLED(0xad96, 0x50, 0, 2, 0, 0xc0, 0x25);
    LdaImm(cpu, 0xada2, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xada5, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xada9, TASK_WORD_H, 0);
    StzAbs(cpu, 0xadaf, ROLL_DUST_COUNT);
    LdxDp(cpu, 0xadb2, DP_TASK);
    LdaAbsX(cpu, 0xadb4, TASK_Y);
    SubImm(cpu, 0xadb7, 6);
    StaAbsY(cpu, 0xadbb, TASK_Y);
    LdaAbsX(cpu, 0xadbe, TASK_X);
    SubImm(cpu, 0xadc1, 6);
    StaAbsY(cpu, 0xadc5, TASK_X);
    Txy(cpu, 0xadc8);
    GUEST_CALL(QueueUpload(cpu, 0xadc9, 0xbf98));
    SLEEP(0xadd0, 5);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xadd7, 0xbfa1));
        SLEEP(0xadde, 3);
        GUEST_CALL(QueueUpload(cpu, 0xade5, 0xbfaa));
        SLEEP(0xadec, 3);
        LdaAbsY(cpu, 0xadf3, TASK_LOOPS_A);
        if (!Bne(cpu, 0xadf6)) SetAbsY(cpu, 0xadf8, TASK_LOOPS_A, 3);
        DecTask(cpu, 0xadfe, TASK_LOOPS_A);
        if (Beq(cpu, 0xae02)) break;
        JmpAbs(cpu, 0xae04);
    }
    /* He falls head first. */
    SetAbsY(cpu, 0xae07, TASK_ANIMATION, 6);
    GUEST_CALL(QueueUpload(cpu, 0xae0d, 0xc03b));
    SLEEP(0xae14, 3);
    GUEST_CALL(QueueUpload(cpu, 0xae1b, 0xc04c));
    SLEEP(0xae22, 3);
    GUEST_CALL(QueueUpload(cpu, 0xae29, 0xc05d));
    SLEEP(0xae30, 7);
    /* His head is stuck in the ground; stars turn above him. */
    TASK_HALT(0xae37);
    LdxAbsY(cpu, 0xae3a, TASK_X);
    LdaAbsY(cpu, 0xae3d, TASK_Y);
    Tay(cpu, 0xae40);
    LdaImm(cpu, 0xae41, TASK_INTRO_DIZZY_STARS);
    GUEST_CALL(JslGuest(cpu, 0xae44, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdaDp(cpu, 0xae48, DP_TASK);
    StaAbsY(cpu, 0xae4a, TASK_WORD_B);
    Tay(cpu, 0xae4d);
    LdaAbsY(cpu, 0xae4e, TASK_Y);
    StaAbsY(cpu, 0xae51, 0x559c);
    AddImm(cpu, 0xae54, 2);
    StaAbsY(cpu, 0xae58, TASK_WORD_E);
    for (;;) {
        /* He kicks with his feet, up and down by two pixels. */
        SetAbsY(cpu, 0xae5b, TASK_LOOPS, 4);
        for (;;) {
            SetAbsY(cpu, 0xae61, TASK_ANIMATION, 6);
            GUEST_CALL(QueueUpload(cpu, 0xae67, 0xc05d));
            SLEEP(0xae6e, 3);
            LdaAbsY(cpu, 0xae75, TASK_WORD_E);
            StaAbsY(cpu, 0xae78, TASK_Y);
            SetAbsY(cpu, 0xae7b, TASK_ANIMATION, 0);
            GUEST_CALL(QueueUpload(cpu, 0xae81, 0xc208));
            SLEEP(0xae88, 3);
            LdaAbsY(cpu, 0xae8f, 0x559c);
            StaAbsY(cpu, 0xae92, TASK_Y);
            SetAbsY(cpu, 0xae95, TASK_ANIMATION, 6);
            GUEST_CALL(QueueUpload(cpu, 0xae9b, 0xc05d));
            LdyDp(cpu, 0xaea2, DP_TASK);
            SLEEP(0xaea4, 9);
            LdaAbsY(cpu, 0xaeab, TASK_WORD_E);
            StaAbsY(cpu, 0xaeae, TASK_Y);
            SetAbsY(cpu, 0xaeb1, TASK_ANIMATION, 0);
            GUEST_CALL(QueueUpload(cpu, 0xaeb7, 0xc208));
            SLEEP(0xaebe, 3);
            LdaAbsY(cpu, 0xaec5, 0x559c);
            StaAbsY(cpu, 0xaec8, TASK_Y);
            SetAbsY(cpu, 0xaecb, TASK_ANIMATION, 6);
            GUEST_CALL(QueueUpload(cpu, 0xaed1, 0xc05d));
            SLEEP(0xaed8, 3);
            LdaAbsY(cpu, 0xaedf, TASK_WORD_E);
            StaAbsY(cpu, 0xaee2, TASK_Y);
            SetAbsY(cpu, 0xaee5, TASK_ANIMATION, 0);
            GUEST_CALL(QueueUpload(cpu, 0xaeeb, 0xc208));
            SLEEP(0xaef2, 3);
            LdaAbsY(cpu, 0xaef9, 0x559c);
            StaAbsY(cpu, 0xaefc, TASK_Y);
            SetAbsY(cpu, 0xaeff, TASK_ANIMATION, 6);
            GUEST_CALL(QueueUpload(cpu, 0xaf05, 0xc05d));
            SLEEP(0xaf0c, 3);
            LdaAbsY(cpu, 0xaf13, TASK_WORD_E);
            StaAbsY(cpu, 0xaf16, TASK_Y);
            SetAbsY(cpu, 0xaf19, TASK_ANIMATION, 0);
            GUEST_CALL(QueueUpload(cpu, 0xaf1f, 0xc208));
            LdyDp(cpu, 0xaf26, DP_TASK);
            SLEEP(0xaf28, 9);
            LdaAbsY(cpu, 0xaf2f, 0x559c);
            StaAbsY(cpu, 0xaf32, TASK_Y);
            DecTask(cpu, 0xaf35, TASK_LOOPS);
            if (Beq(cpu, 0xaf39)) break;
            JmpAbs(cpu, 0xaf3b);
        }
        /* Done, but he goes on kicking. */
        IncAbs(cpu, 0xaf3e, INTRO_DONE);
        JmpAbs(cpu, 0xaf41);
    }
    }
}

/* $86:AF44: Y = Kirby. Solo course 2: Kracko throws lightning while Kirby takes the spark.
 * He bounces on along the clouds while the screen scrolls, falls off and lands dizzy.
 * TASK_WORD_H tells the scroller what to do. */
static RecompReturn IntroSolo2Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* The tiles and colors of Kracko. */
    SetAbsY(cpu, 0xaf44, TASK_WORD_H, 2);
    GUEST_CALL(QueueUpload(cpu, 0xaf4a, 0xb4d0));
    LdaImm(cpu, 0xaf51, 0xb501);
    GUEST_CALL(JslBody(cpu, 0xaf54, 0x80, CopyCoursePalette));
    /* Kracko watches Kirby, and a Gordo turns behind. */
    LdxImm(cpu, 0xaf58, 0x38);
    LdyImm(cpu, 0xaf5b, 0x18);
    LdaImm(cpu, 0xaf5e, TASK_INTRO_KRACKO);
    GUEST_CALL(JslGuest(cpu, 0xaf61, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    LdaDp(cpu, 0xaf65, DP_TASK);
    StaAbsY(cpu, 0xaf67, TASK_WORD_B);
    LdxImm(cpu, 0xaf6a, 0xfff8);
    LdyImm(cpu, 0xaf6d, 0xffd8);
    LdaImm(cpu, 0xaf70, TASK_INTRO_TURNING_GORDO);
    GUEST_CALL(JslGuest(cpu, 0xaf73, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xaf77, TASK_WORD_A, 0xffff);
    SetAbsY(cpu, 0xaf7d, TASK_WORD_H, 0xa);
    SetAbsY(cpu, 0xaf83, TASK_LAYOUTS, 0xcc5f);
    LdaDp(cpu, 0xaf89, DP_TASK);
    StaAbsY(cpu, 0xaf8b, TASK_WORD_B);
    /* The scroller; it waits until Kirby lets it move. */
    GUEST_CALL(CreateTask(cpu, 0xaf8e, TASK_INTRO_SCROLLER));
    SetAbsY(cpu, 0xaf95, TASK_WORD_A, 0xc000);
    SetAbsY(cpu, 0xaf9b, TASK_WORD_C, 0xc000);
    SetAbsY(cpu, 0xafa1, TASK_WORD_D, 0);
    StaAbsY(cpu, 0xafa7, TASK_WORD_H);
    LdaDp(cpu, 0xafaa, DP_TASK);
    StaAbsY(cpu, 0xafac, TASK_WORD_B);
    Tay(cpu, 0xafaf);
    /* Kirby bounces in from the right. */
    SetAbsY(cpu, 0xafb0, TASK_WORD_C, 0);
    TASK_PLACE(0xafb6, 0xd0, 0xa0);
    GUEST_CALL(QueueUpload(cpu, 0xafbd, 0xbf37));
    LdyDp(cpu, 0xafc4, DP_TASK);
    SetAbsY(cpu, 0xafc6, TASK_ANIMATION, 0);
    TASK_MOVE_PULLED(0xafcc, 0x50, 0, 3, 0, 0xc0, 0x18);
    SLEEP(0xafd8, 43);
    TASK_HALT(0xafdf);
    GUEST_CALL(QueueUpload(cpu, 0xafe2, 0xbf40));
    SLEEP(0xafe9, 3);
    GUEST_CALL(QueueUpload(cpu, 0xaff0, 0xbf37));
    SLEEP(0xaff7, 0);
    TASK_MOVE_PULLED(0xaffe, 0x44, 0, 2, 0, 0xc0, 0x1a);
    GUEST_CALL(QueueUpload(cpu, 0xb00a, 0xbf37));
    LdyDp(cpu, 0xb011, DP_TASK);
    SLEEP(0xb013, 11);
    /* He stops in the air: the screen pauses. */
    TASK_HALT(0xb01a);
    SLEEP(0xb01d, 11);
    SetAbsY(cpu, 0xb024, TASK_WORD_H, 1);
    /* A star: he takes the ability. His colors flash white. */
    SetTaskUpdate(cpu, 0xb02a, 0x86b520);   /* IntroAbilityUpdate */
    LdaImm(cpu, 0xb036, 0);
    GUEST_CALL(JsrBody(cpu, 0xb039, IntroAbilityStart));
    SLEEP(0xb03c, 3);
    GUEST_CALL(CopyPalette(cpu, 0xb043, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xb050, DP_TASK);
    SLEEP(0xb052, 3);
    GUEST_CALL(CopyPalette(cpu, 0xb059, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xb066, DP_TASK);
    SLEEP(0xb068, 3);
    GUEST_CALL(CopyPalette(cpu, 0xb06f, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xb07c, DP_TASK);
    SLEEP(0xb07e, 3);
    /* Now Kracko strikes. */
    GUEST_CALL(QueueUpload(cpu, 0xb085, 0xbf37));
    LdyDp(cpu, 0xb08c, DP_TASK);
    SetAbsY(cpu, 0xb08e, TASK_WORD_D, 1);
    SLEEP(0xb094, 19);
    /* More flashes until the colors are back. */
    GUEST_CALL(CopyPalette(cpu, 0xb09b, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xb0a8, DP_TASK);
    SLEEP(0xb0aa, 3);
    GUEST_CALL(CopyPalette(cpu, 0xb0b1, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xb0be, DP_TASK);
    SLEEP(0xb0c0, 3);
    GUEST_CALL(CopyPalette(cpu, 0xb0c7, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xb0d4, DP_TASK);
    SLEEP(0xb0d6, 3);
    /* The spark protects him; the screen scrolls on. */
    GUEST_CALL(JsrBody(cpu, 0xb0dd, IntroSparkStart));
    SetAbsY(cpu, 0xb0e0, TASK_WORD_H, 2);
    /* A bounce to the left. */
    TASK_MOVE_PULLED(0xb0e6, 0x44, 0, 2, 0, 0xc0, 0x26);
    SetAbsY(cpu, 0xb0f2, TASK_ANIMATION, 0);
    /* Whispy Woods comes into view as the screen scrolls. */
    LdaImm(cpu, 0xb0f8, TASK_INTRO_WHISPY);
    GUEST_CALL(JslGuest(cpu, 0xb0fb, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xb0ff, TASK_X, 0xffb8);
    SetAbsY(cpu, 0xb105, TASK_Y, 0xff98);
    SetAbsY(cpu, 0xb10b, TASK_WORD_A, 0xffff);
    SetAbsY(cpu, 0xb111, TASK_WORD_C, 0xbf);
    SetAbsY(cpu, 0xb117, TASK_LAYOUTS, 0x8d0d);
    LdyDp(cpu, 0xb11d, DP_TASK);
    /* Each further bounce is called like a subroutine. */
    SetTaskReturn(cpu, 0xb11f, 0x86b12f);
    JmpLong(cpu, 0xb12b, 0x86);
    goto at_b398;
    /* He is in front of the others for this bounce. */
case 0xb12f:
    SetAbsY(cpu, 0xb12f, TASK_SPRITE_BUCKET, 5);
    SetAbs(cpu, 0xb135, BALL_BUCKET, 4);
    /* A second Whispy Woods; he will make a face. */
    LdaImm(cpu, 0xb13b, TASK_INTRO_WHISPY);
    GUEST_CALL(JslGuest(cpu, 0xb13e, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xb142, TASK_X, 0xff78);
    SetAbsY(cpu, 0xb148, TASK_Y, 0xff68);
    SetAbsY(cpu, 0xb14e, TASK_WORD_A, 5);
    SetAbsY(cpu, 0xb154, TASK_WORD_C, 0xe0);
    SetAbsY(cpu, 0xb15a, TASK_LAYOUTS, 0x8d0d);
    LdyDp(cpu, 0xb160, DP_TASK);
    SetTaskReturn(cpu, 0xb162, 0x86b172);
    JmpLong(cpu, 0xb16e, 0x86);
    goto at_b398;
    /* Behind the others again. */
case 0xb172:
    SetAbsY(cpu, 0xb172, TASK_SPRITE_BUCKET, 2);
    SetAbs(cpu, 0xb178, BALL_BUCKET, 1);
    SetTaskReturn(cpu, 0xb17e, 0x86b18e);
    JmpLong(cpu, 0xb18a, 0x86);
    goto at_b398;
    /* In front, then behind for the landing. */
case 0xb18e:
    SetAbsY(cpu, 0xb18e, TASK_SPRITE_BUCKET, 5);
    SetAbs(cpu, 0xb194, BALL_BUCKET, 4);
    GUEST_CALL(QueueUpload(cpu, 0xb19a, 0xbf37));
    LdyDp(cpu, 0xb1a1, DP_TASK);
    SLEEP(0xb1a3, 31);
    SetAbsY(cpu, 0xb1aa, TASK_SPRITE_BUCKET, 2);
    SetAbs(cpu, 0xb1b0, BALL_BUCKET, 1);
    TASK_HALT(0xb1b6);
    GUEST_CALL(QueueUpload(cpu, 0xb1b9, 0xbf40));
    SLEEP(0xb1c0, 4);
    GUEST_CALL(QueueUpload(cpu, 0xb1c7, 0xbf37));
    SLEEP(0xb1ce, 0);
    TASK_MOVE_PULLED(0xb1d5, 0x42, 0, 2, 0, 0xc0, 0x22);
    SetTaskReturn(cpu, 0xb1e1, 0x86b1f1);
    JmpLong(cpu, 0xb1ed, 0x86);
    goto at_b398;
    /* The ability ends. */
case 0xb1f1:
    GUEST_CALL(QueueUpload(cpu, 0xb1f1, 0xbf37));
    LdyDp(cpu, 0xb1f8, DP_TASK);
    SLEEP(0xb1fa, 31);
    TASK_HALT(0xb201);
    SetAbsY(cpu, 0xb204, TASK_WORD_C, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb20a, 0xbf40));
    SLEEP(0xb211, 4);
    GUEST_CALL(QueueUpload(cpu, 0xb218, 0xbf37));
    SLEEP(0xb21f, 0);
    /* One more bounce, then he is thrown to the right. */
    TASK_MOVE_PULLED(0xb226, 0x44, 0, 2, 0, 0xc0, 0x20);
    GUEST_CALL(QueueUpload(cpu, 0xb232, 0xbf37));
    LdyDp(cpu, 0xb239, DP_TASK);
    SLEEP(0xb23b, 31);
    /* The effects stop; so does the screen. */
    TASK_MOVE_PULLED(0xb242, 0x10, 0, 1, 0, 0xc0, 0x30);
    SetAbsY(cpu, 0xb24e, TASK_CALLBACK_PC, 0);
    SLEEP(0xb254, 1);
    SetAbsY(cpu, 0xb25b, TASK_WORD_H, 0);
    /* A cloud of dust. */
    LdaImm(cpu, 0xb261, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xb264, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xb268, TASK_WORD_H, 0);
    StzAbs(cpu, 0xb26e, ROLL_DUST_COUNT);
    LdxDp(cpu, 0xb271, DP_TASK);
    LdaAbsX(cpu, 0xb273, TASK_Y);
    SubImm(cpu, 0xb276, 6);
    StaAbsY(cpu, 0xb27a, TASK_Y);
    LdaAbsX(cpu, 0xb27d, TASK_X);
    SubImm(cpu, 0xb280, 6);
    StaAbsY(cpu, 0xb284, TASK_X);
    SLEEP(0xb287, 1);
    SLEEP(0xb28e, 19);
    /* He hits the ground and gets up again. */
    TASK_HALT(0xb295);
    SetAbsY(cpu, 0xb298, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xb29e, 0xbf40));
    SLEEP(0xb2a5, 3);
    GUEST_CALL(QueueUpload(cpu, 0xb2ac, 0xbfb3));
    LdyDp(cpu, 0xb2b3, DP_TASK);
    SHOW_FRAME(0xb2b5, 6, 1);
    /* A long arc to the right while he turns. */
    TASK_MOVE_PULLED(0xb2ba, 0x30, 0, 2, 0, 0xc0, 0x20);
    for (;;) {
        /* Four pictures, two rounds. */
        SetAbsY(cpu, 0xb2c6, TASK_LAYOUTS, 0x8d05);
        SHOW_FRAME(0xb2cc, 0, 3);
        SHOW_FRAME(0xb2d1, 1, 3);
        SetAbsY(cpu, 0xb2d6, TASK_LAYOUTS, 0x9295);
        SHOW_FRAME(0xb2dc, 7, 3);
        SHOW_FRAME(0xb2e1, 6, 3);
        LdaAbsY(cpu, 0xb2e6, TASK_LOOPS_A);
        if (!Bne(cpu, 0xb2e9)) SetAbsY(cpu, 0xb2eb, TASK_LOOPS_A, 2);
        DecTask(cpu, 0xb2f1, TASK_LOOPS_A);
        if (Beq(cpu, 0xb2f5)) break;
        JmpAbs(cpu, 0xb2f7);
    }
    SetAbsY(cpu, 0xb2fa, TASK_LAYOUTS, 0x8d05);
    SHOW_FRAME(0xb300, 0, 3);
    /* He lands and sits. */
    TASK_HALT(0xb305);
    SetAbsY(cpu, 0xb308, TASK_LAYOUTS, 0x9295);
    GUEST_CALL(QueueUpload(cpu, 0xb30e, 0xbf49));
    LdyDp(cpu, 0xb315, DP_TASK);
    SHOW_FRAME(0xb317, 6, 3);
    for (;;) {
        /* He gasps seven times. */
        LdaAbsY(cpu, 0xb31c, TASK_Y);
        StaAbsY(cpu, 0xb31f, 0x559c);
        SubImm(cpu, 0xb322, 2);
        StaAbsY(cpu, 0xb326, TASK_Y);
        SetAbsY(cpu, 0xb329, TASK_LAYOUTS, 0xb327);
        GUEST_CALL(QueueUpload(cpu, 0xb32f, 0xbf03));
        LdyDp(cpu, 0xb336, DP_TASK);
        SHOW_FRAME(0xb338, 0, 3);
        LdaAbsY(cpu, 0xb33d, 0x559c);
        StaAbsY(cpu, 0xb340, TASK_Y);
        SetAbsY(cpu, 0xb343, TASK_LAYOUTS, 0x9295);
        GUEST_CALL(QueueUpload(cpu, 0xb349, 0xbf6b));
        LdyDp(cpu, 0xb350, DP_TASK);
        SHOW_FRAME(0xb352, 0, 3);
        LdaAbsY(cpu, 0xb357, TASK_LOOPS_A);
        if (!Bne(cpu, 0xb35a)) SetAbsY(cpu, 0xb35c, TASK_LOOPS_A, 7);
        DecTask(cpu, 0xb362, TASK_LOOPS_A);
        if (Beq(cpu, 0xb366)) break;
        JmpAbs(cpu, 0xb368);
    }
    /* Done after a pause; rest for ever. */
    SLEEP(0xb36b, 95);
    SLEEP(0xb372, 29);
    SLEEP(0xb379, 29);
    IncAbs(cpu, 0xb380, INTRO_DONE);
    LdyDp(cpu, 0xb383, DP_TASK);
    SetAbsY(cpu, 0xb385, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0xb38b, 0x86b383);
    return Rtl(cpu, 0xb397);
at_b398:
    /* One bounce: fly, squash, and set the next arc. */
    GUEST_CALL(QueueUpload(cpu, 0xb398, 0xbf37));
    LdyDp(cpu, 0xb39f, DP_TASK);
    SLEEP(0xb3a1, 31);
    TASK_HALT(0xb3a8);
    GUEST_CALL(QueueUpload(cpu, 0xb3ab, 0xbf40));
    SLEEP(0xb3b2, 4);
    GUEST_CALL(QueueUpload(cpu, 0xb3b9, 0xbf37));
    SLEEP(0xb3c0, 0);
    TASK_MOVE_PULLED(0xb3c7, 0x42, 0, 2, 0, 0xc0, 0x22);
    /* Go back to the caller. */
    LdaAbsY(cpu, 0xb3d3, TASK_RETURN_PC);
    StaDp(cpu, 0xb3d6, 0xde);
    LdaAbsY(cpu, 0xb3d8, TASK_RETURN_BANK);
    StaDp(cpu, 0xb3db, 0xe0);
    return JmlAway(cpu, 0xb3dd, 0x1ede);
    }
}

/* $86:B3E0: A = player. The far entry of $86:B3E4, for the scenes of the second Kirby. */
RecompReturn IntroAbilityStartFar(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xb3e0, IntroAbilityStart));
    return Rtl(cpu, 0xb3e3);
}

/* $86:B3E4: A = player, Y = Kirby. Ends the effects of the last ability, makes the player
 * the current one and lets the star of an ability burst at Kirby. */
RecompReturn IntroAbilityStart(CpuState *cpu) {
    /* The last ability is over. */
    StzAbs(cpu, 0xb3e4, 0xd842);
    StzAbs(cpu, 0xb3e7, 0xd956);
    StzAbs(cpu, 0xb3ea, 0xd76c);
    /* Its effects belong to this player. */
    StaAbs(cpu, 0xb3ed, TURN);
    AslA(cpu, 0xb3f0);
    StaAbs(cpu, 0xb3f1, PLAYER_WORD);
    /* The star that bursts. */
    LdxAbsY(cpu, 0xb3f4, TASK_X);
    LdaAbsY(cpu, 0xb3f7, TASK_Y);
    Tay(cpu, 0xb3fa);
    LdaImm(cpu, 0xb3fb, TASK_ABILITY_STAR);
    GUEST_CALL(JslGuest(cpu, 0xb3fe, 0x80e526));   /* KdcHleTaskCreateScreen */
    /* Say for one moment that the ability is over, so that old effects end. */
    IncAbs(cpu, 0xb402, 0xd76c);
    LdxAbs(cpu, 0xb405, MARSHALLED_PLAYER);
    StzAbs(cpu, 0xb408, 0xd76c);
    LdyDp(cpu, 0xb40b, DP_TASK);
    return Rts(cpu, 0xb40d);
}

/* $86:B40E: Y = Kirby. Six stars around him, a sixth of a turn apart, that follow his jump. */
static RecompReturn IntroHighJumpStart(CpuState *cpu) {
    /* Kirby shows the effects where he is. */
    SetAbsY(cpu, 0xb40e, TASK_WORD_C, 0);
    LdaImm(cpu, 0xb414, TASK_JUMP_STAR);
    GUEST_CALL(JslGuest(cpu, 0xb417, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xb41b, TASK_WORD_H, 0);
    SetAbsY(cpu, 0xb421, TASK_WORD_B, 0);
    LdaImm(cpu, 0xb427, TASK_JUMP_STAR);
    GUEST_CALL(JslGuest(cpu, 0xb42a, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xb42e, TASK_WORD_H, 0);
    SetAbsY(cpu, 0xb434, TASK_WORD_B, 4);
    LdaImm(cpu, 0xb43a, TASK_JUMP_STAR);
    GUEST_CALL(JslGuest(cpu, 0xb43d, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xb441, TASK_WORD_H, 0);
    SetAbsY(cpu, 0xb447, TASK_WORD_B, 8);
    LdaImm(cpu, 0xb44d, TASK_JUMP_STAR);
    GUEST_CALL(JslGuest(cpu, 0xb450, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xb454, TASK_WORD_H, 0);
    SetAbsY(cpu, 0xb45a, TASK_WORD_B, 0xc);
    LdaImm(cpu, 0xb460, TASK_JUMP_STAR);
    GUEST_CALL(JslGuest(cpu, 0xb463, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xb467, TASK_WORD_H, 0);
    SetAbsY(cpu, 0xb46d, TASK_WORD_B, 0x10);
    LdaImm(cpu, 0xb473, TASK_JUMP_STAR);
    GUEST_CALL(JslGuest(cpu, 0xb476, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xb47a, TASK_WORD_H, 0);
    SetAbsY(cpu, 0xb480, TASK_WORD_B, 0x14);
    /* The step of the high jump. */
    SetAbs(cpu, 0xb486, 0xd75e, 0xa);
    LdyDp(cpu, 0xb48c, DP_TASK);
    return Rts(cpu, 0xb48e);
}

/* $86:B48F: Loads the tiles of the spark and starts its two halves and the small sparks
 * around it. */
static RecompReturn IntroSparkStart(CpuState *cpu) {
    GUEST_CALL(QueueUpload(cpu, 0xb48f, 0xb4ae));
    GUEST_CALL(CreateTask(cpu, 0xb496, TASK_SPARK_A));
    GUEST_CALL(CreateTask(cpu, 0xb49d, TASK_INTRO_SPARKS));
    LdaImm(cpu, 0xb4a4, TASK_SPARK_B);
    GUEST_CALL(JslGuest(cpu, 0xb4a7, 0x80e526));   /* KdcHleTaskCreateScreen */
    LdyDp(cpu, 0xb4ab, DP_TASK);
    return Rts(cpu, 0xb4ad);
}

/* $86:B520: Y = Kirby, an update routine. While TASK_WORD_C is 0, copies his place and draw
 * order to the ball sprite of player 0, where the effects of an ability look. Otherwise ends
 * the effects. */
static RecompReturn IntroAbilityUpdate(CpuState *cpu) {
    LdaAbsY(cpu, 0xb520, TASK_WORD_C);
    if (!Bne(cpu, 0xb523)) {
        /* The effects look at the ball sprite of player 0. */
        LdaAbsY(cpu, 0xb525, TASK_X);
        StaAbs(cpu, 0xb528, BALL_SPRITE_X);
        LdaAbsY(cpu, 0xb52b, TASK_Y);
        StaAbs(cpu, 0xb52e, BALL_SPRITE_Y);
        LdaAbsY(cpu, 0xb531, TASK_SPRITE_BUCKET);
        DecA(cpu, 0xb534);
        StaAbs(cpu, 0xb535, BALL_BUCKET);
        return Rtl(cpu, 0xb538);
    }
    /* The ability is over. */
    SetAbs(cpu, 0xb539, 0xd842, 1);
    StaAbs(cpu, 0xb53f, 0xd76c);
    return Rtl(cpu, 0xb542);
}

/* $86:B543: Y = Kirby. Solo course 6: Kirby bounces in, becomes a fireball, crosses the
 * scene to the left and back, hits the last foe and hops off. */
static RecompReturn IntroSolo6Scene(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Whispy Woods stands behind and vanishes when he is hit. */
    LdxImm(cpu, 0xb543, 0xb8);
    LdyImm(cpu, 0xb546, 0x56);
    LdaImm(cpu, 0xb549, TASK_INTRO_WHISPY);
    GUEST_CALL(JslGuest(cpu, 0xb54c, 0x80e4f2));   /* KdcHleTaskCreateWorld */
    SetAbsY(cpu, 0xb550, TASK_LAYOUTS, 0xcc1d);
    SetAbsY(cpu, 0xb556, TASK_WORD_A, 4);
    SetAbsY(cpu, 0xb55c, TASK_WORD_C, 0xf7);
    LdyDp(cpu, 0xb562, DP_TASK);
    /* Kirby comes in from the right; round, with a sparkle in turn. */
    TASK_PLACE(0xb564, 0x100, 0x4a);
    TASK_MOVE_PULLED(0xb56b, 0x80, 0, 2, 0, 0xc0, 0x24);
    GUEST_CALL(QueueUpload(cpu, 0xb577, 0xbf37));
    LdyDp(cpu, 0xb57e, DP_TASK);
    for (;;) {
        SetAbsY(cpu, 0xb580, TASK_ANIMATION, 0);
        SLEEP(0xb586, 1);
        IncTask(cpu, 0xb58d, TASK_ANIMATION);
        SLEEP(0xb591, 1);
        LdaAbsY(cpu, 0xb598, TASK_LOOPS_A);
        if (!Bne(cpu, 0xb59b)) SetAbsY(cpu, 0xb59d, TASK_LOOPS_A, 7);
        DecTask(cpu, 0xb5a3, TASK_LOOPS_A);
        if (Beq(cpu, 0xb5a7)) break;
        JmpAbs(cpu, 0xb5a9);
    }
    /* First bounce, short. */
    TASK_HALT(0xb5ac);
    GUEST_CALL(QueueUpload(cpu, 0xb5af, 0xbf40));
    SLEEP(0xb5b6, 5);
    TASK_MOVE_PULLED(0xb5bd, 0x48, 0, 2, 0, 0xc0, 0x16);
    GUEST_CALL(QueueUpload(cpu, 0xb5c9, 0xbf37));
    LdyDp(cpu, 0xb5d0, DP_TASK);
    SetAbsY(cpu, 0xb5d2, TASK_ANIMATION, 0);
    SLEEP(0xb5d8, 1);
    IncTask(cpu, 0xb5df, TASK_ANIMATION);
    SLEEP(0xb5e3, 1);
    TASK_HALT(0xb5ea);
    /* A star: he takes the ability. His colors flash white. */
    LdaImm(cpu, 0xb5ed, 0);
    GUEST_CALL(JsrBody(cpu, 0xb5f0, IntroAbilityStart));
    SLEEP(0xb5f3, 3);
    GUEST_CALL(CopyPalette(cpu, 0xb5fa, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xb607, DP_TASK);
    SLEEP(0xb609, 3);
    GUEST_CALL(CopyPalette(cpu, 0xb610, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xb61d, DP_TASK);
    SLEEP(0xb61f, 3);
    GUEST_CALL(CopyPalette(cpu, 0xb626, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xb633, DP_TASK);
    SLEEP(0xb635, 3);
    /* The fireball and the round Kirby in turn. */
    SetAbsY(cpu, 0xb63c, TASK_ANIMATION, 0xb);
    GUEST_CALL(QueueUpload(cpu, 0xb642, 0xc366));
    SLEEP(0xb649, 3);
    SetAbsY(cpu, 0xb650, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xb656, 0xbf37));
    SLEEP(0xb65d, 3);
    SetAbsY(cpu, 0xb664, TASK_ANIMATION, 0xb);
    GUEST_CALL(QueueUpload(cpu, 0xb66a, 0xc366));
    SLEEP(0xb671, 3);
    SetAbsY(cpu, 0xb678, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xb67e, 0xbf37));
    SLEEP(0xb685, 3);
    SetAbsY(cpu, 0xb68c, TASK_ANIMATION, 0xb);
    GUEST_CALL(QueueUpload(cpu, 0xb692, 0xc366));
    SLEEP(0xb699, 3);
    /* More flashes until the colors are back. */
    GUEST_CALL(CopyPalette(cpu, 0xb6a0, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xb6ad, DP_TASK);
    SLEEP(0xb6af, 3);
    GUEST_CALL(CopyPalette(cpu, 0xb6b6, 0xe, 0xcc26, 0x82));
    LdyDp(cpu, 0xb6c3, DP_TASK);
    SLEEP(0xb6c5, 3);
    GUEST_CALL(CopyPalette(cpu, 0xb6cc, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xb6d9, DP_TASK);
    SLEEP(0xb6db, 3);
    /* The tiles and the colors of the fireball. */
    GUEST_CALL(QueueUpload(cpu, 0xb6e2, 0xc421));
    LdyDp(cpu, 0xb6e9, DP_TASK);
    LdyImm(cpu, 0xb6eb, 0x82);
    LdxImm(cpu, 0xb6ee, 0xc7b2);
    LdaImm(cpu, 0xb6f1, 0xc);
    GUEST_CALL(JslGuest(cpu, 0xb6f4, 0x8090c8));   /* KdcHlePaletteCopy */
    StzAbs(cpu, 0xb6f8, 0xd76c);
    /* Four flames follow him. */
    LdaImm(cpu, 0xb6fb, 6);
    do {
        Pha(cpu, 0xb6fe);
        LdaImm(cpu, 0xb6ff, TASK_INTRO_FLAME);
        GUEST_CALL(JslGuest(cpu, 0xb702, 0x80e526));   /* KdcHleTaskCreateScreen */
        LdaDp(cpu, 0xb706, DP_TASK);
        StaAbsY(cpu, 0xb708, TASK_WORD_H);
        SetAbsY(cpu, 0xb70b, 0x559c, 0);
        Pla(cpu, 0xb711);
        StaAbsY(cpu, 0xb712, TASK_WORD_B);
        DecA(cpu, 0xb715);
        DecA(cpu, 0xb716);
    } while (Bpl(cpu, 0xb717));
    LdyDp(cpu, 0xb719, DP_TASK);
    /* Across the scene to the left; six pictures. */
    TASK_MOVE(0xb71b, 0x80, 0, 3, 0);
    for (;;) {
        SetAbsY(cpu, 0xb724, TASK_ANIMATION, 0xb);
        GUEST_CALL(QueueUpload(cpu, 0xb72a, 0xc366));
        SLEEP(0xb731, 1);
        GUEST_CALL(QueueUpload(cpu, 0xb738, 0xc377));
        SLEEP(0xb73f, 1);
        GUEST_CALL(QueueUpload(cpu, 0xb746, 0xc410));
        SLEEP(0xb74d, 1);
        SetAbsY(cpu, 0xb754, TASK_ANIMATION, 0xc);
        GUEST_CALL(QueueUpload(cpu, 0xb75a, 0xc366));
        SLEEP(0xb761, 1);
        GUEST_CALL(QueueUpload(cpu, 0xb768, 0xc377));
        SLEEP(0xb76f, 1);
        GUEST_CALL(QueueUpload(cpu, 0xb776, 0xc410));
        SLEEP(0xb77d, 1);
        LdaAbsY(cpu, 0xb784, TASK_LOOPS_A);
        if (!Bne(cpu, 0xb787)) SetAbsY(cpu, 0xb789, TASK_LOOPS_A, 5);
        LdaAbsY(cpu, 0xb78f, TASK_LOOPS_A);
        DecA(cpu, 0xb792);
        StaAbsY(cpu, 0xb793, TASK_LOOPS_A);
        if (Beq(cpu, 0xb796)) break;
        /* In the last rounds he hits the foe, which becomes the cup. */
        CmpImm(cpu, 0xb798, 2);
        if (!Bne(cpu, 0xb79b)) {
            LdxAbs(cpu, 0xb79d, FOE_OBJECTS);
            IncAbsX(cpu, 0xb7a0, TASK_WORD_E);
            JmpAbs(cpu, 0xb7a3);
        }
    }
    /* The last pictures before he leaves the screen. */
    SetAbsY(cpu, 0xb7a6, TASK_ANIMATION, 0xb);
    GUEST_CALL(QueueUpload(cpu, 0xb7ac, 0xc366));
    SLEEP(0xb7b3, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb7ba, 0xc377));
    SLEEP(0xb7c1, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb7c8, 0xc410));
    SLEEP(0xb7cf, 1);
    TASK_HALT(0xb7d6);
    SetAbsY(cpu, 0xb7d9, TASK_ANIMATION, 0xffff);
    SLEEP(0xb7df, 31);
    /* He comes back from the left edge. */
    TASK_PLACE(0xb7e6, 0xfff8, 0x4a);
    TASK_MOVE(0xb7ed, 0, 0, 3, 0);
    SetAbsY(cpu, 0xb7f6, TASK_ANIMATION, 9);
    GUEST_CALL(QueueUpload(cpu, 0xb7fc, 0xc366));
    SLEEP(0xb803, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb80a, 0xc377));
    SLEEP(0xb811, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb818, 0xc410));
    SLEEP(0xb81f, 1);
    SetAbsY(cpu, 0xb826, TASK_ANIMATION, 0xa);
    GUEST_CALL(QueueUpload(cpu, 0xb82c, 0xc366));
    SLEEP(0xb833, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb83a, 0xc377));
    SLEEP(0xb841, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb848, 0xc410));
    SLEEP(0xb84f, 1);
    SetAbsY(cpu, 0xb856, TASK_ANIMATION, 9);
    GUEST_CALL(QueueUpload(cpu, 0xb85c, 0xc366));
    SLEEP(0xb863, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb86a, 0xc377));
    SLEEP(0xb871, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb878, 0xc410));
    SLEEP(0xb87f, 1);
    /* The fireball turns and shrinks. */
    GUEST_CALL(QueueUpload(cpu, 0xb886, 0xc3aa));
    SLEEP(0xb88d, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb894, 0xc3bb));
    SLEEP(0xb89b, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb8a2, 0xc410));
    SLEEP(0xb8a9, 1);
    SetAbsY(cpu, 0xb8b0, TASK_ANIMATION, 0xa);
    GUEST_CALL(QueueUpload(cpu, 0xb8b6, 0xc388));
    SLEEP(0xb8bd, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb8c4, 0xc399));
    SLEEP(0xb8cb, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb8d2, 0xc410));
    SLEEP(0xb8d9, 1);
    SetAbsY(cpu, 0xb8e0, TASK_ANIMATION, 9);
    GUEST_CALL(QueueUpload(cpu, 0xb8e6, 0xc3ee));
    SLEEP(0xb8ed, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb8f4, 0xc3ff));
    SLEEP(0xb8fb, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb902, 0xc410));
    SLEEP(0xb909, 1);
    SetAbsY(cpu, 0xb910, TASK_ANIMATION, 0xa);
    GUEST_CALL(QueueUpload(cpu, 0xb916, 0xc3cc));
    SLEEP(0xb91d, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb924, 0xc3dd));
    SLEEP(0xb92b, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb932, 0xc410));
    SLEEP(0xb939, 1);
    SetAbsY(cpu, 0xb940, TASK_ANIMATION, 0xb);
    GUEST_CALL(QueueUpload(cpu, 0xb946, 0xc3ee));
    SLEEP(0xb94d, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb954, 0xc3ff));
    SLEEP(0xb95b, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb962, 0xc410));
    SLEEP(0xb969, 1);
    SetAbsY(cpu, 0xb970, TASK_ANIMATION, 0xc);
    GUEST_CALL(QueueUpload(cpu, 0xb976, 0xc388));
    SLEEP(0xb97d, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb984, 0xc399));
    SLEEP(0xb98b, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb992, 0xc410));
    SLEEP(0xb999, 1);
    SetAbsY(cpu, 0xb9a0, TASK_ANIMATION, 0xb);
    GUEST_CALL(QueueUpload(cpu, 0xb9a6, 0xc3aa));
    SLEEP(0xb9ad, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb9b4, 0xc3bb));
    SLEEP(0xb9bb, 1);
    GUEST_CALL(QueueUpload(cpu, 0xb9c2, 0xc410));
    SLEEP(0xb9c9, 1);
    /* The ability is over: normal colors, and the flames end. */
    GUEST_CALL(CopyPalette(cpu, 0xb9d0, 0xe, 0xc77a, 0x82));
    LdyDp(cpu, 0xb9dd, DP_TASK);
    IncAbs(cpu, 0xb9df, 0xd76c);
    LdaAbsY(cpu, 0xb9e2, TASK_SPRITE_BUCKET);
    StaAbs(cpu, 0xb9e5, BALL_BUCKET);
    /* A cloud of dust. */
    LdaImm(cpu, 0xb9e8, TASK_ROLL_DUST);
    GUEST_CALL(JslGuest(cpu, 0xb9eb, 0x80e526));   /* KdcHleTaskCreateScreen */
    Tyx(cpu, 0xb9ef);
    StzAbsX(cpu, 0xb9f0, TASK_WORD_H);
    StzAbs(cpu, 0xb9f3, ROLL_DUST_COUNT);
    LdyDp(cpu, 0xb9f6, DP_TASK);
    LdaAbsY(cpu, 0xb9f8, TASK_Y);
    SubImm(cpu, 0xb9fb, 6);
    StaAbsX(cpu, 0xb9ff, TASK_Y);
    LdaAbsY(cpu, 0xba02, TASK_X);
    AddImm(cpu, 0xba05, 2);
    StaAbsX(cpu, 0xba09, TASK_X);
    /* He is thrown back in an arc and rolls. */
    TASK_MOVE_PULLED(0xba0c, 0x4e, 0, 2, 0, 0xc0, 0x17);
    SetAbsY(cpu, 0xba18, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xba1e, 0xbf98));
    SLEEP(0xba25, 7);
    for (;;) {
        GUEST_CALL(QueueUpload(cpu, 0xba2c, 0xbfa1));
        SLEEP(0xba33, 3);
        GUEST_CALL(QueueUpload(cpu, 0xba3a, 0xbfaa));
        SLEEP(0xba41, 3);
        LdaAbsY(cpu, 0xba48, TASK_LOOPS_A);
        if (!Bne(cpu, 0xba4b)) SetAbsY(cpu, 0xba4d, TASK_LOOPS_A, 5);
        DecTask(cpu, 0xba53, TASK_LOOPS_A);
        if (Beq(cpu, 0xba57)) break;
        JmpAbs(cpu, 0xba59);
    }
    GUEST_CALL(QueueUpload(cpu, 0xba5c, 0xbfa1));
    SLEEP(0xba63, 3);
    /* Squashed; then a lower bounce. */
    TASK_HALT(0xba6a);
    SetAbsY(cpu, 0xba6d, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xba73, 0xbf40));
    SLEEP(0xba7a, 5);
    TASK_MOVE_PULLED(0xba81, 0x54, 0, 2, 0, 0xc0, 0x18);
    GUEST_CALL(QueueUpload(cpu, 0xba8d, 0xbf37));
    LdyDp(cpu, 0xba94, DP_TASK);
    for (;;) {
        SetAbsY(cpu, 0xba96, TASK_ANIMATION, 0);
        SLEEP(0xba9c, 1);
        IncTask(cpu, 0xbaa3, TASK_ANIMATION);
        SLEEP(0xbaa7, 1);
        LdaAbsY(cpu, 0xbaae, TASK_LOOPS_A);
        if (!Bne(cpu, 0xbab1)) SetAbsY(cpu, 0xbab3, TASK_LOOPS_A, 0xa);
        DecTask(cpu, 0xbab9, TASK_LOOPS_A);
        if (Beq(cpu, 0xbabd)) break;
        JmpAbs(cpu, 0xbabf);
    }
    /* One more, with a somersault. */
    TASK_HALT(0xbac2);
    GUEST_CALL(QueueUpload(cpu, 0xbac5, 0xbf40));
    SLEEP(0xbacc, 5);
    TASK_MOVE_PULLED(0xbad3, 0x50, 0, 2, 0, 0xc0, 0x60);
    SetAbsY(cpu, 0xbadf, TASK_ANIMATION, 7);
    GUEST_CALL(QueueUpload(cpu, 0xbae5, 0xc0e5));
    SLEEP(0xbaec, 5);
    GUEST_CALL(QueueUpload(cpu, 0xbaf3, 0xc0f6));
    SLEEP(0xbafa, 3);
    /* In the air he slows down. */
    TASK_MOVE_PULLED(0xbb01, 0x80, 0, 1, -8, 0, 0);
    GUEST_CALL(QueueUpload(cpu, 0xbb0d, 0xc107));
    SLEEP(0xbb14, 17);
    GUEST_CALL(QueueUpload(cpu, 0xbb1b, 0xc118));
    SLEEP(0xbb22, 3);
    GUEST_CALL(QueueUpload(cpu, 0xbb29, 0xc129));
    SLEEP(0xbb30, 3);
    GUEST_CALL(QueueUpload(cpu, 0xbb37, 0xc13a));
    SLEEP(0xbb3e, 3);
    /* He lands and stands. */
    TASK_MOVE(0xbb45, 0, 0, 0, 0);
    GUEST_CALL(QueueUpload(cpu, 0xbb4e, 0xc14b));
    SLEEP(0xbb55, 11);
    SetAbsY(cpu, 0xbb5c, TASK_ANIMATION, 1);
    GUEST_CALL(QueueUpload(cpu, 0xbb62, 0xbf7d));
    SLEEP(0xbb69, 31);
    /* He turns to look. */
    GUEST_CALL(QueueUpload(cpu, 0xbb70, 0xc432));
    SLEEP(0xbb77, 5);
    SetAbsY(cpu, 0xbb7e, TASK_ANIMATION, 0);
    GUEST_CALL(QueueUpload(cpu, 0xbb84, 0xbf6b));
    SLEEP(0xbb8b, 5);
    GUEST_CALL(QueueUpload(cpu, 0xbb92, 0xc43b));
    SLEEP(0xbb99, 5);
    GUEST_CALL(QueueUpload(cpu, 0xbba0, 0xbf7d));
    SLEEP(0xbba7, 31);
    /* The last pose, with a glint. */
    SetAbsY(cpu, 0xbbae, TASK_LAYOUTS, 0x8d17);
    SetAbsY(cpu, 0xbbb4, TASK_ANIMATION, 0);
    SLEEP(0xbbba, 79);
    /* Done; rest for ever. */
    IncAbs(cpu, 0xbbc1, INTRO_DONE);
    LdyDp(cpu, 0xbbc4, DP_TASK);
    SetAbsY(cpu, 0xbbc6, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0xbbcc, 0x86bbc4);
    return Rtl(cpu, 0xbbd8);
    }
}

/* $86:BBD9: Task type $C6: the Kirby on the star or in the UFO that the first Kirby's task
 * draws. TASK_WORD_B = that task. Jumps by COURSE; only solo course 7 and the two-player
 * scene of course 3 make it. */
static RecompReturn IntroRiderTask(CpuState *cpu) {
    /* One script per course. */
    GUEST_CALL(JslBody(cpu, 0xbbd9, 0x80, TaskMotionClear));
    LdaAbs(cpu, 0xbbdd, COURSE);
    CmpImm(cpu, 0xbbe0, 0x20);
    while (Bcs(cpu, 0xbbe3)) {}
    AslA(cpu, 0xbbe5);
    Tax(cpu, 0xbbe6);
    return JmpTableAway(cpu, 0xbbe7, 0xbbea);
}

/* $86:BC2A: Y = rider. The table's entry for all other courses, so probably unused: he
 * tumbles out of the cup onto the star, then falls off, spins to the ground and ends the
 * scene. */
static RecompReturn IntroRiderFallsOff(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* Hidden words: his offset from the star is zero. */
    SetAbsY(cpu, 0xbc2a, TASK_WORD_A, 0);
    StaAbsY(cpu, 0xbc30, TASK_WORD_C);
    StaAbsY(cpu, 0xbc33, TASK_WORD_D);
    SetAbsY(cpu, 0xbc36, TASK_SPRITE_BUCKET, 3);
    SetAbsY(cpu, 0xbc3c, TASK_LAYOUTS, 0xb2ab);
    SetAbsY(cpu, 0xbc42, TASK_ANIMATION, 3);
    /* Up and out of the cup. */
    GUEST_CALL(QueueUpload(cpu, 0xbc48, 0xbedf));
    LdyDp(cpu, 0xbc4f, DP_TASK);
    SetAbsY(cpu, 0xbc51, TASK_VELOCITY_X_FRACTION, 0xc000);
    SetAbsY(cpu, 0xbc57, TASK_VELOCITY_X, 0xffff);
    SetAbsY(cpu, 0xbc5d, TASK_VELOCITY_Y_FRACTION, 0x8000);
    SetAbsY(cpu, 0xbc63, TASK_VELOCITY_Y, 0xfffe);
    SLEEP(0xbc69, 3);
    GUEST_CALL(QueueUpload(cpu, 0xbc70, 0xbee8));
    LdyDp(cpu, 0xbc77, DP_TASK);
    /* At the top. */
    SetAbsY(cpu, 0xbc79, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xbc7f, TASK_VELOCITY_Y, 0);
    SLEEP(0xbc85, 5);
    GUEST_CALL(QueueUpload(cpu, 0xbc8c, 0xbef1));
    LdyDp(cpu, 0xbc93, DP_TASK);
    /* Down onto the star. */
    SetAbsY(cpu, 0xbc95, TASK_VELOCITY_Y_FRACTION, 0x5500);
    SetAbsY(cpu, 0xbc9b, TASK_VELOCITY_Y, 1);
    SetAbsY(cpu, 0xbca1, TASK_VELOCITY_X_FRACTION, 0xab00);
    SetAbsY(cpu, 0xbca7, TASK_VELOCITY_X, 0xffff);
    SLEEP(0xbcad, 5);
    /* He sits on it and follows it. */
    GUEST_CALL(QueueUpload(cpu, 0xbcb4, 0xbefa));
    LdyDp(cpu, 0xbcbb, DP_TASK);
    SetAbsY(cpu, 0xbcbd, TASK_ANIMATION, 1);
    SetAbsY(cpu, 0xbcc3, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xbcc9, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xbccc, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xbccf, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xbcd2, TASK_SPRITE_BUCKET, 2);
    SetTaskUpdate(cpu, 0xbcd8, 0x84a8b1);   /* StarRideFollow */
    SLEEP(0xbce4, 19);
    /* He falls off; his shadow waits below. */
    SetAbsY(cpu, 0xbceb, TASK_CALLBACK_PC, 0);
    LdaImm(cpu, 0xbcf1, TASK_INTRO_DROP_SHADOW);
    GUEST_CALL(JslGuest(cpu, 0xbcf4, 0x80e526));   /* KdcHleTaskCreateScreen */
    SetAbsY(cpu, 0xbcf8, TASK_Y, 0x8e);
    SetAbsY(cpu, 0xbcfe, TASK_WORD_A, 0);
    LdaDp(cpu, 0xbd04, DP_TASK);
    StaAbsY(cpu, 0xbd06, TASK_WORD_B);
    Tay(cpu, 0xbd09);
    SetTaskDraw(cpu, 0xbd0a, 0x80e974);   /* TaskMotionDrawScreen */
    SetAbsY(cpu, 0xbd16, TASK_LAYOUTS, 0xb327);
    /* The fall, in an arc. */
    TASK_MOVE_PULLED(0xbd1c, 0x50, 0, 1, 0, 0xc0, 0x14);
    LdaAbsY(cpu, 0xbd28, TASK_X);
    SubImm(cpu, 0xbd2b, 8);
    StaAbsY(cpu, 0xbd2f, TASK_X);
    SetAbsY(cpu, 0xbd32, TASK_WORD_H, 1);
    for (;;) {
        /* Eight pictures of a spin; twice. */
        GUEST_CALL(QueueUpload(cpu, 0xbd38, 0xbf0c));
        LdyDp(cpu, 0xbd3f, DP_TASK);
        SHOW_FRAME(0xbd41, 1, 3);
        GUEST_CALL(QueueUpload(cpu, 0xbd46, 0xbf15));
        LdyDp(cpu, 0xbd4d, DP_TASK);
        SHOW_FRAME(0xbd4f, 0, 3);
        GUEST_CALL(QueueUpload(cpu, 0xbd54, 0xbf0c));
        LdyDp(cpu, 0xbd5b, DP_TASK);
        SHOW_FRAME(0xbd5d, 0, 3);
        GUEST_CALL(QueueUpload(cpu, 0xbd62, 0xbf03));
        LdyDp(cpu, 0xbd69, DP_TASK);
        SHOW_FRAME(0xbd6b, 0, 3);
        GUEST_CALL(QueueUpload(cpu, 0xbd70, 0xbf0c));
        LdyDp(cpu, 0xbd77, DP_TASK);
        SHOW_FRAME(0xbd79, 2, 3);
        GUEST_CALL(QueueUpload(cpu, 0xbd7e, 0xbf15));
        LdyDp(cpu, 0xbd85, DP_TASK);
        SHOW_FRAME(0xbd87, 2, 3);
        GUEST_CALL(QueueUpload(cpu, 0xbd8c, 0xbf0c));
        LdyDp(cpu, 0xbd93, DP_TASK);
        SHOW_FRAME(0xbd95, 3, 3);
        LdaAbsY(cpu, 0xbd9a, TASK_WORD_H);
        DecA(cpu, 0xbd9d);
        StaAbsY(cpu, 0xbd9e, TASK_WORD_H);
        if (Bmi(cpu, 0xbda1)) break;
        GUEST_CALL(QueueUpload(cpu, 0xbda3, 0xbf03));
        LdyDp(cpu, 0xbdaa, DP_TASK);
        SHOW_FRAME(0xbdac, 1, 3);
        JmpAbs(cpu, 0xbdb1);
    }
    /* He hits the ground and shakes. */
    TASK_HALT(0xbdb4);
    TASK_PULLED(0xbdb7, 0xc0, 0);
    GUEST_CALL(QueueUpload(cpu, 0xbdbd, 0xbf03));
    LdyDp(cpu, 0xbdc4, DP_TASK);
    SetAbsY(cpu, 0xbdc6, TASK_ANIMATION, 1);
    LdaAbsY(cpu, 0xbdcc, TASK_Y);
    StaAbsY(cpu, 0xbdcf, TASK_WORD_D);
    AddImm(cpu, 0xbdd2, 2);
    StaAbsY(cpu, 0xbdd6, TASK_Y);
    SLEEP(0xbdd9, 1);
    LdaAbsY(cpu, 0xbde0, TASK_WORD_D);
    StaAbsY(cpu, 0xbde3, TASK_Y);
    SLEEP(0xbde6, 47);
    SLEEP(0xbded, 29);
    SLEEP(0xbdf4, 29);
    /* Done; rest for ever. */
    IncAbs(cpu, 0xbdfb, INTRO_DONE);
    LdyDp(cpu, 0xbdfe, DP_TASK);
    SetAbsY(cpu, 0xbe00, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0xbe06, 0x86bdfe);
    return Rtl(cpu, 0xbe12);
    }
}

/* $86:BE13: Y = rider (two-player scene of course 3). Kirby tumbles out of the cup in three
 * pictures, lands on the star and stays on it. */
static RecompReturn IntroRiderOnStar(CpuState *cpu) {
    GUEST_RESUMABLE {
    /* His offset from the star is zero. */
    SetAbsY(cpu, 0xbe13, TASK_WORD_C, 0);
    StaAbsY(cpu, 0xbe19, TASK_WORD_D);
    SetAbsY(cpu, 0xbe1c, TASK_SPRITE_BUCKET, 3);
    SetAbsY(cpu, 0xbe22, TASK_LAYOUTS, 0xb2ab);
    SetAbsY(cpu, 0xbe28, TASK_ANIMATION, 3);
    /* Up and out of the cup. */
    GUEST_CALL(QueueUpload(cpu, 0xbe2e, 0xbedf));
    LdyDp(cpu, 0xbe35, DP_TASK);
    SetAbsY(cpu, 0xbe37, TASK_VELOCITY_X_FRACTION, 0xc000);
    SetAbsY(cpu, 0xbe3d, TASK_VELOCITY_X, 0xffff);
    SetAbsY(cpu, 0xbe43, TASK_VELOCITY_Y_FRACTION, 0x8000);
    SetAbsY(cpu, 0xbe49, TASK_VELOCITY_Y, 0xfffe);
    SLEEP(0xbe4f, 3);
    GUEST_CALL(QueueUpload(cpu, 0xbe56, 0xbee8));
    LdyDp(cpu, 0xbe5d, DP_TASK);
    /* At the top. */
    SetAbsY(cpu, 0xbe5f, TASK_VELOCITY_Y_FRACTION, 0);
    SetAbsY(cpu, 0xbe65, TASK_VELOCITY_Y, 0);
    SLEEP(0xbe6b, 5);
    GUEST_CALL(QueueUpload(cpu, 0xbe72, 0xbef1));
    LdyDp(cpu, 0xbe79, DP_TASK);
    /* Down onto the star. */
    SetAbsY(cpu, 0xbe7b, TASK_VELOCITY_Y_FRACTION, 0x5500);
    SetAbsY(cpu, 0xbe81, TASK_VELOCITY_Y, 1);
    SetAbsY(cpu, 0xbe87, TASK_VELOCITY_X_FRACTION, 0xab00);
    SetAbsY(cpu, 0xbe8d, TASK_VELOCITY_X, 0xffff);
    SLEEP(0xbe93, 5);
    /* He sits on it and follows it. */
    GUEST_CALL(QueueUpload(cpu, 0xbe9a, 0xbefa));
    LdyDp(cpu, 0xbea1, DP_TASK);
    SetAbsY(cpu, 0xbea3, TASK_ANIMATION, 1);
    SetAbsY(cpu, 0xbea9, TASK_VELOCITY_X, 0);
    StaAbsY(cpu, 0xbeaf, TASK_VELOCITY_Y);
    StaAbsY(cpu, 0xbeb2, TASK_VELOCITY_X_FRACTION);
    StaAbsY(cpu, 0xbeb5, TASK_VELOCITY_Y_FRACTION);
    SetAbsY(cpu, 0xbeb8, TASK_SPRITE_BUCKET, 2);
    SetTaskUpdate(cpu, 0xbebe, 0x84a8b1);   /* StarRideFollow */
    LdyDp(cpu, 0xbeca, DP_TASK);
    /* Rest; the update routine keeps him on the star. */
    SetAbsY(cpu, 0xbecc, TASK_DELAY, 0x7fff);
    SetTaskResume(cpu, 0xbed2, 0x86beca);
    return Rtl(cpu, 0xbede);
    }
}

const KdcRoutine kdc_intro_solo_b_routines[] = {
    { 0x86a539, 3, 0, IntroSolo1Scene, RESUMES(0xa589, 0xa59a, 0xa5a8, 0xa5c4, 0xa5d5, 0xa5e3,
        0xa5ff, 0xa60f, 0xa625, 0xa63b, 0xa651, 0xa665, 0xa679, 0xa68d, 0xa6a1, 0xa6b5, 0xa6cb,
        0xa6e1, 0xa6f7, 0xa719, 0xa727, 0xa735, 0xa743, 0xa751, 0xa761, 0xa784, 0xa792, 0xa7ae,
        0xa7ee, 0xa7f5, 0xa824, 0xa83a, 0xa85f, 0xa884, 0xa8a1, 0xa8be, 0xa8db, 0xa8f8, 0xa915,
        0xa93a, 0xa95f, 0xa984, 0xa9b4, 0xa9bb, 0xa9c2, 0xaa01, 0xaa1d, 0xaa30) },
    { 0x86aa48, 3, 0, IntroParasolHeldDraw, NULL },
    { 0x86aa61, 0, 0, IntroSolo5Scene, RESUMES(0xaa90, 0xaaa9, 0xaabc, 0xaad3, 0xaae1, 0xaaef,
        0xaafd, 0xab0b, 0xab19, 0xab27, 0xab3a, 0xab48, 0xab56, 0xab64, 0xab72, 0xab80, 0xab8e,
        0xabbb, 0xabcf, 0xabe0, 0xabf6, 0xac0a, 0xac21, 0xac2f, 0xac40, 0xac6c, 0xac7a, 0xac8b,
        0xacb6, 0xacfd, 0xad0b, 0xad19, 0xad66, 0xad74, 0xad82, 0xadd7, 0xade5, 0xadf3, 0xae1b,
        0xae29, 0xae37, 0xae75, 0xae8f, 0xaeab, 0xaec5, 0xaedf, 0xaef9, 0xaf13, 0xaf2f) },
    { 0x86af44, 3, 0, IntroSolo2Scene, RESUMES(0xafdf, 0xaff0, 0xaffe, 0xb01a, 0xb024, 0xb043,
        0xb059, 0xb06f, 0xb085, 0xb09b, 0xb0b1, 0xb0c7, 0xb0dd, 0xb12f, 0xb172, 0xb18e, 0xb1aa,
        0xb1c7, 0xb1d5, 0xb1f1, 0xb201, 0xb218, 0xb226, 0xb242, 0xb25b, 0xb28e, 0xb295, 0xb2ac,
        0xb2ba, 0xb2d1, 0xb2d6, 0xb2e1, 0xb2e6, 0xb305, 0xb31c, 0xb33d, 0xb357, 0xb372, 0xb379,
        0xb380, 0xb3a8, 0xb3b9, 0xb3c7) },
    { 0x86b3e0, 3, 0, IntroAbilityStartFar, NULL },
    { 0x86b3e4, 2, 0, IntroAbilityStart, NULL },
    { 0x86b40e, 2, 0, IntroHighJumpStart, NULL },
    { 0x86b48f, 2, 0, IntroSparkStart, NULL },
    { 0x86b520, 3, 0, IntroAbilityUpdate, NULL },
    { 0x86b543, 3, 0, IntroSolo6Scene, RESUMES(0xb58d, 0xb598, 0xb5bd, 0xb5df, 0xb5ea, 0xb5fa,
        0xb610, 0xb626, 0xb63c, 0xb650, 0xb664, 0xb678, 0xb68c, 0xb6a0, 0xb6b6, 0xb6cc, 0xb6e2,
        0xb738, 0xb746, 0xb754, 0xb768, 0xb776, 0xb784, 0xb7ba, 0xb7c8, 0xb7d6, 0xb7e6, 0xb80a,
        0xb818, 0xb826, 0xb83a, 0xb848, 0xb856, 0xb86a, 0xb878, 0xb886, 0xb894, 0xb8a2, 0xb8b0,
        0xb8c4, 0xb8d2, 0xb8e0, 0xb8f4, 0xb902, 0xb910, 0xb924, 0xb932, 0xb940, 0xb954, 0xb962,
        0xb970, 0xb984, 0xb992, 0xb9a0, 0xb9b4, 0xb9c2, 0xb9d0, 0xba2c, 0xba3a, 0xba48, 0xba6a,
        0xba81, 0xbaa3, 0xbaae, 0xbad3, 0xbaf3, 0xbb01, 0xbb1b, 0xbb29, 0xbb37, 0xbb45, 0xbb5c,
        0xbb70, 0xbb7e, 0xbb92, 0xbba0, 0xbbae, 0xbbc1) },
    { 0x86bbd9, 0, 0, IntroRiderTask, NULL },
    { 0x86bc2a, 3, 0, IntroRiderFallsOff, RESUMES(0xbc70, 0xbc8c, 0xbcb4, 0xbceb, 0xbd46, 0xbd54,
        0xbd62, 0xbd70, 0xbd7e, 0xbd8c, 0xbd9a, 0xbdb1, 0xbde0, 0xbded, 0xbdf4, 0xbdfb) },
    { 0x86be13, 3, 0, IntroRiderOnStar, RESUMES(0xbe56, 0xbe72, 0xbe9a) },
};
const unsigned kdc_intro_solo_b_routine_count =
    sizeof(kdc_intro_solo_b_routines) / sizeof(kdc_intro_solo_b_routines[0]);

/* Building the things that stand on a course, $82:B2EB-$82:BDBB and $82:EEED-$82:EF22.
 *
 * Every cell has a floor kind. Kinds that need a task of their own (foes, Gordos, the cup,
 * switches, warps...) become objects: up to 32, with a number, a cell, a height and the
 * task that draws them. $ABB8 maps a cell to its object. docs/course-setup.md and
 * docs/special-floors.md. */
#include "decomp_course_scenes.h"
#include "decomp_shot_state.h"

enum {
    ALL_CELLS_BUSY = 0x004b,                     /* set while the registry is rebuilt */
    KIND_COUNTS = 0xb3b8,                        /* one byte per floor kind */
    SKY_SWITCH_COUNTS = 0xb410, SPINNER_SWITCH_COUNTS = 0xb412, WATER_SWITCH_COUNTS = 0xb414,
    KRACKO_COUNTS_A = 0xb464, KRACKO_COUNTS_B = 0xb466,
    OBJECT_SCREEN_X = 0xb638, OBJECT_SCREEN_Y = 0xb678,
    MOVING_FLOOR = 0xb6fa,                       /* 0 none, 1 belts, 2 water */
    WARP_A_X = 0xb6fc, WARP_A_Y = 0xb706,        /* cells of the four kinds of warp */
    WARP_B_X = 0xb70e, WARP_B_Y = 0xb718,
    WARP_C_X = 0xb720, WARP_C_Y = 0xb72a,
    WARP_D_X = 0xb732, WARP_D_Y = 0xb73c,

    FOE_ART_LOADED = 0x4dda,                     /* one byte per kind of foe, 24 in all */
    FOE_ART_NUMBER = 0x695a, NEXT_FOE_ART_NUMBER = 0x6972,
    FOE_COUNT = 0x6a08, SCREEN_FLIP_HEIGHT = 0x8b9a, TASK_ART_SLOT = 0x5b1c,

    /* Floor kinds; docs/special-floors.md. */
    KIND_BOOSTER = 0x18, KIND_BELT = 0x30, KIND_FOE = 0x40, KIND_GORDO = 0x80,
    KIND_GORDO_BOBS = 0x90, KIND_GORDO_STAYS = 0xa2, KIND_KRACKO = 0xac, KIND_WARP = 0xb0,
    KIND_WATER = 0x60,

    /* Task types. */
    TASK_BELTS = 0x70, TASK_WATER = 0x71, TASK_WARPS = 0x72, TASK_BOOSTERS = 0x73,
    TASK_SKY_SWITCH = 0x74, TASK_SPINNER_SWITCH = 0x75, TASK_WATER_SWITCH = 0x76,
    TASK_FOE_ART = 0x77, TASK_SPINNERS = 0x7f, TASK_MAP_FOE = 0xc3,

    /* Directions in which a piece of Gordo path is open. */
    PATH_UP = 1, PATH_RIGHT = 2, PATH_DOWN = 4, PATH_LEFT = 8,
};

/* Height of a cell's floor above its elevation, by shape. */
#define SHAPE_HEIGHTS 0x82b477u
/* By kind of foe, from $40: bytes, then words with the address of its sprite layout, the
 * pieces it is copied from, and its upload list. */
#define FOE_BEHAVIORS 0x82b6ebu
#define FOE_PLAYERS 0x82b703u
#define FOE_ART_SLOTS 0x82b761u
#define FOE_LAYOUT_ENTRIES 0x82b7d2u
#define FOE_LAYOUT_BYTES 0x82b7eau
#define FOE_LAYOUTS 0x82b802u
#define FOE_LAYOUT_PIECES 0x82b832u
#define FOE_UPLOADS 0x82b90fu
#define FOE_ART_TOP 0x82b93fu
#define FOE_ART_BOTTOM 0x82b96fu
#define FOE_ART_BANKS 0x82b99fu
#define PATH_KINDS 0x82bb82u                     /* by open directions */
#define PATH_OPENINGS 0x82bb8bu                  /* by kind, from $80 */
/* Task type by floor kind. $FFFF: no object, but a warp is noted. $8000: no task. */
#define OBJECT_TASKS 0x82bdbcu
#define BALL_CELL_UPDATE 0x819479u

/* Still lifted, or in another unit without a header for it. */
RecompReturn Routine_84dd34(CpuState *cpu);
RecompReturn Routine_8597ba(CpuState *cpu);

static RecompReturn ObjectAdd(CpuState *cpu);
static RecompReturn WarpAdd(CpuState *cpu);
static RecompReturn FoesBuild(CpuState *cpu);
static RecompReturn GordosBuild(CpuState *cpu);
static RecompReturn GordoPathsJoin(CpuState *cpu);
static RecompReturn BoostersBuild(CpuState *cpu);
static RecompReturn ObjectPlace(CpuState *cpu);
static RecompReturn ObjectHeight(CpuState *cpu);
static RecompReturn FoeArtLoad(CpuState *cpu);
static RecompReturn FoeCellShape(CpuState *cpu);
static RecompReturn FoeLayoutBuild(CpuState *cpu);
static RecompReturn FoeArtUpload(CpuState *cpu);
static RecompReturn GordoPathJoin(CpuState *cpu);
static RecompReturn PathOpenings(CpuState *cpu);
static RecompReturn PathJoinUp(CpuState *cpu);
static RecompReturn PathJoinRight(CpuState *cpu);
static RecompReturn PathJoinDown(CpuState *cpu);
static RecompReturn PathJoinLeft(CpuState *cpu);
static RecompReturn SpinnerBuild(CpuState *cpu);
static RecompReturn AnyKindBetween(CpuState *cpu);

/* $82:B2EB: scan the floor kinds of the whole course from the right end of each row, count
 * them, and make an object or a warp of each that needs one. Scratch: $00/$02 cell column and
 * row, $08/$0A width and height, $0C kind, $0E objects so far, $10 cell, $20-$26 warps so far. */
RecompReturn ObjectsBuild(CpuState *cpu) {
    IncAbs(cpu, 0xb2eb, ALL_CELLS_BUSY);
    /* No kinds counted, no cell with an object, and all object records empty. */
    StzAbs(cpu, 0xb2ee, KIND_COUNTS);
    LdxImm(cpu, 0xb2f1, 0xb3b8);
    LdyImm(cpu, 0xb2f4, 0xb3b9);
    LdaImm(cpu, 0xb2f7, 0xfe);
    Mvn(cpu, 0xb2fa, 0x7e, 0x7e);
    LdxImm(cpu, 0xb2fd, 0xabb8);
    SetAbsX(cpu, 0xb300, 0x00, 0xffff);
    Txy(cpu, 0xb306);
    Iny(cpu, 0xb307);
    LdaImm(cpu, 0xb308, 0x7ff);
    Mvn(cpu, 0xb30b, 0x7e, 0x7e);
    LdxImm(cpu, 0xb30e, 0xb3b8);
    StzAbsX(cpu, 0xb311, 0x00);
    Txy(cpu, 0xb314);
    Iny(cpu, 0xb315);
    LdaImm(cpu, 0xb316, 0x2fe);
    Mvn(cpu, 0xb319, 0x7e, 0x7e);
    StzDp(cpu, 0xb31c, 0x0e);
    StzDp(cpu, 0xb31e, 0x02);
    for (unsigned i = 0; i < 4; ++i)
        StzDp(cpu, (uint16_t)(0xb320 + 2 * i), (uint16_t)(0x20 + 2 * i));
    LdaAbs(cpu, 0xb328, COURSE_HEIGHT);
    StaDp(cpu, 0xb32b, 0x0a);
    LdaAbs(cpu, 0xb32d, COURSE_WIDTH);
    StaDp(cpu, 0xb330, 0x08);
    DecA(cpu, 0xb332);
    StaDp(cpu, 0xb333, 0x00);
    StaDp(cpu, 0xb335, 0x10);
    Tax(cpu, 0xb337);
    for (;;) {
        LdaAbsX(cpu, 0xb338, CELL_FLOOR_KINDS);
        AndImm(cpu, 0xb33b, 0xff);
        if (!Beq(cpu, 0xb33e)) {
            /* A cell with a kind. */
            StaDp(cpu, 0xb340, 0x0c);
            StxDp(cpu, 0xb342, 0x10);
            Tax(cpu, 0xb344);
            IncAbsX(cpu, 0xb345, KIND_COUNTS);
            LdaWordTable(cpu, 0xb348, OBJECT_TASKS);
            CmpImm(cpu, 0xb34e, 0xffff);
            if (!Beq(cpu, 0xb351)) {
                GUEST_CALL(JsrBody(cpu, 0xb353, ObjectAdd));
                Bra(cpu, 0xb356);
            } else {
                GUEST_CALL(JsrBody(cpu, 0xb358, WarpAdd));
            }
            LdxDp(cpu, 0xb35b, 0x10);
        }
        Dex(cpu, 0xb35d);
        DecDp(cpu, 0xb35e, 0x00);
        if (!Bpl(cpu, 0xb360)) {
            /* The next row, from its right end. */
            Txa(cpu, 0xb362);
            AddDp(cpu, 0xb363, 0x08);
            AddDp(cpu, 0xb366, 0x08);
            Tax(cpu, 0xb369);
            StaDp(cpu, 0xb36a, 0x10);
            LdaDp(cpu, 0xb36c, 0x08);
            DecA(cpu, 0xb36e);
            StaDp(cpu, 0xb36f, 0x00);
            IncDp(cpu, 0xb371, 0x02);
            LdaDp(cpu, 0xb373, 0x02);
            CmpDp(cpu, 0xb375, 0x0a);
            if (Beq(cpu, 0xb377)) break;
            JmpAbs(cpu, 0xb379);
        }
    }
    /* End marks behind the objects and the warps. */
    LdaDp(cpu, 0xb37c, 0x0e);
    CmpImm(cpu, 0xb37e, 0x1f);
    if (!Bcs(cpu, 0xb381)) {
        AslA(cpu, 0xb383);
        Tax(cpu, 0xb384);
        SetAbsX(cpu, 0xb385, OBJECT_KIND, 0xffff);
        LdxDp(cpu, 0xb38b, 0x20);
        StaAbsX(cpu, 0xb38d, WARP_A_X);
        LdxDp(cpu, 0xb390, 0x22);
        StaAbsX(cpu, 0xb392, WARP_B_X);
        LdxDp(cpu, 0xb395, 0x24);
        StaAbsX(cpu, 0xb397, WARP_C_X);
        LdxDp(cpu, 0xb39a, 0x26);
        StaAbsX(cpu, 0xb39c, WARP_D_X);
    }
    GUEST_CALL(JsrBody(cpu, 0xb39f, FoesBuild));
    GUEST_CALL(JsrBody(cpu, 0xb3a2, GordosBuild));
    GUEST_CALL(JsrBody(cpu, 0xb3a5, GordoPathsJoin));
    GUEST_CALL(JsrBody(cpu, 0xb3a8, BoostersBuild));
    StzAbs(cpu, 0xb3ab, ALL_CELLS_BUSY);
    return Rtl(cpu, 0xb3ae);
}

/* $82:B3AF: A = task type. Create the task and write the object's record. */
static RecompReturn ObjectAdd(CpuState *cpu) {
    Pha(cpu, 0xb3af);
    GUEST_CALL(JsrBody(cpu, 0xb3b0, ObjectPlace));
    Pla(cpu, 0xb3b3);
    CmpImm(cpu, 0xb3b4, 0x8000);
    if (!Beq(cpu, 0xb3b7)) {
        LdxAbs(cpu, 0xb3b9, WORLD_X);
        LdyAbs(cpu, 0xb3bc, WORLD_Y);
        GUEST_CALL(JslGuest(cpu, 0xb3bf, TASK_CREATE_WORLD_FLIPPED));
        SetAbsY(cpu, 0xb3c3, TASK_PRIORITY, 4);
        LdaDp(cpu, 0xb3c9, 0x0e);
        AslA(cpu, 0xb3cb);
        Tax(cpu, 0xb3cc);
        Tya(cpu, 0xb3cd);
        StaAbsX(cpu, 0xb3ce, OBJECT_TASK);
        LdaAbsY(cpu, 0xb3d1, TASK_SCREEN_X);
        StaAbsX(cpu, 0xb3d4, OBJECT_SCREEN_X);
        LdaAbsY(cpu, 0xb3d7, TASK_SCREEN_Y);
        StaAbsX(cpu, 0xb3da, OBJECT_SCREEN_Y);
        Bra(cpu, 0xb3dd);
    } else {
        /* Only the registry entry. */
        LdaDp(cpu, 0xb3df, 0x0e);
        AslA(cpu, 0xb3e1);
        Tax(cpu, 0xb3e2);
        SetAbsX(cpu, 0xb3e3, OBJECT_TASK, 0xffff);
        LdaAbs(cpu, 0xb3e9, WORLD_X);
        StaAbsX(cpu, 0xb3ec, OBJECT_SCREEN_X);
        LdaAbs(cpu, 0xb3ef, SCREEN_FLIP_HEIGHT);
        SubAbs(cpu, 0xb3f2, WORLD_Y);
        StaAbsX(cpu, 0xb3f6, OBJECT_SCREEN_Y);
    }
    LdaDp(cpu, 0xb3f9, 0x00);
    StaAbsX(cpu, 0xb3fb, OBJECT_X);
    LdaDp(cpu, 0xb3fe, 0x02);
    StaAbsX(cpu, 0xb400, OBJECT_Y);
    LdaDp(cpu, 0xb403, 0x04);
    StaAbsX(cpu, 0xb405, OBJECT_Z_FRACTION);
    LdaDp(cpu, 0xb408, 0x06);
    StaAbsX(cpu, 0xb40a, OBJECT_Z_LEVEL);
    LdaDp(cpu, 0xb40d, 0x0c);
    StaAbsX(cpu, 0xb40f, OBJECT_KIND);
    IncDp(cpu, 0xb412, 0x0e);
    /* Enter the object in the cell map. */
    Txy(cpu, 0xb414);
    LdaDp(cpu, 0xb415, 0x02);
    Xba(cpu, 0xb417);
    OraDp(cpu, 0xb418, 0x08);
    StaLong(cpu, 0xb41a, WRMPYA);
    LdaDp(cpu, 0xb41e, 0x00);
    AddLong(cpu, 0xb420, RDMPYL);
    Tax(cpu, 0xb425);
    Tya(cpu, 0xb426);
    Sep(cpu, 0xb427, 0x20);
    StaAbsX(cpu, 0xb429, CELL_OBJECT);
    Rep(cpu, 0xb42c, 0x20);
    return Rts(cpu, 0xb42e);
}

/* $82:B42F: height and place on the screen of the object in cell $00/$02. */
static RecompReturn ObjectPlace(CpuState *cpu) {
    StzDp(cpu, 0xb42f, 0x40);
    StzDp(cpu, 0xb431, 0x44);
    LdaDp(cpu, 0xb433, 0x00);
    StaDp(cpu, 0xb435, 0x42);
    LdaDp(cpu, 0xb437, 0x02);
    StaDp(cpu, 0xb439, 0x46);
    GUEST_CALL(JsrBody(cpu, 0xb43b, ObjectHeight));
    LdaDp(cpu, 0xb43e, 0x04);
    StaDp(cpu, 0xb440, 0x48);
    LdaDp(cpu, 0xb442, 0x06);
    StaDp(cpu, 0xb444, 0x4a);
    GUEST_CALL(JslGuest(cpu, 0xb446, WORLD_TO_SCREEN));
    return Rts(cpu, 0xb44a);
}

/* $82:B44B: $04/$06 = height of the floor of cell $10: its elevation, plus the middle of its
 * shape. */
static RecompReturn ObjectHeight(CpuState *cpu) {
    LdxDp(cpu, 0xb44b, 0x10);
    LdaAbsX(cpu, 0xb44d, CELL_ELEVATIONS);
    AndImm(cpu, 0xb450, 0xff);
    LdxImm(cpu, 0xb453, 0x5a82);
    GUEST_CALL(JslGuest(cpu, 0xb456, MULTIPLY_MIXED));
    LdxDp(cpu, 0xb45a, 0x10);
    LdaAbsX(cpu, 0xb45c, CELL_SHAPES);
    AndImm(cpu, 0xb45f, 0xff);
    LdaWordTable(cpu, 0xb462, SHAPE_HEIGHTS);
    AddAbs(cpu, 0xb468, PRODUCT);
    StaDp(cpu, 0xb46c, 0x04);
    LdaImm(cpu, 0xb46e, 0);
    AdcAbs(cpu, 0xb471, PRODUCT_HIGH);
    StaDp(cpu, 0xb474, 0x06);
    return Rts(cpu, 0xb476);
}

/* $82:B497: the foes on the course map, from a list at Y:A. An entry is a kind with a second
 * byte, a delay and a place. Ends at a negative word. */
RecompReturn MapFoesBuild(CpuState *cpu) {
    StaDp(cpu, 0xb497, 0x00);
    StyDp(cpu, 0xb499, 0x02);
    StzDp(cpu, 0xb49b, 0x04);
    StzAbs(cpu, 0xb49d, FOE_COUNT);
    StzDp(cpu, 0xb4a0, 0x40);
    StzDp(cpu, 0xb4a2, 0xbe);
    StzDp(cpu, 0xb4a4, 0x42);
    for (unsigned i = 0; i < 12; ++i)
        StzAbs(cpu, (uint16_t)(0xb4a6 + 3 * i), (uint16_t)(FOE_ART_LOADED + 2 * i));
    for (unsigned i = 0; i < 12; ++i)
        StzAbs(cpu, (uint16_t)(0xb4ca + 3 * i), (uint16_t)(FOE_ART_NUMBER + 2 * i));
    SetAbs(cpu, 0xb4ee, NEXT_FOE_ART_NUMBER, 1);
    SetDp(cpu, 0xb4f4, 0x56, 0x20);
    for (;;) {
        /* The list holds kind and extra byte, delay, X and Y. */
        LdyAbs(cpu, 0xb4f9, FOE_COUNT);
        LdaDpLongY(cpu, 0xb4fc, 0x00);
        if (!Bpl(cpu, 0xb4fe)) {
            JmpAbs(cpu, 0xb500);
            break;
        }
        Iny(cpu, 0xb503);
        Iny(cpu, 0xb504);
        Tax(cpu, 0xb505);
        AndImm(cpu, 0xb506, 0xff);
        StaDp(cpu, 0xb509, 0x54);
        Txa(cpu, 0xb50b);
        Xba(cpu, 0xb50c);
        AndImm(cpu, 0xb50d, 0xff);
        StaDp(cpu, 0xb510, 0xb8);
        LdaDpLongY(cpu, 0xb512, 0x00);
        Iny(cpu, 0xb514);
        Iny(cpu, 0xb515);
        StaDp(cpu, 0xb516, 0x58);
        LdaDpLongY(cpu, 0xb518, 0x00);
        Iny(cpu, 0xb51a);
        Iny(cpu, 0xb51b);
        SubImm(cpu, 0xb51c, 0x20);
        Tax(cpu, 0xb520);
        LdaDpLongY(cpu, 0xb521, 0x00);
        Iny(cpu, 0xb523);
        Iny(cpu, 0xb524);
        StyAbs(cpu, 0xb525, FOE_COUNT);
        SubImm(cpu, 0xb528, 0xfffc);
        Tay(cpu, 0xb52c);
        LdaImm(cpu, 0xb52d, TASK_MAP_FOE);
        GUEST_CALL(JslGuest(cpu, 0xb530, TASK_CREATE_WORLD));
        StyDp(cpu, 0xb534, 0x52);
        Tya(cpu, 0xb536);
        LdxDp(cpu, 0xb537, 0x04);
        StaAbsX(cpu, 0xb539, FOE_OBJECTS);
        Inx(cpu, 0xb53c);
        Inx(cpu, 0xb53d);
        StxDp(cpu, 0xb53e, 0x04);
        LdaDp(cpu, 0xb540, 0xb8);
        StaAbsY(cpu, 0xb542, TASK_Y_CELL);
        LdaDp(cpu, 0xb545, 0x54);
        SubImm(cpu, 0xb547, 0x40);
        LdaWordTable(cpu, 0xb54b, FOE_BEHAVIORS);
        AndImm(cpu, 0xb551, 0xff);
        StaAbsY(cpu, 0xb554, TASK_WORD_B);
        Tyx(cpu, 0xb557);
        StzAbsX(cpu, 0xb558, TASK_ART_SLOT);
        SetAbsY(cpu, 0xb55b, TASK_WORD_A, 0);
        LdaDp(cpu, 0xb561, 0x58);
        StaAbsY(cpu, 0xb563, TASK_WORD_C);
        LdaDp(cpu, 0xb566, 0x54);
        SubImm(cpu, 0xb568, 0x4d);
        if (!Bmi(cpu, 0xb56c)) {
            Tax(cpu, 0xb56e);
            LdaLongX(cpu, 0xb56f, FOE_PLAYERS);
            AndImm(cpu, 0xb573, 7);
            StaAbsY(cpu, 0xb576, TASK_ART_SLOT);
        }
        LdaDp(cpu, 0xb579, 0x54);
        /* Kinds $50-$52 are $4D-$4F again, for the other player. */
        CmpImm(cpu, 0xb57b, 0x50);
        if (!Bcc(cpu, 0xb57e)) {
            CmpImm(cpu, 0xb580, 0x53);
            if (!Bcs(cpu, 0xb583)) {
                SubImm(cpu, 0xb585, 0x50);
                AddImm(cpu, 0xb589, 0x4d);
            }
        }
        StaDp(cpu, 0xb58d, 0x54);
        SubImm(cpu, 0xb58f, 0x40);
        StaDp(cpu, 0xb593, 0x44);
        LdyDp(cpu, 0xb595, 0x52);
        StaAbsY(cpu, 0xb597, TASK_Y_FRACTION);
        GUEST_CALL(JsrBody(cpu, 0xb59a, FoeArtLoad));
        LdxDp(cpu, 0xb59d, 0x44);
        LdaAbsX(cpu, 0xb59f, FOE_ART_NUMBER);
        AndImm(cpu, 0xb5a2, 0xff);
        if (Bne(cpu, 0xb5a5)) break;
        Sep(cpu, 0xb5a7, 0x20);
        LdaAbs(cpu, 0xb5a9, NEXT_FOE_ART_NUMBER);
        StaAbsX(cpu, 0xb5ac, FOE_ART_NUMBER);
        IncAbs(cpu, 0xb5af, NEXT_FOE_ART_NUMBER);
        Rep(cpu, 0xb5b2, 0x20);
        JmpAbs(cpu, 0xb5b4);
    }
    GUEST_CALL(CreateTask(cpu, 0xb5b7, TASK_FOE_ART));
    return Rtl(cpu, 0xb5be);
}

/* $82:B5BF: give every foe object, kinds $40-$57, its behavior and its picture. */
static RecompReturn FoesBuild(CpuState *cpu) {
    LdxImm(cpu, 0xb5bf, 0x1e);
    LdaImm(cpu, 0xb5c2, 0xffff);
    do {
        StaAbsX(cpu, 0xb5c5, FOE_OBJECTS);
        Dex(cpu, 0xb5c8);
        Dex(cpu, 0xb5c9);
    } while (Bpl(cpu, 0xb5ca));
    LdyImm(cpu, 0xb5cc, 0);
    LdxImm(cpu, 0xb5cf, 0);
    StxAbs(cpu, 0xb5d2, FOE_COUNT);
    StxDp(cpu, 0xb5d5, 0x40);
    StxDp(cpu, 0xb5d7, 0xbe);
    StxDp(cpu, 0xb5d9, 0x42);
    for (unsigned i = 0; i < 12; ++i)
        StxAbs(cpu, (uint16_t)(0xb5db + 3 * i), (uint16_t)(FOE_ART_LOADED + 2 * i));
    for (unsigned i = 0; i < 12; ++i)
        StxAbs(cpu, (uint16_t)(0xb5ff + 3 * i), (uint16_t)(FOE_ART_NUMBER + 2 * i));
    SetAbs(cpu, 0xb623, NEXT_FOE_ART_NUMBER, 1);
    SetDp(cpu, 0xb629, 0x56, 0x30);
    for (;;) {
        /* All objects; foes are kinds $40-$57, at most 16 of them. */
        LdaAbsX(cpu, 0xb62e, OBJECT_KIND);
        if (!Bpl(cpu, 0xb631)) {
            JmpAbs(cpu, 0xb633);
            break;
        }
        CmpImm(cpu, 0xb636, KIND_FOE);
        if (!Bcs(cpu, 0xb639)) {
            JmpAbs(cpu, 0xb63b);
        } else {
            CmpImm(cpu, 0xb63e, KIND_FOE + 0x18);
            if (!Bcc(cpu, 0xb641)) {
                JmpAbs(cpu, 0xb643);
            } else {
                StaDp(cpu, 0xb646, 0x54);
                /* Kinds $50-$52 are $4D-$4F again, for the other player. */
                CmpImm(cpu, 0xb648, 0x50);
                if (!Bcc(cpu, 0xb64b)) {
                    CmpImm(cpu, 0xb64d, 0x53);
                    if (!Bcs(cpu, 0xb650)) {
                        SubImm(cpu, 0xb652, 0x50);
                        AddImm(cpu, 0xb656, 0x4d);
                    }
                }
                StaDp(cpu, 0xb65a, 0x48);
                Txa(cpu, 0xb65c);
                StaAbsY(cpu, 0xb65d, FOE_OBJECTS);
                LdaAbsX(cpu, 0xb660, OBJECT_TASK);
                StxDp(cpu, 0xb663, 0x12);
                Tax(cpu, 0xb665);
                LdaDp(cpu, 0xb666, 0x48);
                SubImm(cpu, 0xb668, 0x40);
                StaAbsX(cpu, 0xb66c, TASK_Y_FRACTION);
                StaDp(cpu, 0xb66f, 0x44);
                StxDp(cpu, 0xb671, 0xba);
                Tax(cpu, 0xb673);
                LdaLongX(cpu, 0xb674, FOE_BEHAVIORS);
                AndImm(cpu, 0xb678, 0xff);
                /* $BA is the foe's task. */
                LdxDp(cpu, 0xb67b, 0xba);
                StaAbsX(cpu, 0xb67d, TASK_WORD_B);
                StzAbsX(cpu, 0xb680, TASK_ART_SLOT);
                LdaDp(cpu, 0xb683, 0x54);
                CmpImm(cpu, 0xb685, 0x53);
                if (!Bcs(cpu, 0xb688)) {
                    SubImm(cpu, 0xb68a, 0x4d);
                    if (!Bmi(cpu, 0xb68e)) {
                        Tax(cpu, 0xb690);
                        LdaLongX(cpu, 0xb691, FOE_PLAYERS);
                        AndImm(cpu, 0xb695, 7);
                        CmpImm(cpu, 0xb698, 8);
                        while (Bcs(cpu, 0xb69b)) {}
                        LdxDp(cpu, 0xb69d, 0xba);
                        StaAbsX(cpu, 0xb69f, TASK_ART_SLOT);
                    }
                }
                GUEST_CALL(JsrBody(cpu, 0xb6a2, FoeArtLoad));
                GUEST_CALL(JsrBody(cpu, 0xb6a5, FoeCellShape));
                LdxDp(cpu, 0xb6a8, 0x44);
                LdaAbsX(cpu, 0xb6aa, FOE_ART_NUMBER);
                AndImm(cpu, 0xb6ad, 0xff);
                if (!Bne(cpu, 0xb6b0)) {
                    Sep(cpu, 0xb6b2, 0x20);
                    LdaAbs(cpu, 0xb6b4, NEXT_FOE_ART_NUMBER);
                    StaAbsX(cpu, 0xb6b7, FOE_ART_NUMBER);
                    Rep(cpu, 0xb6ba, 0x20);
                    IncAbs(cpu, 0xb6bc, NEXT_FOE_ART_NUMBER);
                }
                LdxDp(cpu, 0xb6bf, 0xba);
                SetAbsX(cpu, 0xb6c1, TASK_WORD_A, 2);
                StaAbsX(cpu, 0xb6c7, TASK_X_CELL);
                StzAbsX(cpu, 0xb6ca, TASK_WORD_C);
                IncAbs(cpu, 0xb6cd, FOE_COUNT);
                LdxDp(cpu, 0xb6d0, 0x12);
                Iny(cpu, 0xb6d2);
                Iny(cpu, 0xb6d3);
                CpyImm(cpu, 0xb6d4, 0x20);
                if (Bcs(cpu, 0xb6d7)) break;
            }
        }
        Inx(cpu, 0xb6d9);
        Inx(cpu, 0xb6da);
        CpxImm(cpu, 0xb6db, 0x40);
        if (Bcs(cpu, 0xb6de)) break;
        JmpAbs(cpu, 0xb6e0);
    }
    GUEST_CALL(CreateTask(cpu, 0xb6e3, TASK_FOE_ART));
    return Rts(cpu, 0xb6ea);
}

/* $82:B70E: shape of the cell that object $12 stands on, for its task. */
static RecompReturn FoeCellShape(CpuState *cpu) {
    LdxDp(cpu, 0xb70e, 0x12);
    LdaAbsX(cpu, 0xb710, OBJECT_Y);
    Xba(cpu, 0xb713);
    OraAbs(cpu, 0xb714, COURSE_WIDTH);
    StaLong(cpu, 0xb717, WRMPYA);
    LdaAbsX(cpu, 0xb71b, OBJECT_X);
    AddLong(cpu, 0xb71e, RDMPYL);
    Tax(cpu, 0xb723);
    LdaAbsX(cpu, 0xb724, CELL_SHAPES);
    AndImm(cpu, 0xb727, 0xff);
    LdxDp(cpu, 0xb72a, 0xba);
    StaAbsX(cpu, 0xb72c, TASK_Y_CELL);
    return Rts(cpu, 0xb72f);
}

/* $82:B730: load the picture of foe kind $44, once per course. Eight different ones fit. */
static RecompReturn FoeArtLoad(CpuState *cpu) {
    Phy(cpu, 0xb730);
    LdaDp(cpu, 0xb731, 0x44);
    Phb(cpu, 0xb733);
    Sep(cpu, 0xb734, 0x20);
    Tay(cpu, 0xb736);
    Tax(cpu, 0xb737);
    LdaAbsX(cpu, 0xb738, FOE_ART_LOADED);
    if (!Bne(cpu, 0xb73b)) {
        IncAbsX(cpu, 0xb73d, FOE_ART_LOADED);
        LdxDp(cpu, 0xb740, 0x40);
        CpxImm(cpu, 0xb742, 8);
        while (Bcs(cpu, 0xb745)) {}
        LdaLongX(cpu, 0xb747, FOE_ART_SLOTS);
        StaDp(cpu, 0xb74b, 0x42);
        IncDp(cpu, 0xb74d, 0x40);
        Rep(cpu, 0xb74f, 0x20);
        Tyx(cpu, 0xb751);
        Tya(cpu, 0xb752);
        AslA(cpu, 0xb753);
        StaDp(cpu, 0xb754, 0x46);
        GUEST_CALL(JsrBody(cpu, 0xb756, FoeLayoutBuild));
        GUEST_CALL(JsrBody(cpu, 0xb759, FoeArtUpload));
    }
    Rep(cpu, 0xb75c, 0x20);
    Plb(cpu, 0xb75e);
    Ply(cpu, 0xb75f);
    return Rts(cpu, 0xb760);
}

/* $82:B769: copy the sprite layout of foe kind Y from ROM piece by piece, then point its tiles
 * at the slot that its picture got ($42) and set its priority ($56). */
static RecompReturn FoeLayoutBuild(CpuState *cpu) {
    LdaLongX(cpu, 0xb769, FOE_LAYOUT_ENTRIES);
    AndImm(cpu, 0xb76d, 0xff);
    StaDp(cpu, 0xb770, 0x4a);
    LdaLongX(cpu, 0xb772, FOE_LAYOUT_BYTES);
    AndImm(cpu, 0xb776, 0xff);
    StaDp(cpu, 0xb779, 0x50);
    LdxDp(cpu, 0xb77b, 0x46);
    SetDp(cpu, 0xb77d, 0x4e, 0x82);
    LdaLongX(cpu, 0xb782, FOE_LAYOUT_PIECES);
    StaDp(cpu, 0xb786, 0x4c);
    LdyImm(cpu, 0xb788, 0);
    Phy(cpu, 0xb78b);
    LdaLongX(cpu, 0xb78c, FOE_LAYOUTS);
    StaDp(cpu, 0xb790, 0xbc);
    Tay(cpu, 0xb792);
    for (;;) {
        /* Pieces are 16-bit ROM addresses in bank $89; 0 ends the list. */
        StyDp(cpu, 0xb793, 0x52);
        Ply(cpu, 0xb795);
        LdaDpLongY(cpu, 0xb796, 0x4c);
        if (Beq(cpu, 0xb798)) break;
        Iny(cpu, 0xb79a);
        Iny(cpu, 0xb79b);
        Phy(cpu, 0xb79c);
        Tax(cpu, 0xb79d);
        LdyDp(cpu, 0xb79e, 0x52);
        LdaDp(cpu, 0xb7a0, 0x50);
        Mvn(cpu, 0xb7a2, 0x89, 0x00);
        Bra(cpu, 0xb7a5);
    }
    LdyImm(cpu, 0xb7a7, 1);
    LdxDp(cpu, 0xb7aa, 0x4a);
    Sep(cpu, 0xb7ac, 0x30);
    do {
        /* Each entry has five bytes. Tiles 8 and 9 and negative ones are shared and stay. */
        LdaDpLongY(cpu, 0xb7ae, 0xbc);
        if (!Bmi(cpu, 0xb7b0)) {
            CmpImm(cpu, 0xb7b2, 8);
            if (!Beq(cpu, 0xb7b4)) {
                CmpImm(cpu, 0xb7b6, 9);
                if (!Beq(cpu, 0xb7b8)) {
                    Clc(cpu, 0xb7ba);
                    AdcDp(cpu, 0xb7bb, 0x42);
                    StaDpLongY(cpu, 0xb7bd, 0xbc);
                }
            }
        }
        Iny(cpu, 0xb7bf);
        LdaDpLongY(cpu, 0xb7c0, 0xbc);
        AndImm(cpu, 0xb7c2, 0xcf);
        OraDp(cpu, 0xb7c4, 0x56);
        StaDpLongY(cpu, 0xb7c6, 0xbc);
        Iny(cpu, 0xb7c8);
        Iny(cpu, 0xb7c9);
        Iny(cpu, 0xb7ca);
        Iny(cpu, 0xb7cb);
        Dex(cpu, 0xb7cc);
    } while (Bne(cpu, 0xb7cd));
    Rep(cpu, 0xb7cf, 0x30);
    return Rts(cpu, 0xb7d1);
}

/* $82:B8B6: queue the two rows of tiles of a foe's picture for its slot. */
static RecompReturn FoeArtUpload(CpuState *cpu) {
    LdxDp(cpu, 0xb8b6, 0x46);
    LdaLongX(cpu, 0xb8b8, FOE_UPLOADS);
    StaDp(cpu, 0xb8bc, 0xbc);
    Tay(cpu, 0xb8be);
    /* The list is copied from a model, then filled in. */
    LdxImm(cpu, 0xb8bf, 0xb9b7);
    LdaImm(cpu, 0xb8c2, 0xf);
    Mvn(cpu, 0xb8c5, 0x82, 0x00);
    LdyImm(cpu, 0xb8c8, 6);
    LdaDp(cpu, 0xb8cb, 0x42);
    AslA(cpu, 0xb8cd);
    AslA(cpu, 0xb8ce);
    AslA(cpu, 0xb8cf);
    AslA(cpu, 0xb8d0);
    AddImm(cpu, 0xb8d1, 0x6000);
    StaDpLongY(cpu, 0xb8d5, 0xbc);
    LdyImm(cpu, 0xb8d7, 0xe);
    AddImm(cpu, 0xb8da, 0x100);
    StaDpLongY(cpu, 0xb8de, 0xbc);
    LdxDp(cpu, 0xb8e0, 0x46);
    LdyImm(cpu, 0xb8e2, 3);
    LdaLongX(cpu, 0xb8e5, FOE_ART_TOP);
    StaDpLongY(cpu, 0xb8e9, 0xbc);
    LdyImm(cpu, 0xb8eb, 0xb);
    LdaLongX(cpu, 0xb8ee, FOE_ART_BOTTOM);
    StaDpLongY(cpu, 0xb8f2, 0xbc);
    LdyImm(cpu, 0xb8f4, 5);
    LdxDp(cpu, 0xb8f7, 0x44);
    Sep(cpu, 0xb8f9, 0x20);
    LdaLongX(cpu, 0xb8fb, FOE_ART_BANKS);
    StaDpLongY(cpu, 0xb8ff, 0xbc);
    LdyImm(cpu, 0xb901, 0xd);
    StaDpLongY(cpu, 0xb904, 0xbc);
    Rep(cpu, 0xb906, 0x20);
    LdaDp(cpu, 0xb908, 0xbc);
    GUEST_CALL(JslBody(cpu, 0xb90a, 0x85, Routine_8597ba));
    return Rts(cpu, 0xb90e);
}

/* $82:B9C7: start position of every Gordo. Those on a path also enter the list of things that
 * can hide a ball. */
static RecompReturn GordosBuild(CpuState *cpu) {
    LdxImm(cpu, 0xb9c7, 0);
    StzAbs(cpu, 0xb9ca, GORDO_COUNT);
    for (;;) {
        LdaAbsX(cpu, 0xb9cd, OBJECT_KIND);
        CmpImm(cpu, 0xb9d0, KIND_GORDO);
        if (!Bcs(cpu, 0xb9d3)) {
            JmpAbs(cpu, 0xb9d5);
        } else {
            CmpImm(cpu, 0xb9d8, KIND_GORDO_BOBS + 8);
            if (!Bcc(cpu, 0xb9db)) {
                JmpAbs(cpu, 0xb9dd);
            } else {
                Phx(cpu, 0xb9e0);
                CmpImm(cpu, 0xb9e1, KIND_GORDO_BOBS);
                if (!Bcs(cpu, 0xb9e4)) {
                    /* On a path. */
                    LdyAbsX(cpu, 0xb9e6, OBJECT_TASK);
                    StyDp(cpu, 0xb9e9, 0x00);
                    StaAbsY(cpu, 0xb9eb, TASK_WORD_B);
                    Txa(cpu, 0xb9ee);
                    StaAbsY(cpu, 0xb9ef, TASK_WORD_A);
                    LdaAbs(cpu, 0xb9f2, GORDO_COUNT);
                    AslA(cpu, 0xb9f5);
                    Tay(cpu, 0xb9f6);
                    Txa(cpu, 0xb9f7);
                    StaAbsY(cpu, 0xb9f8, GORDO_OBJECTS);
                    IncAbs(cpu, 0xb9fb, GORDO_COUNT);
                    LdyDp(cpu, 0xb9fe, 0x00);
                    GUEST_CALL(JslBody(cpu, 0xba00, 0x84, Routine_84dd34));
                    LdxAbsY(cpu, 0xba04, TASK_WORD_A);
                    Bra(cpu, 0xba07);
                } else {
                    /* One that bobs. */
                    LdyAbsX(cpu, 0xba09, OBJECT_TASK);
                    StyDp(cpu, 0xba0c, 0x00);
                    StaAbsY(cpu, 0xba0e, TASK_WORD_B);
                    Txa(cpu, 0xba11);
                    StaAbsY(cpu, 0xba12, TASK_WORD_A);
                }
                SetAbsY(cpu, 0xba15, TASK_X_FRACTION, 0x8000);
                /* The step of the physics that finds the floor below a ball does it for a Gordo. */
                StaAbs(cpu, 0xba1b, X_FRACTION);
                StaDp(cpu, 0xba1e, 0x40);
                StaAbsY(cpu, 0xba20, TASK_Y_FRACTION);
                StaAbs(cpu, 0xba23, Y_FRACTION);
                StaDp(cpu, 0xba26, 0x44);
                LdaAbsX(cpu, 0xba28, OBJECT_X);
                StaAbsY(cpu, 0xba2b, TASK_X_CELL);
                StaAbs(cpu, 0xba2e, X_CELL);
                StaDp(cpu, 0xba31, 0x42);
                LdaAbsX(cpu, 0xba33, OBJECT_Y);
                StaAbsY(cpu, 0xba36, TASK_Y_CELL);
                StaAbs(cpu, 0xba39, Y_CELL);
                StaDp(cpu, 0xba3c, 0x46);
                GUEST_CALL(JslGuest(cpu, 0xba3e, BALL_CELL_UPDATE));
                LdyDp(cpu, 0xba42, 0x00);
                LdaAbs(cpu, 0xba44, FLOOR_FRACTION);
                StaAbsY(cpu, 0xba47, TASK_Z_FRACTION);
                StaDp(cpu, 0xba4a, 0x48);
                LdaAbs(cpu, 0xba4c, FLOOR_LEVEL);
                StaAbsY(cpu, 0xba4f, TASK_Z_LEVEL);
                StaDp(cpu, 0xba52, 0x4a);
                GUEST_CALL(JslGuest(cpu, 0xba54, WORLD_TO_SCREEN));
                LdyDp(cpu, 0xba58, 0x00);
                LdaAbs(cpu, 0xba5a, WORLD_X);
                StaAbsY(cpu, 0xba5d, TASK_SCREEN_X);
                StaAbsY(cpu, 0xba60, TASK_WORD_E);
                LdaAbs(cpu, 0xba63, SCREEN_FLIP_HEIGHT);
                SubAbs(cpu, 0xba66, WORLD_Y);
                StaAbsY(cpu, 0xba6a, TASK_SCREEN_Y);
                StaAbsY(cpu, 0xba6d, TASK_WORD_F);
                Plx(cpu, 0xba70);
            }
        }
        Inx(cpu, 0xba71);
        Inx(cpu, 0xba72);
        LdaAbsX(cpu, 0xba73, OBJECT_KIND);
        if (Bmi(cpu, 0xba76)) break;
        JmpAbs(cpu, 0xba78);
    }
    LdaAbs(cpu, 0xba7b, GORDO_COUNT);
    AslA(cpu, 0xba7e);
    Tay(cpu, 0xba7f);
    SetAbsY(cpu, 0xba80, GORDO_OBJECTS, 0xffff);
    return Rts(cpu, 0xba86);
}

/* $82:BA87: replace the pieces of all Gordo paths by ones that open only towards a neighbor. */
static RecompReturn GordoPathsJoin(CpuState *cpu) {
    StzDp(cpu, 0xba87, 0x10);
    StzDp(cpu, 0xba89, 0x0e);
    do {
        StzDp(cpu, 0xba8b, 0x0c);
        do {
            GUEST_CALL(JsrBody(cpu, 0xba8d, GordoPathJoin));
            IncDp(cpu, 0xba90, 0x10);
            LdaDp(cpu, 0xba92, 0x0c);
            IncA(cpu, 0xba94);
            StaDp(cpu, 0xba95, 0x0c);
            CmpAbs(cpu, 0xba97, COURSE_WIDTH);
        } while (Bcc(cpu, 0xba9a));
        LdaDp(cpu, 0xba9c, 0x0e);
        IncA(cpu, 0xba9e);
        StaDp(cpu, 0xba9f, 0x0e);
        CmpAbs(cpu, 0xbaa1, COURSE_HEIGHT);
    } while (Bcc(cpu, 0xbaa4));
    return Rts(cpu, 0xbaa6);
}

/* $82:BAA7: cell $10: keep the openings ($08) that a neighbor answers ($0A). A piece without
 * any becomes the kind on which a Gordo stays. */
static RecompReturn GordoPathJoin(CpuState *cpu) {
    LdaDp(cpu, 0xbaa7, 0x10);
    GUEST_CALL(JsrBody(cpu, 0xbaa9, PathOpenings));
    StaDp(cpu, 0xbaac, 0x08);
    if (!Bne(cpu, 0xbaae)) return Rts(cpu, 0xbab0);
    StzDp(cpu, 0xbab1, 0x0a);
    GUEST_CALL(JsrBody(cpu, 0xbab3, PathJoinUp));
    GUEST_CALL(JsrBody(cpu, 0xbab6, PathJoinRight));
    GUEST_CALL(JsrBody(cpu, 0xbab9, PathJoinDown));
    GUEST_CALL(JsrBody(cpu, 0xbabc, PathJoinLeft));
    LdaDp(cpu, 0xbabf, 0x0a);
    if (!Beq(cpu, 0xbac1)) {
        CmpDp(cpu, 0xbac3, 0x08);
        if (Beq(cpu, 0xbac5)) return Rts(cpu, 0xbadd);
        AndDp(cpu, 0xbac7, 0x08);
        Tax(cpu, 0xbac9);
        Sep(cpu, 0xbaca, 0x20);
        LdaLongX(cpu, 0xbacc, PATH_KINDS);
        Bra(cpu, 0xbad0);
    } else {
        /* No neighbor joins it. */
        Sep(cpu, 0xbad2, 0x20);
        LdaImm(cpu, 0xbad4, KIND_GORDO_STAYS);
    }
    LdxDp(cpu, 0xbad6, 0x10);
    StaAbsX(cpu, 0xbad8, CELL_FLOOR_KINDS);
    Rep(cpu, 0xbadb, 0x20);
    return Rts(cpu, 0xbadd);
}

/* $82:BADE: does the piece above open downwards? */
static RecompReturn PathJoinUp(CpuState *cpu) {
    LdaDp(cpu, 0xbade, 0x08);
    AndImm(cpu, 0xbae0, PATH_UP);
    if (!Beq(cpu, 0xbae3)) {
        LdaDp(cpu, 0xbae5, 0x10);
        SubAbs(cpu, 0xbae7, COURSE_WIDTH);
        if (!Bmi(cpu, 0xbaeb)) {
            GUEST_CALL(JsrBody(cpu, 0xbaed, PathOpenings));
            AndImm(cpu, 0xbaf0, PATH_DOWN);
            if (!Beq(cpu, 0xbaf3)) {
                LdaImm(cpu, 0xbaf5, PATH_UP);
                OraDp(cpu, 0xbaf8, 0x0a);
                StaDp(cpu, 0xbafa, 0x0a);
            }
        }
    }
    return Rts(cpu, 0xbafc);
}

/* $82:BAFD: does the piece to the right open to the left? */
static RecompReturn PathJoinRight(CpuState *cpu) {
    LdaDp(cpu, 0xbafd, 0x08);
    AndImm(cpu, 0xbaff, PATH_RIGHT);
    if (!Beq(cpu, 0xbb02)) {
        LdaDp(cpu, 0xbb04, 0x0c);
        IncA(cpu, 0xbb06);
        CmpAbs(cpu, 0xbb07, COURSE_WIDTH);
        if (!Bcs(cpu, 0xbb0a)) {
            LdaDp(cpu, 0xbb0c, 0x10);
            IncA(cpu, 0xbb0e);
            GUEST_CALL(JsrBody(cpu, 0xbb0f, PathOpenings));
            AndImm(cpu, 0xbb12, PATH_LEFT);
            if (!Beq(cpu, 0xbb15)) {
                LdaImm(cpu, 0xbb17, PATH_RIGHT);
                OraDp(cpu, 0xbb1a, 0x0a);
                StaDp(cpu, 0xbb1c, 0x0a);
            }
        }
    }
    return Rts(cpu, 0xbb1e);
}

/* $82:BB1F: does the piece below open upwards? */
static RecompReturn PathJoinDown(CpuState *cpu) {
    LdaDp(cpu, 0xbb1f, 0x08);
    AndImm(cpu, 0xbb21, PATH_DOWN);
    if (!Beq(cpu, 0xbb24)) {
        LdaDp(cpu, 0xbb26, 0x10);
        AddAbs(cpu, 0xbb28, COURSE_WIDTH);
        CmpAbs(cpu, 0xbb2c, CELL_COUNT);
        if (!Bcs(cpu, 0xbb2f)) {
            GUEST_CALL(JsrBody(cpu, 0xbb31, PathOpenings));
            AndImm(cpu, 0xbb34, PATH_UP);
            if (!Beq(cpu, 0xbb37)) {
                LdaImm(cpu, 0xbb39, PATH_DOWN);
                OraDp(cpu, 0xbb3c, 0x0a);
                StaDp(cpu, 0xbb3e, 0x0a);
            }
        }
    }
    return Rts(cpu, 0xbb40);
}

/* $82:BB41: does the piece to the left open to the right? */
static RecompReturn PathJoinLeft(CpuState *cpu) {
    LdaDp(cpu, 0xbb41, 0x08);
    AndImm(cpu, 0xbb43, PATH_LEFT);
    if (!Beq(cpu, 0xbb46)) {
        LdaDp(cpu, 0xbb48, 0x0c);
        DecA(cpu, 0xbb4a);
        if (!Bmi(cpu, 0xbb4b)) {
            LdaDp(cpu, 0xbb4d, 0x10);
            DecA(cpu, 0xbb4f);
            GUEST_CALL(JsrBody(cpu, 0xbb50, PathOpenings));
            AndImm(cpu, 0xbb53, PATH_RIGHT);
            if (!Beq(cpu, 0xbb56)) {
                LdaImm(cpu, 0xbb58, PATH_LEFT);
                OraDp(cpu, 0xbb5b, 0x0a);
                StaDp(cpu, 0xbb5d, 0x0a);
            }
        }
    }
    return Rts(cpu, 0xbb5f);
}

/* $82:BB60: A = openings of the piece in cell A, 0 if there is none. */
static RecompReturn PathOpenings(CpuState *cpu) {
    Tax(cpu, 0xbb60);
    LdaAbsX(cpu, 0xbb61, CELL_FLOOR_KINDS);
    AndImm(cpu, 0xbb64, 0xff);
    CmpImm(cpu, 0xbb67, 0x80);
    if (!Bcc(cpu, 0xbb6a)) {
        CmpImm(cpu, 0xbb6c, 0xa3);
        if (!Bcs(cpu, 0xbb6f)) {
            SubImm(cpu, 0xbb71, 0x80);
            Tax(cpu, 0xbb75);
            LdaLongX(cpu, 0xbb76, PATH_OPENINGS);
            AndImm(cpu, 0xbb7a, 0xff);
            return Rts(cpu, 0xbb7d);
        }
    }
    LdaImm(cpu, 0xbb7e, 0);
    return Rts(cpu, 0xbb81);
}

/* $82:BBAE: one task for each kind of spinner on the course, $70-$7B in pairs. */
RecompReturn SpinnersBuild(CpuState *cpu) {
    StzAbs(cpu, 0xbbae, SPINNERS_ON);
    SetDp(cpu, 0xbbb1, 0x00, 0);
    LdxImm(cpu, 0xbbb6, 0x70);
    LdyImm(cpu, 0xbbb9, 0);
    GUEST_CALL(JsrBody(cpu, 0xbbbc, SpinnerBuild));
    LdxImm(cpu, 0xbbbf, 0x72);
    LdyImm(cpu, 0xbbc2, 2);
    GUEST_CALL(JsrBody(cpu, 0xbbc5, SpinnerBuild));
    /* These kinds are in no course. */
    LdxImm(cpu, 0xbbc8, 0x74);
    LdyImm(cpu, 0xbbcb, 4);
    GUEST_CALL(JsrBody(cpu, 0xbbce, SpinnerBuild));
    LdxImm(cpu, 0xbbd1, 0x76);
    LdyImm(cpu, 0xbbd4, 6);
    GUEST_CALL(JsrBody(cpu, 0xbbd7, SpinnerBuild));
    LdxImm(cpu, 0xbbda, 0x78);
    LdyImm(cpu, 0xbbdd, 8);
    GUEST_CALL(JsrBody(cpu, 0xbbe0, SpinnerBuild));
    LdxImm(cpu, 0xbbe3, 0x7a);
    LdyImm(cpu, 0xbbe6, 0xa);
    GUEST_CALL(JsrBody(cpu, 0xbbe9, SpinnerBuild));
    return Rtl(cpu, 0xbbec);
}

/* $82:BBED: X = kind, Y = its number. The second and later tasks start $14 later. */
static RecompReturn SpinnerBuild(CpuState *cpu) {
    LdaAbsX(cpu, 0xbbed, KIND_COUNTS);
    if (!Beq(cpu, 0xbbf0)) {
        Phy(cpu, 0xbbf2);
        GUEST_CALL(CreateTask(cpu, 0xbbf3, TASK_SPINNERS));
        LdaDp(cpu, 0xbbfa, 0x00);
        StaAbsY(cpu, 0xbbfc, TASK_WORD_A);
        SetDp(cpu, 0xbbff, 0x00, 0x14);
        Pla(cpu, 0xbc04);
        StaAbsY(cpu, 0xbc05, TASK_WORD_B);
    }
    return Rts(cpu, 0xbc08);
}

/* $82:BC09: pictures and cells of Kracko's parts, kinds $AC-$AE. */
static RecompReturn KrackoBuild(CpuState *cpu) {
    GUEST_RESUMABLE {
    LdaAbs(cpu, 0xbc09, KRACKO_COUNTS_A);
    OraAbs(cpu, 0xbc0c, KRACKO_COUNTS_B);
    if (!Beq(cpu, 0xbc0f)) {
        LdaImm(cpu, 0xbc11, 0x11);
        JSL_AWAY(0xbc14, GRAPHICS_LOAD);
        LdaImm(cpu, 0xbc18, 0x18);
        JSL_AWAY(0xbc1b, PALETTE_LOAD);
        LdxImm(cpu, 0xbc1f, 0);
        do {
            LdaAbsX(cpu, 0xbc22, OBJECT_KIND);
            CmpImm(cpu, 0xbc25, KIND_KRACKO);
            if (!Bcc(cpu, 0xbc28)) {
                CmpImm(cpu, 0xbc2a, KIND_KRACKO + 3);
                if (!Bcs(cpu, 0xbc2d)) {
                    LdyAbsX(cpu, 0xbc2f, OBJECT_TASK);
                    LdaAbsX(cpu, 0xbc32, OBJECT_X);
                    StaAbsY(cpu, 0xbc35, TASK_WORD_B);
                    LdaAbsX(cpu, 0xbc38, OBJECT_Y);
                    StaAbsY(cpu, 0xbc3b, TASK_WORD_A);
                    Xba(cpu, 0xbc3e);
                    OraAbs(cpu, 0xbc3f, COURSE_WIDTH);
                    StaLong(cpu, 0xbc42, WRMPYA);
                    LdaAbsX(cpu, 0xbc46, OBJECT_X);
                    AddLong(cpu, 0xbc49, RDMPYL);
                    StaAbsY(cpu, 0xbc4e, TASK_WORD_C);
                }
            }
            Inx(cpu, 0xbc51);
            Inx(cpu, 0xbc52);
            LdaAbsX(cpu, 0xbc53, OBJECT_KIND);
        } while (Bpl(cpu, 0xbc56));
    }
    return Rtl(cpu, 0xbc58);
    }
}

/* $82:BC59: state and task of the switches: day or night, spinners, water. A course holds a
 * switch in the state that it has at the start; the count of the other state is in the high
 * byte. */
static RecompReturn SwitchesBuild(CpuState *cpu) {
    GUEST_RESUMABLE {
    StzAbs(cpu, 0xbc59, SPINNERS_ON);
    StzAbs(cpu, 0xbc5c, IS_NIGHT);
    StzAbs(cpu, 0xbc5f, WATER_OFF);
    LdaAbs(cpu, 0xbc62, SKY_SWITCH_COUNTS);
    if (!Beq(cpu, 0xbc65)) {
        /* The low byte counts the sun: if there is none, it is night. */
        LdxImm(cpu, 0xbc67, 0);
        AndImm(cpu, 0xbc6a, 0xff);
        if (!Bne(cpu, 0xbc6d)) Inx(cpu, 0xbc6f);
        StxAbs(cpu, 0xbc70, IS_NIGHT);
        StxAbs(cpu, 0xbc73, LAST_SKY);
        LdaImm(cpu, 0xbc76, 0);
        JSL_AWAY(0xbc79, SWITCH_TILES);
        GUEST_CALL(CreateTask(cpu, 0xbc7d, TASK_SKY_SWITCH));
        SetAbs(cpu, 0xbc84, SKY_SWITCH_USES, 3);
    }
    LdaImm(cpu, 0xbc8a, 0x11);
    JSL_AWAY(0xbc8d, PALETTE_LOAD);
    LdaImm(cpu, 0xbc91, 0);
    LdxAbs(cpu, 0xbc94, IS_NIGHT);
    if (!Beq(cpu, 0xbc97)) LdaImm(cpu, 0xbc99, 1);
    JSL_AWAY(0xbc9c, SKY_PALETTE);
    LdaAbs(cpu, 0xbca0, SPINNER_SWITCH_COUNTS);
    if (!Beq(cpu, 0xbca3)) {
        AndImm(cpu, 0xbca5, 0xff);
        if (!Bne(cpu, 0xbca8)) IncAbs(cpu, 0xbcaa, SPINNERS_ON);
        LdaImm(cpu, 0xbcad, 1);
        JSL_AWAY(0xbcb0, SWITCH_TILES);
        GUEST_CALL(CreateTask(cpu, 0xbcb4, TASK_SPINNER_SWITCH));
    }
    LdaAbs(cpu, 0xbcbb, WATER_SWITCH_COUNTS);
    if (!Beq(cpu, 0xbcbe)) {
        AndImm(cpu, 0xbcc0, 0xff);
        if (!Bne(cpu, 0xbcc3)) IncAbs(cpu, 0xbcc5, WATER_OFF);
        LdaImm(cpu, 0xbcc8, 2);
        JSL_AWAY(0xbccb, SWITCH_TILES);
        GUEST_CALL(CreateTask(cpu, 0xbccf, TASK_WATER_SWITCH));
    }
    return Rtl(cpu, 0xbcd6);
    }
}

/* $82:BCD7: the task that moves the picture of belts, or else of water. */
static RecompReturn MovingFloorsBuild(CpuState *cpu) {
    GUEST_RESUMABLE {
    StzAbs(cpu, 0xbcd7, MOVING_FLOOR);
    LdaImm(cpu, 0xbcda, KIND_BELT);
    LdxImm(cpu, 0xbcdd, KIND_BELT + 0xb);
    GUEST_CALL(JsrBody(cpu, 0xbce0, AnyKindBetween));
    if (!Bcc(cpu, 0xbce3)) {
        GUEST_CALL(CreateTask(cpu, 0xbce5, TASK_BELTS));
        IncAbs(cpu, 0xbcec, MOVING_FLOOR);
        Bra(cpu, 0xbcef);
    } else {
        LdaImm(cpu, 0xbcf1, KIND_WATER);
        LdxImm(cpu, 0xbcf4, KIND_WATER + 0xf);
        GUEST_CALL(JsrBody(cpu, 0xbcf7, AnyKindBetween));
        if (!Bcc(cpu, 0xbcfa)) {
            SetAbs(cpu, 0xbcfc, MOVING_FLOOR, 2);
            GUEST_CALL(CreateTask(cpu, 0xbd02, TASK_WATER));
            LdaImm(cpu, 0xbd09, 2);
            JSL_AWAY(0xbd0c, SCENERY_LOAD);
        }
    }
    return Rtl(cpu, 0xbd10);
    }
}

/* $82:BD11: carry set if the course has a kind from A to X. */
static RecompReturn AnyKindBetween(CpuState *cpu) {
    Inx(cpu, 0xbd11);
    StxDp(cpu, 0xbd12, 0xba);
    Tax(cpu, 0xbd14);
    Sep(cpu, 0xbd15, 0x20);
    do {
        LdaAbsX(cpu, 0xbd17, KIND_COUNTS);
        if (Bne(cpu, 0xbd1a)) {
            Rep(cpu, 0xbd25, 0x20);
            Sec(cpu, 0xbd27);
            return Rts(cpu, 0xbd28);
        }
        Inx(cpu, 0xbd1c);
        CpxDp(cpu, 0xbd1d, 0xba);
    } while (Bcc(cpu, 0xbd1f));
    Rep(cpu, 0xbd21, 0x20);
    Clc(cpu, 0xbd23);
    return Rts(cpu, 0xbd24);
    Rep(cpu, 0xbd25, 0x20);
    Sec(cpu, 0xbd27);
    return Rts(cpu, 0xbd28);
}

/* $82:BD29: the task that animates boosters, or else warps. */
static RecompReturn BoostersBuild(CpuState *cpu) {
    Sep(cpu, 0xbd29, 0x20);
    LdxImm(cpu, 0xbd2b, KIND_BOOSTER);
    do {
        LdaAbsX(cpu, 0xbd2e, KIND_COUNTS);
        if (Bne(cpu, 0xbd31)) goto at_bd4b;
        Inx(cpu, 0xbd33);
        CpxImm(cpu, 0xbd34, KIND_BOOSTER + 4);
    } while (Bcc(cpu, 0xbd37));
    LdxImm(cpu, 0xbd39, KIND_WARP);
    do {
        LdaAbsX(cpu, 0xbd3c, KIND_COUNTS);
        if (Bne(cpu, 0xbd3f)) goto at_bd52;
        Inx(cpu, 0xbd41);
        CpxImm(cpu, 0xbd42, KIND_WARP + 10);
    } while (Bcc(cpu, 0xbd45));
    Rep(cpu, 0xbd47, 0x20);
    Bra(cpu, 0xbd49);
    return Rts(cpu, 0xbd5b);
at_bd4b:
    Rep(cpu, 0xbd4b, 0x20);
    LdaImm(cpu, 0xbd4d, TASK_BOOSTERS);
    Bra(cpu, 0xbd50);
    goto at_bd57;
at_bd52:
    Rep(cpu, 0xbd52, 0x20);
    LdaImm(cpu, 0xbd54, TASK_WARPS);
at_bd57:
    GUEST_CALL(JslGuest(cpu, 0xbd57, TASK_CREATE));
    return Rts(cpu, 0xbd5b);
}

/* $82:BD5C: note the cell of a warp. Warps lead to one of the same kind: $B0-$B3, $B4-$B7,
 * $B8, $B9. */
static RecompReturn WarpAdd(CpuState *cpu) {
    LdaDp(cpu, 0xbd5c, 0x0c);
    CmpImm(cpu, 0xbd5e, KIND_WARP);
    if (!Bcc(cpu, 0xbd61)) {
        CmpImm(cpu, 0xbd63, KIND_WARP + 4);
        if (Bcc(cpu, 0xbd66)) goto at_bdab;
        CmpImm(cpu, 0xbd68, KIND_WARP + 8);
        if (Bcc(cpu, 0xbd6b)) goto at_bd9a;
        CmpImm(cpu, 0xbd6d, KIND_WARP + 8);
        if (Beq(cpu, 0xbd70)) goto at_bd89;
        CmpImm(cpu, 0xbd72, KIND_WARP + 9);
        if (Beq(cpu, 0xbd75)) goto at_bd78;
    }
    return Rts(cpu, 0xbd77);
at_bd78:
    LdyDp(cpu, 0xbd78, 0x26);
    LdaDp(cpu, 0xbd7a, 0x00);
    StaAbsY(cpu, 0xbd7c, WARP_D_X);
    LdaDp(cpu, 0xbd7f, 0x02);
    StaAbsY(cpu, 0xbd81, WARP_D_Y);
    IncDp(cpu, 0xbd84, 0x26);
    IncDp(cpu, 0xbd86, 0x26);
    return Rts(cpu, 0xbd88);
at_bd89:
    LdyDp(cpu, 0xbd89, 0x24);
    LdaDp(cpu, 0xbd8b, 0x00);
    StaAbsY(cpu, 0xbd8d, WARP_C_X);
    LdaDp(cpu, 0xbd90, 0x02);
    StaAbsY(cpu, 0xbd92, WARP_C_Y);
    IncDp(cpu, 0xbd95, 0x24);
    IncDp(cpu, 0xbd97, 0x24);
    return Rts(cpu, 0xbd99);
at_bd9a:
    LdyDp(cpu, 0xbd9a, 0x22);
    LdaDp(cpu, 0xbd9c, 0x00);
    StaAbsY(cpu, 0xbd9e, WARP_B_X);
    LdaDp(cpu, 0xbda1, 0x02);
    StaAbsY(cpu, 0xbda3, WARP_B_Y);
    IncDp(cpu, 0xbda6, 0x22);
    IncDp(cpu, 0xbda8, 0x22);
    return Rts(cpu, 0xbdaa);
at_bdab:
    LdyDp(cpu, 0xbdab, 0x20);
    LdaDp(cpu, 0xbdad, 0x00);
    StaAbsY(cpu, 0xbdaf, WARP_A_X);
    LdaDp(cpu, 0xbdb2, 0x02);
    StaAbsY(cpu, 0xbdb4, WARP_A_Y);
    IncDp(cpu, 0xbdb7, 0x20);
    IncDp(cpu, 0xbdb9, 0x20);
    return Rts(cpu, 0xbdbb);
}

/* $82:EEED: A = elevation of the first cell of kind A, with its column and row in $BC/$BE;
 * $FFFF if there is none. */
RecompReturn FindFloorKind(CpuState *cpu) {
    StaDp(cpu, 0xeeed, 0xb6);
    StzDp(cpu, 0xeeef, 0xbc);
    StzDp(cpu, 0xeef1, 0xbe);
    LdxImm(cpu, 0xeef3, 0);
    Sep(cpu, 0xeef6, 0x20);
    for (;;) {
        LdaAbsX(cpu, 0xeef8, CELL_FLOOR_KINDS);
        CmpDp(cpu, 0xeefb, 0xb6);
        if (Beq(cpu, 0xeefd)) {
            Rep(cpu, 0xef1a, 0x20);
            LdaAbsX(cpu, 0xef1c, CELL_ELEVATIONS);
            AndImm(cpu, 0xef1f, 0xff);
            return Rtl(cpu, 0xef22);
        }
        Inx(cpu, 0xeeff);
        IncDp(cpu, 0xef00, 0xbc);
        LdaDp(cpu, 0xef02, 0xbc);
        CmpAbs(cpu, 0xef04, COURSE_WIDTH);
        if (!Bne(cpu, 0xef07)) {
            StzDp(cpu, 0xef09, 0xbc);
            IncDp(cpu, 0xef0b, 0xbe);
            LdaDp(cpu, 0xef0d, 0xbe);
            CmpAbs(cpu, 0xef0f, COURSE_HEIGHT);
            if (!Bne(cpu, 0xef12)) break;
        }
    }
    Rep(cpu, 0xef14, 0x20);
    LdaImm(cpu, 0xef16, 0xffff);
    return Rtl(cpu, 0xef19);
    Rep(cpu, 0xef1a, 0x20);
    LdaAbsX(cpu, 0xef1c, CELL_ELEVATIONS);
    AndImm(cpu, 0xef1f, 0xff);
    return Rtl(cpu, 0xef22);
}

const KdcRoutine kdc_course_objects_routines[] = {
    { 0x82b2eb, 3, 0, ObjectsBuild, NULL },
    { 0x82b3af, 2, 0, ObjectAdd, NULL },
    { 0x82b42f, 2, 0, ObjectPlace, NULL },
    { 0x82b44b, 2, 0, ObjectHeight, NULL },
    { 0x82b497, 3, 0, MapFoesBuild, NULL },
    { 0x82b5bf, 2, 0, FoesBuild, NULL },
    { 0x82b70e, 2, 0, FoeCellShape, NULL },
    { 0x82b730, 2, 0, FoeArtLoad, NULL },
    { 0x82b769, 2, 0, FoeLayoutBuild, NULL },
    { 0x82b8b6, 2, 0, FoeArtUpload, NULL },
    { 0x82b9c7, 2, 0, GordosBuild, NULL },
    { 0x82ba87, 2, 0, GordoPathsJoin, NULL },
    { 0x82baa7, 2, 0, GordoPathJoin, NULL },
    { 0x82bade, 2, 0, PathJoinUp, NULL },
    { 0x82bafd, 2, 0, PathJoinRight, NULL },
    { 0x82bb1f, 2, 0, PathJoinDown, NULL },
    { 0x82bb41, 2, 0, PathJoinLeft, NULL },
    { 0x82bb60, 2, 0, PathOpenings, NULL },
    { 0x82bbae, 3, 0, SpinnersBuild, NULL },
    { 0x82bbed, 2, 0, SpinnerBuild, NULL },
    { 0x82bc09, 3, 0, KrackoBuild, RESUMES(0xbc18, 0xbc1f) },
    { 0x82bc59, 3, 0, SwitchesBuild, RESUMES(0xbc7d, 0xbc91, 0xbca0, 0xbcb4, 0xbccf) },
    { 0x82bcd7, 3, 0, MovingFloorsBuild, RESUMES(0xbd10) },
    { 0x82bd11, 2, 0, AnyKindBetween, NULL },
    { 0x82bd29, 2, 0, BoostersBuild, NULL },
    { 0x82bd5c, 2, 0, WarpAdd, NULL },
    { 0x82eeed, 3, 0, FindFloorKind, NULL },
};
const unsigned kdc_course_objects_routine_count =
    sizeof(kdc_course_objects_routines) / sizeof(kdc_course_objects_routines[0]);

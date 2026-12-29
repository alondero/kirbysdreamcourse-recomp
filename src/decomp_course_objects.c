/* Building the things that stand on a course, $82:B2EB-$82:BDBB and $82:EEED-$82:EF22.
 *
 * Every cell has a floor kind. Kinds that need a task of their own (foes, Gordos, the cup,
 * switches, warps...) become objects: up to 32, with a number, a cell, a height and the
 * task that draws them. $ABB8 maps a cell to its object. docs/course-setup.md and
 * docs/special-floors.md. */
#include "decomp_course_scenes.h"
#include "decomp_shot_state.h"
#include "decomp_scene_memory.h"

enum {
    ALL_CELLS_BUSY = 0x004b,                     /* set while the registry is rebuilt */
    KIND_COUNTS = 0xb3b8,                        /* one byte per floor kind */
    SKY_SWITCH_COUNTS = 0xb410, SPINNER_SWITCH_COUNTS = 0xb412, WATER_SWITCH_COUNTS = 0xb414,
    KRACKO_COUNTS_A = 0xb464, KRACKO_COUNTS_B = 0xb466,

    FOE_ART_LOADED = 0x4dda,                     /* one byte per kind of foe, 24 in all */
    NEXT_FOE_ART_NUMBER = 0x6972,
    FOE_COUNT = 0x6a08,                          /* in an introduction: place in the list */

    /* Words of a foe's task; decomp_course_foes.c. */
    FOE_HIT_BY = TASK_WORD_A, FOE_STAR_OWNER = TASK_CLONE_NUMBER,
    NOBODY = 2,

    /* Direct page of the scan. The warps are counted by twos, one count for each group. */
    SCAN_COLUMN = 0x00, SCAN_ROW = 0x02, FLOOR_HEIGHT_FRACTION = 0x04, FLOOR_HEIGHT = 0x06,
    SCAN_WIDTH = 0x08, SCAN_HEIGHT = 0x0a, SCAN_KIND = 0x0c, OBJECTS_MADE = 0x0e, SCAN_CELL = 0x10,
    WARPS_A = 0x20, WARPS_B = 0x22, WARPS_C = 0x24, WARPS_D = 0x26,
    /* The place that KdcHleProjectPosition projects. */
    PROJECT_X_FRACTION = 0x40, PROJECT_X_CELL = 0x42, PROJECT_Y_FRACTION = 0x44,
    PROJECT_Y_CELL = 0x46, PROJECT_Z_FRACTION = 0x48, PROJECT_Z_LEVEL = 0x4a,
    /* Direct page of the foes. */
    FOE_OBJECT = 0x12,
    FOE_ART_COUNT = 0x40,                        /* pictures loaded so far */
    FOE_ART_TILE = 0x42,                         /* first tile of the picture's slot */
    FOE_ART_KIND = 0x44, FOE_ART_KIND_WORD = 0x46, /* counted from 0; twice that */
    FOE_LAYOUT_COUNT = 0x4a, FOE_PIECE_LIST = 0x4c,
    FOE_PIECE_BYTES = 0x50,                      /* less one, as MVN wants it */
    FOE_FLOOR_KIND = 0x54, FOE_TILE_PRIORITY = 0x56, FOE_TASK = 0xba,
    FOE_COPY = 0xbc,                             /* the layout, then the upload list, in RAM */
    /* Direct page of the Gordo paths. */
    PATH_OPEN = 0x08, PATH_JOINED = 0x0a, PATH_COLUMN = 0x0c, PATH_ROW = 0x0e, PATH_CELL = 0x10,
    /* Direct page: 0 for the first spinner task; its TASK_WORD_A. */
    SPINNER_UPLOADS_FROM = 0x00,
    /* Direct page: the arguments and results of FindFloorKind. */
    WANTED_KIND = 0xb6, FOUND_COLUMN = 0xbc, FOUND_ROW = 0xbe,

    /* Floor kinds; docs/special-floors.md. */
    KIND_BOOSTER = 0x18, KIND_BELT = 0x30, KIND_FOE = 0x40, KIND_GORDO = 0x80,
    KIND_GORDO_BOBS = 0x90, KIND_GORDO_STAYS = 0xa2, KIND_KRACKO = 0xac, KIND_WARP = 0xb0,
    KIND_WATER = 0x60,

    /* Task types. */
    TASK_BELTS = 0x70, TASK_WATER = 0x71, TASK_WARPS = 0x72, TASK_BOOSTERS = 0x73,
    TASK_SKY_SWITCH = 0x74, TASK_SPINNER_SWITCH = 0x75, TASK_WATER_SWITCH = 0x76,
    TASK_FOE_ART = 0x77, TASK_SPINNERS = 0x7f, TASK_INTRO_FOE = 0xc3,

    /* Directions in which a piece of Gordo path is open. */
    PATH_UP = 1, PATH_RIGHT = 2, PATH_DOWN = 4, PATH_LEFT = 8,
};

/* Height of a cell's floor above its elevation, by shape. */
#define SHAPE_HEIGHTS 0x82b477u
/* By kind of foe, from $40: bytes, then words with the address of its sprite layout, the
 * pieces it is copied from, and its upload list. FOE_HEIGHTS begins with kind $4D: only the
 * kinds from there to $52 float, by steps of 16 pixels. */
#define FOE_BEHAVIORS 0x82b6ebu
#define FOE_HEIGHTS 0x82b703u
#define FOE_ART_SLOTS 0x82b761u
#define FOE_LAYOUT_ENTRIES 0x82b7d2u
#define FOE_LAYOUT_BYTES 0x82b7eau
#define FOE_LAYOUTS 0x82b802u
#define FOE_LAYOUT_PIECES 0x82b832u
#define FOE_UPLOADS 0x82b90fu
#define FOE_ART_TOP 0x82b93fu
#define FOE_ART_BOTTOM 0x82b96fu
#define FOE_ART_BANKS 0x82b99fu
#define FOE_UPLOAD_MODEL 0x82b9b7u               /* two transfers for a foe's tiles, not filled in */
#define PATH_KINDS 0x82bb82u                     /* by open directions */
#define PATH_OPENINGS 0x82bb8bu                  /* by kind, from $80 */
/* Task type by floor kind. $FFFF: no object, but a warp is noted. $8000: no task. */
#define OBJECT_TASKS 0x82bdbcu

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
 * them, and make an object or a warp of each that needs one. */
RecompReturn ObjectsBuild(CpuState *cpu) {
    IncAbs(cpu, 0xb2eb, ALL_CELLS_BUSY);
    /* No kinds counted, no cell with an object, and all object records empty. */
    StzAbs(cpu, 0xb2ee, KIND_COUNTS);
    LdxImm(cpu, 0xb2f1, KIND_COUNTS);
    LdyImm(cpu, 0xb2f4, KIND_COUNTS + 1);
    LdaImm(cpu, 0xb2f7, 0xfe);
    Mvn(cpu, 0xb2fa, 0x7e, 0x7e);
    LdxImm(cpu, 0xb2fd, CELL_OBJECT);
    SetAbsX(cpu, 0xb300, 0x00, 0xffff);
    Txy(cpu, 0xb306);
    Iny(cpu, 0xb307);
    LdaImm(cpu, 0xb308, 0x7ff);
    Mvn(cpu, 0xb30b, 0x7e, 0x7e);
    LdxImm(cpu, 0xb30e, KIND_COUNTS);
    StzAbsX(cpu, 0xb311, 0x00);
    Txy(cpu, 0xb314);
    Iny(cpu, 0xb315);
    LdaImm(cpu, 0xb316, 0x2fe);
    Mvn(cpu, 0xb319, 0x7e, 0x7e);
    StzDp(cpu, 0xb31c, OBJECTS_MADE);
    StzDp(cpu, 0xb31e, SCAN_ROW);
    for (unsigned i = 0; i < 4; ++i)
        StzDp(cpu, (uint16_t)(0xb320 + 2 * i), (uint16_t)(WARPS_A + 2 * i));
    LdaAbs(cpu, 0xb328, COURSE_HEIGHT);
    StaDp(cpu, 0xb32b, SCAN_HEIGHT);
    LdaAbs(cpu, 0xb32d, COURSE_WIDTH);
    StaDp(cpu, 0xb330, SCAN_WIDTH);
    DecA(cpu, 0xb332);
    StaDp(cpu, 0xb333, SCAN_COLUMN);
    StaDp(cpu, 0xb335, SCAN_CELL);
    Tax(cpu, 0xb337);
    for (;;) {
        LdaAbsX(cpu, 0xb338, CELL_FLOOR_KINDS);
        AndImm(cpu, 0xb33b, 0xff);
        if (!Beq(cpu, 0xb33e)) {
            /* A cell with a kind. */
            StaDp(cpu, 0xb340, SCAN_KIND);
            StxDp(cpu, 0xb342, SCAN_CELL);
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
            LdxDp(cpu, 0xb35b, SCAN_CELL);
        }
        Dex(cpu, 0xb35d);
        DecDp(cpu, 0xb35e, SCAN_COLUMN);
        if (!Bpl(cpu, 0xb360)) {
            /* The next row, from its right end. */
            Txa(cpu, 0xb362);
            AddDp(cpu, 0xb363, SCAN_WIDTH);
            AddDp(cpu, 0xb366, SCAN_WIDTH);
            Tax(cpu, 0xb369);
            StaDp(cpu, 0xb36a, SCAN_CELL);
            LdaDp(cpu, 0xb36c, SCAN_WIDTH);
            DecA(cpu, 0xb36e);
            StaDp(cpu, 0xb36f, SCAN_COLUMN);
            IncDp(cpu, 0xb371, SCAN_ROW);
            LdaDp(cpu, 0xb373, SCAN_ROW);
            CmpDp(cpu, 0xb375, SCAN_HEIGHT);
            if (Beq(cpu, 0xb377)) break;
            JmpAbs(cpu, 0xb379);
        }
    }
    /* End marks behind the objects and the warps. */
    LdaDp(cpu, 0xb37c, OBJECTS_MADE);
    CmpImm(cpu, 0xb37e, 0x1f);
    if (!Bcs(cpu, 0xb381)) {
        AslA(cpu, 0xb383);
        Tax(cpu, 0xb384);
        SetAbsX(cpu, 0xb385, OBJECT_KIND, 0xffff);
        LdxDp(cpu, 0xb38b, WARPS_A);
        StaAbsX(cpu, 0xb38d, WARP_A_X);
        LdxDp(cpu, 0xb390, WARPS_B);
        StaAbsX(cpu, 0xb392, WARP_B_X);
        LdxDp(cpu, 0xb395, WARPS_C);
        StaAbsX(cpu, 0xb397, WARP_C_X);
        LdxDp(cpu, 0xb39a, WARPS_D);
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
        GUEST_CALL(JslGuest(cpu, 0xb3bf, AT(KdcHleTaskCreateWorldFlipped)));
        SetAbsY(cpu, 0xb3c3, TASK_SPRITE_BUCKET, 4);
        LdaDp(cpu, 0xb3c9, OBJECTS_MADE);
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
        LdaDp(cpu, 0xb3df, OBJECTS_MADE);
        AslA(cpu, 0xb3e1);
        Tax(cpu, 0xb3e2);
        SetAbsX(cpu, 0xb3e3, OBJECT_TASK, 0xffff);
        LdaAbs(cpu, 0xb3e9, WORLD_X);
        StaAbsX(cpu, 0xb3ec, OBJECT_SCREEN_X);
        LdaAbs(cpu, 0xb3ef, COURSE_PIXEL_HEIGHT);
        SubAbs(cpu, 0xb3f2, WORLD_Y);
        StaAbsX(cpu, 0xb3f6, OBJECT_SCREEN_Y);
    }
    LdaDp(cpu, 0xb3f9, SCAN_COLUMN);
    StaAbsX(cpu, 0xb3fb, OBJECT_X);
    LdaDp(cpu, 0xb3fe, SCAN_ROW);
    StaAbsX(cpu, 0xb400, OBJECT_Y);
    LdaDp(cpu, 0xb403, FLOOR_HEIGHT_FRACTION);
    StaAbsX(cpu, 0xb405, OBJECT_Z_FRACTION);
    LdaDp(cpu, 0xb408, FLOOR_HEIGHT);
    StaAbsX(cpu, 0xb40a, OBJECT_Z_LEVEL);
    LdaDp(cpu, 0xb40d, SCAN_KIND);
    StaAbsX(cpu, 0xb40f, OBJECT_KIND);
    IncDp(cpu, 0xb412, OBJECTS_MADE);
    /* Enter the object in the cell map. */
    Txy(cpu, 0xb414);
    LdaDp(cpu, 0xb415, SCAN_ROW);
    Xba(cpu, 0xb417);
    OraDp(cpu, 0xb418, SCAN_WIDTH);
    StaLong(cpu, 0xb41a, WRMPYA);
    LdaDp(cpu, 0xb41e, SCAN_COLUMN);
    AddLong(cpu, 0xb420, RDMPYL);
    Tax(cpu, 0xb425);
    Tya(cpu, 0xb426);
    Sep(cpu, 0xb427, 0x20);
    StaAbsX(cpu, 0xb429, CELL_OBJECT);
    Rep(cpu, 0xb42c, 0x20);
    return Rts(cpu, 0xb42e);
}

/* $82:B42F: height and place on the screen of the object in cell SCAN_COLUMN, SCAN_ROW. */
static RecompReturn ObjectPlace(CpuState *cpu) {
    StzDp(cpu, 0xb42f, PROJECT_X_FRACTION);
    StzDp(cpu, 0xb431, PROJECT_Y_FRACTION);
    LdaDp(cpu, 0xb433, SCAN_COLUMN);
    StaDp(cpu, 0xb435, PROJECT_X_CELL);
    LdaDp(cpu, 0xb437, SCAN_ROW);
    StaDp(cpu, 0xb439, PROJECT_Y_CELL);
    GUEST_CALL(JsrBody(cpu, 0xb43b, ObjectHeight));
    LdaDp(cpu, 0xb43e, FLOOR_HEIGHT_FRACTION);
    StaDp(cpu, 0xb440, PROJECT_Z_FRACTION);
    LdaDp(cpu, 0xb442, FLOOR_HEIGHT);
    StaDp(cpu, 0xb444, PROJECT_Z_LEVEL);
    GUEST_CALL(JslGuest(cpu, 0xb446, AT(KdcHleProjectPosition)));
    return Rts(cpu, 0xb44a);
}

/* $82:B44B: FLOOR_HEIGHT = height of the floor of cell SCAN_CELL: its elevation, plus the
 * middle of its shape. */
static RecompReturn ObjectHeight(CpuState *cpu) {
    LdxDp(cpu, 0xb44b, SCAN_CELL);
    LdaAbsX(cpu, 0xb44d, CELL_ELEVATIONS);
    AndImm(cpu, 0xb450, 0xff);
    LdxImm(cpu, 0xb453, 0x5a82);
    GUEST_CALL(JslGuest(cpu, 0xb456, AT(KdcHleMultiplyMixed)));
    LdxDp(cpu, 0xb45a, SCAN_CELL);
    LdaAbsX(cpu, 0xb45c, CELL_SHAPES);
    AndImm(cpu, 0xb45f, 0xff);
    LdaWordTable(cpu, 0xb462, SHAPE_HEIGHTS);
    AddAbs(cpu, 0xb468, PRODUCT);
    StaDp(cpu, 0xb46c, FLOOR_HEIGHT_FRACTION);
    LdaImm(cpu, 0xb46e, 0);
    AdcAbs(cpu, 0xb471, PRODUCT_HIGH);
    StaDp(cpu, 0xb474, FLOOR_HEIGHT);
    return Rts(cpu, 0xb476);
}

/* $82:B497: the foes of a course's introduction, from a list at Y:A. An entry is a kind with
 * the shape of its cell, a delay and a place. Ends at a negative word. */
RecompReturn IntroFoesBuild(CpuState *cpu) {
    enum { LIST = 0x00, FOES_MADE = 0x04, NEW_FOE = 0x52, START_DELAY = 0x58, CELL_SHAPE = 0xb8 };
    StaDp(cpu, 0xb497, LIST);
    StyDp(cpu, 0xb499, LIST + 2);
    StzDp(cpu, 0xb49b, FOES_MADE);
    StzAbs(cpu, 0xb49d, FOE_COUNT);
    StzDp(cpu, 0xb4a0, FOE_ART_COUNT);
    StzDp(cpu, 0xb4a2, FOE_COPY + 2);
    StzDp(cpu, 0xb4a4, FOE_ART_TILE);
    for (unsigned i = 0; i < 12; ++i)
        StzAbs(cpu, (uint16_t)(0xb4a6 + 3 * i), (uint16_t)(FOE_ART_LOADED + 2 * i));
    for (unsigned i = 0; i < 12; ++i)
        StzAbs(cpu, (uint16_t)(0xb4ca + 3 * i), (uint16_t)(FOE_ART_NUMBER + 2 * i));
    SetAbs(cpu, 0xb4ee, NEXT_FOE_ART_NUMBER, 1);
    SetDp(cpu, 0xb4f4, FOE_TILE_PRIORITY, 0x20);
    for (;;) {
        /* The list holds kind and cell shape, delay, X and Y. */
        LdyAbs(cpu, 0xb4f9, FOE_COUNT);
        LdaDpLongY(cpu, 0xb4fc, LIST);
        if (!Bpl(cpu, 0xb4fe)) {
            JmpAbs(cpu, 0xb500);
            break;
        }
        Iny(cpu, 0xb503);
        Iny(cpu, 0xb504);
        Tax(cpu, 0xb505);
        AndImm(cpu, 0xb506, 0xff);
        StaDp(cpu, 0xb509, FOE_FLOOR_KIND);
        Txa(cpu, 0xb50b);
        Xba(cpu, 0xb50c);
        AndImm(cpu, 0xb50d, 0xff);
        StaDp(cpu, 0xb510, CELL_SHAPE);
        LdaDpLongY(cpu, 0xb512, LIST);
        Iny(cpu, 0xb514);
        Iny(cpu, 0xb515);
        StaDp(cpu, 0xb516, START_DELAY);
        LdaDpLongY(cpu, 0xb518, LIST);
        Iny(cpu, 0xb51a);
        Iny(cpu, 0xb51b);
        SubImm(cpu, 0xb51c, 0x20);
        Tax(cpu, 0xb520);
        LdaDpLongY(cpu, 0xb521, LIST);
        Iny(cpu, 0xb523);
        Iny(cpu, 0xb524);
        StyAbs(cpu, 0xb525, FOE_COUNT);
        SubImm(cpu, 0xb528, 0xfffc);
        Tay(cpu, 0xb52c);
        LdaImm(cpu, 0xb52d, TASK_INTRO_FOE);
        GUEST_CALL(JslGuest(cpu, 0xb530, AT(KdcHleTaskCreateWorld)));
        StyDp(cpu, 0xb534, NEW_FOE);
        Tya(cpu, 0xb536);
        LdxDp(cpu, 0xb537, FOES_MADE);
        StaAbsX(cpu, 0xb539, FOE_OBJECTS);
        Inx(cpu, 0xb53c);
        Inx(cpu, 0xb53d);
        StxDp(cpu, 0xb53e, FOES_MADE);
        LdaDp(cpu, 0xb540, CELL_SHAPE);
        StaAbsY(cpu, 0xb542, FOE_CELL_SHAPE);
        LdaDp(cpu, 0xb545, FOE_FLOOR_KIND);
        SubImm(cpu, 0xb547, 0x40);
        LdaWordTable(cpu, 0xb54b, FOE_BEHAVIORS);
        AndImm(cpu, 0xb551, 0xff);
        StaAbsY(cpu, 0xb554, TASK_WORD_B);
        Tyx(cpu, 0xb557);
        StzAbsX(cpu, 0xb558, FOE_HEIGHT);
        SetAbsY(cpu, 0xb55b, FOE_HIT_BY, 0);
        LdaDp(cpu, 0xb561, START_DELAY);
        StaAbsY(cpu, 0xb563, TASK_WORD_C);
        LdaDp(cpu, 0xb566, FOE_FLOOR_KIND);
        SubImm(cpu, 0xb568, 0x4d);
        if (!Bmi(cpu, 0xb56c)) {
            Tax(cpu, 0xb56e);
            LdaLongX(cpu, 0xb56f, FOE_HEIGHTS);
            AndImm(cpu, 0xb573, 7);
            StaAbsY(cpu, 0xb576, FOE_HEIGHT);
        }
        LdaDp(cpu, 0xb579, FOE_FLOOR_KIND);
        /* Kinds $50-$52 look like $4D-$4F and float one step higher. */
        CmpImm(cpu, 0xb57b, 0x50);
        if (!Bcc(cpu, 0xb57e)) {
            CmpImm(cpu, 0xb580, 0x53);
            if (!Bcs(cpu, 0xb583)) {
                SubImm(cpu, 0xb585, 0x50);
                AddImm(cpu, 0xb589, 0x4d);
            }
        }
        StaDp(cpu, 0xb58d, FOE_FLOOR_KIND);
        SubImm(cpu, 0xb58f, 0x40);
        StaDp(cpu, 0xb593, FOE_ART_KIND);
        LdyDp(cpu, 0xb595, NEW_FOE);
        StaAbsY(cpu, 0xb597, FOE_KIND);
        GUEST_CALL(JsrBody(cpu, 0xb59a, FoeArtLoad));
        LdxDp(cpu, 0xb59d, FOE_ART_KIND);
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
    enum { SHARED_KIND = 0x48 };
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
    StxDp(cpu, 0xb5d5, FOE_ART_COUNT);
    StxDp(cpu, 0xb5d7, FOE_COPY + 2);
    StxDp(cpu, 0xb5d9, FOE_ART_TILE);
    for (unsigned i = 0; i < 12; ++i)
        StxAbs(cpu, (uint16_t)(0xb5db + 3 * i), (uint16_t)(FOE_ART_LOADED + 2 * i));
    for (unsigned i = 0; i < 12; ++i)
        StxAbs(cpu, (uint16_t)(0xb5ff + 3 * i), (uint16_t)(FOE_ART_NUMBER + 2 * i));
    SetAbs(cpu, 0xb623, NEXT_FOE_ART_NUMBER, 1);
    SetDp(cpu, 0xb629, FOE_TILE_PRIORITY, 0x30);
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
                StaDp(cpu, 0xb646, FOE_FLOOR_KIND);
                /* Kinds $50-$52 look like $4D-$4F and float one step higher. */
                CmpImm(cpu, 0xb648, 0x50);
                if (!Bcc(cpu, 0xb64b)) {
                    CmpImm(cpu, 0xb64d, 0x53);
                    if (!Bcs(cpu, 0xb650)) {
                        SubImm(cpu, 0xb652, 0x50);
                        AddImm(cpu, 0xb656, 0x4d);
                    }
                }
                StaDp(cpu, 0xb65a, SHARED_KIND);
                Txa(cpu, 0xb65c);
                StaAbsY(cpu, 0xb65d, FOE_OBJECTS);
                LdaAbsX(cpu, 0xb660, OBJECT_TASK);
                StxDp(cpu, 0xb663, FOE_OBJECT);
                Tax(cpu, 0xb665);
                LdaDp(cpu, 0xb666, SHARED_KIND);
                SubImm(cpu, 0xb668, 0x40);
                StaAbsX(cpu, 0xb66c, FOE_KIND);
                StaDp(cpu, 0xb66f, FOE_ART_KIND);
                StxDp(cpu, 0xb671, FOE_TASK);
                Tax(cpu, 0xb673);
                LdaLongX(cpu, 0xb674, FOE_BEHAVIORS);
                AndImm(cpu, 0xb678, 0xff);
                LdxDp(cpu, 0xb67b, FOE_TASK);
                StaAbsX(cpu, 0xb67d, TASK_WORD_B);
                StzAbsX(cpu, 0xb680, FOE_HEIGHT);
                LdaDp(cpu, 0xb683, FOE_FLOOR_KIND);
                CmpImm(cpu, 0xb685, 0x53);
                if (!Bcs(cpu, 0xb688)) {
                    SubImm(cpu, 0xb68a, 0x4d);
                    if (!Bmi(cpu, 0xb68e)) {
                        Tax(cpu, 0xb690);
                        LdaLongX(cpu, 0xb691, FOE_HEIGHTS);
                        AndImm(cpu, 0xb695, 7);
                        CmpImm(cpu, 0xb698, 8);
                        while (Bcs(cpu, 0xb69b)) {}
                        LdxDp(cpu, 0xb69d, FOE_TASK);
                        StaAbsX(cpu, 0xb69f, FOE_HEIGHT);
                    }
                }
                GUEST_CALL(JsrBody(cpu, 0xb6a2, FoeArtLoad));
                GUEST_CALL(JsrBody(cpu, 0xb6a5, FoeCellShape));
                LdxDp(cpu, 0xb6a8, FOE_ART_KIND);
                LdaAbsX(cpu, 0xb6aa, FOE_ART_NUMBER);
                AndImm(cpu, 0xb6ad, 0xff);
                if (!Bne(cpu, 0xb6b0)) {
                    Sep(cpu, 0xb6b2, 0x20);
                    LdaAbs(cpu, 0xb6b4, NEXT_FOE_ART_NUMBER);
                    StaAbsX(cpu, 0xb6b7, FOE_ART_NUMBER);
                    Rep(cpu, 0xb6ba, 0x20);
                    IncAbs(cpu, 0xb6bc, NEXT_FOE_ART_NUMBER);
                }
                LdxDp(cpu, 0xb6bf, FOE_TASK);
                SetAbsX(cpu, 0xb6c1, FOE_HIT_BY, NOBODY);
                StaAbsX(cpu, 0xb6c7, FOE_STAR_OWNER);
                StzAbsX(cpu, 0xb6ca, TASK_WORD_C);
                IncAbs(cpu, 0xb6cd, FOE_COUNT);
                LdxDp(cpu, 0xb6d0, FOE_OBJECT);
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

/* $82:B70E: shape of the cell that FOE_OBJECT stands on, for its task. */
static RecompReturn FoeCellShape(CpuState *cpu) {
    LdxDp(cpu, 0xb70e, FOE_OBJECT);
    LdaAbsX(cpu, 0xb710, OBJECT_Y);
    Xba(cpu, 0xb713);
    OraAbs(cpu, 0xb714, COURSE_WIDTH);
    StaLong(cpu, 0xb717, WRMPYA);
    LdaAbsX(cpu, 0xb71b, OBJECT_X);
    AddLong(cpu, 0xb71e, RDMPYL);
    Tax(cpu, 0xb723);
    LdaAbsX(cpu, 0xb724, CELL_SHAPES);
    AndImm(cpu, 0xb727, 0xff);
    LdxDp(cpu, 0xb72a, FOE_TASK);
    StaAbsX(cpu, 0xb72c, FOE_CELL_SHAPE);
    return Rts(cpu, 0xb72f);
}

/* $82:B730: load the picture of FOE_ART_KIND, once per course. Eight different ones fit. */
static RecompReturn FoeArtLoad(CpuState *cpu) {
    Phy(cpu, 0xb730);
    LdaDp(cpu, 0xb731, FOE_ART_KIND);
    Phb(cpu, 0xb733);
    Sep(cpu, 0xb734, 0x20);
    Tay(cpu, 0xb736);
    Tax(cpu, 0xb737);
    LdaAbsX(cpu, 0xb738, FOE_ART_LOADED);
    if (!Bne(cpu, 0xb73b)) {
        IncAbsX(cpu, 0xb73d, FOE_ART_LOADED);
        LdxDp(cpu, 0xb740, FOE_ART_COUNT);
        CpxImm(cpu, 0xb742, 8);
        while (Bcs(cpu, 0xb745)) {}
        LdaLongX(cpu, 0xb747, FOE_ART_SLOTS);
        StaDp(cpu, 0xb74b, FOE_ART_TILE);
        IncDp(cpu, 0xb74d, FOE_ART_COUNT);
        Rep(cpu, 0xb74f, 0x20);
        Tyx(cpu, 0xb751);
        Tya(cpu, 0xb752);
        AslA(cpu, 0xb753);
        StaDp(cpu, 0xb754, FOE_ART_KIND_WORD);
        GUEST_CALL(JsrBody(cpu, 0xb756, FoeLayoutBuild));
        GUEST_CALL(JsrBody(cpu, 0xb759, FoeArtUpload));
    }
    Rep(cpu, 0xb75c, 0x20);
    Plb(cpu, 0xb75e);
    Ply(cpu, 0xb75f);
    return Rts(cpu, 0xb760);
}

/* $82:B769: copy the sprite layout of foe kind Y from ROM piece by piece, then point its tiles
 * at the slot that its picture got and set its priority. */
static RecompReturn FoeLayoutBuild(CpuState *cpu) {
    enum { COPY_TO = 0x52 };
    LdaLongX(cpu, 0xb769, FOE_LAYOUT_ENTRIES);
    AndImm(cpu, 0xb76d, 0xff);
    StaDp(cpu, 0xb770, FOE_LAYOUT_COUNT);
    LdaLongX(cpu, 0xb772, FOE_LAYOUT_BYTES);
    AndImm(cpu, 0xb776, 0xff);
    StaDp(cpu, 0xb779, FOE_PIECE_BYTES);
    LdxDp(cpu, 0xb77b, FOE_ART_KIND_WORD);
    SetDp(cpu, 0xb77d, FOE_PIECE_LIST + 2, 0x82);
    LdaLongX(cpu, 0xb782, FOE_LAYOUT_PIECES);
    StaDp(cpu, 0xb786, FOE_PIECE_LIST);
    LdyImm(cpu, 0xb788, 0);
    Phy(cpu, 0xb78b);
    LdaLongX(cpu, 0xb78c, FOE_LAYOUTS);
    StaDp(cpu, 0xb790, FOE_COPY);
    Tay(cpu, 0xb792);
    for (;;) {
        /* Pieces are 16-bit ROM addresses in bank $89; 0 ends the list. */
        StyDp(cpu, 0xb793, COPY_TO);
        Ply(cpu, 0xb795);
        LdaDpLongY(cpu, 0xb796, FOE_PIECE_LIST);
        if (Beq(cpu, 0xb798)) break;
        Iny(cpu, 0xb79a);
        Iny(cpu, 0xb79b);
        Phy(cpu, 0xb79c);
        Tax(cpu, 0xb79d);
        LdyDp(cpu, 0xb79e, COPY_TO);
        LdaDp(cpu, 0xb7a0, FOE_PIECE_BYTES);
        Mvn(cpu, 0xb7a2, 0x89, 0x00);
        Bra(cpu, 0xb7a5);
    }
    LdyImm(cpu, 0xb7a7, 1);
    LdxDp(cpu, 0xb7aa, FOE_LAYOUT_COUNT);
    Sep(cpu, 0xb7ac, 0x30);
    do {
        /* Each entry has five bytes. Tiles 8 and 9 and negative ones are shared and stay. */
        LdaDpLongY(cpu, 0xb7ae, FOE_COPY);
        if (!Bmi(cpu, 0xb7b0)) {
            CmpImm(cpu, 0xb7b2, 8);
            if (!Beq(cpu, 0xb7b4)) {
                CmpImm(cpu, 0xb7b6, 9);
                if (!Beq(cpu, 0xb7b8)) {
                    Clc(cpu, 0xb7ba);
                    AdcDp(cpu, 0xb7bb, FOE_ART_TILE);
                    StaDpLongY(cpu, 0xb7bd, FOE_COPY);
                }
            }
        }
        Iny(cpu, 0xb7bf);
        LdaDpLongY(cpu, 0xb7c0, FOE_COPY);
        AndImm(cpu, 0xb7c2, 0xcf);
        OraDp(cpu, 0xb7c4, FOE_TILE_PRIORITY);
        StaDpLongY(cpu, 0xb7c6, FOE_COPY);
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
    LdxDp(cpu, 0xb8b6, FOE_ART_KIND_WORD);
    LdaLongX(cpu, 0xb8b8, FOE_UPLOADS);
    StaDp(cpu, 0xb8bc, FOE_COPY);
    Tay(cpu, 0xb8be);
    /* The list is copied from a model, then filled in. */
    LdxImm(cpu, 0xb8bf, (uint16_t)FOE_UPLOAD_MODEL);
    LdaImm(cpu, 0xb8c2, 0xf);
    Mvn(cpu, 0xb8c5, 0x82, 0x00);
    LdyImm(cpu, 0xb8c8, 6);
    LdaDp(cpu, 0xb8cb, FOE_ART_TILE);
    AslA(cpu, 0xb8cd);
    AslA(cpu, 0xb8ce);
    AslA(cpu, 0xb8cf);
    AslA(cpu, 0xb8d0);
    AddImm(cpu, 0xb8d1, 0x6000);
    StaDpLongY(cpu, 0xb8d5, FOE_COPY);
    LdyImm(cpu, 0xb8d7, 0xe);
    AddImm(cpu, 0xb8da, 0x100);
    StaDpLongY(cpu, 0xb8de, FOE_COPY);
    LdxDp(cpu, 0xb8e0, FOE_ART_KIND_WORD);
    LdyImm(cpu, 0xb8e2, 3);
    LdaLongX(cpu, 0xb8e5, FOE_ART_TOP);
    StaDpLongY(cpu, 0xb8e9, FOE_COPY);
    LdyImm(cpu, 0xb8eb, 0xb);
    LdaLongX(cpu, 0xb8ee, FOE_ART_BOTTOM);
    StaDpLongY(cpu, 0xb8f2, FOE_COPY);
    LdyImm(cpu, 0xb8f4, 5);
    LdxDp(cpu, 0xb8f7, FOE_ART_KIND);
    Sep(cpu, 0xb8f9, 0x20);
    LdaLongX(cpu, 0xb8fb, FOE_ART_BANKS);
    StaDpLongY(cpu, 0xb8ff, FOE_COPY);
    LdyImm(cpu, 0xb901, 0xd);
    StaDpLongY(cpu, 0xb904, FOE_COPY);
    Rep(cpu, 0xb906, 0x20);
    LdaDp(cpu, 0xb908, FOE_COPY);
    GUEST_CALL(JslBody(cpu, 0xb90a, FoeImageUpload));
    return Rts(cpu, 0xb90e);
}

/* $82:B9C7: start position of every Gordo. Those on a path also enter the list of things that
 * can hide a ball. */
static RecompReturn GordosBuild(CpuState *cpu) {
    enum {
        GORDO_TASK = 0x00,
        /* Words of the task, see decomp_gordos.c. */
        GORDO_OBJECT = TASK_WORD_A, GORDO_KIND = TASK_WORD_B, GORDO_SHADOW_X = TASK_WORD_E,
        GORDO_SHADOW_Y = TASK_WORD_F,
    };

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
                    StyDp(cpu, 0xb9e9, GORDO_TASK);
                    StaAbsY(cpu, 0xb9eb, GORDO_KIND);
                    Txa(cpu, 0xb9ee);
                    StaAbsY(cpu, 0xb9ef, GORDO_OBJECT);
                    LdaAbs(cpu, 0xb9f2, GORDO_COUNT);
                    AslA(cpu, 0xb9f5);
                    Tay(cpu, 0xb9f6);
                    Txa(cpu, 0xb9f7);
                    StaAbsY(cpu, 0xb9f8, GORDO_OBJECTS);
                    IncAbs(cpu, 0xb9fb, GORDO_COUNT);
                    LdyDp(cpu, 0xb9fe, GORDO_TASK);
                    GUEST_CALL(JslBody(cpu, 0xba00, GordoSetup));
                    LdxAbsY(cpu, 0xba04, GORDO_OBJECT);
                    Bra(cpu, 0xba07);
                } else {
                    /* One that bobs. */
                    LdyAbsX(cpu, 0xba09, OBJECT_TASK);
                    StyDp(cpu, 0xba0c, GORDO_TASK);
                    StaAbsY(cpu, 0xba0e, GORDO_KIND);
                    Txa(cpu, 0xba11);
                    StaAbsY(cpu, 0xba12, GORDO_OBJECT);
                }
                SetAbsY(cpu, 0xba15, TASK_X_FRACTION, 0x8000);
                /* The step of the physics that finds the floor below a ball does it for a Gordo. */
                StaAbs(cpu, 0xba1b, X_FRACTION);
                StaDp(cpu, 0xba1e, PROJECT_X_FRACTION);
                StaAbsY(cpu, 0xba20, TASK_Y_FRACTION);
                StaAbs(cpu, 0xba23, Y_FRACTION);
                StaDp(cpu, 0xba26, PROJECT_Y_FRACTION);
                LdaAbsX(cpu, 0xba28, OBJECT_X);
                StaAbsY(cpu, 0xba2b, TASK_X_CELL);
                StaAbs(cpu, 0xba2e, X_CELL);
                StaDp(cpu, 0xba31, PROJECT_X_CELL);
                LdaAbsX(cpu, 0xba33, OBJECT_Y);
                StaAbsY(cpu, 0xba36, TASK_Y_CELL);
                StaAbs(cpu, 0xba39, Y_CELL);
                StaDp(cpu, 0xba3c, PROJECT_Y_CELL);
                GUEST_CALL(JslGuest(cpu, 0xba3e, AT(KdcHleBallCellUpdate)));
                LdyDp(cpu, 0xba42, GORDO_TASK);
                LdaAbs(cpu, 0xba44, FLOOR_FRACTION);
                StaAbsY(cpu, 0xba47, TASK_Z_FRACTION);
                StaDp(cpu, 0xba4a, PROJECT_Z_FRACTION);
                LdaAbs(cpu, 0xba4c, FLOOR_LEVEL);
                StaAbsY(cpu, 0xba4f, TASK_Z_LEVEL);
                StaDp(cpu, 0xba52, PROJECT_Z_LEVEL);
                GUEST_CALL(JslGuest(cpu, 0xba54, AT(KdcHleProjectPosition)));
                LdyDp(cpu, 0xba58, GORDO_TASK);
                LdaAbs(cpu, 0xba5a, WORLD_X);
                StaAbsY(cpu, 0xba5d, TASK_SCREEN_X);
                StaAbsY(cpu, 0xba60, GORDO_SHADOW_X);
                LdaAbs(cpu, 0xba63, COURSE_PIXEL_HEIGHT);
                SubAbs(cpu, 0xba66, WORLD_Y);
                StaAbsY(cpu, 0xba6a, TASK_SCREEN_Y);
                StaAbsY(cpu, 0xba6d, GORDO_SHADOW_Y);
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
    StzDp(cpu, 0xba87, PATH_CELL);
    StzDp(cpu, 0xba89, PATH_ROW);
    do {
        StzDp(cpu, 0xba8b, PATH_COLUMN);
        do {
            GUEST_CALL(JsrBody(cpu, 0xba8d, GordoPathJoin));
            IncDp(cpu, 0xba90, PATH_CELL);
            LdaDp(cpu, 0xba92, PATH_COLUMN);
            IncA(cpu, 0xba94);
            StaDp(cpu, 0xba95, PATH_COLUMN);
            CmpAbs(cpu, 0xba97, COURSE_WIDTH);
        } while (Bcc(cpu, 0xba9a));
        LdaDp(cpu, 0xba9c, PATH_ROW);
        IncA(cpu, 0xba9e);
        StaDp(cpu, 0xba9f, PATH_ROW);
        CmpAbs(cpu, 0xbaa1, COURSE_HEIGHT);
    } while (Bcc(cpu, 0xbaa4));
    return Rts(cpu, 0xbaa6);
}

/* $82:BAA7: keep the openings of cell PATH_CELL that a neighbor answers. A piece without
 * any becomes the kind on which a Gordo stays. */
static RecompReturn GordoPathJoin(CpuState *cpu) {
    LdaDp(cpu, 0xbaa7, PATH_CELL);
    GUEST_CALL(JsrBody(cpu, 0xbaa9, PathOpenings));
    StaDp(cpu, 0xbaac, PATH_OPEN);
    if (!Bne(cpu, 0xbaae)) return Rts(cpu, 0xbab0);
    StzDp(cpu, 0xbab1, PATH_JOINED);
    GUEST_CALL(JsrBody(cpu, 0xbab3, PathJoinUp));
    GUEST_CALL(JsrBody(cpu, 0xbab6, PathJoinRight));
    GUEST_CALL(JsrBody(cpu, 0xbab9, PathJoinDown));
    GUEST_CALL(JsrBody(cpu, 0xbabc, PathJoinLeft));
    LdaDp(cpu, 0xbabf, PATH_JOINED);
    if (!Beq(cpu, 0xbac1)) {
        CmpDp(cpu, 0xbac3, PATH_OPEN);
        if (Beq(cpu, 0xbac5)) return Rts(cpu, 0xbadd);
        AndDp(cpu, 0xbac7, PATH_OPEN);
        Tax(cpu, 0xbac9);
        Sep(cpu, 0xbaca, 0x20);
        LdaLongX(cpu, 0xbacc, PATH_KINDS);
        Bra(cpu, 0xbad0);
    } else {
        /* No neighbor joins it. */
        Sep(cpu, 0xbad2, 0x20);
        LdaImm(cpu, 0xbad4, KIND_GORDO_STAYS);
    }
    LdxDp(cpu, 0xbad6, PATH_CELL);
    StaAbsX(cpu, 0xbad8, CELL_FLOOR_KINDS);
    Rep(cpu, 0xbadb, 0x20);
    return Rts(cpu, 0xbadd);
}

/* $82:BADE: does the piece above open downwards? */
static RecompReturn PathJoinUp(CpuState *cpu) {
    LdaDp(cpu, 0xbade, PATH_OPEN);
    AndImm(cpu, 0xbae0, PATH_UP);
    if (!Beq(cpu, 0xbae3)) {
        LdaDp(cpu, 0xbae5, PATH_CELL);
        SubAbs(cpu, 0xbae7, COURSE_WIDTH);
        if (!Bmi(cpu, 0xbaeb)) {
            GUEST_CALL(JsrBody(cpu, 0xbaed, PathOpenings));
            AndImm(cpu, 0xbaf0, PATH_DOWN);
            if (!Beq(cpu, 0xbaf3)) {
                LdaImm(cpu, 0xbaf5, PATH_UP);
                OraDp(cpu, 0xbaf8, PATH_JOINED);
                StaDp(cpu, 0xbafa, PATH_JOINED);
            }
        }
    }
    return Rts(cpu, 0xbafc);
}

/* $82:BAFD: does the piece to the right open to the left? */
static RecompReturn PathJoinRight(CpuState *cpu) {
    LdaDp(cpu, 0xbafd, PATH_OPEN);
    AndImm(cpu, 0xbaff, PATH_RIGHT);
    if (!Beq(cpu, 0xbb02)) {
        LdaDp(cpu, 0xbb04, PATH_COLUMN);
        IncA(cpu, 0xbb06);
        CmpAbs(cpu, 0xbb07, COURSE_WIDTH);
        if (!Bcs(cpu, 0xbb0a)) {
            LdaDp(cpu, 0xbb0c, PATH_CELL);
            IncA(cpu, 0xbb0e);
            GUEST_CALL(JsrBody(cpu, 0xbb0f, PathOpenings));
            AndImm(cpu, 0xbb12, PATH_LEFT);
            if (!Beq(cpu, 0xbb15)) {
                LdaImm(cpu, 0xbb17, PATH_RIGHT);
                OraDp(cpu, 0xbb1a, PATH_JOINED);
                StaDp(cpu, 0xbb1c, PATH_JOINED);
            }
        }
    }
    return Rts(cpu, 0xbb1e);
}

/* $82:BB1F: does the piece below open upwards? */
static RecompReturn PathJoinDown(CpuState *cpu) {
    LdaDp(cpu, 0xbb1f, PATH_OPEN);
    AndImm(cpu, 0xbb21, PATH_DOWN);
    if (!Beq(cpu, 0xbb24)) {
        LdaDp(cpu, 0xbb26, PATH_CELL);
        AddAbs(cpu, 0xbb28, COURSE_WIDTH);
        CmpAbs(cpu, 0xbb2c, CELL_COUNT);
        if (!Bcs(cpu, 0xbb2f)) {
            GUEST_CALL(JsrBody(cpu, 0xbb31, PathOpenings));
            AndImm(cpu, 0xbb34, PATH_UP);
            if (!Beq(cpu, 0xbb37)) {
                LdaImm(cpu, 0xbb39, PATH_DOWN);
                OraDp(cpu, 0xbb3c, PATH_JOINED);
                StaDp(cpu, 0xbb3e, PATH_JOINED);
            }
        }
    }
    return Rts(cpu, 0xbb40);
}

/* $82:BB41: does the piece to the left open to the right? */
static RecompReturn PathJoinLeft(CpuState *cpu) {
    LdaDp(cpu, 0xbb41, PATH_OPEN);
    AndImm(cpu, 0xbb43, PATH_LEFT);
    if (!Beq(cpu, 0xbb46)) {
        LdaDp(cpu, 0xbb48, PATH_COLUMN);
        DecA(cpu, 0xbb4a);
        if (!Bmi(cpu, 0xbb4b)) {
            LdaDp(cpu, 0xbb4d, PATH_CELL);
            DecA(cpu, 0xbb4f);
            GUEST_CALL(JsrBody(cpu, 0xbb50, PathOpenings));
            AndImm(cpu, 0xbb53, PATH_RIGHT);
            if (!Beq(cpu, 0xbb56)) {
                LdaImm(cpu, 0xbb58, PATH_LEFT);
                OraDp(cpu, 0xbb5b, PATH_JOINED);
                StaDp(cpu, 0xbb5d, PATH_JOINED);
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
    SetDp(cpu, 0xbbb1, SPINNER_UPLOADS_FROM, 0);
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
    /* Words of the task, see decomp_gordos.c. */
    enum { SPINNER_LISTS = TASK_WORD_A, SPINNER_PAIR = TASK_WORD_B };

    LdaAbsX(cpu, 0xbbed, KIND_COUNTS);
    if (!Beq(cpu, 0xbbf0)) {
        Phy(cpu, 0xbbf2);
        GUEST_CALL(CreateTask(cpu, 0xbbf3, TASK_SPINNERS));
        LdaDp(cpu, 0xbbfa, SPINNER_UPLOADS_FROM);
        StaAbsY(cpu, 0xbbfc, SPINNER_LISTS);
        SetDp(cpu, 0xbbff, SPINNER_UPLOADS_FROM, 0x14);
        Pla(cpu, 0xbc04);
        StaAbsY(cpu, 0xbc05, SPINNER_PAIR);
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
        JSL_AWAY(0xbc14, AT(GraphicsLoad));
        LdaImm(cpu, 0xbc18, 0x18);
        JSL_AWAY(0xbc1b, AT(PaletteLoad));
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
        JSL_AWAY(0xbc79, AT(SwitchTilesLoad));
        GUEST_CALL(CreateTask(cpu, 0xbc7d, TASK_SKY_SWITCH));
        SetAbs(cpu, 0xbc84, SKY_SWITCH_USES, 3);
    }
    LdaImm(cpu, 0xbc8a, 0x11);
    JSL_AWAY(0xbc8d, AT(PaletteLoad));
    LdaImm(cpu, 0xbc91, 0);
    LdxAbs(cpu, 0xbc94, IS_NIGHT);
    if (!Beq(cpu, 0xbc97)) LdaImm(cpu, 0xbc99, 1);
    JSL_AWAY(0xbc9c, AT(CourseSkyPaletteLoad));
    LdaAbs(cpu, 0xbca0, SPINNER_SWITCH_COUNTS);
    if (!Beq(cpu, 0xbca3)) {
        AndImm(cpu, 0xbca5, 0xff);
        if (!Bne(cpu, 0xbca8)) IncAbs(cpu, 0xbcaa, SPINNERS_ON);
        LdaImm(cpu, 0xbcad, 1);
        JSL_AWAY(0xbcb0, AT(SwitchTilesLoad));
        GUEST_CALL(CreateTask(cpu, 0xbcb4, TASK_SPINNER_SWITCH));
    }
    LdaAbs(cpu, 0xbcbb, WATER_SWITCH_COUNTS);
    if (!Beq(cpu, 0xbcbe)) {
        AndImm(cpu, 0xbcc0, 0xff);
        if (!Bne(cpu, 0xbcc3)) IncAbs(cpu, 0xbcc5, WATER_OFF);
        LdaImm(cpu, 0xbcc8, 2);
        JSL_AWAY(0xbccb, AT(SwitchTilesLoad));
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
            JSL_AWAY(0xbd0c, AT(ReloadScenery));
        }
    }
    return Rtl(cpu, 0xbd10);
    }
}

/* $82:BD11: carry set if the course has a kind from A to X. */
static RecompReturn AnyKindBetween(CpuState *cpu) {
    enum { KINDS_END = 0xba };
    Inx(cpu, 0xbd11);
    StxDp(cpu, 0xbd12, KINDS_END);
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
        CpxDp(cpu, 0xbd1d, KINDS_END);
    } while (Bcc(cpu, 0xbd1f));
    Rep(cpu, 0xbd21, 0x20);
    Clc(cpu, 0xbd23);
    return Rts(cpu, 0xbd24);
}

/* $82:BD29: the task that animates boosters, or else warps. */
static RecompReturn BoostersBuild(CpuState *cpu) {
    Sep(cpu, 0xbd29, 0x20);
    LdxImm(cpu, 0xbd2b, KIND_BOOSTER);
    do {
        LdaAbsX(cpu, 0xbd2e, KIND_COUNTS);
        if (Bne(cpu, 0xbd31)) goto has_boosters;
        Inx(cpu, 0xbd33);
        CpxImm(cpu, 0xbd34, KIND_BOOSTER + 4);
    } while (Bcc(cpu, 0xbd37));
    LdxImm(cpu, 0xbd39, KIND_WARP);
    do {
        LdaAbsX(cpu, 0xbd3c, KIND_COUNTS);
        if (Bne(cpu, 0xbd3f)) goto has_warps;
        Inx(cpu, 0xbd41);
        CpxImm(cpu, 0xbd42, KIND_WARP + 10);
    } while (Bcc(cpu, 0xbd45));
    Rep(cpu, 0xbd47, 0x20);
    Bra(cpu, 0xbd49);
    return Rts(cpu, 0xbd5b);
has_boosters:
    Rep(cpu, 0xbd4b, 0x20);
    LdaImm(cpu, 0xbd4d, TASK_BOOSTERS);
    Bra(cpu, 0xbd50);
    goto create;
has_warps:
    Rep(cpu, 0xbd52, 0x20);
    LdaImm(cpu, 0xbd54, TASK_WARPS);
create:
    GUEST_CALL(JslGuest(cpu, 0xbd57, AT(KdcHleTaskCreate)));
    return Rts(cpu, 0xbd5b);
}

/* $82:BD5C: note the cell of a warp. Warps lead to one of the same kind: $B0-$B3, $B4-$B7,
 * $B8, $B9. */
static RecompReturn WarpAdd(CpuState *cpu) {
    LdaDp(cpu, 0xbd5c, SCAN_KIND);
    CmpImm(cpu, 0xbd5e, KIND_WARP);
    if (!Bcc(cpu, 0xbd61)) {
        CmpImm(cpu, 0xbd63, KIND_WARP + 4);
        if (Bcc(cpu, 0xbd66)) goto group_a;
        CmpImm(cpu, 0xbd68, KIND_WARP + 8);
        if (Bcc(cpu, 0xbd6b)) goto group_b;
        CmpImm(cpu, 0xbd6d, KIND_WARP + 8);
        if (Beq(cpu, 0xbd70)) goto group_c;
        CmpImm(cpu, 0xbd72, KIND_WARP + 9);
        if (Beq(cpu, 0xbd75)) goto group_d;
    }
    return Rts(cpu, 0xbd77);
group_d:
    LdyDp(cpu, 0xbd78, WARPS_D);
    LdaDp(cpu, 0xbd7a, SCAN_COLUMN);
    StaAbsY(cpu, 0xbd7c, WARP_D_X);
    LdaDp(cpu, 0xbd7f, SCAN_ROW);
    StaAbsY(cpu, 0xbd81, WARP_D_Y);
    IncDp(cpu, 0xbd84, WARPS_D);
    IncDp(cpu, 0xbd86, WARPS_D);
    return Rts(cpu, 0xbd88);
group_c:
    LdyDp(cpu, 0xbd89, WARPS_C);
    LdaDp(cpu, 0xbd8b, SCAN_COLUMN);
    StaAbsY(cpu, 0xbd8d, WARP_C_X);
    LdaDp(cpu, 0xbd90, SCAN_ROW);
    StaAbsY(cpu, 0xbd92, WARP_C_Y);
    IncDp(cpu, 0xbd95, WARPS_C);
    IncDp(cpu, 0xbd97, WARPS_C);
    return Rts(cpu, 0xbd99);
group_b:
    LdyDp(cpu, 0xbd9a, WARPS_B);
    LdaDp(cpu, 0xbd9c, SCAN_COLUMN);
    StaAbsY(cpu, 0xbd9e, WARP_B_X);
    LdaDp(cpu, 0xbda1, SCAN_ROW);
    StaAbsY(cpu, 0xbda3, WARP_B_Y);
    IncDp(cpu, 0xbda6, WARPS_B);
    IncDp(cpu, 0xbda8, WARPS_B);
    return Rts(cpu, 0xbdaa);
group_a:
    LdyDp(cpu, 0xbdab, WARPS_A);
    LdaDp(cpu, 0xbdad, SCAN_COLUMN);
    StaAbsY(cpu, 0xbdaf, WARP_A_X);
    LdaDp(cpu, 0xbdb2, SCAN_ROW);
    StaAbsY(cpu, 0xbdb4, WARP_A_Y);
    IncDp(cpu, 0xbdb7, WARPS_A);
    IncDp(cpu, 0xbdb9, WARPS_A);
    return Rts(cpu, 0xbdbb);
}

/* $82:EEED: A = elevation of the first cell of kind A, with its place in FOUND_COLUMN and
 * FOUND_ROW; $FFFF if there is none. */
RecompReturn FindFloorKind(CpuState *cpu) {
    StaDp(cpu, 0xeeed, WANTED_KIND);
    StzDp(cpu, 0xeeef, FOUND_COLUMN);
    StzDp(cpu, 0xeef1, FOUND_ROW);
    LdxImm(cpu, 0xeef3, 0);
    Sep(cpu, 0xeef6, 0x20);
    for (;;) {
        LdaAbsX(cpu, 0xeef8, CELL_FLOOR_KINDS);
        CmpDp(cpu, 0xeefb, WANTED_KIND);
        if (Beq(cpu, 0xeefd)) {
            Rep(cpu, 0xef1a, 0x20);
            LdaAbsX(cpu, 0xef1c, CELL_ELEVATIONS);
            AndImm(cpu, 0xef1f, 0xff);
            return Rtl(cpu, 0xef22);
        }
        Inx(cpu, 0xeeff);
        IncDp(cpu, 0xef00, FOUND_COLUMN);
        LdaDp(cpu, 0xef02, FOUND_COLUMN);
        CmpAbs(cpu, 0xef04, COURSE_WIDTH);
        if (!Bne(cpu, 0xef07)) {
            StzDp(cpu, 0xef09, FOUND_COLUMN);
            IncDp(cpu, 0xef0b, FOUND_ROW);
            LdaDp(cpu, 0xef0d, FOUND_ROW);
            CmpAbs(cpu, 0xef0f, COURSE_HEIGHT);
            if (!Bne(cpu, 0xef12)) break;
        }
    }
    Rep(cpu, 0xef14, 0x20);
    LdaImm(cpu, 0xef16, 0xffff);
    return Rtl(cpu, 0xef19);
}

const KdcRoutine kdc_course_objects_routines[] = {
    { 0x82b2eb, 3, 0, ObjectsBuild, NULL },
    { 0x82b3af, 2, 0, ObjectAdd, NULL },
    { 0x82b42f, 2, 0, ObjectPlace, NULL },
    { 0x82b44b, 2, 0, ObjectHeight, NULL },
    { 0x82b497, 3, 0, IntroFoesBuild, NULL },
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

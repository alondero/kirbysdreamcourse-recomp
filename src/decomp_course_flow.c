/* Game flow around the points where optional features act: the mode loop at
 * $80:F0E2, menus, course loaders, the aiming controls and score screens.
 *
 * Short routines are recovered whole. Elsewhere a function owns one block: the
 * instructions from its PC up to the next call or wait, where interpretation
 * resumes. A block that is itself a call enters the callee in the interpreter
 * with the original return frame, because the callee can run for many frames or
 * wait as a task, which discards that frame.
 *
 * REACH(pc) announces a flow point. A handler may edit the guest state or send
 * the game elsewhere, exactly as if it had run before the instruction at pc. */
#include "decomp_course_flow.h"

#include "decomp_65816.h"
#include "decomp_aim_controls.h"
#include "decomp_aim_preview.h"
#include "decomp_sprite_queue.h"
#include "decomp_upload_queue.h"
#include "flow_points.h"

/* Words shared by several blocks. */
enum {
    JOY_PRESSED = 0x006b,            /* new buttons, player in control */
    DEMO = 0x00c2,                   /* attract mode is playing */
    TWO_PLAYER = 0x17ff,
    PLAYER_WORD = 0x1803,
    COURSE = 0x6a5a, COURSE_WORD = 0x6a5c, HOLE = 0x6a5e, HOLE_WORD = 0x6a60,
    ALTERNATE_COLORS = 0x6a2e,
    MAP_LONG = 0xabb6,               /* map number times three */
    MENU_CURSOR = 0xea86, MENU_CURSOR_SAVED = 0xea88, MENU_CAN_CANCEL = 0xea8a,
    TERRAIN_BUCKETS_ENABLED = 0xed07,
    LESSON = 0xed5b,                 /* the rules demonstration */
    DP_CURRENT_SLOT = 0xd2,
    POWER_MAX = 0x6b3c,
};
#define PALETTE_COPY_COURSE 0x8090e7u
#define STREAM_DECODE 0x809f18u
#define UPLOAD_LIST 0x808696u

#define ANNOUNCE(pc) \
    GuestBoundary(cpu, (pc)); \
    uint32_t flow_next = KdcFlowReach(cpu, (uint32_t)cpu->PB << 16 | (pc)); \
    if (flow_next) return interp_bridge_lle_yield_unwind(cpu, flow_next)
#define REACH(pc) do { \
        ANNOUNCE(pc); \
        if (!GuestNative16(cpu)) return GuestDecline(cpu, (pc)); \
    } while (0)
/* A point on the first instruction of a routine that compiled code calls too.
 * Declining there would unwind to the interpreter, which announces it again. */
#define REACH_ENTRY(pc, frame_size) do { \
        ANNOUNCE(pc); \
        if (!GuestNative16(cpu)) return GuestRunOriginal(cpu, (pc), (frame_size)); \
    } while (0)

/* JSL or JSR to a routine that is not recovered; interpretation continues there. */
static RecompReturn CallOriginal(CpuState *cpu, uint16_t pc, uint32_t target) {
    PushLongFrame(cpu, pc, (uint8_t)(target >> 16));
    return GuestResumeOriginal(cpu, (uint16_t)target);
}
static RecompReturn CallNearOriginal(CpuState *cpu, uint16_t pc, uint16_t target) {
    PushNearFrame(cpu, pc);
    return GuestResumeOriginal(cpu, target);
}

/* Every block starts at a point or from native 16-bit code. */
#define BLOCK(Name, pc, Body) \
    RecompReturn Name(CpuState *cpu) { return GuestContinue(cpu, (pc), Body); }

/* ---- Mode loop, bank $80 --------------------------------------------------- */

/* $80:F0FF: the console is initialized; clear one save block if asked to. */
static RecompReturn BootReady(CpuState *cpu) {
    REACH(0xf0ff);
    LdaImm(cpu, 0xf0ff, 0x16d9);
    return GuestResumeOriginal(cpu, 0xf102);
}
BLOCK(KdcFlowBootReady, 0xf0ff, BootReady)

/* $80:F120: enter the title screen. */
static RecompReturn EnterTitle(CpuState *cpu) {
    REACH(0xf120);
    return CallOriginal(cpu, 0xf120, 0x83dfaa);
}
BLOCK(KdcFlowEnterTitle, 0xf120, EnterTitle)

/* $80:F141: run the title screen. */
static RecompReturn RunTitle(CpuState *cpu) {
    REACH(0xf141);
    return CallOriginal(cpu, 0xf141, 0x83b557);
}
BLOCK(KdcFlowRunTitle, 0xf141, RunTitle)

/* $80:F15D: the title timed out; alternate between the two demonstrations. */
static RecompReturn EnterDemo(CpuState *cpu) {
    REACH(0xf15d);
    LdaAbs(cpu, 0xf15d, 0x6a66);
    EorImm(cpu, 0xf160, 1);
    StaAbs(cpu, 0xf163, 0x6a66);
    (void)Bne(cpu, 0xf166);          /* both ways lead to $F168 */
    JmpAbs(cpu, 0xf168);
    return GuestResumeOriginal(cpu, 0xf18e);
}
BLOCK(KdcFlowEnterDemo, 0xf15d, EnterDemo)

/* $80:F1DF: player health, lives and scores are initialized. */
static RecompReturn NewGameReady(CpuState *cpu) {
    REACH(0xf1df);
    return CallOriginal(cpu, 0xf1df, 0x81c494);
}
BLOCK(KdcFlowNewGameReady, 0xf1df, NewGameReady)

/* $80:F256: load the selected hole. */
static RecompReturn LoadHole(CpuState *cpu) {
    REACH(0xf256);
    return CallOriginal(cpu, 0xf256, 0x80c12c);
}
BLOCK(KdcFlowLoadHole, 0xf256, LoadHole)

/* $80:F266: the hole is loaded; create its objects. */
static RecompReturn HoleLoaded(CpuState *cpu) {
    REACH(0xf266);
    return CallOriginal(cpu, 0xf266, 0x80c342);
}
BLOCK(KdcFlowHoleLoaded, 0xf266, HoleLoaded)

/* $80:F48C: the hole is finished; count its last shot. */
static RecompReturn HoleFinished(CpuState *cpu) {
    REACH(0xf48c);
    LdxAbs(cpu, 0xf48c, PLAYER_WORD);
    IncAbsX(cpu, 0xf48f, 0xd76c);
    LdaImm(cpu, 0xf492, 2);
    return GuestResumeOriginal(cpu, 0xf495);
}
BLOCK(KdcFlowHoleFinished, 0xf48c, HoleFinished)

/* $80:8F5B: one frame of tasks and display, called by every screen. */
static RecompReturn FrameStep(CpuState *cpu) {
    GuestBoundary(cpu, 0x8f5b);
    uint32_t next = KdcFlowReach(cpu, 0x808f5b);
    if (next) return interp_bridge_lle_yield_unwind(cpu, next);
    if (!GuestNative(cpu)) return GuestDecline(cpu, 0x8f5b);
    Php(cpu, 0x8f5b);
    Rep(cpu, 0x8f5c, 0x30);
    return GuestResumeOriginal(cpu, 0x8f5e);
}
BLOCK(KdcFlowFrameStep, 0x8f5b, FrameStep)

/* ---- Course resources, bank $80 -------------------------------------------- */

/* $80:C168: the map number is known; clear two counters before loading it. */
static RecompReturn MapSelected(CpuState *cpu) {
    REACH(0xc168);
    StzAbs(cpu, 0xc168, 0x6a8c);
    StzAbs(cpu, 0xc16b, 0x6a8e);
    return GuestResumeOriginal(cpu, 0xc16e);
}
BLOCK(KdcFlowMapSelected, 0xc168, MapSelected)

static RecompReturn PlayMusic(CpuState *cpu) {
    JmpLong(cpu, 0xc999, 0x80);
    return GuestResumeOriginal(cpu, 0xb4ac);
}

/* $80:C988: this hole's music from the per-course table. */
static RecompReturn HoleMusic(CpuState *cpu) {
    enum { DP_POINTER = 0xbc };
    REACH(0xc988);
    LdxAbs(cpu, 0xc988, COURSE_WORD);
    LdaLongX(cpu, 0xc98b, 0x80c99d);
    StaDp(cpu, 0xc98f, DP_POINTER);
    LdyAbs(cpu, 0xc991, HOLE);
    LdaDpLongY(cpu, 0xc994, DP_POINTER);
    AndImm(cpu, 0xc996, 0xff);
    return PlayMusic(cpu);
}
BLOCK(KdcFlowHoleMusic, 0xc988, HoleMusic)

/* $80:C967: choose and start the music for a course screen. */
static RecompReturn CourseMusic(CpuState *cpu) {
    LdaAbs(cpu, 0xc967, LESSON);
    if (!Beq(cpu, 0xc96a)) {
        LdaImm(cpu, 0xc96c, 0x99);
        Bra(cpu, 0xc96f);
        return PlayMusic(cpu);
    }
    LdaAbs(cpu, 0xc971, DEMO);
    if (!Beq(cpu, 0xc974)) {
        LdaImm(cpu, 0xc976, 0x7e);
        Bra(cpu, 0xc979);
        return PlayMusic(cpu);
    }
    LdaImm(cpu, 0xc97b, 0x7e);
    LdxAbs(cpu, 0xc97e, TERRAIN_BUCKETS_ENABLED);
    if (Bne(cpu, 0xc981)) return PlayMusic(cpu);
    LdaImm(cpu, 0xc983, 0x80);
    StaDp(cpu, 0xc986, 0xbe);
    return HoleMusic(cpu);
}

/* $80:D4FD: A = the course's scenery. */
static RecompReturn SceneryRamp(CpuState *cpu) {
    REACH(0xd4fd);
    AslA(cpu, 0xd4fd);
    Tax(cpu, 0xd4fe);
    LdaLongX(cpu, 0xd4ff, 0x80d517);
    LdyAbs(cpu, 0xd503, ALTERNATE_COLORS);
    if (!Beq(cpu, 0xd506)) LdaLongX(cpu, 0xd508, 0x80d527);
    Tax(cpu, 0xd50c);
    LdaImm(cpu, 0xd50d, 0x28);
    LdyImm(cpu, 0xd510, 0);
    JmpLong(cpu, 0xd513, 0x80);
    return KdcHlePaletteCopy(cpu);
}
BLOCK(KdcFlowSceneryRamp, 0xd4fd, SceneryRamp)

/* $80:D4DD: backdrop color ramp. */
static RecompReturn BackdropRamp(CpuState *cpu) {
    LdaAbs(cpu, 0xd4dd, LESSON);
    if (!Beq(cpu, 0xd4e0)) {
        LdxImm(cpu, 0xd4e2, 0xc6f0);
        LdaAbs(cpu, 0xd4e5, ALTERNATE_COLORS);
        if (!Beq(cpu, 0xd4e8)) LdxImm(cpu, 0xd4ea, 0xc718);
        LdaImm(cpu, 0xd4ed, 0x10);
        LdyImm(cpu, 0xd4f0, 0);
        JmpLong(cpu, 0xd4f3, 0x80);
        return KdcHlePaletteCopy(cpu);
    }
    LdaAbs(cpu, 0xd4f7, COURSE);
    AndImm(cpu, 0xd4fa, 7);
    return SceneryRamp(cpu);
}

/* A = scenery on entry. Returns A and X from a table of
 * four-byte rows: its first and second words. */
static void SceneryPointer(CpuState *cpu, uint16_t pc, uint32_t table) {
    AslA(cpu, pc);
    AslA(cpu, (uint16_t)(pc + 0x1));
    Tax(cpu, (uint16_t)(pc + 0x2));
    LdaLongX(cpu, (uint16_t)(pc + 0x3), table);
    Tay(cpu, (uint16_t)(pc + 0x7));
    LdaLongX(cpu, (uint16_t)(pc + 0x8), table + 2);
    Tax(cpu, (uint16_t)(pc + 0xc));
    Tya(cpu, (uint16_t)(pc + 0xd));
}
/* Two routines load the scenery's tiles and then its tilemap. The first returns
 * the tilemap's row to its caller; the second continues into the loader. */
enum { MAP_TO_CALLER = 0 };
static RecompReturn SceneryMap(CpuState *cpu, uint16_t pc, uint16_t destination) {
    REACH(pc);
    SceneryPointer(cpu, pc, 0x80d768);
    if (destination == MAP_TO_CALLER) return Rtl(cpu, (uint16_t)(pc + 0xe));
    LdyImm(cpu, (uint16_t)(pc + 0xe), destination);
    JmpLong(cpu, (uint16_t)(pc + 0x11), 0x80);
    return GuestResumeOriginal(cpu, 0xcaa9);
}
static RecompReturn SceneryTiles(CpuState *cpu, uint16_t pc, uint16_t destination) {
    REACH(pc);
    SceneryPointer(cpu, pc, 0x80d748);
    LdyImm(cpu, (uint16_t)(pc + 0xe), destination);
    return CallOriginal(cpu, (uint16_t)(pc + 0x11), 0x80caa9);
}
static RecompReturn SceneryLoad(CpuState *cpu, uint16_t pc, uint16_t destination) {
    LdaAbs(cpu, pc, COURSE);
    AndImm(cpu, (uint16_t)(pc + 0x3), 7);
    return SceneryTiles(cpu, (uint16_t)(pc + 0x6), destination);
}
static RecompReturn SceneryA(CpuState *cpu) { return SceneryLoad(cpu, 0xd6e2, 0xd788); }
static RecompReturn SceneryB(CpuState *cpu) { return SceneryLoad(cpu, 0xd712, 0xd791); }
static RecompReturn SceneryTilesA(CpuState *cpu) { return SceneryTiles(cpu, 0xd6e8, 0xd788); }
static RecompReturn SceneryTilesB(CpuState *cpu) { return SceneryTiles(cpu, 0xd718, 0xd791); }
static RecompReturn SceneryMapA(CpuState *cpu) { return SceneryMap(cpu, 0xd703, MAP_TO_CALLER); }
static RecompReturn SceneryMapB(CpuState *cpu) { return SceneryMap(cpu, 0xd733, 0xd79a); }
BLOCK(KdcFlowSceneryTilesA, 0xd6e8, SceneryTilesA)
BLOCK(KdcFlowSceneryTilesB, 0xd718, SceneryTilesB)
BLOCK(KdcFlowSceneryMapA, 0xd703, SceneryMapA)
BLOCK(KdcFlowSceneryMapB, 0xd733, SceneryMapB)

/* The course's ordinary and alternate palettes: two copies of one routine. The
 * interpreter runs the copy and the RTL after it. */
static RecompReturn CopyCoursePalette(CpuState *cpu, uint16_t pc) {
    return CallOriginal(cpu, pc, PALETTE_COPY_COURSE);
}
static RecompReturn SelectCoursePalette(CpuState *cpu, uint16_t pc, uint32_t table) {
    REACH(pc);
    LdaAbs(cpu, pc, COURSE);
    AslA(cpu, (uint16_t)(pc + 0x3));
    Tax(cpu, (uint16_t)(pc + 0x4));
    LdaLongX(cpu, (uint16_t)(pc + 0x5), table);
    return CopyCoursePalette(cpu, (uint16_t)(pc + 0x9));
}
static RecompReturn CoursePalette(CpuState *cpu, uint16_t pc, uint16_t lesson, uint32_t table) {
    LdaAbs(cpu, pc, LESSON);
    if (Beq(cpu, (uint16_t)(pc + 0x3)))
        return SelectCoursePalette(cpu, (uint16_t)(pc + 0xa), table);
    LdaImm(cpu, (uint16_t)(pc + 0x5), lesson);
    Bra(cpu, (uint16_t)(pc + 0x8));
    return CopyCoursePalette(cpu, (uint16_t)(pc + 0x13));
}
static RecompReturn PaletteMain(CpuState *cpu) { return CoursePalette(cpu, 0xd839, 0xda0d, 0x80d869); }
static RecompReturn PaletteAlt(CpuState *cpu) { return CoursePalette(cpu, 0xd851, 0xdb4d, 0x80d8ab); }
static RecompReturn PaletteMainSelect(CpuState *cpu) { return SelectCoursePalette(cpu, 0xd843, 0x80d869); }
static RecompReturn PaletteAltSelect(CpuState *cpu) { return SelectCoursePalette(cpu, 0xd85b, 0x80d8ab); }
BLOCK(KdcFlowPaletteMainSelect, 0xd843, PaletteMainSelect)
BLOCK(KdcFlowPaletteAltSelect, 0xd85b, PaletteAltSelect)

/* ---- Aiming, bank $81 ------------------------------------------------------ */

/* $81:A619: a player's turn begins. */
static RecompReturn TurnBegin(CpuState *cpu) {
    REACH(0xa619);
    return KdcAimTurnBegin(cpu);
}
BLOCK(KdcFlowTurnBegin, 0xa619, TurnBegin)

/* $81:A680: one frame of aiming. */
static RecompReturn AimFrame(CpuState *cpu) {
    REACH(0xa680);
    return KdcAimAimFrame(cpu);
}
BLOCK(KdcFlowAimFrame, 0xa680, AimFrame)

/* $81:AA0E: the length of the predicted path has been chosen. */
static RecompReturn PredictionLength(CpuState *cpu) {
    REACH(0xaa0e);
    LdaAbs(cpu, 0xaa0e, 0x6ad8);
    EorImm(cpu, 0xaa11, 1);
    StaAbs(cpu, 0xaa14, 0xd9ec);
    return KdcAimPreviewFollow(cpu);
}
BLOCK(KdcFlowPredictionLength, 0xaa0e, PredictionLength)

/* $81:BFA9: one frame of choosing spin. */
static RecompReturn SpinFrame(CpuState *cpu) {
    REACH(0xbfa9);
    return KdcAimSpinFrame(cpu);
}
BLOCK(KdcFlowSpinFrame, 0xbfa9, SpinFrame)

/* $81:BFB5: act on the buttons one frame later. */
static RecompReturn SpinButtons(CpuState *cpu) {
    REACH(0xbfb5);
    return KdcAimSpinButtons(cpu);
}
BLOCK(KdcFlowSpinButtons, 0xbfb5, SpinButtons)

/* $81:C005: one frame of the power meter: up to the maximum, then down. */
static RecompReturn PowerFrame(CpuState *cpu) {
    REACH(0xc005);
    return KdcAimPowerFrame(cpu);
}
BLOCK(KdcFlowPowerFrame, 0xc005, PowerFrame)

/* $81:C04C: the shot is committed. */
static RecompReturn ShotCommitted(CpuState *cpu) {
    REACH(0xc04c);
    return CallOriginal(cpu, 0xc04c, 0x81c2e6);
}
BLOCK(KdcFlowShotCommitted, 0xc04c, ShotCommitted)

/* ---- Map loaders, bank $82 ------------------------------------------------- */

/* Decode the first of a loader's streams to `destination`. The decoder runs for
 * several frames, so the interpreter paces it and the remaining streams.
 * X = map index into a table of three-byte pointers. */
static RecompReturn DecodeFirstStream(CpuState *cpu, uint16_t pc, uint32_t table,
                                      uint16_t destination) {
    LdaLongX(cpu, pc, table);
    Tay(cpu, (uint16_t)(pc + 0x4));
    LdaLongX(cpu, (uint16_t)(pc + 0x5), table + 2);
    Tyx(cpu, (uint16_t)(pc + 0x9));
    LdyImm(cpu, (uint16_t)(pc + 0xa), destination);
    return CallOriginal(cpu, (uint16_t)(pc + 0xd), STREAM_DECODE);
}

/* $82:B14B: clear the hole's tilemap, then decode its tilemaps and tiles. */
static RecompReturn LoadMapGraphics(CpuState *cpu) {
    REACH(0xb14b);
    Phb(cpu, 0xb14b);
    StzAbs(cpu, 0xb14c, 0x8bb0);
    LdxImm(cpu, 0xb14f, 0x8bb0);
    LdyImm(cpu, 0xb152, 0x8bb1);
    LdaImm(cpu, 0xb155, 0x17fe);
    Mvn(cpu, 0xb158, 0x7e, 0x7e);
    LdxAbs(cpu, 0xb15b, MAP_LONG);
    return DecodeFirstStream(cpu, 0xb15e, 0x88b670, 0x93b0);
}
BLOCK(KdcFlowLoadMapGraphics, 0xb14b, LoadMapGraphics)

/* $82:B1CA: load the hole's parameters, then decode its collision maps.
 * Interpreted callers reach this; compiled ones use the batched replacement in
 * course_collision.c, which hands an interpreted call back to this PC. */
static RecompReturn LoadMapCollision(CpuState *cpu) {
    enum { DP_POINTER = 0xbc, PARAMETERS = 0x8b90, WIDTH = 0x8b98, HEIGHT = 0x8b9a };
    REACH(0xb1ca);
    LdxImm(cpu, 0xb1ca, 0x6b90);
    LdyImm(cpu, 0xb1cd, 0x6b91);
    StzAbs(cpu, 0xb1d0, 0x6b90);
    LdaImm(cpu, 0xb1d3, 0x2000);
    Mvn(cpu, 0xb1d6, 0x7e, 0x7e);
    LdxAbs(cpu, 0xb1d9, MAP_LONG);
    LdaLongX(cpu, 0xb1dc, 0x88a770);
    StaDp(cpu, 0xb1e0, DP_POINTER);
    LdaLongX(cpu, 0xb1e2, 0x88a772);
    StaDp(cpu, 0xb1e6, DP_POINTER + 2);
    LdyImm(cpu, 0xb1e8, 0);
    do {
        LdaDpLongY(cpu, 0xb1eb, DP_POINTER);
        StaAbsY(cpu, 0xb1ed, PARAMETERS);
        Iny(cpu, 0xb1f0);
        Iny(cpu, 0xb1f1);
        CpyImm(cpu, 0xb1f2, 0x20);
    } while (Bne(cpu, 0xb1f5));
    StzAbs(cpu, 0xb1f7, 0x8b9c);
    /* Tiles to pixels. */
    for (unsigned i = 0; i < 2; ++i) {
        uint16_t pc = (uint16_t)(0xb1fa + 9 * i), size = i ? HEIGHT : WIDTH;
        LdaAbs(cpu, pc, size);
        for (unsigned j = 0; j < 3; ++j) AslA(cpu, (uint16_t)(pc + 3 + j));
        StaAbs(cpu, (uint16_t)(pc + 6), size);
    }
    LdxAbs(cpu, 0xb20c, MAP_LONG);
    return DecodeFirstStream(cpu, 0xb20f, 0x88aa70, 0x6b90);
}
BLOCK(KdcFlowLoadMapCollision, 0xb1ca, LoadMapCollision)

/* ---- Menus, bank $83 ------------------------------------------------------- */

/* $83:B651: Z is clear if Start or A was pressed on the title screen. */
static RecompReturn TitleInput(CpuState *cpu) {
    REACH(0xb651);
    if (Bne(cpu, 0xb651)) return GuestResumeOriginal(cpu, 0xb675);
    DecAbs(cpu, 0xb653, 0xea82);     /* frames until the demonstration */
    if (Bpl(cpu, 0xb656)) return GuestResumeOriginal(cpu, 0xb647);
    IncAbs(cpu, 0xb658, DEMO);
    LdaImm(cpu, 0xb65b, 0xf000);
    StaAbs(cpu, 0xb65e, 0x1016);
    return GuestResumeOriginal(cpu, 0xb661);
}
BLOCK(KdcFlowTitleInput, 0xb651, TitleInput)

/* $83:B64B: read the pad after a title-screen frame. */
static RecompReturn TitlePoll(CpuState *cpu) {
    REACH(0xb64b);
    LdaAbs(cpu, 0xb64b, JOY_PRESSED);
    AndImm(cpu, 0xb64e, 0x1080);
    return TitleInput(cpu);
}
BLOCK(KdcFlowTitlePoll, 0xb64b, TitlePoll)

/* $83:B647: one title-screen frame. */
static RecompReturn TitleFrame(CpuState *cpu) {
    REACH(0xb647);
    return CallOriginal(cpu, 0xb647, 0x808f5b);
}
BLOCK(KdcFlowTitleFrame, 0xb647, TitleFrame)

/* $83:B675: the title screen was accepted. */
static RecompReturn TitleAccepted(CpuState *cpu) {
    REACH(0xb675);
    return CallOriginal(cpu, 0xb675, 0x80ca5a);
}
BLOCK(KdcFlowTitleAccepted, 0xb675, TitleAccepted)

/* $83:B74E: A = the root menu's result, an index into the table at $B764. */
static RecompReturn RootMenuResult(CpuState *cpu) {
    REACH(0xb74e);
    LdxAbs(cpu, 0xb74e, MENU_CURSOR);
    StxAbs(cpu, 0xb751, MENU_CURSOR_SAVED);
    StzAbs(cpu, 0xb754, MENU_CURSOR);
    IncAbs(cpu, 0xb757, MENU_CAN_CANCEL);
    CmpImm(cpu, 0xb75a, 6);
    if (Bcs(cpu, 0xb75d)) return GuestResumeOriginal(cpu, 0xb75d); /* halts */
    AslA(cpu, 0xb75f);
    Tax(cpu, 0xb760);
    return GuestResumeOriginal(cpu, JmpTableX(cpu, 0xb761, 0xb764));
}
BLOCK(KdcFlowRootMenuResult, 0xb74e, RootMenuResult)

/* $83:B83E: a two-player match is chosen. */
static RecompReturn TwoPlayerChosen(CpuState *cpu) {
    REACH(0xb83e);
    LdaImm(cpu, 0xb83e, 1);
    StaAbs(cpu, 0xb841, TWO_PLAYER);
    JmpAbs(cpu, 0xb844);
    return GuestResumeOriginal(cpu, 0xb770);
}
BLOCK(KdcFlowTwoPlayerChosen, 0xb83e, TwoPlayerChosen)

/* $83:B836: A = the two-player submenu's result; negative goes back. */
static RecompReturn TwoPlayerMenuResult(CpuState *cpu) {
    REACH(0xb836);
    Tax(cpu, 0xb836);
    if (Bmi(cpu, 0xb837)) {
        JmpAbs(cpu, 0xb847);
        return GuestResumeOriginal(cpu, 0xb720);
    }
    if (!Beq(cpu, 0xb839)) IncAbs(cpu, 0xb83b, 0xeab9); /* extra course */
    return TwoPlayerChosen(cpu);
}
BLOCK(KdcFlowTwoPlayerMenuResult, 0xb836, TwoPlayerMenuResult)

/* $83:BBD8: a menu's entries are laid out. End the list and upload it. */
static RecompReturn MenuLaidOut(CpuState *cpu) {
    enum { DP_ENTRY_COUNT = 0x4a, ENTRY_X = 0xea8e };
    REACH(0xbbd8);
    LdxDp(cpu, 0xbbd8, DP_ENTRY_COUNT);
    LdaImm(cpu, 0xbbda, 0xffff);
    Sep(cpu, 0xbbdd, 0x20);
    StaAbsX(cpu, 0xbbdf, ENTRY_X);
    Rep(cpu, 0xbbe2, 0x20);
    LdaImm(cpu, 0xbbe4, 0xbb3b);
    GUEST_CALL(JslGuest(cpu, 0xbbe7, UPLOAD_LIST));
    return Rts(cpu, 0xbbeb);
}
BLOCK(KdcFlowMenuLaidOut, 0xbbd8, MenuLaidOut)

/* $83:D518: open course select. */
static RecompReturn CourseSelect(CpuState *cpu) {
    REACH(0xd518);
    LdaImm(cpu, 0xd518, 2);
    StaAbs(cpu, 0xd51b, 0xd7a4);
    StzAbs(cpu, 0xd51e, 0xd852);
    StzAbs(cpu, 0xd521, 0xd854);
    LdaAbs(cpu, 0xd524, TWO_PLAYER);
    if (!Bne(cpu, 0xd527)) {
        JmpLong(cpu, 0xd529, 0x83);
        return GuestResumeOriginal(cpu, 0x9920);
    }
    Bra(cpu, 0xd52d);
    LdaImm(cpu, 0xd52f, 1);
    StaAbs(cpu, 0xd532, 0xd7a2);
    return GuestResumeOriginal(cpu, 0xd535);
}
BLOCK(KdcFlowCourseSelect, 0xd518, CourseSelect)

/* The handicap grid. A row's settings choose the palettes of its tiles. */
enum {
    GRID_ROW = 0x40, GRID_PALETTE = 0xb6, GRID_KEEP = 0xb8, GRID_SETTING = 0xbc,
    GRID_SETTING_BANK = 0xbe, GRID_OFFSET = 0xb0,
};
#define GRID_SETTINGS 0x83de42u
#define GRID_PALETTES 0x83dea1u
#define GRID_TILES 0x83df64u

/* $83:DF35. Give palette X to A tiles from $7F:Y, in three rows. */
static RecompReturn GridPaint(CpuState *cpu) {
    StxDp(cpu, 0xdf35, GRID_PALETTE);
    Phb(cpu, 0xdf37);
    Pea(cpu, 0xdf38, 0x7f7f);
    Plb(cpu, 0xdf3b);
    Plb(cpu, 0xdf3c);
    do {
        Pha(cpu, 0xdf3d);
        for (unsigned i = 0; i < 3; ++i) {
            const uint16_t pc = (uint16_t)(0xdf3e + 10 * i), tile = (uint16_t)(0x40 * i);
            LdaAbsY(cpu, pc, tile);
            AndDp(cpu, (uint16_t)(pc + 3), GRID_KEEP);
            OraDp(cpu, (uint16_t)(pc + 5), GRID_PALETTE);
            StaAbsY(cpu, (uint16_t)(pc + 7), tile);
        }
        Iny(cpu, 0xdf5c);
        Iny(cpu, 0xdf5d);
        Pla(cpu, 0xdf5e);
        DecA(cpu, 0xdf5f);
    } while (Bne(cpu, 0xdf60));
    Plb(cpu, 0xdf62);
    return Rts(cpu, 0xdf63);
}

/* $83:DE48. Player X's setting in the row picks three palettes, for 3, 4 and 3 tiles. */
static RecompReturn GridSetting(CpuState *cpu) {
    Txy(cpu, 0xde48);
    LdaImm(cpu, 0xde49, 0x007e);
    StaDp(cpu, 0xde4c, GRID_SETTING_BANK);
    LdaDp(cpu, 0xde4e, GRID_ROW);
    AslA(cpu, 0xde50);
    Tax(cpu, 0xde51);
    LdaLongX(cpu, 0xde52, GRID_SETTINGS);
    StaDp(cpu, 0xde56, GRID_SETTING);
    LdaDpLongY(cpu, 0xde58, GRID_SETTING);
    AslA(cpu, 0xde5a);
    AslA(cpu, 0xde5b);
    AslA(cpu, 0xde5c);
    Tax(cpu, 0xde5d);
    LdaLongX(cpu, 0xde5e, GRID_PALETTES);
    StaDp(cpu, 0xde62, 0x00);
    LdaLongX(cpu, 0xde64, GRID_PALETTES + 2);
    StaDp(cpu, 0xde68, 0x02);
    LdaLongX(cpu, 0xde6a, GRID_PALETTES + 4);
    StaDp(cpu, 0xde6e, 0x06);
    LdaDp(cpu, 0xde70, GRID_ROW);
    AslA(cpu, 0xde72);
    Tax(cpu, 0xde73);
    LdaLongX(cpu, 0xde74, GRID_TILES);
    Tyx(cpu, 0xde78);
    if (!Beq(cpu, 0xde79)) {
        StaDp(cpu, 0xde7b, GRID_OFFSET);
        LdaImm(cpu, 0xde7d, 0x0020);
        Clc(cpu, 0xde80);
        AdcDp(cpu, 0xde81, GRID_OFFSET);
    }
    Tay(cpu, 0xde83);
    LdaImm(cpu, 0xde84, 0xf3ff);
    StaDp(cpu, 0xde87, GRID_KEEP);
    LdxDp(cpu, 0xde89, 0x00);
    LdaImm(cpu, 0xde8b, 3);
    GUEST_CALL(JsrBody(cpu, 0xde8e, GridPaint));
    LdxDp(cpu, 0xde91, 0x02);
    LdaImm(cpu, 0xde93, 4);
    GUEST_CALL(JsrBody(cpu, 0xde96, GridPaint));
    LdxDp(cpu, 0xde99, 0x06);
    LdaImm(cpu, 0xde9b, 3);
    JmpAbs(cpu, 0xde9e);
    return GridPaint(cpu);
}

/* $83:DF0E. Mark row A for both players with the bits in X. */
static RecompReturn GridMark(CpuState *cpu) {
    StxDp(cpu, 0xdf0e, 0x00);
    AslA(cpu, 0xdf10);
    Tax(cpu, 0xdf11);
    LdaLongX(cpu, 0xdf12, GRID_TILES);
    StaDp(cpu, 0xdf16, 0x02);
    Tay(cpu, 0xdf18);
    LdaImm(cpu, 0xdf19, 0xf7ff);
    StaDp(cpu, 0xdf1c, GRID_KEEP);
    LdxDp(cpu, 0xdf1e, 0x00);
    LdaImm(cpu, 0xdf20, 10);
    GUEST_CALL(JsrBody(cpu, 0xdf23, GridPaint));
    LdaImm(cpu, 0xdf26, 0x0020);
    Clc(cpu, 0xdf29);
    AdcDp(cpu, 0xdf2a, 0x02);
    Tay(cpu, 0xdf2c);
    LdxDp(cpu, 0xdf2d, 0x00);
    LdaImm(cpu, 0xdf2f, 10);
    JmpAbs(cpu, 0xdf32);
    return GridPaint(cpu);
}

/* $83:DD4E. The settings of both players in row A. */
static RecompReturn GridRowSettings(CpuState *cpu) {
    StaDp(cpu, 0xdd4e, GRID_ROW);
    LdxImm(cpu, 0xdd50, 0);
    GUEST_CALL(JsrBody(cpu, 0xdd53, GridSetting));
    LdxImm(cpu, 0xdd56, 2);
    JmpAbs(cpu, 0xdd59);
    return GridSetting(cpu);
}

/* $83:DD5C */
static RecompReturn GridRowMark(CpuState *cpu) {
    LdxImm(cpu, 0xdd5c, 0x0800);
    JmpAbs(cpu, 0xdd5f);
    return GridMark(cpu);
}

/* $83:DD22: draw both halves of the handicap grid's three rows. */
static RecompReturn HandicapGrid(CpuState *cpu) {
    REACH_ENTRY(0xdd22, 2);
    for (unsigned i = 0; i < 6; ++i) {
        uint16_t pc = (uint16_t)(0xdd22 + 6 * i);
        LdaImm(cpu, pc, (uint16_t)(i % 3));
        GUEST_CALL(JsrBody(cpu, (uint16_t)(pc + 3), i < 3 ? GridRowSettings : GridRowMark));
    }
    LdaImm(cpu, 0xdd46, 0xdedf);
    GUEST_CALL(JslGuest(cpu, 0xdd49, UPLOAD_LIST));
    return Rts(cpu, 0xdd4d);
}
RecompReturn KdcFlowHandicapGrid(CpuState *cpu) {
    return GuestEnter(cpu, 0xdd22, 2, true, HandicapGrid);
}
RecompReturn KdcHleGridRowSettings(CpuState *cpu) {
    return GuestEnter(cpu, 0xdd4e, 2, GuestNative16(cpu), GridRowSettings);
}
RecompReturn KdcHleGridRowMark(CpuState *cpu) {
    return GuestEnter(cpu, 0xdd5c, 2, GuestNative16(cpu), GridRowMark);
}
RecompReturn KdcHleGridSetting(CpuState *cpu) {
    return GuestEnter(cpu, 0xde48, 2, GuestNative16(cpu), GridSetting);
}
RecompReturn KdcHleGridMark(CpuState *cpu) {
    return GuestEnter(cpu, 0xdf0e, 2, GuestNative16(cpu), GridMark);
}
RecompReturn KdcHleGridPaint(CpuState *cpu) {
    return GuestEnter(cpu, 0xdf35, 2, GuestNative16(cpu), GridPaint);
}

/* $83:DFC0: put the current player's handicap settings into play. */
static RecompReturn HandicapApply(CpuState *cpu) {
    enum { POWER_LEVEL = 0xecfb, GUIDE_LEVEL = 0xecff, SPIN_LEVEL = 0xed03 };
    REACH_ENTRY(0xdfc0, 3);
    LdyAbs(cpu, 0xdfc0, PLAYER_WORD);
    LdaAbsY(cpu, 0xdfc3, POWER_LEVEL);
    StaAbs(cpu, 0xdfc6, 0xecf9);
    AslA(cpu, 0xdfc9);
    Tax(cpu, 0xdfca);
    LdaLongX(cpu, 0xdfcb, 0x80dd60);
    StaAbs(cpu, 0xdfcf, POWER_MAX);
    Tyx(cpu, 0xdfd2);
    LdaImm(cpu, 0xdfd3, 3);
    Sec(cpu, 0xdfd6);
    SbcAbsX(cpu, 0xdfd7, GUIDE_LEVEL);
    StaAbs(cpu, 0xdfda, 0x6acc);
    LdxAbsY(cpu, 0xdfdd, SPIN_LEVEL);
    LdaLongX(cpu, 0xdfe0, 0x80dd66);
    AndImm(cpu, 0xdfe4, 0xff);
    StaAbs(cpu, 0xdfe7, 0x6b5e);
    return Rtl(cpu, 0xdfea);
}
RecompReturn KdcFlowHandicapApply(CpuState *cpu) {
    return GuestEnter(cpu, 0xdfc0, 3, true, HandicapApply);
}

/* ---- Scores, bank $83 ------------------------------------------------------ */

/* $83:CF26: a scorecard column's value has joined the running total. */
static RecompReturn ScorecardColumn(CpuState *cpu) {
    REACH(0xcf26);
    Tya(cpu, 0xcf26);
    Xba(cpu, 0xcf27);
    Tay(cpu, 0xcf28);
    Pla(cpu, 0xcf29);
    OraImm(cpu, 0xcf2a, 0x1000);
    Plx(cpu, 0xcf2d);
    return GuestResumeOriginal(cpu, 0xcf2e);
}
BLOCK(KdcFlowScorecardColumn, 0xcf26, ScorecardColumn)

/* $83:D495: wait for the winner's button. X = 2 * the winner. */
static RecompReturn ScorecardWait(CpuState *cpu) {
    REACH(0xd495);
    LdaAbsX(cpu, 0xd495, 0x004f);
    AndImm(cpu, 0xd498, 0x9080);
    if (Beq(cpu, 0xd49b)) return GuestResumeOriginal(cpu, 0xd48c);
    return GuestResumeOriginal(cpu, 0xd49d);
}
BLOCK(KdcFlowScorecardWait, 0xd495, ScorecardWait)

/* $83:D50A: a one-player hole's score is stored. */
static RecompReturn ScoreStored(CpuState *cpu) {
    REACH(0xd50a);
    return Rtl(cpu, 0xd50a);
}
BLOCK(KdcFlowScoreStored, 0xd50a, ScoreStored)

/* $83:D4F6: store the hole's score. 99 marks a hole with no score. */
static RecompReturn ScoreStore(CpuState *cpu) {
    enum { SCORES = 0xd80a, SCORES_PLAYER_2 = 0xd81a };
    LdxAbs(cpu, 0xd4f6, HOLE_WORD);
    LdaAbs(cpu, 0xd4f9, TWO_PLAYER);
    if (!Bne(cpu, 0xd4fc)) {
        LdaAbs(cpu, 0xd4fe, 0xd82a);
        CmpImm(cpu, 0xd501, 99);
        if (!Beq(cpu, 0xd504)) DecA(cpu, 0xd506);
        StaAbsX(cpu, 0xd507, SCORES);
        return ScoreStored(cpu);
    }
    LdaAbs(cpu, 0xd50b, 0xd7e4);
    StaAbsX(cpu, 0xd50e, SCORES);
    LdaAbs(cpu, 0xd511, 0xd7e6);
    StaAbsX(cpu, 0xd514, SCORES_PLAYER_2);
    return Rtl(cpu, 0xd517);
}

/* ---- Course tasks, banks $84 and $86 ---------------------------------------- */

/* $84:82B2: Y = the palette animation task; give it the course's scripts. */
static RecompReturn PaletteScripts(CpuState *cpu) {
    REACH(0x82b2);
    LdxAbs(cpu, 0x82b2, COURSE_WORD);
    LdaLongX(cpu, 0x82b5, 0x8484af);
    StaAbsY(cpu, 0x82b9, 0x541c);
    LdaLongX(cpu, 0x82bc, 0x8484f1);
    StaAbsY(cpu, 0x82c0, 0x549c);
    return GuestResumeOriginal(cpu, 0x82c3);
}
BLOCK(KdcFlowPaletteScripts, 0x82b2, PaletteScripts)

/* $84:CD38: A = the course's scenery; start its weather. */
static RecompReturn WeatherSelect(CpuState *cpu) {
    REACH(0xcd38);
    CmpImm(cpu, 0xcd38, 8);
    if (Bcs(cpu, 0xcd3b)) return GuestResumeOriginal(cpu, 0xcd3b); /* halts */
    AslA(cpu, 0xcd3d);
    Tax(cpu, 0xcd3e);
    return GuestResumeOriginal(cpu, JmpTableX(cpu, 0xcd3f, 0xcd42));
}
BLOCK(KdcFlowWeatherSelect, 0xcd38, WeatherSelect)

/* $86:FC95: show the course introduction. */
static RecompReturn CourseIntro(CpuState *cpu) {
    REACH(0xfc95);
    return CallNearOriginal(cpu, 0xfc95, 0xfd00);
}
BLOCK(KdcFlowCourseIntro, 0xfc95, CourseIntro)

/* ---- Whole routines called by the game --------------------------------------- */

RecompReturn KdcHleCourseMusic(CpuState *cpu) {
    return GuestEnter(cpu, 0xc967, 3, GuestNative16(cpu), CourseMusic);
}
RecompReturn KdcHleBackdropRamp(CpuState *cpu) {
    return GuestEnter(cpu, 0xd4dd, 3, GuestNative16(cpu), BackdropRamp);
}
RecompReturn KdcHleSceneryLoadA(CpuState *cpu) {
    return GuestEnter(cpu, 0xd6e2, 3, GuestNative16(cpu), SceneryA);
}
RecompReturn KdcHleSceneryLoadB(CpuState *cpu) {
    return GuestEnter(cpu, 0xd712, 3, GuestNative16(cpu), SceneryB);
}
RecompReturn KdcHleCoursePaletteMain(CpuState *cpu) {
    return GuestEnter(cpu, 0xd839, 3, GuestNative16(cpu), PaletteMain);
}
RecompReturn KdcHleCoursePaletteAlt(CpuState *cpu) {
    return GuestEnter(cpu, 0xd851, 3, GuestNative16(cpu), PaletteAlt);
}
RecompReturn KdcHleScoreStore(CpuState *cpu) {
    return GuestEnter(cpu, 0xd4f6, 3, GuestNative16(cpu), ScoreStore);
}

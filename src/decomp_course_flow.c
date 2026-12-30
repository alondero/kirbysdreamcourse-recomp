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
#include "decomp_scene_memory.h"
#include "flow_points.h"

/* Words shared by several blocks. */
enum {
    PAD_HELD = 0x004f,               /* two pads */
    JOY_PRESSED = 0x006b,            /* new buttons, player in control */
    CONTEXT_MENU = 0x16d9,           /* saved context: a soft reset returns there */
    BUTTONS_START_A = 0x1080, BUTTONS_START_A_B = 0x9080,
};

/* ROM tables and lists. */
enum {
    HOLE_MUSIC = 0x80c99d,           /* by course: address of a byte for each hole */
    RAMPS_DAY = 0x80d517, RAMPS_NIGHT = 0x80d527,       /* by scenery: a source in bank $98 */
    LESSON_RAMP_DAY = 0xc6f0, LESSON_RAMP_NIGHT = 0xc718,                  /* in bank $98 */
    SCENERY_TILES = 0x80d748, SCENERY_MAPS = 0x80d768,  /* by scenery: bank, address */
    SCENERY_TILES_LIST_A = 0xd788, SCENERY_TILES_LIST_B = 0xd791, SCENERY_MAP_LIST = 0xd79a,
    COURSE_PALETTES = 0x80d869, COURSE_PALETTES_NIGHT = 0x80d8ab,          /* by course */
    LESSON_PALETTE = 0xda0d, LESSON_PALETTE_NIGHT = 0xdb4d,
    MAP_PARAMETERS = 0x88a770, MAP_SHAPE_STREAMS = 0x88aa70, MAP_GRAPHICS_STREAMS = 0x88b670,
    ROOT_MENU_ROUTINES = 0xb764, WEATHER_ROUTINES = 0xcd42,
    MENU_LIST = 0xbb3b, HANDICAP_GRID_LIST = 0xdedf,
    POWER_LIMITS = 0x80dd60, CURL_PERIODS = 0x80dd66,   /* by handicap level */
    WATER_PALETTES = 0x8484af, WATER_PALETTES_NIGHT = 0x8484f1,  /* by course */
};

/* A block of another routine, where interpretation goes on. */
#define CONTINUE_AT(Routine) GuestResumeOriginal(cpu, (uint16_t)AT(Routine))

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
    LdaImm(cpu, 0xf0ff, CONTEXT_MENU);
    return CONTINUE_AT(MenuContextSave);
}
BLOCK(KdcFlowBootReady, 0xf0ff, BootReady)

/* $80:F120: enter the title screen. */
static RecompReturn EnterTitle(CpuState *cpu) {
    REACH(0xf120);
    return CallOriginal(cpu, 0xf120, AT(HandicapClear));
}
BLOCK(KdcFlowEnterTitle, 0xf120, EnterTitle)

/* $80:F141: run the title screen. */
static RecompReturn RunTitle(CpuState *cpu) {
    REACH(0xf141);
    return CallOriginal(cpu, 0xf141, AT(TitleScreen));
}
BLOCK(KdcFlowRunTitle, 0xf141, RunTitle)

/* $80:F15D: the title timed out; alternate between the two demonstrations. */
static RecompReturn EnterDemo(CpuState *cpu) {
    REACH(0xf15d);
    LdaAbs(cpu, 0xf15d, OTHER_DEMO_NEXT);
    EorImm(cpu, 0xf160, 1);
    StaAbs(cpu, 0xf163, OTHER_DEMO_NEXT);
    (void)Bne(cpu, 0xf166);          /* both ways lead to $F168 */
    JmpAbs(cpu, 0xf168);
    return CONTINUE_AT(DemoRun);
}
BLOCK(KdcFlowEnterDemo, 0xf15d, EnterDemo)

/* $80:F1DF: player health, lives and scores are initialized. */
static RecompReturn NewGameReady(CpuState *cpu) {
    REACH(0xf1df);
    return CallOriginal(cpu, 0xf1df, AT(SaveChecksumsTest));
}
BLOCK(KdcFlowNewGameReady, 0xf1df, NewGameReady)

/* $80:F256: load the selected hole. */
static RecompReturn LoadHole(CpuState *cpu) {
    REACH(0xf256);
    return CallOriginal(cpu, 0xf256, AT(HoleOrderChoose));
}
BLOCK(KdcFlowLoadHole, 0xf256, LoadHole)

/* $80:F266: the hole is loaded; create its objects. */
static RecompReturn HoleLoaded(CpuState *cpu) {
    REACH(0xf266);
    return CallOriginal(cpu, 0xf266, AT(HoleBallsPlace));
}
BLOCK(KdcFlowHoleLoaded, 0xf266, HoleLoaded)

/* $80:F48C: the hole is finished; count its last shot. */
static RecompReturn HoleFinished(CpuState *cpu) {
    REACH(0xf48c);
    LdxAbs(cpu, 0xf48c, TURN_PLAYER);
    IncAbsX(cpu, 0xf48f, PLAYER_MISSES);
    LdaImm(cpu, 0xf492, 2);
    return CONTINUE_AT(HoleFinished);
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
    return CONTINUE_AT(MenuFrameStepBody);
}
BLOCK(KdcFlowFrameStep, 0x8f5b, FrameStep)

/* ---- Course resources, bank $80 -------------------------------------------- */

/* $80:C168: the map number is known; clear two counters before loading it. */
static RecompReturn MapSelected(CpuState *cpu) {
    REACH(0xc168);
    StzAbs(cpu, 0xc168, SCENE_HOLD_A);
    StzAbs(cpu, 0xc16b, PORTRAIT_EXCHANGE);
    return CONTINUE_AT(HoleStateReset);
}
BLOCK(KdcFlowMapSelected, 0xc168, MapSelected)

static RecompReturn PlayMusic(CpuState *cpu) {
    JmpLong(cpu, 0xc999, BANK_OF(KdcHleMusicPlay));
    return CONTINUE_AT(KdcHleMusicPlay);
}

enum { MUSIC_POINTER = 0xbc };

/* $80:C988: this hole's music from the per-course table. */
static RecompReturn HoleMusic(CpuState *cpu) {
    REACH(0xc988);
    LdxAbs(cpu, 0xc988, COURSE_WORD);
    LdaLongX(cpu, 0xc98b, HOLE_MUSIC);
    StaDp(cpu, 0xc98f, MUSIC_POINTER);
    LdyAbs(cpu, 0xc991, HOLE);
    LdaDpLongY(cpu, 0xc994, MUSIC_POINTER);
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
    LdaAbs(cpu, 0xc971, DEMO_MODE);
    if (!Beq(cpu, 0xc974)) {
        LdaImm(cpu, 0xc976, 0x7e);
        Bra(cpu, 0xc979);
        return PlayMusic(cpu);
    }
    LdaImm(cpu, 0xc97b, 0x7e);
    LdxAbs(cpu, 0xc97e, FINAL_BATTLE);
    if (Bne(cpu, 0xc981)) return PlayMusic(cpu);
    LdaImm(cpu, 0xc983, 0x80);
    StaDp(cpu, 0xc986, MUSIC_POINTER + 2);
    return HoleMusic(cpu);
}

/* $80:D4FD: A = the course's scenery. */
static RecompReturn SceneryRamp(CpuState *cpu) {
    REACH(0xd4fd);
    AslA(cpu, 0xd4fd);
    Tax(cpu, 0xd4fe);
    LdaLongX(cpu, 0xd4ff, RAMPS_DAY);
    LdyAbs(cpu, 0xd503, IS_NIGHT);
    if (!Beq(cpu, 0xd506)) LdaLongX(cpu, 0xd508, RAMPS_NIGHT);
    Tax(cpu, 0xd50c);
    LdaImm(cpu, 0xd50d, 0x28);
    LdyImm(cpu, 0xd510, 0);
    return JmlBody(cpu, 0xd513, KdcHlePaletteCopy);
}
BLOCK(KdcFlowSceneryRamp, 0xd4fd, SceneryRamp)

/* $80:D4DD: backdrop color ramp. */
static RecompReturn BackdropRamp(CpuState *cpu) {
    LdaAbs(cpu, 0xd4dd, LESSON);
    if (!Beq(cpu, 0xd4e0)) {
        LdxImm(cpu, 0xd4e2, LESSON_RAMP_DAY);
        LdaAbs(cpu, 0xd4e5, IS_NIGHT);
        if (!Beq(cpu, 0xd4e8)) LdxImm(cpu, 0xd4ea, LESSON_RAMP_NIGHT);
        LdaImm(cpu, 0xd4ed, 0x10);
        LdyImm(cpu, 0xd4f0, 0);
        return JmlBody(cpu, 0xd4f3, KdcHlePaletteCopy);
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
    SceneryPointer(cpu, pc, SCENERY_MAPS);
    if (destination == MAP_TO_CALLER) return Rtl(cpu, (uint16_t)(pc + 0xe));
    LdyImm(cpu, (uint16_t)(pc + 0xe), destination);
    JmpLong(cpu, (uint16_t)(pc + 0x11), BANK_OF(GraphicsDecodeAndUpload));
    return CONTINUE_AT(GraphicsDecodeAndUpload);
}
static RecompReturn SceneryTiles(CpuState *cpu, uint16_t pc, uint16_t destination) {
    REACH(pc);
    SceneryPointer(cpu, pc, SCENERY_TILES);
    LdyImm(cpu, (uint16_t)(pc + 0xe), destination);
    return CallOriginal(cpu, (uint16_t)(pc + 0x11), AT(GraphicsDecodeAndUpload));
}
static RecompReturn SceneryLoad(CpuState *cpu, uint16_t pc, uint16_t destination) {
    LdaAbs(cpu, pc, COURSE);
    AndImm(cpu, (uint16_t)(pc + 0x3), 7);
    return SceneryTiles(cpu, (uint16_t)(pc + 0x6), destination);
}
static RecompReturn SceneryA(CpuState *cpu) {
    return SceneryLoad(cpu, 0xd6e2, SCENERY_TILES_LIST_A);
}
static RecompReturn SceneryB(CpuState *cpu) {
    return SceneryLoad(cpu, 0xd712, SCENERY_TILES_LIST_B);
}
static RecompReturn SceneryTilesA(CpuState *cpu) {
    return SceneryTiles(cpu, 0xd6e8, SCENERY_TILES_LIST_A);
}
static RecompReturn SceneryTilesB(CpuState *cpu) {
    return SceneryTiles(cpu, 0xd718, SCENERY_TILES_LIST_B);
}
static RecompReturn SceneryMapA(CpuState *cpu) { return SceneryMap(cpu, 0xd703, MAP_TO_CALLER); }
static RecompReturn SceneryMapB(CpuState *cpu) { return SceneryMap(cpu, 0xd733, SCENERY_MAP_LIST); }
BLOCK(KdcFlowSceneryTilesA, 0xd6e8, SceneryTilesA)
BLOCK(KdcFlowSceneryTilesB, 0xd718, SceneryTilesB)
BLOCK(KdcFlowSceneryMapA, 0xd703, SceneryMapA)
BLOCK(KdcFlowSceneryMapB, 0xd733, SceneryMapB)

/* The course's palettes by day and by night: two copies of one routine. The
 * interpreter runs the copy and the RTL after it. */
static RecompReturn CopyCoursePalette(CpuState *cpu, uint16_t pc) {
    return CallOriginal(cpu, pc, AT(CopyCoursePalette));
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
static RecompReturn PaletteMain(CpuState *cpu) {
    return CoursePalette(cpu, 0xd839, LESSON_PALETTE, COURSE_PALETTES);
}
static RecompReturn PaletteAlt(CpuState *cpu) {
    return CoursePalette(cpu, 0xd851, LESSON_PALETTE_NIGHT, COURSE_PALETTES_NIGHT);
}
static RecompReturn PaletteMainSelect(CpuState *cpu) {
    return SelectCoursePalette(cpu, 0xd843, COURSE_PALETTES);
}
static RecompReturn PaletteAltSelect(CpuState *cpu) {
    return SelectCoursePalette(cpu, 0xd85b, COURSE_PALETTES_NIGHT);
}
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
    LdaAbs(cpu, 0xaa0e, SHOT_ROLLS);
    EorImm(cpu, 0xaa11, 1);
    StaAbs(cpu, 0xaa14, AIRBORNE);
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
    return CallOriginal(cpu, 0xc04c, AT(TakeShotStrength));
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
    return CallOriginal(cpu, (uint16_t)(pc + 0xd), AT(KdcHleCourseStreamDecode));
}

/* $82:B14B: clear the hole's tilemap, then decode its tilemaps and tiles. */
static RecompReturn LoadMapGraphics(CpuState *cpu) {
    REACH(0xb14b);
    Phb(cpu, 0xb14b);
    StzAbs(cpu, 0xb14c, ROW_OFFSET);
    LdxImm(cpu, 0xb14f, ROW_OFFSET);
    LdyImm(cpu, 0xb152, ROW_OFFSET + 1);
    LdaImm(cpu, 0xb155, 0x17fe);
    Mvn(cpu, 0xb158, 0x7e, 0x7e);
    LdxAbs(cpu, 0xb15b, MAP_LONG);
    return DecodeFirstStream(cpu, 0xb15e, MAP_GRAPHICS_STREAMS, ROW_FIRST);
}
BLOCK(KdcFlowLoadMapGraphics, 0xb14b, LoadMapGraphics)

/* $82:B1CA: load the hole's parameters, then decode its collision maps.
 * Interpreted callers reach this; compiled ones use the batched replacement in
 * course_collision.c, which hands an interpreted call back to this PC. */
static RecompReturn LoadMapCollision(CpuState *cpu) {
    enum { PARAMETER_POINTER = 0xbc, PARAMETERS = CELL_COUNT };
    REACH(0xb1ca);
    LdxImm(cpu, 0xb1ca, CELL_SHAPES);
    LdyImm(cpu, 0xb1cd, CELL_SHAPES + 1);
    StzAbs(cpu, 0xb1d0, CELL_SHAPES);
    LdaImm(cpu, 0xb1d3, 0x2000);
    Mvn(cpu, 0xb1d6, 0x7e, 0x7e);
    LdxAbs(cpu, 0xb1d9, MAP_LONG);
    LdaLongX(cpu, 0xb1dc, MAP_PARAMETERS);
    StaDp(cpu, 0xb1e0, PARAMETER_POINTER);
    LdaLongX(cpu, 0xb1e2, MAP_PARAMETERS + 2);
    StaDp(cpu, 0xb1e6, PARAMETER_POINTER + 2);
    LdyImm(cpu, 0xb1e8, 0);
    do {
        LdaDpLongY(cpu, 0xb1eb, PARAMETER_POINTER);
        StaAbsY(cpu, 0xb1ed, PARAMETERS);
        Iny(cpu, 0xb1f0);
        Iny(cpu, 0xb1f1);
        CpyImm(cpu, 0xb1f2, 0x20);
    } while (Bne(cpu, 0xb1f5));
    StzAbs(cpu, 0xb1f7, COURSE_ORIGIN_X);
    /* Tiles to pixels. */
    for (unsigned i = 0; i < 2; ++i) {
        uint16_t pc = (uint16_t)(0xb1fa + 9 * i);
        uint16_t size = i ? COURSE_PIXEL_HEIGHT : COURSE_PIXEL_WIDTH;
        LdaAbs(cpu, pc, size);
        for (unsigned j = 0; j < 3; ++j) AslA(cpu, (uint16_t)(pc + 3 + j));
        StaAbs(cpu, (uint16_t)(pc + 6), size);
    }
    LdxAbs(cpu, 0xb20c, MAP_LONG);
    return DecodeFirstStream(cpu, 0xb20f, MAP_SHAPE_STREAMS, CELL_SHAPES);
}
BLOCK(KdcFlowLoadMapCollision, 0xb1ca, LoadMapCollision)

/* ---- Menus, bank $83 ------------------------------------------------------- */

/* $83:B651: Z is clear if Start or A was pressed on the title screen. */
static RecompReturn TitleInput(CpuState *cpu) {
    REACH(0xb651);
    if (Bne(cpu, 0xb651)) return CONTINUE_AT(KdcFlowTitleAccepted);
    DecAbs(cpu, 0xb653, SCREEN_TIMER);     /* frames until the demonstration */
    if (Bpl(cpu, 0xb656)) return CONTINUE_AT(KdcFlowTitleFrame);
    IncAbs(cpu, 0xb658, DEMO_MODE);
    LdaImm(cpu, 0xb65b, 0xf000);
    StaAbs(cpu, 0xb65e, VOLUME_FADE_TARGET);
    return CONTINUE_AT(TitleScreenLeaveForDemo);
}
BLOCK(KdcFlowTitleInput, 0xb651, TitleInput)

/* $83:B64B: read the pad after a title-screen frame. */
static RecompReturn TitlePoll(CpuState *cpu) {
    REACH(0xb64b);
    LdaAbs(cpu, 0xb64b, JOY_PRESSED);
    AndImm(cpu, 0xb64e, BUTTONS_START_A);
    return TitleInput(cpu);
}
BLOCK(KdcFlowTitlePoll, 0xb64b, TitlePoll)

/* $83:B647: one title-screen frame. */
static RecompReturn TitleFrame(CpuState *cpu) {
    REACH(0xb647);
    return CallOriginal(cpu, 0xb647, AT(KdcFlowFrameStep));
}
BLOCK(KdcFlowTitleFrame, 0xb647, TitleFrame)

/* $83:B675: the title screen was accepted. */
static RecompReturn TitleAccepted(CpuState *cpu) {
    REACH(0xb675);
    return CallOriginal(cpu, 0xb675, AT(WindowsForTitle));
}
BLOCK(KdcFlowTitleAccepted, 0xb675, TitleAccepted)

/* $83:B74E: A = the root menu's result, an index into ROOT_MENU_ROUTINES. */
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
    return GuestResumeOriginal(cpu, JmpTableX(cpu, 0xb761, ROOT_MENU_ROUTINES));
}
BLOCK(KdcFlowRootMenuResult, 0xb74e, RootMenuResult)

/* $83:B83E: a two-player match is chosen. */
static RecompReturn TwoPlayerChosen(CpuState *cpu) {
    REACH(0xb83e);
    LdaImm(cpu, 0xb83e, 1);
    StaAbs(cpu, 0xb841, TWO_PLAYER);
    JmpAbs(cpu, 0xb844);
    return CONTINUE_AT(TitleMenuLeaveForGame);
}
BLOCK(KdcFlowTwoPlayerChosen, 0xb83e, TwoPlayerChosen)

/* $83:B836: A = the two-player submenu's result; negative goes back. */
static RecompReturn TwoPlayerMenuResult(CpuState *cpu) {
    REACH(0xb836);
    Tax(cpu, 0xb836);
    if (Bmi(cpu, 0xb837)) {
        JmpAbs(cpu, 0xb847);
        return CONTINUE_AT(RebuildMenuWithoutUnlocks);
    }
    if (!Beq(cpu, 0xb839)) IncAbs(cpu, 0xb83b, EXTRA_COURSES); /* extra course */
    return TwoPlayerChosen(cpu);
}
BLOCK(KdcFlowTwoPlayerMenuResult, 0xb836, TwoPlayerMenuResult)

/* $83:BBD8: a menu's entries are laid out. End the list and upload it. */
static RecompReturn MenuLaidOut(CpuState *cpu) {
    enum { ENTRY_COUNT = 0x4a };
    REACH(0xbbd8);
    LdxDp(cpu, 0xbbd8, ENTRY_COUNT);
    LdaImm(cpu, 0xbbda, 0xffff);
    Sep(cpu, 0xbbdd, 0x20);
    StaAbsX(cpu, 0xbbdf, ENTRY_X);
    Rep(cpu, 0xbbe2, 0x20);
    LdaImm(cpu, 0xbbe4, MENU_LIST);
    GUEST_CALL(JslGuest(cpu, 0xbbe7, AT(KdcHleUploadListQueue)));
    return Rts(cpu, 0xbbeb);
}
BLOCK(KdcFlowMenuLaidOut, 0xbbd8, MenuLaidOut)

/* $83:D518: open course select. */
static RecompReturn CourseSelect(CpuState *cpu) {
    REACH(0xd518);
    LdaImm(cpu, 0xd518, 2);
    StaAbs(cpu, 0xd51b, IN_COURSE_SELECT);
    StzAbs(cpu, 0xd51e, PLAYER_ABILITY);
    StzAbs(cpu, 0xd521, PLAYER_2_ABILITY);
    LdaAbs(cpu, 0xd524, TWO_PLAYER);
    if (!Bne(cpu, 0xd527)) {
        JmpLong(cpu, 0xd529, BANK_OF(CourseMapRun));
        return CONTINUE_AT(CourseMapRun);
    }
    Bra(cpu, 0xd52d);
    LdaImm(cpu, 0xd52f, 1);
    StaAbs(cpu, 0xd532, COURSE_NOT_CHOSEN);
    return CONTINUE_AT(MatchCourseSelect);
}
BLOCK(KdcFlowCourseSelect, 0xd518, CourseSelect)

/* The handicap grid. A row's settings choose the palettes of its tiles. */
enum {
    GRID_ROW = 0x40, GRID_PALETTE = 0xb6, GRID_KEEP = 0xb8, GRID_SETTING = 0xbc,
    GRID_SETTING_BANK = 0xbe, GRID_OFFSET = 0xb0,

    /* Tile bits. */
    ALL_BUT_PALETTE = 0xf3ff,        /* its two low bits */
    ALL_BUT_MARK = 0xf7ff, ROW_UNMARKED = 0x0800,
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
    enum { LEFT_PALETTE = 0x00, MIDDLE_PALETTE = 0x02, RIGHT_PALETTE = 0x06 };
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
    StaDp(cpu, 0xde62, LEFT_PALETTE);
    LdaLongX(cpu, 0xde64, GRID_PALETTES + 2);
    StaDp(cpu, 0xde68, MIDDLE_PALETTE);
    LdaLongX(cpu, 0xde6a, GRID_PALETTES + 4);
    StaDp(cpu, 0xde6e, RIGHT_PALETTE);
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
    LdaImm(cpu, 0xde84, ALL_BUT_PALETTE);
    StaDp(cpu, 0xde87, GRID_KEEP);
    LdxDp(cpu, 0xde89, LEFT_PALETTE);
    LdaImm(cpu, 0xde8b, 3);
    GUEST_CALL(JsrBody(cpu, 0xde8e, GridPaint));
    LdxDp(cpu, 0xde91, MIDDLE_PALETTE);
    LdaImm(cpu, 0xde93, 4);
    GUEST_CALL(JsrBody(cpu, 0xde96, GridPaint));
    LdxDp(cpu, 0xde99, RIGHT_PALETTE);
    LdaImm(cpu, 0xde9b, 3);
    JmpAbs(cpu, 0xde9e);
    return GridPaint(cpu);
}

/* $83:DF0E. Mark row A for both players with the bits in X. */
static RecompReturn GridMark(CpuState *cpu) {
    enum { MARK = 0x00, ROW_TILES = 0x02 };
    StxDp(cpu, 0xdf0e, MARK);
    AslA(cpu, 0xdf10);
    Tax(cpu, 0xdf11);
    LdaLongX(cpu, 0xdf12, GRID_TILES);
    StaDp(cpu, 0xdf16, ROW_TILES);
    Tay(cpu, 0xdf18);
    LdaImm(cpu, 0xdf19, ALL_BUT_MARK);
    StaDp(cpu, 0xdf1c, GRID_KEEP);
    LdxDp(cpu, 0xdf1e, MARK);
    LdaImm(cpu, 0xdf20, 10);
    GUEST_CALL(JsrBody(cpu, 0xdf23, GridPaint));
    LdaImm(cpu, 0xdf26, 0x0020);
    Clc(cpu, 0xdf29);
    AdcDp(cpu, 0xdf2a, ROW_TILES);
    Tay(cpu, 0xdf2c);
    LdxDp(cpu, 0xdf2d, MARK);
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
    LdxImm(cpu, 0xdd5c, ROW_UNMARKED);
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
    LdaImm(cpu, 0xdd46, HANDICAP_GRID_LIST);
    GUEST_CALL(JslGuest(cpu, 0xdd49, AT(KdcHleUploadListQueue)));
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
    REACH_ENTRY(0xdfc0, 3);
    LdyAbs(cpu, 0xdfc0, TURN_PLAYER);
    LdaAbsY(cpu, 0xdfc3, POWER_LEVEL);
    StaAbs(cpu, 0xdfc6, SHOT_POWER_LEVEL);
    AslA(cpu, 0xdfc9);
    Tax(cpu, 0xdfca);
    LdaLongX(cpu, 0xdfcb, POWER_LIMITS);
    StaAbs(cpu, 0xdfcf, POWER_MAX);
    Tyx(cpu, 0xdfd2);
    LdaImm(cpu, 0xdfd3, 3);
    Sec(cpu, 0xdfd6);
    SbcAbsX(cpu, 0xdfd7, GUIDE_LEVEL);
    StaAbs(cpu, 0xdfda, MARKERS_ALLOWED);
    LdxAbsY(cpu, 0xdfdd, SPIN_LEVEL);
    LdaLongX(cpu, 0xdfe0, CURL_PERIODS);
    AndImm(cpu, 0xdfe4, 0xff);
    StaAbs(cpu, 0xdfe7, CURL_PERIOD);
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
    return CONTINUE_AT(ScoreCardAddTotal);
}
BLOCK(KdcFlowScorecardColumn, 0xcf26, ScorecardColumn)

/* $83:D495: wait for the winner's button. X = 2 * the winner. */
static RecompReturn ScorecardWait(CpuState *cpu) {
    REACH(0xd495);
    LdaAbsX(cpu, 0xd495, PAD_HELD);
    AndImm(cpu, 0xd498, BUTTONS_START_A_B);
    if (Beq(cpu, 0xd49b)) return GuestResumeOriginal(cpu, 0xd48c);
    return CONTINUE_AT(ScoreCardLeave);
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
    LdxAbs(cpu, 0xd4f6, HOLE_WORD);
    LdaAbs(cpu, 0xd4f9, TWO_PLAYER);
    if (!Bne(cpu, 0xd4fc)) {
        LdaAbs(cpu, 0xd4fe, PLAYER_SHOT_NUMBER);
        CmpImm(cpu, 0xd501, 99);
        if (!Beq(cpu, 0xd504)) DecA(cpu, 0xd506);
        StaAbsX(cpu, 0xd507, SCORES);
        return ScoreStored(cpu);
    }
    LdaAbs(cpu, 0xd50b, HOLE_STARS);
    StaAbsX(cpu, 0xd50e, SCORES);
    LdaAbs(cpu, 0xd511, HOLE_STARS_PLAYER_2);
    StaAbsX(cpu, 0xd514, SCORES_PLAYER_2);
    return Rtl(cpu, 0xd517);
}

/* ---- Course tasks, banks $84 and $86 ---------------------------------------- */

/* $84:82B2: Y = the task of the water's colors (WaterColors); give it the course's palettes by
 * day and by night. */
static RecompReturn PaletteScripts(CpuState *cpu) {
    enum { DAY_PALETTE = TASK_WORD_C, NIGHT_PALETTE = TASK_WORD_D };
    REACH(0x82b2);
    LdxAbs(cpu, 0x82b2, COURSE_WORD);
    LdaLongX(cpu, 0x82b5, WATER_PALETTES);
    StaAbsY(cpu, 0x82b9, DAY_PALETTE);
    LdaLongX(cpu, 0x82bc, WATER_PALETTES_NIGHT);
    StaAbsY(cpu, 0x82c0, NIGHT_PALETTE);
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
    return GuestResumeOriginal(cpu, JmpTableX(cpu, 0xcd3f, WEATHER_ROUTINES));
}
BLOCK(KdcFlowWeatherSelect, 0xcd38, WeatherSelect)

/* $86:FC95: show the course introduction. */
static RecompReturn CourseIntro(CpuState *cpu) {
    REACH(0xfc95);
    return CallNearOriginal(cpu, 0xfc95, (uint16_t)AT(CourseIntroLoad));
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

/* The special floors, $82:8000-$82:B0A3: what a ball does on each floor kind that
 * is not plain ground.
 *
 * A physics step (decomp_ball_physics.c) jumps to one of two handlers by the kind
 * of the cell under the ball: one for a ball in the air, one for a rolling ball.
 * A handler returns to end the step, or jumps back to the plain code: KdcHleBallLanding and
 * KdcHleBallRoll answer the floor as usual, KdcHleBallLandingContact lands without testing
 * the height, and KdcHleBallGravity stays in the air. Most handlers change the friction, the
 * bounce or the velocity first. Floors are named as in the hole editor (editor_parts.c).
 *
 * Several handlers wait for frames or call code that does. Those calls go to the
 * interpreter: the C function ends there, and another function, listed in ENTRIES with the
 * address after the call, goes on after the wait. Its comment has no address. */
#include "decomp_special_floors.h"

#include "decomp_ball_state.h"
#include "decomp_scene_memory.h"
#include "decomp_shot_state.h"
#include "flow_points.h"
#include "haptic_points.h"

/* Bodies that this unit calls directly, for JslBody and JmlBody. */
enum {
    AT_WaterDepth = AT(KdcHleFloorWaterDepth),
    AT_WaterHeight = AT(KdcHleFloorWaterHeight),
    AT_WaterDragUnder = AT(KdcHleFloorWaterDragUnder),
    AT_WaterDragSinking = AT(KdcHleFloorWaterDragSinking),
    AT_HudEventHurt = AT(KdcHleFloorHudEventHurt),
    AT_HudEventPlayer = AT(KdcHleFloorHudEventPlayer),
    AT_BumperTest = AT(KdcHleFloorBumperTest),
    AT_CameraGoalFromWorld = AT(KdcHleFloorCameraGoalFromWorld),
    AT_CupDepthAt = AT(KdcHleFloorCupDepthAt),
    AT_CupBallTask = AT(KdcHleFloorCupBallTask),
    AT_SavedWaterHeight = 0x8283ab,
    AT_CloudHeightTest = 0x82884a,
};

enum {                                           /* direct page */
    BALL_X = 0x00, WARP_COLUMNS = 0x00, BALL_Y = 0x04, WARP_ROWS = 0x04, BALL_Z = 0x08,
    WARP_COUNT = 0x08, WARP_HERE = 0x0a, BALL_RADIUS = 0x0c, MASS_A = 0x0e, IN_X = 0x10,
    IN_Y = 0x12, IN_Z = 0x14, OUT_X = 0x16, OUT_Y = 0x18, OUT_Z = 0x1a, AXES_NEAR = 0x1c,
    OBSTACLE_X = 0x20, OBSTACLE_Y = 0x24, OBSTACLE_Z = 0x28, OBSTACLE_RADIUS = 0x2c,
    MASS_B = 0x2e, OBJ_X = 0x30, OBJ_Y = 0x32, OBJ_Z = 0x34, OBJ_OUT_X = 0x36, OBJ_OUT_Y = 0x38,
    OBJ_OUT_Z = 0x3a, POINT_X = 0x40, POINT_Y = 0x44, POINT_Z = 0x48,

    FOE_TASK = 0x00,                             /* of the foe or star that the ball touches */

    BUMPER_HERE = 0x00, BUMPER_THERE = 0x02,     /* of the ball's cell and of its old cell */
    SIDE_X = 0x04, SIDE_Y = 0x08,                /* the point that BumperSide looks at */
    HIT_OLD_CELL = 0x0e, BUMPER_HIT = 0x10, BALL_SIDE = 0x12,

    VENT_LIFT = 0x00, CURRENT_FORCE = 0x00,
    GORDO_WAY = 0x3e,                            /* its direction, times 2 */
    APART_X = 0x40, APART_Y = 0x44,              /* from the ball to the obstacle */
    SPEED_X = 0xb0, SPEED_Y = 0xb2,              /* without signs, while they are scaled up */
    SPEED_STEP_X = 0xb6, SPEED_STEP_Y = 0xb8,
    SPOT_X = 0xbc, SPOT_Y = 0xbe,                /* a place in a cell, to look up in a bitmap */
    ROLL_STRENGTH = 0xb6,                        /* SpinnerDiscTest overwrites it */
    LAST_WARP = 0xba, PICK_LIST = 0xbc,
    TARGET_X = 0x00, TARGET_Y = 0x02,            /* for SquaredDistance, in 1/256 cells */
};

enum {                                           /* words of the tasks that this unit meets */
    EFFECT_PLAYER = TASK_WORD_B,                 /* skips, splashes, bubbles, vent sound */
    BUBBLES_DELAY = TASK_WORD_A,                 /* frames before the first bubble */
    KRACKO_STATE = TASK_WORD_D, KRACKO_HIT = TASK_WORD_F, KRACKO_DESTROYED = TASK_WORD_G,
    FOE_HIT_BY = TASK_WORD_A,                    /* 0, 1 or NOBODY: the owner of its star */
    FOE_ABILITY = TASK_WORD_B, FOE_HIT = TASK_WORD_E,
    FOE_CUP_STEP = TASK_WORD_C,                  /* of the last foe while it becomes the cup */
    SCORE_FOE = TASK_WORD_B,                     /* the foe's task */
    FALL_HEIGHT = TASK_WORD_B, FALL_STEPS = TASK_WORD_A, FALL_END_Y = TASK_WORD_C,
    FALL_FRAMES = TASK_WORD_D,
    HIT_MARK_BUMPER = TASK_WORD_B,
    TREE_ORDER = TASK_WORD_B,                    /* 1 or 2 a face, negative: it falls */
    TREE_FACE_SHOWS = TASK_WORD_D,
    GORDO_DIRECTION = TASK_WORD_D,
    SKY_FIGURE_NIGHT = TASK_WORD_B,
    GOAL_STAR_PLAYER = TASK_WORD_A, GOAL_STAR_TOUCHED = TASK_WORD_B,
    REWARD_DELAY = TASK_WORD_B,
};

enum {
    /* Floor kinds. */
    KIND_SAND = 0x04, KIND_CUP = 0x08, KIND_TEE = 0x0c, KIND_CURRENT = 0x10, KIND_ARROW = 0x14,
    KIND_BOOSTER = 0x18, KIND_BUMPER = 0x28, KIND_BUMPER_END = 0x2e, KIND_BELT = 0x30,
    KIND_FOE = 0x40, KIND_FOE_END = 0x58, KIND_WATER = 0x60, KIND_PLAIN_WATER = 0x61,
    KIND_WATER_END = 0x70,
    KIND_SWITCHED_SPINNER = 0x74, KIND_SWITCHED_SPINNER_END = 0x7c,
    KIND_GORDO = 0x80, KIND_WARP = 0xb0, KIND_WARP_TWO = 0xb4, KIND_WARP_PLAIN = 0xb8,
    KIND_TEE_OTHER = 0xc3,

    /* Tasks. */
    TASK_SKIP_LOW = 0x35, TASK_SKIP_HIGH = 0x36, TASK_SPLASH_SLOW = 0x37,
    TASK_SPLASH_MIDDLE = 0x38, TASK_SPLASH_FAST = 0x39, TASK_KRACKO_BURST = 0x3c,
    TASK_BOOSTER_STARS = 0x3d, TASK_WARP_VANISH = 0x3f, TASK_WARP_APPEAR = 0x40,
    TASK_BUBBLES = 0x43, TASK_HIT_MARK = 0x47, TASK_CUP_RIM = 0x4a, TASK_CUP_PART = 0x4b,
    TASK_CUP_MAKER = 0x4e, TASK_CUP_COVER = 0x4f, TASK_LAST_FOE_FALLS = 0x5c,
    TASK_CUP_REWARD = 0x5e, TASK_GOAL_STAR = 0x61, TASK_SKY_FIGURE = 0x65, TASK_CUP_GLOW = 0x6e,
    TASK_VENT_SOUND = 0x7b,

    /* Sets of BackdropDecodeStart, GraphicsLoad, PaletteLoad and SwitchTilesLoad. */
    BACKDROP_CUP_SCENE = 0, BACKDROP_SKY_CHANGE = 2,
    GRAPHICS_COURSE_PART = 1, GRAPHICS_SKY_CHANGE = 0x0c, GRAPHICS_CUP_LIGHT = 0x0d,
    GRAPHICS_CUP_SCENE = 0x0e,
    PALETTE_BALL_ONE = 3, PALETTE_BALL_TWO = 4, PALETTE_SKY_CHANGE = 0x13, PALETTE_EFFECTS = 0x14,
    SWITCH_SKY = 0, SWITCH_SPINNER = 1, SWITCH_WATER = 2,

    /* Values. */
    KRACKO_WARNS = 1, NOBODY = 2,
    FOE_TRANSFORMER = 0x0b,                      /* FOE_ABILITY of the foe that offers them all */
    WRAM_BANK = 0x7e,
    CUP_START_X = 0x8c00, CUP_START_Y = 0x7800,  /* in its cell */
    SKIP_SPEED_KEPT = 0xe180, SKIP_LIFT_KEPT = 0xe800,   /* of $10000 */
};

enum {
    /* Tables of code in bank $82, by floor kind or side. */
    WATER_SHAPE_CASES = 0x83ee, CLOUD_SIDE_CASES = 0x890f, BUMPER_CROSS_CASES = 0x911c,
    BUMPER_HIT_CASES = 0x913e, BUMPER_SIDE_CASES = 0x92d0, GORDO_ZONE_CASES = 0x9992,
    BELT_HALF_CASES = 0x9eab, BOOSTER_CASES = 0xa629, CURRENT_LAND_CASES = 0xa843,
    CURRENT_ROLL_CASES = 0xa8b3, WARP_PICK_CASES = 0xabda,

    /* Data in bank $82. */
    WATER_DISSOLVE = 0xa538,                     /* record for DissolveStart: 44 tiles of water */
    PICKS_NOT_0 = 0xac0c, PICKS_NOT_1 = 0xac1c,  /* 16 warp numbers each, all but the one named */
    PICKS_NOT_2 = 0xac2c, PICKS_NOT_3 = 0xac3c,

    /* Columns and rows of the warps of each kind; WRAM, a negative word ends a list. */
};

#define WATER_DRAG_SINKING 0x80dd69u
#define WATER_DRAG_UNDER 0x80dd6bu
#define WHISPY_BOUNCE 0x80dd6du
#define SAND_FRICTION 0x80dd71u
#define SAND_BOUNCE_SPEED 0x80dd75u
#define SAND_BOUNCE_HEIGHT 0x80dd79u
#define PAD_FRICTION 0x80dd7du
#define PAD_BOUNCE_SPEED 0x80dd7fu
#define PAD_BOUNCE_HEIGHT 0x80dd81u
#define SLOPE_PAD_BOUNCE_SPEED 0x80dd83u
#define SLOPE_PAD_BOUNCE_HEIGHT 0x80dd85u
#define SLOPE_PAD_WHEEL_HEIGHT 0x80dd87u
#define VENT_SPEED_LIFT 0x80dd89u
#define VENT_LIFT_GROUND 0x80dd8bu
#define VENT_LIFT_AIR 0x80ddb7u
#define CURRENT_PULL 0x80dde3u
#define CURRENT_PULL_MIN 0x80dde5u
#define CURRENT_BOUNCE_SPEED 0x80ddebu
#define SPINNER_PULL 0x80ddedu
#define SPINNER_PULL_AIR 0x80ddefu
#define SPINNER_PUSH 0x80ddf1u
#define SPINNER_PUSH_AIR 0x80ddf3u
#define SAND_CLASS_AIR 0x80ddf5u
#define SAND_CLASS_GROUND 0x80de21u
#define ARROW_WORKS_AIR 0x80de4du
#define ARROW_WORKS_GROUND 0x80de79u
#define CURRENT_WORKS_AIR 0x80dea5u
#define CURRENT_WORKS_GROUND 0x80ded1u
#define SKIP_LOW_SPEED 0x828324u
#define SKIP_LOW_LIFT 0x82832au
#define SKIP_HIGH_SPEED 0x828330u
#define SKIP_HIGH_LIFT 0x828336u
#define SPIN_SKIP_SPEED 0x82833cu
#define SPIN_SKIP_LIFT 0x828340u
#define ROLL_MODE_SKIP 0x828589u
#define SPLASH_PALETTES_1P 0x82864eu
#define SPLASH_PALETTES_2P 0x828652u
#define CUP_SHAPES 0x828d4eu
#define BUMPER_PRIORITIES 0x8291f6u
#define BUMPER_CONTINUES 0x829202u
#define BUMPER_NEIGHBORS 0x82921au
#define BUMPER_PAIRS 0x8292bau
#define GORDO_HEIGHTS 0x82967bu
#define GORDO_ZONES 0x829a9du
#define GORDO_PUSH_X 0x829bedu
#define GORDO_PUSH_Y 0x829bf5u
#define GORDO_HEADING_PUSH 0x829bfdu
#define GORDO_QUARTER_PUSH 0x829c7du
#define BELT_FRICTION 0x829cabu
#define BELT_BOUNCE_SPEED 0x829cadu
#define BELT_BOUNCE_HEIGHT 0x829cafu
#define BELT_ROLL_PLUS 0x829cb1u
#define BELT_ROLL_MINUS 0x829cb3u
#define BELT_AIR_PLUS 0x829cb5u
#define BELT_AIR_MINUS 0x829cb7u
#define BELT_CARRY_PLUS 0x829cb9u
#define BELT_CARRY_MINUS 0x829cbbu
#define BELT_GRIP 0x829cbdu
#define WARP_HEADINGS 0x82ac6cu
#define CUP_CATCH_HEIGHT 0x82aef3u
#define CUP_SOUNDS 0x82aef5u
#define CUP_LIP_LIFT 0x82af8au
#define CUP_LIP_KEEP 0x82af8cu
#define CUP_PULL 0x82af8eu
#define CUP_DEPTHS 0x888990u
#define SPINNER_DISC 0x889190u
#define GORDO_CORNER_MASK 0x88a470u

static RecompReturn IceRoll(CpuState *cpu);
static RecompReturn WaterEnterRolling(CpuState *cpu);
static RecompReturn WaterDepth(CpuState *cpu);
static RecompReturn WaterHeight(CpuState *cpu);
static RecompReturn SplashSlow(CpuState *cpu);
static RecompReturn Splash(CpuState *cpu);
static RecompReturn SplashRipples(CpuState *cpu);
static RecompReturn WaterDragUnder(CpuState *cpu);
static RecompReturn WaterFlySurface(CpuState *cpu);
static RecompReturn SkipsFromSpin(CpuState *cpu);
static RecompReturn IceLand(CpuState *cpu);
static RecompReturn WaterCrossSurface(CpuState *cpu);
static RecompReturn WaterFlyUnder(CpuState *cpu);
static RecompReturn WaterFallIn(CpuState *cpu);
static RecompReturn SkipOnSpin(CpuState *cpu);
static RecompReturn SkipOnSpeed(CpuState *cpu);
static RecompReturn WaterDragSinking(CpuState *cpu);
static RecompReturn SkipRefused(CpuState *cpu);
static RecompReturn SkipDone(CpuState *cpu);
static RecompReturn SkipApply(CpuState *cpu);
static RecompReturn WaterHeightAt(CpuState *cpu);
static RecompReturn WaterDepthNone(CpuState *cpu);
static RecompReturn DepthInside(CpuState *cpu);
static RecompReturn BankLowY(CpuState *cpu);
static RecompReturn BankHighX(CpuState *cpu);
static RecompReturn BankHighY(CpuState *cpu);
static RecompReturn BankLowX(CpuState *cpu);
static RecompReturn OuterCornerA(CpuState *cpu);
static RecompReturn OuterCornerB(CpuState *cpu);
static RecompReturn OuterCornerC(CpuState *cpu);
static RecompReturn OuterCornerD(CpuState *cpu);
static RecompReturn InnerCornerA(CpuState *cpu);
static RecompReturn InnerCornerB(CpuState *cpu);
static RecompReturn InnerCornerC(CpuState *cpu);
static RecompReturn InnerCornerD(CpuState *cpu);
static RecompReturn BankDistance(CpuState *cpu);
static RecompReturn DepthEdge(CpuState *cpu);
static RecompReturn DepthOutside(CpuState *cpu);
static RecompReturn OuterCornerDistance(CpuState *cpu);
static RecompReturn InnerCornerDistance(CpuState *cpu);
static RecompReturn SkipBounce(CpuState *cpu);
static RecompReturn EighthOf(CpuState *cpu);
static RecompReturn HudEventHurt(CpuState *cpu);
static RecompReturn CloudHeightTest(CpuState *cpu);
static RecompReturn CloudOutlineTest(CpuState *cpu);
static RecompReturn CloudSide(CpuState *cpu);
static RecompReturn CloudReflect(CpuState *cpu);
static RecompReturn OutsideHeight(CpuState *cpu);
static RecompReturn CloudReflectVertical(CpuState *cpu);
static RecompReturn CloudReflect45(CpuState *cpu);
static RecompReturn CloudReflect135(CpuState *cpu);
static RecompReturn CloudReflectHorizontal(CpuState *cpu);
static RecompReturn FoeTouchTest(CpuState *cpu);
static RecompReturn FoeCollect(CpuState *cpu);
static RecompReturn FoeTouchCollected(CpuState *cpu);
static RecompReturn FoeHeightTest(CpuState *cpu);
static RecompReturn FoeNotTouched(CpuState *cpu);
static RecompReturn FoeOfferAbility(CpuState *cpu);
static RecompReturn FoeTakeAbility(CpuState *cpu);
static RecompReturn AbilityRoulette(CpuState *cpu);
static RecompReturn FoeToStar(CpuState *cpu);
static RecompReturn FoeScore(CpuState *cpu);
static RecompReturn FoesLeft(CpuState *cpu);
static RecompReturn FindLastFoe(CpuState *cpu);
static RecompReturn CupAppear(CpuState *cpu);
static RecompReturn HudEventPlayer(CpuState *cpu);
static RecompReturn CupSceneScroll(CpuState *cpu);
static RecompReturn CupAppearScrolled(CpuState *cpu);
static RecompReturn CupSceneFlash(CpuState *cpu);
static RecompReturn CupAppearFlashed(CpuState *cpu);
static RecompReturn CupSceneOpen(CpuState *cpu);
static RecompReturn CupAppearOpened(CpuState *cpu);
static RecompReturn CupSceneWait(CpuState *cpu);
static RecompReturn CupSceneReturn(CpuState *cpu);
static RecompReturn CupSceneFlashStart(CpuState *cpu);
static RecompReturn CupSceneFlashNone(CpuState *cpu);
static RecompReturn CupScenePlace(CpuState *cpu);
static RecompReturn RouletteAbility(CpuState *cpu);
static RecompReturn RouletteFrame(CpuState *cpu);
static RecompReturn RoulettePicked(CpuState *cpu);
static RecompReturn RouletteNext(CpuState *cpu);
static RecompReturn RouletteDone(CpuState *cpu);
static RecompReturn SandApply(CpuState *cpu);
static RecompReturn BouncePadApply(CpuState *cpu);
static RecompReturn BumperTest(CpuState *cpu);
static RecompReturn BumperFlyOn(CpuState *cpu);
static RecompReturn BumperMiss(CpuState *cpu);
static RecompReturn BumperCross(CpuState *cpu);
static RecompReturn BumperSide(CpuState *cpu);
static RecompReturn BumperHit(CpuState *cpu);
static RecompReturn BumperSideChanged(CpuState *cpu);
static RecompReturn BumperCrossed(CpuState *cpu);
static RecompReturn BumperHitHere(CpuState *cpu);
static RecompReturn BumperHitThere(CpuState *cpu);
static RecompReturn BumperMirrorX(CpuState *cpu);
static RecompReturn BumperMirrorY(CpuState *cpu);
static RecompReturn BumperMirrorDown(CpuState *cpu);
static RecompReturn BumperMirrorUp(CpuState *cpu);
static RecompReturn BumperBounced(CpuState *cpu);
static RecompReturn SideOfX(CpuState *cpu);
static RecompReturn SideOfY(CpuState *cpu);
static RecompReturn SideOfSum(CpuState *cpu);
static RecompReturn SideOfDifference(CpuState *cpu);
static RecompReturn SideOfSumHigh(CpuState *cpu);
static RecompReturn SideOfDifferenceLow(CpuState *cpu);
static RecompReturn SideOfSign(CpuState *cpu);
static RecompReturn SideOfHalf(CpuState *cpu);
static RecompReturn VentXBlow(CpuState *cpu);
static RecompReturn VentBlow(CpuState *cpu);
static RecompReturn VentYBlow(CpuState *cpu);
static RecompReturn WhispyFlyClear(CpuState *cpu);
static RecompReturn WhispyInside(CpuState *cpu);
static RecompReturn WhispyFell(CpuState *cpu);
static RecompReturn WhispyBounce(CpuState *cpu);
static RecompReturn WhispyFace(CpuState *cpu);
static RecompReturn WhispyRollClear(CpuState *cpu);
static RecompReturn BobbingGordoTest(CpuState *cpu);
static RecompReturn GordoBounceAir(CpuState *cpu);
static RecompReturn GordoHurt(CpuState *cpu);
static RecompReturn GordoBounceGround(CpuState *cpu);
static RecompReturn StillGordoTest(CpuState *cpu);
static RecompReturn PathGordoZone(CpuState *cpu);
static RecompReturn PathGordoFind(CpuState *cpu);
static RecompReturn PathGordoPush(CpuState *cpu);
static RecompReturn ZoneAlongY(CpuState *cpu);
static RecompReturn ZoneAlongX(CpuState *cpu);
static RecompReturn ZoneCornerA(CpuState *cpu);
static RecompReturn ZoneCornerB(CpuState *cpu);
static RecompReturn ZoneCornerC(CpuState *cpu);
static RecompReturn ZoneCornerD(CpuState *cpu);
static RecompReturn ZoneEndHighY(CpuState *cpu);
static RecompReturn ZoneEndLowX(CpuState *cpu);
static RecompReturn ZoneEndLowY(CpuState *cpu);
static RecompReturn ZoneEndHighX(CpuState *cpu);
static RecompReturn ZoneEndCap(CpuState *cpu);
static RecompReturn ZoneRound(CpuState *cpu);
static RecompReturn ZoneCorner(CpuState *cpu);
static RecompReturn ZoneOut(CpuState *cpu);
static RecompReturn ZoneHit(CpuState *cpu);
static RecompReturn PathGordoFound(CpuState *cpu);
static RecompReturn PathGordoNone(CpuState *cpu);
static RecompReturn PathGordoWayOut(CpuState *cpu);
static RecompReturn PathGordoShove(CpuState *cpu);
static RecompReturn BeltIgnored(CpuState *cpu);
static RecompReturn BeltHalf(CpuState *cpu);
static RecompReturn BeltCarryMinus(CpuState *cpu);
static RecompReturn BeltApply(CpuState *cpu);
static RecompReturn BeltCarryPlus(CpuState *cpu);
static RecompReturn BallReachesFloor(CpuState *cpu);
static RecompReturn BeltCarry(CpuState *cpu);
static RecompReturn BeltHalfA(CpuState *cpu);
static RecompReturn BeltHalfB(CpuState *cpu);
static RecompReturn BeltHalfC(CpuState *cpu);
static RecompReturn BeltHalfD(CpuState *cpu);
static RecompReturn SpinnerRoll70(CpuState *cpu);
static RecompReturn SpinnerRollClockwise(CpuState *cpu);
static RecompReturn SpinnerRoll72(CpuState *cpu);
static RecompReturn SpinnerRoll71(CpuState *cpu);
static RecompReturn SpinnerRollCounter(CpuState *cpu);
static RecompReturn SpinnerRoll73(CpuState *cpu);
static RecompReturn SpinnerDiscTest(CpuState *cpu);
static RecompReturn SpinClockwise(CpuState *cpu);
static RecompReturn SpinnerRolled(CpuState *cpu);
static RecompReturn SpinCounter(CpuState *cpu);
static RecompReturn SpinnerFly70(CpuState *cpu);
static RecompReturn SpinnerFly(CpuState *cpu);
static RecompReturn SpinnerFly72(CpuState *cpu);
static RecompReturn SpinnerFly71(CpuState *cpu);
static RecompReturn SpinnerFly73(CpuState *cpu);
static RecompReturn SpinnerDiscAt(CpuState *cpu);
static RecompReturn SpinnerForce(CpuState *cpu);
static RecompReturn SpinnerSwitchTest(CpuState *cpu);
static RecompReturn SpinnerWakeOther(CpuState *cpu);
static RecompReturn SwitchInside(CpuState *cpu);
static RecompReturn SkySwitchPressed(CpuState *cpu);
static RecompReturn PlainOrSpark(CpuState *cpu);
static RecompReturn SkyChange(CpuState *cpu);
static RecompReturn SkySwitchLandChanged(CpuState *cpu);
static RecompReturn SkyChangeStart(CpuState *cpu);
static RecompReturn SkyChangeFigureShown(CpuState *cpu);
static RecompReturn WaterSwitchInside(CpuState *cpu);
static RecompReturn WaterToggle(CpuState *cpu);
static RecompReturn WaterSwitchLandDone(CpuState *cpu);
static RecompReturn WaterSwitchRollDone(CpuState *cpu);
static RecompReturn WaterDissolve(CpuState *cpu);
static RecompReturn WaterDissolveEarly(CpuState *cpu);
static RecompReturn WaterDissolveLate(CpuState *cpu);
static RecompReturn SpikesRoll(CpuState *cpu);
static RecompReturn BoosterTest(CpuState *cpu);
static RecompReturn Boost(CpuState *cpu);
static RecompReturn BoostMinusY(CpuState *cpu);
static RecompReturn BoostPlusX(CpuState *cpu);
static RecompReturn BoostPlusY(CpuState *cpu);
static RecompReturn BoostMinusX(CpuState *cpu);
static RecompReturn BoostedX(CpuState *cpu);
static RecompReturn BoosterTestOff(CpuState *cpu);
static RecompReturn ArrowLandYOff(CpuState *cpu);
static RecompReturn ArrowApply(CpuState *cpu);
static RecompReturn ArrowLandXOff(CpuState *cpu);
static RecompReturn CurrentLandMinusY(CpuState *cpu);
static RecompReturn CurrentLandPlusX(CpuState *cpu);
static RecompReturn CurrentLandPlusY(CpuState *cpu);
static RecompReturn CurrentLandMinusX(CpuState *cpu);
static RecompReturn CurrentLanded(CpuState *cpu);
static RecompReturn CurrentMinusY(CpuState *cpu);
static RecompReturn CurrentPlusX(CpuState *cpu);
static RecompReturn CurrentPlusY(CpuState *cpu);
static RecompReturn CurrentMinusX(CpuState *cpu);
static RecompReturn CurrentForce(CpuState *cpu);
static RecompReturn CurrentForceAt(CpuState *cpu);
static RecompReturn WarpInside(CpuState *cpu);
static RecompReturn Warp(CpuState *cpu);
static RecompReturn WarpLandDone(CpuState *cpu);
static RecompReturn WarpRollDone(CpuState *cpu);
static RecompReturn WarpPairTwo(CpuState *cpu);
static RecompReturn WarpPlainOne(CpuState *cpu);
static RecompReturn WarpMove(CpuState *cpu);
static RecompReturn WarpLaunchOne(CpuState *cpu);
static RecompReturn WarpTurnSpin(CpuState *cpu);
static RecompReturn WarpLaunchTwo(CpuState *cpu);
static RecompReturn WarpPick(CpuState *cpu);
static RecompReturn ResumePausedTasks(CpuState *cpu);
static RecompReturn PickNot0(CpuState *cpu);
static RecompReturn PickNot1(CpuState *cpu);
static RecompReturn PickNot2(CpuState *cpu);
static RecompReturn PickNot3(CpuState *cpu);
static RecompReturn PickRandom(CpuState *cpu);
static RecompReturn CupNear(CpuState *cpu);
static RecompReturn CupDepthAt(CpuState *cpu);
static RecompReturn CupRollPulled(CpuState *cpu);
static RecompReturn CupPull(CpuState *cpu);
static RecompReturn CupFlyOver(CpuState *cpu);
static RecompReturn CupFlyDepth(CpuState *cpu);
static RecompReturn CupLipBounce(CpuState *cpu);
static RecompReturn CupEffectEnd(CpuState *cpu);
static RecompReturn CupNearHeight(CpuState *cpu);
static RecompReturn CupFar(CpuState *cpu);

/* JML: the recovered or original code at the target takes over. */
static RecompReturn JumpOut(CpuState *cpu, uint16_t pc, uint32_t target) {
    JmpLong(cpu, pc, (uint8_t)(target >> 16));
    return GuestResumeOriginal(cpu, (uint16_t)target);
}

/* ---- Status bar and camera --------------------------------------------------------- */

/* $81:A430 */
static RecompReturn CameraGoalFromWorld(CpuState *cpu) {
    LdaAbs(cpu, 0xa430, WORLD_X);
    StaAbs(cpu, 0xa433, BALL_PICTURE_X);
    LdaAbs(cpu, 0xa436, WORLD_Y);
    StaAbs(cpu, 0xa439, BALL_PICTURE_Y);
    LdaAbs(cpu, 0xa43c, WORLD_X_FRACTION);
    StaAbs(cpu, 0xa43f, BALL_PICTURE_X_FRACTION);
    LdaAbs(cpu, 0xa442, WORLD_Y_FRACTION);
    StaAbs(cpu, 0xa445, BALL_PICTURE_Y_FRACTION);
    return Rtl(cpu, 0xa448);
}

/* ---- Water ------------------------------------------------------------------------- */

/* $82:8000. Kinds $60-$6F on the ground, in this order: water switched off or frozen, then
 * a ball that rolls in, then one already under water. */
static RecompReturn WaterRoll(CpuState *cpu) {
    LdaAbs(cpu, 0x8000, WATER_OFF);
    if (!Beq(cpu, 0x8003)) {
        return JumpOut(cpu, 0x8005, AT(KdcHleBallRoll));
    }
    LdaAbs(cpu, 0x8009, FLOOR_FRACTION);
    StaAbs(cpu, 0x800c, BED_FRACTION);
    LdaAbs(cpu, 0x800f, FLOOR_LEVEL);
    StaAbs(cpu, 0x8012, BED_LEVEL);
    LdaAbs(cpu, 0x8015, SURFACE);
    StaAbs(cpu, 0x8018, BED_SURFACE);
    LdaAbs(cpu, 0x801b, WATER_FROZEN);
    if (Bne(cpu, 0x801e)) return IceRoll(cpu);
    LdaAbs(cpu, 0x8020, ACTIVE_EFFECT);
    CmpImm(cpu, 0x8023, WHEEL);
    if (Beq(cpu, 0x8026)) return IceRoll(cpu);
    CmpImm(cpu, 0x8028, UFO);
    if (!Bne(cpu, 0x802b)) {
        LdaAbs(cpu, 0x802d, UFO_CONTACT);
        if (Beq(cpu, 0x8030)) return IceRoll(cpu);
        Bra(cpu, 0x8032);
        return WaterEnterRolling(cpu);
    }
    CmpImm(cpu, 0x8034, FREEZE);
    if (Bne(cpu, 0x8037)) return WaterEnterRolling(cpu);
    LdaImm(cpu, 0x8039, 1);
    StaAbs(cpu, 0x803c, WATER_FROZEN);
    LdaImm(cpu, 0x803f, 0x0047);
    StaAbs(cpu, 0x8042, CONTACT_SOUND);
    LdxAbs(cpu, 0x8045, OTHER_PLAYER);
    LdaAbsX(cpu, 0x8048, PLAYER_IN_WATER);
    if (Beq(cpu, 0x804b)) return IceRoll(cpu);
    LdaImm(cpu, 0x804d, ICED_IN);
    StaAbsX(cpu, 0x8050, PLAYER_REACTION);
    return IceRoll(cpu);
}

/* $82:8053. Roll on the frozen surface with a quarter of the friction, or on the bed
 * outside the pool's shape. */
static RecompReturn IceRoll(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0x8053, WaterDepth));
    if (!Bne(cpu, 0x8057)) {
        StzAbs(cpu, 0x8059, FLOOR_STATE);
        Bra(cpu, 0x805c);
    } else {
        GUEST_CALL(JslBody(cpu, 0x805e, WaterHeight));
        LdaAbs(cpu, 0x8062, WATER_FRACTION);
        StaAbs(cpu, 0x8065, FLOOR_FRACTION);
        LdaAbs(cpu, 0x8068, WATER_LEVEL);
        StaAbs(cpu, 0x806b, FLOOR_LEVEL);
        StzAbs(cpu, 0x806e, SURFACE);
        LdaImm(cpu, 0x8071, 1);
        StaAbs(cpu, 0x8074, FLOOR_STATE);
        LdaAbs(cpu, 0x8077, FRICTION);
        LsrA(cpu, 0x807a);
        LsrA(cpu, 0x807b);
        StaAbs(cpu, 0x807c, FRICTION);
    }
    return JumpOut(cpu, 0x807f, AT(KdcHleBallRoll));
}

/* $82:8083 */
static RecompReturn WaterEnterRolling(CpuState *cpu) {
    LdaAbs(cpu, 0x8083, OLD_FLOOR_KIND);
    CmpImm(cpu, 0x8086, KIND_WATER);
    if (!Bcc(cpu, 0x8089)) {
        CmpImm(cpu, 0x808b, KIND_WATER_END);
        if (!Bcs(cpu, 0x808e)) {
            LdaImm(cpu, 0x8090, 0xffff);
            StaAbs(cpu, 0x8093, SKIPS_LEFT);
            LdaAbs(cpu, 0x8096, IN_WATER);
            if (!Bne(cpu, 0x8099)) {
                GUEST_CALL(JslBody(cpu, 0x809b, WaterDepth));
                if (!Bne(cpu, 0x809f)) {
                    return JumpOut(cpu, 0x80a1, AT(KdcHleBallRoll));
                }
                LdaAbs(cpu, 0x80a5, WATER_DEPTH);
                GUEST_CALL(JsrBody(cpu, 0x80a8, SplashSlow));
                KDC_HAPTIC(cpu, KDC_HAPTIC_WATER_SPLASH);
                StzAbs(cpu, 0x80ab, VELOCITY_Z);
                LdaImm(cpu, 0x80ae, 1);
                StaAbs(cpu, 0x80b1, IN_WATER);
                StopSpin(cpu, 0x80b4);
                GUEST_CALL(JsrBody(cpu, 0x80bd, Splash));
                GUEST_CALL(JsrBody(cpu, 0x80c0, SplashRipples));
                LdaImm(cpu, 0x80c3, 0x0049);
                StaAbs(cpu, 0x80c6, CONTACT_SOUND);
                LdaImm(cpu, 0x80c9, 0);
                GUEST_CALL(JslGuest(cpu, 0x80cc, AT(KdcHleSoundEffectPlay)));
                return JumpOut(cpu, 0x80d0, AT(WaitForFrame));
            }
            GUEST_CALL(JslBody(cpu, 0x80d4, WaterDepth));
            if (!Beq(cpu, 0x80d8)) {
                GUEST_CALL(JslBody(cpu, 0x80da, WaterDragUnder));
                return JumpOut(cpu, 0x80de, AT(KdcHleBallRoll));
            }
            StzAbs(cpu, 0x80e2, IN_WATER);
            GUEST_CALL(JsrBody(cpu, 0x80e5, Splash));
            return JumpOut(cpu, 0x80e8, AT(KdcHleBallRoll));
        }
    }
    StzAbs(cpu, 0x80ec, VELOCITY_Z);
    LdaImm(cpu, 0x80ef, 1);
    StaAbs(cpu, 0x80f2, AIRBORNE);
    return Rtl(cpu, 0x80f5);
}

/* $82:80F6. Kinds $60-$6F in the air. */
static RecompReturn WaterFly(CpuState *cpu) {
    LdaAbs(cpu, 0x80f6, WATER_OFF);
    if (!Beq(cpu, 0x80f9)) {
        return JumpOut(cpu, 0x80fb, AT(KdcHleBallLanding));
    }
    LdaAbs(cpu, 0x80ff, FLOOR_FRACTION);
    StaAbs(cpu, 0x8102, BED_FRACTION);
    LdaAbs(cpu, 0x8105, FLOOR_LEVEL);
    StaAbs(cpu, 0x8108, BED_LEVEL);
    LdaAbs(cpu, 0x810b, SURFACE);
    StaAbs(cpu, 0x810e, BED_SURFACE);
    LdaAbs(cpu, 0x8111, OLD_FLOOR_KIND);
    CmpImm(cpu, 0x8114, KIND_WATER);
    if (!Bcc(cpu, 0x8117)) {
        CmpImm(cpu, 0x8119, KIND_WATER_END);
        if (Bcc(cpu, 0x811c)) return WaterFlySurface(cpu);
    }
    GUEST_CALL(JsrBody(cpu, 0x811e, SkipsFromSpin));
    return WaterFlySurface(cpu);
}

/* $82:8121 */
static RecompReturn WaterFlySurface(CpuState *cpu) {
    LdaAbs(cpu, 0x8121, WATER_FROZEN);
    if (!Beq(cpu, 0x8124)) {
        LdaAbs(cpu, 0x8126, IN_WATER);
        if (Bne(cpu, 0x8129)) return JumpOut(cpu, 0x8163, AT(KdcHleBallLanding));
        Bra(cpu, 0x812b);
        return IceLand(cpu);
    }
    LdaAbs(cpu, 0x812d, ACTIVE_EFFECT);
    CmpImm(cpu, 0x8130, WHEEL);
    if (Beq(cpu, 0x8133)) return IceLand(cpu);
    CmpImm(cpu, 0x8135, UFO);
    if (Bne(cpu, 0x8138)) return WaterCrossSurface(cpu);
    LdaAbs(cpu, 0x813a, UFO_CONTACT);
    if (Bne(cpu, 0x813d)) return WaterCrossSurface(cpu);
    return IceLand(cpu);
}

/* $82:813F. Land on the frozen surface instead of on the bed. */
static RecompReturn IceLand(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0x813f, WaterDepth));
    if (!Bne(cpu, 0x8143)) {
        StzAbs(cpu, 0x8145, FLOOR_STATE);
        Bra(cpu, 0x8148);
    } else {
        GUEST_CALL(JslBody(cpu, 0x814a, WaterHeight));
        LdaAbs(cpu, 0x814e, WATER_FRACTION);
        StaAbs(cpu, 0x8151, FLOOR_FRACTION);
        LdaAbs(cpu, 0x8154, WATER_LEVEL);
        StaAbs(cpu, 0x8157, FLOOR_LEVEL);
        StzAbs(cpu, 0x815a, SURFACE);
        LdaImm(cpu, 0x815d, 1);
        StaAbs(cpu, 0x8160, FLOOR_STATE);
    }
    return JumpOut(cpu, 0x8163, AT(KdcHleBallLanding));
}

/* $82:8167 */
static RecompReturn WaterCrossSurface(CpuState *cpu) {
    LdaAbs(cpu, 0x8167, IN_WATER);
    if (!Beq(cpu, 0x816a)) {
        JmpAbs(cpu, 0x816c);
        return WaterFlyUnder(cpu);
    }
    GUEST_CALL(JslBody(cpu, 0x816f, WaterDepth));
    if (!Bne(cpu, 0x8173)) {
        return JumpOut(cpu, 0x8175, AT(KdcHleBallLanding));
    }
    GUEST_CALL(JslBody(cpu, 0x8179, WaterHeight));
    CompareLong(cpu, 0x817d, Z_LEVEL, WATER_LEVEL, Z_FRACTION, WATER_FRACTION);
    if (!Bcc(cpu, 0x818b)) {
        return JumpOut(cpu, 0x818d, AT(KdcHleBallLanding));
    }
    LdaAbs(cpu, 0x8191, ACTIVE_EFFECT);
    if (!Beq(cpu, 0x8194)) {
        CmpImm(cpu, 0x8196, FREEZE);
        if (Bne(cpu, 0x8199)) return WaterFallIn(cpu);
        LdaImm(cpu, 0x819b, 1);
        StaAbs(cpu, 0x819e, WATER_FROZEN);
        LdaImm(cpu, 0x81a1, 0x0047);
        StaAbs(cpu, 0x81a4, CONTACT_SOUND);
        LdxAbs(cpu, 0x81a7, OTHER_PLAYER);
        LdaAbsX(cpu, 0x81aa, PLAYER_IN_WATER);
        if (Beq(cpu, 0x81ad)) return IceLand(cpu);
        LdaImm(cpu, 0x81af, ICED_IN);
        StaAbsX(cpu, 0x81b2, PLAYER_REACTION);
        Bra(cpu, 0x81b5);
        return IceLand(cpu);
    }
    GUEST_CALL(JsrBody(cpu, 0x81b7, SkipOnSpin));
    if (!Bcs(cpu, 0x81ba)) {
        GUEST_CALL(JsrBody(cpu, 0x81bc, SkipOnSpeed));
        if (Beq(cpu, 0x81bf)) return WaterFallIn(cpu);
    }
    return Rtl(cpu, 0x81c1);
}

/* $82:81C2. Too steep or too slow to skip. */
static RecompReturn WaterFallIn(CpuState *cpu) {
    KDC_HAPTIC(cpu, KDC_HAPTIC_WATER_SPLASH);
    LdaAbs(cpu, 0x81c2, WATER_DEPTH);
    GUEST_CALL(JsrBody(cpu, 0x81c5, SplashSlow));
    LdaImm(cpu, 0x81c8, 1);
    StaAbs(cpu, 0x81cb, IN_WATER);
    StopSpin(cpu, 0x81ce);
    GUEST_CALL(JsrBody(cpu, 0x81d7, Splash));
    GUEST_CALL(JsrBody(cpu, 0x81da, SplashRipples));
    LdaImm(cpu, 0x81dd, 0x0049);
    LdxAbs(cpu, 0x81e0, VELOCITY_Z);
    CpxImm(cpu, 0x81e3, 0xfea0);
    if (!Bcs(cpu, 0x81e6)) {
        LdaImm(cpu, 0x81e8, 0x004c);
    }
    StaAbs(cpu, 0x81eb, CONTACT_SOUND);
    LdaImm(cpu, 0x81ee, 0);
    GUEST_CALL(JslGuest(cpu, 0x81f1, AT(KdcHleSoundEffectPlay)));
    return JumpOut(cpu, 0x81f5, AT(WaitForFrame));
}

/* $82:81F9. In the air under water: the ball is moving up through it. */
static RecompReturn WaterFlyUnder(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0x81f9, WaterHeight));
    CompareLong(cpu, 0x81fd, Z_LEVEL, WATER_LEVEL, Z_FRACTION, WATER_FRACTION);
    if (!Bcc(cpu, 0x820b)) {
        StzAbs(cpu, 0x820d, IN_WATER);
        GUEST_CALL(JsrBody(cpu, 0x8210, SkipsFromSpin));
        GUEST_CALL(JsrBody(cpu, 0x8213, Splash));
        LdaImm(cpu, 0x8216, 0x0049);
        StaAbs(cpu, 0x8219, CONTACT_SOUND);
        return JumpOut(cpu, 0x821c, AT(KdcHleBallLanding));
    }
    GUEST_CALL(JslBody(cpu, 0x8220, WaterDragSinking));
    return JumpOut(cpu, 0x8224, AT(KdcHleBallLanding));
}

/* $82:8228. Spin set before the shot gives up to three skips, by its distance from 6. */
static RecompReturn SkipsFromSpin(CpuState *cpu) {
    LdyImm(cpu, 0x8228, 0xffff);
    LdaAbs(cpu, 0x822b, SPIN_Y);
    OraAbs(cpu, 0x822e, SPIN_X);
    if (!Beq(cpu, 0x8231)) {
        LdxAbs(cpu, 0x8233, LIVE_PLAYER);
        LdaAbsX(cpu, 0x8236, PLAYER_SPIN_B);
        Sec(cpu, 0x8239);
        SbcImm(cpu, 0x823a, 6);
        NegateIfMinus(cpu, 0x823d);
        if (!Beq(cpu, 0x8243)) {
            CmpImm(cpu, 0x8245, 4);
            if (!Bcc(cpu, 0x8248)) {
                Iny(cpu, 0x824a);
                Iny(cpu, 0x824b);
                CmpImm(cpu, 0x824c, 6);
                if (!Bcc(cpu, 0x824f)) {
                    Iny(cpu, 0x8251);
                }
            }
        }
    }
    StyAbs(cpu, 0x8252, SKIPS_LEFT);
    return Rts(cpu, 0x8255);
}

/* $82:8256. Carry set: the ball has bounced off the surface. */
static RecompReturn SkipOnSpin(CpuState *cpu) {
    enum { SPEED = 0x00 };
    LdaAbs(cpu, 0x8256, SKIPS_LEFT);
    if (!Beq(cpu, 0x8259)) {
        if (Bmi(cpu, 0x825b)) return SkipRefused(cpu);
        AslA(cpu, 0x825d);
        Tax(cpu, 0x825e);
        LdyAbs(cpu, 0x825f, LIVE_PLAYER);
        LdaAbsY(cpu, 0x8262, PLAYER_SPIN_B);
        CmpImm(cpu, 0x8265, 7);
        if (!Bcs(cpu, 0x8268)) {
            LdaLongX(cpu, 0x826a, SKIP_LOW_SPEED);
            StaDp(cpu, 0x826e, SPEED);
            LdaLongX(cpu, 0x8270, SKIP_LOW_LIFT);
            Bra(cpu, 0x8274);
        } else {
            LdaLongX(cpu, 0x8276, SKIP_HIGH_SPEED);
            StaDp(cpu, 0x827a, SPEED);
            LdaLongX(cpu, 0x827c, SKIP_HIGH_LIFT);
        }
        StaAbs(cpu, 0x8280, VELOCITY_Z);
        LdaAbs(cpu, 0x8283, HEADING);
        GUEST_CALL(JslGuest(cpu, 0x8286, AT(KdcHleCosine)));
        LdxDp(cpu, 0x828a, SPEED);
        GUEST_CALL(JslGuest(cpu, 0x828c, AT(KdcHleBallFixedMultiply)));
        StaAbs(cpu, 0x8290, VELOCITY_X);
        LdaAbs(cpu, 0x8293, HEADING);
        GUEST_CALL(JslGuest(cpu, 0x8296, AT(KdcHleSine)));
        LdxDp(cpu, 0x829a, SPEED);
        GUEST_CALL(JslGuest(cpu, 0x829c, AT(KdcHleBallFixedMultiply)));
        StaAbs(cpu, 0x82a0, VELOCITY_Y);
        LdaImm(cpu, 0x82a3, TASK_SKIP_HIGH);
        GUEST_CALL(JslGuest(cpu, 0x82a6, AT(KdcHleTaskCreateWorld)));
        LdaAbs(cpu, 0x82aa, LIVE_PLAYER);
        StaAbsY(cpu, 0x82ad, EFFECT_PLAYER);
        LdaImm(cpu, 0x82b0, 0x0048);
        StaAbs(cpu, 0x82b3, CONTACT_SOUND);
        LdxAbs(cpu, 0x82b6, LIVE_PLAYER);
        LdaImm(cpu, 0x82b9, POSE_ROLLING);
        StaAbsX(cpu, 0x82bc, PLAYER_POSE);
        StopSpin(cpu, 0x82bf);
        DecAbs(cpu, 0x82c8, SKIPS_LEFT);
        Bra(cpu, 0x82cb);
        return SkipDone(cpu);
    }
    LdxAbs(cpu, 0x82cd, ROLL_MODE);
    if (Bpl(cpu, 0x82d0)) return SkipApply(cpu);
    return SkipRefused(cpu);
}

/* $82:82D2 */
static RecompReturn SkipRefused(CpuState *cpu) {
    Clc(cpu, 0x82d2);
    return Rts(cpu, 0x82d3);
}

/* $82:82D4 */
static RecompReturn SkipApply(CpuState *cpu) {
    enum { SPEED_KEPT = 0x00, LIFT_KEPT = 0x02 };
    LdaLongX(cpu, 0x82d4, SPIN_SKIP_SPEED);
    StaDp(cpu, 0x82d8, SPEED_KEPT);
    LdaLongX(cpu, 0x82da, SPIN_SKIP_LIFT);
    StaDp(cpu, 0x82de, LIFT_KEPT);
    LdxAbs(cpu, 0x82e0, VELOCITY_X);
    GUEST_CALL(JslGuest(cpu, 0x82e3, AT(KdcHleMultiplyMixed)));
    StaAbs(cpu, 0x82e7, VELOCITY_X);
    LdaDp(cpu, 0x82ea, SPEED_KEPT);
    LdxAbs(cpu, 0x82ec, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0x82ef, AT(KdcHleMultiplyMixed)));
    LdaDp(cpu, 0x82f3, LIFT_KEPT);
    LdxAbs(cpu, 0x82f5, VELOCITY_Z);
    GUEST_CALL(JslGuest(cpu, 0x82f8, AT(KdcHleMultiplyMixed)));
    NegateA(cpu, 0x82fc);
    StaAbs(cpu, 0x8300, VELOCITY_Z);
    LdaImm(cpu, 0x8303, TASK_SKIP_LOW);
    GUEST_CALL(JslGuest(cpu, 0x8306, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0x830a, LIVE_PLAYER);
    StaAbsY(cpu, 0x830d, EFFECT_PLAYER);
    LdaImm(cpu, 0x8310, 0x0048);
    StaAbs(cpu, 0x8313, CONTACT_SOUND);
    return SkipDone(cpu);
}

/* $82:8316 */
static RecompReturn SkipDone(CpuState *cpu) {
    LdaAbs(cpu, 0x8316, WATER_FRACTION);
    StaAbs(cpu, 0x8319, Z_FRACTION);
    LdaAbs(cpu, 0x831c, WATER_LEVEL);
    StaAbs(cpu, 0x831f, Z_LEVEL);
    Sec(cpu, 0x8322);
    return Rts(cpu, 0x8323);
}

/* $82:8344 */
static RecompReturn WaterDragUnder(CpuState *cpu) {
    LdaLong(cpu, 0x8344, WATER_DRAG_UNDER);
    Tax(cpu, 0x8348);
    Phx(cpu, 0x8349);
    LdaAbs(cpu, 0x834a, VELOCITY_X);
    GUEST_CALL(JslGuest(cpu, 0x834d, AT(KdcHleMultiplySignedByByte)));
    LdaAbs(cpu, 0x8351, VELOCITY_X);
    Sec(cpu, 0x8354);
    SbcAbs(cpu, 0x8355, PRODUCT_MID);
    StaAbs(cpu, 0x8358, VELOCITY_X);
    Plx(cpu, 0x835b);
    LdaAbs(cpu, 0x835c, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0x835f, AT(KdcHleMultiplySignedByByte)));
    LdaAbs(cpu, 0x8363, VELOCITY_Y);
    Sec(cpu, 0x8366);
    SbcAbs(cpu, 0x8367, PRODUCT_MID);
    StaAbs(cpu, 0x836a, VELOCITY_Y);
    return Rtl(cpu, 0x836d);
}

/* $82:836E */
static RecompReturn WaterDragSinking(CpuState *cpu) {
    LdaLong(cpu, 0x836e, WATER_DRAG_SINKING);
    Tax(cpu, 0x8372);
    Phx(cpu, 0x8373);
    LdaAbs(cpu, 0x8374, VELOCITY_X);
    GUEST_CALL(JslGuest(cpu, 0x8377, AT(KdcHleMultiplySignedByByte)));
    LdaAbs(cpu, 0x837b, VELOCITY_X);
    Sec(cpu, 0x837e);
    SbcAbs(cpu, 0x837f, PRODUCT_MID);
    StaAbs(cpu, 0x8382, VELOCITY_X);
    Plx(cpu, 0x8385);
    Phx(cpu, 0x8386);
    LdaAbs(cpu, 0x8387, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0x838a, AT(KdcHleMultiplySignedByByte)));
    LdaAbs(cpu, 0x838e, VELOCITY_Y);
    Sec(cpu, 0x8391);
    SbcAbs(cpu, 0x8392, PRODUCT_MID);
    StaAbs(cpu, 0x8395, VELOCITY_Y);
    Plx(cpu, 0x8398);
    LdaAbs(cpu, 0x8399, VELOCITY_Z);
    GUEST_CALL(JslGuest(cpu, 0x839c, AT(KdcHleMultiplySignedByByte)));
    LdaAbs(cpu, 0x83a0, VELOCITY_Z);
    Sec(cpu, 0x83a3);
    SbcAbs(cpu, 0x83a4, PRODUCT_MID);
    StaAbs(cpu, 0x83a7, VELOCITY_Z);
    return Rtl(cpu, 0x83aa);
}

/* $82:83AB. The surface over the waiting player X. */
static RecompReturn SavedWaterHeight(CpuState *cpu) {
    LdaAbsX(cpu, 0x83ab, PLAYER_ELEVATION);
    LdyAbsX(cpu, 0x83ae, PLAYER_FLOOR_KIND);
    CpyImm(cpu, 0x83b1, KIND_PLAIN_WATER);
    if (Bne(cpu, 0x83b4)) return WaterHeightAt(cpu);
    IncA(cpu, 0x83b6);
    Bra(cpu, 0x83b7);
    return WaterHeightAt(cpu);
}

/* $82:83B9. The surface lies $57AD above the bed's elevation; under kind $61, plain water,
 * above the next one. */
static RecompReturn WaterHeight(CpuState *cpu) {
    LdaAbs(cpu, 0x83b9, ELEVATION);
    LdxAbs(cpu, 0x83bc, FLOOR_KIND);
    CpxImm(cpu, 0x83bf, KIND_PLAIN_WATER);
    if (Bne(cpu, 0x83c2)) return WaterHeightAt(cpu);
    IncA(cpu, 0x83c4);
    return WaterHeightAt(cpu);
}

/* $82:83C5 */
static RecompReturn WaterHeightAt(CpuState *cpu) {
    AslA(cpu, 0x83c5);
    Tax(cpu, 0x83c6);
    LdaImm(cpu, 0x83c7, 0x57ad);
    Clc(cpu, 0x83ca);
    AdcLongX(cpu, 0x83cb, ELEVATION_FRACTIONS);
    StaAbs(cpu, 0x83cf, WATER_FRACTION);
    LdaImm(cpu, 0x83d2, 0);
    AdcLongX(cpu, 0x83d5, ELEVATION_LEVELS);
    StaAbs(cpu, 0x83d9, WATER_LEVEL);
    return Rtl(cpu, 0x83dc);
}

/* $82:83DD. How far inside the pool the ball is, by the shape of its bank: 0 outside, 1 at
 * the edge, 2 inside. Z set outside. Kinds $60, $62 and $63 stop the game. */
static RecompReturn WaterDepth(CpuState *cpu) {
    LdaAbs(cpu, 0x83dd, FLOOR_KIND);
    Sec(cpu, 0x83e0);
    SbcImm(cpu, 0x83e1, KIND_WATER);
    CmpImm(cpu, 0x83e4, 0x0010);
    if (Bcs(cpu, 0x83e7)) return GuestResumeOriginal(cpu, 0x83e7);  /* hangs */
    AslA(cpu, 0x83e9);
    Tax(cpu, 0x83ea);
    switch (JmpTableX(cpu, 0x83eb, WATER_SHAPE_CASES)) {
    case 0x840e: return WaterDepthNone(cpu);
    case 0x848c: return DepthInside(cpu);
    case 0x8410: return BankLowY(cpu);
    case 0x8415: return BankHighX(cpu);
    case 0x841e: return BankHighY(cpu);
    case 0x8427: return BankLowX(cpu);
    case 0x8436: return OuterCornerA(cpu);
    case 0x8443: return OuterCornerB(cpu);
    case 0x8455: return OuterCornerC(cpu);
    case 0x8462: return OuterCornerD(cpu);
    case 0x8493: return InnerCornerA(cpu);
    case 0x84a0: return InnerCornerB(cpu);
    case 0x84b2: return InnerCornerC(cpu);
    default: return InnerCornerD(cpu);
    }
}

/* $82:840E: branches to itself for ever. */
static RecompReturn WaterDepthNone(CpuState *cpu) {
#ifdef KDC_OFFSCREEN
    return GuestResumeOriginal(cpu, 0x840e);     /* its runner gives up */
#else
    Bra(cpu, 0x840e);
    return WaterDepthNone(cpu);
#endif
}

/* $82:8410 */
static RecompReturn BankLowY(CpuState *cpu) {
    LdaAbs(cpu, 0x8410, Y_FRACTION);
    Bra(cpu, 0x8413);
    return BankDistance(cpu);
}

/* $82:8415 */
static RecompReturn BankHighX(CpuState *cpu) {
    LdaAbs(cpu, 0x8415, X_FRACTION);
    NegateA(cpu, 0x8418);
    Bra(cpu, 0x841c);
    return BankDistance(cpu);
}

/* $82:841E */
static RecompReturn BankHighY(CpuState *cpu) {
    LdaAbs(cpu, 0x841e, Y_FRACTION);
    NegateA(cpu, 0x8421);
    Bra(cpu, 0x8425);
    return BankDistance(cpu);
}

/* $82:8427 */
static RecompReturn BankLowX(CpuState *cpu) {
    LdaAbs(cpu, 0x8427, X_FRACTION);
    return BankDistance(cpu);
}

/* $82:842A */
static RecompReturn BankDistance(CpuState *cpu) {
    CmpImm(cpu, 0x842a, 0xe000);
    if (Bcc(cpu, 0x842d)) return DepthInside(cpu);
    CmpImm(cpu, 0x842f, 0);
    if (Bcc(cpu, 0x8432)) return DepthEdge(cpu);
    Bra(cpu, 0x8434);
    return DepthOutside(cpu);
}

/* $82:8436 */
static RecompReturn OuterCornerA(CpuState *cpu) {
    LdaAbs(cpu, 0x8436, X_FRACTION);
    NegateA(cpu, 0x8439);
    Tax(cpu, 0x843d);
    LdyAbs(cpu, 0x843e, Y_FRACTION);
    Bra(cpu, 0x8441);
    return OuterCornerDistance(cpu);
}

/* $82:8443 */
static RecompReturn OuterCornerB(CpuState *cpu) {
    LdaAbs(cpu, 0x8443, X_FRACTION);
    NegateA(cpu, 0x8446);
    Tax(cpu, 0x844a);
    LdaAbs(cpu, 0x844b, Y_FRACTION);
    NegateA(cpu, 0x844e);
    Tay(cpu, 0x8452);
    Bra(cpu, 0x8453);
    return OuterCornerDistance(cpu);
}

/* $82:8455 */
static RecompReturn OuterCornerC(CpuState *cpu) {
    LdxAbs(cpu, 0x8455, X_FRACTION);
    LdaAbs(cpu, 0x8458, Y_FRACTION);
    NegateA(cpu, 0x845b);
    Tay(cpu, 0x845f);
    Bra(cpu, 0x8460);
    return OuterCornerDistance(cpu);
}

/* $82:8462 */
static RecompReturn OuterCornerD(CpuState *cpu) {
    LdxAbs(cpu, 0x8462, X_FRACTION);
    LdyAbs(cpu, 0x8465, Y_FRACTION);
    return OuterCornerDistance(cpu);
}

/* $82:8468 */
static RecompReturn OuterCornerDistance(CpuState *cpu) {
    CpxImm(cpu, 0x8468, 0xf000);
    if (Bcs(cpu, 0x846b)) return DepthOutside(cpu);
    CpyImm(cpu, 0x846d, 0xf000);
    if (Bcs(cpu, 0x8470)) return DepthOutside(cpu);
    CpxImm(cpu, 0x8472, 0xe000);
    if (Bcs(cpu, 0x8475)) return DepthEdge(cpu);
    CpyImm(cpu, 0x8477, 0xe000);
    if (Bcs(cpu, 0x847a)) return DepthEdge(cpu);
    Bra(cpu, 0x847c);
    return DepthInside(cpu);
}

/* $82:847E */
static RecompReturn DepthOutside(CpuState *cpu) {
    LdaImm(cpu, 0x847e, 0);
    StaAbs(cpu, 0x8481, WATER_DEPTH);
    return Rtl(cpu, 0x8484);
}

/* $82:8485 */
static RecompReturn DepthEdge(CpuState *cpu) {
    LdaImm(cpu, 0x8485, 1);
    StaAbs(cpu, 0x8488, WATER_DEPTH);
    return Rtl(cpu, 0x848b);
}

/* $82:848C */
static RecompReturn DepthInside(CpuState *cpu) {
    LdaImm(cpu, 0x848c, 2);
    StaAbs(cpu, 0x848f, WATER_DEPTH);
    return Rtl(cpu, 0x8492);
}

/* $82:8493 */
static RecompReturn InnerCornerA(CpuState *cpu) {
    LdaAbs(cpu, 0x8493, X_FRACTION);
    NegateA(cpu, 0x8496);
    Tax(cpu, 0x849a);
    LdyAbs(cpu, 0x849b, Y_FRACTION);
    Bra(cpu, 0x849e);
    return InnerCornerDistance(cpu);
}

/* $82:84A0 */
static RecompReturn InnerCornerB(CpuState *cpu) {
    LdaAbs(cpu, 0x84a0, X_FRACTION);
    NegateA(cpu, 0x84a3);
    Tax(cpu, 0x84a7);
    LdaAbs(cpu, 0x84a8, Y_FRACTION);
    NegateA(cpu, 0x84ab);
    Tay(cpu, 0x84af);
    Bra(cpu, 0x84b0);
    return InnerCornerDistance(cpu);
}

/* $82:84B2 */
static RecompReturn InnerCornerC(CpuState *cpu) {
    LdxAbs(cpu, 0x84b2, X_FRACTION);
    LdaAbs(cpu, 0x84b5, Y_FRACTION);
    NegateA(cpu, 0x84b8);
    Tay(cpu, 0x84bc);
    Bra(cpu, 0x84bd);
    return InnerCornerDistance(cpu);
}

/* $82:84BF */
static RecompReturn InnerCornerD(CpuState *cpu) {
    LdxAbs(cpu, 0x84bf, X_FRACTION);
    LdyAbs(cpu, 0x84c2, Y_FRACTION);
    return InnerCornerDistance(cpu);
}

/* $82:84C5 */
static RecompReturn InnerCornerDistance(CpuState *cpu) {
    CpxImm(cpu, 0x84c5, 0xf000);
    if (!Bcc(cpu, 0x84c8)) {
        CpyImm(cpu, 0x84ca, 0xf000);
        if (Bcs(cpu, 0x84cd)) return DepthOutside(cpu);
    }
    CpxImm(cpu, 0x84cf, 0xe000);
    if (Bcc(cpu, 0x84d2)) return DepthInside(cpu);
    CpyImm(cpu, 0x84d4, 0xe000);
    if (Bcs(cpu, 0x84d7)) return DepthEdge(cpu);
    Bra(cpu, 0x84d9);
    return DepthInside(cpu);
}

/* $82:84DB. A flat and fast ball skips without spin. Zero: it did not. */
static RecompReturn SkipOnSpeed(CpuState *cpu) {
    enum { ABS_VELOCITY_X = 0xb0 };
    LdaAbs(cpu, 0x84db, VELOCITY_Z);
    NegateIfMinus(cpu, 0x84de);
    CmpImm(cpu, 0x84e4, 0x0980);
    if (!Bcs(cpu, 0x84e7)) {
        LdaAbs(cpu, 0x84e9, VELOCITY_X);
        NegateIfMinus(cpu, 0x84ec);
        StaDp(cpu, 0x84f2, ABS_VELOCITY_X);
        LdaAbs(cpu, 0x84f4, VELOCITY_Y);
        NegateIfMinus(cpu, 0x84f7);
        Clc(cpu, 0x84fd);
        AdcDp(cpu, 0x84fe, ABS_VELOCITY_X);
        CmpImm(cpu, 0x8500, 0x07c0);
        if (Bcs(cpu, 0x8503)) return SkipBounce(cpu);
    }
    LdaImm(cpu, 0x8505, 0);
    return Rts(cpu, 0x8508);
}

/* $82:8509 */
static RecompReturn SkipBounce(CpuState *cpu) {
    LdxImm(cpu, 0x8509, TASK_SKIP_HIGH);
    CmpImm(cpu, 0x850c, 0x0b00);
    if (!Bcs(cpu, 0x850f)) {
        LdxImm(cpu, 0x8511, TASK_SKIP_LOW);
    }
    Txa(cpu, 0x8514);
    GUEST_CALL(JslGuest(cpu, 0x8515, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0x8519, LIVE_PLAYER);
    StaAbsY(cpu, 0x851c, EFFECT_PLAYER);
    LdaImm(cpu, 0x851f, 0x0048);
    StaAbs(cpu, 0x8522, CONTACT_SOUND);
    StzAbs(cpu, 0x8525, SURFACE);
    LdaImm(cpu, 0x8528, SKIP_SPEED_KEPT);
    LdxAbs(cpu, 0x852b, ROLL_MODE);
    if (!Bmi(cpu, 0x852e)) {
        LdaLongX(cpu, 0x8530, ROLL_MODE_SKIP);
    }
    LdxAbs(cpu, 0x8534, VELOCITY_X);
    GUEST_CALL(JslGuest(cpu, 0x8537, AT(KdcHleMultiplyMixed)));
    StaAbs(cpu, 0x853b, VELOCITY_X);
    LdaImm(cpu, 0x853e, SKIP_SPEED_KEPT);
    LdxAbs(cpu, 0x8541, ROLL_MODE);
    if (!Bmi(cpu, 0x8544)) {
        LdaLongX(cpu, 0x8546, ROLL_MODE_SKIP);
    }
    LdxAbs(cpu, 0x854a, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0x854d, AT(KdcHleMultiplyMixed)));
    StaAbs(cpu, 0x8551, VELOCITY_Y);
    LdaImm(cpu, 0x8554, SKIP_LIFT_KEPT);
    LdxAbs(cpu, 0x8557, VELOCITY_Z);
    GUEST_CALL(JslGuest(cpu, 0x855a, AT(KdcHleMultiplyMixed)));
    NegateA(cpu, 0x855e);
    StaAbs(cpu, 0x8562, VELOCITY_Z);
    LdaAbs(cpu, 0x8565, WATER_LEVEL);
    StaAbs(cpu, 0x8568, Z_LEVEL);
    LdaAbs(cpu, 0x856b, WATER_FRACTION);
    StaAbs(cpu, 0x856e, Z_FRACTION);
    LdaAbs(cpu, 0x8571, SPIN_X);
    AslAbs(cpu, 0x8574, SPIN_X);
    RorA(cpu, 0x8577);
    StaAbs(cpu, 0x8578, SPIN_X);
    LdaAbs(cpu, 0x857b, SPIN_Y);
    AslAbs(cpu, 0x857e, SPIN_Y);
    RorA(cpu, 0x8581);
    StaAbs(cpu, 0x8582, SPIN_Y);
    LdaImm(cpu, 0x8585, 1);
    return Rts(cpu, 0x8588);
}

/* $82:858D. Falling in halves the velocity at the edge of the pool and leaves an eighth of
 * it inside. */
static RecompReturn SplashSlow(CpuState *cpu) {
    DecA(cpu, 0x858d);
    if (!Bne(cpu, 0x858e)) {
        LdaAbs(cpu, 0x8590, VELOCITY_X);
        AslAbs(cpu, 0x8593, VELOCITY_X);
        RorA(cpu, 0x8596);
        StaAbs(cpu, 0x8597, VELOCITY_X);
        LdaAbs(cpu, 0x859a, VELOCITY_Y);
        AslAbs(cpu, 0x859d, VELOCITY_Y);
        RorA(cpu, 0x85a0);
        StaAbs(cpu, 0x85a1, VELOCITY_Y);
        LdaAbs(cpu, 0x85a4, VELOCITY_Z);
        AslAbs(cpu, 0x85a7, VELOCITY_Z);
        RorA(cpu, 0x85aa);
        StaAbs(cpu, 0x85ab, VELOCITY_Z);
        return Rts(cpu, 0x85ae);
    }
    LdaAbs(cpu, 0x85af, VELOCITY_X);
    GUEST_CALL(JsrBody(cpu, 0x85b2, EighthOf));
    StaAbs(cpu, 0x85b5, VELOCITY_X);
    LdaAbs(cpu, 0x85b8, VELOCITY_Y);
    GUEST_CALL(JsrBody(cpu, 0x85bb, EighthOf));
    StaAbs(cpu, 0x85be, VELOCITY_Y);
    LdaAbs(cpu, 0x85c1, VELOCITY_Z);
    GUEST_CALL(JsrBody(cpu, 0x85c4, EighthOf));
    StaAbs(cpu, 0x85c7, VELOCITY_Z);
    return Rts(cpu, 0x85ca);
}

/* $82:85CB */
static RecompReturn EighthOf(CpuState *cpu) {
    Php(cpu, 0x85cb);
    NegateIfMinus(cpu, 0x85cc);
    LsrA(cpu, 0x85d2);
    LsrA(cpu, 0x85d3);
    LsrA(cpu, 0x85d4);
    Plp(cpu, 0x85d5);
    NegateIfMinus(cpu, 0x85d6);
    return Rts(cpu, 0x85dc);
}

/* $82:85DD */
static RecompReturn SplashRipples(CpuState *cpu) {
    LdaImm(cpu, 0x85dd, TASK_BUBBLES);
    GUEST_CALL(JslGuest(cpu, 0x85e0, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0x85e4, LIVE_PLAYER);
    StaAbsY(cpu, 0x85e7, EFFECT_PLAYER);
    LdaImm(cpu, 0x85ea, 4);
    StaAbsY(cpu, 0x85ed, BUBBLES_DELAY);
    LdaImm(cpu, 0x85f0, TASK_BUBBLES);
    GUEST_CALL(JslGuest(cpu, 0x85f3, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0x85f7, LIVE_PLAYER);
    StaAbsY(cpu, 0x85fa, EFFECT_PLAYER);
    LdaImm(cpu, 0x85fd, 0x000c);
    StaAbsY(cpu, 0x8600, BUBBLES_DELAY);
    return Rts(cpu, 0x8603);
}

/* $82:8604. Sized by the vertical speed. */
static RecompReturn Splash(CpuState *cpu) {
    LdaAbs(cpu, 0x8604, VELOCITY_Z);
    NegateIfMinus(cpu, 0x8607);
    LdxImm(cpu, 0x860d, TASK_SPLASH_FAST);
    CmpImm(cpu, 0x8610, 0x01f0);
    if (!Bcs(cpu, 0x8613)) {
        LdxImm(cpu, 0x8615, TASK_SPLASH_MIDDLE);
        CmpImm(cpu, 0x8618, 0x0110);
        if (!Bcs(cpu, 0x861b)) {
            LdxImm(cpu, 0x861d, TASK_SPLASH_SLOW);
        }
    }
    Txa(cpu, 0x8620);
    GUEST_CALL(JslGuest(cpu, 0x8621, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0x8625, LIVE_PLAYER);
    StaAbsY(cpu, 0x8628, EFFECT_PLAYER);
    LdaAbs(cpu, 0x862b, IN_WATER);
    AslA(cpu, 0x862e);
    Tax(cpu, 0x862f);
    LdaAbs(cpu, 0x8630, LIVE_PLAYER_INDEX);
    if (!Bne(cpu, 0x8633)) {
        LdaLongX(cpu, 0x8635, SPLASH_PALETTES_1P);
        LdyImm(cpu, 0x8639, 0x0082);
        Bra(cpu, 0x863c);
    } else {
        LdaLongX(cpu, 0x863e, SPLASH_PALETTES_2P);
        LdyImm(cpu, 0x8642, 0x0092);
    }
    Tax(cpu, 0x8645);
    LdaImm(cpu, 0x8646, 0x000e);
    GUEST_CALL(JslGuest(cpu, 0x8649, AT(KdcHlePaletteCopy)));
    return Rts(cpu, 0x864d);
}

/* ---- Kracko ------------------------------------------------------------------------ */

/* $82:8656. Kinds $AC-$AE. Touching the lightning costs the player a tomato. */
static RecompReturn KrackoRoll(CpuState *cpu) {
    LdaAbs(cpu, 0x8656, Y_FRACTION);
    LdxAbs(cpu, 0x8659, X_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0x865c, AT(KdcHleObstacleQuarterBoxTest)));
    if (!Bcc(cpu, 0x8660)) {
        LoadCellObject(cpu, 0x8662);
        LdyAbsX(cpu, 0x866c, OBJECT_TASK);
        LdaAbsY(cpu, 0x866f, KRACKO_STATE);
        if (!Beq(cpu, 0x8672)) {
            CmpImm(cpu, 0x8674, KRACKO_WARNS);
            if (!Bne(cpu, 0x8677)) {
                LdaImm(cpu, 0x8679, 1);
                StaAbs(cpu, 0x867c, HIT_EFFECT_OBJECT);
                Bra(cpu, 0x867f);
                return JumpOut(cpu, 0x86b5, AT(KdcHleBallRoll));
            }
            LdaAbs(cpu, 0x8681, ACTIVE_EFFECT);
            CmpImm(cpu, 0x8684, SPARK);
            if (!Beq(cpu, 0x8687)) {
                CmpImm(cpu, 0x8689, STONE);
                if (!Beq(cpu, 0x868c)) {
                    CmpImm(cpu, 0x868e, UFO);
                    if (!Beq(cpu, 0x8691)) {
                        LdxAbs(cpu, 0x8693, LIVE_PLAYER);
                        LdaAbsX(cpu, 0x8696, PLAYER_AT_KRACKO);
                        if (Bne(cpu, 0x8699)) return JumpOut(cpu, 0x86b5, AT(KdcHleBallRoll));
                        IncAbsX(cpu, 0x869b, PLAYER_AT_KRACKO);
                        LdaImm(cpu, 0x869e, SHOCKED);
                        StaAbsX(cpu, 0x86a1, PLAYER_REACTION);
                        LdaAbs(cpu, 0x86a4, LIVE_PLAYER);
                        GUEST_CALL(JslBody(cpu, 0x86a7, HudEventHurt));
                    }
                }
            }
            return Rtl(cpu, 0x86ab);
        }
    }
    StzAbs(cpu, 0x86ac, HIT_EFFECT_OBJECT);
    LdxAbs(cpu, 0x86af, LIVE_PLAYER);
    StzAbsX(cpu, 0x86b2, PLAYER_AT_KRACKO);
    return JumpOut(cpu, 0x86b5, AT(KdcHleBallRoll));
}

/* $82:86B9. In the air the cloud itself is solid. */
static RecompReturn KrackoFly(CpuState *cpu) {
    enum { CLOUD_BOTTOM = 0xb2 };
    LdaAbs(cpu, 0x86b9, ACTIVE_EFFECT);
    CmpImm(cpu, 0x86bc, STONE);
    if (!Bne(cpu, 0x86bf)) {
        return JumpOut(cpu, 0x86c1, AT(KdcHleBallLanding));
    }
    GUEST_CALL(JslBody(cpu, 0x86c5, CloudHeightTest));
    if (!Bcs(cpu, 0x86c9)) {
        JmpAbs(cpu, 0x86cb);
    } else {
        GUEST_CALL(JsrBody(cpu, 0x86ce, CloudOutlineTest));
        if (!Bcc(cpu, 0x86d1)) {
            GUEST_CALL(JslGuest(cpu, 0x86d3, AT(KdcHleObstacleSparkDestroyObject)));
            if (!Bcc(cpu, 0x86d7)) {
                LdaImm(cpu, 0x86d9, 1);
                StaAbsY(cpu, 0x86dc, KRACKO_DESTROYED);
                Phy(cpu, 0x86df);
                LdaImm(cpu, 0x86e0, TASK_KRACKO_BURST);
                GUEST_CALL(JslGuest(cpu, 0x86e3, AT(KdcHleTaskCreateWorld)));
                Plx(cpu, 0x86e7);
                LdaAbsX(cpu, 0x86e8, TASK_SCREEN_X);
                StaAbsY(cpu, 0x86eb, TASK_SCREEN_X);
                LdaAbsX(cpu, 0x86ee, TASK_SCREEN_Y);
                StaAbsY(cpu, 0x86f1, TASK_SCREEN_Y);
                StzAbs(cpu, 0x86f4, HIT_EFFECT_OBJECT);
                Bra(cpu, 0x86f7);
            } else {
                GUEST_CALL(JsrBody(cpu, 0x86f9, CloudSide));
                GUEST_CALL(JsrBody(cpu, 0x86fc, CloudReflect));
                LdxAbs(cpu, 0x86ff, CELL);
                LdaAbsX(cpu, 0x8702, CELL_OBJECT);
                AndImm(cpu, 0x8705, 0x00ff);
                Tay(cpu, 0x8708);
                LdxAbsY(cpu, 0x8709, OBJECT_TASK);
                IncAbsX(cpu, 0x870c, KRACKO_HIT);
                StzAbs(cpu, 0x870f, SPINNING);
                GUEST_CALL(JslGuest(cpu, 0x8712, AT(KdcHleBallStateRestore)));
                StzAbs(cpu, 0x8716, HIT_EFFECT_OBJECT);
                LdaAbs(cpu, 0x8719, ACTIVE_EFFECT);
                CmpImm(cpu, 0x871c, UFO);
                if (!Beq(cpu, 0x871f)) {
                    CmpImm(cpu, 0x8721, FIREBALL);
                    if (!Beq(cpu, 0x8724)) {
                        CmpImm(cpu, 0x8726, NEEDLE);
                        if (!Beq(cpu, 0x8729)) {
                            GUEST_CALL(JslGuest(cpu, 0x872b, AT(KdcHleObstacleImpactEffect)));
                            LdxAbs(cpu, 0x872f, LIVE_PLAYER);
                            LdaImm(cpu, 0x8732, KNOCKED);
                            StaAbsX(cpu, 0x8735, PLAYER_REACTION);
                            LdaAbs(cpu, 0x8738, LIVE_PLAYER);
                            GUEST_CALL(JslBody(cpu, 0x873b, HudEventHurt));
                        }
                    }
                }
                LdxAbs(cpu, 0x873f, LIVE_PLAYER);
                LdaAbsX(cpu, 0x8742, PLAYER_AT_KRACKO);
                if (!Bne(cpu, 0x8745)) {
                    StzAbsX(cpu, 0x8747, PLAYER_AT_KRACKO);
                }
            }
            return JumpOut(cpu, 0x874a, AT(KdcHleBallGravity));
        }
    }
    LdaAbs(cpu, 0x874e, Y_FRACTION);
    LdxAbs(cpu, 0x8751, X_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0x8754, AT(KdcHleObstacleQuarterBoxTest)));
    if (!Bcc(cpu, 0x8758)) {
        LdaAbs(cpu, 0x875a, FLOOR_FRACTION);
        Clc(cpu, 0x875d);
        AdcImm(cpu, 0x875e, 0x4800);
        StaDp(cpu, 0x8761, CLOUD_BOTTOM);
        LdaAbs(cpu, 0x8763, FLOOR_LEVEL);
        AdcImm(cpu, 0x8766, 0);
        StaDp(cpu, 0x8769, CLOUD_BOTTOM + 2);
        CmpAbs(cpu, 0x876b, Z_LEVEL);
        if (!Bne(cpu, 0x876e)) {
            LdaDp(cpu, 0x8770, CLOUD_BOTTOM);
            CmpAbs(cpu, 0x8772, Z_FRACTION);
        }
        if (!Bcc(cpu, 0x8775)) {
            LoadCellObject(cpu, 0x8777);
            LdyAbsX(cpu, 0x8781, OBJECT_TASK);
            LdaAbsY(cpu, 0x8784, KRACKO_STATE);
            if (!Beq(cpu, 0x8787)) {
                CmpImm(cpu, 0x8789, KRACKO_WARNS);
                if (!Bne(cpu, 0x878c)) {
                    LdaImm(cpu, 0x878e, 1);
                    StaAbs(cpu, 0x8791, HIT_EFFECT_OBJECT);
                    Bra(cpu, 0x8794);
                    return JumpOut(cpu, 0x87c5, AT(KdcHleBallLanding));
                }
                LdaAbs(cpu, 0x8796, ACTIVE_EFFECT);
                CmpImm(cpu, 0x8799, SPARK);
                if (!Beq(cpu, 0x879c)) {
                    CmpImm(cpu, 0x879e, UFO);
                    if (!Beq(cpu, 0x87a1)) {
                        LdxAbs(cpu, 0x87a3, LIVE_PLAYER);
                        LdaAbsX(cpu, 0x87a6, PLAYER_AT_KRACKO);
                        if (Bne(cpu, 0x87a9)) return JumpOut(cpu, 0x87c5, AT(KdcHleBallLanding));
                        IncAbsX(cpu, 0x87ab, PLAYER_AT_KRACKO);
                        LdaImm(cpu, 0x87ae, SHOCKED);
                        StaAbsX(cpu, 0x87b1, PLAYER_REACTION);
                        LdaAbs(cpu, 0x87b4, LIVE_PLAYER);
                        GUEST_CALL(JslBody(cpu, 0x87b7, HudEventHurt));
                    }
                }
                return Rtl(cpu, 0x87bb);
            }
        }
    }
    StzAbs(cpu, 0x87bc, HIT_EFFECT_OBJECT);
    LdxAbs(cpu, 0x87bf, LIVE_PLAYER);
    StzAbsX(cpu, 0x87c2, PLAYER_AT_KRACKO);
    return JumpOut(cpu, 0x87c5, AT(KdcHleBallLanding));
}

/* $82:87C9. Carry set inside the cloud's octagon, by four diagonal lines. */
static RecompReturn CloudOutlineTest(CpuState *cpu) {
    enum { LINE_Y = 0xb2 };
    LdaAbs(cpu, 0x87c9, X_FRACTION);
    Sec(cpu, 0x87cc);
    SbcImm(cpu, 0x87cd, 0x6000);
    StaDp(cpu, 0x87d0, LINE_Y);
    LdaImm(cpu, 0x87d2, 1);
    SbcImm(cpu, 0x87d5, 0);
    StaDp(cpu, 0x87d8, LINE_Y + 2);
    LdaImm(cpu, 0x87da, 1);
    CmpDp(cpu, 0x87dd, LINE_Y + 2);
    if (!Bne(cpu, 0x87df)) {
        LdaAbs(cpu, 0x87e1, Y_FRACTION);
        CmpDp(cpu, 0x87e4, LINE_Y);
    }
    if (!Bcc(cpu, 0x87e6)) {
        LdaImm(cpu, 0x87e8, 0xa000);
        Sec(cpu, 0x87eb);
        SbcAbs(cpu, 0x87ec, X_FRACTION);
        StaDp(cpu, 0x87ef, LINE_Y);
        LdaImm(cpu, 0x87f1, 1);
        SbcImm(cpu, 0x87f4, 0);
        StaDp(cpu, 0x87f7, LINE_Y + 2);
        LdaImm(cpu, 0x87f9, 0);
        CmpDp(cpu, 0x87fc, LINE_Y + 2);
        if (!Bne(cpu, 0x87fe)) {
            LdaAbs(cpu, 0x8800, Y_FRACTION);
            CmpDp(cpu, 0x8803, LINE_Y);
        }
        if (!Bcs(cpu, 0x8805)) {
            LdaAbs(cpu, 0x8807, X_FRACTION);
            Clc(cpu, 0x880a);
            AdcImm(cpu, 0x880b, 0x6000);
            StaDp(cpu, 0x880e, LINE_Y);
            LdaImm(cpu, 0x8810, 0);
            AdcImm(cpu, 0x8813, 0);
            StaDp(cpu, 0x8816, LINE_Y + 2);
            LdaImm(cpu, 0x8818, 0);
            CmpDp(cpu, 0x881b, LINE_Y + 2);
            if (!Bne(cpu, 0x881d)) {
                LdaAbs(cpu, 0x881f, Y_FRACTION);
                CmpDp(cpu, 0x8822, LINE_Y);
            }
            if (!Bcs(cpu, 0x8824)) {
                LdaImm(cpu, 0x8826, 0x6000);
                Sec(cpu, 0x8829);
                SbcAbs(cpu, 0x882a, X_FRACTION);
                StaDp(cpu, 0x882d, LINE_Y);
                LdaImm(cpu, 0x882f, 0);
                SbcImm(cpu, 0x8832, 0);
                IncA(cpu, 0x8835);
                StaDp(cpu, 0x8836, LINE_Y + 2);
                LdaImm(cpu, 0x8838, 1);
                CmpDp(cpu, 0x883b, LINE_Y + 2);
                if (!Bne(cpu, 0x883d)) {
                    LdaAbs(cpu, 0x883f, Y_FRACTION);
                    CmpDp(cpu, 0x8842, LINE_Y);
                }
                if (!Bcc(cpu, 0x8844)) {
                    Sec(cpu, 0x8846);
                    return Rts(cpu, 0x8847);
                }
            }
        }
    }
    Clc(cpu, 0x8848);
    return Rts(cpu, 0x8849);
}

/* $82:884A. Carry set between the cloud's top and bottom. */
static RecompReturn CloudHeightTest(CpuState *cpu) {
    enum { CLOUD_BOTTOM = 0xb2, CLOUD_TOP = 0xb2 };
    LdxImm(cpu, 0x884a, 1);
    LdaAbs(cpu, 0x884d, FLOOR_FRACTION);
    Clc(cpu, 0x8850);
    AdcImm(cpu, 0x8851, 0x4800);
    StaDp(cpu, 0x8854, CLOUD_BOTTOM);
    LdaAbs(cpu, 0x8856, FLOOR_LEVEL);
    AdcImm(cpu, 0x8859, 0);
    StaDp(cpu, 0x885c, CLOUD_BOTTOM + 2);
    CmpAbs(cpu, 0x885e, Z_LEVEL);
    if (!Bne(cpu, 0x8861)) {
        LdaDp(cpu, 0x8863, CLOUD_BOTTOM);
        CmpAbs(cpu, 0x8865, Z_FRACTION);
    }
    if (!Bcs(cpu, 0x8868)) {
        LdaAbs(cpu, 0x886a, FLOOR_FRACTION);
        Clc(cpu, 0x886d);
        AdcImm(cpu, 0x886e, 0xf000);
        StaDp(cpu, 0x8871, CLOUD_TOP);
        LdaAbs(cpu, 0x8873, FLOOR_LEVEL);
        AdcImm(cpu, 0x8876, 0);
        StaDp(cpu, 0x8879, CLOUD_TOP + 2);
        CmpAbs(cpu, 0x887b, Z_LEVEL);
        if (!Bne(cpu, 0x887e)) {
            LdaDp(cpu, 0x8880, CLOUD_TOP);
            CmpAbs(cpu, 0x8882, Z_FRACTION);
        }
        if (Bcc(cpu, 0x8885)) return OutsideHeight(cpu);
        Sec(cpu, 0x8887);
        return Rtl(cpu, 0x8888);
    }
    Dex(cpu, 0x8889);
    return OutsideHeight(cpu);
}

/* $82:888A */
static RecompReturn OutsideHeight(CpuState *cpu) {
    Clc(cpu, 0x888a);
    return Rtl(cpu, 0x888b);
}

/* $82:888C. Which side the ball came from: 0 top or bottom, 1-4 the four diagonals. */
static RecompReturn CloudSide(CpuState *cpu) {
    LdaAbs(cpu, 0x888c, X_FRACTION);
    Pha(cpu, 0x888f);
    LdaAbs(cpu, 0x8890, Y_FRACTION);
    Pha(cpu, 0x8893);
    LdaAbs(cpu, 0x8894, OLD_X_FRACTION);
    StaAbs(cpu, 0x8897, X_FRACTION);
    LdaAbs(cpu, 0x889a, OLD_Y_FRACTION);
    StaAbs(cpu, 0x889d, Y_FRACTION);
    GUEST_CALL(JsrBody(cpu, 0x88a0, CloudOutlineTest));
    if (!Bcc(cpu, 0x88a3)) {
        Pla(cpu, 0x88a5);
        StaAbs(cpu, 0x88a6, Y_FRACTION);
        Pla(cpu, 0x88a9);
        StaAbs(cpu, 0x88aa, X_FRACTION);
        LdaImm(cpu, 0x88ad, 0);
        return Rts(cpu, 0x88b0);
    }
    Pla(cpu, 0x88b1);
    StaAbs(cpu, 0x88b2, Y_FRACTION);
    Pla(cpu, 0x88b5);
    StaAbs(cpu, 0x88b6, X_FRACTION);
    LdaAbs(cpu, 0x88b9, X_FRACTION);
    CmpImm(cpu, 0x88bc, 0x6000);
    if (!Bcs(cpu, 0x88bf)) {
        LdaAbs(cpu, 0x88c1, Y_FRACTION);
        CmpImm(cpu, 0x88c4, 0x6000);
        if (!Bcs(cpu, 0x88c7)) {
            LdaImm(cpu, 0x88c9, 4);
            return Rts(cpu, 0x88cc);
        }
    }
    LdaAbs(cpu, 0x88cd, X_FRACTION);
    CmpImm(cpu, 0x88d0, 0xa000);
    if (!Bcc(cpu, 0x88d3)) {
        LdaAbs(cpu, 0x88d5, Y_FRACTION);
        CmpImm(cpu, 0x88d8, 0xa000);
        if (!Bcc(cpu, 0x88db)) {
            LdaImm(cpu, 0x88dd, 2);
            return Rts(cpu, 0x88e0);
        }
    }
    LdaAbs(cpu, 0x88e1, ORIENTATION);
    CmpImm(cpu, 0x88e4, 2);
    if (!Bcc(cpu, 0x88e7)) {
        LdaImm(cpu, 0x88e9, 3);
        return Rts(cpu, 0x88ec);
    }
    LdaImm(cpu, 0x88ed, 1);
    return Rts(cpu, 0x88f0);
}

/* $82:88F1 */
static RecompReturn CloudReflect(CpuState *cpu) {
    LdxAbs(cpu, 0x88f1, ACTIVE_EFFECT);
    CpxImm(cpu, 0x88f4, WHEEL);
    if (!Beq(cpu, 0x88f7)) {
        IncAbs(cpu, 0x88f9, SPECIAL_FLOOR_EVENT);
    }
    StzAbs(cpu, 0x88fc, SPINNING);
    StzAbs(cpu, 0x88ff, SPIN_Y);
    StzAbs(cpu, 0x8902, SPIN_X);
    CmpImm(cpu, 0x8905, 5);
    if (Bcs(cpu, 0x8908)) return GuestResumeOriginal(cpu, 0x8908);  /* hangs */
    AslA(cpu, 0x890a);
    Tax(cpu, 0x890b);
    switch (JmpTableX(cpu, 0x890c, CLOUD_SIDE_CASES)) {
    case 0x8919: return CloudReflectVertical(cpu);
    case 0x8944: return CloudReflect45(cpu);
    default: return CloudReflect135(cpu);
    }
}

/* $82:8919 */
static RecompReturn CloudReflectVertical(CpuState *cpu) {
    LdaAbs(cpu, 0x8919, VELOCITY_Z);
    NegateA(cpu, 0x891c);
    LdxImm(cpu, 0x8920, 0x0300);
    GUEST_CALL(JslGuest(cpu, 0x8923, AT(KdcHleObstaclePairMinimum)));
    StaAbs(cpu, 0x8927, VELOCITY_Z);
    LdaImm(cpu, 0x892a, 0x0800);
    LdxAbs(cpu, 0x892d, VELOCITY_X);
    LdyAbs(cpu, 0x8930, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0x8933, AT(KdcHleObstacleMinimumSpeed)));
    StxAbs(cpu, 0x8937, VELOCITY_X);
    StyAbs(cpu, 0x893a, VELOCITY_Y);
    LdaImm(cpu, 0x893d, 0x007c);
    StaAbs(cpu, 0x8940, CONTACT_SOUND);
    return Rts(cpu, 0x8943);
}

/* $82:8944 */
static RecompReturn CloudReflect45(CpuState *cpu) {
    LdaImm(cpu, 0x8944, 0x002d);
    Bra(cpu, 0x8947);
    return CloudReflectHorizontal(cpu);
}

/* $82:8949 */
static RecompReturn CloudReflect135(CpuState *cpu) {
    LdaImm(cpu, 0x8949, 0x0087);
    return CloudReflectHorizontal(cpu);
}

/* $82:894C */
static RecompReturn CloudReflectHorizontal(CpuState *cpu) {
    LdxAbs(cpu, 0x894c, VELOCITY_X);
    LdyAbs(cpu, 0x894f, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0x8952, AT(KdcHleObstacleMirrorInLine)));
    StxAbs(cpu, 0x8956, VELOCITY_X);
    StyAbs(cpu, 0x8959, VELOCITY_Y);
    LdaImm(cpu, 0x895c, 0x007c);
    StaAbs(cpu, 0x895f, CONTACT_SOUND);
    return Rts(cpu, 0x8962);
}

/* ---- Foes, stars and the cup scene ------------------------------------------------- */

/* $82:8963. Ghosts, pumpkins and UFOs hovering high ($4D-$52) are out of reach of a
 * rolling ball. */
static RecompReturn FoeRollPast(CpuState *cpu) {
    return JumpOut(cpu, 0x8963, AT(KdcHleBallRoll));
}

/* $82:8967. Kinds $40-$52 and $57: collect the foe or star once per visit. */
static RecompReturn FoeTouch(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x8967, FoeTouchTest));
    if (!Beq(cpu, 0x896a)) {
        LdxAbs(cpu, 0x896c, LIVE_PLAYER);
        LdaAbsX(cpu, 0x896f, PLAYER_ON_FLOOR);
        if (!Bne(cpu, 0x8972)) {
            IncAbsX(cpu, 0x8974, PLAYER_ON_FLOOR);
            GUEST_CALL(JsrBody(cpu, 0x8977, FoeCollect));
            return FoeTouchCollected(cpu);
        }
    }
    LdaAbs(cpu, 0x8983, AIRBORNE);
    if (!Beq(cpu, 0x8986)) {
        return JumpOut(cpu, 0x8988, AT(KdcHleBallLanding));
    }
    return JumpOut(cpu, 0x898c, AT(KdcHleBallRoll));
}

/* After FoeCollect: remember it until the ball leaves the foe. */
static RecompReturn FoeTouchCollected(CpuState *cpu) {
    LdxAbs(cpu, 0x897a, LIVE_PLAYER);
    LdaImm(cpu, 0x897d, 1);
    StaAbsX(cpu, 0x8980, PLAYER_TOOK_FOE);
    LdaAbs(cpu, 0x8983, AIRBORNE);
    if (!Beq(cpu, 0x8986)) {
        return JumpOut(cpu, 0x8988, AT(KdcHleBallLanding));
    }
    return JumpOut(cpu, 0x898c, AT(KdcHleBallRoll));
}

/* $82:8990. Nonzero while the ball is in the middle half of the cell and, in the air,
 * within reach of the foe's height. */
static RecompReturn FoeTouchTest(CpuState *cpu) {
    LdaAbs(cpu, 0x8990, X_FRACTION);
    CmpImm(cpu, 0x8993, 0x4000);
    if (!Bcc(cpu, 0x8996)) {
        CmpImm(cpu, 0x8998, 0xc000);
        if (!Bcs(cpu, 0x899b)) {
            LdaAbs(cpu, 0x899d, Y_FRACTION);
            CmpImm(cpu, 0x89a0, 0x4000);
            if (!Bcc(cpu, 0x89a3)) {
                CmpImm(cpu, 0x89a5, 0xc000);
                if (Bcc(cpu, 0x89a8)) return FoeHeightTest(cpu);
            }
        }
    }
    JmpAbs(cpu, 0x89aa);
    return FoeNotTouched(cpu);
}

/* $82:89AD */
static RecompReturn FoeHeightTest(CpuState *cpu) {
    /* FOE_BOTTOM starts as the floor, then holds the foe's middle, then its lower end. */
    enum { FOE_BOTTOM = 0x00, FOE_TOP = 0x04 };
    LdxAbs(cpu, 0x89ad, AIRBORNE);
    if (!Bne(cpu, 0x89b0)) {
        JmpAbs(cpu, 0x89b2);
    } else {
        LdaAbs(cpu, 0x89b5, FLOOR_FRACTION);
        StaDp(cpu, 0x89b8, FOE_BOTTOM);
        LdaAbs(cpu, 0x89ba, FLOOR_LEVEL);
        StaDp(cpu, 0x89bd, FOE_BOTTOM + 2);
        LoadCellObject(cpu, 0x89bf);
        LdaAbsX(cpu, 0x89c9, OBJECT_TASK);
        Tay(cpu, 0x89cc);
        LdaAbsY(cpu, 0x89cd, TASK_HEIGHT);
        AslA(cpu, 0x89d0);
        Tax(cpu, 0x89d1);
        LdaLongX(cpu, 0x89d2, ELEVATION_FRACTIONS);
        Clc(cpu, 0x89d6);
        AdcDp(cpu, 0x89d7, FOE_BOTTOM);
        StaDp(cpu, 0x89d9, FOE_BOTTOM);
        LdaLongX(cpu, 0x89db, ELEVATION_LEVELS);
        AdcDp(cpu, 0x89df, FOE_BOTTOM + 2);
        StaDp(cpu, 0x89e1, FOE_BOTTOM + 2);
        LdaDp(cpu, 0x89e3, FOE_BOTTOM);
        Clc(cpu, 0x89e5);
        AdcImm(cpu, 0x89e6, 0x5a82);
        StaDp(cpu, 0x89e9, FOE_TOP);
        LdaDp(cpu, 0x89eb, FOE_BOTTOM + 2);
        AdcImm(cpu, 0x89ed, 0);
        StaDp(cpu, 0x89f0, FOE_TOP + 2);
        LdaDp(cpu, 0x89f2, FOE_BOTTOM);
        Sec(cpu, 0x89f4);
        SbcImm(cpu, 0x89f5, 0x2d41);
        StaDp(cpu, 0x89f8, FOE_BOTTOM);
        LdaDp(cpu, 0x89fa, FOE_BOTTOM + 2);
        SbcImm(cpu, 0x89fc, 0);
        StaDp(cpu, 0x89ff, FOE_BOTTOM + 2);
        LdaAbs(cpu, 0x8a01, Z_LEVEL);
        CmpDp(cpu, 0x8a04, FOE_TOP + 2);
        if (!Bne(cpu, 0x8a06)) {
            LdaAbs(cpu, 0x8a08, Z_FRACTION);
            CmpDp(cpu, 0x8a0b, FOE_TOP);
        }
        if (Bcs(cpu, 0x8a0d)) return FoeNotTouched(cpu);
        LdaAbs(cpu, 0x8a0f, Z_LEVEL);
        CmpDp(cpu, 0x8a12, FOE_BOTTOM + 2);
        if (!Bne(cpu, 0x8a14)) {
            LdaAbs(cpu, 0x8a16, Z_FRACTION);
            CmpDp(cpu, 0x8a19, FOE_BOTTOM);
        }
        if (Bcc(cpu, 0x8a1b)) return FoeNotTouched(cpu);
    }
    LdaImm(cpu, 0x8a1d, 1);
    return Rts(cpu, 0x8a20);
}

/* $82:8A21 */
static RecompReturn FoeNotTouched(CpuState *cpu) {
    LdxAbs(cpu, 0x8a21, LIVE_PLAYER);
    StzAbsX(cpu, 0x8a24, PLAYER_ON_FLOOR);
    StzAbsX(cpu, 0x8a27, PLAYER_TOOK_FOE);
    LdaImm(cpu, 0x8a2a, 0);
    return Rts(cpu, 0x8a2d);
}

/* $82:8A2E. Turn the foe into this player's star, or claim the other player's star, and
 * take the foe's ability. When one foe is left it becomes the cup. */
static RecompReturn FoeCollect(CpuState *cpu) {
    LoadCellObject(cpu, 0x8a2e);
    LdaAbsX(cpu, 0x8a38, OBJECT_TASK);
    StaDp(cpu, 0x8a3b, FOE_TASK);
    Tax(cpu, 0x8a3d);
    LdaAbsX(cpu, 0x8a3e, FOE_HIT_BY);
    CmpImm(cpu, 0x8a41, NOBODY);
    if (!Beq(cpu, 0x8a44)) {
        LdaImm(cpu, 0x8a46, 0xffff);
        StaAbsX(cpu, 0x8a49, FOE_HIT);
        JmpAbs(cpu, 0x8a4c);
    } else {
        KDC_HAPTIC(cpu, KDC_HAPTIC_ENEMY_HIT);
        return FoeOfferAbility(cpu);
    }
    LdaAbs(cpu, 0x8b0f, LIVE_PLAYER_INDEX);
    if (!Bne(cpu, 0x8b12)) {
        CmpAbsX(cpu, 0x8b14, FOE_HIT_BY);
        if (Beq(cpu, 0x8b17)) return GuestResumeOriginal(cpu, 0x8b38);
        KDC_HAPTIC(cpu, KDC_HAPTIC_STAR_COLLECT);
        LdaImm(cpu, 0x8b19, 0);
        StaAbsX(cpu, 0x8b1c, FOE_HIT_BY);
        IncAbs(cpu, 0x8b1f, PLAYER_STARS);
        DecAbs(cpu, 0x8b22, PLAYER_STARS + 2);
        Bra(cpu, 0x8b25);
    } else {
        CmpAbsX(cpu, 0x8b27, FOE_HIT_BY);
        if (!Beq(cpu, 0x8b2a)) {
            KDC_HAPTIC(cpu, KDC_HAPTIC_STAR_COLLECT);
            LdaImm(cpu, 0x8b2c, 1);
            StaAbsX(cpu, 0x8b2f, FOE_HIT_BY);
            DecAbs(cpu, 0x8b32, PLAYER_STARS);
            IncAbs(cpu, 0x8b35, PLAYER_STARS + 2);
        }
    }
    return GuestResumeOriginal(cpu, 0x8b38);  /* star count */
}

/* $82:8A4F. X = the foe's task, whose first hit this is: does it have an ability to take? An
 * optional rule can go on without it (src/casual_rules.c). */
static RecompReturn FoeOfferAbility(CpuState *cpu) {
    KDC_FLOW_POINT(cpu, 0x8a4f);
    LdaAbsX(cpu, 0x8a4f, FOE_ABILITY);
    if (!Bne(cpu, 0x8a52)) {
        LdyAbs(cpu, 0x8a54, LIVE_PLAYER);
        LdaImm(cpu, 0x8a57, 0x001e);
        StaAbsY(cpu, 0x8a5a, PLAYER_ABILITY_TIMER);
        Bra(cpu, 0x8a5d);
    } else {
        CmpImm(cpu, 0x8a5f, FOE_TRANSFORMER);
        if (Bne(cpu, 0x8a62)) return FoeTakeAbility(cpu);
        GUEST_CALL(JsrBody(cpu, 0x8a64, AbilityRoulette));
        return FoeTakeAbility(cpu);
    }
    LdaImm(cpu, 0x8a8f, 0x004f);
    GUEST_CALL(JslGuest(cpu, 0x8a92, AT(KdcHleSoundEffectPlay)));
    LdxDp(cpu, 0x8a96, FOE_TASK);
    return FoeToStar(cpu);
}

/* A = the foe's ability, or what the roulette stopped at. The ball gets it. */
static RecompReturn FoeTakeAbility(CpuState *cpu) {
    StaAbs(cpu, 0x8a67, ABILITY);
    StzAbs(cpu, 0x8a6a, ABILITY_SPENT);
    LdyAbs(cpu, 0x8a6d, LIVE_PLAYER);
    StaAbsY(cpu, 0x8a70, PLAYER_ABILITY);
    Tay(cpu, 0x8a73);
    if (!Beq(cpu, 0x8a74)) {
        LdaImm(cpu, 0x8a76, 0x0050);
        GUEST_CALL(JslGuest(cpu, 0x8a79, AT(KdcHleSoundEffectPlay)));
        LdaDp(cpu, 0x8a7d, FOE_TASK);
        Pha(cpu, 0x8a7f);
        LdaImm(cpu, 0x8a80, 4);
        return GuestResumeOriginal(cpu, 0x8a83);
    }
    LdaImm(cpu, 0x8a8f, 0x004f);
    GUEST_CALL(JslGuest(cpu, 0x8a92, AT(KdcHleSoundEffectPlay)));
    LdxDp(cpu, 0x8a96, FOE_TASK);
    return FoeToStar(cpu);
}

/* Four frames later. */
static RecompReturn FoeAbilityTaken(CpuState *cpu) {
    Plx(cpu, 0x8a87);
    StxDp(cpu, 0x8a88, FOE_TASK);
    StzAbs(cpu, 0x8a8a, ABILITY_SPENT);
    Bra(cpu, 0x8a8d);
    return FoeToStar(cpu);
}

/* $82:8A98 */
static RecompReturn FoeToStar(CpuState *cpu) {
    LdaAbs(cpu, 0x8a98, LIVE_PLAYER_INDEX);
    StaAbsX(cpu, 0x8a9b, FOE_HIT_BY);
    AslA(cpu, 0x8a9e);
    Tax(cpu, 0x8a9f);
    IncAbsX(cpu, 0x8aa0, PLAYER_STARS);
    LdxDp(cpu, 0x8aa3, FOE_TASK);
    LdaImm(cpu, 0x8aa5, 0);
    StaAbsX(cpu, 0x8aa8, FOE_ABILITY);
    LdaImm(cpu, 0x8aab, 0xffff);
    StaAbsX(cpu, 0x8aae, FOE_HIT);
    GUEST_CALL(JsrBody(cpu, 0x8ab1, FoeScore));
    return GuestResumeOriginal(cpu, 0x8ab4);  /* star count */
}

/* After the star columns of the status bar are built and uploaded: was that the last foe
 * but one? Then the last one becomes the cup. */
static RecompReturn FoeStarsCounted(CpuState *cpu) {
    LdaAbs(cpu, 0x8abc, LAST_FOE_TASK);
    if (!Bpl(cpu, 0x8abf)) {
        GUEST_CALL(JsrBody(cpu, 0x8ac1, FoesLeft));
        DecA(cpu, 0x8ac4);
        if (!Bne(cpu, 0x8ac5)) {
            GUEST_CALL(JsrBody(cpu, 0x8ac7, FindLastFoe));
            GUEST_CALL(JsrBody(cpu, 0x8aca, CupAppear));
        }
    }
    return Rts(cpu, 0x8acd);
}

/* $82:8ACE */
static RecompReturn FoesLeft(CpuState *cpu) {
    enum { FOES = 0xb0 };
    LdxImm(cpu, 0x8ace, 0);
    StzDp(cpu, 0x8ad1, FOES);
    for (;;) {
        LdaAbsX(cpu, 0x8ad3, FOE_OBJECTS);
        if (Bmi(cpu, 0x8ad6)) break;
        Tay(cpu, 0x8ad8);
        LdaAbsY(cpu, 0x8ad9, OBJECT_TASK);
        Tay(cpu, 0x8adc);
        LdaAbsY(cpu, 0x8add, FOE_HIT_BY);
        CmpImm(cpu, 0x8ae0, NOBODY);
        if (!Bne(cpu, 0x8ae3)) {
            IncDp(cpu, 0x8ae5, FOES);
        }
        Inx(cpu, 0x8ae7);
        Inx(cpu, 0x8ae8);
        Bra(cpu, 0x8ae9);
    }
    LdaDp(cpu, 0x8aeb, FOES);
    return Rts(cpu, 0x8aed);
}

/* $82:8AEE. The caller has counted one, so the search ends. */
static RecompReturn FindLastFoe(CpuState *cpu) {
    LdxImm(cpu, 0x8aee, 0);
    for (;;) {
        LdaAbsX(cpu, 0x8af1, FOE_OBJECTS);
        Tay(cpu, 0x8af4);
        LdaAbsY(cpu, 0x8af5, OBJECT_TASK);
        Tay(cpu, 0x8af8);
        LdaAbsY(cpu, 0x8af9, FOE_HIT_BY);
        CmpImm(cpu, 0x8afc, NOBODY);
        if (Beq(cpu, 0x8aff)) break;
        Inx(cpu, 0x8b01);
        Inx(cpu, 0x8b02);
        Bra(cpu, 0x8b03);
    }
    StyAbs(cpu, 0x8b05, LAST_FOE_TASK);
    LdaAbsX(cpu, 0x8b08, FOE_OBJECTS);
    StaAbs(cpu, 0x8b0b, LAST_FOE_OBJECT);
    return Rts(cpu, 0x8b0e);
}

/* $82:8B41 */
static RecompReturn FoeScore(CpuState *cpu) {
    LdaAbs(cpu, 0x8b41, ROM_CHECK);
    if (!Bne(cpu, 0x8b44)) {
        LdaImm(cpu, 0x8b46, 0x005d);
        GUEST_CALL(JslGuest(cpu, 0x8b49, AT(KdcHleTaskCreate)));
        LdaDp(cpu, 0x8b4d, FOE_TASK);
        StaAbsY(cpu, 0x8b4f, SCORE_FOE);
        LdaAbs(cpu, 0x8b52, LIVE_PLAYER);
        GUEST_CALL(JslBody(cpu, 0x8b55, HudEventPlayer));
        LdxDp(cpu, 0x8b59, FOE_TASK);
    }
    return Rts(cpu, 0x8b5b);
}

/* $82:8B5C. The last foe becomes the cup: register it, change the cell's floor kind to 8
 * and show the scene. */
static RecompReturn CupAppear(CpuState *cpu) {
    IncAbs(cpu, 0x8b5c, SCENE_HOLD_A);
    IncAbs(cpu, 0x8b5f, SCENE_HOLD_B);
    LdxAbs(cpu, 0x8b62, LIVE_PLAYER);
    StzAbsX(cpu, 0x8b65, PLAYER_ON_FLOOR);
    LdaAbs(cpu, 0x8b68, CAMERA_X);
    StaAbs(cpu, 0x8b6b, SAVED_CENTER_X);
    LdaAbs(cpu, 0x8b6e, CAMERA_Y);
    StaAbs(cpu, 0x8b71, SAVED_CENTER_Y);
    LdxAbs(cpu, 0x8b74, LAST_FOE_OBJECT);
    LdaImm(cpu, 0x8b77, KIND_CUP);
    StaAbsX(cpu, 0x8b7a, OBJECT_KIND);
    LdaAbsX(cpu, 0x8b7d, OBJECT_X);
    StaAbs(cpu, 0x8b80, CUP_X_CELL);
    LdaAbsX(cpu, 0x8b83, OBJECT_Y);
    StaAbs(cpu, 0x8b86, CUP_Y_CELL);
    LdaAbsX(cpu, 0x8b89, OBJECT_Z_FRACTION);
    StaAbs(cpu, 0x8b8c, CUP_Z_FRACTION);
    LdaAbsX(cpu, 0x8b8f, OBJECT_Z_LEVEL);
    StaAbs(cpu, 0x8b92, CUP_Z_LEVEL);
    LdaImm(cpu, 0x8b95, CUP_START_X);
    StaAbs(cpu, 0x8b98, CUP_X_FRACTION);
    LdaImm(cpu, 0x8b9b, CUP_START_Y);
    StaAbs(cpu, 0x8b9e, CUP_Y_FRACTION);
    IncAbs(cpu, 0x8ba1, SCENE_HOLD_C);
    LdyAbs(cpu, 0x8ba4, LAST_FOE_OBJECT);
    LdaAbsY(cpu, 0x8ba7, OBJECT_Y);
    Xba(cpu, 0x8baa);
    OraAbs(cpu, 0x8bab, COURSE_WIDTH);
    StaLong(cpu, 0x8bae, WRMPYA);
    LdaAbsY(cpu, 0x8bb2, OBJECT_X);
    Clc(cpu, 0x8bb5);
    AdcLong(cpu, 0x8bb6, RDMPYL);
    Tax(cpu, 0x8bba);
    LdaImm(cpu, 0x8bbb, KIND_CUP);
    Sep(cpu, 0x8bbe, 0x20);
    StaAbsX(cpu, 0x8bc0, CELL_FLOOR_KINDS);
    LdaAbsX(cpu, 0x8bc3, CELL_SHAPES);
    Rep(cpu, 0x8bc6, 0x20);
    CmpImm(cpu, 0x8bc8, 6);
    if (Bcs(cpu, 0x8bcb)) return GuestResumeOriginal(cpu, 0x8bcb);  /* hangs */
    AslA(cpu, 0x8bcd);
    Tax(cpu, 0x8bce);
    LdaLongX(cpu, 0x8bcf, CUP_SHAPES);
    StaAbs(cpu, 0x8bd3, CUP_SHAPE);
    LdaImm(cpu, 0x8bd6, BACKDROP_CUP_SCENE);
    return GuestResumeOriginal(cpu, 0x8bd9);  /* BackdropDecodeStart */
}

/* Once a frame: wait until the pictures of the cup scene are decoded, then scroll there. */
static RecompReturn CupAppearDecodeWait(CpuState *cpu) {
    LdaAbs(cpu, 0x8be1, FADE_BUSY);
    if (Bne(cpu, 0x8be4)) return GuestResumeOriginal(cpu, 0x8bdd);
    GUEST_CALL(JsrBody(cpu, 0x8be6, CupSceneScroll));
    return CupAppearScrolled(cpu);
}

/* After the scrolling: load the sprite tiles of the cup scene. */
static RecompReturn CupAppearScrolled(CpuState *cpu) {
    LdaImm(cpu, 0x8be9, GRAPHICS_CUP_SCENE);
    return GuestResumeOriginal(cpu, 0x8bec);  /* GraphicsLoad */
}

/* Now the foe may fall. */
static RecompReturn CupAppearTilesLoaded(CpuState *cpu) {
    LdyAbs(cpu, 0x8bf0, LAST_FOE_TASK);
    LdaImm(cpu, 0x8bf3, 1);
    StaAbsY(cpu, 0x8bf6, FOE_CUP_STEP);
    GUEST_CALL(JsrBody(cpu, 0x8bf9, CupSceneFlash));
    return CupAppearFlashed(cpu);
}

/* After the fall: the foe opens into the cup. */
static RecompReturn CupAppearFlashed(CpuState *cpu) {
    LdxAbs(cpu, 0x8bfc, LAST_FOE_TASK);
    LdaImm(cpu, 0x8bff, 2);
    StaAbsX(cpu, 0x8c02, FOE_CUP_STEP);
    LdaAbsX(cpu, 0x8c05, FOE_HIT_BY);
    AslA(cpu, 0x8c08);
    StaAbs(cpu, 0x8c09, LAST_FOE_KIND);
    GUEST_CALL(JsrBody(cpu, 0x8c0c, CupSceneOpen));
    return CupAppearOpened(cpu);
}

/* After CupSceneOpen. */
static RecompReturn CupAppearOpened(CpuState *cpu) {
    LdaImm(cpu, 0x8c0f, TASK_CUP_GLOW);
    GUEST_CALL(JslGuest(cpu, 0x8c12, AT(KdcHleTaskCreate)));
    StyAbs(cpu, 0x8c16, CUP_SCENE_TASK);
    IncAbs(cpu, 0x8c19, CUP_SCENE_C);
    return CupSceneWait(cpu);
}

/* $82:8C1C */
static RecompReturn CupSceneWait(CpuState *cpu) {
    LdaAbs(cpu, 0x8c1c, CUP_SCENE_A);
    if (Bne(cpu, 0x8c1f)) return CupSceneReturn(cpu);
    return GuestResumeOriginal(cpu, 0x8c21);
}

/* A frame later. */
static RecompReturn CupSceneWaitAgain(CpuState *cpu) {
    Bra(cpu, 0x8c25);
    return CupSceneWait(cpu);
}

/* $82:8C27 */
static RecompReturn CupSceneReturn(CpuState *cpu) {
    LdaAbs(cpu, 0x8c27, SAVED_CENTER_Y);
    Sec(cpu, 0x8c2a);
    SbcImm(cpu, 0x8c2b, 0x0070);
    Tax(cpu, 0x8c2e);
    LdaAbs(cpu, 0x8c2f, SAVED_CENTER_X);
    Clc(cpu, 0x8c32);
    AdcImm(cpu, 0x8c33, 0x0080);
    GUEST_CALL(JslGuest(cpu, 0x8c36, AT(KdcHleCameraEase)));
    LdaAbs(cpu, 0x8c3a, CAMERA_ARRIVED);
    if (!Bne(cpu, 0x8c3d)) {
        return GuestResumeOriginal(cpu, 0x8c3f);
    }
    StzAbs(cpu, 0x8c45, SCENE_HOLD_C);
    StzAbs(cpu, 0x8c48, SCENE_HOLD_A);
    StzAbs(cpu, 0x8c4b, SCENE_HOLD_B);
    return Rts(cpu, 0x8c4e);
}

/* A frame later. */
static RecompReturn CupSceneReturnAgain(CpuState *cpu) {
    Bra(cpu, 0x8c43);
    return CupSceneReturn(cpu);
}

/* $82:8C4F. A foe above the ground leaves a trail while it falls, if it is on screen. */
static RecompReturn CupSceneFlash(CpuState *cpu) {
    LdyAbs(cpu, 0x8c4f, LAST_FOE_TASK);
    LdaAbsY(cpu, 0x8c52, TASK_HEIGHT);
    if (Bne(cpu, 0x8c55)) return CupSceneFlashStart(cpu);
    return CupSceneFlashNone(cpu);
}

/* $82:8C57 */
static RecompReturn CupSceneFlashNone(CpuState *cpu) {
    StzAbs(cpu, 0x8c57, CUP_SCENE_A);
    return Rts(cpu, 0x8c5a);
}

/* $82:8C5B */
static RecompReturn CupSceneFlashStart(CpuState *cpu) {
    LdxImm(cpu, 0x8c5b, 1);
    StxAbs(cpu, 0x8c5e, CUP_SCENE_A);
    LdxAbs(cpu, 0x8c61, LAST_FOE_TASK);
    LdaAbsX(cpu, 0x8c64, TASK_SCREEN_Y);
    Sec(cpu, 0x8c67);
    SbcAbs(cpu, 0x8c68, SCREEN_TOP);
    CmpImm(cpu, 0x8c6b, 0xffe0);
    if (!Bcs(cpu, 0x8c6e)) {
        CmpImm(cpu, 0x8c70, 0x0118);
        if (Bcs(cpu, 0x8c73)) return CupSceneFlashNone(cpu);
    }
    Tay(cpu, 0x8c75);
    LdaAbsX(cpu, 0x8c76, TASK_SCREEN_X);
    Sec(cpu, 0x8c79);
    SbcAbs(cpu, 0x8c7a, SCREEN_LEFT);
    CmpImm(cpu, 0x8c7d, 0xffd0);
    if (!Bcs(cpu, 0x8c80)) {
        CmpImm(cpu, 0x8c82, 0x0128);
        if (Bcs(cpu, 0x8c85)) return CupSceneFlashNone(cpu);
    }
    Tax(cpu, 0x8c87);
    LdaImm(cpu, 0x8c88, TASK_LAST_FOE_FALLS);
    GUEST_CALL(JslGuest(cpu, 0x8c8b, AT(KdcHleTaskCreateScreen)));
    LdxAbs(cpu, 0x8c8f, LAST_FOE_TASK);
    LdaAbsX(cpu, 0x8c92, TASK_HEIGHT);
    StaAbsY(cpu, 0x8c95, FALL_HEIGHT);
    Xba(cpu, 0x8c98);
    Sep(cpu, 0x8c99, 0x20);
    LdaImm(cpu, 0x8c9b, 0x10);
    Rep(cpu, 0x8c9d, 0x20);
    StaLong(cpu, 0x8c9f, WRMPYA);
    LdaAbsY(cpu, 0x8ca3, TASK_SCREEN_Y);
    Clc(cpu, 0x8ca6);
    AdcLong(cpu, 0x8ca7, RDMPYL);
    StaAbsY(cpu, 0x8cab, FALL_END_Y);
    LdaAbsY(cpu, 0x8cae, FALL_HEIGHT);
    Tax(cpu, 0x8cb1);
    LdaLongX(cpu, 0x8cb2, CUP_FLASH_FRAMES);
    AndImm(cpu, 0x8cb6, 0x00ff);
    StaAbsY(cpu, 0x8cb9, FALL_STEPS);
    LdaImm(cpu, 0x8cbc, 0);
    StaAbsY(cpu, 0x8cbf, FALL_FRAMES);
    LdxAbs(cpu, 0x8cc2, LAST_FOE_TASK);
    LdaImm(cpu, 0x8cc5, 0xffff);
    StaAbsX(cpu, 0x8cc8, TASK_ANIMATION);
    LdxAbs(cpu, 0x8ccb, LAST_FOE_TASK);
    LdaAbsX(cpu, 0x8cce, TASK_SPRITE_BUCKET);
    StaAbsY(cpu, 0x8cd1, TASK_SPRITE_BUCKET);
    LdaAbsY(cpu, 0x8cd4, TASK_SCREEN_Y);
    Sec(cpu, 0x8cd7);
    SbcImm(cpu, 0x8cd8, 4);
    StaAbsY(cpu, 0x8cdb, TASK_SCREEN_Y);
    return GuestResumeOriginal(cpu, 0x8cde);
}

/* Once a frame: wait until the task of the fall clears CUP_SCENE_A. */
static RecompReturn CupSceneFlashWait(CpuState *cpu) {
    LdaAbs(cpu, 0x8ce2, CUP_SCENE_A);
    if (Bne(cpu, 0x8ce5)) return GuestResumeOriginal(cpu, 0x8cde);
    return Rts(cpu, 0x8ce7);
}

/* $82:8CF0 */
static RecompReturn CupSceneOpen(CpuState *cpu) {
    StzAbs(cpu, 0x8cf0, CUP_SCENE_A);
    StzAbs(cpu, 0x8cf3, CUP_SCENE_B);
    StzAbs(cpu, 0x8cf6, CUP_SCENE_C);
    StzAbs(cpu, 0x8cf9, CUP_SCENE_D);
    LdaImm(cpu, 0x8cfc, GRAPHICS_CUP_LIGHT);
    return GuestResumeOriginal(cpu, 0x8cff);  /* GraphicsLoad */
}

/* After the tiles of the light are loaded: create the parts of the cup and its goal star. */
static RecompReturn CupSceneOpenTasks(CpuState *cpu) {
    LdaImm(cpu, 0x8d03, TASK_CUP_RIM);
    GUEST_CALL(JslGuest(cpu, 0x8d06, AT(KdcHleTaskCreateWorld)));
    LdxAbs(cpu, 0x8d0a, LAST_FOE_TASK);
    LdaAbsX(cpu, 0x8d0d, TASK_Z_FRACTION);
    StaAbsY(cpu, 0x8d10, TASK_SCREEN_X);
    LdaAbsX(cpu, 0x8d13, TASK_Z_LEVEL);
    StaAbsY(cpu, 0x8d16, TASK_SCREEN_Y);
    LdxAbs(cpu, 0x8d19, LAST_FOE_TASK);
    LdyAbsX(cpu, 0x8d1c, TASK_Z_LEVEL);
    Phy(cpu, 0x8d1f);
    LdaAbsX(cpu, 0x8d20, TASK_Z_FRACTION);
    Pha(cpu, 0x8d23);
    Tax(cpu, 0x8d24);
    LdaImm(cpu, 0x8d25, TASK_CUP_MAKER);
    GUEST_CALL(JslGuest(cpu, 0x8d28, AT(KdcHleTaskCreateWorld)));
    LdaImm(cpu, 0x8d2c, TASK_GOAL_STAR);
    GUEST_CALL(JslGuest(cpu, 0x8d2f, AT(KdcHleTaskCreateWorld)));
    StyAbs(cpu, 0x8d33, GOAL_STAR_TASK);
    Plx(cpu, 0x8d36);
    Ply(cpu, 0x8d37);
    LdaImm(cpu, 0x8d38, TASK_CUP_COVER);
    GUEST_CALL(JslGuest(cpu, 0x8d3b, AT(KdcHleTaskCreateWorld)));
    LdaImm(cpu, 0x8d3f, 0x001e);
    return GuestResumeOriginal(cpu, 0x8d42);
}

/* 30 frames later. */
static RecompReturn CupSceneOpenSound(CpuState *cpu) {
    LdaImm(cpu, 0x8d46, 0x001c);
    GUEST_CALL(JslGuest(cpu, 0x8d49, AT(KdcHleSoundEffectPlay)));
    return Rts(cpu, 0x8d4d);
}

/* $82:8D5A. Scroll to the foe unless it is well inside the screen. */
static RecompReturn CupSceneScroll(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x8d5a, CupScenePlace));
    LdxAbs(cpu, 0x8d5d, LAST_FOE_TASK);
    LdaAbsX(cpu, 0x8d60, TASK_SCREEN_X);
    Clc(cpu, 0x8d63);
    AdcImm(cpu, 0x8d64, 0x0020);
    Sec(cpu, 0x8d67);
    SbcAbs(cpu, 0x8d68, SCREEN_LEFT);
    if (!Bmi(cpu, 0x8d6b)) {
        CmpImm(cpu, 0x8d6d, 0x0010);
        if (!Bcc(cpu, 0x8d70)) {
            CmpImm(cpu, 0x8d72, 0x00c8);
            if (!Bcs(cpu, 0x8d75)) {
                LdaAbsX(cpu, 0x8d77, TASK_SCREEN_Y);
                Clc(cpu, 0x8d7a);
                AdcImm(cpu, 0x8d7b, 0xfffc);
                Sec(cpu, 0x8d7e);
                SbcAbs(cpu, 0x8d7f, SCREEN_TOP);
                if (!Bmi(cpu, 0x8d82)) {
                    CmpImm(cpu, 0x8d84, 0x0010);
                    if (!Bcc(cpu, 0x8d87)) {
                        CmpImm(cpu, 0x8d89, 0x00d4);
                        if (!Bcs(cpu, 0x8d8c)) {
                            return Rts(cpu, 0x8d8e);
                        }
                    }
                }
            }
        }
    }
    return GuestResumeOriginal(cpu, 0x8d8f);
}

/* Once a frame, until the camera is there. */
static RecompReturn CupSceneScrollStep(CpuState *cpu) {
    LdaAbs(cpu, 0x8d93, CAMERA_GOAL_X);
    LdxAbs(cpu, 0x8d96, CAMERA_GOAL_Y);
    GUEST_CALL(JslGuest(cpu, 0x8d99, AT(KdcHleCameraEase)));
    LdaAbs(cpu, 0x8d9d, CAMERA_ARRIVED);
    if (Beq(cpu, 0x8da0)) return GuestResumeOriginal(cpu, 0x8d8f);
    return Rts(cpu, 0x8da2);
}

/* $82:8DA3 */
static RecompReturn CupScenePlace(CpuState *cpu) {
    LdaAbs(cpu, 0x8da3, CUP_X_FRACTION);
    StaDp(cpu, 0x8da6, POINT_X);
    LdaAbs(cpu, 0x8da8, CUP_Y_FRACTION);
    StaDp(cpu, 0x8dab, POINT_Y);
    LdaAbs(cpu, 0x8dad, CUP_X_CELL);
    StaDp(cpu, 0x8db0, POINT_X + 2);
    LdaAbs(cpu, 0x8db2, CUP_Y_CELL);
    StaDp(cpu, 0x8db5, POINT_Y + 2);
    LdaAbs(cpu, 0x8db7, CUP_Z_FRACTION);
    StaDp(cpu, 0x8dba, POINT_Z);
    LdaAbs(cpu, 0x8dbc, CUP_Z_LEVEL);
    StaDp(cpu, 0x8dbf, POINT_Z + 2);
    GUEST_CALL(JslGuest(cpu, 0x8dc1, AT(KdcHleProjectPosition)));
    LdaAbs(cpu, 0x8dc5, WORLD_X);
    StaAbs(cpu, 0x8dc8, CAMERA_GOAL_X);
    LdaAbs(cpu, 0x8dcb, WORLD_Y);
    StaAbs(cpu, 0x8dce, CAMERA_GOAL_Y);
    return Rts(cpu, 0x8dd1);
}

/* $82:8DD2. The Transformer: abilities change every three frames until B is pressed, at
 * most 100 times. */
static RecompReturn AbilityRoulette(CpuState *cpu) {
    IncAbs(cpu, 0x8dd2, ROULETTE_RUNNING);
    Phx(cpu, 0x8dd5);
    LdaAbs(cpu, 0x8dd6, ABILITY);
    Pha(cpu, 0x8dd9);
    LdaImm(cpu, 0x8dda, 0x0064);
    return RouletteAbility(cpu);
}

/* $82:8DDD */
static RecompReturn RouletteAbility(CpuState *cpu) {
    Pha(cpu, 0x8ddd);
    LdaImm(cpu, 0x8dde, 3);
    return RouletteFrame(cpu);
}

/* $82:8DE1 */
static RecompReturn RouletteFrame(CpuState *cpu) {
    Pha(cpu, 0x8de1);
    return GuestResumeOriginal(cpu, 0x8de2);
}

/* A frame later: B stops the roulette, otherwise the ability changes when its time is up. */
static RecompReturn RouletteButtonTest(CpuState *cpu) {
    LdxAbs(cpu, 0x8de6, LIVE_PLAYER);
    LdaAbsX(cpu, 0x8de9, PAD_BUTTONS);
    AndImm(cpu, 0x8dec, 0x0080);
    if (Bne(cpu, 0x8def)) return RoulettePicked(cpu);
    Pla(cpu, 0x8df1);
    DecA(cpu, 0x8df2);
    if (Bne(cpu, 0x8df3)) return RouletteFrame(cpu);
    Bra(cpu, 0x8df5);
    return RouletteNext(cpu);
}

/* $82:8DF7 */
static RecompReturn RoulettePicked(CpuState *cpu) {
    Pla(cpu, 0x8df7);
    Pla(cpu, 0x8df8);
    Pla(cpu, 0x8df9);
    Bra(cpu, 0x8dfa);
    return RouletteDone(cpu);
}

/* $82:8DFC */
static RecompReturn RouletteNext(CpuState *cpu) {
    LdaImm(cpu, 0x8dfc, 0x0043);
    GUEST_CALL(JslGuest(cpu, 0x8dff, AT(KdcHleSoundEffectPlay)));
    LdxAbs(cpu, 0x8e03, LIVE_PLAYER);
    LdaAbs(cpu, 0x8e06, ABILITY);
    IncA(cpu, 0x8e09);
    CmpImm(cpu, 0x8e0a, ABILITY_COUNT_ALL);
    if (!Bcc(cpu, 0x8e0d)) {
        LdaImm(cpu, 0x8e0f, 0);
    }
    StaAbs(cpu, 0x8e12, ABILITY);
    StaAbsX(cpu, 0x8e15, PLAYER_ABILITY);
    Pla(cpu, 0x8e18);
    DecA(cpu, 0x8e19);
    if (Bne(cpu, 0x8e1a)) return RouletteAbility(cpu);
    Pla(cpu, 0x8e1c);
    IncA(cpu, 0x8e1d);
    CmpImm(cpu, 0x8e1e, ABILITY_COUNT_ALL);
    if (!Bcc(cpu, 0x8e21)) {
        LdaImm(cpu, 0x8e23, 0);
    }
    StaAbs(cpu, 0x8e26, ABILITY);
    StaAbsX(cpu, 0x8e29, PLAYER_ABILITY);
    return RouletteDone(cpu);
}

/* $82:8E2C */
static RecompReturn RouletteDone(CpuState *cpu) {
    LdaAbs(cpu, 0x8e2c, ABILITY);
    if (!Bne(cpu, 0x8e2f)) {
        LdaImm(cpu, 0x8e31, 0x001e);
        StaAbsX(cpu, 0x8e34, PLAYER_ABILITY_TIMER);
    }
    Plx(cpu, 0x8e37);
    StxDp(cpu, 0x8e38, FOE_TASK);
    StzAbs(cpu, 0x8e3a, ROULETTE_RUNNING);
    LdaAbs(cpu, 0x8e3d, ABILITY);
    return Rts(cpu, 0x8e40);
}

/* ---- Sand and bounce pads ---------------------------------------------------------- */

/* $82:8EFB. Kind 4. */
static RecompReturn SandLand(CpuState *cpu) {
    CompareFloorToBall(cpu, 0x8efb);
    if (!Bcc(cpu, 0x8f09)) {
        LdaAbs(cpu, 0x8f0b, ACTIVE_EFFECT);
        AslA(cpu, 0x8f0e);
        Tax(cpu, 0x8f0f);
        LdaLongX(cpu, 0x8f10, SAND_CLASS_AIR);
        GUEST_CALL(JsrBody(cpu, 0x8f14, SandApply));
        LdaImm(cpu, 0x8f17, 0);
        LdxAbs(cpu, 0x8f1a, VELOCITY_Z);
        if (!Beq(cpu, 0x8f1d)) {
            CpxImm(cpu, 0x8f1f, 0xfc00);
            if (Bcs(cpu, 0x8f22)) return JumpOut(cpu, 0x8f2c, AT(KdcHleBallLanding));
            IncA(cpu, 0x8f24);
        }
        Clc(cpu, 0x8f25);
        AdcImm(cpu, 0x8f26, 0x005f);
        StaAbs(cpu, 0x8f29, CONTACT_SOUND);
    }
    return JumpOut(cpu, 0x8f2c, AT(KdcHleBallLanding));
}

/* $82:8F30 */
static RecompReturn SandRoll(CpuState *cpu) {
    LdaAbs(cpu, 0x8f30, ACTIVE_EFFECT);
    AslA(cpu, 0x8f33);
    Tax(cpu, 0x8f34);
    LdaLongX(cpu, 0x8f35, SAND_CLASS_GROUND);
    GUEST_CALL(JsrBody(cpu, 0x8f39, SandApply));
    LdaAbs(cpu, 0x8f3c, OLD_FLOOR_KIND);
    CmpImm(cpu, 0x8f3f, KIND_SAND);
    if (!Beq(cpu, 0x8f42)) {
        LdaImm(cpu, 0x8f44, 0x0060);
        StaAbs(cpu, 0x8f47, CONTACT_SOUND);
    }
    return JumpOut(cpu, 0x8f4a, AT(KdcHleBallRoll));
}

/* $82:8F4E. A = class, from a table by ability, which picks the friction and the bounce.
 * The game loads the ability into Y to halve the friction for Tornado, but then compares
 * A, so it never does. */
static RecompReturn SandApply(CpuState *cpu) {
    Tax(cpu, 0x8f4e);
    LdaLongX(cpu, 0x8f4f, SAND_FRICTION);
    LdyAbs(cpu, 0x8f53, ACTIVE_EFFECT);
    CmpImm(cpu, 0x8f56, TORNADO);
    if (!Bne(cpu, 0x8f59)) {
        LsrA(cpu, 0x8f5b);
    }
    StaAbs(cpu, 0x8f5c, FRICTION);
    LdaLongX(cpu, 0x8f5f, SAND_BOUNCE_SPEED);
    StaAbs(cpu, 0x8f63, BOUNCE_SPEED);
    LdaLongX(cpu, 0x8f66, SAND_BOUNCE_HEIGHT);
    StaAbs(cpu, 0x8f6a, BOUNCE_HEIGHT);
    StopSpin(cpu, 0x8f6d);
    return Rts(cpu, 0x8f76);
}

/* $82:8F77. Kinds $20-$24. */
static RecompReturn BouncePadLand(CpuState *cpu) {
    CompareFloorToBall(cpu, 0x8f77);
    if (!Bcc(cpu, 0x8f85)) {
        GUEST_CALL(JsrBody(cpu, 0x8f87, BouncePadApply));
        LdaAbs(cpu, 0x8f8a, VELOCITY_Z);
        CmpImm(cpu, 0x8f8d, 0xff00);
        if (!Bcs(cpu, 0x8f90)) {
            LdaImm(cpu, 0x8f92, 0x001a);
            GUEST_CALL(JslGuest(cpu, 0x8f95, AT(KdcHleSoundEffectPlay)));
        }
    }
    return JumpOut(cpu, 0x8f99, AT(KdcHleBallLanding));
}

/* $82:8F9D */
static RecompReturn BouncePadRoll(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x8f9d, BouncePadApply));
    return JumpOut(cpu, 0x8fa0, AT(KdcHleBallRoll));
}

/* $82:8FA4 */
static RecompReturn BouncePadApply(CpuState *cpu) {
    LdaAbs(cpu, 0x8fa4, ACTIVE_EFFECT);
    CmpImm(cpu, 0x8fa7, UFO);
    if (!Beq(cpu, 0x8faa)) {
        LdaLong(cpu, 0x8fac, PAD_FRICTION);
        StaAbs(cpu, 0x8fb0, FRICTION);
        LdaAbs(cpu, 0x8fb3, FLOOR_KIND);
        CmpImm(cpu, 0x8fb6, 0x0024);
        if (!Bne(cpu, 0x8fb9)) {
            LdaLong(cpu, 0x8fbb, PAD_BOUNCE_SPEED);
            StaAbs(cpu, 0x8fbf, BOUNCE_SPEED);
            LdaLong(cpu, 0x8fc2, PAD_BOUNCE_HEIGHT);
            Bra(cpu, 0x8fc6);
        } else {
            LdaLong(cpu, 0x8fc8, SLOPE_PAD_BOUNCE_SPEED);
            StaAbs(cpu, 0x8fcc, BOUNCE_SPEED);
            LdaLong(cpu, 0x8fcf, SLOPE_PAD_BOUNCE_HEIGHT);
            LdxAbs(cpu, 0x8fd3, ACTIVE_EFFECT);
            CpxImm(cpu, 0x8fd6, WHEEL);
            if (!Bne(cpu, 0x8fd9)) {
                LdaLong(cpu, 0x8fdb, SLOPE_PAD_WHEEL_HEIGHT);
            }
        }
        StaAbs(cpu, 0x8fdf, BOUNCE_HEIGHT);
    }
    return Rts(cpu, 0x8fe2);
}

/* ---- Bumpers ----------------------------------------------------------------------- */

/* $82:8FE3. Kinds $28-$2D. */
static RecompReturn BumperRoll(CpuState *cpu) {
    GUEST_CALL(JslBody(cpu, 0x8fe3, BumperTest));
    LdaAbs(cpu, 0x8fe7, HIT_EDGE);
    if (!Bne(cpu, 0x8fea)) {
        return JumpOut(cpu, 0x8fec, AT(KdcHleBallRoll));
    }
    return Rtl(cpu, 0x8ff0);
}

/* $82:8FF1. A ball less than $2D41 above the floor touches it. */
static RecompReturn BumperFly(CpuState *cpu) {
    LdaAbs(cpu, 0x8ff1, Z_FRACTION);
    Sec(cpu, 0x8ff4);
    SbcAbs(cpu, 0x8ff5, FLOOR_FRACTION);
    Tax(cpu, 0x8ff8);
    LdaAbs(cpu, 0x8ff9, Z_LEVEL);
    SbcAbs(cpu, 0x8ffc, FLOOR_LEVEL);
    if (!Bcc(cpu, 0x8fff)) {
        if (Bne(cpu, 0x9001)) return BumperFlyOn(cpu);
        CpxImm(cpu, 0x9003, 0x2d41);
        if (Bcs(cpu, 0x9006)) return BumperFlyOn(cpu);
    }
    GUEST_CALL(JslBody(cpu, 0x9008, BumperTest));
    return BumperFlyOn(cpu);
}

/* $82:900C */
static RecompReturn BumperFlyOn(CpuState *cpu) {
    LdaAbs(cpu, 0x900c, HIT_EDGE);
    if (!Bne(cpu, 0x900f)) {
        return JumpOut(cpu, 0x9011, AT(KdcHleBallLanding));
    }
    return JumpOut(cpu, 0x9015, AT(KdcHleBallGravity));
}

/* $82:9019. A bumper is a wall through the middle of the cell, in one of six directions.
 * The ball hits it by changing sides, within the cell or from one bumper to the next that
 * continues it. */
static RecompReturn BumperTest(CpuState *cpu) {
    enum { CROSSING_WAY = 0x0c, ROW_STEP = 0xb6, SIDE_NOW = 0xb6 };
    LdaAbs(cpu, 0x9019, FLOOR_KIND);
    Sec(cpu, 0x901c);
    SbcImm(cpu, 0x901d, KIND_BUMPER);
    StaDp(cpu, 0x9020, BUMPER_HERE);
    LdaAbs(cpu, 0x9022, CELL);
    CmpAbs(cpu, 0x9025, OLD_CELL);
    if (!Beq(cpu, 0x9028)) {
        LdaAbs(cpu, 0x902a, OLD_FLOOR_KIND);
        CmpImm(cpu, 0x902d, KIND_BUMPER);
        if (Bcc(cpu, 0x9030)) return BumperMiss(cpu);
        CmpImm(cpu, 0x9032, KIND_BUMPER_END);
        if (Bcs(cpu, 0x9035)) return BumperMiss(cpu);
        Sec(cpu, 0x9037);
        SbcImm(cpu, 0x9038, KIND_BUMPER);
        StaDp(cpu, 0x903b, BUMPER_THERE);
        LdaAbs(cpu, 0x903d, Y_CELL);
        Sec(cpu, 0x9040);
        SbcAbs(cpu, 0x9041, OLD_Y_CELL);
        IncA(cpu, 0x9044);
        StaDp(cpu, 0x9045, ROW_STEP);
        AslA(cpu, 0x9047);
        Clc(cpu, 0x9048);
        AdcDp(cpu, 0x9049, ROW_STEP);
        StaDp(cpu, 0x904b, ROW_STEP);
        LdaAbs(cpu, 0x904d, X_CELL);
        Sec(cpu, 0x9050);
        SbcAbs(cpu, 0x9051, OLD_X_CELL);
        IncA(cpu, 0x9054);
        Clc(cpu, 0x9055);
        AdcDp(cpu, 0x9056, ROW_STEP);
        LsrA(cpu, 0x9058);
        if (Bcc(cpu, 0x9059)) return BumperMiss(cpu);
        StaDp(cpu, 0x905b, CROSSING_WAY);
        LdaDp(cpu, 0x905d, BUMPER_HERE);
        AslA(cpu, 0x905f);
        AslA(cpu, 0x9060);
        Clc(cpu, 0x9061);
        AdcDp(cpu, 0x9062, CROSSING_WAY);
        Tax(cpu, 0x9064);
        Sep(cpu, 0x9065, 0x20);
        LdaLongX(cpu, 0x9067, BUMPER_CONTINUES);
        if (Beq(cpu, 0x906b)) return BumperMiss(cpu);
        Rep(cpu, 0x906d, 0x20);
        LdaDp(cpu, 0x906f, CROSSING_WAY);
        AslA(cpu, 0x9071);
        AslA(cpu, 0x9072);
        Tax(cpu, 0x9073);
        Sep(cpu, 0x9074, 0x20);
        LdaDp(cpu, 0x9076, BUMPER_THERE);
        CmpLongX(cpu, 0x9078, BUMPER_NEIGHBORS);
        if (Beq(cpu, 0x907c)) return BumperCross(cpu);
        CmpLongX(cpu, 0x907e, BUMPER_NEIGHBORS + 1);
        if (Beq(cpu, 0x9082)) return BumperCross(cpu);
        CmpLongX(cpu, 0x9084, BUMPER_NEIGHBORS + 2);
        if (Beq(cpu, 0x9088)) return BumperCross(cpu);
        return BumperMiss(cpu);
    }
    LdaAbs(cpu, 0x9090, X_FRACTION);
    StaDp(cpu, 0x9093, SIDE_X);
    LdaAbs(cpu, 0x9095, Y_FRACTION);
    StaDp(cpu, 0x9098, SIDE_Y);
    LdaDp(cpu, 0x909a, BUMPER_HERE);
    GUEST_CALL(JsrBody(cpu, 0x909c, BumperSide));
    StaDp(cpu, 0x909f, SIDE_NOW);
    LdaAbs(cpu, 0x90a1, OLD_X_FRACTION);
    StaDp(cpu, 0x90a4, SIDE_X);
    LdaAbs(cpu, 0x90a6, OLD_Y_FRACTION);
    StaDp(cpu, 0x90a9, SIDE_Y);
    LdaDp(cpu, 0x90ab, BUMPER_HERE);
    GUEST_CALL(JsrBody(cpu, 0x90ad, BumperSide));
    LdxDp(cpu, 0x90b0, BUMPER_HERE);
    CmpDp(cpu, 0x90b2, SIDE_NOW);
    if (Beq(cpu, 0x90b4)) return BumperMiss(cpu);
    StaDp(cpu, 0x90b6, BALL_SIDE);
    LdaImm(cpu, 0x90b8, 1);
    StaDp(cpu, 0x90bb, HIT_OLD_CELL);
    Bra(cpu, 0x90bd);
    return BumperHit(cpu);
}

/* $82:908A */
static RecompReturn BumperMiss(CpuState *cpu) {
    StzAbs(cpu, 0x908a, LAST_BUMPER_SIDE);
    Rep(cpu, 0x908d, 0x20);
    return Rtl(cpu, 0x908f);
}

/* $82:90BF */
static RecompReturn BumperCross(CpuState *cpu) {
    enum { OLD_SIDE_BIT = 0xb6, PAIR_TABLE = 0xbc };
    Rep(cpu, 0x90bf, 0x20);
    LdaAbs(cpu, 0x90c1, OLD_X_FRACTION);
    StaDp(cpu, 0x90c4, SIDE_X);
    LdaAbs(cpu, 0x90c6, OLD_Y_FRACTION);
    StaDp(cpu, 0x90c9, SIDE_Y);
    LdaDp(cpu, 0x90cb, BUMPER_THERE);
    GUEST_CALL(JsrBody(cpu, 0x90cd, BumperSide));
    StaDp(cpu, 0x90d0, BALL_SIDE);
    AslA(cpu, 0x90d2);
    StaDp(cpu, 0x90d3, OLD_SIDE_BIT);
    LdaAbs(cpu, 0x90d5, X_FRACTION);
    StaDp(cpu, 0x90d8, SIDE_X);
    LdaAbs(cpu, 0x90da, Y_FRACTION);
    StaDp(cpu, 0x90dd, SIDE_Y);
    LdaDp(cpu, 0x90df, BUMPER_HERE);
    GUEST_CALL(JsrBody(cpu, 0x90e1, BumperSide));
    Pha(cpu, 0x90e4);
    OraDp(cpu, 0x90e5, OLD_SIDE_BIT);
    AslA(cpu, 0x90e7);
    Tax(cpu, 0x90e8);
    LdaLongX(cpu, 0x90e9, BUMPER_PAIRS);
    StaDp(cpu, 0x90ed, PAIR_TABLE);
    LdaImm(cpu, 0x90ef, 0x0082);
    StaDp(cpu, 0x90f2, PAIR_TABLE + 2);
    LdaDp(cpu, 0x90f4, BUMPER_THERE);
    AslA(cpu, 0x90f6);
    AdcDp(cpu, 0x90f7, BUMPER_THERE);
    AslA(cpu, 0x90f9);
    AdcDp(cpu, 0x90fa, BUMPER_HERE);
    Tay(cpu, 0x90fc);
    LdaDpLongY(cpu, 0x90fd, PAIR_TABLE);
    AndImm(cpu, 0x90ff, 0x00ff);
    if (Beq(cpu, 0x9102)) return BumperSideChanged(cpu);
    CmpAbs(cpu, 0x9104, LAST_BUMPER_SIDE);
    if (Bne(cpu, 0x9107)) return BumperSideChanged(cpu);
    EorImm(cpu, 0x9109, 3);
    Bra(cpu, 0x910c);
    return BumperCrossed(cpu);
}

/* $82:910E */
static RecompReturn BumperSideChanged(CpuState *cpu) {
    StaAbs(cpu, 0x910e, LAST_BUMPER_SIDE);
    return BumperCrossed(cpu);
}

/* $82:9111 */
static RecompReturn BumperCrossed(CpuState *cpu) {
    Ply(cpu, 0x9111);
    CmpImm(cpu, 0x9112, 3);
    if (Bcs(cpu, 0x9115)) return GuestResumeOriginal(cpu, 0x9115);  /* hangs */
    AslA(cpu, 0x9117);
    Tax(cpu, 0x9118);
    switch (JmpTableX(cpu, 0x9119, BUMPER_CROSS_CASES)) {
    case 0x908a: return BumperMiss(cpu);
    case 0x9122: return BumperHitHere(cpu);
    default: return BumperHitThere(cpu);
    }
}

/* $82:9122 */
static RecompReturn BumperHitHere(CpuState *cpu) {
    LdxDp(cpu, 0x9122, BUMPER_HERE);
    StzDp(cpu, 0x9124, HIT_OLD_CELL);
    Bra(cpu, 0x9126);
    return BumperHit(cpu);
}

/* $82:9128 */
static RecompReturn BumperHitThere(CpuState *cpu) {
    StyDp(cpu, 0x9128, BALL_SIDE);
    LdxDp(cpu, 0x912a, BUMPER_THERE);
    LdaImm(cpu, 0x912c, 1);
    StaDp(cpu, 0x912f, HIT_OLD_CELL);
    return BumperHit(cpu);
}

/* $82:9131 */
static RecompReturn BumperHit(CpuState *cpu) {
    StxDp(cpu, 0x9131, BUMPER_HIT);
    Txa(cpu, 0x9133);
    CmpImm(cpu, 0x9134, 6);
    if (Bcs(cpu, 0x9137)) return GuestResumeOriginal(cpu, 0x9137);  /* hangs */
    AslA(cpu, 0x9139);
    Tax(cpu, 0x913a);
    switch (JmpTableX(cpu, 0x913b, BUMPER_HIT_CASES)) {
    case 0x914a: return BumperMirrorX(cpu);
    case 0x9156: return BumperMirrorY(cpu);
    case 0x9162: return BumperMirrorDown(cpu);
    default: return BumperMirrorUp(cpu);
    }
}

/* $82:914A */
static RecompReturn BumperMirrorX(CpuState *cpu) {
    LdaAbs(cpu, 0x914a, VELOCITY_X);
    NegateA(cpu, 0x914d);
    StaAbs(cpu, 0x9151, VELOCITY_X);
    Bra(cpu, 0x9154);
    return BumperBounced(cpu);
}

/* $82:9156 */
static RecompReturn BumperMirrorY(CpuState *cpu) {
    LdaAbs(cpu, 0x9156, VELOCITY_Y);
    NegateA(cpu, 0x9159);
    StaAbs(cpu, 0x915d, VELOCITY_Y);
    Bra(cpu, 0x9160);
    return BumperBounced(cpu);
}

/* $82:9162 */
static RecompReturn BumperMirrorDown(CpuState *cpu) {
    LdaAbs(cpu, 0x9162, VELOCITY_X);
    NegateA(cpu, 0x9165);
    Tax(cpu, 0x9169);
    LdaAbs(cpu, 0x916a, VELOCITY_Y);
    NegateA(cpu, 0x916d);
    StaAbs(cpu, 0x9171, VELOCITY_X);
    StxAbs(cpu, 0x9174, VELOCITY_Y);
    Bra(cpu, 0x9177);
    return BumperBounced(cpu);
}

/* $82:9179 */
static RecompReturn BumperMirrorUp(CpuState *cpu) {
    LdaAbs(cpu, 0x9179, VELOCITY_X);
    LdxAbs(cpu, 0x917c, VELOCITY_Y);
    StxAbs(cpu, 0x917f, VELOCITY_X);
    StaAbs(cpu, 0x9182, VELOCITY_Y);
    return BumperBounced(cpu);
}

/* $82:9185 */
static RecompReturn BumperBounced(CpuState *cpu) {
    IncAbs(cpu, 0x9185, HIT_EDGE);
    LdaAbs(cpu, 0x9188, SHOT_STARTED);
    if (!Bne(cpu, 0x918b)) {
        GUEST_CALL(JslGuest(cpu, 0x918d, AT(KdcHleBallStateRestore)));
        GUEST_CALL(JslGuest(cpu, 0x9191, AT(KdcHleBallHeadingUpdate)));
        return Rtl(cpu, 0x9195);
    }
    KDC_HAPTIC(cpu, KDC_HAPTIC_BUMPER_BOUNCE);
    StzDp(cpu, 0x9196, POINT_X);
    StzDp(cpu, 0x9198, POINT_Y);
    LdxAbs(cpu, 0x919a, FLOOR_FRACTION);
    StxDp(cpu, 0x919d, POINT_Z);
    LdxAbs(cpu, 0x919f, FLOOR_LEVEL);
    StxDp(cpu, 0x91a2, POINT_Z + 2);
    LdaDp(cpu, 0x91a4, HIT_OLD_CELL);
    if (!Bne(cpu, 0x91a6)) {
        LdxAbs(cpu, 0x91a8, X_CELL);
        LdyAbs(cpu, 0x91ab, Y_CELL);
        Bra(cpu, 0x91ae);
    } else {
        LdxAbs(cpu, 0x91b0, OLD_X_CELL);
        LdyAbs(cpu, 0x91b3, OLD_Y_CELL);
    }
    StxDp(cpu, 0x91b6, POINT_X + 2);
    StyDp(cpu, 0x91b8, POINT_Y + 2);
    GUEST_CALL(JslGuest(cpu, 0x91ba, AT(KdcHleProjectPosition)));
    LdxAbs(cpu, 0x91be, WORLD_X);
    LdyAbs(cpu, 0x91c1, WORLD_Y);
    LdaImm(cpu, 0x91c4, TASK_HIT_MARK);
    GUEST_CALL(JslGuest(cpu, 0x91c7, AT(KdcHleTaskCreateWorldFlipped)));
    LdaDp(cpu, 0x91cb, BUMPER_HIT);
    StaAbsY(cpu, 0x91cd, HIT_MARK_BUMPER);
    AslA(cpu, 0x91d0);
    Tax(cpu, 0x91d1);
    LdaDp(cpu, 0x91d2, BALL_SIDE);
    if (!Beq(cpu, 0x91d4)) {
        Inx(cpu, 0x91d6);
    }
    LdaLongX(cpu, 0x91d7, BUMPER_PRIORITIES);
    AndImm(cpu, 0x91db, 0x00ff);
    if (!Bne(cpu, 0x91de)) {
        LdaAbs(cpu, 0x91e0, BALL_PRIORITY);
    }
    StaAbsY(cpu, 0x91e3, TASK_SPRITE_BUCKET);
    LdaImm(cpu, 0x91e6, 7);
    GUEST_CALL(JslGuest(cpu, 0x91e9, AT(KdcHleSoundEffectPlay)));
    GUEST_CALL(JslGuest(cpu, 0x91ed, AT(KdcHleObstaclePositionRestore)));
    GUEST_CALL(JslGuest(cpu, 0x91f1, AT(KdcHleBallTerrainRestore)));
    return Rtl(cpu, 0x91f5);
}

/* $82:92C2. Which side of bumper A the point (SIDE_X, SIDE_Y) is on. */
static RecompReturn BumperSide(CpuState *cpu) {
    StzDp(cpu, 0x92c2, SIDE_X + 2);
    StzDp(cpu, 0x92c4, SIDE_Y + 2);
    CmpImm(cpu, 0x92c6, 6);
    if (Bcs(cpu, 0x92c9)) return GuestResumeOriginal(cpu, 0x92c9);  /* hangs */
    AslA(cpu, 0x92cb);
    Tax(cpu, 0x92cc);
    switch (JmpTableX(cpu, 0x92cd, BUMPER_SIDE_CASES)) {
    case 0x92dc: return SideOfX(cpu);
    case 0x92e4: return SideOfY(cpu);
    case 0x92ec: return SideOfSum(cpu);
    case 0x92f8: return SideOfDifference(cpu);
    case 0x930e: return SideOfSumHigh(cpu);
    default: return SideOfDifferenceLow(cpu);
    }
}

/* $82:92DC */
static RecompReturn SideOfX(CpuState *cpu) {
    LdaDp(cpu, 0x92dc, SIDE_X);
    Sec(cpu, 0x92de);
    SbcImm(cpu, 0x92df, 0x8000);
    Bra(cpu, 0x92e2);
    return SideOfSign(cpu);
}

/* $82:92E4 */
static RecompReturn SideOfY(CpuState *cpu) {
    LdaDp(cpu, 0x92e4, SIDE_Y);
    Sec(cpu, 0x92e6);
    SbcImm(cpu, 0x92e7, 0x8000);
    Bra(cpu, 0x92ea);
    return SideOfSign(cpu);
}

/* $82:92EC */
static RecompReturn SideOfSum(CpuState *cpu) {
    LdaDp(cpu, 0x92ec, SIDE_X);
    Clc(cpu, 0x92ee);
    AdcDp(cpu, 0x92ef, SIDE_Y);
    Tax(cpu, 0x92f1);
    LdaDp(cpu, 0x92f2, SIDE_X + 2);
    AdcDp(cpu, 0x92f4, SIDE_Y + 2);
    Bra(cpu, 0x92f6);
    return SideOfHalf(cpu);
}

/* $82:92F8 */
static RecompReturn SideOfDifference(CpuState *cpu) {
    LdaDp(cpu, 0x92f8, SIDE_Y);
    Sec(cpu, 0x92fa);
    SbcDp(cpu, 0x92fb, SIDE_X);
    Tax(cpu, 0x92fd);
    LdaDp(cpu, 0x92fe, SIDE_Y + 2);
    SbcDp(cpu, 0x9300, SIDE_X + 2);
    return SideOfHalf(cpu);
}

/* $82:9302 */
static RecompReturn SideOfHalf(CpuState *cpu) {
    Tay(cpu, 0x9302);
    Txa(cpu, 0x9303);
    Sec(cpu, 0x9304);
    SbcImm(cpu, 0x9305, 0x8000);
    Tya(cpu, 0x9308);
    SbcImm(cpu, 0x9309, 0);
    Bra(cpu, 0x930c);
    return SideOfSign(cpu);
}

/* $82:930E */
static RecompReturn SideOfSumHigh(CpuState *cpu) {
    LdaDp(cpu, 0x930e, SIDE_X);
    Clc(cpu, 0x9310);
    AdcDp(cpu, 0x9311, SIDE_Y);
    Tax(cpu, 0x9313);
    LdaDp(cpu, 0x9314, SIDE_X + 2);
    AdcDp(cpu, 0x9316, SIDE_Y + 2);
    Tay(cpu, 0x9318);
    Txa(cpu, 0x9319);
    Sec(cpu, 0x931a);
    SbcImm(cpu, 0x931b, 0x8000);
    Tya(cpu, 0x931e);
    SbcImm(cpu, 0x931f, 1);
    Bra(cpu, 0x9322);
    return SideOfSign(cpu);
}

/* $82:9324 */
static RecompReturn SideOfDifferenceLow(CpuState *cpu) {
    LdaDp(cpu, 0x9324, SIDE_Y);
    Sec(cpu, 0x9326);
    SbcDp(cpu, 0x9327, SIDE_X);
    Tax(cpu, 0x9329);
    LdaDp(cpu, 0x932a, SIDE_Y + 2);
    SbcDp(cpu, 0x932c, SIDE_X + 2);
    Tay(cpu, 0x932e);
    Txa(cpu, 0x932f);
    Clc(cpu, 0x9330);
    AdcImm(cpu, 0x9331, 0x8000);
    Tya(cpu, 0x9334);
    AdcImm(cpu, 0x9335, 0);
    return SideOfSign(cpu);
}

/* $82:9338 */
static RecompReturn SideOfSign(CpuState *cpu) {
    if (!Bpl(cpu, 0x9338)) {
        LdaImm(cpu, 0x933a, 0);
        return Rts(cpu, 0x933d);
    }
    LdaImm(cpu, 0x933e, 1);
    return Rts(cpu, 0x9341);
}

/* ---- Air vents --------------------------------------------------------------------- */

/* $82:9342. Kind $1C, an air vent along Y. */
static RecompReturn VentXFly(CpuState *cpu) {
    LdaAbs(cpu, 0x9342, ACTIVE_EFFECT);
    AslA(cpu, 0x9345);
    Tax(cpu, 0x9346);
    LdaLongX(cpu, 0x9347, VENT_LIFT_AIR);
    if (!Beq(cpu, 0x934b)) {
        StaDp(cpu, 0x934d, VENT_LIFT);
        GUEST_CALL(JsrBody(cpu, 0x934f, VentXBlow));
    }
    return JumpOut(cpu, 0x9352, AT(KdcHleBallLanding));
}

/* $82:9356 */
static RecompReturn VentXRoll(CpuState *cpu) {
    LdaAbs(cpu, 0x9356, ACTIVE_EFFECT);
    AslA(cpu, 0x9359);
    Tax(cpu, 0x935a);
    LdaLongX(cpu, 0x935b, VENT_LIFT_GROUND);
    if (!Beq(cpu, 0x935f)) {
        StaDp(cpu, 0x9361, VENT_LIFT);
        GUEST_CALL(JsrBody(cpu, 0x9363, VentXBlow));
    }
    return JumpOut(cpu, 0x9366, AT(KdcHleBallRoll));
}

/* $82:936A */
static RecompReturn VentXBlow(CpuState *cpu) {
    if (WithinCell(cpu, 0x936a, 0x5800, 0x9fff, 0x0800, 0xffff)) {
        JmpAbs(cpu, 0x9384);
        return VentBlow(cpu);
    }
    LdxAbs(cpu, 0x9387, LIVE_PLAYER);
    StzAbsX(cpu, 0x938a, PLAYER_IN_VENT);
    return Rts(cpu, 0x938d);
}

/* $82:938E. Kind $1D, an air vent along X. */
static RecompReturn VentYFly(CpuState *cpu) {
    LdaAbs(cpu, 0x938e, ACTIVE_EFFECT);
    AslA(cpu, 0x9391);
    Tax(cpu, 0x9392);
    LdaLongX(cpu, 0x9393, VENT_LIFT_AIR);
    if (!Beq(cpu, 0x9397)) {
        StaDp(cpu, 0x9399, VENT_LIFT);
        GUEST_CALL(JsrBody(cpu, 0x939b, VentYBlow));
    }
    return JumpOut(cpu, 0x939e, AT(KdcHleBallLanding));
}

/* $82:93A2 */
static RecompReturn VentYRoll(CpuState *cpu) {
    LdaAbs(cpu, 0x93a2, ACTIVE_EFFECT);
    AslA(cpu, 0x93a5);
    Tax(cpu, 0x93a6);
    LdaLongX(cpu, 0x93a7, VENT_LIFT_GROUND);
    if (!Beq(cpu, 0x93ab)) {
        StaDp(cpu, 0x93ad, VENT_LIFT);
        GUEST_CALL(JsrBody(cpu, 0x93af, VentYBlow));
    }
    return JumpOut(cpu, 0x93b2, AT(KdcHleBallRoll));
}

/* $82:93B6 */
static RecompReturn VentYBlow(CpuState *cpu) {
    if (WithinCell(cpu, 0x93b6, 0x0800, 0xffff, 0x5800, 0xa000)) {
        JmpAbs(cpu, 0x93d0);
        return VentBlow(cpu);
    }
    LdxAbs(cpu, 0x93d3, LIVE_PLAYER);
    StzAbsX(cpu, 0x93d6, PLAYER_IN_VENT);
    return Rts(cpu, 0x93d9);
}

/* $82:93DA. The lift grows with the ball's speed and shrinks with its height, to nothing
 * at $4B000/$10000 above the floor. */
static RecompReturn VentBlow(CpuState *cpu) {
    enum {
        HEIGHT_LEVEL = 0x02, HEIGHT_FRACTION = 0x04,
        BELOW_TOP = 0x06, BELOW_TOP_FRACTION = 0x08,         /* times 16 in the end */
        ABS_VELOCITY_X = 0x0a, LIFT_FACTOR = 0x0a, SPEED_UNREAD = 0x0c,
        ABS_VELOCITY_X_LATER = 0xb0,
    };
    LdxAbs(cpu, 0x93da, LIVE_PLAYER);
    LdaImm(cpu, 0x93dd, 1);
    StaAbsX(cpu, 0x93e0, PLAYER_IN_VENT);
    LdaAbs(cpu, 0x93e3, Z_FRACTION);
    Sec(cpu, 0x93e6);
    SbcAbs(cpu, 0x93e7, FLOOR_FRACTION);
    StaDp(cpu, 0x93ea, HEIGHT_FRACTION);
    LdaAbs(cpu, 0x93ec, Z_LEVEL);
    SbcAbs(cpu, 0x93ef, FLOOR_LEVEL);
    StaDp(cpu, 0x93f2, HEIGHT_LEVEL);
    LdxImm(cpu, 0x93f4, 6);
    LdaLongX(cpu, 0x93f7, ELEVATION_FRACTIONS);
    Sec(cpu, 0x93fb);
    SbcDp(cpu, 0x93fc, HEIGHT_FRACTION);
    StaDp(cpu, 0x93fe, BELOW_TOP_FRACTION);
    LdaLongX(cpu, 0x9400, ELEVATION_LEVELS);
    SbcDp(cpu, 0x9404, HEIGHT_LEVEL);
    if (!Bpl(cpu, 0x9406)) {
        JmpAbs(cpu, 0x9408);
    } else {
        StaDp(cpu, 0x940b, BELOW_TOP);
        AslDp(cpu, 0x940d, BELOW_TOP_FRACTION);
        RolDp(cpu, 0x940f, BELOW_TOP);
        AslDp(cpu, 0x9411, BELOW_TOP_FRACTION);
        RolDp(cpu, 0x9413, BELOW_TOP);
        AslDp(cpu, 0x9415, BELOW_TOP_FRACTION);
        RolDp(cpu, 0x9417, BELOW_TOP);
        AslDp(cpu, 0x9419, BELOW_TOP_FRACTION);
        RolDp(cpu, 0x941b, BELOW_TOP);
        LdaAbs(cpu, 0x941d, VELOCITY_X);
        NegateIfMinus(cpu, 0x9420);
        StaDp(cpu, 0x9426, ABS_VELOCITY_X);
        LdaAbs(cpu, 0x9428, VELOCITY_Y);
        NegateIfMinus(cpu, 0x942b);
        Clc(cpu, 0x9431);
        AdcDp(cpu, 0x9432, ABS_VELOCITY_X);
        StaDp(cpu, 0x9434, SPEED_UNREAD);
        Xba(cpu, 0x9436);
        AndImm(cpu, 0x9437, 0x00ff);
        CmpImm(cpu, 0x943a, 8);
        if (!Bcc(cpu, 0x943d)) {
            LdaImm(cpu, 0x943f, 7);
        }
        Tax(cpu, 0x9442);
        LdaLong(cpu, 0x9443, VENT_SPEED_LIFT);
        GUEST_CALL(JslGuest(cpu, 0x9447, AT(KdcHleMultiplyByByte)));
        LdaAbs(cpu, 0x944b, PRODUCT_MID);
        Clc(cpu, 0x944e);
        AdcDp(cpu, 0x944f, BELOW_TOP);
        StaDp(cpu, 0x9451, LIFT_FACTOR);
        LdaDp(cpu, 0x9453, VENT_LIFT);
        LdxDp(cpu, 0x9455, LIFT_FACTOR);
        GUEST_CALL(JslGuest(cpu, 0x9457, AT(KdcHleMultiplyByByte)));
        LdaAbs(cpu, 0x945b, PRODUCT);
        Clc(cpu, 0x945e);
        AdcAbs(cpu, 0x945f, VELOCITY_Z);
        StaAbs(cpu, 0x9462, VELOCITY_Z);
        LdaImm(cpu, 0x9465, 1);
        StaAbs(cpu, 0x9468, AIRBORNE);
        LdaAbs(cpu, 0x946b, PRODUCT);
        CmpImm(cpu, 0x946e, 0x0060);
        if (!Bcc(cpu, 0x9471)) {
            LdaAbs(cpu, 0x9473, VELOCITY_Z);
            Clc(cpu, 0x9476);
            AdcAbs(cpu, 0x9477, GRAVITY);
            if (!Bmi(cpu, 0x947a)) {
                LdxAbs(cpu, 0x947c, LIVE_PLAYER);
                LdaAbsX(cpu, 0x947f, PLAYER_VENT_EFFECT);
                if (!Bne(cpu, 0x9482)) {
                    IncAbsX(cpu, 0x9484, PLAYER_VENT_EFFECT);
                    LdaImm(cpu, 0x9487, TASK_VENT_SOUND);
                    GUEST_CALL(JslGuest(cpu, 0x948a, AT(KdcHleTaskCreate)));
                    LdaAbs(cpu, 0x948e, LIVE_PLAYER);
                    StaAbsY(cpu, 0x9491, EFFECT_PLAYER);
                }
            }
        }
        LdaAbs(cpu, 0x9494, VELOCITY_X);
        NegateIfMinus(cpu, 0x9497);
        StaDp(cpu, 0x949d, ABS_VELOCITY_X_LATER);
        LdaAbs(cpu, 0x949f, VELOCITY_Y);
        NegateIfMinus(cpu, 0x94a2);
        Clc(cpu, 0x94a8);
        AdcDp(cpu, 0x94a9, ABS_VELOCITY_X_LATER);
        CmpImm(cpu, 0x94ab, 0x0140);
        if (!Bcs(cpu, 0x94ae)) {
            LdaAbs(cpu, 0x94b0, HEADING);
            GUEST_CALL(JslGuest(cpu, 0x94b3, AT(KdcHleCosine)));
            LdxImm(cpu, 0x94b7, 0x01c0);
            GUEST_CALL(JslGuest(cpu, 0x94ba, AT(KdcHleBallFixedMultiply)));
            StaAbs(cpu, 0x94be, VELOCITY_X);
            LdaAbs(cpu, 0x94c1, HEADING);
            GUEST_CALL(JslGuest(cpu, 0x94c4, AT(KdcHleSine)));
            LdxImm(cpu, 0x94c8, 0x01c0);
            GUEST_CALL(JslGuest(cpu, 0x94cb, AT(KdcHleBallFixedMultiply)));
            StaAbs(cpu, 0x94cf, VELOCITY_Y);
        }
    }
    return Rts(cpu, 0x94d2);
}

/* ---- Whispy Woods ------------------------------------------------------------------ */

/* $82:94D3. Kind 2. The tree is three levels high; from above the ball bounces off its
 * top. */
static RecompReturn WhispyFly(CpuState *cpu) {
    enum { TREE_TOP_LEVEL = 0x00, TREE_TOP_FRACTION = 0x02 };
    LdaImm(cpu, 0x94d3, 3);
    AslA(cpu, 0x94d6);
    Tax(cpu, 0x94d7);
    LdaLongX(cpu, 0x94d8, ELEVATION_FRACTIONS);
    Clc(cpu, 0x94dc);
    AdcAbs(cpu, 0x94dd, FLOOR_FRACTION);
    StaDp(cpu, 0x94e0, TREE_TOP_FRACTION);
    LdaLongX(cpu, 0x94e2, ELEVATION_LEVELS);
    AdcAbs(cpu, 0x94e6, FLOOR_LEVEL);
    StaDp(cpu, 0x94e9, TREE_TOP_LEVEL);
    LdaDp(cpu, 0x94eb, TREE_TOP_LEVEL);
    CmpAbs(cpu, 0x94ed, Z_LEVEL);
    if (!Bne(cpu, 0x94f0)) {
        LdaDp(cpu, 0x94f2, TREE_TOP_FRACTION);
        CmpAbs(cpu, 0x94f4, Z_FRACTION);
    }
    if (Bcc(cpu, 0x94f7)) return WhispyFlyClear(cpu);
    GUEST_CALL(JsrBody(cpu, 0x94f9, WhispyInside));
    if (Bcc(cpu, 0x94fc)) return WhispyFlyClear(cpu);
    LdxAbs(cpu, 0x94fe, LIVE_PLAYER);
    LdaAbsX(cpu, 0x9501, PLAYER_ON_FLOOR);
    if (!Bne(cpu, 0x9504)) {
        GUEST_CALL(JsrBody(cpu, 0x9506, WhispyFell));
        if (Bcs(cpu, 0x9509)) return WhispyFlyClear(cpu);
        StopSpin(cpu, 0x950b);
        LdaDp(cpu, 0x9514, TREE_TOP_LEVEL);
        CmpAbs(cpu, 0x9516, OLD_Z_LEVEL);
        if (!Bne(cpu, 0x9519)) {
            LdaDp(cpu, 0x951b, TREE_TOP_FRACTION);
            CmpAbs(cpu, 0x951d, OLD_Z_FRACTION);
        }
        if (!Bcc(cpu, 0x9520)) {
            GUEST_CALL(JsrBody(cpu, 0x9522, WhispyBounce));
            Bra(cpu, 0x9525);
        } else {
            LdaAbs(cpu, 0x9527, ORIENTATION);
            Clc(cpu, 0x952a);
            AdcImm(cpu, 0x952b, 1);
            GUEST_CALL(JslGuest(cpu, 0x952e, AT(KdcHleBallSurfaceReflect)));
            LdaAbs(cpu, 0x9532, VELOCITY_X);
            LdxImm(cpu, 0x9535, 0x4a3c);
            GUEST_CALL(JslGuest(cpu, 0x9538, AT(KdcHleBallFixedMultiplyRounded)));
            StaAbs(cpu, 0x953c, VELOCITY_X);
            LdaAbs(cpu, 0x953f, VELOCITY_Y);
            LdxImm(cpu, 0x9542, 0x4a3c);
            GUEST_CALL(JslGuest(cpu, 0x9545, AT(KdcHleBallFixedMultiplyRounded)));
            StaAbs(cpu, 0x9549, VELOCITY_Y);
            LdaAbs(cpu, 0x954c, VELOCITY_Z);
            LdxImm(cpu, 0x954f, 0x4f5b);
            GUEST_CALL(JslGuest(cpu, 0x9552, AT(KdcHleBallFixedMultiplyRounded)));
            StaAbs(cpu, 0x9556, VELOCITY_Z);
            GUEST_CALL(JsrBody(cpu, 0x9559, WhispyFace));
            GUEST_CALL(JslGuest(cpu, 0x955c, AT(KdcHleObstacleImpactEffect)));
            IncAbs(cpu, 0x9560, SPECIAL_FLOOR_EVENT);
            LdxAbs(cpu, 0x9563, LIVE_PLAYER);
            IncAbsX(cpu, 0x9566, PLAYER_ON_FLOOR);
            LdaImm(cpu, 0x9569, 0x0071);
            GUEST_CALL(JslGuest(cpu, 0x956c, AT(KdcHleSoundEffectPlay)));
            Bra(cpu, 0x9570);
        }
    }
    return JumpOut(cpu, 0x9578, AT(KdcHleBallLanding));
}

/* $82:9572 */
static RecompReturn WhispyFlyClear(CpuState *cpu) {
    LdxAbs(cpu, 0x9572, LIVE_PLAYER);
    StzAbsX(cpu, 0x9575, PLAYER_ON_FLOOR);
    return JumpOut(cpu, 0x9578, AT(KdcHleBallLanding));
}

/* $82:957C */
static RecompReturn WhispyRoll(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x957c, WhispyInside));
    if (Bcc(cpu, 0x957f)) return WhispyRollClear(cpu);
    LdxAbs(cpu, 0x9581, LIVE_PLAYER);
    LdaAbsX(cpu, 0x9584, PLAYER_ON_FLOOR);
    if (!Bne(cpu, 0x9587)) {
        GUEST_CALL(JsrBody(cpu, 0x9589, WhispyFell));
        if (Bcs(cpu, 0x958c)) return WhispyRollClear(cpu);
        GUEST_CALL(JsrBody(cpu, 0x958e, WhispyBounce));
        StopSpin(cpu, 0x9591);
        Bra(cpu, 0x959a);
    }
    return JumpOut(cpu, 0x95a2, AT(KdcHleBallRoll));
}

/* $82:959C */
static RecompReturn WhispyRollClear(CpuState *cpu) {
    LdxAbs(cpu, 0x959c, LIVE_PLAYER);
    StzAbsX(cpu, 0x959f, PLAYER_ON_FLOOR);
    return JumpOut(cpu, 0x95a2, AT(KdcHleBallRoll));
}

/* $82:95A6 */
static RecompReturn WhispyBounce(CpuState *cpu) {
    LdaAbs(cpu, 0x95a6, Y_FRACTION);
    EorImm(cpu, 0x95a9, 0x8000);
    Tax(cpu, 0x95ac);
    LdaAbs(cpu, 0x95ad, X_FRACTION);
    EorImm(cpu, 0x95b0, 0x8000);
    GUEST_CALL(JslGuest(cpu, 0x95b3, AT(KdcHleDirection)));
    Sec(cpu, 0x95b7);
    SbcAbs(cpu, 0x95b8, HEADING);
    GUEST_CALL(JslGuest(cpu, 0x95bb, AT(KdcHleObstacleVelocityRotate)));
    LdaLong(cpu, 0x95bf, WHISPY_BOUNCE);
    Tax(cpu, 0x95c3);
    LdaAbs(cpu, 0x95c4, VELOCITY_X);
    GUEST_CALL(JslGuest(cpu, 0x95c7, AT(KdcHleBallFixedMultiplyRounded)));
    StaAbs(cpu, 0x95cb, VELOCITY_X);
    LdaLong(cpu, 0x95ce, WHISPY_BOUNCE);
    Tax(cpu, 0x95d2);
    LdaAbs(cpu, 0x95d3, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0x95d6, AT(KdcHleBallFixedMultiplyRounded)));
    StaAbs(cpu, 0x95da, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0x95dd, AT(KdcHleBallHeadingUpdate)));
    GUEST_CALL(JslGuest(cpu, 0x95e1, AT(KdcHleBallStateRestore)));
    GUEST_CALL(JsrBody(cpu, 0x95e5, WhispyFace));
    GUEST_CALL(JslGuest(cpu, 0x95e8, AT(KdcHleObstacleImpactEffect)));
    IncAbs(cpu, 0x95ec, SPECIAL_FLOOR_EVENT);
    LdxAbs(cpu, 0x95ef, LIVE_PLAYER);
    IncAbsX(cpu, 0x95f2, PLAYER_ON_FLOOR);
    LdaImm(cpu, 0x95f5, 0x0071);
    GUEST_CALL(JslGuest(cpu, 0x95f8, AT(KdcHleSoundEffectPlay)));
    return Rts(cpu, 0x95fc);
}

/* $82:95FD */
static RecompReturn WhispyInside(CpuState *cpu) {
    if (WithinCell(cpu, 0x95fd, 0x4000, 0xbfff, 0x4000, 0xbfff)) {
        Sec(cpu, 0x9617);
        return Rts(cpu, 0x9618);
    }
    Clc(cpu, 0x9619);
    return Rts(cpu, 0x961a);
}

/* $82:961B. Carry set if the ability in use destroyed the tree. */
static RecompReturn WhispyFell(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0x961b, AT(KdcHleObstacleSparkDestroyObject)));
    if (!Bcc(cpu, 0x961f)) {
        LdaImm(cpu, 0x9621, 0xffff);
        StaAbsY(cpu, 0x9624, TREE_ORDER);
        LdaImm(cpu, 0x9627, 0x003a);
        GUEST_CALL(JslGuest(cpu, 0x962a, AT(KdcHleSoundEffectPlay)));
    }
    return Rts(cpu, 0x962e);
}

/* $82:962F */
static RecompReturn WhispyFace(CpuState *cpu) {
    enum { TREE_TASK = 0xba };                    /* never read */
    LoadCellObject(cpu, 0x962f);
    LdaAbsX(cpu, 0x9639, OBJECT_TASK);
    StaDp(cpu, 0x963c, TREE_TASK);
    Tax(cpu, 0x963e);
    LdaAbsX(cpu, 0x963f, TREE_FACE_SHOWS);
    if (!Bne(cpu, 0x9642)) {
        LdaImm(cpu, 0x9644, 2);
        LdyAbs(cpu, 0x9647, ACTIVE_EFFECT);
        if (!Beq(cpu, 0x964a)) {
            LdaImm(cpu, 0x964c, 1);
        }
        StaAbsX(cpu, 0x964f, TREE_ORDER);
    }
    return Rts(cpu, 0x9652);
}

/* ---- Gordos ------------------------------------------------------------------------ */

/* $82:9653. Kinds $90-$97. */
static RecompReturn BobbingGordoFly(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9653, BobbingGordoTest));
    if (!Bcc(cpu, 0x9656)) {
        LdaAbs(cpu, 0x9658, GORDO_CONTACT);
        if (Bne(cpu, 0x965b)) return JumpOut(cpu, 0x9677, AT(KdcHleBallLanding));
        GUEST_CALL(JsrBody(cpu, 0x965d, GordoBounceAir));
        IncAbs(cpu, 0x9660, GORDO_CONTACT);
        LdaAbs(cpu, 0x9663, LIVE_PLAYER);
        GUEST_CALL(JslBody(cpu, 0x9666, HudEventHurt));
        GUEST_CALL(JsrBody(cpu, 0x966a, GordoHurt));
        Bra(cpu, 0x966d);
    } else {
        StzAbs(cpu, 0x966f, GORDO_CONTACT);
        LdaDp(cpu, 0x9672, AXES_NEAR);
        StaAbs(cpu, 0x9674, GORDO_MISSED_BY);
    }
    return JumpOut(cpu, 0x9677, AT(KdcHleBallLanding));
}

/* $82:9693 */
static RecompReturn BobbingGordoRoll(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9693, BobbingGordoTest));
    if (!Bcc(cpu, 0x9696)) {
        LdaAbs(cpu, 0x9698, GORDO_CONTACT);
        if (Bne(cpu, 0x969b)) return JumpOut(cpu, 0x96b6, AT(KdcHleBallRoll));
        GUEST_CALL(JsrBody(cpu, 0x969d, GordoBounceGround));
        IncAbs(cpu, 0x96a0, GORDO_CONTACT);
        LdaAbs(cpu, 0x96a3, LIVE_PLAYER);
        GUEST_CALL(JslBody(cpu, 0x96a6, HudEventHurt));
        GUEST_CALL(JsrBody(cpu, 0x96aa, GordoHurt));
        return Rtl(cpu, 0x96ad);
    }
    StzAbs(cpu, 0x96ae, GORDO_CONTACT);
    LdaDp(cpu, 0x96b1, AXES_NEAR);
    StaAbs(cpu, 0x96b3, GORDO_MISSED_BY);
    return JumpOut(cpu, 0x96b6, AT(KdcHleBallRoll));
}

/* $82:96BA */
static RecompReturn BobbingGordoTest(CpuState *cpu) {
    LdaAbs(cpu, 0x96ba, X_FRACTION);
    StaDp(cpu, 0x96bd, BALL_X);
    LdaAbs(cpu, 0x96bf, Y_FRACTION);
    StaDp(cpu, 0x96c2, BALL_Y);
    LdaAbs(cpu, 0x96c4, X_CELL);
    StaDp(cpu, 0x96c7, BALL_X + 2);
    StaDp(cpu, 0x96c9, OBSTACLE_X + 2);
    LdaAbs(cpu, 0x96cb, Y_CELL);
    StaDp(cpu, 0x96ce, BALL_Y + 2);
    StaDp(cpu, 0x96d0, OBSTACLE_Y + 2);
    LdaAbs(cpu, 0x96d2, Z_FRACTION);
    StaDp(cpu, 0x96d5, BALL_Z);
    LdaAbs(cpu, 0x96d7, Z_LEVEL);
    StaDp(cpu, 0x96da, BALL_Z + 2);
    LdaImm(cpu, 0x96dc, 0x2800);
    StaDp(cpu, 0x96df, BALL_RADIUS);
    LdaImm(cpu, 0x96e1, 0x8000);
    StaDp(cpu, 0x96e4, OBSTACLE_X);
    StaDp(cpu, 0x96e6, OBSTACLE_Y);
    LoadCellObject(cpu, 0x96e8);
    LdyAbsX(cpu, 0x96f2, OBJECT_TASK);
    LdaAbsY(cpu, 0x96f5, TASK_ANIMATION);
    AslA(cpu, 0x96f8);
    Tax(cpu, 0x96f9);
    LdaAbs(cpu, 0x96fa, FLOOR_FRACTION);
    Clc(cpu, 0x96fd);
    AdcLongX(cpu, 0x96fe, GORDO_HEIGHTS);
    StaDp(cpu, 0x9702, OBSTACLE_Z);
    LdaAbs(cpu, 0x9704, FLOOR_LEVEL);
    AdcImm(cpu, 0x9707, 0);
    StaDp(cpu, 0x970a, OBSTACLE_Z + 2);
    LdaImm(cpu, 0x970c, 0x30e0);
    StaDp(cpu, 0x970f, OBSTACLE_RADIUS);
    GUEST_CALL(JslGuest(cpu, 0x9711, AT(KdcHleObstacleSphereTest)));
    Php(cpu, 0x9715);
    LdxImm(cpu, 0x9716, 0);
    LdaDp(cpu, 0x9719, AXES_NEAR);
    CmpImm(cpu, 0x971b, 2);
    if (!Bne(cpu, 0x971e)) {
        LdxImm(cpu, 0x9720, 1);
    }
    StxAbs(cpu, 0x9723, HIT_EFFECT_OBJECT);
    Plp(cpu, 0x9726);
    return Rts(cpu, 0x9727);
}

/* $82:9728. (VX, VY) copied to (IN_X, IN_Y), scaled up to a speed of $800 or more. */
static RecompReturn AtLeastSpeed8(CpuState *cpu) {
    LdaAbs(cpu, 0x9728, VELOCITY_X);
    StaDp(cpu, 0x972b, IN_X);
    LdaAbs(cpu, 0x972d, VELOCITY_Y);
    StaDp(cpu, 0x9730, IN_Y);
    LdaAbs(cpu, 0x9732, VELOCITY_X);
    NegateIfMinus(cpu, 0x9735);
    StaDp(cpu, 0x973b, SPEED_X);
    LdaAbs(cpu, 0x973d, VELOCITY_Y);
    NegateIfMinus(cpu, 0x9740);
    StaDp(cpu, 0x9746, SPEED_Y);
    Clc(cpu, 0x9748);
    AdcDp(cpu, 0x9749, SPEED_X);
    CmpImm(cpu, 0x974b, 0x0800);
    if (!Bcs(cpu, 0x974e)) {
        CmpImm(cpu, 0x9750, 0);
        if (!Bne(cpu, 0x9753)) {
            LdaAbs(cpu, 0x9755, LAST_HEADING);
            GUEST_CALL(JslGuest(cpu, 0x9758, AT(KdcHleCosine)));
            LdxImm(cpu, 0x975c, 0x0800);
            GUEST_CALL(JslGuest(cpu, 0x975f, AT(KdcHleMultiplySigned)));
            LdaAbs(cpu, 0x9763, PRODUCT_HIGH);
            StaDp(cpu, 0x9766, IN_X);
            LdaAbs(cpu, 0x9768, LAST_HEADING);
            GUEST_CALL(JslGuest(cpu, 0x976b, AT(KdcHleSine)));
            LdxImm(cpu, 0x976f, 0x0800);
            GUEST_CALL(JslGuest(cpu, 0x9772, AT(KdcHleMultiplySigned)));
            LdaAbs(cpu, 0x9776, PRODUCT_HIGH);
            StaDp(cpu, 0x9779, IN_Y);
            Bra(cpu, 0x977b);
        } else {
            LdaDp(cpu, 0x977d, SPEED_X);
            StaDp(cpu, 0x977f, SPEED_STEP_X);
            LdaDp(cpu, 0x9781, SPEED_Y);
            StaDp(cpu, 0x9783, SPEED_STEP_Y);
            Clc(cpu, 0x9785);
            do {
                LdaDp(cpu, 0x9786, SPEED_X);
                AdcDp(cpu, 0x9788, SPEED_STEP_X);
                StaDp(cpu, 0x978a, SPEED_X);
                LdaDp(cpu, 0x978c, SPEED_Y);
                AdcDp(cpu, 0x978e, SPEED_STEP_Y);
                StaDp(cpu, 0x9790, SPEED_Y);
                AdcDp(cpu, 0x9792, SPEED_X);
                CmpImm(cpu, 0x9794, 0x0800);
            } while (Bcc(cpu, 0x9797));
            LdaDp(cpu, 0x9799, SPEED_X);
            LdxAbs(cpu, 0x979b, VELOCITY_X);
            NegateIfMinus(cpu, 0x979e);
            StaDp(cpu, 0x97a4, IN_X);
            LdaDp(cpu, 0x97a6, SPEED_Y);
            LdxAbs(cpu, 0x97a8, VELOCITY_Y);
            NegateIfMinus(cpu, 0x97ab);
            StaDp(cpu, 0x97b1, IN_Y);
        }
    }
    return Rts(cpu, 0x97b3);
}

/* $82:97B4 */
static RecompReturn GordoBounceAir(CpuState *cpu) {
    StzAbs(cpu, 0x97b4, SPINNING);
    LdaAbs(cpu, 0x97b7, VELOCITY_X);
    StaDp(cpu, 0x97ba, IN_X);
    LdaAbs(cpu, 0x97bc, VELOCITY_Y);
    StaDp(cpu, 0x97bf, IN_Y);
    LdaAbs(cpu, 0x97c1, VELOCITY_Z);
    StaDp(cpu, 0x97c4, IN_Z);
    StzDp(cpu, 0x97c6, OBJ_X);
    StzDp(cpu, 0x97c8, OBJ_Y);
    StzDp(cpu, 0x97ca, OBJ_Z);
    GUEST_CALL(JsrBody(cpu, 0x97cc, AtLeastSpeed8));
    LdaImm(cpu, 0x97cf, 1);
    StaDp(cpu, 0x97d2, MASS_A);
    StaDp(cpu, 0x97d4, MASS_B);
    GUEST_CALL(JslGuest(cpu, 0x97d6, AT(KdcHleObstacleSphereCollision)));
    LdaDp(cpu, 0x97da, OBJ_OUT_X);
    EorImm(cpu, 0x97dc, 0xffff);
    StaAbs(cpu, 0x97df, VELOCITY_X);
    LdaDp(cpu, 0x97e2, OBJ_OUT_Y);
    EorImm(cpu, 0x97e4, 0xffff);
    StaAbs(cpu, 0x97e7, VELOCITY_Y);
    LdaDp(cpu, 0x97ea, OBJ_OUT_Z);
    EorImm(cpu, 0x97ec, 0xffff);
    StaAbs(cpu, 0x97ef, VELOCITY_Z);
    LdaImm(cpu, 0x97f2, 0x0800);
    LdxAbs(cpu, 0x97f5, VELOCITY_X);
    LdyAbs(cpu, 0x97f8, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0x97fb, AT(KdcHleObstacleMinimumSpeed)));
    StxAbs(cpu, 0x97ff, VELOCITY_X);
    StyAbs(cpu, 0x9802, VELOCITY_Y);
    LdaAbs(cpu, 0x9805, VELOCITY_Z);
    LdxImm(cpu, 0x9808, 0x0300);
    GUEST_CALL(JslGuest(cpu, 0x980b, AT(KdcHleObstaclePairMinimum)));
    StaAbs(cpu, 0x980f, VELOCITY_Z);
    return Rts(cpu, 0x9812);
}

/* $82:9813 */
static RecompReturn GordoBounceGround(CpuState *cpu) {
    StzAbs(cpu, 0x9813, SPINNING);
    LdaAbs(cpu, 0x9816, GORDO_MISSED_BY);
    CmpImm(cpu, 0x9819, 2);
    if (!Beq(cpu, 0x981c)) {
        GUEST_CALL(JsrBody(cpu, 0x981e, AtLeastSpeed8));
        LdaDp(cpu, 0x9821, IN_X);
        StaAbs(cpu, 0x9823, VELOCITY_X);
        LdaDp(cpu, 0x9826, IN_Y);
        StaAbs(cpu, 0x9828, VELOCITY_Y);
        GUEST_CALL(JslGuest(cpu, 0x982b, AT(KdcHleObstacleReflectFromCellCenter)));
        return Rts(cpu, 0x982f);
    }
    StzDp(cpu, 0x9830, IN_X);
    StzDp(cpu, 0x9832, IN_Y);
    StzDp(cpu, 0x9834, OBJ_X);
    StzDp(cpu, 0x9836, OBJ_Y);
    StzDp(cpu, 0x9838, IN_Z);
    LdaImm(cpu, 0x983a, 0xf000);
    StaDp(cpu, 0x983d, OBJ_Z);
    LdaImm(cpu, 0x983f, 1);
    StaDp(cpu, 0x9842, MASS_A);
    StaDp(cpu, 0x9844, MASS_B);
    GUEST_CALL(JslGuest(cpu, 0x9846, AT(KdcHleObstacleSphereCollision)));
    LdaDp(cpu, 0x984a, OUT_X);
    StaAbs(cpu, 0x984c, VELOCITY_X);
    LdaDp(cpu, 0x984f, OUT_Y);
    StaAbs(cpu, 0x9851, VELOCITY_Y);
    StzAbs(cpu, 0x9854, VELOCITY_Z);
    return Rts(cpu, 0x9857);
}

/* $82:9858. Kind $A2. */
static RecompReturn StillGordoFly(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9858, StillGordoTest));
    if (!Bcc(cpu, 0x985b)) {
        LdaAbs(cpu, 0x985d, GORDO_CONTACT);
        if (Bne(cpu, 0x9860)) return JumpOut(cpu, 0x9877, AT(KdcHleBallLanding));
        GUEST_CALL(JsrBody(cpu, 0x9862, GordoBounceAir));
        IncAbs(cpu, 0x9865, GORDO_CONTACT);
        LdaAbs(cpu, 0x9868, LIVE_PLAYER);
        GUEST_CALL(JslBody(cpu, 0x986b, HudEventHurt));
        GUEST_CALL(JsrBody(cpu, 0x986f, GordoHurt));
        Bra(cpu, 0x9872);
    } else {
        StzAbs(cpu, 0x9874, GORDO_CONTACT);
    }
    return JumpOut(cpu, 0x9877, AT(KdcHleBallLanding));
}

/* $82:987B */
static RecompReturn StillGordoRoll(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x987b, StillGordoTest));
    if (!Bcc(cpu, 0x987e)) {
        LdaAbs(cpu, 0x9880, GORDO_CONTACT);
        if (Bne(cpu, 0x9883)) return JumpOut(cpu, 0x98aa, AT(KdcHleBallRoll));
        GUEST_CALL(JsrBody(cpu, 0x9885, AtLeastSpeed8));
        IncAbs(cpu, 0x9888, GORDO_CONTACT);
        StzAbs(cpu, 0x988b, SPINNING);
        LdaDp(cpu, 0x988e, IN_X);
        StaAbs(cpu, 0x9890, VELOCITY_X);
        LdaDp(cpu, 0x9893, IN_Y);
        StaAbs(cpu, 0x9895, VELOCITY_Y);
        GUEST_CALL(JslGuest(cpu, 0x9898, AT(KdcHleObstacleReflectFromCellCenter)));
        LdaAbs(cpu, 0x989c, LIVE_PLAYER);
        GUEST_CALL(JslBody(cpu, 0x989f, HudEventHurt));
        GUEST_CALL(JsrBody(cpu, 0x98a3, GordoHurt));
        return Rtl(cpu, 0x98a6);
    }
    StzAbs(cpu, 0x98a7, GORDO_CONTACT);
    return JumpOut(cpu, 0x98aa, AT(KdcHleBallRoll));
}

/* $82:98AE */
static RecompReturn StillGordoTest(CpuState *cpu) {
    LdaAbs(cpu, 0x98ae, X_FRACTION);
    StaDp(cpu, 0x98b1, BALL_X);
    LdaAbs(cpu, 0x98b3, Y_FRACTION);
    StaDp(cpu, 0x98b6, BALL_Y);
    LdaAbs(cpu, 0x98b8, X_CELL);
    StaDp(cpu, 0x98bb, BALL_X + 2);
    StaDp(cpu, 0x98bd, OBSTACLE_X + 2);
    LdaAbs(cpu, 0x98bf, Y_CELL);
    StaDp(cpu, 0x98c2, BALL_Y + 2);
    StaDp(cpu, 0x98c4, OBSTACLE_Y + 2);
    LdaAbs(cpu, 0x98c6, Z_FRACTION);
    StaDp(cpu, 0x98c9, BALL_Z);
    LdaAbs(cpu, 0x98cb, Z_LEVEL);
    StaDp(cpu, 0x98ce, BALL_Z + 2);
    LdaImm(cpu, 0x98d0, 0x2800);
    StaDp(cpu, 0x98d3, BALL_RADIUS);
    LdaImm(cpu, 0x98d5, 0x8000);
    StaDp(cpu, 0x98d8, OBSTACLE_X);
    StaDp(cpu, 0x98da, OBSTACLE_Y);
    LdaAbs(cpu, 0x98dc, FLOOR_FRACTION);
    Clc(cpu, 0x98df);
    AdcLong(cpu, 0x98e0, GORDO_HEIGHTS);
    StaDp(cpu, 0x98e4, OBSTACLE_Z);
    LdaAbs(cpu, 0x98e6, FLOOR_LEVEL);
    AdcImm(cpu, 0x98e9, 0);
    StaDp(cpu, 0x98ec, OBSTACLE_Z + 2);
    LdaImm(cpu, 0x98ee, 0x30e0);
    StaDp(cpu, 0x98f1, OBSTACLE_RADIUS);
    GUEST_CALL(JslGuest(cpu, 0x98f3, AT(KdcHleObstacleSphereTest)));
    return Rts(cpu, 0x98f7);
}

/* $82:98F8. Kinds $80-$8F and $98-$A1: any cell a Gordo passes through. */
static RecompReturn PathGordoFly(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x98f8, PathGordoZone));
    if (!Bcc(cpu, 0x98fb)) {
        GUEST_CALL(JsrBody(cpu, 0x98fd, PathGordoFind));
        if (Bcc(cpu, 0x9900)) return JumpOut(cpu, 0x993c, AT(KdcHleBallLanding));
        GUEST_CALL(JsrBody(cpu, 0x9902, PathGordoPush));
        StzAbs(cpu, 0x9905, SPINNING);
        LdaAbs(cpu, 0x9908, VELOCITY_Z);
        StaDp(cpu, 0x990b, IN_Z);
        StzDp(cpu, 0x990d, OBJ_X);
        StzDp(cpu, 0x990f, OBJ_Y);
        StzDp(cpu, 0x9911, OBJ_Z);
        LdaImm(cpu, 0x9913, 1);
        StaDp(cpu, 0x9916, MASS_A);
        StaDp(cpu, 0x9918, MASS_B);
        GUEST_CALL(JslGuest(cpu, 0x991a, AT(KdcHleObstacleSphereCollision)));
        LdaDp(cpu, 0x991e, OUT_X);
        StaAbs(cpu, 0x9920, VELOCITY_X);
        LdaDp(cpu, 0x9923, OUT_Y);
        StaAbs(cpu, 0x9925, VELOCITY_Y);
        LdaDp(cpu, 0x9928, OUT_Z);
        StaAbs(cpu, 0x992a, VELOCITY_Z);
        LdaAbs(cpu, 0x992d, LIVE_PLAYER);
        GUEST_CALL(JslBody(cpu, 0x9930, HudEventHurt));
        GUEST_CALL(JsrBody(cpu, 0x9934, GordoHurt));
        Bra(cpu, 0x9937);
    } else {
        StzAbs(cpu, 0x9939, GORDO_CONTACT);
    }
    return JumpOut(cpu, 0x993c, AT(KdcHleBallLanding));
}

/* $82:9940 */
static RecompReturn PathGordoRoll(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9940, PathGordoZone));
    if (!Bcc(cpu, 0x9943)) {
        LdaImm(cpu, 0x9945, 1);
        StaAbs(cpu, 0x9948, HIT_EFFECT_OBJECT);
        GUEST_CALL(JsrBody(cpu, 0x994b, PathGordoFind));
        if (Bcc(cpu, 0x994e)) return JumpOut(cpu, 0x997a, AT(KdcHleBallRoll));
        GUEST_CALL(JsrBody(cpu, 0x9950, PathGordoPush));
        StzAbs(cpu, 0x9953, SPINNING);
        LdaDp(cpu, 0x9956, IN_X);
        StaAbs(cpu, 0x9958, VELOCITY_X);
        LdaDp(cpu, 0x995b, IN_Y);
        StaAbs(cpu, 0x995d, VELOCITY_Y);
        StzAbs(cpu, 0x9960, VELOCITY_Z);
        LdaDp(cpu, 0x9963, APART_X);
        LdxDp(cpu, 0x9965, APART_Y);
        GUEST_CALL(JslGuest(cpu, 0x9967, AT(KdcHleObstacleReflectFromPoint)));
        LdaAbs(cpu, 0x996b, LIVE_PLAYER);
        GUEST_CALL(JslBody(cpu, 0x996e, HudEventHurt));
        GUEST_CALL(JsrBody(cpu, 0x9972, GordoHurt));
        Bra(cpu, 0x9975);
    } else {
        StzAbs(cpu, 0x9977, HIT_EFFECT_OBJECT);
    }
    return JumpOut(cpu, 0x997a, AT(KdcHleBallRoll));
}

/* $82:997E. Carry set where a Gordo on this piece of path can reach the ball. */
static RecompReturn PathGordoZone(CpuState *cpu) {
    LdaAbs(cpu, 0x997e, FLOOR_KIND);
    Sec(cpu, 0x9981);
    SbcImm(cpu, 0x9982, KIND_GORDO);
    Tax(cpu, 0x9985);
    LdaLongX(cpu, 0x9986, GORDO_ZONES);
    AndImm(cpu, 0x998a, 0x00ff);
    AslA(cpu, 0x998d);
    Tax(cpu, 0x998e);
    switch (JmpTableX(cpu, 0x998f, GORDO_ZONE_CASES)) {
    case 0x99a6: return ZoneAlongY(cpu);
    case 0x99b5: return ZoneAlongX(cpu);
    case 0x99ef: return ZoneCornerA(cpu);
    case 0x99fe: return ZoneCornerB(cpu);
    case 0x9a10: return ZoneCornerC(cpu);
    case 0x9a1f: return ZoneCornerD(cpu);
    case 0x99c4: return ZoneEndHighY(cpu);
    case 0x99cb: return ZoneEndLowX(cpu);
    case 0x99d2: return ZoneEndLowY(cpu);
    default: return ZoneEndHighX(cpu);
    }
}

/* $82:99A6 */
static RecompReturn ZoneAlongY(CpuState *cpu) {
    LdaAbs(cpu, 0x99a6, X_FRACTION);
    CmpImm(cpu, 0x99a9, 0x2800);
    if (!Bcc(cpu, 0x99ac)) {
        CmpImm(cpu, 0x99ae, 0xd800);
        if (!Bcs(cpu, 0x99b1)) {
            Sec(cpu, 0x99b3);
            return Rts(cpu, 0x99b4);
        }
    }
    Clc(cpu, 0x99e0);
    return Rts(cpu, 0x99e1);
}

/* $82:99B5 */
static RecompReturn ZoneAlongX(CpuState *cpu) {
    LdaAbs(cpu, 0x99b5, Y_FRACTION);
    CmpImm(cpu, 0x99b8, 0x2800);
    if (!Bcc(cpu, 0x99bb)) {
        CmpImm(cpu, 0x99bd, 0xd800);
        if (!Bcs(cpu, 0x99c0)) {
            Sec(cpu, 0x99c2);
            return Rts(cpu, 0x99c3);
        }
    }
    Clc(cpu, 0x99e0);
    return Rts(cpu, 0x99e1);
}

/* $82:99C4 */
static RecompReturn ZoneEndHighY(CpuState *cpu) {
    LdaAbs(cpu, 0x99c4, Y_FRACTION);
    if (Bpl(cpu, 0x99c7)) return ZoneEndCap(cpu);
    Bra(cpu, 0x99c9);
    return ZoneAlongY(cpu);
}

/* $82:99CB */
static RecompReturn ZoneEndLowX(CpuState *cpu) {
    LdaAbs(cpu, 0x99cb, X_FRACTION);
    if (Bmi(cpu, 0x99ce)) return ZoneEndCap(cpu);
    Bra(cpu, 0x99d0);
    return ZoneAlongX(cpu);
}

/* $82:99D2 */
static RecompReturn ZoneEndLowY(CpuState *cpu) {
    LdaAbs(cpu, 0x99d2, Y_FRACTION);
    if (Bmi(cpu, 0x99d5)) return ZoneEndCap(cpu);
    Bra(cpu, 0x99d7);
    return ZoneAlongY(cpu);
}

/* $82:99D9 */
static RecompReturn ZoneEndHighX(CpuState *cpu) {
    LdaAbs(cpu, 0x99d9, X_FRACTION);
    if (Bpl(cpu, 0x99dc)) return ZoneEndCap(cpu);
    Bra(cpu, 0x99de);
    return ZoneAlongX(cpu);
}

/* $82:99E2 */
static RecompReturn ZoneEndCap(CpuState *cpu) {
    LdaAbs(cpu, 0x99e2, X_FRACTION);
    StaDp(cpu, 0x99e5, SPOT_X);
    LdaAbs(cpu, 0x99e7, Y_FRACTION);
    StaDp(cpu, 0x99ea, SPOT_Y);
    JmpAbs(cpu, 0x99ec);
    return ZoneRound(cpu);
}

/* $82:99EF */
static RecompReturn ZoneCornerA(CpuState *cpu) {
    LdaAbs(cpu, 0x99ef, X_FRACTION);
    EorImm(cpu, 0x99f2, 0xffff);
    StaDp(cpu, 0x99f5, SPOT_X);
    LdaAbs(cpu, 0x99f7, Y_FRACTION);
    StaDp(cpu, 0x99fa, SPOT_Y);
    Bra(cpu, 0x99fc);
    return ZoneCorner(cpu);
}

/* $82:99FE */
static RecompReturn ZoneCornerB(CpuState *cpu) {
    LdaAbs(cpu, 0x99fe, X_FRACTION);
    EorImm(cpu, 0x9a01, 0xffff);
    StaDp(cpu, 0x9a04, SPOT_X);
    LdaAbs(cpu, 0x9a06, Y_FRACTION);
    EorImm(cpu, 0x9a09, 0xffff);
    StaDp(cpu, 0x9a0c, SPOT_Y);
    Bra(cpu, 0x9a0e);
    return ZoneCorner(cpu);
}

/* $82:9A10 */
static RecompReturn ZoneCornerC(CpuState *cpu) {
    LdaAbs(cpu, 0x9a10, X_FRACTION);
    StaDp(cpu, 0x9a13, SPOT_X);
    LdaAbs(cpu, 0x9a15, Y_FRACTION);
    EorImm(cpu, 0x9a18, 0xffff);
    StaDp(cpu, 0x9a1b, SPOT_Y);
    Bra(cpu, 0x9a1d);
    return ZoneCorner(cpu);
}

/* $82:9A1F */
static RecompReturn ZoneCornerD(CpuState *cpu) {
    LdaAbs(cpu, 0x9a1f, X_FRACTION);
    StaDp(cpu, 0x9a22, SPOT_X);
    LdaAbs(cpu, 0x9a24, Y_FRACTION);
    StaDp(cpu, 0x9a27, SPOT_Y);
    return ZoneCorner(cpu);
}

/* $82:9A29 */
static RecompReturn ZoneCorner(CpuState *cpu) {
    LdaDp(cpu, 0x9a29, SPOT_X);
    CmpImm(cpu, 0x9a2b, 0xd800);
    if (Bcs(cpu, 0x9a2e)) return ZoneOut(cpu);
    LdaDp(cpu, 0x9a30, SPOT_Y);
    CmpImm(cpu, 0x9a32, 0xd800);
    if (Bcs(cpu, 0x9a35)) return ZoneOut(cpu);
    CmpImm(cpu, 0x9a37, 0x2800);
    if (!Bcs(cpu, 0x9a3a)) {
        LdaDp(cpu, 0x9a3c, SPOT_X);
        CmpImm(cpu, 0x9a3e, 0x2800);
        if (Bcc(cpu, 0x9a41)) return ZoneOut(cpu);
    }
    LdaDp(cpu, 0x9a43, SPOT_X);
    AndDp(cpu, 0x9a45, SPOT_Y);
    if (Bpl(cpu, 0x9a47)) return ZoneHit(cpu);
    return ZoneRound(cpu);
}

/* $82:9A49. Look the point up in a 16 by 16 bitmap of a quarter disc. */
static RecompReturn ZoneRound(CpuState *cpu) {
    enum { MASK_COLUMN = 0xb0, MASK_BYTE = 0xb6, MASK_ROW = 0xba };
    LdaDp(cpu, 0x9a49, SPOT_Y);
    if (!Bne(cpu, 0x9a4b)) {
        IncA(cpu, 0x9a4d);
    }
    Sec(cpu, 0x9a4e);
    SbcImm(cpu, 0x9a4f, 0x8000);
    NegateIfMinus(cpu, 0x9a52);
    Xba(cpu, 0x9a58);
    AndImm(cpu, 0x9a59, 0x00ff);
    LsrA(cpu, 0x9a5c);
    AslA(cpu, 0x9a5d);
    AslA(cpu, 0x9a5e);
    AslA(cpu, 0x9a5f);
    StaDp(cpu, 0x9a60, MASK_ROW);
    LdaDp(cpu, 0x9a62, SPOT_X);
    if (!Bne(cpu, 0x9a64)) {
        IncA(cpu, 0x9a66);
    }
    Sec(cpu, 0x9a67);
    SbcImm(cpu, 0x9a68, 0x8000);
    NegateIfMinus(cpu, 0x9a6b);
    Xba(cpu, 0x9a71);
    AndImm(cpu, 0x9a72, 0x00ff);
    LsrA(cpu, 0x9a75);
    StaDp(cpu, 0x9a76, MASK_COLUMN);
    LsrA(cpu, 0x9a78);
    LsrA(cpu, 0x9a79);
    LsrA(cpu, 0x9a7a);
    Clc(cpu, 0x9a7b);
    AdcDp(cpu, 0x9a7c, MASK_ROW);
    Tax(cpu, 0x9a7e);
    LdaLongX(cpu, 0x9a7f, GORDO_CORNER_MASK);
    AndImm(cpu, 0x9a83, 0x00ff);
    StaDp(cpu, 0x9a86, MASK_BYTE);
    LdaDp(cpu, 0x9a88, MASK_COLUMN);
    AndImm(cpu, 0x9a8a, 7);
    Tax(cpu, 0x9a8d);
    LdaLongX(cpu, 0x9a8e, BIT_MASKS);
    AndImm(cpu, 0x9a92, 0x00ff);
    AndDp(cpu, 0x9a95, MASK_BYTE);
    if (Beq(cpu, 0x9a97)) return ZoneOut(cpu);
    return ZoneHit(cpu);
}

/* $82:9A99 */
static RecompReturn ZoneHit(CpuState *cpu) {
    Sec(cpu, 0x9a99);
    return Rts(cpu, 0x9a9a);
}

/* $82:9A9B */
static RecompReturn ZoneOut(CpuState *cpu) {
    Clc(cpu, 0x9a9b);
    return Rts(cpu, 0x9a9c);
}

/* $82:9ABF. Test the ball against every Gordo of the hole. Carry set on a new contact. */
static RecompReturn PathGordoFind(CpuState *cpu) {
    LdaImm(cpu, 0x9abf, 0);
    do {
        Pha(cpu, 0x9ac2);
        AslA(cpu, 0x9ac3);
        Tax(cpu, 0x9ac4);
        LdyAbsX(cpu, 0x9ac5, GORDO_OBJECTS);
        LdxAbsY(cpu, 0x9ac8, OBJECT_TASK);
        LdaAbsX(cpu, 0x9acb, TASK_X_FRACTION);
        StaDp(cpu, 0x9ace, OBSTACLE_X);
        LdaAbsX(cpu, 0x9ad0, TASK_X_CELL);
        StaDp(cpu, 0x9ad3, OBSTACLE_X + 2);
        LdaAbsX(cpu, 0x9ad5, TASK_Y_FRACTION);
        StaDp(cpu, 0x9ad8, OBSTACLE_Y);
        LdaAbsX(cpu, 0x9ada, TASK_Y_CELL);
        StaDp(cpu, 0x9add, OBSTACLE_Y + 2);
        LdaAbsX(cpu, 0x9adf, TASK_Z_FRACTION);
        StaDp(cpu, 0x9ae2, OBSTACLE_Z);
        LdaAbsX(cpu, 0x9ae4, TASK_Z_LEVEL);
        StaDp(cpu, 0x9ae7, OBSTACLE_Z + 2);
        LdaImm(cpu, 0x9ae9, 0x30e0);
        StaDp(cpu, 0x9aec, OBSTACLE_RADIUS);
        LdaAbsX(cpu, 0x9aee, GORDO_DIRECTION);
        StaDp(cpu, 0x9af1, OBJ_X);
        LdaAbs(cpu, 0x9af3, X_FRACTION);
        StaDp(cpu, 0x9af6, BALL_X);
        LdaAbs(cpu, 0x9af8, X_CELL);
        StaDp(cpu, 0x9afb, BALL_X + 2);
        LdaAbs(cpu, 0x9afd, Y_FRACTION);
        StaDp(cpu, 0x9b00, BALL_Y);
        LdaAbs(cpu, 0x9b02, Y_CELL);
        StaDp(cpu, 0x9b05, BALL_Y + 2);
        LdaAbs(cpu, 0x9b07, Z_FRACTION);
        StaDp(cpu, 0x9b0a, BALL_Z);
        LdaAbs(cpu, 0x9b0c, Z_LEVEL);
        StaDp(cpu, 0x9b0f, BALL_Z + 2);
        LdaImm(cpu, 0x9b11, 0x2800);
        StaDp(cpu, 0x9b14, BALL_RADIUS);
        GUEST_CALL(JslGuest(cpu, 0x9b16, AT(KdcHleObstacleSphereTest)));
        if (Bcs(cpu, 0x9b1a)) return PathGordoFound(cpu);
        Pla(cpu, 0x9b1c);
        IncA(cpu, 0x9b1d);
        CmpAbs(cpu, 0x9b1e, GORDO_COUNT);
    } while (Bcc(cpu, 0x9b21));
    StzAbs(cpu, 0x9b23, GORDO_CONTACT);
    return PathGordoNone(cpu);
}

/* $82:9B26 */
static RecompReturn PathGordoNone(CpuState *cpu) {
    Clc(cpu, 0x9b26);
    return Rts(cpu, 0x9b27);
}

/* $82:9B28 */
static RecompReturn PathGordoFound(CpuState *cpu) {
    Pla(cpu, 0x9b28);
    AslA(cpu, 0x9b29);
    Tax(cpu, 0x9b2a);
    LdaAbs(cpu, 0x9b2b, GORDO_CONTACT);
    if (Bne(cpu, 0x9b2e)) return PathGordoNone(cpu);
    IncAbs(cpu, 0x9b30, GORDO_CONTACT);
    LdyAbsX(cpu, 0x9b33, GORDO_OBJECTS);
    LdxAbsY(cpu, 0x9b36, OBJECT_TASK);
    Sec(cpu, 0x9b39);
    return Rts(cpu, 0x9b3a);
}

/* $82:9B3B. The velocity to leave with, at (IN_X, IN_Y): pushed ahead of the Gordo if slow
 * or in its way, otherwise at a speed of at least $900. */
static RecompReturn PathGordoPush(CpuState *cpu) {
    enum { GORDO_TASK = 0x3c };
    StxDp(cpu, 0x9b3b, GORDO_TASK);
    LdaAbsX(cpu, 0x9b3d, GORDO_DIRECTION);
    AslA(cpu, 0x9b40);
    StaDp(cpu, 0x9b41, GORDO_WAY);
    LdaAbs(cpu, 0x9b43, VELOCITY_X);
    StaDp(cpu, 0x9b46, IN_X);
    LdaAbs(cpu, 0x9b48, VELOCITY_Y);
    StaDp(cpu, 0x9b4b, IN_Y);
    LdaAbs(cpu, 0x9b4d, VELOCITY_X);
    NegateIfMinus(cpu, 0x9b50);
    StaDp(cpu, 0x9b56, SPEED_X);
    LdaAbs(cpu, 0x9b58, VELOCITY_Y);
    NegateIfMinus(cpu, 0x9b5b);
    StaDp(cpu, 0x9b61, SPEED_Y);
    Clc(cpu, 0x9b63);
    AdcDp(cpu, 0x9b64, SPEED_X);
    if (Bne(cpu, 0x9b66)) return PathGordoWayOut(cpu);
    return PathGordoShove(cpu);
}

/* $82:9B68 */
static RecompReturn PathGordoShove(CpuState *cpu) {
    LdxDp(cpu, 0x9b68, GORDO_WAY);
    LdaLongX(cpu, 0x9b6a, GORDO_PUSH_X);
    StaDp(cpu, 0x9b6e, IN_X);
    LdaLongX(cpu, 0x9b70, GORDO_PUSH_Y);
    StaDp(cpu, 0x9b74, IN_Y);
    return Rts(cpu, 0x9b76);
}

/* $82:9B77 */
static RecompReturn PathGordoWayOut(CpuState *cpu) {
    enum { CELL_QUARTER = 0x3c };
    LdaAbs(cpu, 0x9b77, AIRBORNE);
    if (!Bne(cpu, 0x9b7a)) {
        StzDp(cpu, 0x9b7c, CELL_QUARTER);
        LdaDp(cpu, 0x9b7e, APART_Y);
        AslA(cpu, 0x9b80);
        RolDp(cpu, 0x9b81, CELL_QUARTER);
        LdaDp(cpu, 0x9b83, APART_X);
        AslA(cpu, 0x9b85);
        RolDp(cpu, 0x9b86, CELL_QUARTER);
        LdaDp(cpu, 0x9b88, GORDO_WAY);
        AslA(cpu, 0x9b8a);
        Clc(cpu, 0x9b8b);
        AdcDp(cpu, 0x9b8c, CELL_QUARTER);
        Tax(cpu, 0x9b8e);
        LdaLongX(cpu, 0x9b8f, GORDO_QUARTER_PUSH);
        AndImm(cpu, 0x9b93, 0x00ff);
        if (!Bne(cpu, 0x9b96)) {
            LdaDp(cpu, 0x9b98, GORDO_WAY);
            AslA(cpu, 0x9b9a);
            AslA(cpu, 0x9b9b);
            AslA(cpu, 0x9b9c);
            AslA(cpu, 0x9b9d);
            Clc(cpu, 0x9b9e);
            AdcAbs(cpu, 0x9b9f, HEADING_STEP);
            Tax(cpu, 0x9ba2);
            LdaLongX(cpu, 0x9ba3, GORDO_HEADING_PUSH);
            AndImm(cpu, 0x9ba7, 0x00ff);
            if (Bne(cpu, 0x9baa)) return PathGordoShove(cpu);
        }
    }
    LdaDp(cpu, 0x9bac, SPEED_Y);
    Clc(cpu, 0x9bae);
    AdcDp(cpu, 0x9baf, SPEED_X);
    CmpImm(cpu, 0x9bb1, 0x0900);
    if (!Bcs(cpu, 0x9bb4)) {
        LdaDp(cpu, 0x9bb6, SPEED_X);
        StaDp(cpu, 0x9bb8, SPEED_STEP_X);
        LdaDp(cpu, 0x9bba, SPEED_Y);
        StaDp(cpu, 0x9bbc, SPEED_STEP_Y);
        Clc(cpu, 0x9bbe);
        do {
            LdaDp(cpu, 0x9bbf, SPEED_X);
            AdcDp(cpu, 0x9bc1, SPEED_STEP_X);
            StaDp(cpu, 0x9bc3, SPEED_X);
            LdaDp(cpu, 0x9bc5, SPEED_Y);
            AdcDp(cpu, 0x9bc7, SPEED_STEP_Y);
            StaDp(cpu, 0x9bc9, SPEED_Y);
            AdcDp(cpu, 0x9bcb, SPEED_X);
            CmpImm(cpu, 0x9bcd, 0x0900);
        } while (Bcc(cpu, 0x9bd0));
        LdaDp(cpu, 0x9bd2, SPEED_X);
        LdxAbs(cpu, 0x9bd4, VELOCITY_X);
        NegateIfMinus(cpu, 0x9bd7);
        StaDp(cpu, 0x9bdd, IN_X);
        LdaDp(cpu, 0x9bdf, SPEED_Y);
        LdxAbs(cpu, 0x9be1, VELOCITY_Y);
        NegateIfMinus(cpu, 0x9be4);
        StaDp(cpu, 0x9bea, IN_Y);
    }
    return Rts(cpu, 0x9bec);
}

/* $82:9C8D. Every Gordo contact. */
static RecompReturn GordoHurt(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0x9c8d, AT(KdcHleObstacleImpactEffect)));
    LdxAbs(cpu, 0x9c91, LIVE_PLAYER);
    LdaImm(cpu, 0x9c94, KNOCKED);
    StaAbsX(cpu, 0x9c97, PLAYER_REACTION);
    LdaImm(cpu, 0x9c9a, 0x006f);
    GUEST_CALL(JslGuest(cpu, 0x9c9d, AT(KdcHleSoundEffectPlay)));
    StopSpin(cpu, 0x9ca1);
    return Rts(cpu, 0x9caa);
}

/* ---- Conveyor belts ---------------------------------------------------------------- */

/* $82:9CBF. Kinds $30, $35 and $38 on the ground. A slow ball is carried, a fast one is
 * pushed. */
static RecompReturn BeltRollMinusY(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9cbf, BeltIgnored));
    if (!Beq(cpu, 0x9cc2)) {
        GUEST_CALL(JsrBody(cpu, 0x9cc4, BeltHalf));
        if (!Bmi(cpu, 0x9cc7)) {
            LdaAbs(cpu, 0x9cc9, VELOCITY_X);
            NegateIfMinus(cpu, 0x9ccc);
            CmpLong(cpu, 0x9cd2, BELT_GRIP);
            if (!Bcs(cpu, 0x9cd6)) {
                StzAbs(cpu, 0x9cd8, VELOCITY_X);
                LdaAbs(cpu, 0x9cdb, VELOCITY_Y);
                GUEST_CALL(JsrBody(cpu, 0x9cde, BeltCarryMinus));
                if (!Bcs(cpu, 0x9ce1)) {
                    StaAbs(cpu, 0x9ce3, VELOCITY_Y);
                    return Rtl(cpu, 0x9ce6);
                }
            }
            LdaAbs(cpu, 0x9ce7, VELOCITY_Y);
            Clc(cpu, 0x9cea);
            AdcLong(cpu, 0x9ceb, BELT_ROLL_MINUS);
            StaAbs(cpu, 0x9cef, VELOCITY_Y);
            GUEST_CALL(JsrBody(cpu, 0x9cf2, BeltApply));
        }
    }
    StzAbs(cpu, 0x9cf5, BELT_CARRIES);
    return JumpOut(cpu, 0x9cf8, AT(KdcHleBallRoll));
}

/* $82:9CFC */
static RecompReturn BeltRollPlusX(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9cfc, BeltIgnored));
    if (!Beq(cpu, 0x9cff)) {
        GUEST_CALL(JsrBody(cpu, 0x9d01, BeltHalf));
        if (!Bmi(cpu, 0x9d04)) {
            LdaAbs(cpu, 0x9d06, VELOCITY_Y);
            NegateIfMinus(cpu, 0x9d09);
            CmpLong(cpu, 0x9d0f, BELT_GRIP);
            if (!Bcs(cpu, 0x9d13)) {
                StzAbs(cpu, 0x9d15, VELOCITY_Y);
                LdaAbs(cpu, 0x9d18, VELOCITY_X);
                GUEST_CALL(JsrBody(cpu, 0x9d1b, BeltCarryPlus));
                if (!Bcs(cpu, 0x9d1e)) {
                    StaAbs(cpu, 0x9d20, VELOCITY_X);
                    return Rtl(cpu, 0x9d23);
                }
            }
            LdaAbs(cpu, 0x9d24, VELOCITY_X);
            Clc(cpu, 0x9d27);
            AdcLong(cpu, 0x9d28, BELT_ROLL_PLUS);
            StaAbs(cpu, 0x9d2c, VELOCITY_X);
            GUEST_CALL(JsrBody(cpu, 0x9d2f, BeltApply));
        }
    }
    StzAbs(cpu, 0x9d32, BELT_CARRIES);
    return JumpOut(cpu, 0x9d35, AT(KdcHleBallRoll));
}

/* $82:9D39 */
static RecompReturn BeltRollPlusY(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9d39, BeltIgnored));
    if (!Beq(cpu, 0x9d3c)) {
        GUEST_CALL(JsrBody(cpu, 0x9d3e, BeltHalf));
        if (!Bmi(cpu, 0x9d41)) {
            LdaAbs(cpu, 0x9d43, VELOCITY_X);
            NegateIfMinus(cpu, 0x9d46);
            CmpLong(cpu, 0x9d4c, BELT_GRIP);
            if (!Bcs(cpu, 0x9d50)) {
                StzAbs(cpu, 0x9d52, VELOCITY_X);
                LdaAbs(cpu, 0x9d55, VELOCITY_Y);
                GUEST_CALL(JsrBody(cpu, 0x9d58, BeltCarryPlus));
                if (!Bcs(cpu, 0x9d5b)) {
                    StaAbs(cpu, 0x9d5d, VELOCITY_Y);
                    return Rtl(cpu, 0x9d60);
                }
            }
            LdaAbs(cpu, 0x9d61, VELOCITY_Y);
            Clc(cpu, 0x9d64);
            AdcLong(cpu, 0x9d65, BELT_ROLL_PLUS);
            StaAbs(cpu, 0x9d69, VELOCITY_Y);
            GUEST_CALL(JsrBody(cpu, 0x9d6c, BeltApply));
        }
    }
    StzAbs(cpu, 0x9d6f, BELT_CARRIES);
    return JumpOut(cpu, 0x9d72, AT(KdcHleBallRoll));
}

/* $82:9D76 */
static RecompReturn BeltRollMinusX(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9d76, BeltIgnored));
    if (!Beq(cpu, 0x9d79)) {
        GUEST_CALL(JsrBody(cpu, 0x9d7b, BeltHalf));
        if (!Bmi(cpu, 0x9d7e)) {
            LdaAbs(cpu, 0x9d80, VELOCITY_Y);
            NegateIfMinus(cpu, 0x9d83);
            CmpLong(cpu, 0x9d89, BELT_GRIP);
            if (!Bcs(cpu, 0x9d8d)) {
                StzAbs(cpu, 0x9d8f, VELOCITY_Y);
                LdaAbs(cpu, 0x9d92, VELOCITY_X);
                GUEST_CALL(JsrBody(cpu, 0x9d95, BeltCarryMinus));
                if (!Bcs(cpu, 0x9d98)) {
                    StaAbs(cpu, 0x9d9a, VELOCITY_X);
                    return Rtl(cpu, 0x9d9d);
                }
            }
            LdaAbs(cpu, 0x9d9e, VELOCITY_X);
            Clc(cpu, 0x9da1);
            AdcLong(cpu, 0x9da2, BELT_ROLL_MINUS);
            StaAbs(cpu, 0x9da6, VELOCITY_X);
            GUEST_CALL(JsrBody(cpu, 0x9da9, BeltApply));
        }
    }
    StzAbs(cpu, 0x9dac, BELT_CARRIES);
    return JumpOut(cpu, 0x9daf, AT(KdcHleBallRoll));
}

/* $82:9DB3 */
static RecompReturn BeltLandMinusY(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9db3, BallReachesFloor));
    if (!Bcc(cpu, 0x9db6)) {
        GUEST_CALL(JsrBody(cpu, 0x9db8, BeltIgnored));
        if (!Beq(cpu, 0x9dbb)) {
            GUEST_CALL(JsrBody(cpu, 0x9dbd, BeltHalf));
            if (!Bmi(cpu, 0x9dc0)) {
                LdaAbs(cpu, 0x9dc2, VELOCITY_Y);
                Clc(cpu, 0x9dc5);
                AdcLong(cpu, 0x9dc6, BELT_AIR_MINUS);
                StaAbs(cpu, 0x9dca, VELOCITY_Y);
                GUEST_CALL(JsrBody(cpu, 0x9dcd, BeltApply));
            }
        }
    }
    StzAbs(cpu, 0x9dd0, BELT_CARRIES);
    return JumpOut(cpu, 0x9dd3, AT(KdcHleBallLanding));
}

/* $82:9DD7 */
static RecompReturn BeltLandPlusX(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9dd7, BallReachesFloor));
    if (!Bcc(cpu, 0x9dda)) {
        GUEST_CALL(JsrBody(cpu, 0x9ddc, BeltIgnored));
        if (!Beq(cpu, 0x9ddf)) {
            GUEST_CALL(JsrBody(cpu, 0x9de1, BeltHalf));
            if (!Bmi(cpu, 0x9de4)) {
                LdaAbs(cpu, 0x9de6, VELOCITY_X);
                Clc(cpu, 0x9de9);
                AdcLong(cpu, 0x9dea, BELT_AIR_PLUS);
                StaAbs(cpu, 0x9dee, VELOCITY_X);
                GUEST_CALL(JsrBody(cpu, 0x9df1, BeltApply));
            }
        }
    }
    StzAbs(cpu, 0x9df4, BELT_CARRIES);
    return JumpOut(cpu, 0x9df7, AT(KdcHleBallLanding));
}

/* $82:9DFB */
static RecompReturn BeltLandPlusY(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9dfb, BallReachesFloor));
    if (!Bcc(cpu, 0x9dfe)) {
        GUEST_CALL(JsrBody(cpu, 0x9e00, BeltIgnored));
        if (!Beq(cpu, 0x9e03)) {
            GUEST_CALL(JsrBody(cpu, 0x9e05, BeltHalf));
            if (!Bmi(cpu, 0x9e08)) {
                LdaAbs(cpu, 0x9e0a, VELOCITY_Y);
                Clc(cpu, 0x9e0d);
                AdcLong(cpu, 0x9e0e, BELT_AIR_PLUS);
                StaAbs(cpu, 0x9e12, VELOCITY_Y);
                GUEST_CALL(JsrBody(cpu, 0x9e15, BeltApply));
            }
        }
    }
    StzAbs(cpu, 0x9e18, BELT_CARRIES);
    return JumpOut(cpu, 0x9e1b, AT(KdcHleBallLanding));
}

/* $82:9E1F */
static RecompReturn BeltLandMinusX(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9e1f, BallReachesFloor));
    if (!Bcc(cpu, 0x9e22)) {
        GUEST_CALL(JsrBody(cpu, 0x9e24, BeltIgnored));
        if (!Beq(cpu, 0x9e27)) {
            GUEST_CALL(JsrBody(cpu, 0x9e29, BeltHalf));
            if (!Bmi(cpu, 0x9e2c)) {
                LdaAbs(cpu, 0x9e2e, VELOCITY_X);
                Clc(cpu, 0x9e31);
                AdcLong(cpu, 0x9e32, BELT_AIR_MINUS);
                StaAbs(cpu, 0x9e36, VELOCITY_X);
                GUEST_CALL(JsrBody(cpu, 0x9e39, BeltApply));
            }
        }
    }
    StzAbs(cpu, 0x9e3c, BELT_CARRIES);
    return JumpOut(cpu, 0x9e3f, AT(KdcHleBallLanding));
}

/* $82:9E43. Carry clear: too slow to resist, so A becomes the belt's own speed. */
static RecompReturn BeltCarryPlus(CpuState *cpu) {
    LdxImm(cpu, 0x9e43, 1);
    Bra(cpu, 0x9e46);
    return BeltCarry(cpu);
}

/* $82:9E48 */
static RecompReturn BeltCarryMinus(CpuState *cpu) {
    LdxImm(cpu, 0x9e48, 0xffff);
    return BeltCarry(cpu);
}

/* $82:9E4B */
static RecompReturn BeltCarry(CpuState *cpu) {
    Phx(cpu, 0x9e4b);
    CmpImm(cpu, 0x9e4c, 0);
    NegateIfMinus(cpu, 0x9e4f);
    CmpLong(cpu, 0x9e55, BELT_CARRY_PLUS);
    if (!Bcs(cpu, 0x9e59)) {
        StzAbs(cpu, 0x9e5b, SPINNING);
        LdaLong(cpu, 0x9e5e, BELT_CARRY_MINUS);
        IncA(cpu, 0x9e62);
        Plx(cpu, 0x9e63);
        if (!Bmi(cpu, 0x9e64)) {
            LdaLong(cpu, 0x9e66, BELT_CARRY_PLUS);
            DecA(cpu, 0x9e6a);
        }
        StaAbs(cpu, 0x9e6b, BELT_CARRIES);
        Clc(cpu, 0x9e6e);
        return Rts(cpu, 0x9e6f);
    }
    Plx(cpu, 0x9e70);
    StzAbs(cpu, 0x9e71, BELT_CARRIES);
    Sec(cpu, 0x9e74);
    return Rts(cpu, 0x9e75);
}

/* $82:9E76 */
static RecompReturn BallReachesFloor(CpuState *cpu) {
    CompareFloorToBall(cpu, 0x9e76);
    return Rts(cpu, 0x9e84);
}

/* $82:9E85. Z set for the abilities Wheel, Tornado and UFO. */
static RecompReturn BeltIgnored(CpuState *cpu) {
    LdaAbs(cpu, 0x9e85, ACTIVE_EFFECT);
    CmpImm(cpu, 0x9e88, WHEEL);
    if (!Beq(cpu, 0x9e8b)) {
        CmpImm(cpu, 0x9e8d, TORNADO);
        if (!Beq(cpu, 0x9e90)) {
            CmpImm(cpu, 0x9e92, UFO);
        }
    }
    return Rts(cpu, 0x9e95);
}

/* $82:9E9A. Minus on the half of the cell beside the belt. */
static RecompReturn BeltHalf(CpuState *cpu) {
    LdaAbs(cpu, 0x9e9a, FLOOR_KIND);
    Sec(cpu, 0x9e9d);
    SbcImm(cpu, 0x9e9e, KIND_BELT);
    CmpImm(cpu, 0x9ea1, 0x000c);
    if (Bcs(cpu, 0x9ea4)) return GuestResumeOriginal(cpu, 0x9ea4);  /* hangs */
    AslA(cpu, 0x9ea6);
    Tax(cpu, 0x9ea7);
    switch (JmpTableX(cpu, 0x9ea8, BELT_HALF_CASES)) {
    case 0x9ec3: return BeltHalfA(cpu);
    case 0x9ecb: return BeltHalfB(cpu);
    case 0x9ed3: return BeltHalfC(cpu);
    default: return BeltHalfD(cpu);
    }
}

/* $82:9EC3 */
static RecompReturn BeltHalfA(CpuState *cpu) {
    LdaAbs(cpu, 0x9ec3, X_FRACTION);
    Sec(cpu, 0x9ec6);
    SbcImm(cpu, 0x9ec7, 0x4000);
    return Rts(cpu, 0x9eca);
}

/* $82:9ECB */
static RecompReturn BeltHalfB(CpuState *cpu) {
    LdaAbs(cpu, 0x9ecb, Y_FRACTION);
    Sec(cpu, 0x9ece);
    SbcImm(cpu, 0x9ecf, 0x4000);
    return Rts(cpu, 0x9ed2);
}

/* $82:9ED3 */
static RecompReturn BeltHalfC(CpuState *cpu) {
    LdaAbs(cpu, 0x9ed3, X_FRACTION);
    Sec(cpu, 0x9ed6);
    SbcImm(cpu, 0x9ed7, 0x4000);
    return Rts(cpu, 0x9eda);
}

/* $82:9EDB */
static RecompReturn BeltHalfD(CpuState *cpu) {
    LdaAbs(cpu, 0x9edb, Y_FRACTION);
    Sec(cpu, 0x9ede);
    SbcImm(cpu, 0x9edf, 0x4000);
    return Rts(cpu, 0x9ee2);
}

/* $82:9EE3 */
static RecompReturn BeltApply(CpuState *cpu) {
    LdaLong(cpu, 0x9ee3, BELT_FRICTION);
    StaAbs(cpu, 0x9ee7, FRICTION);
    LdaLong(cpu, 0x9eea, BELT_BOUNCE_SPEED);
    StaAbs(cpu, 0x9eee, BOUNCE_SPEED);
    LdaLong(cpu, 0x9ef1, BELT_BOUNCE_HEIGHT);
    StaAbs(cpu, 0x9ef5, BOUNCE_HEIGHT);
    return Rts(cpu, 0x9ef8);
}

/* ---- Spinners ---------------------------------------------------------------------- */

/* $82:9EF9. Kinds $70-$7B: half of them run while the switch is on, the others while it is
 * off. $70, $74 and $78 pull slowly clockwise. */
static RecompReturn SpinnerRoll74(CpuState *cpu) {
    LdaAbs(cpu, 0x9ef9, SPINNERS_ON);
    if (Bne(cpu, 0x9efc)) return SpinnerRoll70(cpu);
    return JumpOut(cpu, 0x9efe, AT(KdcHleBallRoll));
}

/* $82:9F02 */
static RecompReturn SpinnerRoll78(CpuState *cpu) {
    LdaAbs(cpu, 0x9f02, SPINNERS_ON);
    if (Beq(cpu, 0x9f05)) return SpinnerRoll70(cpu);
    return JumpOut(cpu, 0x9f07, AT(KdcHleBallRoll));
}

/* $82:9F0B */
static RecompReturn SpinnerRoll70(CpuState *cpu) {
    LdaLong(cpu, 0x9f0b, SPINNER_PULL);
    JmpAbs(cpu, 0x9f0f);
    return SpinnerRollClockwise(cpu);
}

/* $82:9F12 */
static RecompReturn SpinnerRoll76(CpuState *cpu) {
    LdaAbs(cpu, 0x9f12, SPINNERS_ON);
    if (Bne(cpu, 0x9f15)) return SpinnerRoll72(cpu);
    return JumpOut(cpu, 0x9f17, AT(KdcHleBallRoll));
}

/* $82:9F1B */
static RecompReturn SpinnerRoll7A(CpuState *cpu) {
    LdaAbs(cpu, 0x9f1b, SPINNERS_ON);
    if (Beq(cpu, 0x9f1e)) return SpinnerRoll72(cpu);
    return JumpOut(cpu, 0x9f20, AT(KdcHleBallRoll));
}

/* $82:9F24 */
static RecompReturn SpinnerRoll72(CpuState *cpu) {
    LdaLong(cpu, 0x9f24, SPINNER_PUSH);
    JmpAbs(cpu, 0x9f28);
    return SpinnerRollClockwise(cpu);
}

/* $82:9F2B */
static RecompReturn SpinnerRoll75(CpuState *cpu) {
    LdaAbs(cpu, 0x9f2b, SPINNERS_ON);
    if (Bne(cpu, 0x9f2e)) return SpinnerRoll71(cpu);
    return JumpOut(cpu, 0x9f30, AT(KdcHleBallRoll));
}

/* $82:9F34 */
static RecompReturn SpinnerRoll79(CpuState *cpu) {
    LdaAbs(cpu, 0x9f34, SPINNERS_ON);
    if (Beq(cpu, 0x9f37)) return SpinnerRoll71(cpu);
    return JumpOut(cpu, 0x9f39, AT(KdcHleBallRoll));
}

/* $82:9F3D */
static RecompReturn SpinnerRoll71(CpuState *cpu) {
    LdaLong(cpu, 0x9f3d, SPINNER_PULL);
    JmpAbs(cpu, 0x9f41);
    return SpinnerRollCounter(cpu);
}

/* $82:9F44 */
static RecompReturn SpinnerRoll77(CpuState *cpu) {
    LdaAbs(cpu, 0x9f44, SPINNERS_ON);
    if (Bne(cpu, 0x9f47)) return SpinnerRoll73(cpu);
    return JumpOut(cpu, 0x9f49, AT(KdcHleBallRoll));
}

/* $82:9F4D */
static RecompReturn SpinnerRoll7B(CpuState *cpu) {
    LdaAbs(cpu, 0x9f4d, SPINNERS_ON);
    if (Beq(cpu, 0x9f50)) return SpinnerRoll73(cpu);
    return JumpOut(cpu, 0x9f52, AT(KdcHleBallRoll));
}

/* $82:9F56 */
static RecompReturn SpinnerRoll73(CpuState *cpu) {
    LdaLong(cpu, 0x9f56, SPINNER_PUSH);
    JmpAbs(cpu, 0x9f5a);
    return SpinnerRollCounter(cpu);
}

/* $82:9F5D */
static RecompReturn SpinnerRollClockwise(CpuState *cpu) {
    StaDp(cpu, 0x9f5d, ROLL_STRENGTH);
    GUEST_CALL(JsrBody(cpu, 0x9f5f, SpinnerDiscTest));
    CmpImm(cpu, 0x9f62, 0);
    if (!Beq(cpu, 0x9f65)) {
        LdaDp(cpu, 0x9f67, ROLL_STRENGTH);
        LdxAbs(cpu, 0x9f69, ACTIVE_EFFECT);
        CpxImm(cpu, 0x9f6c, FIREBALL);
        if (!Beq(cpu, 0x9f6f)) {
            CpxImm(cpu, 0x9f71, WHEEL);
            if (!Beq(cpu, 0x9f74)) {
                CpxImm(cpu, 0x9f76, UFO);
                if (!Beq(cpu, 0x9f79)) {
                    CpxImm(cpu, 0x9f7b, TORNADO);
                    if (!Bne(cpu, 0x9f7e)) {
                        LsrA(cpu, 0x9f80);
                    }
                    GUEST_CALL(JsrBody(cpu, 0x9f81, SpinClockwise));
                    JmpAbs(cpu, 0x9f84);
                    return SpinnerRolled(cpu);
                }
            }
        }
    }
    return JumpOut(cpu, 0x9f87, AT(KdcHleBallRoll));
}

/* $82:9F8B */
static RecompReturn SpinnerRollCounter(CpuState *cpu) {
    StaDp(cpu, 0x9f8b, ROLL_STRENGTH);
    GUEST_CALL(JsrBody(cpu, 0x9f8d, SpinnerDiscTest));
    CmpImm(cpu, 0x9f90, 0);
    if (!Beq(cpu, 0x9f93)) {
        LdaDp(cpu, 0x9f95, ROLL_STRENGTH);
        LdxAbs(cpu, 0x9f97, ACTIVE_EFFECT);
        CpxImm(cpu, 0x9f9a, FIREBALL);
        if (!Beq(cpu, 0x9f9d)) {
            CpxImm(cpu, 0x9f9f, WHEEL);
            if (!Beq(cpu, 0x9fa2)) {
                CpxImm(cpu, 0x9fa4, UFO);
                if (!Beq(cpu, 0x9fa7)) {
                    CpxImm(cpu, 0x9fa9, TORNADO);
                    if (!Bne(cpu, 0x9fac)) {
                        LsrA(cpu, 0x9fae);
                    }
                    GUEST_CALL(JsrBody(cpu, 0x9faf, SpinCounter));
                    return SpinnerRolled(cpu);
                }
            }
        }
    }
    return JumpOut(cpu, 0x9fcd, AT(KdcHleBallRoll));
}

/* $82:9FB2. With Stone, Needle, Parasol or a frozen ball the step ends here. */
static RecompReturn SpinnerRolled(CpuState *cpu) {
    LdaAbs(cpu, 0x9fb2, ACTIVE_EFFECT);
    CmpImm(cpu, 0x9fb5, STONE);
    if (!Bne(cpu, 0x9fb8)) {
        return Rtl(cpu, 0x9fba);
    }
    CmpImm(cpu, 0x9fbb, NEEDLE);
    if (!Bne(cpu, 0x9fbe)) {
        return Rtl(cpu, 0x9fc0);
    }
    CmpImm(cpu, 0x9fc1, PARASOL);
    if (!Bne(cpu, 0x9fc4)) {
        return Rtl(cpu, 0x9fc6);
    }
    CmpImm(cpu, 0x9fc7, FROZEN);
    if (!Bne(cpu, 0x9fca)) {
        return Rtl(cpu, 0x9fcc);
    }
    return JumpOut(cpu, 0x9fcd, AT(KdcHleBallRoll));
}

/* $82:9FD1 */
static RecompReturn SpinnerFly74(CpuState *cpu) {
    LdaAbs(cpu, 0x9fd1, SPINNERS_ON);
    if (Bne(cpu, 0x9fd4)) return SpinnerFly70(cpu);
    return JumpOut(cpu, 0x9fd6, AT(KdcHleBallLanding));
}

/* $82:9FDA */
static RecompReturn SpinnerFly78(CpuState *cpu) {
    LdaAbs(cpu, 0x9fda, SPINNERS_ON);
    if (Beq(cpu, 0x9fdd)) return SpinnerFly70(cpu);
    return JumpOut(cpu, 0x9fdf, AT(KdcHleBallLanding));
}

/* $82:9FE3 */
static RecompReturn SpinnerFly70(CpuState *cpu) {
    LdaLong(cpu, 0x9fe3, SPINNER_PULL_AIR);
    LdxImm(cpu, 0x9fe7, 0);
    JmpAbs(cpu, 0x9fea);
    return SpinnerFly(cpu);
}

/* $82:9FED */
static RecompReturn SpinnerFly76(CpuState *cpu) {
    LdaAbs(cpu, 0x9fed, SPINNERS_ON);
    if (Bne(cpu, 0x9ff0)) return SpinnerFly72(cpu);
    return JumpOut(cpu, 0x9ff2, AT(KdcHleBallLanding));
}

/* $82:9FF6 */
static RecompReturn SpinnerFly7A(CpuState *cpu) {
    LdaAbs(cpu, 0x9ff6, SPINNERS_ON);
    if (Beq(cpu, 0x9ff9)) return SpinnerFly72(cpu);
    return JumpOut(cpu, 0x9ffb, AT(KdcHleBallLanding));
}

/* $82:9FFF */
static RecompReturn SpinnerFly72(CpuState *cpu) {
    LdaLong(cpu, 0x9fff, SPINNER_PUSH_AIR);
    LdxImm(cpu, 0xa003, 0);
    Bra(cpu, 0xa006);
    return SpinnerFly(cpu);
}

/* $82:A008 */
static RecompReturn SpinnerFly75(CpuState *cpu) {
    LdaAbs(cpu, 0xa008, SPINNERS_ON);
    if (Bne(cpu, 0xa00b)) return SpinnerFly71(cpu);
    return JumpOut(cpu, 0xa00d, AT(KdcHleBallLanding));
}

/* $82:A011 */
static RecompReturn SpinnerFly79(CpuState *cpu) {
    LdaAbs(cpu, 0xa011, SPINNERS_ON);
    if (Beq(cpu, 0xa014)) return SpinnerFly71(cpu);
    return JumpOut(cpu, 0xa016, AT(KdcHleBallLanding));
}

/* $82:A01A */
static RecompReturn SpinnerFly71(CpuState *cpu) {
    LdaLong(cpu, 0xa01a, SPINNER_PULL_AIR);
    LdxImm(cpu, 0xa01e, 0xffff);
    Bra(cpu, 0xa021);
    return SpinnerFly(cpu);
}

/* $82:A023 */
static RecompReturn SpinnerFly77(CpuState *cpu) {
    LdaAbs(cpu, 0xa023, SPINNERS_ON);
    if (Bne(cpu, 0xa026)) return SpinnerFly73(cpu);
    return JumpOut(cpu, 0xa028, AT(KdcHleBallLanding));
}

/* $82:A02C */
static RecompReturn SpinnerFly7B(CpuState *cpu) {
    LdaAbs(cpu, 0xa02c, SPINNERS_ON);
    if (Beq(cpu, 0xa02f)) return SpinnerFly73(cpu);
    return JumpOut(cpu, 0xa031, AT(KdcHleBallLanding));
}

/* $82:A035 */
static RecompReturn SpinnerFly73(CpuState *cpu) {
    LdaLong(cpu, 0xa035, SPINNER_PUSH_AIR);
    LdxImm(cpu, 0xa039, 0xffff);
    JmpAbs(cpu, 0xa03c);
    return SpinnerFly(cpu);
}

/* $82:A03F. A = strength, X = direction. */
static RecompReturn SpinnerFly(CpuState *cpu) {
    enum { STRENGTH = 0x00, COUNTER = 0x02 };
    StaDp(cpu, 0xa03f, STRENGTH);
    StxDp(cpu, 0xa041, COUNTER);
    CompareLong(cpu, 0xa043, Z_LEVEL, FLOOR_LEVEL, Z_FRACTION, FLOOR_FRACTION);
    if (!Bcs(cpu, 0xa051)) {
        GUEST_CALL(JsrBody(cpu, 0xa053, SpinnerDiscTest));
        CmpImm(cpu, 0xa056, 0);
        if (!Beq(cpu, 0xa059)) {
            LdaDp(cpu, 0xa05b, STRENGTH);
            LdxAbs(cpu, 0xa05d, ACTIVE_EFFECT);
            CpxImm(cpu, 0xa060, FIREBALL);
            if (!Beq(cpu, 0xa063)) {
                CpxImm(cpu, 0xa065, WHEEL);
                if (!Beq(cpu, 0xa068)) {
                    CpxImm(cpu, 0xa06a, TORNADO);
                    if (!Bne(cpu, 0xa06d)) {
                        LsrA(cpu, 0xa06f);
                    }
                    LdxDp(cpu, 0xa070, COUNTER);
                    if (!Bne(cpu, 0xa072)) {
                        GUEST_CALL(JsrBody(cpu, 0xa074, SpinClockwise));
                        return JumpOut(cpu, 0xa077, AT(KdcHleBallLandingContact));
                    }
                    GUEST_CALL(JsrBody(cpu, 0xa07b, SpinCounter));
                    return JumpOut(cpu, 0xa07e, AT(KdcHleBallLandingContact));
                }
            }
        }
    }
    return JumpOut(cpu, 0xa082, AT(KdcHleBallLanding));
}

/* $82:A086. Zero outside the disc, from a 32 by 32 bitmap of a quarter of it. */
static RecompReturn SpinnerDiscTest(CpuState *cpu) {
    LdaAbs(cpu, 0xa086, X_FRACTION);
    StaDp(cpu, 0xa089, SPOT_X);
    LdaAbs(cpu, 0xa08b, Y_FRACTION);
    StaDp(cpu, 0xa08e, SPOT_Y);
    return SpinnerDiscAt(cpu);
}

/* $82:A090 */
static RecompReturn SpinnerDiscAt(CpuState *cpu) {
    enum { MASK_COLUMN = 0xb0, MASK_BYTE = 0xb6, MASK_ROW = 0xba };
    LdaDp(cpu, 0xa090, SPOT_Y);
    Sec(cpu, 0xa092);
    SbcImm(cpu, 0xa093, 0x8000);
    NegateIfMinus(cpu, 0xa096);
    Xba(cpu, 0xa09c);
    AndImm(cpu, 0xa09d, 0x00ff);
    LsrA(cpu, 0xa0a0);
    AslA(cpu, 0xa0a1);
    AslA(cpu, 0xa0a2);
    AslA(cpu, 0xa0a3);
    StaDp(cpu, 0xa0a4, MASK_ROW);
    LdaDp(cpu, 0xa0a6, SPOT_X);
    Sec(cpu, 0xa0a8);
    SbcImm(cpu, 0xa0a9, 0x8000);
    NegateIfMinus(cpu, 0xa0ac);
    Xba(cpu, 0xa0b2);
    AndImm(cpu, 0xa0b3, 0x00ff);
    LsrA(cpu, 0xa0b6);
    StaDp(cpu, 0xa0b7, MASK_COLUMN);
    LsrA(cpu, 0xa0b9);
    LsrA(cpu, 0xa0ba);
    LsrA(cpu, 0xa0bb);
    Clc(cpu, 0xa0bc);
    AdcDp(cpu, 0xa0bd, MASK_ROW);
    Tax(cpu, 0xa0bf);
    LdaLongX(cpu, 0xa0c0, SPINNER_DISC);
    AndImm(cpu, 0xa0c4, 0x00ff);
    StaDp(cpu, 0xa0c7, MASK_BYTE);
    LdaDp(cpu, 0xa0c9, MASK_COLUMN);
    AndImm(cpu, 0xa0cb, 7);
    Tax(cpu, 0xa0ce);
    LdaLongX(cpu, 0xa0cf, BIT_MASKS);
    AndImm(cpu, 0xa0d3, 0x00ff);
    AndDp(cpu, 0xa0d6, MASK_BYTE);
    return Rts(cpu, 0xa0d8);
}

/* $82:A0D9 */
static RecompReturn SpinClockwise(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa0d9, SpinnerForce));
    Txa(cpu, 0xa0dc);
    NegateA(cpu, 0xa0dd);
    Clc(cpu, 0xa0e1);
    AdcAbs(cpu, 0xa0e2, VELOCITY_X);
    StaAbs(cpu, 0xa0e5, VELOCITY_X);
    Tya(cpu, 0xa0e8);
    NegateA(cpu, 0xa0e9);
    Clc(cpu, 0xa0ed);
    AdcAbs(cpu, 0xa0ee, VELOCITY_Y);
    StaAbs(cpu, 0xa0f1, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0xa0f4, AT(KdcHleBallHeadingUpdate)));
    return Rts(cpu, 0xa0f8);
}

/* $82:A0F9 */
static RecompReturn SpinCounter(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa0f9, SpinnerForce));
    Txa(cpu, 0xa0fc);
    Clc(cpu, 0xa0fd);
    AdcAbs(cpu, 0xa0fe, VELOCITY_X);
    StaAbs(cpu, 0xa101, VELOCITY_X);
    Tya(cpu, 0xa104);
    Clc(cpu, 0xa105);
    AdcAbs(cpu, 0xa106, VELOCITY_Y);
    StaAbs(cpu, 0xa109, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0xa10c, AT(KdcHleBallHeadingUpdate)));
    return Rts(cpu, 0xa110);
}

/* $82:A111. (X, Y) = strength A, scaled by the distance from the center, at a right angle
 * to the direction to it. */
static RecompReturn SpinnerForce(CpuState *cpu) {
    enum {
        FORCE = 0x04, ACROSS_X = 0x06, ACROSS_Y = 0x08, DIRECTION = 0x0a, OFFSET_X = 0x0c,
        OFFSET_Y = 0x0e,
    };
    StaDp(cpu, 0xa111, FORCE);
    LdaAbs(cpu, 0xa113, Y_FRACTION);
    EorImm(cpu, 0xa116, 0x8000);
    StaDp(cpu, 0xa119, OFFSET_Y);
    Tax(cpu, 0xa11b);
    LdaAbs(cpu, 0xa11c, X_FRACTION);
    EorImm(cpu, 0xa11f, 0x8000);
    StaDp(cpu, 0xa122, OFFSET_X);
    GUEST_CALL(JslGuest(cpu, 0xa124, AT(KdcHleDirection)));
    StaDp(cpu, 0xa128, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xa12a, AT(KdcHleSine)));
    NegateA(cpu, 0xa12e);
    StaDp(cpu, 0xa132, ACROSS_X);
    LdaDp(cpu, 0xa134, DIRECTION);
    GUEST_CALL(JslGuest(cpu, 0xa136, AT(KdcHleCosine)));
    StaDp(cpu, 0xa13a, ACROSS_Y);
    LdaDp(cpu, 0xa13c, OFFSET_X);
    if (!Bpl(cpu, 0xa13e)) {
        NegateA(cpu, 0xa140);
        StaDp(cpu, 0xa144, OFFSET_X);
    }
    LdaDp(cpu, 0xa146, OFFSET_Y);
    NegateIfMinus(cpu, 0xa148);
    Clc(cpu, 0xa14e);
    AdcDp(cpu, 0xa14f, OFFSET_X);
    LdxDp(cpu, 0xa151, FORCE);
    GUEST_CALL(JslGuest(cpu, 0xa153, AT(KdcHleMultiplyMixed)));
    LdaAbs(cpu, 0xa157, PRODUCT_HIGH);
    StaDp(cpu, 0xa15a, FORCE);
    LdxDp(cpu, 0xa15c, ACROSS_X);
    GUEST_CALL(JslGuest(cpu, 0xa15e, AT(KdcHleMultiplySigned)));
    LdaAbs(cpu, 0xa162, PRODUCT_HIGH);
    StaDp(cpu, 0xa165, ACROSS_X);
    LdaDp(cpu, 0xa167, FORCE);
    LdxDp(cpu, 0xa169, ACROSS_Y);
    GUEST_CALL(JslGuest(cpu, 0xa16b, AT(KdcHleMultiplySigned)));
    LdyAbs(cpu, 0xa16f, PRODUCT_HIGH);
    LdxDp(cpu, 0xa172, ACROSS_X);
    return Rts(cpu, 0xa174);
}

/* ---- Spinner switch ---------------------------------------------------------------- */

/* $82:A175. Kinds $5A and $5B. */
static RecompReturn SpinnerSwitchRoll(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa175, SpinnerSwitchTest));
    if (!Bmi(cpu, 0xa178)) {
        LdaAbs(cpu, 0xa17a, CELL);
        CmpAbs(cpu, 0xa17d, OLD_CELL);
        if (!Bne(cpu, 0xa180)) {
            LdaAbs(cpu, 0xa182, ON_SPINNER_SWITCH);
            if (!Beq(cpu, 0xa185)) {
                Bra(cpu, 0xa187);
                return JumpOut(cpu, 0xa1ad, AT(KdcHleBallRoll));
            }
        }
        LdaAbs(cpu, 0xa189, SPINNERS_ON);
        EorImm(cpu, 0xa18c, 1);
        StaAbs(cpu, 0xa18f, SPINNERS_ON);
        LdaImm(cpu, 0xa192, 0x006b);
        GUEST_CALL(JslGuest(cpu, 0xa195, AT(KdcHleSoundEffectPlay)));
        LdaImm(cpu, 0xa199, SWITCH_SPINNER);
        return GuestResumeOriginal(cpu, 0xa19c);  /* SwitchTilesLoad */
    }
    StzAbs(cpu, 0xa1aa, ON_SPINNER_SWITCH);
    return JumpOut(cpu, 0xa1ad, AT(KdcHleBallRoll));
}

/* After the switch's new tiles are uploaded. */
static RecompReturn SpinnerSwitchRollHit(CpuState *cpu) {
    IncAbs(cpu, 0xa1a0, ON_SPINNER_SWITCH);
    GUEST_CALL(JsrBody(cpu, 0xa1a3, SpinnerWakeOther));
    return JumpOut(cpu, 0xa1a6, AT(KdcHleBallRoll));
}

/* $82:A1B1 */
static RecompReturn SpinnerSwitchLand(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa1b1, SpinnerSwitchTest));
    if (!Bmi(cpu, 0xa1b4)) {
        CompareLong(cpu, 0xa1b6, Z_LEVEL, FLOOR_LEVEL, Z_FRACTION, FLOOR_FRACTION);
        if (Bcs(cpu, 0xa1c4)) return JumpOut(cpu, 0xa1f9, AT(KdcHleBallLanding));
        LdaAbs(cpu, 0xa1c6, CELL);
        CmpAbs(cpu, 0xa1c9, OLD_CELL);
        if (!Bne(cpu, 0xa1cc)) {
            LdaAbs(cpu, 0xa1ce, ON_SPINNER_SWITCH);
            if (!Beq(cpu, 0xa1d1)) {
                Bra(cpu, 0xa1d3);
                return JumpOut(cpu, 0xa1f9, AT(KdcHleBallLanding));
            }
        }
        LdaAbs(cpu, 0xa1d5, SPINNERS_ON);
        EorImm(cpu, 0xa1d8, 1);
        StaAbs(cpu, 0xa1db, SPINNERS_ON);
        LdaImm(cpu, 0xa1de, 0x006b);
        GUEST_CALL(JslGuest(cpu, 0xa1e1, AT(KdcHleSoundEffectPlay)));
        LdaImm(cpu, 0xa1e5, SWITCH_SPINNER);
        return GuestResumeOriginal(cpu, 0xa1e8);  /* SwitchTilesLoad */
    }
    StzAbs(cpu, 0xa1f6, ON_SPINNER_SWITCH);
    return JumpOut(cpu, 0xa1f9, AT(KdcHleBallLanding));
}

/* After the switch's new tiles are uploaded. */
static RecompReturn SpinnerSwitchLandHit(CpuState *cpu) {
    IncAbs(cpu, 0xa1ec, ON_SPINNER_SWITCH);
    GUEST_CALL(JsrBody(cpu, 0xa1ef, SpinnerWakeOther));
    return JumpOut(cpu, 0xa1f2, AT(KdcHleBallLanding));
}

/* $82:A1FD. Minus where the ball is not on the switch. */
static RecompReturn SpinnerSwitchTest(CpuState *cpu) {
    LdaAbs(cpu, 0xa1fd, X_FRACTION);
    Sec(cpu, 0xa200);
    SbcImm(cpu, 0xa201, 0x4000);
    if (!Bmi(cpu, 0xa204)) {
        LdaAbs(cpu, 0xa206, Y_FRACTION);
        Sec(cpu, 0xa209);
        SbcImm(cpu, 0xa20a, 0x4000);
    }
    return Rts(cpu, 0xa20d);
}

/* $82:A20E. A ball resting on a spinner that starts loses its spin and moves. */
static RecompReturn SpinnerWakeOther(CpuState *cpu) {
    LdaAbs(cpu, 0xa20e, TWO_PLAYER);
    if (!Beq(cpu, 0xa211)) {
        LdxAbs(cpu, 0xa213, WAITING_PLAYER);
        LdaAbsX(cpu, 0xa216, PLAYER_CELL);
        Tay(cpu, 0xa219);
        LdaAbsY(cpu, 0xa21a, CELL_FLOOR_KINDS);
        AndImm(cpu, 0xa21d, 0x00ff);
        CmpImm(cpu, 0xa220, KIND_SWITCHED_SPINNER);
        if (!Bcc(cpu, 0xa223)) {
            CmpImm(cpu, 0xa225, KIND_SWITCHED_SPINNER_END);
            if (!Bcs(cpu, 0xa228)) {
                LdaAbsX(cpu, 0xa22a, PLAYER_X_FRACTION);
                StaDp(cpu, 0xa22d, SPOT_X);
                LdaAbsX(cpu, 0xa22f, PLAYER_Y_FRACTION);
                StaDp(cpu, 0xa232, SPOT_Y);
                GUEST_CALL(JsrBody(cpu, 0xa234, SpinnerDiscAt));
                if (!Beq(cpu, 0xa237)) {
                    LdxAbs(cpu, 0xa239, WAITING_PLAYER);
                    LdaAbsX(cpu, 0xa23c, PLAYER_STOPPED);
                    if (!Beq(cpu, 0xa23f)) {
                        StzAbsX(cpu, 0xa241, PLAYER_STOPPED);
                        LdaAbsX(cpu, 0xa244, PLAYER_EFFECT);
                        CmpImm(cpu, 0xa247, STONE);
                        if (!Beq(cpu, 0xa24a)) {
                            CmpImm(cpu, 0xa24c, NEEDLE);
                            if (!Beq(cpu, 0xa24f)) {
                                CmpImm(cpu, 0xa251, FROZEN);
                                if (!Beq(cpu, 0xa254)) {
                                    LdaImm(cpu, 0xa256, POSE_ROLLING);
                                    StaAbsX(cpu, 0xa259, PLAYER_POSE);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return Rts(cpu, 0xa25c);
}

/* ---- Sun and moon switch ----------------------------------------------------------- */

/* $82:A25D. Kinds $58 and $59, the sun and moon switch. */
static RecompReturn SkySwitchLand(CpuState *cpu) {
    LdxAbs(cpu, 0xa25d, LIVE_PLAYER);
    LdaAbsX(cpu, 0xa260, PLAYER_SKY_SWITCH);
    if (!Bne(cpu, 0xa263)) {
        LdaAbs(cpu, 0xa265, SKY_SWITCH_USES);
        if (!Bne(cpu, 0xa268)) {
            JmpAbs(cpu, 0xa26a);
        } else {
            LdaAbs(cpu, 0xa26d, VELOCITY_Z);
            if (!Bpl(cpu, 0xa270)) {
                CompareFloorToBall(cpu, 0xa272);
                if (!Bcc(cpu, 0xa280)) {
                    GUEST_CALL(JsrBody(cpu, 0xa282, SwitchInside));
                    if (!Bne(cpu, 0xa285)) {
                        LdaAbs(cpu, 0xa287, ACTIVE_EFFECT);
                        CmpImm(cpu, 0xa28a, PARASOL);
                        if (Beq(cpu, 0xa28d)) return SkySwitchPressed(cpu);
                        CmpImm(cpu, 0xa28f, UFO);
                        if (Beq(cpu, 0xa292)) return SkySwitchPressed(cpu);
                        LdaAbs(cpu, 0xa294, VELOCITY_Z);
                        CmpImm(cpu, 0xa297, 0xfdc0);
                        if (Bcc(cpu, 0xa29a)) return SkySwitchPressed(cpu);
                        LdxAbs(cpu, 0xa29c, LIVE_PLAYER);
                        LdaImm(cpu, 0xa29f, 1);
                        StaAbsX(cpu, 0xa2a2, PLAYER_ON_FLOOR);
                        StaAbsX(cpu, 0xa2a5, PLAYER_ON_SKY_SWITCH);
                        Bra(cpu, 0xa2a8);
                        return JumpOut(cpu, 0xa2b6, AT(KdcHleBallLanding));
                    }
                    LdxAbs(cpu, 0xa2ba, LIVE_PLAYER);
                    StzAbsX(cpu, 0xa2bd, PLAYER_ON_FLOOR);
                }
            }
        }
        return JumpOut(cpu, 0xa2c0, AT(KdcHleBallLanding));
    }
    LdaAbs(cpu, 0xa2c4, VELOCITY_Z);
    CmpImm(cpu, 0xa2c7, 0x0700);
    if (!Bcc(cpu, 0xa2ca)) {
        GUEST_CALL(JsrBody(cpu, 0xa2cc, PlainOrSpark));
        if (!Bne(cpu, 0xa2cf)) {
            LdaAbs(cpu, 0xa2d1, SURFACE);
            StaAbs(cpu, 0xa2d4, STOP_REASON);
            LdaImm(cpu, 0xa2d7, 0x000c);
            LdxAbs(cpu, 0xa2da, LIVE_PLAYER);
            StaAbsX(cpu, 0xa2dd, PLAYER_POSE);
        }
    }
    GUEST_CALL(JsrBody(cpu, 0xa2e0, SkyChange));
    return SkySwitchLandChanged(cpu);
}

/* $82:A2AA */
static RecompReturn SkySwitchPressed(CpuState *cpu) {
    LdxAbs(cpu, 0xa2aa, LIVE_PLAYER);
    IncAbsX(cpu, 0xa2ad, PLAYER_SKY_SWITCH);
    IncAbs(cpu, 0xa2b0, STOP_DISABLED);
    DecAbs(cpu, 0xa2b3, SKY_SWITCH_USES);
    return JumpOut(cpu, 0xa2b6, AT(KdcHleBallLanding));
}

/* After SkyChange: a ball without an ability, or with Spark, rolls again. */
static RecompReturn SkySwitchLandChanged(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa2e3, PlainOrSpark));
    if (!Bne(cpu, 0xa2e6)) {
        LdxAbs(cpu, 0xa2e8, LIVE_PLAYER);
        LdaImm(cpu, 0xa2eb, POSE_ROLLING);
        StaAbsX(cpu, 0xa2ee, PLAYER_POSE);
    }
    return JumpOut(cpu, 0xa2f1, AT(KdcHleBallLanding));
}

/* $82:A2F5 */
static RecompReturn SkySwitchRoll(CpuState *cpu) {
    LdxAbs(cpu, 0xa2f5, LIVE_PLAYER);
    LdaAbsX(cpu, 0xa2f8, PLAYER_SKY_SWITCH);
    if (!Bne(cpu, 0xa2fb)) {
        LdaAbs(cpu, 0xa2fd, SKY_SWITCH_USES);
        if (Beq(cpu, 0xa300)) return JumpOut(cpu, 0xa331, AT(KdcHleBallRoll));
        GUEST_CALL(JsrBody(cpu, 0xa302, SwitchInside));
        if (!Beq(cpu, 0xa305)) {
            LdxAbs(cpu, 0xa307, LIVE_PLAYER);
            StzAbsX(cpu, 0xa30a, PLAYER_ON_SKY_SWITCH);
            Bra(cpu, 0xa30d);
            return JumpOut(cpu, 0xa331, AT(KdcHleBallRoll));
        }
        LdxAbs(cpu, 0xa30f, LIVE_PLAYER);
        LdaAbsX(cpu, 0xa312, PLAYER_ON_SKY_SWITCH);
        if (Bne(cpu, 0xa315)) return JumpOut(cpu, 0xa331, AT(KdcHleBallRoll));
        IncAbsX(cpu, 0xa317, PLAYER_SKY_SWITCH);
        DecAbs(cpu, 0xa31a, SKY_SWITCH_USES);
        Bra(cpu, 0xa31d);
    } else {
        LdaImm(cpu, 0xa31f, 1);
        LdxAbs(cpu, 0xa322, LIVE_PLAYER);
        StaAbsX(cpu, 0xa325, PLAYER_ON_SKY_SWITCH);
        StaAbs(cpu, 0xa328, SKY_CHANGE_STEP);
        StaAbs(cpu, 0xa32b, SKY_CHANGING);
        GUEST_CALL(JsrBody(cpu, 0xa32e, SkyChange));
    }
    return JumpOut(cpu, 0xa331, AT(KdcHleBallRoll));
}

/* $82:A335 */
static RecompReturn SkyChange(CpuState *cpu) {
    StzAbsX(cpu, 0xa335, PLAYER_SKY_SWITCH);
    LdaAbs(cpu, 0xa338, IS_NIGHT);
    EorImm(cpu, 0xa33b, 1);
    StaAbs(cpu, 0xa33e, IS_NIGHT);
    LdaImm(cpu, 0xa341, SWITCH_SKY);
    return GuestResumeOriginal(cpu, 0xa344);  /* SwitchTilesLoad */
}

/* After the switch's new tiles are uploaded: start to decode the new sky. */
static RecompReturn SkyChangeDecode(CpuState *cpu) {
    LdaImm(cpu, 0xa348, 0x006a);
    GUEST_CALL(JslGuest(cpu, 0xa34b, AT(KdcHleSoundEffectPlay)));
    LdaImm(cpu, 0xa34f, BACKDROP_SKY_CHANGE);
    return GuestResumeOriginal(cpu, 0xa352);  /* BackdropDecodeStart */
}

/* Ten frames before the figure. */
static RecompReturn SkyChangePause(CpuState *cpu) {
    LdaImm(cpu, 0xa356, 0x000a);
    return GuestResumeOriginal(cpu, 0xa359);
}

/* After the pause. */
static RecompReturn SkyChangeShowFigure(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa35d, SkyChangeStart));
    return SkyChangeFigureShown(cpu);
}

/* The figure clears SKY_CHANGE_STEP when it is done. */
static RecompReturn SkyChangeFigureShown(CpuState *cpu) {
    IncAbs(cpu, 0xa360, SKY_CHANGE_STEP);
    return GuestResumeOriginal(cpu, 0xa363);
}

/* Once a frame until then; then put the sprite tiles of the course back. */
static RecompReturn SkyChangeWait(CpuState *cpu) {
    LdaAbs(cpu, 0xa367, SKY_CHANGE_STEP);
    if (Bne(cpu, 0xa36a)) return GuestResumeOriginal(cpu, 0xa363);
    LdaImm(cpu, 0xa36c, GRAPHICS_COURSE_PART);
    return GuestResumeOriginal(cpu, 0xa36f);  /* GraphicsLoad */
}

/* After the tiles: the ordinary effect colors. */
static RecompReturn SkyChangeColorsBack(CpuState *cpu) {
    LdaImm(cpu, 0xa373, PALETTE_EFFECTS);
    return GuestResumeOriginal(cpu, 0xa376);  /* PaletteLoad */
}

/* 16 frames more. */
static RecompReturn SkyChangeLastPause(CpuState *cpu) {
    LdaImm(cpu, 0xa37a, 0x0010);
    return GuestResumeOriginal(cpu, 0xa37d);
}

/* After the last pause. */
static RecompReturn SkyChangeDone(CpuState *cpu) {
    StzAbs(cpu, 0xa381, SKY_CHANGING);
    return Rts(cpu, 0xa384);
}

/* $82:A385. X and Z: 0 inside, -1 outside. */
static RecompReturn SwitchInside(CpuState *cpu) {
    LdxImm(cpu, 0xa385, 0);
    if (WithinCell(cpu, 0xa388, 0x4800, 0xb7ff, 0x4800, 0xb7ff)) {
        Inx(cpu, 0xa3a2);
    }
    Dex(cpu, 0xa3a3);
    return Rts(cpu, 0xa3a4);
}

/* $82:A3C0 */
static RecompReturn SkyChangeStart(CpuState *cpu) {
    LdaImm(cpu, 0xa3c0, GRAPHICS_SKY_CHANGE);
    return GuestResumeOriginal(cpu, 0xa3c3);  /* GraphicsLoad */
}

/* After the tiles of the sun and the moon: their colors. */
static RecompReturn SkyChangeStartColors(CpuState *cpu) {
    LdaImm(cpu, 0xa3c7, PALETTE_SKY_CHANGE);
    return GuestResumeOriginal(cpu, 0xa3ca);  /* PaletteLoad */
}

/* After the colors: create the figure. */
static RecompReturn SkyChangeStartFigure(CpuState *cpu) {
    LdxImm(cpu, 0xa3ce, 0x00f8);
    LdyImm(cpu, 0xa3d1, 0x0090);
    LdaImm(cpu, 0xa3d4, TASK_SKY_FIGURE);
    GUEST_CALL(JslGuest(cpu, 0xa3d7, AT(KdcHleTaskCreateScreen)));
    LdaAbs(cpu, 0xa3db, IS_NIGHT);
    StaAbsY(cpu, 0xa3de, SKY_FIGURE_NIGHT);
    return Rts(cpu, 0xa3e1);
}

/* $82:A3E2 */
static RecompReturn PlainOrSpark(CpuState *cpu) {
    LdaAbs(cpu, 0xa3e2, ACTIVE_EFFECT);
    if (!Beq(cpu, 0xa3e5)) {
        CmpImm(cpu, 0xa3e7, SPARK);
    }
    return Rts(cpu, 0xa3ea);
}

/* ---- Water switch ------------------------------------------------------------------ */

/* $82:A3EB. Kinds $5C and $5D. */
static RecompReturn WaterSwitchLand(CpuState *cpu) {
    CompareFloorToBall(cpu, 0xa3eb);
    if (!Bcc(cpu, 0xa3f9)) {
        GUEST_CALL(JsrBody(cpu, 0xa3fb, WaterSwitchInside));
        if (!Bcc(cpu, 0xa3fe)) {
            LdxAbs(cpu, 0xa400, LIVE_PLAYER);
            LdaAbsX(cpu, 0xa403, PLAYER_ON_FLOOR);
            if (Bne(cpu, 0xa406)) return JumpOut(cpu, 0xa43a, AT(KdcHleBallLanding));
            LdaAbs(cpu, 0xa408, VELOCITY_Z);
            CmpImm(cpu, 0xa40b, 0xfdc0);
            if (Bcs(cpu, 0xa40e)) return JumpOut(cpu, 0xa43a, AT(KdcHleBallLanding));
            CmpImm(cpu, 0xa410, 0xf700);
            if (!Bcs(cpu, 0xa413)) {
                GUEST_CALL(JsrBody(cpu, 0xa415, PlainOrSpark));
                if (!Bne(cpu, 0xa418)) {
                    LdaAbs(cpu, 0xa41a, SURFACE);
                    StaAbs(cpu, 0xa41d, STOP_REASON);
                    LdaImm(cpu, 0xa420, 0x000c);
                    LdxAbs(cpu, 0xa423, LIVE_PLAYER);
                    StaAbsX(cpu, 0xa426, PLAYER_POSE);
                    IncAbs(cpu, 0xa429, STOP_DISABLED);
                }
            }
            IncAbsX(cpu, 0xa42c, PLAYER_ON_FLOOR);
            GUEST_CALL(JsrBody(cpu, 0xa42f, WaterToggle));
            return WaterSwitchLandDone(cpu);
        }
    }
    LdxAbs(cpu, 0xa434, LIVE_PLAYER);
    StzAbsX(cpu, 0xa437, PLAYER_ON_FLOOR);
    return JumpOut(cpu, 0xa43a, AT(KdcHleBallLanding));
}

/* After WaterToggle. */
static RecompReturn WaterSwitchLandDone(CpuState *cpu) {
    Bra(cpu, 0xa432);
    return JumpOut(cpu, 0xa43a, AT(KdcHleBallLanding));
}

/* $82:A43E */
static RecompReturn WaterSwitchRoll(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa43e, WaterSwitchInside));
    if (!Bcc(cpu, 0xa441)) {
        LdxAbs(cpu, 0xa443, LIVE_PLAYER);
        LdaAbsX(cpu, 0xa446, PLAYER_ON_FLOOR);
        if (Bne(cpu, 0xa449)) return JumpOut(cpu, 0xa459, AT(KdcHleBallRoll));
        IncAbsX(cpu, 0xa44b, PLAYER_ON_FLOOR);
        GUEST_CALL(JsrBody(cpu, 0xa44e, WaterToggle));
        return WaterSwitchRollDone(cpu);
    }
    LdxAbs(cpu, 0xa453, LIVE_PLAYER);
    StzAbsX(cpu, 0xa456, PLAYER_ON_FLOOR);
    return JumpOut(cpu, 0xa459, AT(KdcHleBallRoll));
}

/* After WaterToggle. */
static RecompReturn WaterSwitchRollDone(CpuState *cpu) {
    Bra(cpu, 0xa451);
    return JumpOut(cpu, 0xa459, AT(KdcHleBallRoll));
}

/* $82:A45D. Drain or fill every pool. A ball waiting in one of them ends up on the bed, or
 * under water again. */
static RecompReturn WaterToggle(CpuState *cpu) {
    LdaAbs(cpu, 0xa45d, WATER_OFF);
    EorImm(cpu, 0xa460, 1);
    StaAbs(cpu, 0xa463, WATER_OFF);
    LdaImm(cpu, 0xa466, SWITCH_WATER);
    return GuestResumeOriginal(cpu, 0xa469);  /* SwitchTilesLoad */
}

/* After the switch's new tiles are uploaded. */
static RecompReturn WaterToggleOtherBall(CpuState *cpu) {
    LdaImm(cpu, 0xa46d, 0x006a);
    GUEST_CALL(JslGuest(cpu, 0xa470, AT(KdcHleSoundEffectPlay)));
    LdaAbs(cpu, 0xa474, TWO_PLAYER);
    if (Beq(cpu, 0xa477)) return WaterDissolve(cpu);
    LdaAbs(cpu, 0xa479, WATER_OFF);
    if (!Beq(cpu, 0xa47c)) {
        LdxAbs(cpu, 0xa47e, OTHER_PLAYER);
        StzAbsX(cpu, 0xa481, PLAYER_IN_WATER);
        LdaLong(cpu, 0xa484, EFFECT_GRAVITY);
        StaAbsX(cpu, 0xa488, PLAYER_GRAVITY);
        StzAbsX(cpu, 0xa48b, PLAYER_HIT_EFFECT_OBJECT);
        LdaImm(cpu, 0xa48e, 0);
        StaAbsX(cpu, 0xa491, PLAYER_EFFECT);
        StaAbsX(cpu, 0xa494, PLAYER_LAST_EFFECT);
        LdaImm(cpu, 0xa497, POSE_ROLLING);
        StaAbsX(cpu, 0xa49a, PLAYER_POSE);
        StzAbsX(cpu, 0xa49d, PLAYER_REACTION);
        JmpAbs(cpu, 0xa4a0);
        return WaterDissolve(cpu);
    }
    LdxAbs(cpu, 0xa4a3, OTHER_PLAYER);
    LdaAbsX(cpu, 0xa4a6, PLAYER_FLOOR_KIND);
    CmpImm(cpu, 0xa4a9, KIND_WATER);
    if (Bcc(cpu, 0xa4ac)) return WaterDissolve(cpu);
    CmpImm(cpu, 0xa4ae, KIND_WATER_END);
    if (Bcs(cpu, 0xa4b1)) return WaterDissolve(cpu);
    StzAbsX(cpu, 0xa4b3, PLAYER_IN_WATER);
    GUEST_CALL(JslBody(cpu, 0xa4b6, SavedWaterHeight));
    LdxAbs(cpu, 0xa4ba, OTHER_PLAYER);
    LdaAbs(cpu, 0xa4bd, WATER_LEVEL);
    CmpAbsX(cpu, 0xa4c0, PLAYER_Z_LEVEL);
    if (!Bne(cpu, 0xa4c3)) {
        LdaAbs(cpu, 0xa4c5, WATER_FRACTION);
        CmpAbsX(cpu, 0xa4c8, PLAYER_Z_FRACTION);
    }
    if (Bcc(cpu, 0xa4cb)) return WaterDissolve(cpu);
    LdaImm(cpu, 0xa4cd, 1);
    StaAbsX(cpu, 0xa4d0, PLAYER_IN_WATER);
    StaAbsX(cpu, 0xa4d3, PLAYER_AIRBORNE);
    LdaAbs(cpu, 0xa4d6, WATER_FROZEN);
    if (Beq(cpu, 0xa4d9)) return WaterDissolve(cpu);
    LdaImm(cpu, 0xa4db, ICED_IN);
    return GuestResumeOriginal(cpu, 0xa4de);  /* ReactionStart */
}

/* $82:A4E2. Let the water's tiles vanish or appear pixel by pixel, a step per frame. After 20
 * steps load the other ball's colors. */
static RecompReturn WaterDissolve(CpuState *cpu) {
    LdaImm(cpu, 0xa4e2, 0x004a);
    LdxAbs(cpu, 0xa4e5, WATER_OFF);
    if (!Bne(cpu, 0xa4e8)) {
        LdaImm(cpu, 0xa4ea, 0x004b);
    }
    GUEST_CALL(JslGuest(cpu, 0xa4ed, AT(KdcHleSoundEffectPlay)));
    LdxImm(cpu, 0xa4f1, WATER_DISSOLVE);
    LdyImm(cpu, 0xa4f4, 0x0082);
    LdaAbs(cpu, 0xa4f7, WATER_OFF);
    EorImm(cpu, 0xa4fa, 1);
    return GuestResumeOriginal(cpu, 0xa4fd);  /* DissolveStart */
}

/* A = the slot of the dissolve. */
static RecompReturn WaterDissolveStarted(CpuState *cpu) {
    Tax(cpu, 0xa501);
    LdyImm(cpu, 0xa502, 0x0014);
    return WaterDissolveEarly(cpu);
}

/* $82:A505 */
static RecompReturn WaterDissolveEarly(CpuState *cpu) {
    Phy(cpu, 0xa505);
    Phx(cpu, 0xa506);
    LdaImm(cpu, 0xa507, 1);
    return GuestResumeOriginal(cpu, 0xa50a);
}

/* A frame later. */
static RecompReturn WaterDissolveEarlyStep(CpuState *cpu) {
    Plx(cpu, 0xa50e);
    return GuestResumeOriginal(cpu, 0xa50f);  /* DissolveStep */
}

/* After the step: 20 of them, then the other ball's colors, which depend on the water. */
static RecompReturn WaterDissolveEarlyCount(CpuState *cpu) {
    Ply(cpu, 0xa513);
    Dey(cpu, 0xa514);
    if (Bne(cpu, 0xa515)) return WaterDissolveEarly(cpu);
    Phx(cpu, 0xa517);
    LdaImm(cpu, 0xa518, PALETTE_BALL_ONE);
    LdxAbs(cpu, 0xa51b, OTHER_PLAYER_INDEX);
    if (!Beq(cpu, 0xa51e)) {
        LdaImm(cpu, 0xa520, PALETTE_BALL_TWO);
    }
    return GuestResumeOriginal(cpu, 0xa523);  /* PaletteLoad */
}

/* After the colors. */
static RecompReturn WaterDissolveColorsLoaded(CpuState *cpu) {
    Plx(cpu, 0xa527);
    return WaterDissolveLate(cpu);
}

/* $82:A528 */
static RecompReturn WaterDissolveLate(CpuState *cpu) {
    Phx(cpu, 0xa528);
    LdaImm(cpu, 0xa529, 1);
    return GuestResumeOriginal(cpu, 0xa52c);
}

/* A frame later. */
static RecompReturn WaterDissolveLateStep(CpuState *cpu) {
    Plx(cpu, 0xa530);
    return GuestResumeOriginal(cpu, 0xa531);  /* DissolveStep */
}

/* After the step: zero when it was the last one. */
static RecompReturn WaterDissolveLateTest(CpuState *cpu) {
    if (Bne(cpu, 0xa535)) return WaterDissolveLate(cpu);
    return Rts(cpu, 0xa537);
}

/* $82:A540 */
static RecompReturn WaterSwitchInside(CpuState *cpu) {
    if (WithinCell(cpu, 0xa540, 0x4800, 0xb800, 0x4800, 0xb800)) {
        Sec(cpu, 0xa55a);
        return Rts(cpu, 0xa55b);
    }
    Clc(cpu, 0xa55c);
    return Rts(cpu, 0xa55d);
}

/* ---- Spikes ------------------------------------------------------------------------ */

/* $82:A55E. Kind 5. */
static RecompReturn SpikesLand(CpuState *cpu) {
    LdaAbs(cpu, 0xa55e, ACTIVE_EFFECT);
    CmpImm(cpu, 0xa561, UFO);
    if (!Beq(cpu, 0xa564)) {
        CompareFloorToBall(cpu, 0xa566);
        if (Bcc(cpu, 0xa574)) return JumpOut(cpu, 0xa5ad, AT(KdcHleBallLanding));
        return SpikesRoll(cpu);
    }
    return JumpOut(cpu, 0xa5ad, AT(KdcHleBallLanding));
}

/* $82:A576. Spikes cost a tomato, unless the ball is a UFO. The rolling handler ends in
 * the airborne default too. */
static RecompReturn SpikesRoll(CpuState *cpu) {
    LdaAbs(cpu, 0xa576, ACTIVE_EFFECT);
    CmpImm(cpu, 0xa579, UFO);
    if (!Beq(cpu, 0xa57c)) {
        LdxAbs(cpu, 0xa57e, LIVE_PLAYER);
        LdaImm(cpu, 0xa581, FLUNG);
        StaAbsX(cpu, 0xa584, PLAYER_REACTION);
        IncAbsX(cpu, 0xa587, PLAYER_MISSES);
        Txa(cpu, 0xa58a);
        GUEST_CALL(JslBody(cpu, 0xa58b, HudEventHurt));
        StzAbs(cpu, 0xa58f, SPINNING);
        StzAbs(cpu, 0xa592, SPIN_X);
        StzAbs(cpu, 0xa595, SPIN_Y);
        LdaImm(cpu, 0xa598, PALETTE_BALL_ONE);
        Clc(cpu, 0xa59b);
        AdcAbs(cpu, 0xa59c, LIVE_PLAYER_INDEX);
        return GuestResumeOriginal(cpu, 0xa59f);  /* PaletteLoad */
    }
    return JumpOut(cpu, 0xa5ad, AT(KdcHleBallLanding));
}

/* After the ball's ordinary colors are loaded. */
static RecompReturn SpikesHit(CpuState *cpu) {
    LdaImm(cpu, 0xa5a3, 0x006f);
    StaAbs(cpu, 0xa5a6, CONTACT_SOUND);
    GUEST_CALL(JslGuest(cpu, 0xa5a9, AT(KdcHleObstacleImpactEffect)));
    return JumpOut(cpu, 0xa5ad, AT(KdcHleBallLanding));
}

/* ---- Boosters and arrows ----------------------------------------------------------- */

/* $82:A5B1. Kinds $18-$1B. */
static RecompReturn BoosterLand(CpuState *cpu) {
    LdaAbs(cpu, 0xa5b1, ACTIVE_EFFECT);
    CmpImm(cpu, 0xa5b4, UFO);
    if (!Beq(cpu, 0xa5b7)) {
        CompareFloorToBall(cpu, 0xa5b9);
        if (!Bcc(cpu, 0xa5c7)) {
            GUEST_CALL(JsrBody(cpu, 0xa5c9, BoosterTest));
            if (!Bmi(cpu, 0xa5cc)) {
                StzAbs(cpu, 0xa5ce, AIRBORNE);
                LdaAbs(cpu, 0xa5d1, FLOOR_FRACTION);
                StaAbs(cpu, 0xa5d4, Z_FRACTION);
                LdaAbs(cpu, 0xa5d7, FLOOR_LEVEL);
                StaAbs(cpu, 0xa5da, Z_LEVEL);
                StzAbs(cpu, 0xa5dd, VELOCITY_Z);
                Bra(cpu, 0xa5e0);
                return Boost(cpu);
            }
        }
    }
    return JumpOut(cpu, 0xa5e2, AT(KdcHleBallLanding));
}

/* $82:A5E6 */
static RecompReturn BoosterRoll(CpuState *cpu) {
    LdaAbs(cpu, 0xa5e6, ACTIVE_EFFECT);
    CmpImm(cpu, 0xa5e9, UFO);
    if (!Beq(cpu, 0xa5ec)) {
        GUEST_CALL(JsrBody(cpu, 0xa5ee, BoosterTest));
        if (Beq(cpu, 0xa5f1)) return Boost(cpu);
    }
    return JumpOut(cpu, 0xa5f3, AT(KdcHleBallRoll));
}

/* $82:A5F7. Add $300 along the booster, up to a speed of $2000. */
static RecompReturn Boost(CpuState *cpu) {
    StzAbs(cpu, 0xa5f7, BOOST_TIMER);
    LdxAbs(cpu, 0xa5fa, LIVE_PLAYER);
    LdaAbsX(cpu, 0xa5fd, PLAYER_ON_FLOOR);
    if (!Bne(cpu, 0xa600)) {
        IncAbsX(cpu, 0xa602, PLAYER_ON_FLOOR);
        LdaImm(cpu, 0xa605, 0x0011);
        StaAbs(cpu, 0xa608, CONTACT_SOUND);
        LdaImm(cpu, 0xa60b, TASK_BOOSTER_STARS);
        GUEST_CALL(JslGuest(cpu, 0xa60e, AT(KdcHleTaskCreate)));
        LdaAbs(cpu, 0xa612, LIVE_PLAYER);
        StaAbsY(cpu, 0xa615, TASK_PLAYER);
    }
    LdaAbs(cpu, 0xa618, FLOOR_KIND);
    Sec(cpu, 0xa61b);
    SbcImm(cpu, 0xa61c, KIND_BOOSTER);
    CmpImm(cpu, 0xa61f, 4);
    if (Bcs(cpu, 0xa622)) return GuestResumeOriginal(cpu, 0xa622);  /* hangs */
    AslA(cpu, 0xa624);
    Tax(cpu, 0xa625);
    switch (JmpTableX(cpu, 0xa626, BOOSTER_CASES)) {
    case 0xa631: return BoostMinusY(cpu);
    case 0xa65a: return BoostPlusX(cpu);
    case 0xa644: return BoostPlusY(cpu);
    default: return BoostMinusX(cpu);
    }
}

/* $82:A631 */
static RecompReturn BoostMinusY(CpuState *cpu) {
    LdaAbs(cpu, 0xa631, VELOCITY_Y);
    Clc(cpu, 0xa634);
    AdcImm(cpu, 0xa635, 0xfd00);
    if (!Bpl(cpu, 0xa638)) {
        CmpImm(cpu, 0xa63a, 0xe000);
        if (!Bcs(cpu, 0xa63d)) {
            LdaImm(cpu, 0xa63f, 0xe000);
            Bra(cpu, 0xa642);
        }
    }
    StaAbs(cpu, 0xa655, VELOCITY_Y);
    Bra(cpu, 0xa658);
    GUEST_CALL(JslGuest(cpu, 0xa681, AT(KdcHleBallHeadingUpdate)));
    StopSpin(cpu, 0xa685);
    return JumpOut(cpu, 0xa68e, AT(KdcHleBallRoll));
}

/* $82:A644 */
static RecompReturn BoostPlusY(CpuState *cpu) {
    LdaAbs(cpu, 0xa644, VELOCITY_Y);
    Clc(cpu, 0xa647);
    AdcImm(cpu, 0xa648, 0x0300);
    if (!Bmi(cpu, 0xa64b)) {
        CmpImm(cpu, 0xa64d, 0x2000);
        if (!Bcc(cpu, 0xa650)) {
            LdaImm(cpu, 0xa652, 0x2000);
        }
    }
    StaAbs(cpu, 0xa655, VELOCITY_Y);
    Bra(cpu, 0xa658);
    GUEST_CALL(JslGuest(cpu, 0xa681, AT(KdcHleBallHeadingUpdate)));
    StopSpin(cpu, 0xa685);
    return JumpOut(cpu, 0xa68e, AT(KdcHleBallRoll));
}

/* $82:A65A */
static RecompReturn BoostPlusX(CpuState *cpu) {
    LdaAbs(cpu, 0xa65a, VELOCITY_X);
    Clc(cpu, 0xa65d);
    AdcImm(cpu, 0xa65e, 0x0300);
    if (Bmi(cpu, 0xa661)) return BoostedX(cpu);
    CmpImm(cpu, 0xa663, 0x2000);
    if (Bcc(cpu, 0xa666)) return BoostedX(cpu);
    LdaImm(cpu, 0xa668, 0x2000);
    Bra(cpu, 0xa66b);
    GUEST_CALL(JslGuest(cpu, 0xa681, AT(KdcHleBallHeadingUpdate)));
    StopSpin(cpu, 0xa685);
    return JumpOut(cpu, 0xa68e, AT(KdcHleBallRoll));
}

/* $82:A66D */
static RecompReturn BoostMinusX(CpuState *cpu) {
    LdaAbs(cpu, 0xa66d, VELOCITY_X);
    Clc(cpu, 0xa670);
    AdcImm(cpu, 0xa671, 0xfd00);
    if (Bpl(cpu, 0xa674)) return BoostedX(cpu);
    CmpImm(cpu, 0xa676, 0xe000);
    if (Bcs(cpu, 0xa679)) return BoostedX(cpu);
    LdaImm(cpu, 0xa67b, 0xe000);
    return BoostedX(cpu);
}

/* $82:A67E */
static RecompReturn BoostedX(CpuState *cpu) {
    StaAbs(cpu, 0xa67e, VELOCITY_X);
    GUEST_CALL(JslGuest(cpu, 0xa681, AT(KdcHleBallHeadingUpdate)));
    StopSpin(cpu, 0xa685);
    return JumpOut(cpu, 0xa68e, AT(KdcHleBallRoll));
}

/* $82:A692. Zero on the booster, except with Stone or Needle. */
static RecompReturn BoosterTest(CpuState *cpu) {
    LdyImm(cpu, 0xa692, 0);
    if (!WithinCell(cpu, 0xa695, 0x2800, 0xdfff, 0x2800, 0xdfff)) return BoosterTestOff(cpu);
    LdaAbs(cpu, 0xa6af, ACTIVE_EFFECT);
    CmpImm(cpu, 0xa6b2, STONE);
    if (Beq(cpu, 0xa6b5)) return BoosterTestOff(cpu);
    CmpImm(cpu, 0xa6b7, NEEDLE);
    if (Beq(cpu, 0xa6ba)) return BoosterTestOff(cpu);
    Iny(cpu, 0xa6bc);
    Bra(cpu, 0xa6bd);
    Dey(cpu, 0xa6c5);
    return Rts(cpu, 0xa6c6);
}

/* $82:A6BF */
static RecompReturn BoosterTestOff(CpuState *cpu) {
    LdxAbs(cpu, 0xa6bf, LIVE_PLAYER);
    StzAbsX(cpu, 0xa6c2, PLAYER_ON_FLOOR);
    Dey(cpu, 0xa6c5);
    return Rts(cpu, 0xa6c6);
}

/* $82:A6C7. Kinds $14 and $16. An arrow turns the ball its way. */
static RecompReturn ArrowLandAlongY(CpuState *cpu) {
    CompareFloorToBall(cpu, 0xa6c7);
    if (Bcc(cpu, 0xa6d5)) return ArrowLandYOff(cpu);
    if (!WithinCell(cpu, 0xa6d7, 0x4800, 0xb7ff, 0x2800, 0xdfff)) return ArrowLandYOff(cpu);
    LdaAbs(cpu, 0xa6f1, ACTIVE_EFFECT);
    AslA(cpu, 0xa6f4);
    Tax(cpu, 0xa6f5);
    LdaLongX(cpu, 0xa6f6, ARROW_WORKS_AIR);
    if (!Beq(cpu, 0xa6fa)) {
        GUEST_CALL(JsrBody(cpu, 0xa6fc, ArrowApply));
        Bra(cpu, 0xa6ff);
    }
    return JumpOut(cpu, 0xa707, AT(KdcHleBallLanding));
}

/* $82:A701 */
static RecompReturn ArrowLandYOff(CpuState *cpu) {
    LdxAbs(cpu, 0xa701, LIVE_PLAYER);
    StzAbsX(cpu, 0xa704, PLAYER_ON_FLOOR);
    return JumpOut(cpu, 0xa707, AT(KdcHleBallLanding));
}

/* $82:A70B. Kinds $15 and $17. */
static RecompReturn ArrowLandAlongX(CpuState *cpu) {
    CompareFloorToBall(cpu, 0xa70b);
    if (Bcc(cpu, 0xa719)) return ArrowLandXOff(cpu);
    if (!WithinCell(cpu, 0xa71b, 0x2800, 0xdfff, 0x4800, 0xb7ff)) return ArrowLandXOff(cpu);
    LdaAbs(cpu, 0xa735, ACTIVE_EFFECT);
    AslA(cpu, 0xa738);
    Tax(cpu, 0xa739);
    LdaLongX(cpu, 0xa73a, ARROW_WORKS_AIR);
    if (!Beq(cpu, 0xa73e)) {
        GUEST_CALL(JsrBody(cpu, 0xa740, ArrowApply));
        Bra(cpu, 0xa743);
    }
    return JumpOut(cpu, 0xa74b, AT(KdcHleBallLanding));
}

/* $82:A745 */
static RecompReturn ArrowLandXOff(CpuState *cpu) {
    LdxAbs(cpu, 0xa745, LIVE_PLAYER);
    StzAbsX(cpu, 0xa748, PLAYER_ON_FLOOR);
    return JumpOut(cpu, 0xa74b, AT(KdcHleBallLanding));
}

/* $82:A74F */
static RecompReturn ArrowRollAlongY(CpuState *cpu) {
    if (WithinCell(cpu, 0xa74f, 0x6000, 0x9fff, 0x2800, 0xdfff)) {
        LdaAbs(cpu, 0xa769, ACTIVE_EFFECT);
        AslA(cpu, 0xa76c);
        Tax(cpu, 0xa76d);
        LdaLongX(cpu, 0xa76e, ARROW_WORKS_GROUND);
        if (Beq(cpu, 0xa772)) return JumpOut(cpu, 0xa77f, AT(KdcHleBallRoll));
        GUEST_CALL(JsrBody(cpu, 0xa774, ArrowApply));
        Bra(cpu, 0xa777);
    } else {
        LdxAbs(cpu, 0xa779, LIVE_PLAYER);
        StzAbsX(cpu, 0xa77c, PLAYER_ON_FLOOR);
    }
    return JumpOut(cpu, 0xa77f, AT(KdcHleBallRoll));
}

/* $82:A783 */
static RecompReturn ArrowRollAlongX(CpuState *cpu) {
    if (WithinCell(cpu, 0xa783, 0x2800, 0xdfff, 0x6000, 0x9fff)) {
        LdaAbs(cpu, 0xa79d, ACTIVE_EFFECT);
        AslA(cpu, 0xa7a0);
        Tax(cpu, 0xa7a1);
        LdaLongX(cpu, 0xa7a2, ARROW_WORKS_GROUND);
        if (Beq(cpu, 0xa7a6)) return JumpOut(cpu, 0xa7b3, AT(KdcHleBallRoll));
        GUEST_CALL(JsrBody(cpu, 0xa7a8, ArrowApply));
        Bra(cpu, 0xa7ab);
    } else {
        LdxAbs(cpu, 0xa7ad, LIVE_PLAYER);
        StzAbsX(cpu, 0xa7b0, PLAYER_ON_FLOOR);
    }
    return JumpOut(cpu, 0xa7b3, AT(KdcHleBallRoll));
}

/* $82:A7B7 */
static RecompReturn ArrowApply(CpuState *cpu) {
    LdxAbs(cpu, 0xa7b7, LIVE_PLAYER);
    LdaAbsX(cpu, 0xa7ba, PLAYER_ON_FLOOR);
    if (!Bne(cpu, 0xa7bd)) {
        IncAbsX(cpu, 0xa7bf, PLAYER_ON_FLOOR);
        LdaAbs(cpu, 0xa7c2, FLOOR_KIND);
        Sec(cpu, 0xa7c5);
        SbcImm(cpu, 0xa7c6, KIND_ARROW);
        GUEST_CALL(JslGuest(cpu, 0xa7c9, AT(KdcHleObstacleArrowTurn)));
        StopSpin(cpu, 0xa7cd);
        LdaImm(cpu, 0xa7d6, 0x000c);
        StaAbs(cpu, 0xa7d9, CONTACT_SOUND);
    }
    return Rts(cpu, 0xa7dc);
}

/* ---- Currents ---------------------------------------------------------------------- */

/* $82:A7DD. Kinds $10-$13, flowing water. In the air the pull depends on the vertical
 * speed. */
static RecompReturn CurrentLand(CpuState *cpu) {
    enum { FULL_PULL = 0x02, FULL_PULL_FROM = 0x04 };
    CompareFloorToBall(cpu, 0xa7dd);
    if (!Bcs(cpu, 0xa7eb)) {
        JmpAbs(cpu, 0xa7ed);
    } else {
        LdaAbs(cpu, 0xa7f0, ACTIVE_EFFECT);
        AslA(cpu, 0xa7f3);
        Tax(cpu, 0xa7f4);
        LdaLongX(cpu, 0xa7f5, CURRENT_WORKS_AIR);
        if (!Bne(cpu, 0xa7f9)) {
            JmpAbs(cpu, 0xa7fb);
        } else {
            LdxImm(cpu, 0xa7fe, 0);
            LdaAbs(cpu, 0xa801, ACTIVE_EFFECT);
            CmpImm(cpu, 0xa804, WHEEL);
            if (!Bne(cpu, 0xa807)) {
                LdxImm(cpu, 0xa809, 2);
                LdaImm(cpu, 0xa80c, 0x0100);
                StaAbs(cpu, 0xa80f, FRICTION);
            }
            LdaLongX(cpu, 0xa812, CURRENT_PULL);
            StaDp(cpu, 0xa816, FULL_PULL);
            LdaLongX(cpu, 0xa818, CURRENT_PULL_MIN);
            StaDp(cpu, 0xa81c, FULL_PULL_FROM);
            LdxDp(cpu, 0xa81e, FULL_PULL);
            LdaAbs(cpu, 0xa820, VELOCITY_Z);
            GUEST_CALL(JslGuest(cpu, 0xa823, AT(KdcHleMultiplySignedByByte)));
            LdaAbs(cpu, 0xa827, PRODUCT_MID);
            CmpDp(cpu, 0xa82a, FULL_PULL_FROM);
            if (!Bcc(cpu, 0xa82c)) {
                LdaDp(cpu, 0xa82e, FULL_PULL);
            }
            StaDp(cpu, 0xa830, CURRENT_FORCE);
            LdaAbs(cpu, 0xa832, FLOOR_KIND);
            Sec(cpu, 0xa835);
            SbcImm(cpu, 0xa836, KIND_CURRENT);
            CmpImm(cpu, 0xa839, 4);
            if (Bcs(cpu, 0xa83c)) return GuestResumeOriginal(cpu, 0xa83c);  /* hangs */
            AslA(cpu, 0xa83e);
            Tax(cpu, 0xa83f);
            switch (JmpTableX(cpu, 0xa840, CURRENT_LAND_CASES)) {
            case 0xa869: return CurrentLandMinusY(cpu);
            case 0xa84b: return CurrentLandPlusX(cpu);
            case 0xa85f: return CurrentLandPlusY(cpu);
            default: return CurrentLandMinusX(cpu);
            }
        }
    }
    return JumpOut(cpu, 0xa888, AT(KdcHleBallLanding));
}

/* $82:A84B */
static RecompReturn CurrentLandPlusX(CpuState *cpu) {
    LdaAbs(cpu, 0xa84b, VELOCITY_X);
    AdcDp(cpu, 0xa84e, CURRENT_FORCE);
    StaAbs(cpu, 0xa850, VELOCITY_X);
    Bra(cpu, 0xa853);
    return CurrentLanded(cpu);
}

/* $82:A855 */
static RecompReturn CurrentLandMinusX(CpuState *cpu) {
    LdaAbs(cpu, 0xa855, VELOCITY_X);
    SbcDp(cpu, 0xa858, CURRENT_FORCE);
    StaAbs(cpu, 0xa85a, VELOCITY_X);
    Bra(cpu, 0xa85d);
    return CurrentLanded(cpu);
}

/* $82:A85F */
static RecompReturn CurrentLandPlusY(CpuState *cpu) {
    LdaAbs(cpu, 0xa85f, VELOCITY_Y);
    AdcDp(cpu, 0xa862, CURRENT_FORCE);
    StaAbs(cpu, 0xa864, VELOCITY_Y);
    Bra(cpu, 0xa867);
    return CurrentLanded(cpu);
}

/* $82:A869 */
static RecompReturn CurrentLandMinusY(CpuState *cpu) {
    LdaAbs(cpu, 0xa869, VELOCITY_Y);
    SbcDp(cpu, 0xa86c, CURRENT_FORCE);
    StaAbs(cpu, 0xa86e, VELOCITY_Y);
    return CurrentLanded(cpu);
}

/* $82:A871 */
static RecompReturn CurrentLanded(CpuState *cpu) {
    GUEST_CALL(JslGuest(cpu, 0xa871, AT(KdcHleBallHeadingUpdate)));
    LdaAbs(cpu, 0xa875, ACTIVE_EFFECT);
    CmpImm(cpu, 0xa878, WHEEL);
    if (!Beq(cpu, 0xa87b)) {
        LdaLong(cpu, 0xa87d, CURRENT_BOUNCE_SPEED);
        StaAbs(cpu, 0xa881, BOUNCE_SPEED);
    }
    return JumpOut(cpu, 0xa884, AT(KdcHleBallLandingContact));
}

/* $82:A88C. On the ground the pull is strongest against the current. */
static RecompReturn CurrentRoll(CpuState *cpu) {
    LdaAbs(cpu, 0xa88c, ACTIVE_EFFECT);
    AslA(cpu, 0xa88f);
    Tax(cpu, 0xa890);
    LdaLongX(cpu, 0xa891, CURRENT_WORKS_GROUND);
    if (!Bne(cpu, 0xa895)) {
        JmpAbs(cpu, 0xa897);
    } else {
        LdaAbs(cpu, 0xa89a, VELOCITY_X);
        OraAbs(cpu, 0xa89d, VELOCITY_Y);
        if (!Beq(cpu, 0xa8a0)) {
            LdaAbs(cpu, 0xa8a2, FLOOR_KIND);
            Sec(cpu, 0xa8a5);
            SbcImm(cpu, 0xa8a6, KIND_CURRENT);
            CmpImm(cpu, 0xa8a9, 4);
            if (Bcs(cpu, 0xa8ac)) return GuestResumeOriginal(cpu, 0xa8ac);  /* hangs */
            AslA(cpu, 0xa8ae);
            Tax(cpu, 0xa8af);
            switch (JmpTableX(cpu, 0xa8b0, CURRENT_ROLL_CASES)) {
            case 0xa8f0: return CurrentMinusY(cpu);
            case 0xa8bb: return CurrentPlusX(cpu);
            case 0xa8e2: return CurrentPlusY(cpu);
            default: return CurrentMinusX(cpu);
            }
        }
    }
    return JumpOut(cpu, 0xa90b, AT(KdcHleBallRoll));
}

/* $82:A8BB */
static RecompReturn CurrentPlusX(CpuState *cpu) {
    LdaImm(cpu, 0xa8bb, 0);
    GUEST_CALL(JsrBody(cpu, 0xa8be, CurrentForce));
    LdxAbs(cpu, 0xa8c1, VELOCITY_X);
    if (!Bpl(cpu, 0xa8c4)) {
        LsrA(cpu, 0xa8c6);
        Bra(cpu, 0xa8c7);
    }
    Clc(cpu, 0xa8d9);
    AdcAbs(cpu, 0xa8da, VELOCITY_X);
    StaAbs(cpu, 0xa8dd, VELOCITY_X);
    Bra(cpu, 0xa8e0);
    GUEST_CALL(JslGuest(cpu, 0xa907, AT(KdcHleBallHeadingUpdate)));
    return JumpOut(cpu, 0xa90b, AT(KdcHleBallRoll));
}

/* $82:A8C9 */
static RecompReturn CurrentMinusX(CpuState *cpu) {
    LdaImm(cpu, 0xa8c9, 0x00b4);
    GUEST_CALL(JsrBody(cpu, 0xa8cc, CurrentForce));
    LdxAbs(cpu, 0xa8cf, VELOCITY_X);
    if (!Bmi(cpu, 0xa8d2)) {
        LsrA(cpu, 0xa8d4);
    }
    NegateA(cpu, 0xa8d5);
    Clc(cpu, 0xa8d9);
    AdcAbs(cpu, 0xa8da, VELOCITY_X);
    StaAbs(cpu, 0xa8dd, VELOCITY_X);
    Bra(cpu, 0xa8e0);
    GUEST_CALL(JslGuest(cpu, 0xa907, AT(KdcHleBallHeadingUpdate)));
    return JumpOut(cpu, 0xa90b, AT(KdcHleBallRoll));
}

/* $82:A8E2 */
static RecompReturn CurrentPlusY(CpuState *cpu) {
    LdaImm(cpu, 0xa8e2, 0x005a);
    GUEST_CALL(JsrBody(cpu, 0xa8e5, CurrentForce));
    LdxAbs(cpu, 0xa8e8, VELOCITY_Y);
    if (!Bpl(cpu, 0xa8eb)) {
        LsrA(cpu, 0xa8ed);
        Bra(cpu, 0xa8ee);
    }
    Clc(cpu, 0xa900);
    AdcAbs(cpu, 0xa901, VELOCITY_Y);
    StaAbs(cpu, 0xa904, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0xa907, AT(KdcHleBallHeadingUpdate)));
    return JumpOut(cpu, 0xa90b, AT(KdcHleBallRoll));
}

/* $82:A8F0 */
static RecompReturn CurrentMinusY(CpuState *cpu) {
    LdaImm(cpu, 0xa8f0, 0x010e);
    GUEST_CALL(JsrBody(cpu, 0xa8f3, CurrentForce));
    LdxAbs(cpu, 0xa8f6, VELOCITY_Y);
    if (!Bmi(cpu, 0xa8f9)) {
        LsrA(cpu, 0xa8fb);
    }
    NegateA(cpu, 0xa8fc);
    Clc(cpu, 0xa900);
    AdcAbs(cpu, 0xa901, VELOCITY_Y);
    StaAbs(cpu, 0xa904, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0xa907, AT(KdcHleBallHeadingUpdate)));
    return JumpOut(cpu, 0xa90b, AT(KdcHleBallRoll));
}

/* $82:A90F. A = the pull and FRICTION = the drag for an angle A against the heading. */
static RecompReturn CurrentForce(CpuState *cpu) {
    enum { ANGLE = 0x00, OLD_FRICTION = 0xb0, PULL = 0xb6 };
    StaDp(cpu, 0xa90f, ANGLE);
    LdaAbs(cpu, 0xa911, HEADING);
    Sec(cpu, 0xa914);
    SbcDp(cpu, 0xa915, ANGLE);
    NegateIfMinus(cpu, 0xa917);
    CmpImm(cpu, 0xa91d, 0x00b4);
    if (!Bcc(cpu, 0xa920)) {
        StaDp(cpu, 0xa922, ANGLE);
        LdaImm(cpu, 0xa924, 0x0168);
        Sec(cpu, 0xa927);
        SbcDp(cpu, 0xa928, ANGLE);
    }
    Tay(cpu, 0xa92a);
    LdxAbs(cpu, 0xa92b, ACTIVE_EFFECT);
    CpxImm(cpu, 0xa92e, PARASOL);
    if (!Beq(cpu, 0xa931)) {
        CpxImm(cpu, 0xa933, WHEEL);
        if (Bne(cpu, 0xa936)) return CurrentForceAt(cpu);
        LdxImm(cpu, 0xa938, 0x0018);
        GUEST_CALL(JslGuest(cpu, 0xa93b, AT(KdcHleMultiplySigned)));
        LdaAbs(cpu, 0xa93f, PRODUCT_MID);
        LdxImm(cpu, 0xa942, 0x0100);
        Bra(cpu, 0xa945);
    } else {
        LdxAbs(cpu, 0xa947, FRICTION);
        StxDp(cpu, 0xa94a, OLD_FRICTION);
        GUEST_CALL(JsrBody(cpu, 0xa94c, CurrentForceAt));
        StaDp(cpu, 0xa94f, PULL);
        Txa(cpu, 0xa951);
        Clc(cpu, 0xa952);
        AdcDp(cpu, 0xa953, OLD_FRICTION);
        Tax(cpu, 0xa955);
        LdaDp(cpu, 0xa956, PULL);
        Bra(cpu, 0xa958);
    }
    StxAbs(cpu, 0xa97c, FRICTION);
    return Rts(cpu, 0xa97f);
}

/* $82:A95A */
static RecompReturn CurrentForceAt(CpuState *cpu) {
    LdxImm(cpu, 0xa95a, 0x0058);
    GUEST_CALL(JslGuest(cpu, 0xa95d, AT(KdcHleMultiplySigned)));
    LdxImm(cpu, 0xa961, 0x1000);
    LdaAbs(cpu, 0xa964, PRODUCT_MID);
    CpyImm(cpu, 0xa967, 0x0017);
    if (!Bcc(cpu, 0xa96a)) {
        CpyImm(cpu, 0xa96c, 0x009d);
        if (!Bcs(cpu, 0xa96f)) {
            LdxImm(cpu, 0xa971, 0x1800);
            CmpImm(cpu, 0xa974, 0x0070);
            if (!Bcc(cpu, 0xa977)) {
                LdaImm(cpu, 0xa979, 0x0070);
            }
        }
    }
    StxAbs(cpu, 0xa97c, FRICTION);
    return Rts(cpu, 0xa97f);
}

/* ---- Warps ------------------------------------------------------------------------- */

/* $82:A980. Kinds $B0-$B9. */
static RecompReturn WarpLand(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa980, WarpInside));
    if (!Bmi(cpu, 0xa983)) {
        LdaAbs(cpu, 0xa985, ACTIVE_EFFECT);
        CmpImm(cpu, 0xa988, UFO);
        if (Beq(cpu, 0xa98b)) return JumpOut(cpu, 0xa9d7, AT(KdcHleBallLanding));
        CompareFloorToBall(cpu, 0xa98d);
        if (Bcc(cpu, 0xa99b)) return JumpOut(cpu, 0xa9d7, AT(KdcHleBallLanding));
        LdxAbs(cpu, 0xa99d, LIVE_PLAYER);
        LdaAbsX(cpu, 0xa9a0, PLAYER_ON_WARP);
        if (Bne(cpu, 0xa9a3)) return JumpOut(cpu, 0xa9d7, AT(KdcHleBallLanding));
        IncAbsX(cpu, 0xa9a5, PLAYER_ON_WARP);
        LdaAbs(cpu, 0xa9a8, ACTIVE_EFFECT);
        if (!Beq(cpu, 0xa9ab)) {
            Bra(cpu, 0xa9ad);
        } else {
            LdaAbs(cpu, 0xa9af, VELOCITY_Z);
            NegateIfMinus(cpu, 0xa9b2);
            CmpImm(cpu, 0xa9b8, 0x0900);
            if (!Bcc(cpu, 0xa9bb)) {
                LdaAbs(cpu, 0xa9bd, SURFACE);
                StaAbs(cpu, 0xa9c0, STOP_REASON);
                LdaImm(cpu, 0xa9c3, 0x000c);
                LdxAbs(cpu, 0xa9c6, LIVE_PLAYER);
                StaAbsX(cpu, 0xa9c9, PLAYER_POSE);
            }
        }
        GUEST_CALL(JsrBody(cpu, 0xa9cc, Warp));
        return WarpLandDone(cpu);
    }
    LdxAbs(cpu, 0xa9d1, LIVE_PLAYER);
    StzAbsX(cpu, 0xa9d4, PLAYER_ON_WARP);
    return JumpOut(cpu, 0xa9d7, AT(KdcHleBallLanding));
}

/* After Warp. */
static RecompReturn WarpLandDone(CpuState *cpu) {
    Bra(cpu, 0xa9cf);
    return JumpOut(cpu, 0xa9d7, AT(KdcHleBallLanding));
}

/* $82:A9DB */
static RecompReturn WarpRoll(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xa9db, WarpInside));
    if (!Bmi(cpu, 0xa9de)) {
        LdaAbs(cpu, 0xa9e0, ACTIVE_EFFECT);
        CmpImm(cpu, 0xa9e3, UFO);
        if (Beq(cpu, 0xa9e6)) return JumpOut(cpu, 0xa9fe, AT(KdcHleBallRoll));
        LdxAbs(cpu, 0xa9e8, LIVE_PLAYER);
        LdaAbsX(cpu, 0xa9eb, PLAYER_ON_WARP);
        if (Bne(cpu, 0xa9ee)) return JumpOut(cpu, 0xa9fe, AT(KdcHleBallRoll));
        IncAbsX(cpu, 0xa9f0, PLAYER_ON_WARP);
        GUEST_CALL(JsrBody(cpu, 0xa9f3, Warp));
        return WarpRollDone(cpu);
    }
    LdxAbs(cpu, 0xa9f8, LIVE_PLAYER);
    StzAbsX(cpu, 0xa9fb, PLAYER_ON_WARP);
    return JumpOut(cpu, 0xa9fe, AT(KdcHleBallRoll));
}

/* After Warp. */
static RecompReturn WarpRollDone(CpuState *cpu) {
    Bra(cpu, 0xa9f6);
    return JumpOut(cpu, 0xa9fe, AT(KdcHleBallRoll));
}

/* $82:AA02. $B0-$B7 launch the ball the way they face; $B8 and $B9 do not. */
static RecompReturn Warp(CpuState *cpu) {
    LdaImm(cpu, 0xaa02, WRAM_BANK);
    StaDp(cpu, 0xaa05, WARP_COLUMNS + 2);
    StaDp(cpu, 0xaa07, WARP_ROWS + 2);
    LdaAbs(cpu, 0xaa09, FLOOR_KIND);
    CmpImm(cpu, 0xaa0c, KIND_WARP_TWO);
    if (!Bcc(cpu, 0xaa0f)) {
        CmpImm(cpu, 0xaa11, KIND_WARP_PLAIN);
        if (Bcc(cpu, 0xaa14)) return WarpPairTwo(cpu);
        CmpImm(cpu, 0xaa16, KIND_WARP_PLAIN);
        if (Beq(cpu, 0xaa19)) return WarpPlainOne(cpu);
        Bra(cpu, 0xaa1b);
    } else {
        LdaImm(cpu, 0xaa1d, WARP_A_X);
        StaDp(cpu, 0xaa20, WARP_COLUMNS);
        LdaImm(cpu, 0xaa22, WARP_A_Y);
        StaDp(cpu, 0xaa25, WARP_ROWS);
        GUEST_CALL(JsrBody(cpu, 0xaa27, WarpMove));
        return WarpLaunchOne(cpu);
    }
    LdaImm(cpu, 0xaa63, WARP_D_X);
    StaDp(cpu, 0xaa66, WARP_COLUMNS);
    LdaImm(cpu, 0xaa68, WARP_D_Y);
    StaDp(cpu, 0xaa6b, WARP_ROWS);
    Bra(cpu, 0xaa6d);
    return WarpMove(cpu);
}

/* After WarpMove, for $B0-$B3. */
static RecompReturn WarpLaunchOne(CpuState *cpu) {
    LdaAbs(cpu, 0xaa2a, FLOOR_KIND);
    Sec(cpu, 0xaa2d);
    SbcImm(cpu, 0xaa2e, KIND_WARP);
    Pha(cpu, 0xaa31);
    GUEST_CALL(JslGuest(cpu, 0xaa32, AT(KdcHleObstacleArrowTurn)));
    Pla(cpu, 0xaa36);
    JmpAbs(cpu, 0xaa37);
    return WarpTurnSpin(cpu);
}

/* $82:AA3A */
static RecompReturn WarpPairTwo(CpuState *cpu) {
    LdaImm(cpu, 0xaa3a, WARP_B_X);
    StaDp(cpu, 0xaa3d, WARP_COLUMNS);
    LdaImm(cpu, 0xaa3f, WARP_B_Y);
    StaDp(cpu, 0xaa42, WARP_ROWS);
    GUEST_CALL(JsrBody(cpu, 0xaa44, WarpMove));
    return WarpLaunchTwo(cpu);
}

/* After WarpMove, for $B4-$B7. */
static RecompReturn WarpLaunchTwo(CpuState *cpu) {
    LdaAbs(cpu, 0xaa47, FLOOR_KIND);
    Sec(cpu, 0xaa4a);
    SbcImm(cpu, 0xaa4b, KIND_WARP_TWO);
    Pha(cpu, 0xaa4e);
    GUEST_CALL(JslGuest(cpu, 0xaa4f, AT(KdcHleObstacleArrowTurn)));
    Pla(cpu, 0xaa53);
    JmpAbs(cpu, 0xaa54);
    return WarpTurnSpin(cpu);
}

/* $82:AA57 */
static RecompReturn WarpPlainOne(CpuState *cpu) {
    LdaImm(cpu, 0xaa57, WARP_C_X);
    StaDp(cpu, 0xaa5a, WARP_COLUMNS);
    LdaImm(cpu, 0xaa5c, WARP_C_Y);
    StaDp(cpu, 0xaa5f, WARP_ROWS);
    Bra(cpu, 0xaa61);
    return WarpMove(cpu);
}

/* $82:AA6F. Put the ball on the other warp of the pair, or on a random one of more, and
 * show it. */
static RecompReturn WarpMove(CpuState *cpu) {
    LdyImm(cpu, 0xaa6f, 0);
    for (;;) {
        LdaDpLongY(cpu, 0xaa72, WARP_COLUMNS);
        if (Bmi(cpu, 0xaa74)) break;
        CmpAbs(cpu, 0xaa76, X_CELL);
        if (!Bne(cpu, 0xaa79)) {
            LdaDpLongY(cpu, 0xaa7b, WARP_ROWS);
            CmpAbs(cpu, 0xaa7d, Y_CELL);
            if (!Bne(cpu, 0xaa80)) {
                StyDp(cpu, 0xaa82, WARP_HERE);
            }
        }
        Iny(cpu, 0xaa84);
        Iny(cpu, 0xaa85);
        Bra(cpu, 0xaa86);
    }
    Tya(cpu, 0xaa88);
    LsrA(cpu, 0xaa89);
    StaDp(cpu, 0xaa8a, WARP_COUNT);
    CmpImm(cpu, 0xaa8c, 2);
    if (!Bne(cpu, 0xaa8f)) {
        LdaDp(cpu, 0xaa91, WARP_HERE);
        EorImm(cpu, 0xaa93, 2);
        Tay(cpu, 0xaa96);
        Bra(cpu, 0xaa97);
    } else {
        LdaDp(cpu, 0xaa99, WARP_HERE);
        LsrA(cpu, 0xaa9b);
        GUEST_CALL(JsrBody(cpu, 0xaa9c, WarpPick));
    }
    LdaDpLongY(cpu, 0xaa9f, WARP_COLUMNS);
    StaAbs(cpu, 0xaaa1, X_CELL);
    LdaDpLongY(cpu, 0xaaa4, WARP_ROWS);
    StaAbs(cpu, 0xaaa6, Y_CELL);
    LdaImm(cpu, 0xaaa9, 0x8000);
    StaAbs(cpu, 0xaaac, X_FRACTION);
    StaAbs(cpu, 0xaaaf, Y_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0xaab2, AT(KdcHleBallCellUpdate)));
    IncAbs(cpu, 0xaab6, WARPING);
    LdaImm(cpu, 0xaab9, 0x0076);
    GUEST_CALL(JslGuest(cpu, 0xaabc, AT(KdcHleSoundEffectPlay)));
    LdaImm(cpu, 0xaac0, 0x000a);
    return GuestResumeOriginal(cpu, 0xaac3);
}

/* Ten frames later: hide the ball and put it on the floor of the other warp. */
static RecompReturn WarpArrive(CpuState *cpu) {
    LdxAbs(cpu, 0xaac7, LIVE_PLAYER);
    LdaImm(cpu, 0xaaca, 0xffff);
    StaAbsX(cpu, 0xaacd, SPRITE_FRAME_A);
    StaAbsX(cpu, 0xaad0, SPRITE_FRAME_B);
    StaAbsX(cpu, 0xaad3, PLAYER_HIDDEN);
    LdaAbs(cpu, 0xaad6, FLOOR_FRACTION);
    StaAbs(cpu, 0xaad9, Z_FRACTION);
    LdaAbs(cpu, 0xaadc, FLOOR_LEVEL);
    StaAbs(cpu, 0xaadf, Z_LEVEL);
    LdaImm(cpu, 0xaae2, TASK_WARP_VANISH);
    GUEST_CALL(JslGuest(cpu, 0xaae5, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0xaae9, LIVE_PLAYER);
    StaAbsY(cpu, 0xaaec, TASK_PLAYER);
    LdaAbs(cpu, 0xaaef, X_CELL);
    StaDp(cpu, 0xaaf2, POINT_X + 2);
    LdaAbs(cpu, 0xaaf4, Y_CELL);
    StaDp(cpu, 0xaaf7, POINT_Y + 2);
    LdaImm(cpu, 0xaaf9, 0x8000);
    StaDp(cpu, 0xaafc, POINT_X);
    StaDp(cpu, 0xaafe, POINT_Y);
    LdaAbs(cpu, 0xab00, FLOOR_FRACTION);
    StaDp(cpu, 0xab03, POINT_Z);
    LdaAbs(cpu, 0xab05, FLOOR_LEVEL);
    StaDp(cpu, 0xab08, POINT_Z + 2);
    GUEST_CALL(JslGuest(cpu, 0xab0a, AT(KdcHleProjectPosition)));
    GUEST_CALL(JslBody(cpu, 0xab0e, CameraGoalFromWorld));
    LdaAbs(cpu, 0xab12, BALL_PICTURE_X_FRACTION);
    StaAbs(cpu, 0xab15, OLD_PICTURE_X_FRACTION);
    LdaAbs(cpu, 0xab18, BALL_PICTURE_X);
    StaAbs(cpu, 0xab1b, OLD_PICTURE_X);
    LdaAbs(cpu, 0xab1e, BALL_PICTURE_Y_FRACTION);
    StaAbs(cpu, 0xab21, OLD_PICTURE_Y_FRACTION);
    LdaAbs(cpu, 0xab24, BALL_PICTURE_Y);
    StaAbs(cpu, 0xab27, OLD_PICTURE_Y);
    StzAbs(cpu, 0xab2a, CAMERA_TRAIL_X);
    StzAbs(cpu, 0xab2d, CAMERA_TRAIL_X + 2);
    StzAbs(cpu, 0xab30, CAMERA_OFFSET_X);
    StzAbs(cpu, 0xab33, CAMERA_OFFSET_X + 2);
    return GuestResumeOriginal(cpu, 0xab36);
}

/* Once a frame until the first effect allows it. */
static RecompReturn WarpWaitReady(CpuState *cpu) {
    LdaAbs(cpu, 0xab3a, WARP_READY);
    if (Beq(cpu, 0xab3d)) return GuestResumeOriginal(cpu, 0xab36);
    return GuestResumeOriginal(cpu, 0xab3f);
}

/* Once a frame: scroll to the other warp, then show the second effect. */
static RecompReturn WarpScroll(CpuState *cpu) {
    LdaAbs(cpu, 0xab43, BALL_PICTURE_X);
    LdxAbs(cpu, 0xab46, BALL_PICTURE_Y);
    GUEST_CALL(JslGuest(cpu, 0xab49, AT(KdcHleCameraEase)));
    LdaAbs(cpu, 0xab4d, CAMERA_ARRIVED);
    if (Beq(cpu, 0xab50)) return GuestResumeOriginal(cpu, 0xab3f);
    LdxAbs(cpu, 0xab52, LIVE_PLAYER);
    LdaAbs(cpu, 0xab55, BALL_PICTURE_X);
    StaAbsX(cpu, 0xab58, SPRITE_X_A);
    StaAbsX(cpu, 0xab5b, SPRITE_X_B);
    LdaAbs(cpu, 0xab5e, COURSE_PIXEL_HEIGHT);
    Sec(cpu, 0xab61);
    SbcAbs(cpu, 0xab62, BALL_PICTURE_Y);
    StaAbsX(cpu, 0xab65, SPRITE_Y_A);
    StaAbsX(cpu, 0xab68, SPRITE_Y_B);
    LdaImm(cpu, 0xab6b, TASK_WARP_APPEAR);
    GUEST_CALL(JslGuest(cpu, 0xab6e, AT(KdcHleTaskCreateWorld)));
    LdaAbs(cpu, 0xab72, LIVE_PLAYER);
    StaAbsY(cpu, 0xab75, TASK_PLAYER);
    LdaImm(cpu, 0xab78, 0x0077);
    GUEST_CALL(JslGuest(cpu, 0xab7b, AT(KdcHleSoundEffectPlay)));
    LdaImm(cpu, 0xab7f, 0x001a);
    return GuestResumeOriginal(cpu, 0xab82);
}

/* 26 frames later: show the ball. A ball that is not on turn needs the camera to go back. */
static RecompReturn WarpShowBall(CpuState *cpu) {
    LdxAbs(cpu, 0xab86, LIVE_PLAYER);
    LdaAbsX(cpu, 0xab89, PLAYER_LAYER);
    StaAbsX(cpu, 0xab8c, SPRITE_FRAME_A);
    LdaAbsX(cpu, 0xab8f, SHADOW_SHAPE);
    StaAbsX(cpu, 0xab92, SPRITE_FRAME_B);
    StzAbsX(cpu, 0xab95, PLAYER_HIDDEN);
    LdxAbs(cpu, 0xab98, LIVE_PLAYER);
    CpxAbs(cpu, 0xab9b, TURN_PLAYER);
    if (!Bne(cpu, 0xab9e)) {
        LdaImm(cpu, 0xaba0, 0x0014);
        return GuestResumeOriginal(cpu, 0xaba3);
    }
    return GuestResumeOriginal(cpu, 0xaba9);
}

/* 20 frames later. */
static RecompReturn WarpDone(CpuState *cpu) {
    Bra(cpu, 0xaba7);
    StzAbs(cpu, 0xabbf, WARPING);
    GUEST_CALL(JsrBody(cpu, 0xabc2, ResumePausedTasks));
    return Rts(cpu, 0xabc5);
}

/* Once a frame, until the camera is back at the ball on turn. */
static RecompReturn WarpScrollBack(CpuState *cpu) {
    LdyAbs(cpu, 0xabad, TURN_PLAYER);
    LdaAbsY(cpu, 0xabb0, PLAYER_VIEW_X);
    LdxAbsY(cpu, 0xabb3, PLAYER_VIEW_Y);
    GUEST_CALL(JslGuest(cpu, 0xabb6, AT(KdcHleCameraEase)));
    LdaAbs(cpu, 0xabba, CAMERA_ARRIVED);
    if (Beq(cpu, 0xabbd)) return GuestResumeOriginal(cpu, 0xaba9);
    StzAbs(cpu, 0xabbf, WARPING);
    GUEST_CALL(JsrBody(cpu, 0xabc2, ResumePausedTasks));
    return Rts(cpu, 0xabc5);
}

/* $82:ABC6. Y = a random entry other than A, by a permutation of the rest. */
static RecompReturn WarpPick(CpuState *cpu) {
    LdxImm(cpu, 0xabc6, 0x0082);
    StxDp(cpu, 0xabc9, PICK_LIST + 2);
    LdxDp(cpu, 0xabcb, WARP_COUNT);
    Dex(cpu, 0xabcd);
    StxDp(cpu, 0xabce, LAST_WARP);
    CmpImm(cpu, 0xabd0, 4);
    if (Bcs(cpu, 0xabd3)) return GuestResumeOriginal(cpu, 0xabd3);  /* hangs */
    AslA(cpu, 0xabd5);
    Tax(cpu, 0xabd6);
    switch (JmpTableX(cpu, 0xabd7, WARP_PICK_CASES)) {
    case 0xabe2: return PickNot0(cpu);
    case 0xabe7: return PickNot1(cpu);
    case 0xabec: return PickNot2(cpu);
    default: return PickNot3(cpu);
    }
}

/* $82:ABE2 */
static RecompReturn PickNot0(CpuState *cpu) {
    LdaImm(cpu, 0xabe2, PICKS_NOT_0);
    Bra(cpu, 0xabe5);
    return PickRandom(cpu);
}

/* $82:ABE7 */
static RecompReturn PickNot1(CpuState *cpu) {
    LdaImm(cpu, 0xabe7, PICKS_NOT_1);
    Bra(cpu, 0xabea);
    return PickRandom(cpu);
}

/* $82:ABEC */
static RecompReturn PickNot2(CpuState *cpu) {
    LdaImm(cpu, 0xabec, PICKS_NOT_2);
    Bra(cpu, 0xabef);
    return PickRandom(cpu);
}

/* $82:ABF1 */
static RecompReturn PickNot3(CpuState *cpu) {
    LdaImm(cpu, 0xabf1, PICKS_NOT_3);
    return PickRandom(cpu);
}

/* $82:ABF4 */
static RecompReturn PickRandom(CpuState *cpu) {
    StaDp(cpu, 0xabf4, PICK_LIST);
    do {
        GUEST_CALL(JslGuest(cpu, 0xabf6, AT(KdcHleRandom)));
        AndImm(cpu, 0xabfa, 0x000f);
        Tay(cpu, 0xabfd);
        LdaDpLongY(cpu, 0xabfe, PICK_LIST);
        AndImm(cpu, 0xac00, 7);
        CmpDp(cpu, 0xac03, LAST_WARP);
        if (Beq(cpu, 0xac05)) break;
    } while (Bcs(cpu, 0xac07));
    AslA(cpu, 0xac09);
    Tay(cpu, 0xac0a);
    return Rts(cpu, 0xac0b);
}

/* $82:AC4C. Turn the spin with the launch direction A. */
static RecompReturn WarpTurnSpin(CpuState *cpu) {
    LdxAbs(cpu, 0xac4c, SHOT_ROLLS);
    if (!Bne(cpu, 0xac4f)) {
        AslA(cpu, 0xac51);
        Tax(cpu, 0xac52);
        LdaLongX(cpu, 0xac53, WARP_HEADINGS);
        Sec(cpu, 0xac57);
        SbcAbs(cpu, 0xac58, WARP_HEADING_BASE);
        LdxAbs(cpu, 0xac5b, SPIN_X);
        LdyAbs(cpu, 0xac5e, SPIN_Y);
        GUEST_CALL(JslGuest(cpu, 0xac61, AT(KdcHleObstacleVectorRotate)));
        StxAbs(cpu, 0xac65, SPIN_X);
        StyAbs(cpu, 0xac68, SPIN_Y);
    }
    return Rts(cpu, 0xac6b);
}

/* $82:AC74. Zero on the warp, else minus. */
static RecompReturn WarpInside(CpuState *cpu) {
    LdxImm(cpu, 0xac74, 0);
    if (WithinCell(cpu, 0xac77, 0x2800, 0xe000, 0x2800, 0xe000)) {
        Inx(cpu, 0xac91);
    }
    Dex(cpu, 0xac92);
    return Rts(cpu, 0xac93);
}

/* $82:ACAA */
static RecompReturn ResumePausedTasks(CpuState *cpu) {
    for (;;) {
        LdxAbs(cpu, 0xacaa, PAUSED_TASKS_TOP);
        if (Bmi(cpu, 0xacad)) break;
        LdyAbsX(cpu, 0xacaf, PAUSED_TASKS);
        GUEST_CALL(JslGuest(cpu, 0xacb2, AT(KdcHleTaskResumeOne)));
        DecAbs(cpu, 0xacb6, PAUSED_TASKS_TOP);
        DecAbs(cpu, 0xacb9, PAUSED_TASKS_TOP);
        Bra(cpu, 0xacbc);
    }
    return Rts(cpu, 0xacbe);
}

/* ---- The cup ----------------------------------------------------------------------- */

/* $82:AD13 */
static RecompReturn CupBallTask(CpuState *cpu) {
    LdaImm(cpu, 0xad13, TASK_CUP_PART);
    GUEST_CALL(JslGuest(cpu, 0xad16, AT(KdcHleTaskCreateWorld)));
    StyAbs(cpu, 0xad1a, CUP_BALL_TASK);
    LdxAbs(cpu, 0xad1d, LAST_FOE_TASK);
    LdaAbsX(cpu, 0xad20, TASK_SCREEN_X);
    StaAbsY(cpu, 0xad23, TASK_SCREEN_X);
    LdaAbsX(cpu, 0xad26, TASK_SCREEN_Y);
    StaAbsY(cpu, 0xad29, TASK_SCREEN_Y);
    LdaImm(cpu, 0xad2c, 7);
    StaAbs(cpu, 0xad2f, BALL_PRIORITY);
    StaAbs(cpu, 0xad32, SHADOW_PRIORITY);
    return Rtl(cpu, 0xad35);
}

/* $82:AD36. Kind 8, the cup. */
static RecompReturn CupRoll(CpuState *cpu) {
    enum { ABS_VELOCITY_X = 0x00 };
    GUEST_CALL(JsrBody(cpu, 0xad36, CupNear));
    LdaAbs(cpu, 0xad39, ACTIVE_EFFECT);
    CmpImm(cpu, 0xad3c, UFO);
    if (!Bne(cpu, 0xad3f)) {
        LdaAbs(cpu, 0xad41, UFO_CONTACT);
        if (Beq(cpu, 0xad44)) return JumpOut(cpu, 0xad8a, AT(KdcHleBallRoll));
    }
    GUEST_CALL(JslBody(cpu, 0xad46, CupDepthAt));
    if (!Bne(cpu, 0xad4a)) {
        StzAbs(cpu, 0xad4c, CUP_DEPTH);
        StzAbs(cpu, 0xad4f, SINKING);
        return JumpOut(cpu, 0xad52, AT(KdcHleBallRoll));
    }
    StaAbs(cpu, 0xad56, CUP_DEPTH);
    CmpImm(cpu, 0xad59, 0x5000);
    if (!Beq(cpu, 0xad5c)) {
        LdaAbs(cpu, 0xad5e, VELOCITY_X);
        NegateIfMinus(cpu, 0xad61);
        StaDp(cpu, 0xad67, ABS_VELOCITY_X);
        LdaAbs(cpu, 0xad69, VELOCITY_Y);
        NegateIfMinus(cpu, 0xad6c);
        Clc(cpu, 0xad72);
        AdcDp(cpu, 0xad73, ABS_VELOCITY_X);
        CmpImm(cpu, 0xad75, 0x0300);
        if (Bcc(cpu, 0xad78)) return CupRollPulled(cpu);
    }
    StzAbs(cpu, 0xad7a, VELOCITY_Z);
    LdaImm(cpu, 0xad7d, 1);
    StaAbs(cpu, 0xad80, AIRBORNE);
    return JumpOut(cpu, 0xad83, AT(KdcHleBallGravity));
}

/* $82:AD87 */
static RecompReturn CupRollPulled(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xad87, CupPull));
    return JumpOut(cpu, 0xad8a, AT(KdcHleBallRoll));
}

/* $82:AD8E */
static RecompReturn CupFly(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0xad8e, CupNear));
    LdaAbs(cpu, 0xad91, SINKING);
    if (!Beq(cpu, 0xad94)) {
        JmpAbs(cpu, 0xad96);
    } else {
        LdaAbs(cpu, 0xad99, ACTIVE_EFFECT);
        CmpImm(cpu, 0xad9c, UFO);
        if (!Bne(cpu, 0xad9f)) {
            StzAbs(cpu, 0xada1, CUP_DEPTH);
            LdaAbs(cpu, 0xada4, UFO_CONTACT);
            if (Beq(cpu, 0xada7)) return CupFlyOver(cpu);
        }
        GUEST_CALL(JslBody(cpu, 0xada9, CupDepthAt));
        StaAbs(cpu, 0xadad, CUP_DEPTH);
        if (Bne(cpu, 0xadb0)) return CupFlyDepth(cpu);
        return CupFlyOver(cpu);
    }
    LdaAbs(cpu, 0xae61, GRAVITY);
    Clc(cpu, 0xae64);
    AdcAbs(cpu, 0xae65, VELOCITY_Z);
    StaAbs(cpu, 0xae68, VELOCITY_Z);
    if (!Bpl(cpu, 0xae6b)) {
        LdaAbs(cpu, 0xae6d, Z_FRACTION);
        Clc(cpu, 0xae70);
        AdcAbs(cpu, 0xae71, VELOCITY_Z);
        LdaAbs(cpu, 0xae74, Z_LEVEL);
        AdcImm(cpu, 0xae77, 0xffff);
        if (!Bcs(cpu, 0xae7a)) {
            LdaAbs(cpu, 0xae7c, Z_FRACTION);
            NegateA(cpu, 0xae7f);
            StaAbs(cpu, 0xae83, VELOCITY_Z);
        }
    }
    LdaAbs(cpu, 0xae86, SINK_LEVEL);
    OraAbs(cpu, 0xae89, SINK_FRACTION);
    if (!Bne(cpu, 0xae8c)) {
        GUEST_CALL(JslBody(cpu, 0xae8e, CupDepthAt));
        LdaAbs(cpu, 0xae92, FLOOR_FRACTION);
        StaAbs(cpu, 0xae95, SINK_FRACTION);
        LdaAbs(cpu, 0xae98, FLOOR_LEVEL);
        StaAbs(cpu, 0xae9b, SINK_LEVEL);
    }
    CompareLong(cpu, 0xae9e, SINK_LEVEL, Z_LEVEL, SINK_FRACTION, Z_FRACTION);
    if (!Bcs(cpu, 0xaeac)) {
        return Rtl(cpu, 0xaeae);
    }
    StaAbs(cpu, 0xaeaf, Z_FRACTION);
    LdaAbs(cpu, 0xaeb2, SINK_LEVEL);
    StaAbs(cpu, 0xaeb5, Z_LEVEL);
    StzAbs(cpu, 0xaeb8, VELOCITY_Z);
    StzAbs(cpu, 0xaebb, VELOCITY_X);
    StzAbs(cpu, 0xaebe, VELOCITY_Y);
    KDC_HAPTIC(cpu, KDC_HAPTIC_CUP_SINK);
    IncAbs(cpu, 0xaec1, SINKING);
    LdaImm(cpu, 0xaec4, 0xffff);
    StaAbs(cpu, 0xaec7, BALL_LAYER);
    LdaAbs(cpu, 0xaeca, LIVE_PLAYER_INDEX);
    LdxAbs(cpu, 0xaecd, HOLE_WINNER);
    if (!Bpl(cpu, 0xaed0)) {
        StaAbs(cpu, 0xaed2, HOLE_WINNER);
    }
    LdxAbs(cpu, 0xaed5, LIVE_PLAYER);
    LdaImm(cpu, 0xaed8, 1);
    StaAbsX(cpu, 0xaedb, PLAYER_POSE);
    LdaImm(cpu, 0xaede, 0);
    GUEST_CALL(JslGuest(cpu, 0xaee1, AT(KdcHleVolumeSet)));
    LdxAbs(cpu, 0xaee5, ACTIVE_EFFECT);
    LdaLongX(cpu, 0xaee8, CUP_SOUNDS);
    AndImm(cpu, 0xaeec, 0x00ff);
    return JumpOut(cpu, 0xaeef, AT(KdcHleSoundEffectPlay));
}

/* $82:ADB2 */
static RecompReturn CupFlyOver(CpuState *cpu) {
    StzAbs(cpu, 0xadb2, SINKING);
    return JumpOut(cpu, 0xadb5, AT(KdcHleBallLanding));
}

/* $82:ADB9 */
static RecompReturn CupFlyDepth(CpuState *cpu) {
    enum { CATCH_FRACTION = 0x02, CATCH_LEVEL = 0x04 };
    CmpImm(cpu, 0xadb9, 0x5000);
    if (!Beq(cpu, 0xadbc)) {
        CompareLong(cpu, 0xadbe, Z_LEVEL, FLOOR_LEVEL, Z_FRACTION, FLOOR_FRACTION);
        if (Bcs(cpu, 0xadcc)) return CupFlyOver(cpu);
        GUEST_CALL(JsrBody(cpu, 0xadce, CupLipBounce));
        LdaAbs(cpu, 0xadd1, FLOOR_FRACTION);
        StaAbs(cpu, 0xadd4, Z_FRACTION);
        LdaAbs(cpu, 0xadd7, FLOOR_LEVEL);
        StaAbs(cpu, 0xadda, Z_LEVEL);
        LdaAbs(cpu, 0xaddd, ACTIVE_EFFECT);
        CmpImm(cpu, 0xade0, UFO);
        if (!Bne(cpu, 0xade3)) {
            LdaLong(cpu, 0xade5, SLOPE_ACCELERATIONS);
            StaAbs(cpu, 0xade9, GRAVITY);
            LdxAbs(cpu, 0xadec, LIVE_PLAYER);
            IncAbsX(cpu, 0xadef, PLAYER_MISSES);
            LdaImm(cpu, 0xadf2, POSE_ROLLING);
            StaAbsX(cpu, 0xadf5, PLAYER_POSE);
            LdaImm(cpu, 0xadf8, 0);
            StaAbs(cpu, 0xadfb, BALL_LAYER);
            LdaImm(cpu, 0xadfe, 0);
            StaAbs(cpu, 0xae01, ACTIVE_EFFECT);
        }
        return JumpOut(cpu, 0xae04, AT(KdcHleBallGravity));
    }
    LdaAbs(cpu, 0xae08, FLOOR_FRACTION);
    Clc(cpu, 0xae0b);
    AdcLong(cpu, 0xae0c, CUP_CATCH_HEIGHT);
    StaDp(cpu, 0xae10, CATCH_FRACTION);
    LdaAbs(cpu, 0xae12, FLOOR_LEVEL);
    AdcImm(cpu, 0xae15, 0);
    StaDp(cpu, 0xae18, CATCH_LEVEL);
    LdaDp(cpu, 0xae1a, CATCH_LEVEL);
    CmpAbs(cpu, 0xae1c, Z_LEVEL);
    if (!Bne(cpu, 0xae1f)) {
        LdaDp(cpu, 0xae21, CATCH_FRACTION);
        CmpAbs(cpu, 0xae23, Z_FRACTION);
    }
    if (!Bcs(cpu, 0xae26)) {
        JmpAbs(cpu, 0xae28);
        return CupFlyOver(cpu);
    }
    KDC_HAPTIC(cpu, KDC_HAPTIC_CUP_SINK);
    LdaImm(cpu, 0xae2b, 1);
    StaAbs(cpu, 0xae2e, SINKING);
    StaAbs(cpu, 0xae31, AIRBORNE);
    LdaAbs(cpu, 0xae34, GRAVITY);
    Clc(cpu, 0xae37);
    AdcAbs(cpu, 0xae38, VELOCITY_Z);
    StaAbs(cpu, 0xae3b, VELOCITY_Z);
    LdaAbs(cpu, 0xae3e, FLOOR_FRACTION);
    StaAbs(cpu, 0xae41, SINK_FRACTION);
    LdaAbs(cpu, 0xae44, FLOOR_LEVEL);
    StaAbs(cpu, 0xae47, SINK_LEVEL);
    GUEST_CALL(JslBody(cpu, 0xae4a, CupBallTask));
    StzAbs(cpu, 0xae4e, VELOCITY_X);
    StzAbs(cpu, 0xae51, VELOCITY_Y);
    StopSpin(cpu, 0xae54);
    GUEST_CALL(JsrBody(cpu, 0xae5d, CupEffectEnd));
    return Rtl(cpu, 0xae60);
}

/* $82:AF09 */
static RecompReturn CupLipBounce(CpuState *cpu) {
    enum { ABS_VELOCITY_X = 0x00 };
    LdaAbs(cpu, 0xaf09, VELOCITY_X);
    NegateIfMinus(cpu, 0xaf0c);
    StaDp(cpu, 0xaf12, ABS_VELOCITY_X);
    LdaAbs(cpu, 0xaf14, VELOCITY_Y);
    NegateIfMinus(cpu, 0xaf17);
    Clc(cpu, 0xaf1d);
    AdcDp(cpu, 0xaf1e, ABS_VELOCITY_X);
    Tax(cpu, 0xaf20);
    LdaLong(cpu, 0xaf21, CUP_LIP_LIFT);
    GUEST_CALL(JslGuest(cpu, 0xaf25, AT(KdcHleMultiplyMixed)));
    LdaAbs(cpu, 0xaf29, PRODUCT_HIGH);
    StaAbs(cpu, 0xaf2c, VELOCITY_Z);
    LdxAbs(cpu, 0xaf2f, VELOCITY_X);
    LdaLong(cpu, 0xaf32, CUP_LIP_KEEP);
    GUEST_CALL(JslGuest(cpu, 0xaf36, AT(KdcHleMultiplyMixed)));
    LdaAbs(cpu, 0xaf3a, PRODUCT_HIGH);
    StaAbs(cpu, 0xaf3d, VELOCITY_X);
    LdxAbs(cpu, 0xaf40, VELOCITY_Y);
    LdaLong(cpu, 0xaf43, CUP_LIP_KEEP);
    GUEST_CALL(JslGuest(cpu, 0xaf47, AT(KdcHleMultiplyMixed)));
    LdaAbs(cpu, 0xaf4b, PRODUCT_HIGH);
    StaAbs(cpu, 0xaf4e, VELOCITY_Y);
    return CupPull(cpu);
}

/* $82:AF51. Accelerate toward the center. */
static RecompReturn CupPull(CpuState *cpu) {
    LdaLong(cpu, 0xaf51, CUP_PULL);
    Tax(cpu, 0xaf55);
    LdaAbs(cpu, 0xaf56, X_FRACTION);
    EorImm(cpu, 0xaf59, 0x8000);
    NegateA(cpu, 0xaf5c);
    GUEST_CALL(JslGuest(cpu, 0xaf60, AT(KdcHleBallFixedMultiply)));
    Clc(cpu, 0xaf64);
    AdcAbs(cpu, 0xaf65, VELOCITY_X);
    StaAbs(cpu, 0xaf68, VELOCITY_X);
    LdaLong(cpu, 0xaf6b, CUP_PULL);
    Tax(cpu, 0xaf6f);
    LdaAbs(cpu, 0xaf70, Y_FRACTION);
    EorImm(cpu, 0xaf73, 0x8000);
    NegateA(cpu, 0xaf76);
    GUEST_CALL(JslGuest(cpu, 0xaf7a, AT(KdcHleBallFixedMultiply)));
    Clc(cpu, 0xaf7e);
    AdcAbs(cpu, 0xaf7f, VELOCITY_Y);
    StaAbs(cpu, 0xaf82, VELOCITY_Y);
    GUEST_CALL(JslGuest(cpu, 0xaf85, AT(KdcHleBallHeadingUpdate)));
    return Rts(cpu, 0xaf89);
}

/* $82:AFE9. Lower the floor by the cup's depth under the ball, and return it: $5000 in the
 * center. */
static RecompReturn CupDepthAt(CpuState *cpu) {
    enum { ROW_OFFSET = 0x00, DEPTH = 0x00 };
    LdaAbs(cpu, 0xafe9, Y_FRACTION);
    if (!Bpl(cpu, 0xafec)) {
        EorImm(cpu, 0xafee, 0xffff);
    }
    LsrA(cpu, 0xaff1);
    LsrA(cpu, 0xaff2);
    LsrA(cpu, 0xaff3);
    LsrA(cpu, 0xaff4);
    AndImm(cpu, 0xaff5, 0x07c0);
    StaDp(cpu, 0xaff8, ROW_OFFSET);
    LdaAbs(cpu, 0xaffa, X_FRACTION);
    if (!Bpl(cpu, 0xaffd)) {
        EorImm(cpu, 0xafff, 0xffff);
    }
    Xba(cpu, 0xb002);
    AndImm(cpu, 0xb003, 0x00fc);
    LsrA(cpu, 0xb006);
    Clc(cpu, 0xb007);
    AdcDp(cpu, 0xb008, ROW_OFFSET);
    Tax(cpu, 0xb00a);
    LdaLongX(cpu, 0xb00b, CUP_DEPTHS);
    StaDp(cpu, 0xb00f, DEPTH);
    LdaAbs(cpu, 0xb011, FLOOR_FRACTION);
    Sec(cpu, 0xb014);
    SbcDp(cpu, 0xb015, DEPTH);
    StaAbs(cpu, 0xb017, FLOOR_FRACTION);
    LdaAbs(cpu, 0xb01a, FLOOR_LEVEL);
    SbcImm(cpu, 0xb01d, 0);
    StaAbs(cpu, 0xb020, FLOOR_LEVEL);
    LdyDp(cpu, 0xb023, DEPTH);
    Tya(cpu, 0xb025);
    return Rtl(cpu, 0xb026);
}

/* $82:B027 */
static RecompReturn CupEffectEnd(CpuState *cpu) {
    LdaLong(cpu, 0xb027, SLOPE_ACCELERATIONS);
    StaAbs(cpu, 0xb02b, GRAVITY);
    LdaAbs(cpu, 0xb02e, LAST_EFFECT);
    CmpImm(cpu, 0xb031, PARASOL);
    if (!Beq(cpu, 0xb034)) {
        CmpImm(cpu, 0xb036, FROZEN);
        if (Bne(cpu, 0xb039)) return Rts(cpu, 0xb047);
    }
    LdxAbs(cpu, 0xb03b, LIVE_PLAYER);
    LdaImm(cpu, 0xb03e, 1);
    StaAbsX(cpu, 0xb041, PLAYER_POSE);
    StzAbs(cpu, 0xb044, LAST_EFFECT);
    return Rts(cpu, 0xb047);
}

/* $82:B048. Tell the cup's flag once when the ball is close. */
static RecompReturn CupNear(CpuState *cpu) {
    LdaAbs(cpu, 0xb048, X_FRACTION);
    CmpImm(cpu, 0xb04b, 0x4000);
    if (!Bcc(cpu, 0xb04e)) {
        CmpImm(cpu, 0xb050, 0xc000);
        if (!Bcs(cpu, 0xb053)) {
            LdaAbs(cpu, 0xb055, Y_FRACTION);
            CmpImm(cpu, 0xb058, 0x4000);
            if (!Bcc(cpu, 0xb05b)) {
                CmpImm(cpu, 0xb05d, 0xc000);
                if (Bcc(cpu, 0xb060)) return CupNearHeight(cpu);
            }
        }
    }
    JmpAbs(cpu, 0xb062);
    return CupFar(cpu);
}

/* $82:B065 */
static RecompReturn CupNearHeight(CpuState *cpu) {
    LdxAbs(cpu, 0xb065, AIRBORNE);
    if (!Beq(cpu, 0xb068)) {
        LdaImm(cpu, 0xb06a, 0x2d41);
        Clc(cpu, 0xb06d);
        AdcAbs(cpu, 0xb06e, FLOOR_FRACTION);
        Tax(cpu, 0xb071);
        LdaAbs(cpu, 0xb072, FLOOR_LEVEL);
        AdcImm(cpu, 0xb075, 0);
        CmpAbs(cpu, 0xb078, Z_LEVEL);
        if (!Bne(cpu, 0xb07b)) {
            CpxAbs(cpu, 0xb07d, Z_FRACTION);
        }
        if (Bcc(cpu, 0xb080)) return CupFar(cpu);
    }
    LdxAbs(cpu, 0xb082, LIVE_PLAYER);
    LdaAbsX(cpu, 0xb085, PLAYER_ON_FLOOR);
    if (!Bne(cpu, 0xb088)) {
        IncAbsX(cpu, 0xb08a, PLAYER_ON_FLOOR);
        LdxAbs(cpu, 0xb08d, GOAL_STAR_TASK);
        LdaAbs(cpu, 0xb090, LIVE_PLAYER);
        StaAbsX(cpu, 0xb093, GOAL_STAR_PLAYER);
        IncAbsX(cpu, 0xb096, GOAL_STAR_TOUCHED);
    }
    return Rts(cpu, 0xb099);
}

/* $82:B09A */
static RecompReturn CupFar(CpuState *cpu) {
    LdxAbs(cpu, 0xb09a, LIVE_PLAYER);
    StzAbsX(cpu, 0xb09d, PLAYER_ON_FLOOR);
    StzAbsX(cpu, 0xb0a0, PLAYER_TOOK_FOE);
    return Rts(cpu, 0xb0a3);
}

/* $83:ABAD. Queue event A for the status bar, which takes 16. */
static RecompReturn HudEventPlayer(CpuState *cpu) {
    LdxAbs(cpu, 0xabad, HUD_EVENT_CURSOR);
    AndImm(cpu, 0xabb0, 0x00ff);
    OraImm(cpu, 0xabb3, 0);
    StaAbsX(cpu, 0xabb6, HUD_EVENTS);
    LdaAbs(cpu, 0xabb9, HUD_EVENT_CURSOR);
    IncA(cpu, 0xabbc);
    IncA(cpu, 0xabbd);
    AndImm(cpu, 0xabbe, 0x001f);
    StaAbs(cpu, 0xabc1, HUD_EVENT_CURSOR);
    return Rtl(cpu, 0xabc4);
}

/* $83:ABC5 */
static RecompReturn HudEventHurt(CpuState *cpu) {
    LdxAbs(cpu, 0xabc5, HUD_EVENT_CURSOR);
    AndImm(cpu, 0xabc8, 0x00ff);
    OraImm(cpu, 0xabcb, 0x0100);
    StaAbsX(cpu, 0xabce, HUD_EVENTS);
    LdaAbs(cpu, 0xabd1, HUD_EVENT_CURSOR);
    IncA(cpu, 0xabd4);
    IncA(cpu, 0xabd5);
    AndImm(cpu, 0xabd6, 0x001f);
    StaAbs(cpu, 0xabd9, HUD_EVENT_CURSOR);
    return Rtl(cpu, 0xabdc);
}

/* ---- For the aiming code and the hole setup ---------------------------------------- */

/* $82:8EBE. X:A = square of the distance from the ball to (TARGET_X, TARGET_Y). */
static RecompReturn SquaredDistance(CpuState *cpu) {
    enum { SQUARE_X = 0x04 };
    LdaDp(cpu, 0x8ebe, TARGET_X);
    Sec(cpu, 0x8ec0);
    SbcAbs(cpu, 0x8ec1, X_FRACTION + 1);
    NegateIfMinus(cpu, 0x8ec4);
    StaDp(cpu, 0x8eca, TARGET_X);
    Tax(cpu, 0x8ecc);
    GUEST_CALL(JslGuest(cpu, 0x8ecd, AT(KdcHleMultiplyUnsigned)));
    LdaAbs(cpu, 0x8ed1, PRODUCT);
    StaDp(cpu, 0x8ed4, SQUARE_X);
    LdaAbs(cpu, 0x8ed6, PRODUCT_HIGH);
    StaDp(cpu, 0x8ed9, SQUARE_X + 2);
    LdaDp(cpu, 0x8edb, TARGET_Y);
    Sec(cpu, 0x8edd);
    SbcAbs(cpu, 0x8ede, Y_FRACTION + 1);
    NegateIfMinus(cpu, 0x8ee1);
    StaDp(cpu, 0x8ee7, TARGET_Y);
    Tax(cpu, 0x8ee9);
    GUEST_CALL(JslGuest(cpu, 0x8eea, AT(KdcHleMultiplyUnsigned)));
    LdaAbs(cpu, 0x8eee, PRODUCT);
    Clc(cpu, 0x8ef1);
    AdcDp(cpu, 0x8ef2, SQUARE_X);
    Tax(cpu, 0x8ef4);
    LdaDp(cpu, 0x8ef5, SQUARE_X + 2);
    AdcAbs(cpu, 0x8ef7, PRODUCT_HIGH);
    return Rts(cpu, 0x8efa);
}

/* $82:8E41. While the hole has no cup, the nearest foe left stands in for its position. */
static RecompReturn NearestFoe(CpuState *cpu) {
    enum { OBJECT = 0x0a, LEAST_DISTANCE = 0x0c, NEAREST_OBJECT = 0x10 };
    LdxAbs(cpu, 0x8e41, LAST_FOE_TASK);
    if (Bpl(cpu, 0x8e44)) return Rtl(cpu, 0x8ebd);
    LdaImm(cpu, 0x8e46, 0xffff);
    StaDp(cpu, 0x8e49, LEAST_DISTANCE);
    StaDp(cpu, 0x8e4b, LEAST_DISTANCE + 2);
    StaDp(cpu, 0x8e4d, NEAREST_OBJECT);
    LdxImm(cpu, 0x8e4f, 0);
    for (;;) {
        StxDp(cpu, 0x8e52, OBJECT);
        LdaAbsX(cpu, 0x8e54, OBJECT_KIND);
        if (Bmi(cpu, 0x8e57)) break;
        CmpImm(cpu, 0x8e59, KIND_FOE);
        if (!Bcc(cpu, 0x8e5c)) {
            CmpImm(cpu, 0x8e5e, KIND_FOE_END);
            if (Bcc(cpu, 0x8e61)) {
                Txy(cpu, 0x8e85);
                LdxAbsY(cpu, 0x8e86, OBJECT_TASK);
                LdaAbsX(cpu, 0x8e89, FOE_HIT_BY);
                CmpImm(cpu, 0x8e8c, NOBODY);
                if (!Bne(cpu, 0x8e8f)) {
                    Tyx(cpu, 0x8e91);
                    LdaAbsX(cpu, 0x8e92, OBJECT_X);
                    Xba(cpu, 0x8e95);
                    OraImm(cpu, 0x8e96, 0x0080);
                    StaDp(cpu, 0x8e99, TARGET_X);
                    LdaAbsX(cpu, 0x8e9b, OBJECT_Y);
                    Xba(cpu, 0x8e9e);
                    OraImm(cpu, 0x8e9f, 0x0080);
                    StaDp(cpu, 0x8ea2, TARGET_Y);
                    GUEST_CALL(JsrBody(cpu, 0x8ea4, SquaredDistance));
                    CmpDp(cpu, 0x8ea7, LEAST_DISTANCE + 2);
                    bool nearer;
                    if (Beq(cpu, 0x8ea9)) {
                        CpxDp(cpu, 0x8eaf, LEAST_DISTANCE);
                        nearer = !Bcs(cpu, 0x8eb1);
                    } else {
                        nearer = !Bcs(cpu, 0x8eab);
                        if (nearer) Bra(cpu, 0x8ead);
                    }
                    if (nearer) {
                        StaDp(cpu, 0x8eb3, LEAST_DISTANCE + 2);
                        StxDp(cpu, 0x8eb5, LEAST_DISTANCE);
                        LdaDp(cpu, 0x8eb7, OBJECT);
                        StaDp(cpu, 0x8eb9, NEAREST_OBJECT);
                        Bra(cpu, 0x8ebb);
                    }
                }
            }
        }
        LdxDp(cpu, 0x8e63, OBJECT);
        Inx(cpu, 0x8e65);
        Inx(cpu, 0x8e66);
        CpxImm(cpu, 0x8e67, 0x0022);
        if (!Bcc(cpu, 0x8e6a)) break;
    }
    LdxDp(cpu, 0x8e6c, NEAREST_OBJECT);
    LdaAbsX(cpu, 0x8e6e, OBJECT_X);
    StaAbs(cpu, 0x8e71, CUP_X_CELL);
    LdaAbsX(cpu, 0x8e74, OBJECT_Y);
    StaAbs(cpu, 0x8e77, CUP_Y_CELL);
    LdaImm(cpu, 0x8e7a, 0x8000);
    StaAbs(cpu, 0x8e7d, CUP_X_FRACTION);
    StaAbs(cpu, 0x8e80, CUP_Y_FRACTION);
    Bra(cpu, 0x8e83);
    return Rtl(cpu, 0x8ebd);
}

/* $82:9E96 */
static RecompReturn BeltHalfFar(CpuState *cpu) {
    GUEST_CALL(JsrBody(cpu, 0x9e96, BeltHalf));
    return Rtl(cpu, 0x9e99);
}

/* $82:ACBF. Find the tee, the first cell of kind $0C or $C3. Its index is negative if the
 * course has none. */
static RecompReturn FindTee(CpuState *cpu) {
    enum { COLUMNS = 0x00, ROWS = 0x02, COLUMN = 0x04, ROW = 0x06 };
    LdaAbs(cpu, 0xacbf, COURSE_WIDTH);
    StaDp(cpu, 0xacc2, COLUMNS);
    LdaAbs(cpu, 0xacc4, COURSE_HEIGHT);
    StaDp(cpu, 0xacc7, ROWS);
    StzDp(cpu, 0xacc9, COLUMN);
    StzDp(cpu, 0xaccb, ROW);
    LdxImm(cpu, 0xaccd, 0);
    Sep(cpu, 0xacd0, 0x20);
    for (;;) {
        LdaAbsX(cpu, 0xacd2, CELL_FLOOR_KINDS);
        CmpImm(cpu, 0xacd5, KIND_TEE);
        if (Beq(cpu, 0xacd7)) break;
        CmpImm(cpu, 0xacd9, KIND_TEE_OTHER);
        if (Beq(cpu, 0xacdb)) break;
        Inx(cpu, 0xacdd);
        IncDp(cpu, 0xacde, COLUMN);
        LdaDp(cpu, 0xace0, COLUMN);
        CmpDp(cpu, 0xace2, COLUMNS);
        if (Bne(cpu, 0xace4)) continue;
        StzDp(cpu, 0xace6, COLUMN);
        IncDp(cpu, 0xace8, ROW);
        LdaDp(cpu, 0xacea, ROW);
        CmpDp(cpu, 0xacec, ROWS);
        if (Bne(cpu, 0xacee)) continue;
        Rep(cpu, 0xacf0, 0x20);
        LdaImm(cpu, 0xacf2, 0xffff);
        StaAbs(cpu, 0xacf5, TEE_CELL);
        return Rtl(cpu, 0xacf8);
    }
    Rep(cpu, 0xacf9, 0x20);
    StxAbs(cpu, 0xacfb, TEE_CELL);
    LdaDp(cpu, 0xacfe, COLUMN);
    StaAbs(cpu, 0xad00, TEE_X);
    LdaDp(cpu, 0xad03, ROW);
    StaAbs(cpu, 0xad05, TEE_Y);
    LdaAbsX(cpu, 0xad08, CELL_ELEVATIONS);
    AndImm(cpu, 0xad0b, 0x00ff);
    IncA(cpu, 0xad0e);
    StaAbs(cpu, 0xad0f, TEE_LEVEL);
    return Rtl(cpu, 0xad12);
}

/* $82:AF90. Start the mark that rises from the cup when a hole of a match ends, twice with two
 * players: at once and 30 frames later. */
static RecompReturn Tasks5E(CpuState *cpu) {
    LdaAbs(cpu, 0xaf90, TWO_PLAYER);
    if (!Beq(cpu, 0xaf93)) {
        LdaImm(cpu, 0xaf95, TASK_CUP_REWARD);
        GUEST_CALL(JslGuest(cpu, 0xaf98, AT(KdcHleTaskCreate)));
        LdaImm(cpu, 0xaf9c, 0);
        StaAbsY(cpu, 0xaf9f, REWARD_DELAY);
    }
    LdaImm(cpu, 0xafa2, TASK_CUP_REWARD);
    GUEST_CALL(JslGuest(cpu, 0xafa5, AT(KdcHleTaskCreate)));
    LdaImm(cpu, 0xafa9, 0x001e);
    StaAbsY(cpu, 0xafac, REWARD_DELAY);
    return Rtl(cpu, 0xafaf);
}

/* $82:AFB0. A = direction from the ball to the cup. */
static RecompReturn CupDirection(CpuState *cpu) {
    enum { BALL_PLACE = 0xb0 };                   /* Y, then X, in 1/256 cells */
    LdxAbs(cpu, 0xafb0, Y_CELL);
    LdaAbs(cpu, 0xafb3, Y_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0xafb6, AT(KdcHleRoundToByte)));
    StaDp(cpu, 0xafba, BALL_PLACE);
    LdxAbs(cpu, 0xafbc, CUP_Y_CELL);
    LdaAbs(cpu, 0xafbf, CUP_Y_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0xafc2, AT(KdcHleRoundToByte)));
    Sec(cpu, 0xafc6);
    SbcDp(cpu, 0xafc7, BALL_PLACE);
    Pha(cpu, 0xafc9);
    LdxAbs(cpu, 0xafca, X_CELL);
    LdaAbs(cpu, 0xafcd, X_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0xafd0, AT(KdcHleRoundToByte)));
    StaDp(cpu, 0xafd4, BALL_PLACE);
    LdxAbs(cpu, 0xafd6, CUP_X_CELL);
    LdaAbs(cpu, 0xafd9, CUP_X_FRACTION);
    GUEST_CALL(JslGuest(cpu, 0xafdc, AT(KdcHleRoundToByte)));
    Sec(cpu, 0xafe0);
    SbcDp(cpu, 0xafe1, BALL_PLACE);
    Plx(cpu, 0xafe3);
    GUEST_CALL(JslGuest(cpu, 0xafe4, AT(KdcHleDirection)));
    return Rtl(cpu, 0xafe8);
}

/* $82:C85F. Carry set: the ball is over a water floor, and there is water. */
static RecompReturn OverWater(CpuState *cpu) {
    LdaAbs(cpu, 0xc85f, WATER_OFF);
    if (!Bne(cpu, 0xc862)) {
        LdaAbs(cpu, 0xc864, FLOOR_KIND);
        CmpImm(cpu, 0xc867, KIND_WATER);
        if (!Bcc(cpu, 0xc86a)) {
            CmpImm(cpu, 0xc86c, KIND_WATER_END);
            if (!Bcs(cpu, 0xc86f)) {
                Sec(cpu, 0xc871);
                return Rtl(cpu, 0xc872);
            }
        }
    }
    Clc(cpu, 0xc873);
    return Rtl(cpu, 0xc874);
}

/* ---- Entries ------------------------------------------------------------------ */

/* Handlers, and the points after each wait. X(PC, bytes its return pops, body). */
#define ENTRIES(X) \
    X(0x828000, 3, WaterRoll) \
    X(0x8280f6, 3, WaterFly) \
    X(0x828656, 3, KrackoRoll) \
    X(0x8286b9, 3, KrackoFly) \
    X(0x828963, 3, FoeRollPast) \
    X(0x828967, 3, FoeTouch) \
    X(0x828efb, 3, SandLand) \
    X(0x828f30, 3, SandRoll) \
    X(0x828f77, 3, BouncePadLand) \
    X(0x828f9d, 3, BouncePadRoll) \
    X(0x828fe3, 3, BumperRoll) \
    X(0x828ff1, 3, BumperFly) \
    X(0x829342, 3, VentXFly) \
    X(0x829356, 3, VentXRoll) \
    X(0x82938e, 3, VentYFly) \
    X(0x8293a2, 3, VentYRoll) \
    X(0x8294d3, 3, WhispyFly) \
    X(0x82957c, 3, WhispyRoll) \
    X(0x829653, 3, BobbingGordoFly) \
    X(0x829693, 3, BobbingGordoRoll) \
    X(0x829858, 3, StillGordoFly) \
    X(0x82987b, 3, StillGordoRoll) \
    X(0x8298f8, 3, PathGordoFly) \
    X(0x829940, 3, PathGordoRoll) \
    X(0x829cbf, 3, BeltRollMinusY) \
    X(0x829cfc, 3, BeltRollPlusX) \
    X(0x829d39, 3, BeltRollPlusY) \
    X(0x829d76, 3, BeltRollMinusX) \
    X(0x829db3, 3, BeltLandMinusY) \
    X(0x829dd7, 3, BeltLandPlusX) \
    X(0x829dfb, 3, BeltLandPlusY) \
    X(0x829e1f, 3, BeltLandMinusX) \
    X(0x829ef9, 3, SpinnerRoll74) \
    X(0x829f02, 3, SpinnerRoll78) \
    X(0x829f0b, 3, SpinnerRoll70) \
    X(0x829f12, 3, SpinnerRoll76) \
    X(0x829f1b, 3, SpinnerRoll7A) \
    X(0x829f24, 3, SpinnerRoll72) \
    X(0x829f2b, 3, SpinnerRoll75) \
    X(0x829f34, 3, SpinnerRoll79) \
    X(0x829f3d, 3, SpinnerRoll71) \
    X(0x829f44, 3, SpinnerRoll77) \
    X(0x829f4d, 3, SpinnerRoll7B) \
    X(0x829f56, 3, SpinnerRoll73) \
    X(0x829fd1, 3, SpinnerFly74) \
    X(0x829fda, 3, SpinnerFly78) \
    X(0x829fe3, 3, SpinnerFly70) \
    X(0x829fed, 3, SpinnerFly76) \
    X(0x829ff6, 3, SpinnerFly7A) \
    X(0x829fff, 3, SpinnerFly72) \
    X(0x82a008, 3, SpinnerFly75) \
    X(0x82a011, 3, SpinnerFly79) \
    X(0x82a01a, 3, SpinnerFly71) \
    X(0x82a023, 3, SpinnerFly77) \
    X(0x82a02c, 3, SpinnerFly7B) \
    X(0x82a035, 3, SpinnerFly73) \
    X(0x82a175, 3, SpinnerSwitchRoll) \
    X(0x82a1b1, 3, SpinnerSwitchLand) \
    X(0x82a25d, 3, SkySwitchLand) \
    X(0x82a2f5, 3, SkySwitchRoll) \
    X(0x82a3eb, 3, WaterSwitchLand) \
    X(0x82a43e, 3, WaterSwitchRoll) \
    X(0x82a55e, 3, SpikesLand) \
    X(0x82a576, 3, SpikesRoll) \
    X(0x82a5b1, 3, BoosterLand) \
    X(0x82a5e6, 3, BoosterRoll) \
    X(0x82a6c7, 3, ArrowLandAlongY) \
    X(0x82a70b, 3, ArrowLandAlongX) \
    X(0x82a74f, 3, ArrowRollAlongY) \
    X(0x82a783, 3, ArrowRollAlongX) \
    X(0x82a7dd, 3, CurrentLand) \
    X(0x82a88c, 3, CurrentRoll) \
    X(0x82a980, 3, WarpLand) \
    X(0x82a9db, 3, WarpRoll) \
    X(0x82ad36, 3, CupRoll) \
    X(0x82ad8e, 3, CupFly) \
    X(0x82897a, 3, FoeTouchCollected) \
    X(0x828a4f, 2, FoeOfferAbility) \
    X(0x828a67, 2, FoeTakeAbility) \
    X(0x828a87, 2, FoeAbilityTaken) \
    X(0x828abc, 2, FoeStarsCounted) \
    X(0x828be1, 2, CupAppearDecodeWait) \
    X(0x828be9, 2, CupAppearScrolled) \
    X(0x828bf0, 2, CupAppearTilesLoaded) \
    X(0x828bfc, 2, CupAppearFlashed) \
    X(0x828c0f, 2, CupAppearOpened) \
    X(0x828c25, 2, CupSceneWaitAgain) \
    X(0x828c43, 2, CupSceneReturnAgain) \
    X(0x828ce2, 2, CupSceneFlashWait) \
    X(0x828d03, 2, CupSceneOpenTasks) \
    X(0x828d46, 2, CupSceneOpenSound) \
    X(0x828d93, 2, CupSceneScrollStep) \
    X(0x828de6, 2, RouletteButtonTest) \
    X(0x82a1a0, 3, SpinnerSwitchRollHit) \
    X(0x82a1ec, 3, SpinnerSwitchLandHit) \
    X(0x82a2e3, 3, SkySwitchLandChanged) \
    X(0x82a348, 2, SkyChangeDecode) \
    X(0x82a356, 2, SkyChangePause) \
    X(0x82a35d, 2, SkyChangeShowFigure) \
    X(0x82a360, 2, SkyChangeFigureShown) \
    X(0x82a367, 2, SkyChangeWait) \
    X(0x82a373, 2, SkyChangeColorsBack) \
    X(0x82a37a, 2, SkyChangeLastPause) \
    X(0x82a381, 2, SkyChangeDone) \
    X(0x82a3c7, 2, SkyChangeStartColors) \
    X(0x82a3ce, 2, SkyChangeStartFigure) \
    X(0x82a432, 3, WaterSwitchLandDone) \
    X(0x82a451, 3, WaterSwitchRollDone) \
    X(0x82a46d, 2, WaterToggleOtherBall) \
    X(0x82a4e2, 2, WaterDissolve) \
    X(0x82a501, 2, WaterDissolveStarted) \
    X(0x82a50e, 2, WaterDissolveEarlyStep) \
    X(0x82a513, 2, WaterDissolveEarlyCount) \
    X(0x82a527, 2, WaterDissolveColorsLoaded) \
    X(0x82a530, 2, WaterDissolveLateStep) \
    X(0x82a535, 2, WaterDissolveLateTest) \
    X(0x82a5a3, 3, SpikesHit) \
    X(0x82a9cf, 3, WarpLandDone) \
    X(0x82a9f6, 3, WarpRollDone) \
    X(0x82aa2a, 2, WarpLaunchOne) \
    X(0x82aa47, 2, WarpLaunchTwo) \
    X(0x82aac7, 2, WarpArrive) \
    X(0x82ab3a, 2, WarpWaitReady) \
    X(0x82ab43, 2, WarpScroll) \
    X(0x82ab86, 2, WarpShowBall) \
    X(0x82aba7, 2, WarpDone) \
    X(0x82abad, 2, WarpScrollBack)

#define WRAPPER(pc, frame, name) \
    static RecompReturn name##Entry(CpuState *cpu) { \
        return GuestNative16(cpu) ? GuestContinue(cpu, (uint16_t)pc, name) \
                                  : GuestDecline(cpu, (uint16_t)pc); \
    }
ENTRIES(WRAPPER)
#define ROW(pc, frame, name) { pc, frame, name##Entry },
const KdcFloorEntry kdc_special_floor_entries[] = { ENTRIES(ROW) };
const unsigned kdc_special_floor_entry_count =
    sizeof(kdc_special_floor_entries) / sizeof(*kdc_special_floor_entries);

/* Routines that other code calls too, mostly the aiming preview. */
RecompReturn KdcHleFloorCameraGoalFromWorld(CpuState *cpu) {
    return GuestEnter(cpu, 0xa430, 3, GuestNative16(cpu), CameraGoalFromWorld);
}
RecompReturn KdcHleFloorWaterDragUnder(CpuState *cpu) {
    return GuestEnter(cpu, 0x8344, 3, GuestNative16(cpu), WaterDragUnder);
}
RecompReturn KdcHleFloorWaterDragSinking(CpuState *cpu) {
    return GuestEnter(cpu, 0x836e, 3, GuestNative16(cpu), WaterDragSinking);
}
RecompReturn KdcHleFloorWaterHeight(CpuState *cpu) {
    return GuestEnter(cpu, 0x83b9, 3, GuestNative16(cpu), WaterHeight);
}
RecompReturn KdcHleFloorWaterDepth(CpuState *cpu) {
    return GuestEnter(cpu, 0x83dd, 3, GuestNative16(cpu), WaterDepth);
}
RecompReturn KdcHleFloorBumperTest(CpuState *cpu) {
    return GuestEnter(cpu, 0x9019, 3, GuestNative16(cpu), BumperTest);
}
RecompReturn KdcHleFloorCupBallTask(CpuState *cpu) {
    return GuestEnter(cpu, 0xad13, 3, GuestNative16(cpu), CupBallTask);
}
RecompReturn KdcHleFloorCupDepthAt(CpuState *cpu) {
    return GuestEnter(cpu, 0xafe9, 3, GuestNative16(cpu), CupDepthAt);
}
RecompReturn KdcHleFloorHudEventPlayer(CpuState *cpu) {
    return GuestEnter(cpu, 0xabad, 3, GuestNative16(cpu), HudEventPlayer);
}
RecompReturn KdcHleFloorHudEventHurt(CpuState *cpu) {
    return GuestEnter(cpu, 0xabc5, 3, GuestNative16(cpu), HudEventHurt);
}
RecompReturn KdcHleFloorNearestFoe(CpuState *cpu) {
    return GuestEnter(cpu, 0x8e41, 3, GuestNative16(cpu), NearestFoe);
}
RecompReturn KdcHleFloorBeltHalfFar(CpuState *cpu) {
    return GuestEnter(cpu, 0x9e96, 3, GuestNative16(cpu), BeltHalfFar);
}
RecompReturn KdcHleFloorFindTee(CpuState *cpu) {
    return GuestEnter(cpu, 0xacbf, 3, GuestNative16(cpu), FindTee);
}
RecompReturn KdcHleFloorTasks5E(CpuState *cpu) {
    return GuestEnter(cpu, 0xaf90, 3, GuestNative16(cpu), Tasks5E);
}
RecompReturn KdcHleFloorCupDirection(CpuState *cpu) {
    return GuestEnter(cpu, 0xafb0, 3, GuestNative16(cpu), CupDirection);
}
RecompReturn KdcHleFloorOverWater(CpuState *cpu) {
    return GuestEnter(cpu, 0xc85f, 3, GuestNative16(cpu), OverWater);
}

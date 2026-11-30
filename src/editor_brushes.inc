/* Brush values refer to the original terrain, object and edge flag planes. */
#define COUNT(array) ((int)(sizeof(array) / sizeof(*(array))))
#define GROUP(name, array) {name, array, COUNT(array)}
enum { RAISE = 28, LOWER, TEE = 0x0c, EDGE = 0xc4 };

static const KdcEditorBrush ground[] = {
    {"GRASS", 1}, {"GAP", 0}, {"RAISE", RAISE}, {"LOWER", LOWER},
    {"PEAK", 2}, {"DIP", 3}
};
static const KdcEditorBrush slopes[] = {
    {"SLOPE SOUTH", 4}, {"SLOPE EAST", 5}, {"SLOPE NORTH", 6}, {"SLOPE WEST", 7}
};
static const KdcEditorBrush corners[] = {
    {"INNER SE", 8}, {"INNER NE", 9}, {"INNER NW", 10}, {"INNER SW", 11},
    {"OUTER SE", 12}, {"OUTER NE", 13}, {"OUTER NW", 14}, {"OUTER SW", 15}
};
static const KdcEditorBrush diagonal[] = {
    {"SE TOP", 16}, {"NE TOP", 17}, {"NW TOP", 18}, {"SW TOP", 19},
    {"SE MIDDLE", 24}, {"NE MIDDLE", 25}, {"NW MIDDLE", 26}, {"SW MIDDLE", 27},
    {"SE BOTTOM", 20}, {"NE BOTTOM", 21}, {"NW BOTTOM", 22}, {"SW BOTTOM", 23}
};
static const KdcEditorBrush tee[] = {{"TEE", TEE}};
static const KdcEditorBrush enemies[] = {
    {"WADDLE DEE", 0x40}, {"ROCKY", 0x41}, {"WADDLE DOO", 0x42}, {"FLAMER", 0x43},
    {"SPINEY", 0x44}, {"TWISTER", 0x45}, {"WHEELIE", 0x46}, {"SPARKY", 0x47},
    {"STARMAN", 0x48}, {"CHILLY", 0x49}, {"BROOM HATTER", 0x4a}, {"SQUISHY", 0x4b},
    {"KABU", 0x4c}, {"GASPAR", 0x4d}, {"PUMPKIN", 0x4e}, {"UFO", 0x4f},
    {"HIGH GASPAR", 0x50}, {"HIGH PUMPKIN", 0x51}, {"HIGH UFO", 0x52}, {"TRANSFORMER", 0x57}
};
static const KdcEditorBrush hazards[] = {
    {"SAND", 4}, {"SPIKES", 5}, {"WHISPY WOODS", 2},
    {"KRACKO", 0xac}, {"KRACKO LIGHTNING 1", 0xad}, {"KRACKO LIGHTNING 2", 0xae}
};
static const KdcEditorBrush bumpers[] = {
    {"BUMPER N-S", 0x28}, {"BUMPER E-W", 0x29}, {"BUMPER SW", 0x2a},
    {"BUMPER NW", 0x2b}, {"BUMPER NE", 0x2c}, {"BUMPER SE", 0x2d},
    {"EDGE BUMPER SOUTH", EDGE}, {"EDGE BUMPER EAST", EDGE+1},
    {"EDGE BUMPER NORTH", EDGE+2}, {"EDGE BUMPER WEST", EDGE+3}
};
static const KdcEditorBrush movement[] = {
    {"ARROW SOUTH", 0x14}, {"ARROW EAST", 0x15}, {"ARROW NORTH", 0x16}, {"ARROW WEST", 0x17},
    {"BOOSTER SOUTH", 0x18}, {"BOOSTER EAST", 0x19}, {"BOOSTER NORTH", 0x1a}, {"BOOSTER WEST", 0x1b},
    {"AIR VENT N-S", 0x1c}, {"AIR VENT E-W", 0x1d},
    {"BOUNCE PAD", 0x24}, {"BOUNCE SLOPE S", 0x20}, {"BOUNCE SLOPE E", 0x21},
    {"BOUNCE SLOPE N", 0x22}, {"BOUNCE SLOPE W", 0x23}
};
static const KdcEditorBrush belts[] = {
    {"BELT SOUTH", 0x30}, {"BELT EAST", 0x31}, {"BELT NORTH", 0x32}, {"BELT WEST", 0x33},
    {"S SLOPE BELT UP", 0x34}, {"S SLOPE BELT DOWN", 0x35},
    {"E SLOPE BELT UP", 0x36}, {"E SLOPE BELT DOWN", 0x37},
    {"N SLOPE BELT UP", 0x38}, {"N SLOPE BELT DOWN", 0x39},
    {"W SLOPE BELT UP", 0x3a}, {"W SLOPE BELT DOWN", 0x3b}
};
static const KdcEditorBrush water[] = {
    {"WATER", 0x61}, {"CURRENT SOUTH", 0x10}, {"CURRENT EAST", 0x11},
    {"CURRENT NORTH", 0x12}, {"CURRENT WEST", 0x13},
    {"WATER SLOPE SOUTH", 0x64}, {"WATER SLOPE EAST", 0x65},
    {"WATER SLOPE NORTH", 0x66}, {"WATER SLOPE WEST", 0x67},
    {"WATER INNER SE", 0x68}, {"WATER INNER NE", 0x69}, {"WATER INNER NW", 0x6a},
    {"WATER INNER SW", 0x6b}, {"WATER OUTER SE", 0x6c}, {"WATER OUTER NE", 0x6d},
    {"WATER OUTER NW", 0x6e}, {"WATER OUTER SW", 0x6f}
};
static const KdcEditorBrush switches[] = {
    {"MR BRIGHT SWITCH", 0x58}, {"MR SHINE SWITCH", 0x59},
    {"ROTATION SWITCH OFF", 0x5a}, {"ROTATION SWITCH ON", 0x5b},
    {"WATER SWITCH ON", 0x5c}, {"WATER SWITCH OFF", 0x5d}
};
static const KdcEditorBrush rotating[] = {
    {"CLOCKWISE", 0x70}, {"COUNTERCLOCKWISE", 0x71},
    {"CLOCKWISE SLOW", 0x72}, {"COUNTERCLOCKWISE SLOW", 0x73},
    {"SWITCH CW", 0x74}, {"SWITCH CCW", 0x75},
    {"SWITCH CW SLOW", 0x76}, {"SWITCH CCW SLOW", 0x77},
    {"REVERSE SWITCH CW", 0x78}, {"REVERSE SWITCH CCW", 0x79},
    {"REVERSE CW SLOW", 0x7a}, {"REVERSE CCW SLOW", 0x7b}
};
static const KdcEditorBrush warps[] = {
    {"BLUE 1 SOUTH", 0xb0}, {"BLUE 1 EAST", 0xb1}, {"BLUE 1 NORTH", 0xb2}, {"BLUE 1 WEST", 0xb3},
    {"BLUE 2 SOUTH", 0xb4}, {"BLUE 2 EAST", 0xb5}, {"BLUE 2 NORTH", 0xb6}, {"BLUE 2 WEST", 0xb7},
    {"RED 1", 0xb8}, {"RED 2", 0xb9}
};
static const KdcEditorBrush gordos[] = {
    {"SOUTH / FACE SOUTH", 0x80}, {"EAST / FACE SOUTH", 0x81},
    {"NORTH / FACE SOUTH", 0x82}, {"WEST / FACE SOUTH", 0x83},
    {"SOUTH / FACE EAST", 0x84}, {"EAST / FACE EAST", 0x85},
    {"NORTH / FACE EAST", 0x86}, {"WEST / FACE EAST", 0x87},
    {"SOUTH / FACE NORTH", 0x88}, {"EAST / FACE NORTH", 0x89},
    {"NORTH / FACE NORTH", 0x8a}, {"WEST / FACE NORTH", 0x8b},
    {"SOUTH / FACE WEST", 0x8c}, {"EAST / FACE WEST", 0x8d},
    {"NORTH / FACE WEST", 0x8e}, {"WEST / FACE WEST", 0x8f},
    {"UP-DOWN / FACE S", 0x90}, {"UP-DOWN / FACE E", 0x91},
    {"UP-DOWN / FACE N", 0x92}, {"UP-DOWN / FACE W", 0x93},
    {"DOWN-UP / FACE S", 0x94}, {"DOWN-UP / FACE E", 0x95},
    {"DOWN-UP / FACE N", 0x96}, {"DOWN-UP / FACE W", 0x97}
};
static const KdcEditorBrush paths[] = {
    {"PATH N-S", 0x98}, {"PATH E-W", 0x99}, {"PATH CORNER NW", 0x9a},
    {"PATH CORNER SW", 0x9b}, {"PATH CORNER SE", 0x9c}, {"PATH CORNER NE", 0x9d},
    {"PATH END SOUTH", 0x9e}, {"PATH END EAST", 0x9f}, {"PATH END NORTH", 0xa0},
    {"PATH END WEST", 0xa1}
};
static const KdcEditorBrush erase[] = {{"ERASER", 0}};
static const KdcEditorBrushGroup terrain_groups[] = {
    GROUP("GROUND", ground), GROUP("SLOPES", slopes), GROUP("CORNERS", corners),
    GROUP("DIAGONALS", diagonal)
};
static const KdcEditorBrushGroup tee_groups[] = {GROUP("TEE", tee)};
static const KdcEditorBrushGroup enemy_groups[] = {GROUP("ENEMIES", enemies)};
static const KdcEditorBrushGroup obstacle_groups[] = {
    GROUP("HAZARDS", hazards), GROUP("BUMPERS", bumpers), GROUP("MOVEMENT", movement),
    GROUP("CONVEYOR BELTS", belts), GROUP("WATER", water), GROUP("SWITCHES", switches),
    GROUP("ROTATING TILES", rotating), GROUP("WARPS", warps), GROUP("GORDO", gordos),
    GROUP("GORDO PATH", paths)
};
static const KdcEditorBrushGroup erase_groups[] = {GROUP("ERASER", erase)};
const KdcEditorPalette kdc_editor_palettes[EDIT_CATEGORY_COUNT] = {
    [EDIT_TERRAIN] = {terrain_groups, COUNT(terrain_groups)},
    [EDIT_TEE] = {tee_groups, COUNT(tee_groups)},
    [EDIT_ENEMIES] = {enemy_groups, COUNT(enemy_groups)},
    [EDIT_OBSTACLES] = {obstacle_groups, COUNT(obstacle_groups)},
    [EDIT_CLEAR] = {erase_groups, COUNT(erase_groups)}
};

#include "editor_parts.h"
#include <string.h>

/* The original data names directions by map axis. On screen its south, east,
 * north and west run down-left, down-right, up-right and up-left. */
static const char *const facing[] = {"Down-left", "Down-right", "Up-right", "Up-left"};
static const char *const corner[] = {"Bottom", "Right", "Top", "Left"};
static const char *const height[] = {"On the ground", "Floating"};
static const char *const axis[] = {"/", "\\"};
static const char *const bumper[] = {"/", "\\", "Left", "Top", "Right", "Bottom"};
static const char *const belt_slope[] = {
    "Down-left, uphill", "Down-left, downhill", "Down-right, uphill", "Down-right, downhill",
    "Up-right, uphill", "Up-right, downhill", "Up-left, uphill", "Up-left, downhill"
};
static const char *const spin[] = {
    "Clockwise", "Counterclockwise", "Slow clockwise", "Slow counterclockwise",
    "By switch, clockwise", "By switch, counterclockwise",
    "By switch, slow clockwise", "By switch, slow counterclockwise",
    "Reverses, clockwise", "Reverses, counterclockwise",
    "Reverses, slow clockwise", "Reverses, slow counterclockwise"
};
static const char *const warp[] = {
    "Pair 1, down-left", "Pair 1, down-right", "Pair 1, up-right", "Pair 1, up-left",
    "Pair 2, down-left", "Pair 2, down-right", "Pair 2, up-right", "Pair 2, up-left"
};
static const char *const pair[] = {"Pair 1", "Pair 2"};
static const char *const bright[] = {"Mr. Bright", "Mr. Shine"};
static const char *const onoff[] = {"Starts off", "Starts on"};
static const char *const drains[] = {"Starts on", "Starts off"};
static const char *const cloud[] = {"Cloud", "Lightning 1", "Lightning 2"};
static const char *const gordo[] = {
    "Moves down-left, faces down-left",
    "Moves down-right, faces down-left",
    "Moves up-right, faces down-left",
    "Moves up-left, faces down-left",
    "Moves down-left, faces down-right",
    "Moves down-right, faces down-right",
    "Moves up-right, faces down-right",
    "Moves up-left, faces down-right",
    "Moves down-left, faces up-right",
    "Moves down-right, faces up-right",
    "Moves up-right, faces up-right",
    "Moves up-left, faces up-right",
    "Moves down-left, faces up-left",
    "Moves down-right, faces up-left",
    "Moves up-right, faces up-left",
    "Moves up-left, faces up-left"
};
static const char *const bobbing[] = {
    "Rises, down-left", "Rises, down-right", "Rises, up-right", "Rises, up-left",
    "Falls, down-left", "Falls, down-right", "Falls, up-right", "Falls, up-left"
};
static const char *const path[] = {
    "/", "\\", "Corner, top", "Corner, left", "Corner, bottom", "Corner, right",
    "End, down-left", "End, down-right", "End, up-right", "End, up-left"
};

enum { LAND, FOES, HAZARDS, WATER, GADGETS };
enum { RAISE = 28, LOWER = 29, TEE = 0x0c, EDGE = 0xc4 };
#define ONE(name, tab, category, value) {name, tab, category, 1, {value}, NULL}
#define FOUR(name, tab, category, v) {name, tab, category, 4, {v, v+1, v+2, v+3}, facing}
#define CORNER(name, tab, category, v) {name, tab, category, 4, {v, v+1, v+2, v+3}, corner}
#define FOE(name, value) ONE(name, FOES, EDIT_ENEMIES, value)

static const KdcEditorPart parts[] = {
    ONE("Flat land", LAND, EDIT_TERRAIN, 1),
    ONE("Raise land", LAND, EDIT_TERRAIN, RAISE),
    ONE("Lower land", LAND, EDIT_TERRAIN, LOWER),
    ONE("Tee", LAND, EDIT_TEE, TEE),
    FOUR("Slope", LAND, EDIT_TERRAIN, 4),
    CORNER("Outer corner", LAND, EDIT_TERRAIN, 12),
    CORNER("Inner corner", LAND, EDIT_TERRAIN, 8),
    CORNER("Steep corner, top", LAND, EDIT_TERRAIN, 16),
    CORNER("Steep corner", LAND, EDIT_TERRAIN, 24),
    CORNER("Steep corner, foot", LAND, EDIT_TERRAIN, 20),
    ONE("Peak", LAND, EDIT_TERRAIN, 2),
    ONE("Dip", LAND, EDIT_TERRAIN, 3),

    FOE("Waddle Dee", 0x40), FOE("Rocky", 0x41), FOE("Waddle Doo", 0x42), FOE("Flamer", 0x43),
    FOE("Spiney", 0x44), FOE("Twister", 0x45), FOE("Wheelie", 0x46), FOE("Sparky", 0x47),
    FOE("Starman", 0x48), FOE("Chilly", 0x49), FOE("Broom Hatter", 0x4a), FOE("Squishy", 0x4b),
    FOE("Kabu", 0x4c),
    {"Gaspar", FOES, EDIT_ENEMIES, 2, {0x4d, 0x50}, height},
    {"Pumpkin", FOES, EDIT_ENEMIES, 2, {0x4e, 0x51}, height},
    {"UFO", FOES, EDIT_ENEMIES, 2, {0x4f, 0x52}, height},
    FOE("Transformer", 0x57),

    ONE("Sand", HAZARDS, EDIT_OBSTACLES, 4),
    ONE("Spikes", HAZARDS, EDIT_OBSTACLES, 5),
    {"Bumper", HAZARDS, EDIT_OBSTACLES, 6, {0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2d}, bumper},
    {"Edge rail", HAZARDS, EDIT_OBSTACLES, 4, {EDGE, EDGE+1, EDGE+2, EDGE+3}, facing},
    {"Gordo on a path", HAZARDS, EDIT_OBSTACLES, 16,
     {0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x8b, 0x8c, 0x8d, 0x8e, 0x8f},
     gordo},
    {"Gordo path", HAZARDS, EDIT_OBSTACLES, 10,
     {0x98, 0x99, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f, 0xa0, 0xa1}, path},
    {"Bobbing Gordo", HAZARDS, EDIT_OBSTACLES, 8,
     {0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97}, bobbing},
    ONE("Whispy Woods", HAZARDS, EDIT_OBSTACLES, 2),
    {"Kracko", HAZARDS, EDIT_OBSTACLES, 3, {0xac, 0xad, 0xae}, cloud},

    ONE("Water", WATER, EDIT_OBSTACLES, 0x61),
    FOUR("Current", WATER, EDIT_OBSTACLES, 0x10),
    FOUR("Waterfall slope", WATER, EDIT_OBSTACLES, 0x64),
    CORNER("Water, outer corner", WATER, EDIT_OBSTACLES, 0x6c),
    CORNER("Water, inner corner", WATER, EDIT_OBSTACLES, 0x68),
    {"Water switch", WATER, EDIT_OBSTACLES, 2, {0x5c, 0x5d}, drains},

    FOUR("Arrow", GADGETS, EDIT_OBSTACLES, 0x14),
    FOUR("Booster", GADGETS, EDIT_OBSTACLES, 0x18),
    ONE("Bounce pad", GADGETS, EDIT_OBSTACLES, 0x24),
    FOUR("Bounce slope", GADGETS, EDIT_OBSTACLES, 0x20),
    FOUR("Conveyor belt", GADGETS, EDIT_OBSTACLES, 0x30),
    {"Belt on a slope", GADGETS, EDIT_OBSTACLES, 8,
     {0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x3b}, belt_slope},
    {"Air vent", GADGETS, EDIT_OBSTACLES, 2, {0x1c, 0x1d}, axis},
    {"Warp with a launch", GADGETS, EDIT_OBSTACLES, 8,
     {0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7}, warp},
    {"Warp", GADGETS, EDIT_OBSTACLES, 2, {0xb8, 0xb9}, pair},
    {"Spinner", GADGETS, EDIT_OBSTACLES, 12,
     {0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x7b}, spin},
    {"Spinner switch", GADGETS, EDIT_OBSTACLES, 2, {0x5a, 0x5b}, onoff},
    {"Sun and moon switch", GADGETS, EDIT_OBSTACLES, 2, {0x58, 0x59}, bright},
};

int KdcEditorPartCount(void) { return (int)(sizeof(parts) / sizeof(*parts)); }
const KdcEditorPart *KdcEditorPartGet(int part) { return &parts[part]; }

const char *KdcEditorPartTabName(int tab)
{
    static const char *const names[KDC_PART_TABS] = {"Land", "Foes", "Hazards", "Water", "Gadgets"};
    return names[tab];
}

void KdcEditorPartUse(int part, int variant)
{
    const KdcEditorPart *p = &parts[part];
    const KdcEditorPalette *palette = &kdc_editor_palettes[p->category];
    for (int g = 0; g < palette->count; ++g)
        for (int b = 0; b < palette->groups[g].count; ++b)
            if (palette->groups[g].brushes[b].value == p->values[variant]) {
                kdc_editor.category = (KdcEditorCategory)p->category;
                kdc_editor.group[p->category] = g;
                kdc_editor.brush[p->category] = b;
                return;
            }
}

KdcEditorCell KdcEditorPartSample(int part, int variant)
{
    KdcEditorCategory category = kdc_editor.category;
    int group[EDIT_CATEGORY_COUNT], brush[EDIT_CATEGORY_COUNT];
    memcpy(group, kdc_editor.group, sizeof(group));
    memcpy(brush, kdc_editor.brush, sizeof(brush));
    KdcEditorPartUse(part, variant);
    KdcEditorCell cell = {.terrain = 1};
    unsigned value = KdcEditorActiveBrush()->value;
    if (parts[part].category == EDIT_TERRAIN && value == RAISE)
        cell.height = 1;
    if (parts[part].category != EDIT_TERRAIN || value != LOWER) cell = KdcEditorPaintResult(cell);
    kdc_editor.category = category;
    memcpy(kdc_editor.group, group, sizeof(group));
    memcpy(kdc_editor.brush, brush, sizeof(brush));
    return cell;
}

static bool Find(unsigned category, unsigned value, int *part, int *variant)
{
    for (int i = 0; i < KdcEditorPartCount(); ++i)
        for (int v = 0; v < parts[i].count; ++v)
            if (parts[i].category == category && parts[i].values[v] == value) {
                *part = i;
                *variant = v;
                return true;
            }
    return false;
}

bool KdcEditorPartOf(KdcEditorCell cell, int *part, int *variant)
{
    if (!cell.terrain) return false;
    if (cell.object)
        return Find(EDIT_TEE, cell.object, part, variant) ||
            Find(EDIT_ENEMIES, cell.object, part, variant) ||
            Find(EDIT_OBSTACLES, cell.object, part, variant);
    for (unsigned edge = 0; edge < 4; ++edge)
        if (cell.edges >> edge & 1) return Find(EDIT_OBSTACLES, EDGE + edge, part, variant);
    return Find(EDIT_TERRAIN, cell.terrain, part, variant);
}

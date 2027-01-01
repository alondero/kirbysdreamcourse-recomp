#include "course_view.h"
#include "decomp_scene_memory.h"
#include "rom_region.h"
#include "snes/ppu.h"
#include "snes/ws_shadow.h"

typedef struct CourseView {
    Ppu *ppu;
    const uint8_t *ram;
    const uint8_t *sky_table;
    int extra;
    bool usa_course;
    bool japanese_title;
} CourseView;

static CourseView view;

static bool IsLessonSelect(const Ppu *ppu)
{
    /* Demo Play's lesson list shares every register with a streamed course.
     * Rows 6 and 7 of its BG3 star wallpaper start with 26 columns of plain
     * checker, one cycle every eight, that no course scenery contains. */
    static const uint16_t checker[2][8] = {
        {0x8103, 0x8104, 0xc504, 0xc503, 0x8503, 0x8504, 0xc104, 0xc103},
        {0x8101, 0x8102, 0xc502, 0xc501, 0x8501, 0x8502, 0xc102, 0xc101},
    };
    if (ppu->bgXsc[2] != 0x3c || ppu->bgTileAdr != 0x400 || (ppu->bgmode & 0x70)) return false;
    const uint16_t *map = PpuRenderVram(ppu) + 0x3c00 + 6 * 32;
    for (unsigned row = 0; row < 2; ++row)
        for (unsigned column = 0; column < 26; ++column)
            if (map[row * 32 + column] != checker[row][column & 7]) return false;
    return true;
}

static bool HasCourseLayout(const Ppu *ppu)
{
    /* The preview uses bounded $50/$58 maps, not the streamed course. */
    return PPU_mode(ppu) == 1 && ppu->bgXsc[0] == 0x51 &&
           ppu->bgXsc[1] == 0x59 && (ppu->bgTileAdr & 0xff) == 0 &&
           !PPU_bigTiles(ppu, 0) && !PPU_bigTiles(ppu, 1) && !IsLessonSelect(ppu);
}

static bool IsCourseFinale(const Ppu *ppu)
{
    if (PPU_mode(ppu) != 1 || (ppu->bgXsc[0] != 0x51 && ppu->bgXsc[0] != 0x52) ||
        ppu->bgXsc[1] != 0x59 || ppu->bgXsc[2] != 0x3c ||
        ppu->bgTileAdr != 0x400 || (ppu->bgmode & 0x70)) return false;
    if (ppu->bgXsc[0] == 0x52) return true; /* Course results. */
    /* The USA finale uploads the 2x2 star wallpaper a row at a time before
     * changing the course registers. The results artwork later replaces it
     * from the top down. Either complete end pair of rows identifies the
     * replacement, including both partial uploads. Read raster-time VRAM:
     * the clean scenery buffer still contains the previous course. */
    const uint16_t *map = PpuRenderVram(ppu) + 0x3c00;
    for (unsigned row = 0; row <= 30; row += 30) {
        unsigned x;
        for (x = 0; x < 64; ++x)
            if (map[row * 32 + x] != 0x1941 + 2 * (x / 32) + (x & 1)) break;
        if (x == 64) return true;
    }
    return false;
}

static bool HasEnabledTerrain(const Ppu *ppu)
{
    /* The scorecard reuses the course maps and character base, but replaces
     * BG1 graphics and disables the second terrain plane. Map addresses
     * alone cannot authorize terrain lookup. */
    return HasCourseLayout(ppu) &&
           ((ppu->screenEnabled[0] | ppu->screenEnabled[1]) & 2) != 0;
}

bool KdcIsCourse(const Ppu *ppu)
{
    return HasEnabledTerrain(ppu) && !IsCourseFinale(ppu);
}

bool KdcIsSoloFinale(const Ppu *ppu, const uint8_t *ram)
{
    /* The prepared view names the title; without one nothing is USA. */
    return view.usa_course && view.ppu == ppu && HasEnabledTerrain(ppu) &&
           IsCourseFinale(ppu) && KdcReadWord(ram, TWO_PLAYER) == 0;
}

static bool CanExtendTerrain(const Ppu *ppu, const uint8_t *ram, bool finale)
{
    /* In solo play the stars replace BG3 while the course is still drawn
     * on BG1/BG2. BG2 is disabled before the results graphics arrive.
     * The versus finale can replace graphics while BG2 is still enabled. */
    return HasEnabledTerrain(ppu) && (!finale || KdcReadWord(ram, TWO_PLAYER) == 0);
}

static bool IsCourseSelect(const Ppu *ppu)
{
    /* Selection island, cloud plane and split sky/course-label map. */
    return PPU_mode(ppu) == 1 && ppu->bgXsc[0] == 0x51 &&
           ppu->bgXsc[1] == 0x59 && ppu->bgXsc[2] == 0x61 &&
           (ppu->bgTileAdr == 0x230 || ppu->bgTileAdr == 0x240) &&
           !(ppu->bgmode & 0x70);
}

bool KdcIsTitle(const Ppu *ppu)
{
    return PPU_mode(ppu) == 1 && ppu->bgXsc[0] == 0x40 &&
           ppu->bgXsc[1] == 0x48 && ppu->bgXsc[2] == 0x58 &&
           ppu->bgTileAdr == 0x500 && !(ppu->bgmode & 0x70);
}

static bool IsVersusSelect(const Ppu *ppu)
{
    /* 2P course cards (BG1/BG2), gradient and score panel (BG3). */
    return PPU_mode(ppu) == 1 && ppu->bgXsc[0] == 0x20 &&
           ppu->bgXsc[1] == 0x28 && ppu->bgXsc[2] == 0x50 &&
           ppu->bgTileAdr == 0x400 && !(ppu->bgmode & 0x70);
}

static bool IsGameOver(const Ppu *ppu)
{
    /* USA Game Over: BG1 combines star wallpaper and centered lettering. */
    return PPU_mode(ppu) == 1 && ppu->bgXsc[0] == 0x52 &&
           ppu->bgXsc[1] == 0x58 && ppu->bgXsc[2] == 0x3c &&
           ppu->bgTileAdr == 0x400 && !(ppu->bgmode & 0x70);
}

static bool IsMembers(const Ppu *ppu)
{
    /* The name editor changes the foreground character banks, retaining
     * the same scrolling, tileable BG3 star wallpaper. */
    return PPU_mode(ppu) == 1 && ppu->bgXsc[0] == 0x43 &&
           ppu->bgXsc[1] == 0x53 && ppu->bgXsc[2] == 0x2c &&
           (ppu->bgTileAdr == 0x200 || ppu->bgTileAdr == 0x233) &&
           !(ppu->bgmode & 0x70);
}

bool KdcIsCourseDance(const Ppu *ppu)
{
    /* USA best-score comparison: BG1 dance stage, BG2 star wallpaper,
     * and BG3 score headings over a gradient background. */
    return PPU_mode(ppu) == 1 && ppu->bgXsc[0] == 0x32 &&
           ppu->bgXsc[1] == 0x23 && ppu->bgXsc[2] == 0x58 &&
           ppu->bgTileAdr == 0x500 && !(ppu->bgmode & 0x70);
}

static bool IsRecords(const Ppu *ppu)
{
    /* File screen layers, also used for the ranking after a course: the
     * table on BG1, its shading on BG2 and an unbroken backdrop on BG3. */
    return PPU_mode(ppu) == 1 && ppu->bgXsc[0] == 0x53 &&
           ppu->bgXsc[1] == 0x5b && ppu->bgXsc[2] == 0x3c &&
           ppu->bgTileAdr == 0x400 && !(ppu->bgmode & 0x70);
}

bool KdcIsScoreScene(const Ppu *ppu)
{
    return view.usa_course && view.ppu == ppu &&
           (IsCourseFinale(ppu) || KdcIsCourseDance(ppu) || IsRecords(ppu));
}

bool KdcIsCourseIntro(const Ppu *ppu)
{
    return PPU_mode(ppu) == 1 && ppu->bgXsc[0] == 0x50 &&
           ppu->bgXsc[1] == 0x58 && ppu->bgXsc[2] == 0x3c &&
           ppu->bgTileAdr == 0x400 && !(ppu->bgmode & 0x70);
}

static bool IsJapaneseStory(const Ppu *ppu)
{
    return PPU_mode(ppu) == 1 && ppu->bgXsc[0] == 0x21 &&
           ppu->bgXsc[1] == 0x29 && ppu->bgXsc[2] == 0x53 &&
           ppu->bgTileAdr == 0x1400 && !(ppu->bgmode & 0x70);
}

bool KdcCanWidenMenu(const Ppu *ppu)
{
    return KdcIsTitle(ppu) || IsMembers(ppu) || IsCourseSelect(ppu) ||
           IsVersusSelect(ppu) || KdcIsCourseIntro(ppu) || IsJapaneseStory(ppu) ||
           (PPU_mode(ppu) == 1 && IsLessonSelect(ppu));
}

static uint16_t IntroWallpaper(const uint16_t *vram, unsigned column, unsigned row)
{
    /* BG2's frame is baked into its map. Rebuild only the margin source:
     * keep the outer wallpaper, restore stars occluded by the frame, and
     * decorate its hole using complete motifs already present below it.
     * These are USA map coordinates, not copies of character graphics. */
    unsigned index = row * 32 + column;
    if (column < 2 || column > 29 || row < 2 || row > 20)
        return vram[0x5800 + index];
    static const uint8_t large[][2] = {
        {13, 1}, {28, 6}, {1, 11}, {19, 19},
        {6, 5}, {20, 10}, {10, 15},
    };
    static const uint8_t small[][2] = {{28, 18}, {17, 5}, {5, 16}};
    for (unsigned i = 0; i < sizeof(large) / sizeof(large[0]); ++i) {
        unsigned x = column - large[i][0], y = row - large[i][1];
        if (x < 3 && y < 3) return vram[0x5800 + (23 + y) * 32 + 1 + x];
    }
    for (unsigned i = 0; i < sizeof(small) / sizeof(small[0]); ++i) {
        unsigned x = column - small[i][0], y = row - small[i][1];
        if (x < 2 && y < 2) return vram[0x5800 + (25 + y) * 32 + 6 + x];
    }
    return vram[0x5800]; /* Solid wallpaper, with its live palette flags. */
}

static uint16_t MenuTile(const Ppu *ppu, int screen_x, uint32_t scrolled_y,
                         uint16_t scroll_x)
{
    bool flip;
    unsigned column = KdcReflectedColumn(screen_x, scroll_x, &flip) & 31;
    unsigned row = (scrolled_y >> 3) & 31;
    const uint16_t *vram = PpuRenderVram(ppu);
    if (KdcIsCourseIntro(ppu))
        return IntroWallpaper(vram, column, row) ^ (flip ? 0x4000 : 0);
    /* Title: one checkerboard frame in the native field, surrounded by
     * stars. Reflect the visible star strip vertically above its own top
     * edge; no checkerboard panels or lettering enter the side margins. */
    bool flip_y = false;
    if (row < 17) {
        unsigned phase = (row + 5) % 22;
        flip_y = phase >= 11;
        row = 17 + (flip_y ? 21 - phase : phase);
    }
    return vram[0x4800 + row * 32 + column] ^
           (flip ? 0x4000 : 0) ^ (flip_y ? 0x8000 : 0);
}

static uint16_t JapaneseTitleTile(const Ppu *ppu, int layer, int screen_x,
                                  uint32_t scrolled_y, uint16_t scroll_x)
{
    unsigned row = (scrolled_y >> 3) & 31;
    const uint16_t *vram = PpuRenderVram(ppu);
    /* BG2's outer column is the plain background behind the stars.
     * Reflect BG1 and extend that BG2 column beyond the logo. */
    if (layer == 1) return vram[0x4800 + row * 32];
    bool flip;
    unsigned column = KdcReflectedColumn(screen_x, scroll_x, &flip) & 31;
    return vram[0x4000 + row * 32 + column] ^ (flip ? 0x4000 : 0);
}

static uint16_t DanceTile(const Ppu *ppu, int screen_x, uint32_t scrolled_y, uint16_t scroll_x)
{
    /* BG2 holds four separate pictures, one per map page, and the scroll
     * selects one: two sizes of the arrival burst above, the sky's stars
     * and an empty sky below. Never let a margin run into the next page. */
    const unsigned row = (scrolled_y >> 3) & 63;
    const uint16_t *page = PpuRenderVram(ppu) + 0x2000 + (scroll_x & 256 ? 0x400 : 0) +
                           (row >= 32 ? 0x800 : 0);
    if (row >= 32) /* The stars leave the page's edges clear, so it repeats. */
        return page[(row & 31) * 32 + (((unsigned)screen_x + scroll_x) >> 3 & 31)];
    /* The burst is centred 64 pixels in, nearly symmetric, and ends inside
     * the page's right edge. Its left part was never drawn: mirror it. */
    return screen_x < 0 ? page[row * 32 + ((15 - KdcTileCoordinate(screen_x)) & 31)] ^ 0x4000 : 0;
}

static uint16_t CourseTile(int layer, int screen_x, uint32_t scrolled_y,
                            uint16_t scroll_x, uint16_t native_tile, void *context)
{
    const CourseView *source = context;
    const Ppu *ppu = source->ppu;
    /* Keep the hardware source when mosaic groups cross the native edge. */
    if (PPU_mosaicEnabled(ppu, layer) && PPU_mosaicSize(ppu) > 1) return native_tile;
    if (layer == 2 && IsJapaneseStory(ppu)) {
        /* The four outer columns preserve one complete checker cycle.
         * Repeat those live tiles without sampling the inset picture or frame. */
        static const uint8_t columns[] = {0, 1, 30, 31};
        unsigned phase = ((unsigned)(screen_x + scroll_x) >> 3) & 3;
        return PpuRenderVram(ppu)[0x5000 + ((scrolled_y >> 3) & 31) * 32 + columns[phase]];
    }
    if (layer == 0 && source->usa_course && IsGameOver(ppu)) {
        /* Wallpaper repeats every 16 columns. Columns 0..7 and 24..31
         * retain both halves of that pattern without the central lettering.
         * Use live VRAM so the game's animated stars keep their phase. */
        unsigned column = ((unsigned)(screen_x + scroll_x) >> 3) & 15;
        if (column >= 8) column += 16;
        return PpuRenderVram(source->ppu)[0x5000 + ((scrolled_y >> 3) & 31) * 32 + column];
    }
    if (layer == 2 && IsVersusSelect(ppu)) {
        /* Column zero is the clean horizontal gradient. Other columns also
         * contain the bounded score panel, which must stay centered. */
        return PpuRenderVram(source->ppu)[0x5000 + ((scrolled_y >> 3) & 31) * 32];
    }
    if (layer < 2 && source->japanese_title && KdcIsTitle(ppu))
        return JapaneseTitleTile(ppu, layer, screen_x, scrolled_y, scroll_x);
    if (layer == 1 && (KdcIsTitle(ppu) || KdcIsCourseIntro(ppu)))
        return MenuTile(ppu, screen_x, scrolled_y, scroll_x);
    bool selection = IsCourseSelect(ppu);
    bool finale = source->usa_course && IsCourseFinale(ppu);
    bool dance = source->usa_course && KdcIsCourseDance(ppu);
    bool records = source->usa_course && IsRecords(ppu);
    if (dance && layer == 1 && (screen_x < 0 || screen_x >= 256))
        return DanceTile(ppu, screen_x, scrolled_y, scroll_x);
    if (!selection && !finale && !dance && !records && !(source->usa_course && HasCourseLayout(ppu)))
        return native_tile;
    if (layer == 2) {
        /* USA course scenery: the decompressed 32x32 map survives in WRAM
         * before the HUD is composited into VRAM. Its opposite edges do
         * not join. Reflect the clean visible strip at its tile boundaries
         * instead, preserving the native tiles and live raster phase. */
        if (!selection && !dance && (source->ppu->bgXsc[2] != 0x3c ||
            PPU_bgTileAdr(source->ppu, 2) != 0x4000 ||
            PPU_bigTiles(source->ppu, 2))) return native_tile;
        /* Fine scroll exposes 33 tiles rather than 32. Reflect outside
         * those complete tiles so a native-edge chunk never changes.
         * The period is independent of the requested viewport width. */
        bool reflected;
        unsigned column = KdcReflectedColumn(screen_x, scroll_x, &reflected);
        unsigned row = scrolled_y >> 3;
        unsigned index = (row & 31) * 32 + (column & 31);
        /* Dance stars are on BG2; BG3 combines a gradient background with
         * score lettering. Its first column has only the clean gradient.
         * Extend that live column so headings never repeat in the margins. */
        if (dance) return PpuRenderVram(source->ppu)[0x5800 + (row & 31) * 32];
        /* Selection keeps clean sky in the first VRAM page; raster scroll
         * switches the native field to its label page near the bottom. */
        uint16_t tile = finale || records ? PpuRenderVram(source->ppu)[0x3c00 + index] :
                       selection ? PpuRenderVram(source->ppu)[0x6000 + index] :
                                  KdcReadWord(source->ram, KDC_SCENERY_TILES + 2 * index);
        /* Toggle, rather than set: source artwork already uses flips. */
        return tile ^ (reflected ? 0x4000 : 0);
    }
    if (!selection && !CanExtendTerrain(source->ppu, source->ram, finale)) return native_tile;
    /* Keep live raster fine scroll; WRAM only disambiguates its period. */
    int x = KdcCourseScroll(scroll_x, KdcReadWord(source->ram, SCREEN_LEFT)) + screen_x;
    int raster_y = source->ppu->vScroll[layer];
    int y = (int)scrolled_y - raster_y +
            KdcCourseScroll(raster_y, KdcReadWord(source->ram, SCREEN_TOP));
    return selection ? KdcCourseSelectTile(source->ram, layer, KdcTileCoordinate(x), KdcTileCoordinate(y)) :
                       KdcCourseTile(source->ram, layer, KdcTileCoordinate(x), KdcTileCoordinate(y));
}

static void PrepareView(Ppu *ppu, const uint8_t *ram, int extra,
                        bool usa_course, bool japanese_title)
{
    static const uint8_t no_hints[16] = {0};
    view = (CourseView){.ppu = ppu, .ram = ram, .extra = extra,
                        .usa_course = usa_course, .japanese_title = japanese_title};
    WsShadowSetTileProvider(7, extra ? CourseTile : NULL, &view);
    /* In streamed courses BG3 combines scenery and a tile-based HUD.
     * The runtime otherwise assumes BG3 is a centered status bar. Visible
     * SNES scanlines start at 1; zero disables the widening policy. */
    bool selection = IsCourseSelect(ppu);
    bool finale = usa_course && IsCourseFinale(ppu);
    bool records = usa_course && IsRecords(ppu);
    bool world_scene = selection || (usa_course && CanExtendTerrain(ppu, ram, finale));
    bool story = IsJapaneseStory(ppu);
    bool members = IsMembers(ppu);
    bool versus = IsVersusSelect(ppu);
    /* The lesson wallpaper scrolls over its whole 32-column map, so the
     * live map repeats cleanly beside the centered list. */
    bool lessons = PPU_mode(ppu) == 1 && IsLessonSelect(ppu);
    /* Scorecards retain course scenery even though terrain is not live. */
    bool scenery = selection || story || members || versus || lessons ||
                   (usa_course && (HasCourseLayout(ppu) || finale || KdcIsCourseDance(ppu) || records));
    PpuSetWidescreenBg3Widen(ppu, extra && scenery ? 1 : 0);
    /* This ROM still emits ordinary signed 9-bit OAM coordinates. Do not
     * reinterpret left-edge sprites as right-margin objects, or include
     * hidden left-side objects in the hardware sprite budget. */
    PpuWsSetOamRightHints(ppu, extra ? no_hints : NULL);
    PpuWsSetOamLeftHints(ppu, extra ? no_hints : NULL);
    ppu->wsOamMotionGraceOn = extra ? 0 : 1;
    /* Bounded foregrounds stay centered; decorative BG2/backdrop can fill
     * the sides. The provider checks the live raster signature itself. */
    unsigned clamp = 0;
    if (extra && !world_scene && !(japanese_title && KdcIsTitle(ppu)) &&
        !(usa_course && IsGameOver(ppu)))
        clamp = members || versus || story || finale || lessons || records ? 3 : 1;
    PpuSetWidescreenLayerClamp(ppu, clamp);
}

void KdcPrepareCourseView(Ppu *ppu, const uint8_t *ram, int extra)
{
    PrepareView(ppu, ram, extra, true, false);
}

void KdcPrepareRegionalView(Ppu *ppu, const uint8_t *ram, int extra, bool japanese_title)
{
    PrepareView(ppu, ram, extra, false, japanese_title);
}

/* Course-select sky beneath the label (docs/widescreen.md). BG3 vertical
 * scroll comes from an HDMA table, one scanline per entry: a count byte of
 * 1, then a word. The complete 224-line table is at USA $83:A75C and
 * Japan $83:A5DC. Each frame the game copies it to WRAM $7E:120F minus
 * a moving phase and ends the copy with a switch to the label page.
 * Continue the ROM table with that phase in the margins only. */
enum { kUsaSkyTable = 0x1a75c, kJapanSkyTable = 0x1a5dc,
       kSkyLiveTable = 0x120f, kSkyLines = 224 };

static bool SkyEntry(const uint8_t *table, unsigned entry, int *value)
{
    if (table[3 * entry] != 1) return false;
    *value = table[3 * entry + 1] | table[3 * entry + 2] << 8;
    return true;
}

/* The 10-bit scroll the uninterrupted table gives this drawn scanline. HDMA
 * entry n is visible on scanline n + 1. Only label scanlines qualify: the
 * native field shows BG3's second page with no fine scroll, so the margin
 * columns are exactly the ones the sky above uses. */
static bool SkyScroll(const CourseView *source, const Ppu *ppu, int line,
                      unsigned *scroll)
{
    if (!source->sky_table || !source->extra || line < 1 || line > kSkyLines ||
        !IsCourseSelect(ppu) || (ppu->hScroll[2] & 0x1ff) != 0x100 ||
        (PPU_mosaicEnabled(ppu, 2) && PPU_mosaicSize(ppu) > 1)) return false;
    const uint8_t *base = source->sky_table;
    const uint8_t *live = source->ram + kSkyLiveTable;
    int base0, base1, live0, live1, value;
    if (!SkyEntry(base, 0, &base0) || !SkyEntry(base, 1, &base1) ||
        !SkyEntry(live, 0, &live0) || !SkyEntry(live, 1, &live1) ||
        !SkyEntry(base, (unsigned)line - 1, &value)) return false;
    /* One phase across both entries identifies the live sky table. */
    if (((live0 - base0) - (live1 - base1)) & 1023) return false;
    *scroll = (unsigned)(value + live0 - base0) & 1023;
    return true;
}

/* A tile provider cannot change the row inside a tile; the sky's scroll
 * differs from the label's below its first tile row, so sample pixels. */
static bool SkySample(const Ppu *ppu, unsigned layer, int x, int y,
                      uint16_t *tile, int *px, int *py, void *context)
{
    unsigned scroll;
    if (layer != 2 || (x >= 0 && x < 256) ||
        !SkyScroll(context, ppu, y, &scroll)) return false;
    unsigned v = (unsigned)y + scroll;
    bool flip;
    unsigned column = KdcReflectedColumn(x, 0, &flip) & 31;
    *tile = PpuRenderVram(ppu)[0x6000 + ((v >> 3) & 31) * 32 + column] ^
            (flip ? 0x4000 : 0);
    *px = x & 7;
    *py = (int)(v & 7);
    return true;
}

static void SkyLine(Ppu *ppu, int line, void *context)
{
    /* Called during sprite evaluation, one line before the BG draw. */
    unsigned scroll;
    bool sky = SkyScroll(context, ppu, line + 1, &scroll);
    PpuSetBackgroundSample(ppu, sky ? SkySample : NULL, sky ? context : NULL);
}

void KdcPrepareSelectSky(Ppu *ppu, const uint8_t *rom, size_t rom_size)
{
    view.sky_table = NULL;
    if (rom && rom_size == KDC_USA_ROM_SIZE) view.sky_table = rom + kUsaSkyTable;
    if (rom && rom_size == KDC_JAPAN_ROM_SIZE) view.sky_table = rom + kJapanSkyTable;
    /* The edge HUD's per-line hook is inert outside live courses. */
    if (view.sky_table && view.extra && IsCourseSelect(ppu)) {
        ppu->presentationPrepare = SkyLine;
        ppu->presentationContext = &view;
    } else if (ppu->presentationPrepare == SkyLine) {
        ppu->presentationPrepare = NULL;
        ppu->presentationContext = NULL;
    } else {
        return;
    }
    PpuSetBackgroundSample(ppu, NULL, NULL);
}

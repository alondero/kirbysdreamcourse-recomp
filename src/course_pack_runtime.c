/* USA runtime injection hooks for extra 2P / 1P-vs-CPU / Practice courses.
 * Disabled completely when no custom course is active. Hardware behavior,
 * generated code and the interpreter fallback remain unchanged. */
#include "course_pack.h"
#include "editor_map.h"
#include "hole_editor.h"
#include "cpu_state.h"
#include "decomp_scene_memory.h"
#include "flow_points.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Where the game goes on after a choice that is made here. */
enum {
    MAP_GRAPHICS_RETURN = 0x82b1c9, COLLISION_LOAD_RETURN = 0x82b270,   /* RTL of the loaders */
    HOLE_MUSIC_CHOSEN = 0x80c999, PALETTE_MAIN_CHOSEN = 0x80d84c, PALETTE_ALT_CHOSEN = 0x80d864,
    WATER_COLORS_CHOSEN = 0x8482c3, COURSE_INTRO_SKIPPED = 0x86fcff,
};

/* Guest memory that the shared map does not name. */
enum {
    COURSE_TILES = 0x13000, COURSE_LAYER_BYTES = 0x6800,        /* two layers */
    WATER_DAY_COLORS = TASK_WORD_C, WATER_NIGHT_COLORS = TASK_WORD_D,   /* of its task */
};

/* ROM: the first of a row of equal records. */
enum {
    FIRST_COURSE_PALETTE = 0xd8ed, FIRST_COURSE_PALETTE_NIGHT = 0xda2d,         /* bank $80 */
    COURSE_PALETTE_BYTES = 0x20,
    FIRST_WATER_PALETTE = 0xe030, FIRST_WATER_PALETTE_NIGHT = 0xe05a,           /* bank $98 */
    WATER_PALETTE_BYTES = 0x120,
};

static unsigned ReadWord(const uint8_t *b, size_t off)
{
    return (unsigned)b[off] | ((unsigned)b[off + 1] << 8);
}

static void WriteWord(uint8_t *b, size_t off, unsigned value)
{
    b[off] = (uint8_t)(value & 0xffu);
    b[off + 1] = (uint8_t)((value >> 8) & 0xffu);
}

static bool LoadExternalStream(const KdcCoursePack *pack, const KdcPackHole *hole,
                               unsigned stream, uint8_t *dst, size_t dst_cap)
{
    uint32_t off = hole->stream_offset[stream];
    uint32_t sz = hole->stream_size[stream];
    if (off >= pack->storage_size || sz > pack->storage_size - off) return false;
    return KdcHalDecompress(pack->storage + off, sz, dst, dst_cap, NULL, NULL);
}

static void Observe(CpuState *cpu, uint32_t pc)
{
    if (kdc_editor_playing && (pc == AT(KdcHleCourseCollisionLoad) ||
                               pc == AT(KdcFlowLoadMapGraphics))) {
        bool visual = pc == AT(KdcFlowLoadMapGraphics);
        KdcEditorLoadMap(cpu->ram, visual);
        if (!visual) KdcCoursePackBumpGeneration();
        KdcFlowRedirect(visual ? MAP_GRAPHICS_RETURN : COLLISION_LOAD_RETURN);
        return;
    }
    if (!KdcCoursePackHasActive()) return;
    const KdcCoursePack *pack = KdcCoursePackActivePack();
    const KdcPackCourse *course = KdcCoursePackActiveCourse();
    if (!pack || !course) return;
    uint8_t *ram = cpu->ram;
    unsigned hole_idx = ReadWord(ram, HOLE) & 7u;
    const KdcPackHole *hole = &course->holes[hole_idx];

    switch (pc & 0x7fffffu) {
    case KDC_SITE(KdcFlowMapSelected):
        /* The game just computed MAP_ID, MAP_WORD and MAP_LONG from proxy COURSE.
         * For built-in USA 1P courses in 2P, redirect the map index directly to the USA
         * 1P map slot so the original loader reads all 11 streams natively. */
        if (!hole->external) {
            unsigned m = hole->rom_map;
            WriteWord(ram, MAP_ID, m);
            WriteWord(ram, MAP_WORD, m * 2u);
            WriteWord(ram, MAP_LONG, m * 3u);
            KdcCoursePackBumpGeneration();
        }
        break;
    case KDC_SITE(KdcHleCourseCollisionLoad):
        /* Gameplay map loader ($82:B1CA-$82:B270). */
        if (!hole->external) return;
        /* Up to and with the first byte of CELL_COUNT, which the header below replaces. */
        memset(ram + CELL_SHAPES, 0, CELL_COUNT + 1 - CELL_SHAPES);
        if (hole->stream_offset[0] + 32u <= pack->storage_size) {
            memcpy(ram + CELL_COUNT, pack->storage + hole->stream_offset[0], 32u);
        }
        WriteWord(ram, COURSE_ORIGIN_X, 0u);
        WriteWord(ram, COURSE_PIXEL_WIDTH, (ReadWord(ram, COURSE_PIXEL_WIDTH) << 3) & 0xffffu);
        WriteWord(ram, COURSE_PIXEL_HEIGHT, (ReadWord(ram, COURSE_PIXEL_HEIGHT) << 3) & 0xffffu);
        (void)LoadExternalStream(pack, hole, 1u, ram + CELL_SHAPES, 0x800u);
        (void)LoadExternalStream(pack, hole, 2u, ram + CELL_FLOOR_KINDS, 0x800u);
        (void)LoadExternalStream(pack, hole, 3u, ram + CELL_ELEVATIONS, 0x800u);
        (void)LoadExternalStream(pack, hole, 4u, ram + CELL_FENCES, 0x800u);
        (void)LoadExternalStream(pack, hole, 10u, ram + OCCLUSION_RECORDS, 0x800u);
        KdcCoursePackBumpGeneration();
        KdcFlowRedirect(COLLISION_LOAD_RETURN);
        break;
    case KDC_SITE(KdcFlowLoadMapGraphics):
        /* Visual tilemap loader ($82:B14B-$82:B1C9). */
        if (!hole->external) return;
        memset(ram + ROW_OFFSET, 0, 3u * 0x800u - 1u);
        (void)LoadExternalStream(pack, hole, 5u, ram + ROW_FIRST, 0x800u);
        (void)LoadExternalStream(pack, hole, 6u, ram + ROW_LAST, 0x800u);
        (void)LoadExternalStream(pack, hole, 7u, ram + ROW_OFFSET, 0x800u);
        (void)LoadExternalStream(pack, hole, 8u, ram + COURSE_TILES, COURSE_LAYER_BYTES);
        (void)LoadExternalStream(pack, hole, 9u, ram + COURSE_TILES + COURSE_LAYER_BYTES,
                                 COURSE_LAYER_BYTES);
        KdcFlowRedirect(MAP_GRAPHICS_RETURN);
        break;
    case KDC_SITE(KdcFlowHoleMusic): {
        /* Per-hole music loader; it goes on to play the music in A. */
        uint8_t music_id = 0u;
        if (KdcCoursePackResolveMusic(hole, &music_id)) {
            cpu->A = music_id;
            KdcFlowRedirect(HOLE_MUSIC_CHOSEN);
        }
        break;
    }
    case KDC_SITE(KdcFlowPaletteMainSelect):
        /* Course palette 0..9, a list for CopyCoursePalette. */
        cpu->A = (uint16_t)(FIRST_COURSE_PALETTE +
                            (unsigned)course->palette * COURSE_PALETTE_BYTES);
        KdcFlowRedirect(PALETTE_MAIN_CHOSEN);
        break;
    case KDC_SITE(KdcFlowPaletteAltSelect):
        /* The same at night. */
        cpu->A = (uint16_t)(FIRST_COURSE_PALETTE_NIGHT +
                            (unsigned)course->palette * COURSE_PALETTE_BYTES);
        KdcFlowRedirect(PALETTE_ALT_CHOSEN);
        break;
    case KDC_SITE(KdcFlowPaletteScripts):
        /* The colors of the water, which move. */
        if (cpu->Y < 128u) {
            WriteWord(ram, WATER_DAY_COLORS + cpu->Y,
                      FIRST_WATER_PALETTE + (unsigned)course->anim_palette * WATER_PALETTE_BYTES);
            WriteWord(ram, WATER_NIGHT_COLORS + cpu->Y,
                      FIRST_WATER_PALETTE_NIGHT +
                      (unsigned)course->anim_palette * WATER_PALETTE_BYTES);
        }
        KdcFlowRedirect(WATER_COLORS_CHOSEN);
        break;
    case KDC_SITE(KdcFlowSceneryTilesA):
    case KDC_SITE(KdcFlowSceneryMapA):
    case KDC_SITE(KdcFlowSceneryTilesB):
    case KDC_SITE(KdcFlowSceneryMapB):
    case KDC_SITE(KdcFlowSceneryRamp):
    case KDC_SITE(KdcFlowWeatherSelect):
        /* Scenery CHR/MAP, color ramp, and weather task all compute (course & 7)
         * into A right before these sites. Substitute the custom course theme. */
        cpu->A = (uint16_t)(course->theme & 7u);
        break;
    case KDC_SITE(KdcFlowCourseIntro):
        /* Skip the hardcoded vanilla course intro banner in custom 2P matches. */
        if (ReadWord(ram, TWO_PLAYER) == 1u) {
            WriteWord(ram, LAYOUT_PRIORITY, 3u);
            WriteWord(ram, INTRO_DONE, 0u);
            WriteWord(ram, INTRO_RUNNING, 0u);
            KdcFlowRedirect(COURSE_INTRO_SKIPPED);
        }
        break;
    }
}

void KdcCoursePackInitialize(void)
{
    static const uint32_t sites[] = {
        AT(KdcFlowMapSelected), AT(KdcHleCourseCollisionLoad), AT(KdcFlowLoadMapGraphics),
        AT(KdcFlowHoleMusic), AT(KdcFlowPaletteMainSelect), AT(KdcFlowPaletteAltSelect),
        AT(KdcFlowPaletteScripts),
        AT(KdcFlowSceneryTilesA), AT(KdcFlowSceneryMapA), AT(KdcFlowSceneryTilesB),
        AT(KdcFlowSceneryMapB), AT(KdcFlowSceneryRamp), AT(KdcFlowWeatherSelect),
        AT(KdcFlowCourseIntro),
    };
    KdcCoursePacksEnsureLoaded();
    for (unsigned i = 0; i < sizeof(sites) / sizeof(sites[0]); ++i) {
        if (!KdcFlowOn(sites[i], Observe)) {
            fputs("Unable to register course pack hooks\n", stderr);
            abort();
        }
    }
}

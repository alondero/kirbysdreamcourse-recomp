#include "hole_import.h"
#include "course_pack.h"
#include "hole_editor.h"
#include <string.h>

static bool LoromFileOffset(uint32_t address, size_t rom_size, size_t *offset)
{
    uint32_t bank = (address >> 16) & 0xffu;
    uint32_t low = address & 0xffffu;
    if (low < 0x8000u) return false;
    if (bank >= 0x80u) bank -= 0x80u;
    if (bank >= 0x80u) return false;
    size_t result = bank * 0x8000u + (low - 0x8000u);
    if (result >= rom_size) return false;
    *offset = result;
    return true;
}

static bool TablePointer(const uint8_t *rom, size_t rom_size, uint32_t table,
                         unsigned map_id, size_t *offset)
{
    size_t table_offset;
    if (!LoromFileOffset(table, rom_size, &table_offset) || map_id >= 256 ||
        table_offset + map_id * 3u + 2u >= rom_size)
        return false;
    size_t at = table_offset + map_id * 3u;
    uint32_t pointer = (uint32_t)rom[at] | ((uint32_t)rom[at + 1] << 8) |
        ((uint32_t)rom[at + 2] << 16);
    return LoromFileOffset(pointer, rom_size, offset);
}

static unsigned Word(const uint8_t *bytes)
{
    return bytes[0] | ((unsigned)bytes[1] << 8);
}

const char *KdcEditorImportRomHole(const uint8_t *rom, size_t rom_size, unsigned map_id)
{
    enum {
        MAP_PARAMETERS = 0x88a770, MAP_SHAPE_STREAMS = 0x88aa70,
        MAP_FLOOR_KIND_STREAMS = 0x88ad70, MAP_ELEVATION_STREAMS = 0x88b070,
        MAP_FENCE_STREAMS = 0x88b370
    };
    static const uint32_t tables[] = {MAP_SHAPE_STREAMS, MAP_FLOOR_KIND_STREAMS,
                                      MAP_ELEVATION_STREAMS, MAP_FENCE_STREAMS};
    if (!rom || rom_size < 0x100000) return "That hole could not be read";
    size_t header_offset;
    if (!TablePointer(rom, rom_size, MAP_PARAMETERS, map_id, &header_offset) ||
        header_offset + 32 > rom_size)
        return "That hole could not be read";
    const uint8_t *header = rom + header_offset;
    unsigned area = Word(header), width = Word(header + 2), height = Word(header + 4);
    if (!width || !height || width > KDC_EDITOR_SIZE || height > KDC_EDITOR_SIZE ||
        area != width * height || area > KDC_EDITOR_MAX_CELLS)
        return "That hole is too large to edit";
    uint8_t shape[KDC_EDITOR_MAX_CELLS], object[KDC_EDITOR_MAX_CELLS];
    uint8_t elevation[KDC_EDITOR_MAX_CELLS], edges[KDC_EDITOR_MAX_CELLS];
    uint8_t *planes[] = {shape, object, elevation, edges};
    for (unsigned i = 0; i < 4; ++i) {
        size_t source, decoded;
        if (!TablePointer(rom, rom_size, tables[i], map_id, &source))
            return "That hole could not be read";
        if (!KdcHalDecompress(rom + source, rom_size - source, planes[i], area, &decoded, NULL) ||
            decoded != area)
            return "That hole could not be read";
    }
    for (unsigned i = 0; i < area; ++i)
        if (shape[i] > 27 || elevation[i] > KDC_EDITOR_MAX_HEIGHT)
            return "That hole could not be read";
    memset(kdc_editor.cells, 0, sizeof(kdc_editor.cells));
    for (unsigned y = 0; y < height; ++y)
        for (unsigned x = 0; x < width; ++x) {
            unsigned i = y * width + x;
            kdc_editor.cells[y][x] = (KdcEditorCell){shape[i], elevation[i], object[i], edges[i]};
        }
    kdc_editor.origin_x = kdc_editor.origin_y = 0;
    kdc_editor.min_width = (int)width;
    kdc_editor.min_height = (int)height;
    kdc_editor.x = (int)width / 2;
    kdc_editor.y = (int)height / 2;
    for (unsigned y = 0; y < height; ++y)
        for (unsigned x = 0; x < width; ++x)
            if (kdc_editor.cells[y][x].object == 12) {
                kdc_editor.x = (int)x;
                kdc_editor.y = (int)y;
            }
    KdcEditorCenter(&kdc_editor);
    ++kdc_editor.revision;
    return NULL;
}

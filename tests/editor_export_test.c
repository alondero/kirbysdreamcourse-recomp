#include "course_pack.h"
#include "editor_export.h"
#include "hole_editor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool snesrecomp_exe_dir_path(const char *leaf, char *out, size_t cap)
{
    if (!leaf || !out) return false;
    int written = snprintf(out, cap, "%s", leaf);
    return written >= 0 && (size_t)written < cap;
}

bool snesrecomp_user_dir_path(const char *leaf, char *out, size_t cap)
{
    /* No data directory is anchored in this stub, so it falls back to the
     * executable directory exactly like the real host_paths.c. */
    return snesrecomp_exe_dir_path(leaf, out, cap);
}

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr, "CHECK failed: %s:%d: %s\n", __FILE__, __LINE__, #x); \
        return 1; \
    } \
} while (0)

static unsigned Word(const uint8_t *bytes, size_t at)
{
    return (unsigned)bytes[at] | ((unsigned)bytes[at + 1] << 8);
}

static void FillHole(KdcHoleEditor *hole, unsigned index)
{
    memset(hole, 0, sizeof(*hole));
    int width = 4 + (int)(index % 3u);
    int height = 4 + (int)(index % 4u);
    hole->min_width = width;
    hole->min_height = height;
    hole->revision = 1u + index;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            hole->cells[y][x].terrain = 1;
            hole->cells[y][x].height = (uint8_t)((x + y + index) % 3u);
            hole->cells[y][x].edges = (uint8_t)((x == 0 ? 8u : 0u) | (y == 0 ? 4u : 0u));
        }
    hole->cells[0][0].object = 0x0c;
    hole->cells[0][1].object = 0x40;
    hole->cells[0][2].object = 0x41;
}

static int TestHalCompress(void)
{
    uint8_t source[4096], compressed[8192], roundtrip[4096];
    for (size_t i = 0; i < sizeof(source); ++i)
        source[i] = i < 1700 ? 0 : (uint8_t)((i * 37u + i / 11u) & 0xffu);
    size_t compressed_size = 0, decoded = 0, consumed = 0;
    CHECK(KdcHalCompress(source, sizeof(source), compressed, sizeof(compressed), &compressed_size));
    CHECK(compressed_size < sizeof(source));
    CHECK(KdcHalDecompress(compressed, compressed_size, roundtrip, sizeof(roundtrip), &decoded, &consumed));
    CHECK(decoded == sizeof(source) && consumed == compressed_size);
    CHECK(!memcmp(source, roundtrip, sizeof(source)));

    for (size_t i = 0; i < sizeof(source); ++i) source[i] = (uint8_t)(i * 29u + 7u);
    CHECK(KdcHalCompress(source, sizeof(source), compressed, sizeof(compressed), &compressed_size));
    CHECK(KdcHalDecompress(compressed, compressed_size, roundtrip, sizeof(roundtrip), &decoded, &consumed));
    CHECK(decoded == sizeof(source) && consumed == compressed_size);
    CHECK(!memcmp(source, roundtrip, sizeof(source)));
    return 0;
}

typedef struct {
    size_t offset;
    size_t size;
    size_t payload;
} IpsRecord;

static size_t LoromFileOffset(uint32_t address)
{
    unsigned bank = (address >> 16) & 0xffu;
    if (bank >= 0x80u) bank -= 0x80u;
    return (size_t)bank * 0x8000u + (address & 0xffffu) - 0x8000u;
}

static int FindRecord(const IpsRecord *records, size_t count, size_t offset)
{
    for (size_t i = 0; i < count; ++i)
        if (records[i].offset == offset) return (int)i;
    return -1;
}

static unsigned PeakHeight(const KdcHoleEditor *hole, int width, int height)
{
    unsigned peak = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            if (hole->cells[y][x].height > peak) peak = hole->cells[y][x].height;
    return peak;
}

static int CheckHeader(const uint8_t *decoded, size_t decoded_size,
                       const KdcHoleEditor *hole, unsigned hole_index,
                       int width, int height)
{
    unsigned area = (unsigned)(width * height);
    unsigned columns = 4u * (unsigned)(width + height);
    unsigned rows = 2u * (PeakHeight(hole, width, height) + (unsigned)(width + height) + 2u);
    CHECK(decoded_size == 32u);
    CHECK(Word(decoded, 0) == area && Word(decoded, 2) == (unsigned)width &&
          Word(decoded, 4) == (unsigned)height);
    CHECK(Word(decoded, 6) == columns * rows && Word(decoded, 8) == columns &&
          Word(decoded, 10) == rows && Word(decoded, 12) == 0u);
    uint8_t expected_name[12];
    memset(expected_name, ' ', sizeof(expected_name));
    memcpy(expected_name, "CUSTOM", 6);
    expected_name[6] = (uint8_t)('0' + hole_index);
    CHECK(!memcmp(decoded + 16, expected_name, 12));
    CHECK(!decoded[28] && !decoded[29] && !decoded[30] && !decoded[31]);
    return 0;
}

static int CheckCellPlane(const uint8_t *decoded, size_t decoded_size,
                          const KdcHoleEditor *hole, unsigned stream,
                          int width, int height)
{
    CHECK(decoded_size == (size_t)(width * height));
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const KdcEditorCell cell = hole->cells[y][x];
            uint8_t expected = stream == 1u ? cell.terrain : stream == 2u ? cell.object :
                               stream == 3u ? cell.height : cell.edges;
            CHECK(decoded[y * width + x] == expected);
        }
    return 0;
}

static int TestCourseIpsBytes(void)
{
    KdcHoleEditor holes[KDC_EXPORT_COURSE_HOLES];
    for (unsigned i = 0; i < KDC_EXPORT_COURSE_HOLES; ++i) FillHole(&holes[i], i);
    uint8_t *ips = malloc(KDC_EDITOR_IPS_CAPACITY);
    uint8_t *decoded = malloc(0x8000u);
    CHECK(ips && decoded);
    size_t ips_size = 0;
    char error[160] = {0};
    CHECK(KdcEditorExportBuildIps(holes, ips, KDC_EDITOR_IPS_CAPACITY, &ips_size,
                                  error, sizeof(error)));
    CHECK(ips_size >= 8u && !memcmp(ips, "PATCH", 5) && !memcmp(ips + ips_size - 3, "EOF", 3));

    IpsRecord records[160];
    size_t count = 0, pos = 5;
    while (pos + 3u <= ips_size && memcmp(ips + pos, "EOF", 3)) {
        CHECK(count < sizeof(records) / sizeof(records[0]));
        CHECK(pos + 5u <= ips_size);
        size_t off = ((size_t)ips[pos] << 16) | ((size_t)ips[pos + 1] << 8) | ips[pos + 2];
        size_t size = ((size_t)ips[pos + 3] << 8) | ips[pos + 4];
        pos += 5u;
        CHECK(size != 0u && pos + size <= ips_size);
        records[count++] = (IpsRecord){off, size, pos};
        pos += size;
    }
    CHECK(pos + 3u == ips_size);

    bool seen_data[8][11] = {0};
    for (unsigned stream = 0; stream < 11u; ++stream) {
        int table_index = FindRecord(records, count, 0x42770u + stream * 0x300u);
        CHECK(table_index >= 0 && records[table_index].size == 24u);
        const uint8_t *table = ips + records[table_index].payload;
        for (unsigned hole_index = 0; hole_index < 8u; ++hole_index) {
            uint32_t address = (uint32_t)table[hole_index * 3u] |
                ((uint32_t)table[hole_index * 3u + 1u] << 8) |
                ((uint32_t)table[hole_index * 3u + 2u] << 16);
            CHECK((address & 0xffffu) >= 0x8000u);
            size_t file_offset = LoromFileOffset(address);
            CHECK(file_offset >= 0x100000u);
            int data_index = FindRecord(records, count, file_offset);
            CHECK(data_index >= 0);
            CHECK(!seen_data[hole_index][stream]);
            seen_data[hole_index][stream] = true;
            size_t compressed = records[data_index].size;
            CHECK((file_offset & 0x7fffu) + compressed <= 0x8000u);
            size_t decoded_size = 0, consumed = 0;
            CHECK(KdcHalDecompress(ips + records[data_index].payload, compressed,
                                   decoded, 0x8000u, &decoded_size, &consumed));
            CHECK(consumed == compressed);

            const KdcHoleEditor *hole = &holes[hole_index];
            int width = hole->min_width;
            int height = hole->min_height;
            if (stream == 0u) {
                CHECK(!CheckHeader(decoded, decoded_size, hole, hole_index, width, height));
            } else if (stream <= 4u) {
                CHECK(!CheckCellPlane(decoded, decoded_size, hole, stream, width, height));
            } else if (stream <= 7u) {
                unsigned rows = 2u * (PeakHeight(hole, width, height) +
                                      (unsigned)(width + height) + 2u);
                CHECK(decoded_size == rows * 2u);
            } else if (stream <= 9u) {
                CHECK(decoded_size > 0u && !(decoded_size & 1u) && decoded_size <= 0x6800u);
                if (stream == 8u) {
                    bool any_tile = false;
                    for (size_t i = 0; i + 1u < decoded_size; i += 2u)
                        any_tile |= Word(decoded, i) != 0u;
                    CHECK(any_tile);
                }
            } else {
                CHECK(decoded_size == 2u * (unsigned)(width + height));
                for (size_t i = 0; i < decoded_size; ++i) CHECK(decoded[i] == 0xffu);
            }
        }
    }
    for (unsigned hole_index = 0; hole_index < 8u; ++hole_index)
        for (unsigned stream = 0; stream < 11u; ++stream)
            CHECK(seen_data[hole_index][stream]);

    free(decoded);
    free(ips);
    return 0;
}

int main(void)
{
    if (TestHalCompress()) return 1;
    if (TestCourseIpsBytes()) return 1;
    return 0;
}

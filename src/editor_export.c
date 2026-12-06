#include "editor_export.h"

#include "course_pack.h"
#include "editor_map.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

enum {
    kUsaStreamTableFileBase = 0x42770u,
    kUsaStreamTableStride = 0x300u,
    kExpandedRomBase = 0x100000u,
    kLoromBankBytes = 0x8000u,
    kCompressedStreamCap = 0x8000u,
};

static void SetError(char *buf, size_t cap, const char *message)
{
    if (buf && cap) snprintf(buf, cap, "%s", message);
}

typedef struct {
    uint8_t *dst;
    size_t cap;
    size_t pos;
} IpsWriter;

static bool IpsPut(IpsWriter *ips, const void *data, size_t size)
{
    if (size > ips->cap - ips->pos) return false;
    memcpy(ips->dst + ips->pos, data, size);
    ips->pos += size;
    return true;
}

static bool IpsRecord(IpsWriter *ips, size_t offset, const void *data, size_t size)
{
    if (!size || size > 0xffffu || offset > 0xffffffu) return false;
    uint8_t header[5] = {
        (uint8_t)(offset >> 16), (uint8_t)(offset >> 8), (uint8_t)offset,
        (uint8_t)(size >> 8), (uint8_t)size,
    };
    return IpsPut(ips, header, sizeof(header)) && IpsPut(ips, data, size);
}

static uint32_t LoromAddress(size_t file_offset)
{
    size_t bank = file_offset / kLoromBankBytes;
    size_t low = kLoromBankBytes + (file_offset % kLoromBankBytes);
    return (uint32_t)(((bank + 0x80u) << 16) | low);
}

static const uint8_t *StreamBytes(const KdcEditorMapData *map, unsigned stream)
{
    switch (stream) {
    case 0: return map->header;
    case 1: return map->shape;
    case 2: return map->object;
    case 3: return map->elevation;
    case 4: return map->edges;
    case 5: return map->row_first;
    case 6: return map->row_last;
    case 7: return map->tile_offset;
    case 8: return map->ground;
    case 9: return map->overlay;
    default: return map->occlusion;
    }
}

static bool SerializeHole(const KdcHoleEditor *hole, unsigned hole_index,
                          KdcEditorMapData *map, char *error, size_t error_size)
{
    kdc_editor = *hole;
    KdcEditorMapInvalidate();
    const char *check = KdcEditorCheck();
    if (check) {
        if (error && error_size) snprintf(error, error_size, "SLOT %u: %s", hole_index + 1u, check);
        return false;
    }
    if (!KdcEditorMapExportData(map)) {
        if (error && error_size)
            snprintf(error, error_size, "SLOT %u: HOLE USES TOO MANY MAP TILES", hole_index + 1u);
        return false;
    }
    memset(map->header + 16, ' ', 12);
    memcpy(map->header + 16, "CUSTOM", 6);
    map->header[22] = (uint8_t)('0' + hole_index);
    return true;
}

bool KdcEditorExportBuildIps(const KdcHoleEditor holes[KDC_EXPORT_COURSE_HOLES],
                             uint8_t *dst, size_t dst_cap, size_t *out_size,
                             char *error, size_t error_size)
{
    if (!holes || !dst || !out_size) {
        SetError(error, error_size, "EXPORT STORAGE UNAVAILABLE");
        return false;
    }
    KdcEditorMapData *map = malloc(sizeof(*map));
    uint8_t *compressed = malloc(kCompressedStreamCap);
    if (!map || !compressed) {
        free(map);
        free(compressed);
        SetError(error, error_size, "NOT ENOUGH MEMORY");
        return false;
    }

    KdcHoleEditor original = kdc_editor;
    IpsWriter ips = {dst, dst_cap, 0};
    uint8_t tables[KDC_PACK_STREAMS][KDC_EXPORT_COURSE_HOLES * 3u] = {0};
    size_t rom_offset = kExpandedRomBase;
    bool ok = IpsPut(&ips, "PATCH", 5);
    char failure[96] = {0};

    for (unsigned hole_index = 0; hole_index < KDC_EXPORT_COURSE_HOLES && ok; ++hole_index) {
        if (!SerializeHole(&holes[hole_index], hole_index, map, failure, sizeof(failure))) {
            SetError(error, error_size, failure);
            ok = false;
            break;
        }
        for (unsigned stream = 0; stream < KDC_PACK_STREAMS; ++stream) {
            size_t compressed_size = 0;
            const uint8_t *plain = StreamBytes(map, stream);
            if (!KdcHalCompress(plain, map->stream_size[stream], compressed,
                                kCompressedStreamCap, &compressed_size)) {
                SetError(error, error_size, "EXPORT COMPRESSION FAILED");
                ok = false;
                break;
            }
            size_t bank_used = rom_offset & (kLoromBankBytes - 1u);
            if (bank_used + compressed_size > kLoromBankBytes)
                rom_offset += kLoromBankBytes - bank_used;
            uint32_t address = LoromAddress(rom_offset);
            tables[stream][hole_index * 3u + 0u] = (uint8_t)address;
            tables[stream][hole_index * 3u + 1u] = (uint8_t)(address >> 8);
            tables[stream][hole_index * 3u + 2u] = (uint8_t)(address >> 16);
            if (!IpsRecord(&ips, rom_offset, compressed, compressed_size)) {
                SetError(error, error_size, "EXPORT BUFFER TOO SMALL");
                ok = false;
                break;
            }
            rom_offset += compressed_size;
        }
    }

    for (unsigned stream = 0; stream < KDC_PACK_STREAMS && ok; ++stream)
        if (!IpsRecord(&ips, kUsaStreamTableFileBase + stream * kUsaStreamTableStride,
                       tables[stream], sizeof(tables[stream]))) {
            SetError(error, error_size, "EXPORT BUFFER TOO SMALL");
            ok = false;
        }
    if (ok && !IpsPut(&ips, "EOF", 3)) {
        SetError(error, error_size, "EXPORT BUFFER TOO SMALL");
        ok = false;
    }
    kdc_editor = original;
    KdcEditorMapInvalidate();
    if (ok) *out_size = ips.pos;
    free(compressed);
    free(map);
    return ok;
}

bool KdcEditorExportPath(char *out, size_t out_size)
{
    return KdcEditorStoragePath("custom-course.ips", out, out_size);
}

const char *KdcEditorExportCourse(void)
{
    static char message[160];
    char path[1024], temp[sizeof(path) + 32];
    if (!KdcEditorExportPath(path, sizeof(path))) return "CANNOT WRITE FILE";
#ifdef _WIN32
    unsigned long pid = GetCurrentProcessId();
#else
    unsigned long pid = (unsigned long)getpid();
#endif
    snprintf(temp, sizeof(temp), "%s.%lu.tmp", path, pid);

    KdcHoleEditor holes[KDC_EXPORT_COURSE_HOLES] = {0};
    for (unsigned i = 0; i < KDC_EXPORT_COURSE_HOLES; ++i) {
        const char *read_error = KdcEditorReadSlot((int)i, &holes[i]);
        if (read_error) {
            snprintf(message, sizeof(message), "SLOT %u: %s", i + 1u, read_error);
            return message;
        }
    }
    uint8_t *ips = malloc(KDC_EDITOR_IPS_CAPACITY);
    if (!ips) return "NOT ENOUGH MEMORY";
    size_t ips_size = 0;
    char error[160] = {0};
    if (!KdcEditorExportBuildIps(holes, ips, KDC_EDITOR_IPS_CAPACITY, &ips_size,
                                 error, sizeof(error))) {
        free(ips);
        snprintf(message, sizeof(message), "%s", error[0] ? error : "EXPORT FAILED");
        return message;
    }
    FILE *file = fopen(temp, "wb");
    bool ok = file && fwrite(ips, 1, ips_size, file) == ips_size;
    if (file && fclose(file)) ok = false;
    free(ips);
#ifdef _WIN32
    if (ok) ok = MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    if (ok) ok = rename(temp, path) == 0;
#endif
    if (!ok) {
        remove(temp);
        return "EXPORT FAILED";
    }
    return "COURSE IPS EXPORTED";
}

#include "editor_export.h"

#include "course_pack.h"
#include "editor_map.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    kStreamTableBase = KDC_COURSE_IPS_TABLES,
    kStreamTableStride = 0x300u,
    kBaseRomBytes = 0x100000u,
    kExpandedRomBytes = 0x200000u,
    kFirstStream = KDC_COURSE_IPS_TAG + KDC_COURSE_IPS_TAG_BYTES,
    kLoromBankBytes = 0x8000u,
    kCompressedStreamCap = 0x8000u,
    kHeaderRomSize = 0x7fd7u, /* log2 of the size in KiB */
    kHeaderChecksum = 0x7fdcu,
};

static void SetError(char *buf, size_t cap, const char *message)
{
    if (buf && cap) snprintf(buf, cap, "%s", message);
}

typedef struct {
    uint8_t *dst;
    size_t cap, pos;
    const uint8_t *rom;
    uint32_t sum; /* change from the original ROM's byte total */
} IpsWriter;

static bool IpsPut(IpsWriter *ips, const void *data, size_t size)
{
    if (size > ips->cap - ips->pos) return false;
    memcpy(ips->dst + ips->pos, data, size);
    ips->pos += size;
    return true;
}

static bool IpsRecord(IpsWriter *ips, size_t offset, const uint8_t *data, size_t size)
{
    if (!size || size > 0xffffu || offset + size > kExpandedRomBytes) return false;
    uint8_t header[5] = {
        (uint8_t)(offset >> 16), (uint8_t)(offset >> 8), (uint8_t)offset,
        (uint8_t)(size >> 8), (uint8_t)size,
    };
    for (size_t i = 0; i < size; ++i)
        ips->sum += data[i] - (offset + i < kBaseRomBytes ? ips->rom[offset + i] : 0u);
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
        if (error && error_size) snprintf(error, error_size, "Hole %u: %s", hole_index + 1u, check);
        return false;
    }
    if (!KdcEditorMapExportData(map)) {
        if (error && error_size)
            snprintf(error, error_size, "Hole %u is too big to play", hole_index + 1u);
        return false;
    }
    memset(map->header + 16, ' ', 12);
    memcpy(map->header + 16, "CUSTOM", 6);
    map->header[22] = (uint8_t)('0' + hole_index);
    return true;
}

/* Makes the expanded cartridge a valid 2 MiB image: the declared size, its
 * full length for patchers that do not pad, and the checksum. */
static bool FinishCartridge(IpsWriter *ips)
{
    static const uint8_t size = 0x0b, last = 0;
    if (!IpsRecord(ips, kHeaderRomSize, &size, 1) ||
        !IpsRecord(ips, kExpandedRomBytes - 1u, &last, 1)) return false;
    uint32_t sum = ips->sum;
    for (size_t i = 0; i < kBaseRomBytes; ++i) sum += ips->rom[i];
    for (unsigned i = 0; i < 4; ++i) sum -= ips->rom[kHeaderChecksum + i];
    sum += 2u * 0xffu; /* the field and its complement always add up to this */
    uint8_t field[4] = {(uint8_t)~sum, (uint8_t)(~sum >> 8), (uint8_t)sum, (uint8_t)(sum >> 8)};
    return IpsRecord(ips, kHeaderChecksum, field, sizeof(field));
}

bool KdcEditorExportBuildIps(const KdcHoleEditor holes[KDC_EXPORT_COURSE_HOLES],
                             unsigned include, const char *name,
                             const uint8_t *rom, size_t rom_size,
                             uint8_t *dst, size_t dst_cap, size_t *out_size,
                             char *error, size_t error_size)
{
    include &= (1u << KDC_EXPORT_COURSE_HOLES) - 1u;
    if (!holes || !name || !dst || !out_size || !rom || rom_size != kBaseRomBytes) {
        SetError(error, error_size, "The course could not be exported");
        return false;
    }
    if (!include) {
        SetError(error, error_size, "Finish a hole first");
        return false;
    }
    KdcEditorMapData *map = malloc(sizeof(*map));
    KdcHoleEditor *original = malloc(sizeof(*original));
    uint8_t *compressed = malloc(kCompressedStreamCap);
    if (!map || !original || !compressed) {
        free(map);
        free(original);
        free(compressed);
        SetError(error, error_size, "Not enough memory");
        return false;
    }
    *original = kdc_editor;

    IpsWriter ips = {dst, dst_cap, 0, rom, 0};
    uint8_t tables[KDC_PACK_STREAMS][KDC_EXPORT_COURSE_HOLES][3] = {{{0}}};
    uint8_t tag[KDC_COURSE_IPS_TAG_BYTES] = {0};
    memcpy(tag, KDC_COURSE_IPS_SIGNATURE, sizeof(KDC_COURSE_IPS_SIGNATURE));
    tag[KDC_COURSE_IPS_HOLES] = (uint8_t)include;
    snprintf((char *)tag + KDC_COURSE_IPS_NAME, KDC_COURSE_IPS_NAME_BYTES, "%s", name);
    size_t rom_offset = kFirstStream;
    bool valid = true;
    bool room = IpsPut(&ips, "PATCH", 5) &&
        IpsRecord(&ips, KDC_COURSE_IPS_TAG, tag, sizeof(tag));

    for (unsigned hole = 0; hole < KDC_EXPORT_COURSE_HOLES && valid && room; ++hole) {
        if (!(include & 1u << hole)) continue;
        if (!SerializeHole(&holes[hole], hole, map, error, error_size)) {
            valid = false;
            break;
        }
        for (unsigned stream = 0; stream < KDC_PACK_STREAMS; ++stream) {
            const uint8_t *bytes = StreamBytes(map, stream);
            size_t size = map->stream_size[stream];
            /* The game copies the first stream, the hole's header, as it
             * stands and decompresses the others. */
            if (stream) {
                size_t plain = size;
                if (!KdcHalCompress(bytes, plain, compressed, kCompressedStreamCap, &size)) {
                    room = false;
                    break;
                }
                bytes = compressed;
            }
            size_t bank_used = rom_offset & (kLoromBankBytes - 1u);
            if (bank_used + size > kLoromBankBytes)
                rom_offset += kLoromBankBytes - bank_used;
            uint32_t address = LoromAddress(rom_offset);
            for (unsigned i = 0; i < 3; ++i)
                tables[stream][hole][i] = (uint8_t)(address >> 8 * i);
            if (!IpsRecord(&ips, rom_offset, bytes, size)) {
                room = false;
                break;
            }
            rom_offset += size;
        }
    }
    for (unsigned stream = 0; stream < KDC_PACK_STREAMS && valid && room; ++stream)
        for (unsigned hole = 0, end; hole < KDC_EXPORT_COURSE_HOLES && room; hole = end) {
            end = hole + 1;
            if (!(include & 1u << hole)) continue;
            while (end < KDC_EXPORT_COURSE_HOLES && include & 1u << end) ++end;
            room = IpsRecord(&ips, kStreamTableBase + stream * kStreamTableStride + 3u * hole,
                             tables[stream][hole], 3u * (end - hole));
        }
    room = room && (!valid || (FinishCartridge(&ips) && IpsPut(&ips, "EOF", 3)));
    kdc_editor = *original;
    KdcEditorMapInvalidate();
    if (valid && !room) SetError(error, error_size, "This course is too big to export");
    if (valid && room) *out_size = ips.pos;
    free(compressed);
    free(original);
    free(map);
    return valid && room;
}

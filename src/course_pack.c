/* Host-side extra course pack catalog and IPS course loader.
 *
 * Provides:
 *   1. Built-in wrappers for the verified USA ROM's 16 single-player courses
 *      (1P Normal 1-8 and 1P Extra 1-8) so they can be played in 2P / 1P vs CPU.
 *   2. An IPS parser for user-supplied Grump's Dream Course IPS patches
 *      (e.g. GrumpsDreamCourse[1.01].ips placed in courses/ or passed via
 *      --course-pack). Although the IPS targets Japanese Kirby Bowl, all 152
 *      custom holes (19 courses) and their course names, palette indices,
 *      scenery themes and hole music IDs are 100% self-contained inside the
 *      IPS file and are injected cleanly into the verified USA ROM at runtime.
 *
 * No ROM data, IPS data or extracted assets are shipped in this repository. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "course_pack.h"

#include "sha256.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

enum {
    kMaxIpsFileBytes = 4u * 1024u * 1024u,
    kMaxExpandedBytes = 4u * 1024u * 1024u,
    kGdcCourses = 19u,
    kGdcHoles = kGdcCourses * KDC_PACK_HOLES_PER_COURSE, /* 152 */
    kGdcTableBase = 0x52670u,
    kGdcTableStride = 0x300u,
    kGdcNamesOffset = 0x4652au,
    kGdcPal1Offset = 0x5425u,
    kGdcAnimPalOffset = 0x204afu,
    kGdcMusicOffset = 0x7440u,
    kGdcExpandedMin = 0x140000u,
    kGdcPal1Base = 0xd4a9u,
    kGdcAnimPalBase = 0xa444u,
    kUsaSoloMusicRomOffset = 0x49d5u, /* LoROM $80:C9D5..$80:CA14 */
    kUsaSoloMusicBytes = 64u,
};

static KdcCoursePack packs[KDC_PACK_MAX_PACKS];
static unsigned pack_count;
static bool catalog_initialized;
static bool directory_scanned;
static char *dropin_dir;
static bool menu_enabled;
static bool cli_forced;
static uint8_t usa_solo_music[kUsaSoloMusicBytes];
static bool usa_solo_music_loaded;

static bool active;
static unsigned active_pack_index;
static unsigned active_course_index;
static uint32_t load_generation;

static unsigned ReadWord(const uint8_t *b, size_t off)
{
    return (unsigned)b[off] | ((unsigned)b[off + 1] << 8);
}

static uint32_t ReadLong24(const uint8_t *b, size_t off)
{
    return (uint32_t)b[off] | ((uint32_t)b[off + 1] << 8) | ((uint32_t)b[off + 2] << 16);
}

static void SetError(char *buf, size_t cap, const char *msg)
{
    if (buf && cap) snprintf(buf, cap, "%s", msg);
}

static uint8_t ReverseBits8(uint8_t v)
{
    v = (uint8_t)(((v & 0xf0u) >> 4) | ((v & 0x0fu) << 4));
    v = (uint8_t)(((v & 0xccu) >> 2) | ((v & 0x33u) << 2));
    return (uint8_t)(((v & 0xaau) >> 1) | ((v & 0x55u) << 1));
}

bool KdcHalDecompress(const uint8_t *src, size_t src_size,
                      uint8_t *dst, size_t dst_cap,
                      size_t *out_size, size_t *out_consumed)
{
    if (!src || !dst) return false;
    size_t i = 0, o = 0;
    while (i < src_size) {
        uint8_t cmd = src[i];
        if (cmd == 0xffu) {
            if (out_size) *out_size = o;
            if (out_consumed) *out_consumed = i + 1u;
            return true;
        }
        uint8_t op;
        size_t count;
        if ((cmd & 0xe0u) == 0xe0u) {
            if (i + 1 >= src_size) return false;
            op = (uint8_t)((cmd << 3) & 0xe0u);
            count = ((((size_t)(cmd & 0x03u)) << 8) | src[i + 1]) + 1u;
            i += 2;
        } else {
            op = (uint8_t)(cmd & 0xe0u);
            count = (size_t)(cmd & 0x1fu) + 1u;
            i += 1;
        }
        switch (op) {
        case 0x00u:
            if (i + count > src_size || o + count > dst_cap) return false;
            memcpy(dst + o, src + i, count);
            i += count;
            o += count;
            break;
        case 0x20u:
            if (i + 1 > src_size || o + count > dst_cap) return false;
            memset(dst + o, src[i], count);
            i += 1;
            o += count;
            break;
        case 0x40u:
            if (i + 2 > src_size || o + count * 2u > dst_cap) return false;
            for (size_t k = 0; k < count; ++k) {
                dst[o++] = src[i];
                dst[o++] = src[i + 1];
            }
            i += 2;
            break;
        case 0x60u: {
            if (i + 1 > src_size || o + count > dst_cap) return false;
            uint8_t v = src[i++];
            for (size_t k = 0; k < count; ++k) dst[o++] = v++;
            break;
        }
        case 0x80u:
        case 0xa0u:
        case 0xc0u: {
            if (i + 2 > src_size || o + count > dst_cap) return false;
            size_t ref = ((size_t)src[i] << 8) | src[i + 1];
            i += 2;
            for (size_t k = 0; k < count; ++k) {
                if (ref >= o) return false;
                uint8_t b = dst[ref];
                dst[o++] = (op == 0xa0u) ? ReverseBits8(b) : b;
                if (op == 0xc0u) {
                    if (k + 1 < count && ref == 0) return false;
                    ref--;
                } else {
                    ref++;
                }
            }
            break;
        }
        default:
            return false;
        }
    }
    return false;
}

static size_t SameByteRun(const uint8_t *src, size_t src_size, size_t at)
{
    size_t length = 1u;
    while (at + length < src_size && length < 1024u && src[at + length] == src[at])
        ++length;
    return length;
}

static bool PutHalCommand(uint8_t *dst, size_t dst_cap, size_t *out,
                          unsigned op, size_t count)
{
    if (!count || count > 1024u) return false;
    if (count <= 32u) {
        if (*out >= dst_cap) return false;
        dst[(*out)++] = (uint8_t)(op | (count - 1u));
        return true;
    }
    if (*out + 2u > dst_cap) return false;
    size_t encoded = count - 1u;
    dst[(*out)++] = (uint8_t)(0xe0u | ((op >> 3) & 0x1cu) | ((encoded >> 8) & 3u));
    dst[(*out)++] = (uint8_t)(encoded & 0xffu);
    return true;
}

bool KdcHalCompress(const uint8_t *src, size_t src_size,
                    uint8_t *dst, size_t dst_cap,
                    size_t *out_size)
{
    if (!src || !dst) return false;
    size_t in = 0u, out = 0u;
    while (in < src_size) {
        size_t run = SameByteRun(src, src_size, in);
        if (run >= 3u) {
            if (!PutHalCommand(dst, dst_cap, &out, 0x20u, run) ||
                out >= dst_cap) return false;
            dst[out++] = src[in];
            in += run;
            continue;
        }
        size_t start = in;
        in += run;
        while (in < src_size && in - start < 1024u) {
            run = SameByteRun(src, src_size, in);
            if (run >= 3u) break;
            size_t room = 1024u - (in - start);
            in += run < room ? run : room;
        }
        size_t count = in - start;
        if (!PutHalCommand(dst, dst_cap, &out, 0x00u, count) ||
            count > dst_cap - out) return false;
        memcpy(dst + out, src + start, count);
        out += count;
    }
    if (out >= dst_cap) return false;
    dst[out++] = 0xffu;
    if (out_size) *out_size = out;
    return true;
}

void KdcCoursePackSetRom(const uint8_t *rom, size_t rom_size)
{
    if (!rom || rom_size < kUsaSoloMusicRomOffset + kUsaSoloMusicBytes) {
        usa_solo_music_loaded = false;
        memset(usa_solo_music, 0, sizeof(usa_solo_music));
        return;
    }
    memcpy(usa_solo_music, rom + kUsaSoloMusicRomOffset, kUsaSoloMusicBytes);
    usa_solo_music_loaded = true;
}

bool KdcCoursePackResolveMusic(const KdcPackHole *hole, uint8_t *out_music_id)
{
    if (!hole || !out_music_id) return false;
    if (hole->external && hole->music_id) {
        *out_music_id = hole->music_id;
        return true;
    }
    if (!usa_solo_music_loaded) return false;
    /* USA 1P courses 0..7 and Extra 1P courses 8..15 share the 64-byte table
     * at $80:C9D5 (indexed by (course & 7) * 8 + hole == rom_map & 0x3F). */
    *out_music_id = usa_solo_music[hole->rom_map & 0x3fu];
    return true;
}

void KdcCoursePackReadConfig(bool *enabled, char *path, size_t path_cap)
{
    if (enabled) *enabled = false;
    if (path && path_cap) path[0] = '\0';
    FILE *file = fopen("kdc-courses.cfg", "rb");
    if (!file) return;
    int first = fgetc(file);
    if (enabled) *enabled = first == '1';
    int ch = first;
    while (ch != EOF && ch != '\n') ch = fgetc(file);
    if (path && path_cap) {
        size_t len = 0;
        bool too_long = false;
        int ch;
        while ((ch = fgetc(file)) != EOF && ch != '\n') {
            if (len + 1u < path_cap) path[len++] = (char)ch;
            else too_long = true;
        }
        if (len && path[len - 1u] == '\r') --len;
        path[too_long ? 0 : len] = '\0';
    }
    fclose(file);
}

bool KdcCoursePackWriteConfig(bool enabled, const char *path)
{
    if (!path) path = "";
    if (strlen(path) >= KDC_PACK_PATH_MAX || strpbrk(path, "\r\n")) return false;
#ifdef _WIN32
    char temporary[MAX_PATH];
    if (!GetTempFileNameA(".", "kcp", 0, temporary)) return false;
    FILE *file = fopen(temporary, "wb");
#else
    char temporary[] = "kdc-courses.cfg.XXXXXX";
    const int fd = mkstemp(temporary);
    if (fd < 0) return false;
    FILE *file = fdopen(fd, "wb");
    if (!file) {
        close(fd);
        remove(temporary);
        return false;
    }
#endif
    bool ok = file != NULL;
    if (file) {
        if (fprintf(file, "%d\n", enabled != 0) < 0) ok = false;
        if (ok && *path && fprintf(file, "%s\n", path) < 0) ok = false;
        if (fclose(file) != 0) ok = false;
    }
#ifdef _WIN32
    if (ok) ok = MoveFileExA(temporary, "kdc-courses.cfg", MOVEFILE_REPLACE_EXISTING) != 0;
    if (!ok) DeleteFileA(temporary);
#else
    if (ok) ok = rename(temporary, "kdc-courses.cfg") == 0;
    if (!ok) remove(temporary);
#endif
    return ok;
}
static bool AddBuiltinSoloPack(const char *id, const char *name,
                               const char *short_name, unsigned base_course)
{
    if (pack_count >= KDC_PACK_MAX_PACKS) return false;
    KdcPackCourse *courses = calloc(8u, sizeof(*courses));
    if (!courses) return false;
    for (unsigned c = 0; c < 8u; ++c) {
        unsigned rom_course = base_course + c;
        uint8_t pal = (uint8_t)((rom_course == 14u || rom_course == 15u) ? 8u : (c & 7u));
        snprintf(courses[c].name, sizeof(courses[c].name),
                 base_course ? "EXTRA COURSE %u" : "COURSE %u", c + 1u);
        courses[c].palette = pal;
        courses[c].anim_palette = pal;
        courses[c].theme = (uint8_t)(c & 7u);
        for (unsigned h = 0; h < KDC_PACK_HOLES_PER_COURSE; ++h) {
            courses[c].holes[h].external = false;
            courses[c].holes[h].rom_map = (uint8_t)(rom_course * 8u + h);
            courses[c].holes[h].music_id = 0u;
        }
    }
    KdcCoursePack *p = &packs[pack_count++];
    memset(p, 0, sizeof(*p));
    snprintf(p->id, sizeof(p->id), "%s", id);
    snprintf(p->name, sizeof(p->name), "%s", name);
    snprintf(p->short_name, sizeof(p->short_name), "%s", short_name);
    p->external = false;
    p->course_count = 8u;
    p->courses = courses;
    return true;
}

static void EnsureBuiltins(void)
{
    if (catalog_initialized) return;
    catalog_initialized = true;
    AddBuiltinSoloPack("1p-normal", "1P NORMAL", "1P NORMAL", 0u);
    AddBuiltinSoloPack("1p-extra", "1P EXTRA", "1P EXTRA", 8u);
}

void KdcCoursePacksResetCatalog(void)
{
    for (unsigned i = 0; i < pack_count; ++i) {
        free(packs[i].courses);
        free(packs[i].storage);
        memset(&packs[i], 0, sizeof(packs[i]));
    }
    pack_count = 0;
    catalog_initialized = false;
    directory_scanned = false;
    free(dropin_dir);
    dropin_dir = NULL;
    cli_forced = false;
    active = false;
    active_pack_index = 0;
    active_course_index = 0;
    EnsureBuiltins();
}

static uint8_t MapJpSongToUsa(uint8_t jp_song)
{
    /* Observed JP Kirby Bowl -> USA Kirby's Dream Course SPC track table:
     * 0x7E (silence) and 0x82 (title) stay at their slots; 0x85..0x9F shift
     * down by 1 to USA 0x84..0x9E. Anything out of range falls back to 0x84. */
    if (jp_song == 0x7eu || jp_song == 0x82u) return jp_song;
    if (jp_song >= 0x85u && jp_song <= 0x9fu) return (uint8_t)(jp_song - 1u);
    if (jp_song >= 0x7fu && jp_song <= 0x84u) return jp_song;
    return 0x84u;
}

static void FormatGdcCourseName(const uint8_t *raw16, char *out, size_t cap)
{
    size_t len = 16u;
    while (len > 0 && raw16[len - 1] == ' ') --len;
    size_t w = 0;
    for (size_t i = 0; i < len && w + 1 < cap; ++i) {
        unsigned char c = raw16[i];
        if (c == '[') c = '\'';
        else if (c == '<') c = '&';
        else if (c == '=') c = '-';
        else if (c < 0x20u || c >= 0x7fu) c = ' ';
        out[w++] = (char)toupper(c);
    }
    out[w] = '\0';
}

static bool LoromToFileOffset(uint32_t snes_addr, uint32_t *out_offset)
{
    uint32_t bank = (snes_addr >> 16) & 0xffu;
    uint32_t addr = snes_addr & 0xffffu;
    if (addr < 0x8000u) return false;
    if (bank >= 0x80u) bank -= 0x80u;
    if (bank >= 0x80u) return false;
    *out_offset = bank * 0x8000u + (addr - 0x8000u);
    return true;
}

static bool RangeCovered(const uint8_t *mask, size_t mask_size, size_t off, size_t len)
{
    if (off > mask_size || len > mask_size - off) return false;
    for (size_t i = 0; i < len; ++i)
        if (!mask[off + i]) return false;
    return true;
}

typedef struct {
    KdcPackCourse *courses;
    uint8_t *storage;
    size_t storage_size;
    unsigned course_count;
    char name[KDC_PACK_MAX_NAME]; /* empty for Grump's Dream Course */
} KdcParsedIpsPack;

static void FreeParsedIpsPack(KdcParsedIpsPack *parsed)
{
    free(parsed->courses);
    free(parsed->storage);
    memset(parsed, 0, sizeof(*parsed));
}

static const size_t kStreamMaxOut[KDC_PACK_STREAMS] = {
    32u, 0x800u, 0x800u, 0x800u, 0x800u,
    0x800u, 0x800u, 0x800u, 0x6800u, 0x6800u, 0x800u,
};

/* Checks one hole's streams through their pointer tables and records where
 * they lie relative to `base`. scratch holds the largest stream. */
static bool ReadIpsHole(const uint8_t *img, const uint8_t *mask, size_t max_end,
                        size_t tables, unsigned hid, size_t base,
                        uint8_t *scratch, KdcPackHole *hole)
{
    size_t hole_cells = 0u;
    for (unsigned t = 0; t < KDC_PACK_STREAMS; ++t) {
        uint32_t ptr = ReadLong24(img, tables + t * kGdcTableStride + hid * 3u);
        uint32_t fo = 0u;
        if (!LoromToFileOffset(ptr, &fo) || fo < base || fo >= max_end) return false;
        size_t avail = max_end - fo;
        if (t == 0u) {
            if (avail < 32u || !RangeCovered(mask, max_end, fo, 32u)) return false;
            unsigned w = ReadWord(img, fo + 2u);
            unsigned ht = ReadWord(img, fo + 4u);
            if (!w || !ht || w > 255u || ht > 255u || w * ht > 0x800u) return false;
            hole_cells = (size_t)w * (size_t)ht;
            hole->stream_offset[0] = (uint32_t)(fo - base);
            hole->stream_size[0] = 32u;
            continue;
        }
        size_t dec_len = 0u, consumed = 0u;
        if (!KdcHalDecompress(img + fo, avail, scratch, kStreamMaxOut[t], &dec_len, &consumed) ||
            !RangeCovered(mask, max_end, fo, consumed)) return false;
        if (t >= 1u && t <= 4u && dec_len != hole_cells) return false;
        if (t == 1u) {
            for (size_t k = 0; k < hole_cells; ++k)
                if (scratch[k] >= 28u) return false;
        } else if (t == 2u) {
            bool has_tee = false;
            for (size_t k = 0; k < hole_cells; ++k)
                if (scratch[k] == 0x0cu || scratch[k] == 0xc3u) { has_tee = true; break; }
            if (!has_tee) return false;
        } else if (t == 3u) {
            for (size_t k = 0; k < hole_cells; ++k)
                if (scratch[k] >= 100u) return false;
        }
        hole->stream_offset[t] = (uint32_t)(fo - base);
        hole->stream_size[t] = (uint32_t)consumed;
    }
    return true;
}

/* A course from the hole editor. Holes it leaves out keep the cartridge's
 * own Course 1 hole, as they do on a patched ROM. */
static bool ReadEditorCourse(const uint8_t *img, const uint8_t *mask, size_t max_end,
                             KdcParsedIpsPack *out)
{
    const uint8_t *tag = img + KDC_COURSE_IPS_TAG;
    unsigned include = tag[KDC_COURSE_IPS_HOLES];
    KdcPackCourse *course = calloc(1u, sizeof(*course));
    uint8_t *scratch = malloc(0x6800u);
    size_t storage_size = max_end - KDC_COURSE_IPS_TAG;
    uint8_t *storage = malloc(storage_size);
    bool ok = course && scratch && storage && include;
    for (unsigned h = 0; h < KDC_PACK_HOLES_PER_COURSE && ok; ++h) {
        KdcPackHole *hole = &course->holes[h];
        hole->rom_map = (uint8_t)h;
        if (!(include & 1u << h)) continue;
        hole->external = true;
        for (unsigned t = 0; t < KDC_PACK_STREAMS && ok; ++t)
            ok = RangeCovered(mask, max_end, KDC_COURSE_IPS_TABLES + t * kGdcTableStride + h * 3u, 3u);
        ok = ok && ReadIpsHole(img, mask, max_end, KDC_COURSE_IPS_TABLES, h,
                               KDC_COURSE_IPS_TAG, scratch, hole);
    }
    free(scratch);
    if (!ok) {
        free(course);
        free(storage);
        return false;
    }
    memcpy(storage, tag, storage_size);
    size_t length = 0;
    while (length + 1u < sizeof(out->name) && length < KDC_COURSE_IPS_NAME_BYTES) {
        uint8_t c = tag[KDC_COURSE_IPS_NAME + length];
        if (!c) break;
        out->name[length++] = c < 0x20u || c >= 0x7fu ? ' ' : (char)c;
    }
    if (!length) snprintf(out->name, sizeof(out->name), "My course");
    /* The original menus have capitals only. */
    for (size_t i = 0; i + 1u < sizeof(course->name) && out->name[i]; ++i)
        course->name[i] = (char)toupper((unsigned char)out->name[i]);
    out->courses = course;
    out->course_count = 1u;
    out->storage = storage;
    out->storage_size = storage_size;
    return true;
}

static bool ParseIpsCoursePack(const uint8_t *ips, size_t ips_size,
                               KdcParsedIpsPack *out,
                               char *error_buf, size_t error_size)
{
    memset(out, 0, sizeof(*out));
    if (!ips || ips_size < 8u || ips_size > kMaxIpsFileBytes ||
        memcmp(ips, "PATCH", 5) != 0) {
        SetError(error_buf, error_size, "Not a valid IPS file.");
        return false;
    }

    /* Pass 1: validate IPS record stream and determine max expanded size. */
    size_t pos = 5u;
    size_t max_end = 0u;
    bool saw_eof = false;
    while (pos < ips_size) {
        if (pos + 3u <= ips_size && memcmp(ips + pos, "EOF", 3) == 0) {
            pos += 3u;
            if (pos == ips_size || pos + 3u == ips_size) saw_eof = true;
            break;
        }
        if (pos + 5u > ips_size) break;
        size_t off = ((size_t)ips[pos] << 16) | ((size_t)ips[pos + 1] << 8) | ips[pos + 2];
        size_t sz = ((size_t)ips[pos + 3] << 8) | ips[pos + 4];
        pos += 5u;
        if (sz == 0u) {
            if (pos + 3u > ips_size) break;
            size_t rle = ((size_t)ips[pos] << 8) | ips[pos + 1];
            pos += 3u;
            if (off + rle > kMaxExpandedBytes) {
                SetError(error_buf, error_size, "IPS patch exceeds maximum supported ROM size.");
                return false;
            }
            if (off + rle > max_end) max_end = off + rle;
        } else {
            if (pos + sz > ips_size) break;
            pos += sz;
            if (off + sz > kMaxExpandedBytes) {
                SetError(error_buf, error_size, "IPS patch exceeds maximum supported ROM size.");
                return false;
            }
            if (off + sz > max_end) max_end = off + sz;
        }
    }
    if (!saw_eof || max_end <= KDC_COURSE_IPS_TAG + KDC_COURSE_IPS_TAG_BYTES) {
        SetError(error_buf, error_size, "IPS patch is truncated or does not contain expanded course banks.");
        return false;
    }

    /* Pass 2: materialize patched bytes and a byte-coverage mask. */
    uint8_t *img = calloc(max_end, 1u);
    uint8_t *mask = calloc(max_end, 1u);
    if (!img || !mask) {
        free(img);
        free(mask);
        SetError(error_buf, error_size, "Out of memory loading IPS course pack.");
        return false;
    }
    pos = 5u;
    while (pos + 3u <= ips_size && memcmp(ips + pos, "EOF", 3) != 0) {
        size_t off = ((size_t)ips[pos] << 16) | ((size_t)ips[pos + 1] << 8) | ips[pos + 2];
        size_t sz = ((size_t)ips[pos + 3] << 8) | ips[pos + 4];
        pos += 5u;
        if (sz == 0u) {
            size_t rle = ((size_t)ips[pos] << 8) | ips[pos + 1];
            uint8_t val = ips[pos + 2];
            pos += 3u;
            memset(img + off, val, rle);
            memset(mask + off, 1, rle);
        } else {
            memcpy(img + off, ips + pos, sz);
            memset(mask + off, 1, sz);
            pos += sz;
        }
    }

    if (RangeCovered(mask, max_end, KDC_COURSE_IPS_TAG, KDC_COURSE_IPS_TAG_BYTES) &&
        !memcmp(img + KDC_COURSE_IPS_TAG, KDC_COURSE_IPS_SIGNATURE,
                sizeof(KDC_COURSE_IPS_SIGNATURE))) {
        bool ok = ReadEditorCourse(img, mask, max_end, out);
        free(img);
        free(mask);
        if (!ok) SetError(error_buf, error_size, "This course file is damaged.");
        return ok;
    }

    /* Validate Grump's Dream Course 11-table map index and metadata coverage. */
    bool tables_ok = max_end > kGdcExpandedMin;
    for (unsigned t = 0; tables_ok && t < KDC_PACK_STREAMS; ++t) {
        size_t base = kGdcTableBase + t * kGdcTableStride;
        if (!RangeCovered(mask, max_end, base, kGdcHoles * 3u)) {
            tables_ok = false;
            break;
        }
    }
    if (!tables_ok ||
        !RangeCovered(mask, max_end, kGdcNamesOffset, kGdcCourses * 16u) ||
        !RangeCovered(mask, max_end, kGdcPal1Offset, kGdcCourses * 2u) ||
        !RangeCovered(mask, max_end, kGdcAnimPalOffset, kGdcCourses * 2u) ||
        !RangeCovered(mask, max_end, kGdcMusicOffset, kGdcHoles)) {
        free(img);
        free(mask);
        SetError(error_buf, error_size,
                 "This IPS is not a course made here or Grump's Dream Course.");
        return false;
    }

    /* Verify expanded region coverage and decompress/validate all 152 holes. */
    KdcPackCourse *courses = calloc(kGdcCourses, sizeof(*courses));
    uint8_t *scratch = malloc(0x6800u);
    if (!courses || !scratch) {
        free(courses);
        free(scratch);
        free(img);
        free(mask);
        SetError(error_buf, error_size, "Out of memory allocating course pack.");
        return false;
    }

    /* GDC bank 0 theme-table permutation mapped to USA scenery themes 0..7. */
    static const uint8_t kGdcThemeMap[8] = {0, 7, 2, 1, 5, 4, 0, 6};
    bool valid = true;
    for (unsigned c = 0; c < kGdcCourses && valid; ++c) {
        FormatGdcCourseName(img + kGdcNamesOffset + c * 16u,
                            courses[c].name, sizeof(courses[c].name));
        unsigned raw_pal = ReadWord(img, kGdcPal1Offset + c * 2u);
        unsigned pal = (raw_pal >= kGdcPal1Base && (raw_pal - kGdcPal1Base) % 0x20u == 0u)
                           ? (raw_pal - kGdcPal1Base) / 0x20u : (c & 7u);
        unsigned raw_anim = ReadWord(img, kGdcAnimPalOffset + c * 2u);
        unsigned anim = (raw_anim >= kGdcAnimPalBase && (raw_anim - kGdcAnimPalBase) % 0x120u == 0u)
                            ? (raw_anim - kGdcAnimPalBase) / 0x120u : pal;
        courses[c].palette = (uint8_t)(pal < 10u ? pal : 0u);
        courses[c].anim_palette = (uint8_t)(anim < 10u ? anim : courses[c].palette);
        courses[c].theme = kGdcThemeMap[c & 7u];

        for (unsigned h = 0; h < KDC_PACK_HOLES_PER_COURSE && valid; ++h) {
            unsigned hid = c * KDC_PACK_HOLES_PER_COURSE + h;
            KdcPackHole *hole = &courses[c].holes[h];
            hole->external = true;
            hole->rom_map = 0u;
            hole->music_id = MapJpSongToUsa(img[kGdcMusicOffset + hid]);

            valid = ReadIpsHole(img, mask, max_end, kGdcTableBase, hid, kGdcExpandedMin,
                                scratch, hole);
        }
    }

    free(scratch);
    free(mask);
    if (!valid) {
        free(courses);
        free(img);
        SetError(error_buf, error_size, "IPS course data failed structural validation.");
        return false;
    }

    /* Compact storage: keep only the expanded banks (kGdcExpandedMin..max_end). */
    size_t storage_size = max_end - kGdcExpandedMin;
    uint8_t *storage = malloc(storage_size);
    if (!storage) {
        free(courses);
        free(img);
        SetError(error_buf, error_size, "Out of memory storing course pack.");
        return false;
    }
    memcpy(storage, img + kGdcExpandedMin, storage_size);
    free(img);

    out->courses = courses;
    out->course_count = kGdcCourses;
    out->storage = storage;
    out->storage_size = storage_size;
    return true;
}

static void NameEditorPack(KdcCoursePack *p, const char *name)
{
    size_t i;
    for (i = 0; i + 1u < sizeof(p->name) && name[i]; ++i)
        p->name[i] = (char)toupper((unsigned char)name[i]);
    p->name[i] = '\0';
    snprintf(p->short_name, sizeof(p->short_name), "%.8s", p->name);
}

/* path identifies a file that replaces the version loaded from it before. */
static bool LoadIpsMemoryInternal(const uint8_t *ips, size_t ips_size,
                                  const char *label, const char *path,
                                  char *error_buf, size_t error_size)
{
    EnsureBuiltins();
    if (!ips || ips_size < 8u || ips_size > kMaxIpsFileBytes ||
        memcmp(ips, "PATCH", 5) != 0) {
        SetError(error_buf, error_size, "Not a valid IPS file.");
        return false;
    }
    uint8_t hash[32];
    sha256_compute(ips, ips_size, hash);
    for (unsigned i = 0; i < pack_count; ++i) {
        if (packs[i].external && !memcmp(packs[i].content_sha256, hash, sizeof(hash))) {
            fprintf(stderr, "Course pack already loaded (%s): %s\n",
                    label ? label : "memory", packs[i].name);
            return true;
        }
    }
    KdcCoursePack *p = NULL;
    unsigned number = 1u;
    for (unsigned i = 0; path && i < pack_count; ++i) {
        if (!packs[i].external || strcmp(packs[i].source_path, path)) continue;
        /* Its layouts are being played from. */
        if (active && active_pack_index == i) {
            SetError(error_buf, error_size, "That course is being played.");
            return false;
        }
        p = &packs[i];
    }
    if (!p && pack_count >= KDC_PACK_MAX_PACKS) {
        SetError(error_buf, error_size, "Maximum number of course packs reached.");
        return false;
    }
    KdcParsedIpsPack parsed;
    if (!ParseIpsCoursePack(ips, ips_size, &parsed, error_buf, error_size))
        return false;

    if (p) {
        free(p->courses);
        free(p->storage);
        number = (unsigned)(p - packs);
    } else {
        number = pack_count;
        p = &packs[pack_count++];
    }
    unsigned grump = 0u;
    for (unsigned i = 0; i < pack_count; ++i)
        grump += &packs[i] != p && !strncmp(packs[i].id, "gdc", 3);
    memset(p, 0, sizeof(*p));
    if (parsed.name[0]) {
        snprintf(p->id, sizeof(p->id), "course-%u", number);
        NameEditorPack(p, parsed.name);
    } else if (grump == 0u) {
        snprintf(p->id, sizeof(p->id), "gdc");
        snprintf(p->name, sizeof(p->name), "GRUMP'S DREAM");
        snprintf(p->short_name, sizeof(p->short_name), "GRUMP'S");
    } else {
        snprintf(p->id, sizeof(p->id), "gdc-%u", grump + 1u);
        snprintf(p->name, sizeof(p->name), "GRUMP'S DREAM %u", grump + 1u);
        snprintf(p->short_name, sizeof(p->short_name), "GDC%u", grump + 1u);
    }
    p->external = true;
    p->course_count = parsed.course_count;
    p->courses = parsed.courses;
    p->storage = parsed.storage;
    p->storage_size = parsed.storage_size;
    memcpy(p->content_sha256, hash, sizeof(p->content_sha256));
    if (path) snprintf(p->source_path, sizeof(p->source_path), "%s", path);

    fprintf(stderr, "Course pack loaded (%s): %s (%u courses, %u holes)\n",
            label ? label : "memory", p->name, p->course_count,
            p->course_count * KDC_PACK_HOLES_PER_COURSE);
    return true;
}

bool KdcCoursePackLoadIpsMemory(const uint8_t *ips, size_t ips_size,
                                const char *label,
                                char *error_buf, size_t error_size)
{
    return LoadIpsMemoryInternal(ips, ips_size, label, NULL, error_buf, error_size);
}

static uint8_t *ReadIpsFile(const char *path, size_t *out_size,
                            char *error_buf, size_t error_size)
{
    if (!path || !*path) {
        SetError(error_buf, error_size, "Missing IPS file path.");
        return NULL;
    }
#ifdef _WIN32
    DWORD attrs = GetFileAttributesA(path);
    if (attrs == INVALID_FILE_ATTRIBUTES ||
        (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_DEVICE)) != 0) {
        SetError(error_buf, error_size, "IPS path is not a regular file.");
        return NULL;
    }
#else
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        SetError(error_buf, error_size, "IPS path is not a regular file.");
        return NULL;
    }
#endif
    FILE *file = fopen(path, "rb");
    if (!file) {
        SetError(error_buf, error_size, "Could not open IPS file.");
        return NULL;
    }
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        SetError(error_buf, error_size, "Could not measure IPS file.");
        return NULL;
    }
    long len = ftell(file);
    if (len < 8L || (size_t)len > kMaxIpsFileBytes || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        SetError(error_buf, error_size, "IPS file size is invalid.");
        return NULL;
    }
    uint8_t *buf = malloc((size_t)len);
    if (!buf) {
        fclose(file);
        SetError(error_buf, error_size, "Out of memory reading IPS file.");
        return NULL;
    }
    bool ok = fread(buf, 1u, (size_t)len, file) == (size_t)len;
    fclose(file);
    if (!ok) {
        free(buf);
        SetError(error_buf, error_size, "Could not read IPS file.");
        return NULL;
    }
    *out_size = (size_t)len;
    return buf;
}

bool KdcCoursePackLoadIpsFile(const char *path, char *error_buf, size_t error_size)
{
    size_t ips_size = 0;
    uint8_t *ips = ReadIpsFile(path, &ips_size, error_buf, error_size);
    if (!ips) return false;
    bool ok = LoadIpsMemoryInternal(ips, ips_size, path, path, error_buf, error_size);
    free(ips);
    return ok;
}

bool KdcCoursePackValidateIpsMemory(const uint8_t *ips, size_t ips_size,
                                    char *error_buf, size_t error_size)
{
    if (!ips || ips_size < 8u || ips_size > kMaxIpsFileBytes || memcmp(ips, "PATCH", 5) != 0) {
        SetError(error_buf, error_size, "Not a valid IPS file.");
        return false;
    }
    KdcParsedIpsPack parsed;
    bool ok = ParseIpsCoursePack(ips, ips_size, &parsed, error_buf, error_size);
    FreeParsedIpsPack(&parsed);
    return ok;
}

bool KdcCoursePackValidateIpsFile(const char *path, char *error_buf, size_t error_size)
{
    size_t ips_size = 0;
    uint8_t *ips = ReadIpsFile(path, &ips_size, error_buf, error_size);
    if (!ips) return false;
    bool ok = KdcCoursePackValidateIpsMemory(ips, ips_size, error_buf, error_size);
    free(ips);
    return ok;
}

static bool HasIpsExtension(const char *name)
{
    size_t len = strlen(name);
    if (len < 4u) return false;
    const char *ext = name + len - 4u;
    return ext[0] == '.' &&
           tolower((unsigned char)ext[1]) == 'i' &&
           tolower((unsigned char)ext[2]) == 'p' &&
           tolower((unsigned char)ext[3]) == 's';
}

static int CompareStrings(const void *a, const void *b)
{
    const char *const *sa = a;
    const char *const *sb = b;
    return strcmp(*sa, *sb);
}

static bool PushName(char ***list, size_t *count, size_t *cap, const char *name)
{
    if (*count >= *cap) {
        size_t next = *cap ? *cap * 2u : 32u;
        char **grown = realloc(*list, next * sizeof(*grown));
        if (!grown) return false;
        *list = grown;
        *cap = next;
    }
    size_t nlen = strlen(name) + 1u;
    char *copy = malloc(nlen);
    if (!copy) return false;
    memcpy(copy, name, nlen);
    (*list)[(*count)++] = copy;
    return true;
}

static char *JoinPath(const char *dir, const char *sep, const char *leaf)
{
    size_t dl = strlen(dir), sl = strlen(sep), ll = strlen(leaf);
    char *out = malloc(dl + sl + ll + 1u);
    if (!out) return NULL;
    memcpy(out, dir, dl);
    memcpy(out + dl, sep, sl);
    memcpy(out + dl + sl, leaf, ll + 1u);
    return out;
}

void KdcCoursePacksScanDirectory(const char *dir_path)
{
    EnsureBuiltins();
    if (!dir_path || !*dir_path) return;

    char **names = NULL;
    size_t found = 0u, cap = 0u;

#ifdef _WIN32
    char *pattern = JoinPath(dir_path, "\\", "*");
    if (pattern) {
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA(pattern, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if ((fd.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_DEVICE)) != 0)
                    continue;
                if (!HasIpsExtension(fd.cFileName)) continue;
                (void)PushName(&names, &found, &cap, fd.cFileName);
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        free(pattern);
    }
#else
    DIR *dir = opendir(dir_path);
    if (dir) {
        struct dirent *ent;
        while ((ent = readdir(dir)) != NULL) {
            if (!HasIpsExtension(ent->d_name)) continue;
            char *probe = JoinPath(dir_path, "/", ent->d_name);
            if (!probe) continue;
            struct stat st;
            bool ok = stat(probe, &st) == 0 && S_ISREG(st.st_mode);
            free(probe);
            if (!ok) continue;
            (void)PushName(&names, &found, &cap, ent->d_name);
        }
        closedir(dir);
    }
#endif

    if (found > 1u) qsort(names, found, sizeof(names[0]), CompareStrings);
    for (size_t i = 0; i < found; ++i) {
        if (pack_count < KDC_PACK_MAX_PACKS) {
            char *full = JoinPath(dir_path, "/", names[i]);
            char err[160] = {0};
            if (full) {
                if (!KdcCoursePackLoadIpsFile(full, err, sizeof(err))) {
                    fprintf(stderr, "Ignored course file %s: %s\n", full, err);
                }
                free(full);
            }
        }
        free(names[i]);
    }
    free(names);
}

bool KdcCoursePacksSetDropinDir(const char *dir_path)
{
    if (!dir_path || !*dir_path) {
        free(dropin_dir);
        dropin_dir = NULL;
        return true;
    }
    char *resolved = NULL;
#ifdef _WIN32
    resolved = _fullpath(NULL, dir_path, 0u);
    if (!resolved) return false;
#else
    if (dir_path[0] == '/') {
        size_t len = strlen(dir_path) + 1u;
        resolved = malloc(len);
        if (!resolved) return false;
        memcpy(resolved, dir_path, len);
    } else {
        size_t cap = 1024u;
        char *cwd = NULL;
        for (;;) {
            char *next = realloc(cwd, cap);
            if (!next) {
                free(cwd);
                return false;
            }
            cwd = next;
            if (getcwd(cwd, cap)) break;
            if (errno != ERANGE || cap >= 65536u) {
                free(cwd);
                return false;
            }
            cap *= 2u;
        }
        resolved = JoinPath(cwd, "/", dir_path);
        free(cwd);
        if (!resolved) return false;
    }
#endif
    free(dropin_dir);
    dropin_dir = resolved;
    return true;
}

void KdcCoursePacksEnsureLoaded(void)
{
    EnsureBuiltins();
    if (directory_scanned) return;
    directory_scanned = true;
    char configured[KDC_PACK_PATH_MAX];
    KdcCoursePackReadConfig(NULL, configured, sizeof(configured));
    if (configured[0]) {
        char err[160] = {0};
        if (!KdcCoursePackLoadIpsFile(configured, err, sizeof(err)))
            fprintf(stderr, "Ignored configured course file %s: %s\n", configured, err);
    }
    KdcCoursePacksScanDirectory(KdcCoursePacksDropinDir());
}

const char *KdcCoursePacksDropinDir(void)
{
    return dropin_dir && dropin_dir[0] ? dropin_dir : "courses";
}

bool KdcCoursePackReadCourse(const uint8_t *ips, size_t ips_size, KdcCoursePack *out)
{
    KdcParsedIpsPack parsed;
    memset(out, 0, sizeof(*out));
    if (!ParseIpsCoursePack(ips, ips_size, &parsed, NULL, 0)) return false;
    if (!parsed.name[0]) {
        FreeParsedIpsPack(&parsed);
        return false;
    }
    memcpy(out->name, parsed.name, sizeof(out->name));
    out->external = true;
    out->course_count = parsed.course_count;
    out->courses = parsed.courses;
    out->storage = parsed.storage;
    out->storage_size = parsed.storage_size;
    return true;
}

void KdcCoursePackRelease(KdcCoursePack *pack)
{
    free(pack->courses);
    free(pack->storage);
    memset(pack, 0, sizeof(*pack));
}

bool KdcCoursePackHoleCells(const KdcCoursePack *pack, const KdcPackHole *hole,
                            unsigned *width, unsigned *height,
                            uint8_t *planes[4], size_t cells)
{
    if (!hole->external || hole->stream_offset[0] + 32u > pack->storage_size) return false;
    const uint8_t *header = pack->storage + hole->stream_offset[0];
    *width = ReadWord(header, 2u);
    *height = ReadWord(header, 4u);
    size_t wanted = (size_t)*width * *height;
    if (!wanted || wanted > cells) return false;
    for (unsigned i = 0; i < 4u; ++i) {
        size_t size = 0;
        uint32_t offset = hole->stream_offset[i + 1u], length = hole->stream_size[i + 1u];
        if (offset > pack->storage_size || length > pack->storage_size - offset ||
            !KdcHalDecompress(pack->storage + offset, length, planes[i], cells, &size, NULL) ||
            size != wanted) return false;
    }
    return true;
}

bool KdcCoursePacksAddCliPath(const char *path)
{
    EnsureBuiltins();
    char err[160] = {0};
    if (!KdcCoursePackLoadIpsFile(path, err, sizeof(err))) {
        fprintf(stderr, "Could not load course pack '%s': %s\n", path ? path : "", err);
        return false;
    }
    cli_forced = true;
    return true;
}

unsigned KdcCoursePackCount(void)
{
    EnsureBuiltins();
    return pack_count;
}

unsigned KdcCoursePackExternalCount(void)
{
    EnsureBuiltins();
    unsigned n = 0u;
    for (unsigned i = 0; i < pack_count; ++i)
        if (packs[i].external) ++n;
    return n;
}

const KdcCoursePack *KdcCoursePackGet(unsigned index)
{
    EnsureBuiltins();
    return index < pack_count ? &packs[index] : NULL;
}

int KdcCoursePackFindById(const char *id)
{
    EnsureBuiltins();
    if (!id || !*id) return -1;
    for (unsigned i = 0; i < pack_count; ++i)
        if (!strcmp(packs[i].id, id)) return (int)i;
    return -1;
}

void KdcCoursePacksSetEnabled(bool enabled) { menu_enabled = enabled; }
bool KdcCoursePacksMenuEnabled(void) { return menu_enabled || cli_forced; }

void KdcCoursePacksDescribeStatus(char *out, size_t out_size)
{
    KdcCoursePacksEnsureLoaded();
    unsigned ext_packs = KdcCoursePackExternalCount();
    unsigned ext_courses = 0u;
    for (unsigned i = 0; i < pack_count; ++i)
        if (packs[i].external) ext_courses += packs[i].course_count;
    if (ext_packs > 0u) {
        snprintf(out, out_size,
                 "Add MORE COURSES to 2P and 1P vs CPU (16 solo courses plus %u "
                 "custom course%s from loaded IPS packs). IPS packs also appear "
                 "in Hole Practice.",
                 ext_courses, ext_courses == 1u ? "" : "s");
    } else {
        snprintf(out, out_size,
                 "Add MORE COURSES to 2P and 1P vs CPU (16 solo courses). "
                 "Select GrumpsDreamCourse[1.01].ips below or place it in "
                 "courses/ to add 19 more courses (152 holes) and practice them too.");
    }
}

bool KdcCoursePackSelect(unsigned pack_index, unsigned course_index)
{
    EnsureBuiltins();
    if (pack_index >= pack_count || course_index >= packs[pack_index].course_count)
        return false;
    active = true;
    active_pack_index = pack_index;
    active_course_index = course_index;
    ++load_generation;
    return true;
}

void KdcCoursePackClearActive(void)
{
    if (active) ++load_generation;
    active = false;
}

bool KdcCoursePackHasActive(void) { return active; }

bool KdcCoursePackActiveIsExternal(void)
{
    return active && active_pack_index < pack_count && packs[active_pack_index].external;
}

const KdcCoursePack *KdcCoursePackActivePack(void)
{
    return (active && active_pack_index < pack_count) ? &packs[active_pack_index] : NULL;
}

const KdcPackCourse *KdcCoursePackActiveCourse(void)
{
    if (!active || active_pack_index >= pack_count) return NULL;
    const KdcCoursePack *p = &packs[active_pack_index];
    return active_course_index < p->course_count ? &p->courses[active_course_index] : NULL;
}

uint32_t KdcCoursePackGeneration(void) { return load_generation; }
void KdcCoursePackBumpGeneration(void) { ++load_generation; }

int KdcCoursePackFindByHash(const uint8_t sha256[32])
{
    EnsureBuiltins();
    if (!sha256) return -1;
    for (unsigned i = 0; i < pack_count; ++i)
        if (packs[i].external && !memcmp(packs[i].content_sha256, sha256, 32u))
            return (int)i;
    return -1;
}

bool KdcCoursePackProofReplayPath(const KdcCoursePack *pack, char *out, size_t out_size)
{
    if (!pack || !out || !out_size || !pack->source_path[0]) return false;
    size_t len = strlen(pack->source_path);
    size_t stem = len;
    if (len >= 4u && pack->source_path[len - 4u] == '.' &&
        tolower((unsigned char)pack->source_path[len - 3u]) == 'i' &&
        tolower((unsigned char)pack->source_path[len - 2u]) == 'p' &&
        tolower((unsigned char)pack->source_path[len - 1u]) == 's')
        stem = len - 4u;
    static const char suffix[] = ".kdcreplay";
    if (stem + sizeof(suffix) > out_size) return false;
    memcpy(out, pack->source_path, stem);
    memcpy(out + stem, suffix, sizeof(suffix));
    return true;
}

#ifndef KDC_COURSE_PACK_H
#define KDC_COURSE_PACK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    KDC_PACK_HOLES_PER_COURSE = 8,
    KDC_PACK_STREAMS = 11,
    KDC_PACK_MAX_PACKS = 16,
    KDC_PACK_SESSION = KDC_PACK_MAX_PACKS,
    KDC_PACK_MAX_NAME = 32,
    KDC_PACK_PATH_MAX = 1024,
};

/* A course made in the hole editor, carried by an IPS patch for the USA ROM
 * (editor_export.c). The tag opens the expanded area; the patch also points
 * 1P Course 1's stream tables at the included holes. */
#define KDC_COURSE_IPS_SIGNATURE "KDC COURSE 1"
enum {
    KDC_COURSE_IPS_TABLES = 0x42770,
    KDC_COURSE_IPS_TAG = 0x100000,
    KDC_COURSE_IPS_HOLES = 16, /* bit per included hole */
    KDC_COURSE_IPS_NAME = 32,
    KDC_COURSE_IPS_NAME_BYTES = 32,
    KDC_COURSE_IPS_TAG_BYTES = 64,
};

typedef struct {
    bool external;
    uint8_t rom_map;
    uint8_t music_id; /* 0: the song of rom_map's hole */
    uint32_t stream_offset[KDC_PACK_STREAMS];
    uint32_t stream_size[KDC_PACK_STREAMS];
} KdcPackHole;

typedef struct {
    char name[24];
    uint8_t palette;
    uint8_t anim_palette;
    uint8_t theme;
    KdcPackHole holes[KDC_PACK_HOLES_PER_COURSE];
} KdcPackCourse;

typedef struct {
    char id[24];
    char name[KDC_PACK_MAX_NAME];
    char short_name[16];
    bool external;
    unsigned course_count;
    KdcPackCourse *courses;
    uint8_t *storage;
    size_t storage_size;
    /* SHA-256 of the exact IPS byte stream the pack was loaded from (external
     * packs only), and the path it was loaded from when known. Replays use
     * the content hash to match a run to its pack without trusting names. */
    uint8_t content_sha256[32];
    char source_path[512];
} KdcCoursePack;

/* Exact C11 implementation of the USA HAL-LZSS decompressor ($80:9F18).
 * Returns true on success (terminated by 0xFF within bounds) and writes the
 * decompressed byte count to *out_size and compressed byte count to
 * *out_consumed when non-NULL. */
bool KdcHalDecompress(const uint8_t *src, size_t src_size,
                      uint8_t *dst, size_t dst_cap,
                      size_t *out_size, size_t *out_consumed);

/* Compresses into the same HAL-LZSS command stream accepted by the USA
 * decoder. The encoder uses literal and byte-run commands; both are exact
 * format operations, so compressed output is deterministic and round-trips
 * through KdcHalDecompress. */
bool KdcHalCompress(const uint8_t *src, size_t src_size,
                    uint8_t *dst, size_t dst_cap,
                    size_t *out_size);

/* Catalog lifecycle: built-in 1P Normal/Extra packs plus optional external
 * IPS packs discovered in courses/ or supplied via --course-pack. */
void KdcCoursePacksResetCatalog(void);
bool KdcCoursePacksSetDropinDir(const char *dir_path);
void KdcCoursePacksEnsureLoaded(void);
void KdcCoursePacksScanDirectory(const char *dir_path);
bool KdcCoursePackLoadIpsMemory(const uint8_t *ips, size_t ips_size,
                                const char *label,
                                char *error_buf, size_t error_size);
bool KdcCoursePackLoadIpsFile(const char *path,
                              char *error_buf, size_t error_size);
/* The same check without adding anything to the catalog. */
bool KdcCoursePackValidateIpsMemory(const uint8_t *ips, size_t ips_size,
                                    char *error_buf, size_t error_size);
bool KdcCoursePackValidateIpsFile(const char *path,
                                  char *error_buf, size_t error_size);
/* Reads a hole's cells back out of an external pack: its size and the
 * terrain, object, height and edge planes, each `cells` bytes. */
bool KdcCoursePackHoleCells(const KdcCoursePack *pack, const KdcPackHole *hole,
                            unsigned *width, unsigned *height,
                            uint8_t *planes[4], size_t cells);
/* Reads an editor course patch without adding it to the catalogue. False
 * when the bytes are not one. Release with KdcCoursePackRelease. */
bool KdcCoursePackReadCourse(const uint8_t *ips, size_t ips_size, KdcCoursePack *out);
void KdcCoursePackRelease(KdcCoursePack *pack);
/* Where dropped-in packs are read from. */
const char *KdcCoursePacksDropinDir(void);
void KdcCoursePackReadConfig(bool *enabled, char *path, size_t path_cap);
bool KdcCoursePackWriteConfig(bool enabled, const char *path);
bool KdcCoursePacksAddCliPath(const char *path);
void KdcCoursePackSetRom(const uint8_t *rom, size_t rom_size);
bool KdcCoursePackResolveMusic(const KdcPackHole *hole, uint8_t *out_music_id);

unsigned KdcCoursePackCount(void);
unsigned KdcCoursePackExternalCount(void);
const KdcCoursePack *KdcCoursePackGet(unsigned index);
int KdcCoursePackFindById(const char *id);
/* Index of the external pack whose IPS content hash matches, or -1. */
int KdcCoursePackFindByHash(const uint8_t sha256[32]);
/* Resolves the proof replay path beside the pack's source file: the .ips
 * suffix is replaced with .kdcreplay (or appended when absent). Returns
 * false when the pack has no recorded source path or it does not fit. */
bool KdcCoursePackProofReplayPath(const KdcCoursePack *pack, char *out, size_t out_size);

/* Synced with launcher setting (extra_courses in kdc-settings.ini) or forced on by CLI. */
void KdcCoursePacksSetEnabled(bool enabled);
bool KdcCoursePacksMenuEnabled(void);
void KdcCoursePacksDescribeStatus(char *out, size_t out_size);

/* Active custom course state and USA runtime injection hooks. */
bool KdcCoursePackSelect(unsigned pack_index, unsigned course_index);
/* A course for one network match. It takes no place in the catalog, so no menu lists it:
 * select it as pack KDC_PACK_SESSION. Unloading also ends its use. */
bool KdcCoursePackLoadSession(const uint8_t *ips, size_t ips_size, char *error_buf, size_t error_size);
void KdcCoursePackUnloadSession(void);
void KdcCoursePackClearActive(void);
bool KdcCoursePackHasActive(void);
bool KdcCoursePackActiveIsExternal(void);
const KdcCoursePack *KdcCoursePackActivePack(void);
const KdcPackCourse *KdcCoursePackActiveCourse(void);
uint32_t KdcCoursePackGeneration(void);
void KdcCoursePackBumpGeneration(void);

/* Implemented in course_pack_runtime.c (requires SNESRecomp runtime headers). */
void KdcCoursePackInitialize(void);

#endif

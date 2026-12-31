#ifndef KDC_COMMUNITY_HUB_H
#define KDC_COMMUNITY_HUB_H

/* The catalog of the community courses: reading one that a stranger's server sent.
 * docs/community-courses.md has the format. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    KDC_HUB_COURSES = 64, KDC_HUB_PREVIEW = 40, KDC_HUB_URL = 512,
    KDC_HUB_CATALOG_BYTES = 512 * 1024, KDC_HUB_COURSE_BYTES = 256 * 1024, KDC_HUB_PROOF_BYTES = 4 * 1024 * 1024,
};

typedef struct {
    char id[24];                       /* small letters, digits and dashes: the name of the files */
    char title[40], author[32], level[16];
    int shots;                         /* that its maker needed; 0: not given */
    char file[160], proof[160];        /* relative to the catalog */
    uint8_t sha256[32], proof_sha256[32];
    /* The first hole, seen from above: 0 is no land, else 1 + height, and the marks. */
    uint8_t wide, high, cell[KDC_HUB_PREVIEW][KDC_HUB_PREVIEW];
} KdcHubCourse;
enum { KDC_HUB_TEE = 0x40, KDC_HUB_FOE = 0x80 };

typedef struct {
    char name[40];
    int count, refused;                /* `refused`: entries that broke a rule */
    KdcHubCourse course[KDC_HUB_COURSES];
} KdcHubCatalog;

/* False when it is no catalog at all. Bad entries alone are left out and counted. */
bool KdcHubParse(const char *json, size_t length, KdcHubCatalog *out);
/* https, or http to this very computer for those who write a catalog. */
bool KdcHubUrlAllowed(const char *url);
/* A path that cannot leave the catalog's folder. */
bool KdcHubPathAllowed(const char *path);
bool KdcHubJoin(const char *catalog, const char *path, char *out, size_t size);

typedef struct { bool on; char url[KDC_HUB_URL]; } KdcHubConfig;
/* "EnableCommunityHub = 1" and "CatalogUrl = https://..." */
void KdcHubConfigParse(const char *text, KdcHubConfig *out);

#endif

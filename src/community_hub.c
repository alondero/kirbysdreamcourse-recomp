#include "community_hub.h"

#include "course_share_code.h"
#include "hole_editor.h"
#include "pack_reader.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool KdcHubPathAllowed(const char *path)
{
    if (!*path || *path == '/' || *path == '.' || strlen(path) >= 160) return false;
    for (const char *c = path; *c; ++c) {
        if (!isalnum((unsigned char)*c) && !strchr("-_./", *c)) return false;
        /* No "..", no hidden files and no empty steps. */
        if (*c == '/' && (c[1] == '.' || c[1] == '/' || !c[1])) return false;
        if (*c == '.' && c[1] == '.') return false;
    }
    return true;
}

bool KdcHubUrlAllowed(const char *url)
{
    const size_t length = strlen(url);
    if (length < 10 || length >= KDC_HUB_URL) return false;
    for (const char *c = url; *c; ++c) if (*c <= ' ' || *c > '~' || strchr("\"'\\<>{}[]|^`@#", *c)) return false;
    if (!strncmp(url, "https://", 8)) return isalnum((unsigned char)url[8]) != 0;
    static const char *const here[] = {"http://127.0.0.1", "http://localhost"};
    for (int i = 0; i < 2; ++i) {
        const size_t n = strlen(here[i]);
        if (!strncmp(url, here[i], n) && (url[n] == '/' || url[n] == ':')) return true;
    }
    return false;
}

bool KdcHubJoin(const char *catalog, const char *path, char *out, size_t size)
{
    if (!KdcHubUrlAllowed(catalog) || !KdcHubPathAllowed(path)) return false;
    const char *host = strstr(catalog, "://") + 3;
    size_t end = strcspn(catalog, "?"), keep = end;
    while (keep > (size_t)(host - catalog) && catalog[keep - 1] != '/') --keep;
    const bool bare = keep == (size_t)(host - catalog);          /* https://host */
    if (bare) keep = end;
    const int wrote = snprintf(out, size, "%.*s%s%s", (int)keep, catalog, bare ? "/" : "", path);
    return wrote > 0 && (size_t)wrote < size && KdcHubUrlAllowed(out);
}

static bool Id(const char *text)
{
    static const char *const devices[] = {"con", "prn", "aux", "nul"};
    const size_t length = strlen(text);
    if (length < 1 || length >= 24 || text[0] == '-') return false;
    for (const char *c = text; *c; ++c) if (!islower((unsigned char)*c) && !isdigit((unsigned char)*c) && *c != '-') return false;
    for (int i = 0; i < 4; ++i) if (!strcmp(text, devices[i])) return false;
    return !((!strncmp(text, "com", 3) || !strncmp(text, "lpt", 3)) && length == 4);
}

static bool Hash(const char *text, uint8_t out[32])
{
    if (strlen(text) != 64) return false;
    for (int i = 0; i < 64; ++i) {
        const int c = tolower((unsigned char)text[i]);
        const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (v < 0) return false;
        out[i / 2] = (uint8_t)(i & 1 ? out[i / 2] | v : v << 4);
    }
    return true;
}

static const char *String(const KdcJson *object, const char *key)
{
    const KdcJson *value = KdcJsonMember(object, key);
    return value && value->kind == J_STRING ? value->text : NULL;
}

static bool Line(const KdcJson *object, const char *key, char *out, size_t size, bool needed)
{
    const char *text = String(object, key);
    size_t at = 0;
    for (; text && *text && at + 1 < size; ++text) {
        const unsigned char c = (unsigned char)*text;
        if ((c & 0xc0) == 0x80) continue;                        /* the rest of a letter */
        out[at++] = c >= ' ' && c <= '~' ? (char)c : '?';
    }
    out[at] = 0;
    return at || !needed;
}

static void Preview(const char *code, KdcHubCourse *out)
{
    static uint8_t bytes[KDC_SHARE_HOLE_BYTES];
    static KdcHoleEditor hole;
    size_t size;
    if (!code || KdcShareDecode(code, strlen(code), bytes, &size) != KDC_SHARE_OK || KdcEditorDecodeHole(bytes, size, &hole)) return;
    const int w = hole.min_width < KDC_HUB_PREVIEW ? hole.min_width : KDC_HUB_PREVIEW;
    const int h = hole.min_height < KDC_HUB_PREVIEW ? hole.min_height : KDC_HUB_PREVIEW;
    out->wide = (uint8_t)w;
    out->high = (uint8_t)h;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const KdcEditorCell c = hole.cells[y][x];
            if (!c.terrain) continue;
            out->cell[y][x] = (uint8_t)(1 + c.height);
            if ((c.object >= 0x40 && c.object <= 0x52) || c.object == 0x57) out->cell[y][x] |= KDC_HUB_FOE;
            /* The tee. */
            else if (c.object == 0x0c) out->cell[y][x] |= KDC_HUB_TEE;
        }
}

static bool Course(const KdcJson *entry, KdcHubCourse *out)
{
    memset(out, 0, sizeof(*out));
    const char *id = String(entry, "id"), *file = String(entry, "file"), *hash = String(entry, "sha256");
    if (entry->kind != J_OBJECT || !id || !file || !hash || !Id(id) || !KdcHubPathAllowed(file) || !Hash(hash, out->sha256))
        return false;
    snprintf(out->id, sizeof(out->id), "%s", id);
    snprintf(out->file, sizeof(out->file), "%s", file);
    if (!Line(entry, "title", out->title, sizeof(out->title), true)) return false;
    (void)Line(entry, "author", out->author, sizeof(out->author), false);
    (void)Line(entry, "difficulty", out->level, sizeof(out->level), false);
    /* "par" is what the first lists called it. */
    const long shots = KdcJsonIndex(entry, KdcJsonMember(entry, "shots") ? "shots" : "par", 999, 0);
    if (shots < 0) return false;
    out->shots = (int)shots;
    const char *proof = String(entry, "proof"), *proof_hash = String(entry, "proof_sha256");
    if (proof || proof_hash) {
        if (!proof || !proof_hash || !KdcHubPathAllowed(proof) || !Hash(proof_hash, out->proof_sha256)) return false;
        snprintf(out->proof, sizeof(out->proof), "%s", proof);
    }
    Preview(String(entry, "preview"), out);
    return true;
}

bool KdcHubParse(const char *json, size_t length, KdcHubCatalog *out)
{
    memset(out, 0, sizeof(*out));
    KdcJsonText *text = length <= KDC_HUB_CATALOG_BYTES ? KdcJsonRead(json, length, 4096) : NULL;
    const KdcJson *root = text ? text->root : NULL;
    const KdcJson *courses = root && root->kind == J_OBJECT ? KdcJsonMember(root, "courses") : NULL;
    const bool ok = courses && courses->kind == J_ARRAY && KdcJsonIndex(root, "version", 1000, 0) == 1;
    if (ok) {
        (void)Line(root, "name", out->name, sizeof(out->name), false);
        for (const KdcJson *entry = courses->child; entry; entry = entry->next) {
            bool good = out->count < KDC_HUB_COURSES && Course(entry, &out->course[out->count]);
            for (int i = 0; good && i < out->count; ++i) good = strcmp(out->course[i].id, out->course[out->count].id) != 0;
            if (good) ++out->count;
            else ++out->refused;
        }
    }
    free(text);
    return ok;
}

void KdcHubConfigParse(const char *text, KdcHubConfig *out)
{
    memset(out, 0, sizeof(*out));
    while (*text) {
        char key[40] = "", value[KDC_HUB_URL] = "", line[KDC_HUB_URL + 80];
        const size_t length = strcspn(text, "\r\n");
        snprintf(line, sizeof(line), "%.*s", (int)(length < sizeof(line) ? length : sizeof(line) - 1), text);
        if (sscanf(line, " %39[A-Za-z] = %511s", key, value) == 2) {
            if (!strcmp(key, "EnableCommunityHub")) out->on = !strcmp(value, "1");
            if (!strcmp(key, "CatalogUrl") && KdcHubUrlAllowed(value)) snprintf(out->url, sizeof(out->url), "%s", value);
        }
        text += length;
        while (*text == '\r' || *text == '\n') ++text;
    }
}

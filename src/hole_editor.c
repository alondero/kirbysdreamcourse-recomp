#include "hole_editor.h"
#include "editor_map.h"
#ifdef __ANDROID__
#include <SDL3/SDL_system.h>
#else
#include "host_paths.h"
#endif
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

#include "editor_brushes.inc"

enum { N = KDC_EDITOR_SIZE, LEGACY = KDC_EDITOR_START_SIZE };
KdcHoleEditor kdc_editor;
bool kdc_editor_playing;

const KdcEditorBrush *KdcEditorActiveBrush(void)
{
    KdcEditorCategory category = kdc_editor.category;
    const KdcEditorBrushGroup *group = &kdc_editor_palettes[category].groups[kdc_editor.group[category]];
    return &group->brushes[kdc_editor.brush[category]];
}

void KdcEditorOpen(void)
{
    if (kdc_editor.revision) return;
    for (int y = 1; y < LEGACY - 1; ++y)
        for (int x = 1; x < LEGACY - 1; ++x)
            kdc_editor.cells[y][x].terrain = 1;
    kdc_editor.x = 4;
    kdc_editor.y = 5;
    kdc_editor.category = EDIT_TEE;
    ++kdc_editor.revision;
}

static bool IsEnemy(unsigned object)
{
    return (object >= 0x40 && object <= 0x52) || object == 0x57;
}

bool KdcEditorWaterObject(unsigned object)
{
    return object == 0x61 || (object >= 0x64 && object <= 0x6f);
}

static int ObjectTerrain(unsigned object)
{
    if (object >= 0x20 && object <= 0x23) return object - 0x20 + 4;
    if (object >= 0x34 && object <= 0x3b) return (object - 0x34) / 2 + 4;
    if (object >= 0x64 && object <= 0x6f) return object - 0x60;
    if (object == 0x24 || object == 0x61 || (object >= 0x30 && object <= 0x33)) return 1;
    return 0;
}

unsigned KdcEditorGordoEdges(unsigned object)
{
    /* Reciprocal path connections, in guest order S, E, N, W ($82:BB8B). */
    static const uint8_t path_edges[] = {5, 10, 3, 6, 12, 9, 4, 8, 1, 2};
    if (object >= 0x80 && object <= 0x8f) return object & 1 ? 10 : 5;
    if (object >= 0x98 && object <= 0xa1) return path_edges[object - 0x98];
    return 0;
}

static bool GordoHasTrack(int x, int y, unsigned object)
{
    static const int dx[] = {0, 1, 0, -1}, dy[] = {-1, 0, 1, 0};
    unsigned direction = object & 3;
    x += dx[direction];
    y += dy[direction];
    return x >= 0 && x < N && y >= 0 && y < N &&
        (KdcEditorGordoEdges(kdc_editor.cells[y][x].object) & (1u << ((direction + 2) & 3)));
}

void KdcEditorPaint(void)
{
    KdcEditorCell *c = &kdc_editor.cells[kdc_editor.y][kdc_editor.x];
    KdcEditorCell before = *c;
    unsigned brush = KdcEditorActiveBrush()->value;
    switch (kdc_editor.category) {
    case EDIT_TERRAIN:
        if (!brush) {
            *c = (KdcEditorCell){0};
        } else if (brush == RAISE) {
            if (!c->terrain) c->terrain = 1;
            if (c->height < KDC_EDITOR_MAX_HEIGHT) ++c->height;
        } else if (brush == LOWER) {
            if (c->height > (c->terrain > 1)) --c->height;
        } else {
            c->terrain = brush;
            if (brush > 1 && !c->height) c->height = 1;
            int required = ObjectTerrain(c->object);
            if (required && c->terrain != required) c->object = 0;
        }
        break;
    case EDIT_CLEAR:
        c->object = c->edges = 0;
        break;
    case EDIT_TEE:
        if (c->object != TEE) {
            for (int y = 0; y < N; ++y)
                for (int x = 0; x < N; ++x)
                    if (kdc_editor.cells[y][x].object == TEE)
                        kdc_editor.cells[y][x].object = 0;
            c->terrain = 1;
            c->object = TEE;
        }
        break;
    case EDIT_ENEMIES:
    case EDIT_OBSTACLES:
        if (brush >= EDGE) {
            if (!c->terrain) c->terrain = 1;
            c->edges |= 1u << (brush - EDGE);
        } else {
            int required = ObjectTerrain(brush);
            if (required) {
                c->terrain = required;
                if (required > 1 && !c->height) c->height = 1;
            } else if (!c->terrain) {
                c->terrain = 1;
            }
            c->object = brush;
        }
        break;
    default:
        return;
    }
    if (memcmp(&before, c, sizeof(before))) ++kdc_editor.revision;
}

const char *KdcEditorCheck(void)
{
    unsigned count[256] = {0};
    unsigned enemies = 0, actors = 0, types = 0;
    bool wet = false, belts_present = false, unlinked_gordo = false;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            KdcEditorCell c = kdc_editor.cells[y][x];
            unsigned id = c.object;
            ++count[id];
            if (IsEnemy(id)) {
                ++enemies;
                if (c.terrain != 1 && c.terrain != 4 && c.terrain != 5)
                    return "ENEMY NEEDS GRASS OR S/E SLOPE";
            }
            actors += IsEnemy(id) || id == 2 ||
                (id >= 0x80 && id <= 0x97) || (id >= 0xac && id <= 0xae);
            unlinked_gordo |= id >= 0x80 && id <= 0x8f && !GordoHasTrack(x, y, id);
            wet |= KdcEditorWaterObject(id);
            belts_present |= id >= 0x30 && id <= 0x3b;
        }
    if (count[TEE] != 1) return "PLACE A TEE";
    if (enemies < 2) return "PLACE AT LEAST TWO ENEMIES";
    for (unsigned id = 0x40; id <= 0x57; ++id) {
        if (!IsEnemy(id) || (id >= 0x50 && id <= 0x52)) continue;
        types += count[id] || (id >= 0x4d && id <= 0x4f && count[id + 3]);
    }
    if (types > 8) return "USE AT MOST EIGHT ENEMY TYPES";
    if (actors > 16) return "16 ENEMIES AND HAZARDS MAX";
    if (wet && belts_present) return "WATER AND BELTS SHARE GRAPHICS";
    if (count[2] && (count[0xac] || count[0xad] || count[0xae]))
        return "CHOOSE WHISPY WOODS OR KRACKO";
    if (unlinked_gordo) return "LINK MOVING GORDO TO A PATH";
    for (unsigned id = 0xb0; id <= 0xb9;) {
        unsigned end = id + (id < 0xb8 ? 4 : 1), group_count = 0;
        while (id < end) group_count += count[id++];
        if (group_count == 1 || group_count > 4) return "MATCH 2-4 WARPS BY COLOR/NUMBER";
    }
    if (!KdcEditorMapFits()) return "HOLE USES TOO MANY MAP TILES";
    return NULL;
}

static bool KnownObject(unsigned id)
{
    if (!id || id == TEE || IsEnemy(id)) return true;
    const KdcEditorPalette *palette = &kdc_editor_palettes[EDIT_OBSTACLES];
    for (int i = 0; i < palette->count; ++i)
        for (int j = 0; j < palette->groups[i].count; ++j)
            if (id < EDGE && palette->groups[i].brushes[j].value == id) return true;
    return false;
}

static bool IsLegacy(void)
{
    int enemies = 0;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            KdcEditorCell c = kdc_editor.cells[y][x];
            if (c.terrain > 1 || c.edges ||
                (c.object && c.object != TEE && c.object != 4 && c.object != 0x40 && c.object != 0x41) ||
                (c.terrain && (x >= LEGACY || y >= LEGACY))) return false;
            enemies += IsEnemy(c.object);
        }
    return enemies <= 8;
}

/* Keep v1 for compatible drafts. V2 adds terrain IDs, edge flags and space
 * for the expanded board. A failed read never replaces the current draft. */
const char *KdcEditorFile(bool save)
{
    char leaf[32], path[1024], temp[sizeof(path) + 32];
    snprintf(leaf, sizeof(leaf), "hole-%02d.kdchole", kdc_editor.slot + 1);
#ifdef __ANDROID__
    const char *storage = SDL_GetAndroidExternalStoragePath();
    if (!storage || snprintf(path, sizeof(path), "%s/%s", storage, leaf) >= (int)sizeof(path))
#else
    if (!snesrecomp_exe_dir_path(leaf, path, sizeof(path)))
#endif
        return save ? "CANNOT WRITE FILE" : "CANNOT OPEN SLOT";
#ifdef _WIN32
    unsigned long pid = GetCurrentProcessId();
#else
    unsigned long pid = (unsigned long)getpid();
#endif
    snprintf(temp, sizeof(temp), "%s.%lu.tmp", path, pid);
    FILE *f = fopen(save ? temp : path, save ? "wb" : "rb");
    if (!f) return save ? "CANNOT WRITE FILE" : "CANNOT OPEN SLOT";
    static const uint8_t v1[] = {'K','D','C','H',1,LEGACY,LEGACY,0};
    static const uint8_t v2[] = {'K','D','C','H',2,N,N,0};
    uint8_t bytes[sizeof(v2) + N*N*4];
    if (save) {
        bool legacy = IsLegacy();
        int size = legacy ? LEGACY : N, fields = legacy ? 3 : 4;
        memcpy(bytes, legacy ? v1 : v2, sizeof(v2));
        size_t at = sizeof(v2);
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x) {
                KdcEditorCell c = kdc_editor.cells[y][x];
                bytes[at++] = c.terrain;
                bytes[at++] = c.height;
                bytes[at++] = c.object;
                if (fields == 4) bytes[at++] = c.edges;
            }
        bool ok = fwrite(bytes, 1, at, f) == at;
        if (fclose(f)) ok = false;
#ifdef _WIN32
        if (ok) ok = MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
        if (ok) ok = rename(temp, path) == 0;
#endif
        if (!ok) remove(temp);
        return ok ? "HOLE SAVED" : "SAVE FAILED";
    }
    size_t length = fread(bytes, 1, sizeof(bytes), f);
    bool ok = fgetc(f) == EOF && !ferror(f);
    fclose(f);
    bool legacy = length == sizeof(v1) + LEGACY*LEGACY*3 && !memcmp(bytes, v1, sizeof(v1));
    if (!ok || (!legacy && (length != sizeof(bytes) || memcmp(bytes, v2, sizeof(v2)))))
        return "INVALID HOLE FILE";
    KdcEditorCell cells[N][N] = {0};
    int size = legacy ? LEGACY : N, tees = 0, enemies = 0;
    size_t at = sizeof(v2);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            KdcEditorCell c = {bytes[at], bytes[at+1], bytes[at+2], legacy ? 0 : bytes[at+3]};
            at += legacy ? 3 : 4;
            if (c.terrain > (legacy ? 1 : 27) || c.height > KDC_EDITOR_MAX_HEIGHT || c.edges > 15 ||
                (!c.terrain && (c.height || c.object || c.edges)) || (c.terrain > 1 && !c.height) ||
                !KnownObject(c.object) ||
                (legacy && c.object && c.object != TEE && c.object != 4 && c.object != 0x40 && c.object != 0x41))
                return "INVALID HOLE FILE";
            int required = ObjectTerrain(c.object);
            if (required && required != c.terrain) return "INVALID HOLE FILE";
            tees += c.object == TEE;
            enemies += IsEnemy(c.object);
            cells[y][x] = c;
        }
    if (tees > 1 || (legacy && enemies > 8)) return "INVALID HOLE FILE";
    memcpy(kdc_editor.cells, cells, sizeof(cells));
    ++kdc_editor.revision;
    return "HOLE LOADED";
}

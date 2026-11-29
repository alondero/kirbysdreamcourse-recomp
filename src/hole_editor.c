#include "hole_editor.h"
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

enum { N = KDC_EDITOR_SIZE, TEE = 12, WADDLE = 64, ROCKY = 65, SAND = 4 };
KdcHoleEditor kdc_editor;
bool kdc_editor_playing;
const char *const kdc_editor_tools[] = {
    "GRASS", "GAP", "RAISE", "LOWER", "TEE", "WADDLE DEE", "ROCKY", "SAND", "ERASER"
};

void KdcEditorOpen(void)
{
    static bool initialized;
    if (initialized) return;
    initialized = true;
    for (int y = 1; y < N-1; ++y)
        for (int x = 1; x < N-1; ++x)
            kdc_editor.cells[y][x].land = 1;
    kdc_editor.x = 4;
    kdc_editor.y = 5;
    kdc_editor.tool = EDIT_TEE;
}

static int CountObjects(bool enemies)
{
    int count = 0;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            unsigned obj = kdc_editor.cells[y][x].object;
            count += enemies ? obj == WADDLE || obj == ROCKY : obj == TEE;
        }
    return count;
}

const char *KdcEditorPaint(void)
{
    KdcEditorCell *c = &kdc_editor.cells[kdc_editor.y][kdc_editor.x];
    switch (kdc_editor.tool) {
    case EDIT_GRASS: c->land = 1; c->object = 0; break;
    case EDIT_VOID: *c = (KdcEditorCell){0}; break;
    case EDIT_CLEAR: c->object = 0; break;
    case EDIT_RAISE: c->land = 1; if (c->height < KDC_EDITOR_MAX_HEIGHT) ++c->height; break;
    case EDIT_LOWER: if (c->height) --c->height; break;
    case EDIT_TEE:
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x)
                if (kdc_editor.cells[y][x].object == TEE)
                    kdc_editor.cells[y][x].object = 0;
        c->land = 1;
        c->object = TEE;
        break;
    case EDIT_WADDLE:
    case EDIT_ROCKY:
        if (c->object < WADDLE && CountObjects(true) >= 8) return "EIGHT ENEMIES MAX";
        c->land = 1;
        c->object = kdc_editor.tool == EDIT_WADDLE ? WADDLE : ROCKY;
        break;
    case EDIT_SAND: c->land = 1; c->object = SAND; break;
    }
    return NULL;
}

const char *KdcEditorCheck(void)
{
    if (CountObjects(false) != 1) return "PLACE A TEE";
    if (CountObjects(true) < 2) return "PLACE AT LEAST TWO ENEMIES";
    return NULL;
}

/* Fixed-size v1 interchange. Each cell is three single bytes, in row order.
 * Parse into a temporary board so a bad file never replaces an open draft. */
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
    static const uint8_t header[8] = {'K','D','C','H',1,N,N,0};
    uint8_t bytes[8 + N*N*3];
    bool ok;
    if (save) {
        memcpy(bytes, header, sizeof(header));
        for (int y=0; y<N; ++y)
            for (int x=0; x<N; ++x) {
                KdcEditorCell c = kdc_editor.cells[y][x];
                size_t i = 8 + 3*(y*N+x);
                bytes[i] = c.land; bytes[i+1] = c.height; bytes[i+2] = c.object;
            }
        ok = fwrite(bytes, 1, sizeof(bytes), f) == sizeof(bytes);
        if (fclose(f)) ok = false;
#ifdef _WIN32
        if (ok) ok = MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
        if (ok) ok = rename(temp, path) == 0;
#endif
        if (!ok) remove(temp);
        return ok ? "HOLE SAVED" : "SAVE FAILED";
    }
    ok = fread(bytes, 1, sizeof(bytes), f) == sizeof(bytes) && fgetc(f) == EOF &&
         !ferror(f) && !memcmp(bytes, header, sizeof(header));
    fclose(f);
    if (!ok) return "INVALID HOLE FILE";
    KdcEditorCell cells[N][N];
    int tees = 0, enemies = 0;
    for (int y=0; y<N; ++y)
        for (int x=0; x<N; ++x) {
            size_t i = 8 + 3*(y*N+x);
            KdcEditorCell c = {bytes[i], bytes[i+1], bytes[i+2]};
            if (c.land > 1 || c.height > KDC_EDITOR_MAX_HEIGHT || (!c.land && (c.height || c.object)) ||
                (c.object && c.object != TEE && c.object != SAND && c.object != WADDLE && c.object != ROCKY))
                return "INVALID HOLE FILE";
            tees += c.object == TEE;
            enemies += c.object >= WADDLE;
            cells[y][x] = c;
        }
    if (tees > 1 || enemies > 8) return "INVALID HOLE FILE";
    memcpy(kdc_editor.cells, cells, sizeof(cells));
    return "HOLE LOADED";
}

static void Word(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

/* Metatile indices and flips adapted from Devin Acker's KDCEditor (MIT).
 * These address the player's loaded cartridge tiles. */
#define H 0x4000
#define V 0x8000
static const uint16_t grass[4][8] = {
    {0,0,30,31,31|H,30|H,0,0},
    {28,29,33|H,32|H,32,33,29|H,28|H},
    {182,27,33|H|V,32|H|V,32|V,33|V,22,183},
    {180,1,24,25,20,21,2,181}
};
static const uint16_t joined[2][8] = {
    {0,0,33|H|V,32|H|V,32|V,33|V,0,0},
    {32,33,0,0,0,0,33|H,32|H}
};
static const uint16_t side[2][8] = {
    {214,203|H|V,205|H|V,1,2,202,90,215},
    {180,205,203,203|H|V,90,90|H|V,202|H|V,181}
};
static const uint16_t base[2][8] = {
    {16,17,1,205,202|H|V,2,18,19}, {0,0,16,17,18,19,0,0}
};
static const uint16_t sand[4][8] = {
    {0,0,472,473,476,477,0,0},
    {472,473,474,471,471,475,476,477},
    {636,637,470,471,471,470|H,638,639},
    {0,621|H,478,479,480,481,621,0}
};

int KdcEditorPeak(void)
{
    int peak = 0;
    for (int y=0; y<N; ++y)
        for (int x=0; x<N; ++x)
            if (kdc_editor.cells[y][x].height > peak) peak = kdc_editor.cells[y][x].height;
    return peak;
}

/* Centre of the top diamond, in course-map pixels. */
void KdcEditorCenter(int x, int y, int peak, int *u, int *v)
{
    *u = 32 * (x + y + 1);
    *v = 16 * (peak + x + N + 1 - y - kdc_editor.cells[y][x].height);
}

void KdcEditorLoadMap(uint8_t *ram, bool visual, uint8_t *tile_depth)
{
    int peak = KdcEditorPeak();
    const int width = 8*N, rows = 2*(peak+2*N+2);
    if (!visual) {
        memset(ram+0x6b90, 0, 0x2020);
        Word(ram+0x8b90, 0xffff);
        Word(ram+0x8b92, N); Word(ram+0x8b94, N);
        Word(ram+0x8b98, width*8); Word(ram+0x8b9a, rows*8);
        Word(ram+0x8b9e, 16*(N+peak+2));
        memset(ram+0xa3b2, 0xff, 4*N);
        for (int y=0; y<N; ++y)
            for (int x=0; x<N; ++x) {
                int i = y*N+x;
                KdcEditorCell c = kdc_editor.cells[y][x];
                ram[0x6b90+i] = c.land;
                ram[0x7390+i] = c.height;
                ram[0x8390+i] = c.object;
            }
        return;
    }
    memset(ram+0x8bb0, 0xff, 0x1800);
    memset(ram+0x13000, 0, 0xd000);
    for (int row=0; row<rows; ++row) {
        Word(ram+0x93b0+2*row, 0);
        Word(ram+0x9bb0+2*row, width-1);
        Word(ram+0x8bb0+2*row, row*width);
    }
    for (int x=0; x<N; ++x)
        for (int y=N-1; y>=0; --y) {
            KdcEditorCell c = kdc_editor.cells[y][x];
            if (!c.land) continue;
            int u, v;
            KdcEditorCenter(x, y, peak, &u, &v);
            int left = u / 8 - 4, top = v / 8 - 2;
            for (int dy=0; dy<6+2*c.height; ++dy)
                for (int dx=0; dx<8; ++dx) {
                    unsigned tile;
                    if (dy < 4) {
                        tile = grass[dy][dx];
                        const KdcEditorCell *back = dx < 4
                            ? (x ? &kdc_editor.cells[y][x-1] : NULL)
                            : (y+1 < N ? &kdc_editor.cells[y+1][x] : NULL);
                        if (dy < 2 && back && back->land && back->height == c.height &&
                            joined[dy][dx]) tile = joined[dy][dx];
                    } else {
                        tile = dy >= 4+2*c.height ? base[dy%2][dx] : side[dy%2][dx];
                    }
                    if (!tile) continue;
                    unsigned at = 2*((top+dy)*width+left+dx);
                    if (tile_depth) tile_depth[at/2] = (uint8_t)(N + x - y);
                    Word(ram+0x13000+at, tile|0x1c00);
                    unsigned hazard = dy < 4 && c.object == SAND ? sand[dy][dx] : 0;
                    Word(ram+0x19800+at, hazard ? hazard|0x3400 : 0);
                }
        }
}

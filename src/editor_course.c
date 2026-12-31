#include "editor_course.h"
#include "course_pack.h"
#include "editor_export.h"
#include "editor_map.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

enum {
    N = KDC_EDITOR_SIZE, HOLES = KDC_COURSE_HOLES, LEGACY_SLOTS = 9,
    FILE_NUMBERS = KDC_COURSE_FILE_NUMBERS,
    FILE_BYTES = 8 + KDC_COURSE_NAME + HOLES * (4 + KDC_EDITOR_HOLE_BYTES)
};
typedef struct { int number; char name[KDC_COURSE_NAME]; } Entry;

static Entry library[KDC_COURSE_LIBRARY];
static int library_count, current = -1, hole;
/* The open hole lives in kdc_editor; its copy here is refreshed on saving
 * and leaving. Every hole is centred on the canvas. */
static KdcHoleEditor holes[HOLES];
static const char *problems[HOLES];
static bool empty[HOLES];
static unsigned synced_revision; /* kdc_editor.revision last copied to holes */
static bool dirty;
static struct { unsigned revision; bool valid, empty; const char *problem; } live;

static void CourseLeaf(int number, char out[32])
{
    snprintf(out, 32, "course-%02d.kdccourse", number);
}

static void CleanName(const char *from, char out[KDC_COURSE_NAME])
{
    size_t length = 0;
    while (*from == ' ') ++from;
    for (; *from && length + 1 < KDC_COURSE_NAME; ++from)
        out[length++] = *from >= ' ' && *from < 127 ? *from : ' ';
    while (length && out[length - 1] == ' ') --length;
    out[length] = 0;
    if (!length) snprintf(out, KDC_COURSE_NAME, "My course");
}

/* The land a new hole starts with is not worth keeping on its own. */
static bool Untouched(const KdcHoleEditor *source)
{
    static KdcHoleEditor cropped;
    if (KdcEditorEmpty(source)) return true;
    KdcEditorCrop(source, &cropped);
    if (cropped.min_width != KDC_EDITOR_START_SIZE || cropped.min_height != KDC_EDITOR_START_SIZE)
        return false;
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            KdcEditorCell c = cropped.cells[y][x];
            bool land = x > 0 && y > 0 && x < KDC_EDITOR_START_SIZE - 1 && y < KDC_EDITOR_START_SIZE - 1;
            if (c.terrain != land || c.height || c.object || c.edges) return false;
        }
    return true;
}

static void CopyHole(KdcHoleEditor *to, const KdcHoleEditor *from)
{
    memcpy(to->cells, from->cells, sizeof(to->cells));
    to->origin_x = from->origin_x;
    to->origin_y = from->origin_y;
    to->min_width = from->min_width;
    to->min_height = from->min_height;
}

static void ClearHole(KdcHoleEditor *out)
{
    memset(out->cells, 0, sizeof(out->cells));
    out->origin_x = out->origin_y = (N - KDC_EDITOR_START_SIZE) / 2;
    out->min_width = out->min_height = KDC_EDITOR_START_SIZE;
}

/* The playability check reads the shared editor state. */
static const char *CheckHole(const KdcHoleEditor *source)
{
    static KdcHoleEditor saved;
    saved = kdc_editor;
    CopyHole(&kdc_editor, source);
    KdcEditorMapInvalidate();
    const char *problem = KdcEditorCheck();
    kdc_editor = saved;
    KdcEditorMapInvalidate();
    return problem;
}

static void UpdateLive(void)
{
    if (live.valid && live.revision == kdc_editor.revision) return;
    live.empty = Untouched(&kdc_editor);
    live.problem = live.empty ? "Place Kirby to start" : KdcEditorCheck();
    live.revision = kdc_editor.revision;
    live.valid = true;
}

static void SyncOpenHole(void)
{
    if (synced_revision == kdc_editor.revision) return;
    UpdateLive();
    if (live.empty) ClearHole(&holes[hole]);
    else CopyHole(&holes[hole], &kdc_editor);
    empty[hole] = live.empty;
    problems[hole] = live.problem;
    synced_revision = kdc_editor.revision;
    dirty = true;
}

static void ShowHole(int next)
{
    hole = next;
    kdc_editor.slot = next;
    if (KdcEditorEmpty(&holes[next])) {
        KdcEditorNewHole();
    } else {
        CopyHole(&kdc_editor, &holes[next]);
        kdc_editor.x = kdc_editor.origin_x + kdc_editor.min_width / 2;
        kdc_editor.y = kdc_editor.origin_y + kdc_editor.min_height / 2;
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x)
                if (kdc_editor.cells[y][x].object == 0x0c) kdc_editor.x = x, kdc_editor.y = y;
        ++kdc_editor.revision;
    }
    KdcEditorMapInvalidate();
    synced_revision = kdc_editor.revision;
    live.valid = false;
}

static void ShowCourse(void)
{
    for (int i = 0; i < HOLES; ++i) {
        kdc_editor.slot = i;
        KdcEditorHistoryReset();
        empty[i] = Untouched(&holes[i]);
        problems[i] = empty[i] ? "Place Kirby to start" : CheckHole(&holes[i]);
    }
    ShowHole(0);
}

/* 'KDCC' 1 0 0 0, the name, then each hole's length and .kdchole bytes. */
static size_t EncodeCourse(const char *name, uint8_t *out)
{
    static const uint8_t magic[8] = {'K','D','C','C',1};
    memcpy(out, magic, sizeof(magic));
    memset(out + 8, 0, KDC_COURSE_NAME);
    snprintf((char *)out + 8, KDC_COURSE_NAME, "%s", name);
    size_t at = 8 + KDC_COURSE_NAME;
    for (int i = 0; i < HOLES; ++i) {
        size_t length = empty[i] ? 0 : KdcEditorEncodeHole(&holes[i], out + at + 4);
        for (int b = 0; b < 4; ++b) out[at + b] = (uint8_t)(length >> 8 * b);
        at += 4 + length;
    }
    return at;
}

static bool DecodeCourse(const uint8_t *bytes, size_t size, KdcHoleEditor out[HOLES],
                         char name[KDC_COURSE_NAME])
{
    static const uint8_t magic[8] = {'K','D','C','C',1};
    if (size < 8 + KDC_COURSE_NAME || memcmp(bytes, magic, sizeof(magic)) ||
        bytes[8 + KDC_COURSE_NAME - 1]) return false;
    size_t at = 8 + KDC_COURSE_NAME;
    for (int i = 0; i < HOLES; ++i) {
        if (size - at < 4) return false;
        size_t length = bytes[at] | (size_t)bytes[at+1] << 8 | (size_t)bytes[at+2] << 16 |
            (size_t)bytes[at+3] << 24;
        at += 4;
        if (length > size - at) return false;
        ClearHole(&out[i]);
        if (length) {
            if (KdcEditorDecodeHole(bytes + at, length, &out[i])) return false;
            KdcEditorCenter(&out[i]);
        }
        at += length;
    }
    if (at != size) return false;
    CleanName((const char *)bytes + 8, name);
    return true;
}

static uint8_t *ReadWhole(const char *leaf, size_t limit, size_t *size)
{
    char path[1024];
    if (!KdcEditorStoragePath(leaf, path, sizeof(path))) return NULL;
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    uint8_t *bytes = malloc(limit + 1);
    size_t got = bytes ? fread(bytes, 1, limit + 1, file) : 0;
    bool ok = bytes && !ferror(file) && got <= limit;
    fclose(file);
    if (!ok) {
        free(bytes);
        return NULL;
    }
    *size = got;
    return bytes;
}

static bool WriteLeaf(const char *leaf, const void *bytes, size_t size)
{
    char path[1024];
    return KdcEditorStoragePath(leaf, path, sizeof(path)) && KdcEditorWriteFile(path, bytes, size);
}

static void RememberCurrent(void)
{
    char text[16];
    int length = snprintf(text, sizeof(text), "%d\n", library[current].number);
    (void)WriteLeaf("editor-course.txt", text, (size_t)length);
}

static int FreeNumber(void)
{
    for (int number = 1; number < FILE_NUMBERS; ++number) {
        bool used = false;
        for (int i = 0; i < library_count; ++i) used |= library[i].number == number;
        if (used) continue;
        /* A file that could not be read is someone's work; leave it alone. */
        char leaf[32], path[1024];
        CourseLeaf(number, leaf);
        if (!KdcEditorStoragePath(leaf, path, sizeof(path))) return number;
        FILE *file = fopen(path, "rb");
        if (!file) return number;
        fclose(file);
    }
    return 0;
}

static bool HasRoom(void) { return library_count < KDC_COURSE_LIBRARY && FreeNumber(); }

static bool AddEntry(const char *name)
{
    int number = library_count < KDC_COURSE_LIBRARY ? FreeNumber() : 0;
    if (!number) return false;
    Entry *entry = &library[library_count];
    entry->number = number;
    CleanName(name, entry->name);
    current = library_count++;
    return true;
}

bool KdcEditorCourseSave(void)
{
    SyncOpenHole();
    if (!dirty || current < 0) return true;
    uint8_t *bytes = malloc(FILE_BYTES);
    if (!bytes) return false;
    char leaf[32];
    CourseLeaf(library[current].number, leaf);
    size_t size = EncodeCourse(library[current].name, bytes);
    bool ok = WriteLeaf(leaf, bytes, size);
    free(bytes);
    if (ok) dirty = false;
    return ok;
}

bool KdcEditorCourseDirty(void)
{
    return dirty || synced_revision != kdc_editor.revision;
}

static bool LoadEntry(int index)
{
    char leaf[32], name[KDC_COURSE_NAME];
    size_t size = 0;
    CourseLeaf(library[index].number, leaf);
    uint8_t *bytes = ReadWhole(leaf, FILE_BYTES, &size);
    KdcHoleEditor *loaded = malloc(sizeof(holes));
    bool ok = bytes && loaded && DecodeCourse(bytes, size, loaded, name);
    if (ok) {
        for (int i = 0; i < HOLES; ++i) CopyHole(&holes[i], &loaded[i]);
        memcpy(library[index].name, name, sizeof(name));
        current = index;
        dirty = false;
    }
    free(loaded);
    free(bytes);
    return ok;
}

bool KdcEditorCourseOpen(int index)
{
    if (index < 0 || index >= library_count) return false;
    if (index == current) return true;
    if (!KdcEditorCourseSave() || !LoadEntry(index)) return false;
    ShowCourse();
    RememberCurrent();
    return true;
}

static bool StartCourse(const char *name)
{
    if (!AddEntry(name)) return false;
    ShowCourse();
    dirty = true;
    if (KdcEditorCourseSave()) RememberCurrent();
    return true;
}

bool KdcEditorCourseNew(void)
{
    char name[KDC_COURSE_NAME];
    if (!KdcEditorCourseSave() || !HasRoom()) return false;
    for (int number = library_count + 1;; ++number) {
        bool used = false;
        snprintf(name, sizeof(name), "My course %d", number);
        for (int i = 0; i < library_count; ++i) used |= !strcmp(library[i].name, name);
        if (!used) break;
    }
    for (int i = 0; i < HOLES; ++i) ClearHole(&holes[i]);
    return StartCourse(name);
}

bool KdcEditorCourseDelete(int index)
{
    char leaf[32], path[1024];
    if (index < 0 || index >= library_count) return false;
    CourseLeaf(library[index].number, leaf);
    if (!KdcEditorStoragePath(leaf, path, sizeof(path)) || remove(path)) return false;
    bool open = index == current;
    memmove(&library[index], &library[index + 1], (size_t)(library_count - index - 1) * sizeof(*library));
    --library_count;
    if (current > index) --current;
    if (!open) return true;
    current = -1;
    dirty = false;
    synced_revision = kdc_editor.revision;
    for (int i = library_count - 1; i >= 0; --i)
        if (LoadEntry(i)) {
            ShowCourse();
            RememberCurrent();
            return true;
        }
    for (int i = 0; i < HOLES; ++i) ClearHole(&holes[i]);
    return StartCourse("My course");
}

/* Slots saved by versions that kept nine separate holes. The files stay. */
static void AdoptOldHoles(void)
{
    static KdcHoleEditor old[LEGACY_SLOTS];
    bool any = false, ninth = false;
    for (int i = 0; i < LEGACY_SLOTS; ++i) {
        ClearHole(&old[i]);
        if (KdcEditorReadSlot(i, &old[i])) continue;
        KdcEditorCenter(&old[i]);
        if (i < HOLES) any = true;
        else ninth = true;
    }
    if (ninth) {
        for (int i = 0; i < HOLES; ++i) ClearHole(&holes[i]);
        CopyHole(&holes[0], &old[HOLES]);
        (void)StartCourse("My course 2");
    }
    for (int i = 0; i < HOLES; ++i) CopyHole(&holes[i], &old[i]);
    if (any || !ninth) (void)StartCourse("My course");
}

void KdcEditorCourseStart(void)
{
    if (current >= 0) return;
    KdcEditorOpen();
    for (int number = 1; number < FILE_NUMBERS && library_count < KDC_COURSE_LIBRARY; ++number) {
        char leaf[32];
        size_t size = 0;
        CourseLeaf(number, leaf);
        uint8_t *bytes = ReadWhole(leaf, FILE_BYTES, &size);
        KdcHoleEditor *loaded = bytes ? malloc(sizeof(holes)) : NULL;
        if (loaded && DecodeCourse(bytes, size, loaded, library[library_count].name))
            library[library_count++].number = number;
        free(loaded);
        free(bytes);
    }
    if (!library_count) {
        AdoptOldHoles();
        return;
    }
    size_t size = 0;
    int last = 0;
    uint8_t *text = ReadWhole("editor-course.txt", 15, &size);
    if (text) {
        text[size] = 0;
        last = atoi((const char *)text);
        free(text);
    }
    int index = 0;
    for (int i = 0; i < library_count; ++i) if (library[i].number == last) index = i;
    if (LoadEntry(index)) ShowCourse();
    else AdoptOldHoles();
}

void KdcEditorCourseReset(void)
{
    library_count = 0;
    current = -1;
    hole = 0;
    dirty = false;
    live.valid = false;
}

int KdcEditorCourseCount(void) { return library_count; }
int KdcEditorCourseCurrent(void) { return current; }
int KdcEditorCourseHole(void) { return hole; }

const char *KdcEditorCourseName(int index)
{
    return index >= 0 && index < library_count ? library[index].name : "My course";
}

void KdcEditorCourseRename(const char *name)
{
    char clean[KDC_COURSE_NAME];
    if (current < 0) return;
    CleanName(name, clean);
    if (!strcmp(clean, library[current].name)) return;
    memcpy(library[current].name, clean, sizeof(clean));
    dirty = true;
}

void KdcEditorCourseGo(int next)
{
    if (next < 0 || next >= HOLES || next == hole) return;
    KdcEditorStrokeEnd();
    SyncOpenHole();
    ShowHole(next);
}

KdcCourseHoleState KdcEditorCourseHoleState(int index)
{
    if (index == hole) {
        UpdateLive();
        return live.empty ? KDC_HOLE_EMPTY : live.problem ? KDC_HOLE_UNFINISHED : KDC_HOLE_READY;
    }
    return empty[index] ? KDC_HOLE_EMPTY : problems[index] ? KDC_HOLE_UNFINISHED : KDC_HOLE_READY;
}

const char *KdcEditorCourseHoleProblem(int index)
{
    if (index != hole) return problems[index];
    UpdateLive();
    return live.problem;
}

void KdcEditorCourseSwap(int other)
{
    static KdcHoleEditor moved;
    if (other < 0 || other >= HOLES || other == hole) return;
    KdcEditorStrokeEnd();
    SyncOpenHole();
    int from = hole;
    CopyHole(&moved, &holes[from]);
    CopyHole(&holes[from], &holes[other]);
    CopyHole(&holes[other], &moved);
    bool was_empty = empty[from];
    const char *problem = problems[from];
    empty[from] = empty[other];
    problems[from] = problems[other];
    empty[other] = was_empty;
    problems[other] = problem;
    /* Undo steps belong to the holes, not to the numbers they had. */
    kdc_editor.slot = from;
    KdcEditorHistoryReset();
    kdc_editor.slot = other;
    KdcEditorHistoryReset();
    ShowHole(other);
    dirty = true;
}

void KdcEditorCourseDuplicate(int other)
{
    if (other < 0 || other >= HOLES || other == hole) return;
    KdcEditorStrokeEnd();
    SyncOpenHole();
    CopyHole(&holes[other], &holes[hole]);
    empty[other] = empty[hole];
    problems[other] = problems[hole];
    kdc_editor.slot = other;
    KdcEditorHistoryReset();
    ShowHole(other);
    dirty = true;
}

void KdcEditorCourseClear(void)
{
    KdcEditorStrokeBegin();
    KdcEditorNewHole();
    KdcEditorStrokeEnd();
}

static bool BuildPatch(const uint8_t *rom, size_t rom_size, uint8_t **ips, size_t *size,
                       char *message, size_t message_size)
{
    KdcEditorStrokeEnd();
    SyncOpenHole();
    unsigned include = 0;
    for (int i = 0; i < HOLES; ++i) {
        KdcCourseHoleState state = KdcEditorCourseHoleState(i);
        if (state == KDC_HOLE_UNFINISHED) {
            snprintf(message, message_size, "Hole %d isn't finished: %s", i + 1,
                     KdcEditorCourseHoleProblem(i));
            return false;
        }
        if (state == KDC_HOLE_READY) include |= 1u << i;
    }
    *ips = malloc(KDC_EDITOR_IPS_CAPACITY);
    if (!*ips) {
        snprintf(message, message_size, "Not enough memory");
        return false;
    }
    if (KdcEditorExportBuildIps(holes, include, KdcEditorCourseName(current), rom, rom_size,
                                *ips, KDC_EDITOR_IPS_CAPACITY, size, message, message_size))
        return true;
    free(*ips);
    *ips = NULL;
    return false;
}

bool KdcEditorCourseReadSaved(int number, uint8_t **bytes, size_t *size, char name[KDC_COURSE_NAME])
{
    char leaf[32];
    if (number < 1 || number >= FILE_NUMBERS) return false;
    CourseLeaf(number, leaf);
    *bytes = ReadWhole(leaf, FILE_BYTES, size);
    KdcHoleEditor *loaded = *bytes ? malloc(sizeof(holes)) : NULL;
    const bool ok = loaded && DecodeCourse(*bytes, *size, loaded, name);
    free(loaded);
    if (ok) return true;
    free(*bytes);
    *bytes = NULL;
    return false;
}

bool KdcEditorCourseBuild(const uint8_t *bytes, size_t size, const uint8_t *rom, size_t rom_size,
                          uint8_t **ips, size_t *ips_size, char *message, size_t message_size)
{
    char name[KDC_COURSE_NAME];
    KdcHoleEditor *loaded = calloc(HOLES, sizeof(*loaded));
    unsigned include = 0;
    bool ok = loaded && DecodeCourse(bytes, size, loaded, name);
    if (!ok) snprintf(message, message_size, "That course file is damaged");
    for (int i = 0; ok && i < HOLES; ++i) {
        if (Untouched(&loaded[i])) continue;
        const char *problem = CheckHole(&loaded[i]);
        if (problem) snprintf(message, message_size, "Hole %d isn't finished: %s", i + 1, problem);
        ok = !problem;
        include |= 1u << i;
    }
    if (ok && !include) {
        snprintf(message, message_size, "That course has no holes yet");
        ok = false;
    }
    if (ok && rom) {
        *ips = malloc(KDC_EDITOR_IPS_CAPACITY);
        ok = *ips && KdcEditorExportBuildIps(loaded, include, name, rom, rom_size, *ips, KDC_EDITOR_IPS_CAPACITY,
                                             ips_size, message, message_size);
        if (!ok) {
            free(*ips);
            *ips = NULL;
        }
    }
    free(loaded);
    return ok;
}

/* Letters and digits of the name, with single dashes between. */
static size_t NameLeaf(const char *name, char out[KDC_COURSE_NAME])
{
    size_t length = 0;
    for (const char *c = name; *c; ++c) {
        if (isalnum((unsigned char)*c)) out[length++] = *c;
        else if (length && out[length - 1] != '-') out[length++] = '-';
    }
    while (length && out[length - 1] == '-') --length;
    if (!length) memcpy(out, "my", length = 2);
    out[length] = 0;
    return length;
}

static bool SameLeaf(const char *a, const char *b)
{
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) ++a, ++b;
    return !*a && !*b;
}

/* Courses whose names come out alike are told apart by number; a name never
 * makes an underscore itself. */
static void PatchLeaf(char out[KDC_COURSE_NAME + 8])
{
    char other[KDC_COURSE_NAME];
    size_t length = NameLeaf(library[current].name, out);
    bool shared = false;
    for (int i = 0; i < library_count; ++i) {
        if (i == current) continue;
        NameLeaf(library[i].name, other);
        shared |= SameLeaf(out, other);
    }
    if (shared) snprintf(out + length, 9, "_%02u.ips", (unsigned)library[current].number % 100u);
    else snprintf(out + length, 9, ".ips");
}

static bool FileExists(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file) fclose(file);
    return file != NULL;
}

bool KdcEditorCoursePatchPath(char *path, size_t path_size)
{
    char leaf[KDC_COURSE_NAME + 8];
    KdcEditorCourseStart();
    PatchLeaf(leaf);
    return KdcEditorStoragePath(leaf, path, path_size);
}

bool KdcEditorCourseExport(const uint8_t *rom, size_t rom_size, char *path, size_t path_size,
                           char *message, size_t message_size)
{
    uint8_t *ips;
    size_t size;
    char leaf[KDC_COURSE_NAME + 8];
    if (!BuildPatch(rom, rom_size, &ips, &size, message, message_size)) return false;
    PatchLeaf(leaf);
    bool ok = KdcEditorCoursePatchPath(path, path_size) && KdcEditorWriteFile(path, ips, size);
    free(ips);
    snprintf(message, message_size, ok ? "Saved %s" : "%s could not be saved", leaf);
    return ok;
}

static bool AddPack(const uint8_t *ips, size_t size, const char *leaf, bool replace,
                    char *message, size_t message_size)
{
    char path[1024], error[160] = "", configured[KDC_PACK_PATH_MAX];
    const char *directory = KdcCoursePacksDropinDir();
#ifdef _WIN32
    (void)_mkdir(directory);
#else
    (void)mkdir(directory, 0755);
#endif
    int length = snprintf(path, sizeof(path), "%s/%s", directory, leaf);
    bool ok = length > 0 && (size_t)length < sizeof(path);
    if (ok && !replace && FileExists(path)) {
        snprintf(message, message_size, "%s is already in your game", leaf);
        return false;
    }
    bool existed = ok && FileExists(path);
    ok = ok && KdcEditorWriteFile(path, ips, size);
    if (!ok) {
        snprintf(message, message_size, "The course could not be added");
        return false;
    }
    /* A pack chosen for an earlier practice hole is not in use here. */
    KdcCoursePackClearActive();
    if (!KdcCoursePackLoadIpsFile(path, error, sizeof(error))) {
        if (!existed) (void)remove(path);
        snprintf(message, message_size, "%s", error);
        return false;
    }
    KdcCoursePackReadConfig(NULL, configured, sizeof(configured));
    (void)KdcCoursePackWriteConfig(true, configured);
    KdcCoursePacksSetEnabled(true);
    return true;
}

bool KdcEditorCourseAddToGame(const uint8_t *rom, size_t rom_size,
                              char *message, size_t message_size)
{
    uint8_t *ips;
    size_t size;
    char leaf[KDC_COURSE_NAME + 8];
    if (!BuildPatch(rom, rom_size, &ips, &size, message, message_size)) return false;
    PatchLeaf(leaf);
    bool ok = AddPack(ips, size, leaf, true, message, message_size);
    free(ips);
    if (ok) snprintf(message, message_size, "Added! Find it in Practice and 2P More Courses");
    return ok;
}

/* Makes loaded holes the open course, or says why not. Nothing changes
 * unless it can be finished. */
static bool AdoptCourse(const KdcHoleEditor loaded[HOLES], const char *title,
                        char *message, size_t message_size)
{
    if (!HasRoom()) {
        snprintf(message, message_size, "There's no room for another course");
        return false;
    }
    if (!KdcEditorCourseSave()) {
        snprintf(message, message_size, "Your open course couldn't be saved. Check the free space");
        return false;
    }
    for (int i = 0; i < HOLES; ++i) CopyHole(&holes[i], &loaded[i]);
    if (!StartCourse(title)) return false;
    snprintf(message, message_size, "Opened %s", KdcEditorCourseName(current));
    return true;
}

/* A pack's hole as a cropped one, and its .kdchole bytes. 0 when it is not one of ours. */
static size_t PackHole(const KdcCoursePack *pack, const KdcPackHole *source, KdcHoleEditor *target,
                       uint8_t encoded[KDC_EDITOR_HOLE_BYTES])
{
    static uint8_t planes[4][KDC_EDITOR_MAX_CELLS];
    uint8_t *plane[4] = {planes[0], planes[1], planes[2], planes[3]};
    unsigned width, height;
    if (!KdcCoursePackHoleCells(pack, source, &width, &height, plane, KDC_EDITOR_MAX_CELLS) || width > N || height > N)
        return 0;
    memset(target->cells, 0, sizeof(target->cells));
    for (unsigned y = 0; y < height; ++y)
        for (unsigned x = 0; x < width; ++x) {
            const unsigned at = y * width + x;
            target->cells[y][x] = (KdcEditorCell){planes[0][at], planes[2][at], planes[1][at], planes[3][at]};
        }
    target->origin_x = target->origin_y = 0;
    target->min_width = (int)width;
    target->min_height = (int)height;
    /* Round-trip through the hole format, which rejects unknown values. */
    const size_t length = KdcEditorEncodeHole(target, encoded);
    return KdcEditorDecodeHole(encoded, length, target) ? 0 : length;
}

static bool ImportPack(const uint8_t *bytes, size_t size, char *message, size_t message_size)
{
    KdcCoursePack pack;
    if (!KdcCoursePackReadCourse(bytes, size, &pack)) return false;
    static uint8_t encoded[KDC_EDITOR_HOLE_BYTES];
    KdcHoleEditor *loaded = calloc(HOLES, sizeof(*loaded));
    bool ok = loaded != NULL;
    for (int i = 0; i < HOLES && ok; ++i) {
        const KdcPackHole *source = &pack.courses[0].holes[i];
        ClearHole(&loaded[i]);
        if (!source->external) continue;
        ok = PackHole(&pack, source, &loaded[i], encoded) != 0;
        if (ok) KdcEditorCenter(&loaded[i]);
    }
    if (ok) ok = AdoptCourse(loaded, pack.name, message, message_size);
    else snprintf(message, message_size, "That course could not be opened");
    free(loaded);
    KdcCoursePackRelease(&pack);
    return ok;
}

bool KdcEditorCourseInstall(const uint8_t *bytes, size_t size, const char *name,
                            char *message, size_t message_size)
{
    const char *leaf = name ? name : "course.ips";
    for (const char *c = leaf; *c; ++c) if (*c == '/' || *c == '\\') leaf = c + 1;
    char error[160] = "";
    size_t length = strlen(leaf);
    if (length < 5 || !SameLeaf(leaf + length - 4, ".ips")) {
        snprintf(message, message_size, "The file's name has to end in .ips");
        return false;
    }
    if (!KdcCoursePackValidateIpsMemory(bytes, size, error, sizeof(error))) {
        snprintf(message, message_size, "%s", error);
        return false;
    }
    if (!AddPack(bytes, size, leaf, false, message, message_size)) return false;
    snprintf(message, message_size, "Added! Find it in Practice and 2P More Courses");
    return true;
}

bool KdcEditorCourseAddHole(const uint8_t *bytes, size_t size, char *message, size_t message_size)
{
    KdcHoleEditor *loaded = calloc(1, sizeof(*loaded));
    const char *error = loaded ? KdcEditorDecodeHole(bytes, size, loaded) : "Not enough memory";
    free(loaded);
    snprintf(message, message_size, "%s", error ? error : "There's no room for another course");
    if (error) return false;
    KdcEditorCourseStart();
    int to = hole;
    for (int i = 0; i < HOLES && KdcEditorCourseHoleState(to) != KDC_HOLE_EMPTY; ++i) to = i;
    if (KdcEditorCourseHoleState(to) == KDC_HOLE_EMPTY) KdcEditorCourseGo(to);
    else if (!KdcEditorCourseNew()) return false;
    if (!KdcEditorCourseImport(bytes, size, NULL, message, message_size)) return false;
    if (!KdcEditorCourseSave()) {
        snprintf(message, message_size, "The hole couldn't be saved. Check the free space");
        return false;
    }
    snprintf(message, message_size, "It is hole %d of %s in the hole editor", hole + 1, KdcEditorCourseName(current));
    return true;
}

size_t KdcEditorCoursePackHole(const KdcCoursePack *pack, unsigned course, unsigned index, uint8_t *bytes)
{
    static KdcHoleEditor target;
    if (!pack || course >= pack->course_count || index >= HOLES || !pack->courses[course].holes[index].external) return 0;
    return PackHole(pack, &pack->courses[course].holes[index], &target, bytes);
}

bool KdcEditorCourseImport(const uint8_t *bytes, size_t size, const char *name,
                           char *message, size_t message_size)
{
    snprintf(message, message_size, "That file isn't a course or a hole");
    if (size >= 4 && !memcmp(bytes, "KDCH", 4)) {
        KdcHoleEditor *loaded = calloc(1, sizeof(*loaded));
        const char *error = loaded ? KdcEditorDecodeHole(bytes, size, loaded) : "Not enough memory";
        if (!error) {
            KdcEditorCenter(loaded);
            KdcEditorStrokeBegin();
            CopyHole(&kdc_editor, loaded);
            ++kdc_editor.revision;
            KdcEditorStrokeEnd();
        }
        snprintf(message, message_size, "%s", error ? error : "Opened the hole here");
        free(loaded);
        return !error;
    }
    if (size >= 4 && !memcmp(bytes, "KDCC", 4)) {
        char title[KDC_COURSE_NAME];
        KdcHoleEditor *loaded = calloc(HOLES, sizeof(*loaded));
        bool ok = false;
        if (!loaded) snprintf(message, message_size, "Not enough memory");
        else if (!DecodeCourse(bytes, size, loaded, title))
            snprintf(message, message_size, "That course file is damaged");
        else ok = AdoptCourse(loaded, title, message, message_size);
        free(loaded);
        return ok;
    }
    if (size >= 5 && !memcmp(bytes, "PATCH", 5)) {
        KdcCoursePack probe;
        if (KdcCoursePackReadCourse(bytes, size, &probe)) {
            KdcCoursePackRelease(&probe);
            return ImportPack(bytes, size, message, message_size);
        }
        /* Another course pack: nothing to edit, but it can be played. */
        return KdcEditorCourseInstall(bytes, size, name, message, message_size);
    }
    return false;
}

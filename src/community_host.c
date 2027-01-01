#include "community_host.h"

#include "community_hub.h"
#include "course_pack.h"
#include "desktop/sdl_compat.h"
#include "editor_course.h"
#include "hole_editor.h"
#include "practice.h"
#include "replay_format.h"
#include "sha256.h"
#include "share_host.h"
#include "window_screens.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static KdcHubConfig config;
static KdcHubCatalog catalog;
static bool config_read, have_catalog;
static char problem[160];
static int chosen, first;
static KdcUiBox row_boxes[8], button_box, up_box, down_box;
static int rows_seen;

/* ---- Downloads ---------------------------------------------------------------------------- */

/* One at a time, on a thread that waits for the system's own curl: it brings the certificates and
 * proxies that the player's other programs use. */
typedef struct {
    int course;                        /* -1: the catalog */
    char url[2][KDC_HUB_URL];
    size_t most[2];
    uint8_t *bytes[2];
    size_t size[2];
    bool failed, no_program;
    SDL_AtomicInt done;
} Job;
static Job *job;
static SDL_Thread *thread;

static bool Fetch(const char *url, size_t most, uint8_t **bytes, size_t *size, bool *no_program)
{
    char limit[24];
    snprintf(limit, sizeof(limit), "%u", (unsigned)most);
    const char *const arguments[] = {
        "curl", "-q", "--fail", "--silent", "--location", "--max-redirs", "3", "--max-time", "60",
        "--connect-timeout", "15", "--proto", strncmp(url, "https:", 6) ? "=http" : "=https", "--proto-redir", "=https",
        "--noproxy", "localhost,127.0.0.1", "--max-filesize", limit, "--user-agent", "kdc-courses/1", "--url", url, NULL};
    const SDL_PropertiesID how = SDL_CreateProperties();
    SDL_SetPointerProperty(how, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)arguments);
    SDL_SetNumberProperty(how, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(how, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_Process *process = SDL_CreateProcessWithProperties(how);
    SDL_DestroyProperties(how);
    if (!process) { *no_program = true; return false; }
    SDL_IOStream *stream = SDL_GetProcessOutput(process);
    uint8_t *all = malloc(most + 1);
    size_t have = 0;
    while (stream && all && have <= most) {
        const size_t got = SDL_ReadIO(stream, all + have, most + 1 - have);
        have += got;
        if (got) continue;
        if (SDL_GetIOStatus(stream) != SDL_IO_STATUS_NOT_READY) break;
        SDL_Delay(5);
    }
    /* A server that does not say its size, or nobody left to read what it sends. */
    if (have > most || !stream || !all) SDL_KillProcess(process, true);
    int code = -1;
    const bool ended = SDL_WaitProcess(process, true, &code);
    SDL_DestroyProcess(process);
    if (ended && !code && all && have && have <= most) {
        *bytes = all;
        *size = have;
        return true;
    }
    free(all);
    return false;
}

static int SDLCALL Work(void *data)
{
    Job *j = data;
    for (int i = 0; i < 2 && !j->failed; ++i)
        if (j->url[i][0] && !Fetch(j->url[i], j->most[i], &j->bytes[i], &j->size[i], &j->no_program)) j->failed = true;
    SDL_SetAtomicInt(&j->done, 1);
    return 0;
}

static void Begin(int course)
{
    if (job || !config.on || !config.url[0]) return;
    job = calloc(1, sizeof(*job));
    if (!job) return;
    job->course = course;
    if (course < 0) {
        snprintf(job->url[0], sizeof(job->url[0]), "%s", config.url);
        job->most[0] = KDC_HUB_CATALOG_BYTES;
    } else {
        const KdcHubCourse *c = &catalog.course[course];
        job->most[0] = KDC_HUB_COURSE_BYTES;
        job->most[1] = KDC_HUB_PROOF_BYTES;
        if (!KdcHubJoin(config.url, c->file, job->url[0], sizeof(job->url[0])) ||
            (c->proof[0] && !KdcHubJoin(config.url, c->proof, job->url[1], sizeof(job->url[1])))) job->failed = true;
    }
    problem[0] = 0;
    thread = job->failed ? NULL : SDL_CreateThread(Work, "community", job);
    if (!thread) { job->failed = true; SDL_SetAtomicInt(&job->done, 1); }
}

/* ---- Files -------------------------------------------------------------------------------- */

static bool Path(const char *id, const char *ending, char *out, size_t size)
{
    const int wrote = snprintf(out, size, "%s/community%s%s%s", KdcCoursePacksDropinDir(), *id ? "/" : "", id, ending);
    return wrote > 0 && (size_t)wrote < size;
}
static bool Installed(const char *id)
{
    char path[1100];
    FILE *file = Path(id, ".ips", path, sizeof(path)) ? fopen(path, "rb") : NULL;
    if (file) fclose(file);
    return file != NULL;
}

static bool SameHash(const uint8_t *bytes, size_t size, const uint8_t want[32])
{
    uint8_t is[32];
    sha256_compute(bytes, size, is);
    return !memcmp(is, want, sizeof(is));
}

/* The course as it came, and the patch of it that the game plays, built here from the player's
 * own ROM. */
static bool Install(const KdcHubCourse *c, const Job *j)
{
    char folder[1100], path[1100], error[160] = "";
    uint8_t *ips = NULL;
    size_t ips_size = 0, rom_size;
    const uint8_t *rom = KdcShareRom(&rom_size);
    if (!SameHash(j->bytes[0], j->size[0], c->sha256) || (c->proof[0] && !SameHash(j->bytes[1], j->size[1], c->proof_sha256))) {
        snprintf(problem, sizeof(problem), "What the server sent is not what the catalog promised");
        return false;
    }
    if (!KdcEditorCourseBuild(j->bytes[0], j->size[0], rom, rom_size, &ips, &ips_size, problem, sizeof(problem))) return false;
    bool ok = SDL_CreateDirectory(KdcCoursePacksDropinDir()) && Path("", "", folder, sizeof(folder)) && SDL_CreateDirectory(folder);
    ok = ok && Path(c->id, ".kdccourse", path, sizeof(path)) && KdcEditorWriteFile(path, j->bytes[0], j->size[0]);
    ok = ok && Path(c->id, ".ips", path, sizeof(path)) && KdcEditorWriteFile(path, ips, ips_size);
    free(ips);
    if (!ok) { snprintf(problem, sizeof(problem), "The course couldn't be saved. Check the free space"); return false; }
    if (!KdcCoursePackLoadIpsFile(path, error, sizeof(error))) {
        (void)remove(path);
        if (Path(c->id, ".kdccourse", path, sizeof(path))) (void)remove(path);
        snprintf(problem, sizeof(problem), "%.150s", error);
        return false;
    }
    if (c->proof[0]) {                 /* beside the patch it is the proof of the pack */
        KdcReplayData replay;
        ok = Path(c->id, ".kdcreplay", path, sizeof(path)) && KdcEditorWriteFile(path, j->bytes[1], j->size[1]);
        if (ok && KdcReplayLoadFile(path, &replay, error, sizeof(error)) == KDC_REPLAY_OK) KdcReplayDataFree(&replay);
        else {
            (void)remove(path);
            fprintf(stderr, "Community courses: the proof of %s could not be used\n", c->id);
        }
    }
    char configured[KDC_PACK_PATH_MAX];
    KdcCoursePackReadConfig(NULL, configured, sizeof(configured));
    (void)KdcCoursePackWriteConfig(true, configured);
    KdcCoursePacksSetEnabled(true);
    return true;
}

void KdcCommunityPoll(void)
{
    if (!job || !SDL_GetAtomicInt(&job->done)) return;
    if (thread) SDL_WaitThread(thread, NULL);
    thread = NULL;
    Job *j = job;
    job = NULL;
    if (j->no_program) snprintf(problem, sizeof(problem), "This needs the program curl, which was not found");
    else if (j->failed) snprintf(problem, sizeof(problem), "The server could not be reached");
    else if (j->course < 0) {
        have_catalog = KdcHubParse((const char *)j->bytes[0], j->size[0], &catalog);
        chosen = first = 0;
        if (!have_catalog) snprintf(problem, sizeof(problem), "That address has no course catalog");
        fprintf(stderr, "Community: %d courses, %d refused\n", catalog.count, catalog.refused);
    } else if (kdc_editor_playing || KdcCoursePackHasActive())
        snprintf(problem, sizeof(problem), "Finish this hole first, then download the course again");
    else if (Install(&catalog.course[j->course], j)) {
        KdcToast(KDC_TOAST_GOOD, "%s is in Practice and 2P More Courses", catalog.course[j->course].title);
        fprintf(stderr, "Community: installed %s\n", catalog.course[j->course].id);
    }
    if (problem[0]) fprintf(stderr, "Community: %s\n", problem);
    for (int i = 0; i < 2; ++i) free(j->bytes[i]);
    free(j);
}

/* ---- Settings ----------------------------------------------------------------------------- */

static void ReadConfig(void)
{
    static char text[4096];
    char path[1024];
    if (config_read) return;
    config_read = true;
    FILE *file = KdcEditorStoragePath("community.ini", path, sizeof(path)) ? fopen(path, "rb") : NULL;
    if (!file) return;
    text[fread(text, 1, sizeof(text) - 1, file)] = 0;
    fclose(file);
    KdcHubConfigParse(text, &config);
}

static void WriteConfig(void)
{
    char text[KDC_HUB_URL + 200], path[1024];
    const int length = snprintf(text, sizeof(text), "# docs/community-courses.md\nEnableCommunityHub = %d\nCatalogUrl = %s\n", config.on, config.url);
    if (!KdcEditorStoragePath("community.ini", path, sizeof(path)) || !KdcEditorWriteFile(path, text, (size_t)length))
        KdcToast(KDC_TOAST_WARNING, "That couldn't be saved. Check the free space");
}

/* ---- The screen --------------------------------------------------------------------------- */

const char *KdcCommunityWhyNot(void) { return KdcPracticeOnTitle() ? NULL : "From the title menu"; }

static void Open(void)
{
    ReadConfig();
    rows_seen = 0;
    button_box = up_box = down_box = (KdcUiBox){0, 0, 0, 0};
    if (!have_catalog) Begin(-1);
}

static void PasteAddress(void)
{
    char text[KDC_HUB_URL + 8];
    KdcSharePasteText(text, sizeof(text));
    char *from = text;
    while (*from == ' ' || *from == '\n') ++from;
    from[strcspn(from, " \r\n")] = 0;
    if (!KdcHubUrlAllowed(from)) { snprintf(problem, sizeof(problem), "Copy the https address of a catalog first"); return; }
    snprintf(config.url, sizeof(config.url), "%.511s", from);
    have_catalog = false;
    WriteConfig();
    Begin(-1);
}

static void Main(void)
{
    if (!config.on) {
        config.on = true;
        problem[0] = 0;
        WriteConfig();
        Begin(-1);
    } else if (!config.url[0]) PasteAddress();
    else if (!have_catalog) Begin(-1);
    else if (chosen < catalog.count) Begin(chosen);
}

static void Tick(const KdcUiInput *in)
{
    KdcCommunityPoll();
    const uint32_t pressed = in->pressed[0] | in->pressed[1];
    if (pressed & (KDC_UI_BACK | KDC_UI_MENU)) { KdcScreenClose(); return; }
    const int count = config.on && have_catalog ? catalog.count : 0;
    int step = !!(pressed & KDC_UI_DOWN) - !!(pressed & KDC_UI_UP);
    if (in->wheel) step = in->wheel < 0 ? 1 : -1;
    if (count) chosen = (chosen + step + count) % count;
    if (in->click)
        for (int i = 0; i < rows_seen; ++i) if (KdcUiInside(row_boxes[i], in->x, in->y)) chosen = first + i;
    if (chosen < first) first = chosen;
    if (chosen >= first + 8) first = chosen - 7;
    if ((pressed & KDC_UI_CONFIRM) || (in->click && KdcUiInside(button_box, in->x, in->y))) Main();
    else if ((pressed & KDC_UI_EXTRA) && config.on && !job) PasteAddress();
    else if ((pressed & KDC_UI_OTHER) && config.on && !job) {
        config.on = have_catalog = false;
        problem[0] = 0;
        WriteConfig();
    }
}

typedef struct { char title[40], author[32], level[16]; bool chosen, installed; } RowPicture;
static void PaintRow(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const RowPicture *r = context;
    if (r->chosen) KdcCanvasRect(c, b.x, b.y, b.w, b.h, 11 * u, 0x44ff7fa8u, 0x2cff7fa8u);
    KdcUiLabel(c, (KdcUiBox){b.x + 14 * u, b.y + 3 * u, b.w - 110 * u, 26 * u}, 18 * u, KDC_UI_LEFT, KDC_UI_INK, r->title);
    KdcUiLabel(c, (KdcUiBox){b.x + 14 * u, b.y + 26 * u, b.w - 110 * u, 20 * u}, 13 * u, KDC_UI_LEFT, KDC_UI_INK_DIM, r->author);
    KdcUiLabel(c, (KdcUiBox){b.x + b.w - 96 * u, b.y, 84 * u, b.h}, 14 * u, KDC_UI_RIGHT,
               r->installed ? KDC_UI_GREEN : KDC_UI_INK_SOFT, r->installed ? "Installed" : r->level);
}

/* The hole as the game's cameras see it, from the south-west corner up. */
typedef struct { const KdcHubCourse *course; uint32_t stamp; } HolePicture;
static void PaintHole(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const KdcHubCourse *h = ((const HolePicture *)context)->course;
    (void)u;
    const float across = (float)(h->wide + h->high), size = fminf(b.w / (across + 1), b.h * 2 / (across + 4));
    const float ox = b.x + b.w / 2 + (float)(h->high - h->wide) * size / 2, oy = b.y + b.h / 2 - across * size / 4 + 2 * size;
    for (int y = 0; y < h->high; ++y)
        for (int x = 0; x < h->wide; ++x) {
            const uint8_t v = h->cell[y][x];
            if (!v) continue;
            const int z = (v & 0x3f) - 1;
            const float px = ox + (float)(x - y) * size, py = oy + (float)(x + y) * size / 2 - (float)z * size * 0.4f, s = size / 2;
            const uint32_t top = KdcCanvasMix((x + y) & 1 ? 0xff4f6fd0u : 0xfff0e8d0u, 0xffffffffu, (float)z * 0.04f);
            const float deep = size * (0.35f + (float)z * 0.4f);
            for (float d = deep; d > 0; d -= s * 0.8f) {
                KdcCanvasTriangle(c, px - size, py + d, px + size, py + d, px, py + s + d, 0xff8c6a58u);
            }
            KdcCanvasTriangle(c, px - size, py, px, py - s, px + size, py, top);
            KdcCanvasTriangle(c, px - size, py, px, py + s, px + size, py, top);
            if (v & KDC_HUB_FOE) KdcCanvasEllipse(c, px, py - s * 0.6f, s * 0.8f, s * 0.8f, 0, 0xffffb03cu, 0xffe8702cu);
            if (v & KDC_HUB_TEE) KdcCanvasEllipse(c, px, py - s * 0.6f, s * 0.9f, s * 0.9f, 0, 0xffffa8c8u, 0xffff6f9cu);
        }
}

typedef struct { char text[40]; bool busy; } Button;
static void PaintButton(KdcCanvas *c, KdcUiBox b, float u, const void *context)
{
    const Button *k = context;
    KdcCanvasRect(c, b.x, b.y, b.w, b.h, 12 * u, k->busy ? 0x24ffffffu : KDC_UI_PINK, k->busy ? 0x24ffffffu : 0xffe85f8eu);
    KdcUiLabel(c, b, 19 * u, KDC_UI_CENTER, k->busy ? KDC_UI_INK_SOFT : 0xff2c1030u, k->text);
}

static void Lines(const KdcUi *ui, KdcUiBox b, const char *const *text, int count)
{
    for (int i = 0; i < count; ++i)
        KdcUiText(ui, (KdcUiBox){b.x, b.y + (float)i * 30 * ui->unit, b.w, 28 * ui->unit}, 18 * ui->unit, KDC_UI_LEFT, KDC_UI_INK_SOFT, text[i]);
}

static void Draw(const KdcUi *ui)
{
    const float u = ui->unit, w = fminf(980 * u, ui->safe.w - 40 * u), h = 560 * u;
    const KdcUiBox b = {ui->safe.x + (ui->safe.w - w) / 2, ui->safe.y + (ui->safe.h - h) / 2, w, h};
    const float x = b.x + 30 * u;
    const bool list = config.on && have_catalog;
    char text[200];
    Button k;
    memset(&k, 0, sizeof(k));
    KdcUiPanel(ui, b, 22 * u, KDC_UI_GLASS | 0xf4000000u, KDC_UI_GLASS_2 | 0xf4000000u, KDC_UI_EDGE);
    KdcUiText(ui, (KdcUiBox){x, b.y + 18 * u, w * 0.6f, 44 * u}, 30 * u, KDC_UI_LEFT, KDC_UI_YELLOW, "Community courses");
    if (list && catalog.name[0])
        KdcUiText(ui, (KdcUiBox){x + w * 0.5f, b.y + 22 * u, w * 0.5f - 60 * u, 36 * u}, 17 * u, KDC_UI_RIGHT, KDC_UI_INK_SOFT, catalog.name);
    rows_seen = 0;
    if (!config.on) {
        static const char *const about[] = {
            "Courses that players made, from a list on the internet.",
            "This is off, and the game contacts nobody.",
            "On, it asks the server of the list you choose, and only here.",
            "That server sees your address, as with any web page. Nothing else is sent."};
        Lines(ui, (KdcUiBox){x, b.y + 100 * u, w - 60 * u, 0}, about, 4);
        snprintf(k.text, sizeof(k.text), "Turn it on");
        button_box = (KdcUiBox){x, b.y + 260 * u, 260 * u, 56 * u};
    } else if (!list) {
        static const char *const about[] = {
            "Copy the address of a catalog in your browser, then paste it here.",
            "Only add lists from people you trust."};
        if (!config.url[0]) Lines(ui, (KdcUiBox){x, b.y + 100 * u, w - 60 * u, 0}, about, 2);
        else KdcUiText(ui, (KdcUiBox){x, b.y + 100 * u, w - 60 * u, 28 * u}, 17 * u, KDC_UI_LEFT, KDC_UI_INK_SOFT, config.url);
        snprintf(k.text, sizeof(k.text), job ? "Loading..." : config.url[0] ? "Try again" : "Paste the address");
        k.busy = job != NULL;
        button_box = (KdcUiBox){x, b.y + 200 * u, 260 * u, 56 * u};
    } else {
        const float half = w * 0.5f - 40 * u;
        for (; rows_seen < 8 && first + rows_seen < catalog.count; ++rows_seen) {
            const KdcHubCourse *c = &catalog.course[first + rows_seen];
            RowPicture r;
            memset(&r, 0, sizeof(r));
            snprintf(r.title, sizeof(r.title), "%s", c->title);
            snprintf(r.author, sizeof(r.author), "%s", c->author);
            snprintf(r.level, sizeof(r.level), "%s", c->level);
            r.chosen = first + rows_seen == chosen;
            r.installed = Installed(c->id);
            row_boxes[rows_seen] = (KdcUiBox){x - 8 * u, b.y + (76 + (float)rows_seen * 50) * u, half, 48 * u};
            KdcUiAdd(ui, row_boxes[rows_seen], PaintRow, &r, sizeof(r));
        }
        const float rx = b.x + w * 0.5f + 10 * u, rw = w * 0.5f - 40 * u;
        if (catalog.count) {
            const KdcHubCourse *c = &catalog.course[chosen];
            if (c->wide) {
                HolePicture p;
                memset(&p, 0, sizeof(p));
                p.course = c;
                p.stamp = c->sha256[0] | (uint32_t)c->sha256[1] << 8 | (uint32_t)c->sha256[2] << 16;
                KdcUiAdd(ui, (KdcUiBox){rx, b.y + 80 * u, rw, 220 * u}, PaintHole, &p, sizeof(p));
            }
            KdcUiText(ui, (KdcUiBox){rx, b.y + 312 * u, rw, 34 * u}, 24 * u, KDC_UI_LEFT, KDC_UI_INK, c->title);
            snprintf(text, sizeof(text), "%s%s", c->author[0] ? "by " : "", c->author);
            KdcUiText(ui, (KdcUiBox){rx, b.y + 346 * u, rw, 26 * u}, 17 * u, KDC_UI_LEFT, KDC_UI_INK_SOFT, text);
            text[0] = 0;
            if (c->shots) snprintf(text, sizeof(text), "Can be done in %d shots%s", c->shots, c->proof[0] ? ", with a proof replay" : "");
            else if (c->proof[0]) snprintf(text, sizeof(text), "With a proof replay");
            KdcUiText(ui, (KdcUiBox){rx, b.y + 372 * u, rw, 26 * u}, 16 * u, KDC_UI_LEFT, KDC_UI_INK_SOFT, text);
            snprintf(k.text, sizeof(k.text), job ? "Downloading..." : Installed(c->id) ? "Download again" : "Download");
            k.busy = job != NULL;
            button_box = (KdcUiBox){rx, b.y + 412 * u, rw, 56 * u};
        } else {
            KdcUiText(ui, (KdcUiBox){x, b.y + 100 * u, half, 28 * u}, 18 * u, KDC_UI_LEFT, KDC_UI_INK_SOFT, "This list has no courses");
            button_box = (KdcUiBox){0, 0, 0, 0};
        }
    }
    if (k.text[0]) KdcUiAdd(ui, button_box, PaintButton, &k, sizeof(k));
    if (problem[0])
        KdcUiText(ui, (KdcUiBox){x, b.y + h - 88 * u, w - 60 * u, 28 * u}, 17 * u, KDC_UI_LEFT, KDC_UI_RED, problem);
    const KdcHint off[] = {{KDC_GLYPH_CONFIRM, "Turn on"}, {KDC_GLYPH_BACK, "Back"}, {0, NULL}};
    const KdcHint on[] = {{KDC_GLYPH_BACK, "Back"}, {KDC_GLYPH_EXTRA, "Paste address"}, {KDC_GLYPH_OTHER, "Turn off"}, {0, NULL}};
    KdcUiHints(ui, (KdcUiBox){x, b.y + h - 46 * u, w - 60 * u, 30 * u}, 23 * u, config.on ? on : off);
}

static const KdcScreen kCommunityScreen = {.open = Open, .tick = Tick, .draw = Draw};
void KdcCommunityOpen(void) { KdcScreenOpen(&kCommunityScreen); }

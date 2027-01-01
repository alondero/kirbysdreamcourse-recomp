#include "share_host.h"

#include "course_pack.h"
#include "course_share_code.h"
#include "desktop/sdl_compat.h"
#include "editor_course.h"
#include "hole_editor.h"
#include "netplay.h"
#include "practice.h"
#include "regional_scenes.h"
#include "replay.h"
#include "snes/cart.h"
#include "snes/snes.h"
#include "window_screens.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern Snes *g_snes;
enum { FILE_MOST = 8 * 1024 * 1024 };

static uint8_t *ReadAll(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    uint8_t *bytes = file ? malloc(FILE_MOST + 1) : NULL;
    *size = bytes ? fread(bytes, 1, FILE_MOST + 1, file) : 0;
    const bool ok = bytes && !ferror(file) && *size <= FILE_MOST;
    if (file) fclose(file);
    if (ok) return bytes;
    free(bytes);
    return NULL;
}

int KdcShareParseArgs(int *argc, char **argv)
{
    static uint8_t hole[KDC_SHARE_HOLE_BYTES];
    static char code[KDC_SHARE_CODE_CHARS];
    if (*argc < 2) return 0;
    if (!strcmp(argv[1], "--share-encode")) {
        size_t size = 0;
        uint8_t *bytes = *argc == 3 ? ReadAll(argv[2], &size) : NULL;
        const size_t letters = bytes ? KdcShareEncode(bytes, size, code, sizeof(code)) : 0;
        free(bytes);
        if (letters) { puts(code); return 1; }
        fputs(*argc == 3 ? "That is not a .kdchole file.\n" : "Usage: --share-encode HOLE.kdchole\n", stderr);
        return -1;
    }
    if (!strcmp(argv[1], "--share-decode")) {
        size_t size = 0;
        if (*argc != 4) { fputs("Usage: --share-decode CODE HOLE.kdchole\n", stderr); return -1; }
        const KdcShareResult result = KdcShareDecode(argv[2], strlen(argv[2]), hole, &size);
        if (result != KDC_SHARE_OK) { fprintf(stderr, "%s.\n", KdcShareProblem(result)); return -1; }
        FILE *file = fopen(argv[3], "wbx");         /* never over another file */
        if (!file && errno == EEXIST) { fprintf(stderr, "%s exists already.\n", argv[3]); return -1; }
        bool ok = file && fwrite(hole, 1, size, file) == size;
        if (file && fclose(file)) ok = false;
        if (ok) return 1;
        if (file) (void)remove(argv[3]);
        fprintf(stderr, "Could not write %s.\n", argv[3]);
        return -1;
    }
    return 0;
}

const unsigned char *KdcShareRom(size_t *size)
{
    *size = g_snes && g_snes->cart && g_snes->cart->rom ? g_snes->cart->romImageSize : 0;
    return *size ? g_snes->cart->rom : NULL;
}

bool KdcShareCopyText(const char *text) { return SDL_SetClipboardText(text); }

size_t KdcSharePasteText(char *text, size_t size)
{
    text[0] = 0;
    char *found = SDL_HasClipboardText() ? SDL_GetClipboardText() : NULL;
    if (found) snprintf(text, size, "%s", found);
    SDL_free(found);
    return strlen(text);
}

static void CopyChosen(const KdcPracticeView *view)
{
    static uint8_t hole[KDC_EDITOR_HOLE_BYTES];
    static char code[KDC_SHARE_CODE_CHARS];
    const KdcCoursePack *pack = NULL;
    unsigned course = 0;
    if (view->screen == 3) {
        pack = KdcCoursePackGet((unsigned)view->pack);
        course = (unsigned)view->pack_course;
    } else if (view->mode >= 4) {
        unsigned skip = (unsigned)(view->mode - 4) / 2;
        for (unsigned i = 0; i < KdcCoursePackCount(); ++i) {
            const KdcCoursePack *p = KdcCoursePackGet(i);
            if (p && p->external && !skip--) { pack = p; break; }
        }
        course = (unsigned)view->course;
    }
    if (!pack || !pack->external) {
        KdcToast(KDC_TOAST_INFO, "Only holes made in the hole editor have a share code");
        return;
    }
    const size_t size = KdcEditorCoursePackHole(pack, course, (unsigned)view->hole, hole);
    const size_t letters = size ? KdcShareEncode(hole, size, code, sizeof(code)) : 0;
    if (!letters) KdcToast(KDC_TOAST_INFO, "That hole was not made in the hole editor");
    else if (KdcShareCopyText(code)) KdcToast(KDC_TOAST_GOOD, "Copied hole %d as a code of %u letters", view->hole + 1, (unsigned)letters);
    else KdcToast(KDC_TOAST_WARNING, "The code couldn't be copied");
}

static bool PasteHole(void)
{
    static uint8_t hole[KDC_SHARE_HOLE_BYTES];
    static char text[KDC_SHARE_CODE_CHARS + 4096];
    char message[200];
    size_t size;
    const KdcShareResult result = KdcShareDecode(text, KdcSharePasteText(text, sizeof(text)), hole, &size);
    if (result != KDC_SHARE_OK) { KdcToast(KDC_TOAST_WARNING, "%s", KdcShareProblem(result)); return false; }
    const bool ok = KdcEditorCourseAddHole(hole, size, message, sizeof(message));
    KdcToast(ok ? KDC_TOAST_GOOD : KDC_TOAST_WARNING, "%s%s", ok ? "Pasted! " : "", message);
    return ok;
}

void KdcShareInitialize(void) { KdcPracticeSetSharing(CopyChosen, PasteHole); }

void KdcShareFile(const char *path)
{
    char message[200] = "That file isn't a hole, a course or a replay";
    if (!KdcUseUsEnhancements()) return;
    if (KdcNetplayGated()) { KdcToast(KDC_TOAST_WARNING, "Not during an online match"); return; }
    size_t size;
    uint8_t *bytes = ReadAll(path, &size);
    if (!bytes) { KdcToast(KDC_TOAST_WARNING, "That file couldn't be opened"); return; }
    const char *leaf = path;
    for (const char *c = path; *c; ++c) if (*c == '/' || *c == '\\') leaf = c + 1;
    const bool replay = size >= 4 && !memcmp(bytes, "KDCR", 4);
    bool ok = false;
    if (replay) ok = KdcReplayImportFile(path, message, sizeof(message));
    else if (kdc_editor_playing || KdcReplayIsPlaying() || KdcCoursePackHasActive())
        snprintf(message, sizeof(message), "Finish this hole first, then drop the file again");
    else if (size >= 4 && !memcmp(bytes, "KDCH", 4)) ok = KdcEditorCourseAddHole(bytes, size, message, sizeof(message));
    else if (size >= 5 && !memcmp(bytes, "PATCH", 5)) ok = KdcEditorCourseInstall(bytes, size, leaf, message, sizeof(message));
    else if (size >= 4 && !memcmp(bytes, "KDCC", 4)) {
        KdcEditorCourseStart();
        ok = KdcEditorCourseImport(bytes, size, leaf, message, sizeof(message));
        if (ok) snprintf(message, sizeof(message), "Added %s to the hole editor", KdcEditorCourseName(KdcEditorCourseCurrent()));
    }
    free(bytes);
    KdcToast(ok ? KDC_TOAST_GOOD : KDC_TOAST_WARNING, "%s", message);
    fprintf(stderr, "Dropped file: %s\n", message);
}

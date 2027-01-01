/* See netplay_courses.h. */
#include "netplay_courses.h"

#include "course_pack.h"
#include "editor_course.h"
#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SOLO_COURSES = 8 };

typedef struct { int number; char name[KDC_COURSE_NAME]; } Saved;
static Saved saved[KDC_COURSE_LIBRARY];
static int saved_count = -1;

_Static_assert((int)KDC_SETUP_NAME >= (int)KDC_PACK_MAX_NAME && (int)KDC_SETUP_NAME > (int)KDC_COURSE_NAME,
               "names fit an offer");

void KdcNetplayCoursesRefresh(void)
{
    KdcCoursePacksEnsureLoaded();
    saved_count = 0;
    for (int number = 1; number < KDC_COURSE_FILE_NUMBERS && saved_count < KDC_COURSE_LIBRARY; ++number) {
        uint8_t *bytes = NULL;
        size_t size = 0;
        if (!KdcEditorCourseReadSaved(number, &bytes, &size, saved[saved_count].name)) continue;
        free(bytes);
        saved[saved_count++].number = number;
    }
}

int KdcNetplayCourseCount(void)
{
    if (saved_count < 0) KdcNetplayCoursesRefresh();
    int count = 2 * SOLO_COURSES + saved_count;
    for (unsigned i = 0; i < KdcCoursePackCount(); ++i)
        if (KdcCoursePackGet(i)->external) count += (int)KdcCoursePackGet(i)->course_count;
    return count;
}

static void HashText(const uint8_t hash[32], char text[65])
{
    for (int i = 0; i < 32; ++i) snprintf(text + 2 * i, 3, "%02x", hash[i]);
}

bool KdcNetplayCourseGet(int index, char value[KDC_NETPLAY_COURSE_TEXT], char *label, size_t label_size)
{
    if (index < 0 || index >= KdcNetplayCourseCount()) return false;
    if (index < 2 * SOLO_COURSES) {
        const bool extra = index >= SOLO_COURSES;
        const int course = index % SOLO_COURSES + 1;
        snprintf(value, KDC_NETPLAY_COURSE_TEXT, "%s:%d", extra ? "extra" : "solo", course);
        snprintf(label, label_size, "%s, course %d", extra ? "Extra solo game" : "Solo game", course);
        return true;
    }
    index -= 2 * SOLO_COURSES;
    if (index < saved_count) {
        snprintf(value, KDC_NETPLAY_COURSE_TEXT, "file:%d", saved[index].number);
        snprintf(label, label_size, "Yours: %s", saved[index].name);
        return true;
    }
    index -= saved_count;
    for (unsigned i = 0; i < KdcCoursePackCount(); ++i) {
        const KdcCoursePack *pack = KdcCoursePackGet(i);
        if (!pack->external) continue;
        if (index >= (int)pack->course_count) { index -= (int)pack->course_count; continue; }
        char hash[65];
        HashText(pack->content_sha256, hash);
        snprintf(value, KDC_NETPLAY_COURSE_TEXT, "pack:%s:%d", hash, index + 1);
        /* An editor course is its pack's only one. */
        if (pack->course_count == 1) snprintf(label, label_size, "Pack: %s", pack->name);
        else snprintf(label, label_size, "Pack: %s, %d %s", pack->name, index + 1, pack->courses[index].name);
        return true;
    }
    return false;
}

static bool Number(const char *text, int least, int most, int *out)
{
    char *rest;
    const long number = strtol(text, &rest, 10);
    if (rest == text || *rest || number < least || number > most) return false;
    *out = (int)number;
    return true;
}

static bool ParseHash(const char *text, uint8_t hash[32])
{
    for (int i = 0; i < 64; ++i) {
        const char *digits = "0123456789abcdef", *digit = text[i] ? strchr(digits, text[i]) : NULL;
        if (!digit) return false;
        const unsigned value = (unsigned)(digit - digits);
        hash[i / 2] = (uint8_t)(i % 2 ? hash[i / 2] | value : value << 4);
    }
    return true;
}

bool KdcNetplayCourseOffer(const char *value, KdcCourseOffer *offer, uint8_t **file,
                           char *message, size_t message_size)
{
    int number;
    memset(offer, 0, sizeof(*offer));
    *file = NULL;
    snprintf(offer->name, sizeof(offer->name), "2P courses");
    if (!*value) return true;
    snprintf(offer->name, sizeof(offer->name), "unknown");
    const bool extra = !strncmp(value, "extra:", 6);
    if (extra || !strncmp(value, "solo:", 5)) {
        if (Number(value + (extra ? 6 : 5), 1, SOLO_COURSES, &number)) {
            offer->kind = KDC_COURSE_SOLO;
            offer->extra = extra;
            offer->course = (uint8_t)(number - 1);
            snprintf(offer->name, sizeof(offer->name), "%s course %d", extra ? "Extra solo" : "Solo", number);
            return true;
        }
    } else if (!strncmp(value, "pack:", 5)) {
        if (ParseHash(value + 5, offer->sha256) && value[69] == ':' && Number(value + 70, 1, 255, &number)) {
            KdcCoursePacksEnsureLoaded();
            const int index = KdcCoursePackFindByHash(offer->sha256);
            const KdcCoursePack *pack = index < 0 ? NULL : KdcCoursePackGet((unsigned)index);
            if (pack && (unsigned)number <= pack->course_count) {
                offer->kind = KDC_COURSE_PACK;
                offer->course = (uint8_t)(number - 1);
                snprintf(offer->name, sizeof(offer->name), "%s", pack->name);
                return true;
            }
            snprintf(message, message_size, "That course pack is no longer in your game");
            return false;
        }
    } else if (!strncmp(value, "file:", 5) && Number(value + 5, 1, KDC_COURSE_FILE_NUMBERS - 1, &number)) {
        char name[KDC_COURSE_NAME];
        size_t size = 0;
        if (!KdcEditorCourseReadSaved(number, file, &size, name)) {
            snprintf(message, message_size, "That course is no longer in your editor");
            return false;
        }
        snprintf(offer->name, sizeof(offer->name), "%s", name);
        if (KdcEditorCourseBuild(*file, size, NULL, 0, NULL, NULL, message, message_size)) {
            offer->kind = KDC_COURSE_FILE;
            offer->size = (uint32_t)size;
            sha256_compute(*file, size, offer->sha256);
            return true;
        }
        free(*file);
        *file = NULL;
        return false;
    }
    snprintf(message, message_size, "The netplay course in the settings is not one");
    return false;
}

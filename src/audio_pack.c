/* pack.json and the files it names. See audio_pack.h; the player is audio_music.c. */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "audio_pack.h"
#include "audio_decoder.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#else
#include <dirent.h>
#endif

enum { PACK_TEXT_MAX = 256 * 1024, JSON_NODES = 1024, JSON_DEPTH = 8 };

/* A song goes on until the next one starts, except for these fanfares: without loop points
 * a file for one of them plays once. */
static const struct { const char *name; bool once; } kSongs[KDC_SONGS] = {
    [0x7f - KDC_SONG_FIRST] = {"new-medal", true},
    [0x80 - KDC_SONG_FIRST] = {"ending", true},
    [0x81 - KDC_SONG_FIRST] = {"short-81", true},
    [0x82 - KDC_SONG_FIRST] = {"title", false},
    [0x83 - KDC_SONG_FIRST] = {"records", false},
    [0x84 - KDC_SONG_FIRST] = {"course-84", false},
    [0x85 - KDC_SONG_FIRST] = {"course-85", false},
    [0x86 - KDC_SONG_FIRST] = {"course-86", false},
    [0x87 - KDC_SONG_FIRST] = {"course-87", false},
    [0x88 - KDC_SONG_FIRST] = {"course-88", false},
    [0x89 - KDC_SONG_FIRST] = {"course-89", false},
    [0x8a - KDC_SONG_FIRST] = {"course-8a", false},
    [0x8b - KDC_SONG_FIRST] = {"last-hole", false},
    [0x8c - KDC_SONG_FIRST] = {"course-8c", false},
    [0x8d - KDC_SONG_FIRST] = {"award-dance", true},
    [0x8e - KDC_SONG_FIRST] = {"continue", false},
    [0x8f - KDC_SONG_FIRST] = {"ball-lost", true},
    [0x90 - KDC_SONG_FIRST] = {"ball-fell", true},
    [0x91 - KDC_SONG_FIRST] = {"course-end", false},
    [0x92 - KDC_SONG_FIRST] = {"match-select", false},
    [0x93 - KDC_SONG_FIRST] = {"course-intro", false},
    [0x94 - KDC_SONG_FIRST] = {"menu", false},
    [0x95 - KDC_SONG_FIRST] = {"course-map", false},
    [0x96 - KDC_SONG_FIRST] = {"score-card", false},
    [0x97 - KDC_SONG_FIRST] = {"ball-in-cup", true},
    [0x98 - KDC_SONG_FIRST] = {"hole-in-one", true},
    [0x99 - KDC_SONG_FIRST] = {"lesson", false},
    [0x9a - KDC_SONG_FIRST] = {"battle", false},
    [0x9b - KDC_SONG_FIRST] = {"battle-near", false},
    [0x9c - KDC_SONG_FIRST] = {"battle-start", false},
    [0x9d - KDC_SONG_FIRST] = {"battle-won", true},
    [0x9e - KDC_SONG_FIRST] = {"game-over", false},
};

const char *KdcSongName(unsigned song)
{
    return song >= KDC_SONG_FIRST && song <= KDC_SONG_LAST ? kSongs[song - KDC_SONG_FIRST].name : NULL;
}

unsigned KdcSongFromName(const char *name)
{
    for (unsigned i = 0; i < KDC_SONGS; ++i)
        if (!strcmp(kSongs[i].name, name)) return KDC_SONG_FIRST + i;
    if (!strncmp(name, "0x", 2) && strlen(name) == 4) {
        char *rest;
        const unsigned long song = strtoul(name + 2, &rest, 16);
        if (!*rest && song >= KDC_SONG_FIRST && song <= KDC_SONG_LAST) return (unsigned)song;
    }
    return 0;
}

static bool Say(char *error, size_t size, const char *format, ...)
{
    if (error && size) {
        va_list values;
        va_start(values, format);
        vsnprintf(error, size, format, values);
        va_end(values);
    }
    return false;
}

/* ---- JSON ---------------------------------------------------------------------------- */

typedef enum { J_NULL, J_FALSE, J_TRUE, J_NUMBER, J_STRING, J_ARRAY, J_OBJECT } JsonKind;
typedef struct Json {
    JsonKind kind;
    const char *key, *text;         /* ended by a zero, in the reader's own copy */
    double number;
    struct Json *child, *next;
} Json;

typedef struct {
    char *at, *end;
    Json nodes[JSON_NODES];
    unsigned used;
} Reader;

static void Space(Reader *r)
{
    while (r->at < r->end && (*r->at == ' ' || *r->at == '\t' || *r->at == '\n' || *r->at == '\r')) ++r->at;
}

static int Hex4(const char *text)
{
    int value = 0;
    for (int i = 0; i < 4; ++i) {
        const char c = text[i];
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 :
                          c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0) return -1;
        value = value * 16 + digit;
    }
    return value;
}

/* Undoes the escapes in place: the result is never longer. */
static const char *String(Reader *r)
{
    if (r->at >= r->end || *r->at != '"') return NULL;
    char *out = ++r->at;
    const char *const text = out;
    while (r->at < r->end && *r->at != '"') {
        unsigned char c = (unsigned char)*r->at++;
        if (c < 0x20) return NULL;
        if (c != '\\') { *out++ = (char)c; continue; }
        if (r->at >= r->end) return NULL;
        c = (unsigned char)*r->at++;
        static const char kFrom[] = "\"\\/bfnrt", kTo[] = "\"\\/\b\f\n\r\t";
        const char *simple = c ? strchr(kFrom, c) : NULL;
        if (simple) { *out++ = kTo[simple - kFrom]; continue; }
        if (c != 'u' || r->end - r->at < 4) return NULL;
        long code = Hex4(r->at);
        r->at += 4;
        if (code >= 0xd800 && code < 0xdc00 && r->end - r->at >= 6 && r->at[0] == '\\' && r->at[1] == 'u') {
            const int low = Hex4(r->at + 2);
            if (low < 0xdc00 || low > 0xdfff) return NULL;
            code = 0x10000 + ((code - 0xd800) << 10) + (low - 0xdc00);
            r->at += 6;
        }
        if (code <= 0 || (code >= 0xd800 && code < 0xe000)) return NULL;
        if (code < 0x80) *out++ = (char)code;
        else if (code < 0x800) { *out++ = (char)(0xc0 | code >> 6); *out++ = (char)(0x80 | (code & 63)); }
        else if (code < 0x10000) {
            *out++ = (char)(0xe0 | code >> 12);
            *out++ = (char)(0x80 | (code >> 6 & 63));
            *out++ = (char)(0x80 | (code & 63));
        } else {
            *out++ = (char)(0xf0 | code >> 18);
            *out++ = (char)(0x80 | (code >> 12 & 63));
            *out++ = (char)(0x80 | (code >> 6 & 63));
            *out++ = (char)(0x80 | (code & 63));
        }
    }
    if (r->at >= r->end) return NULL;
    ++r->at;                        /* the quote, which `out` may be about to overwrite */
    *out = '\0';
    return text;
}

static Json *Value(Reader *r, int depth);

static bool Members(Reader *r, Json *parent, char close, int depth)
{
    Json **link = &parent->child;
    ++r->at;
    Space(r);
    if (r->at < r->end && *r->at == close) { ++r->at; return true; }
    for (;;) {
        const char *key = NULL;
        Space(r);
        if (close == '}') {
            key = String(r);
            Space(r);
            if (!key || r->at >= r->end || *r->at++ != ':') return false;
        }
        Json *value = Value(r, depth + 1);
        if (!value) return false;
        value->key = key;
        *link = value;
        link = &value->next;
        Space(r);
        if (r->at >= r->end) return false;
        const char c = *r->at++;
        if (c == close) return true;
        if (c != ',') return false;
    }
}

static Json *Value(Reader *r, int depth)
{
    Space(r);
    if (depth > JSON_DEPTH || r->used == JSON_NODES || r->at >= r->end) return NULL;
    Json *value = &r->nodes[r->used++];
    *value = (Json){.kind = J_NULL};
    static const struct { const char *text; JsonKind kind; } kWords[] = {
        {"null", J_NULL}, {"false", J_FALSE}, {"true", J_TRUE}};
    for (unsigned i = 0; i < 3; ++i) {
        const size_t length = strlen(kWords[i].text);
        if ((size_t)(r->end - r->at) >= length && !memcmp(r->at, kWords[i].text, length)) {
            r->at += length;
            value->kind = kWords[i].kind;
            return value;
        }
    }
    if (*r->at == '"') {
        value->kind = J_STRING;
        value->text = String(r);
        return value->text ? value : NULL;
    }
    if (*r->at == '{' || *r->at == '[') {
        value->kind = *r->at == '{' ? J_OBJECT : J_ARRAY;
        return Members(r, value, *r->at == '{' ? '}' : ']', depth) ? value : NULL;
    }
    /* Digits by hand: strtod would follow the player's locale. */
    const bool negative = *r->at == '-';
    if (negative) ++r->at;
    if (r->at >= r->end || *r->at < '0' || *r->at > '9') return NULL;
    double number = 0, unit = 1;
    while (r->at < r->end && *r->at >= '0' && *r->at <= '9') number = number * 10 + (*r->at++ - '0');
    if (r->at < r->end && *r->at == '.')
        for (++r->at; r->at < r->end && *r->at >= '0' && *r->at <= '9'; ++r->at)
            number += (*r->at - '0') * (unit /= 10);
    value->kind = J_NUMBER;
    value->number = negative ? -number : number;
    return value;
}

static const Json *Member(const Json *object, const char *key)
{
    for (const Json *m = object && object->kind == J_OBJECT ? object->child : NULL; m; m = m->next)
        if (!strcmp(m->key, key)) return m;
    return NULL;
}

/* ---- pack.json ------------------------------------------------------------------------ */

/* A file below the folder of the pack, whatever the system: no way up, no root, no drive. */
static bool SafeFile(const char *file)
{
    const size_t length = strlen(file);
    if (!length || length >= KDC_TRACK_FILE_MAX) return false;
    for (const char *part = file; part;) {
        const char *slash = strchr(part, '/');
        const size_t size = slash ? (size_t)(slash - part) : strlen(part);
        if (!size || (size == 1 && part[0] == '.') || (size == 2 && part[0] == '.' && part[1] == '.')) return false;
        part = slash ? slash + 1 : NULL;
    }
    for (const char *c = file; *c; ++c)
        if ((unsigned char)*c < 0x20 || *c == '\\' || *c == ':') return false;
    return true;
}

static bool SampleNumber(const Json *value, int64_t *out)
{
    if (value->kind != J_NUMBER || value->number < 0 || value->number > 1e15 ||
        value->number != floor(value->number)) return false;
    *out = (int64_t)value->number;
    return true;
}

static bool Track(const Json *value, unsigned song, KdcPackTrack *track, char *error, size_t size)
{
    const char *key = value->key;
    *track = (KdcPackTrack){.loop = !kSongs[song - KDC_SONG_FIRST].once, .loop_start = -1, .loop_end = -1, .gain = 1};
    const Json *file = value->kind == J_STRING ? value : Member(value, "file");
    if (!file || file->kind != J_STRING) return Say(error, size, "%s: \"file\" is missing.", key);
    if (!SafeFile(file->text))
        return Say(error, size, "%s: the file must be inside the pack's folder.", key);
    strcpy(track->file, file->text);
    for (const Json *m = value->kind == J_OBJECT ? value->child : NULL; m; m = m->next) {
        if (m == file) continue;
        if (!strcmp(m->key, "loop_start_sample")) {
            if (!SampleNumber(m, &track->loop_start)) return Say(error, size, "%s: loop_start_sample is no sample number.", key);
        } else if (!strcmp(m->key, "loop_end_sample")) {
            if (!SampleNumber(m, &track->loop_end)) return Say(error, size, "%s: loop_end_sample is no sample number.", key);
        } else if (!strcmp(m->key, "gain_db")) {
            if (m->kind != J_NUMBER || m->number < -60 || m->number > 12)
                return Say(error, size, "%s: gain_db must be from -60 to 12.", key);
            track->gain = (float)pow(10, m->number / 20);
        } else if (strcmp(m->key, "loop") && strcmp(m->key, "comment")) {
            return Say(error, size, "%s: \"%s\" is not known.", key, m->key);
        }
    }
    if (track->loop_start >= 0 || track->loop_end >= 0) track->loop = true;
    const Json *loop = Member(value, "loop");
    if (loop) {
        if (loop->kind != J_TRUE && loop->kind != J_FALSE) return Say(error, size, "%s: loop must be true or false.", key);
        track->loop = loop->kind == J_TRUE;
        track->loop_given = true;
    }
    if (track->loop_end >= 0 && track->loop_end <= (track->loop_start > 0 ? track->loop_start : 0))
        return Say(error, size, "%s: the loop ends before it starts.", key);
    return true;
}

static bool Read(const Json *root, KdcAudioPack *pack, char *error, size_t size)
{
    const Json *format = Member(root, "format"), *songs = Member(root, "songs"), *name = Member(root, "name");
    if (!format || format->kind != J_NUMBER || format->number != 1)
        return Say(error, size, "pack.json must say \"format\": 1.");
    if (!songs || songs->kind != J_OBJECT || !songs->child) return Say(error, size, "pack.json names no songs.");
    if (name && name->kind == J_STRING) snprintf(pack->name, sizeof(pack->name), "%s", name->text);
    for (const Json *m = songs->child; m; m = m->next) {
        const unsigned song = KdcSongFromName(m->key);
        if (!song) return Say(error, size, "There is no song \"%.40s\".", m->key);
        KdcPackTrack *track = &pack->track[song - KDC_SONG_FIRST];
        if (track->file[0]) return Say(error, size, "%s is named twice.", KdcSongName(song));
        if (!Track(m, song, track, error, size)) return false;
        ++pack->tracks;
    }
    return true;
}

bool KdcAudioPackParse(const char *json, size_t length, KdcAudioPack *pack, char *error, size_t size)
{
    memset(pack, 0, sizeof(*pack));
    if (length > PACK_TEXT_MAX) return Say(error, size, "pack.json is too large.");
    char *text = malloc(length + 1);
    Reader *reader = malloc(sizeof(*reader));
    bool ok = false;
    if (text && reader) {
        memcpy(text, json, length);
        text[length] = '\0';
        reader->at = text;
        reader->end = text + length;
        reader->used = 0;
        if (length >= 3 && !memcmp(text, "\xef\xbb\xbf", 3)) reader->at += 3;
        const Json *root = Value(reader, 0);
        Space(reader);
        if (!root || reader->at != reader->end || root->kind != J_OBJECT)
            Say(error, size, "pack.json is not valid JSON.");
        else ok = Read(root, pack, error, size);
    } else {
        Say(error, size, "Out of memory.");
    }
    free(reader);
    free(text);
    if (!ok) memset(pack, 0, sizeof(*pack));
    return ok;
}

/* ---- Files ---------------------------------------------------------------------------- */

/* Where a path leads once every link is followed; NULL if nowhere. */
#ifdef _WIN32
typedef wchar_t PathChar;
static size_t Length(const PathChar *path) { return wcslen(path); }
static bool Slash(PathChar c) { return c == L'\\'; }

static PathChar *RealPath(const char *path)
{
    enum { LONGEST = 32768 };
    wchar_t *wide = malloc(LONGEST * sizeof(*wide)), *real = malloc(LONGEST * sizeof(*real));
    HANDLE file = INVALID_HANDLE_VALUE;
    if (wide && real && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, LONGEST))
        file = CreateFileW(wide, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS, NULL);     /* folders too */
    const DWORD size = file == INVALID_HANDLE_VALUE ? 0 : GetFinalPathNameByHandleW(file, real, LONGEST, 0);
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    free(wide);
    if (size && size < LONGEST) return real;
    free(real);
    return NULL;
}
#else
typedef char PathChar;
static size_t Length(const PathChar *path) { return strlen(path); }
static bool Slash(PathChar c) { return c == '/'; }
static PathChar *RealPath(const char *path) { return realpath(path, NULL); }
#endif

/* A link or a junction in the pack may lead out of it. */
static bool Inside(const char *folder, const char *path)
{
    PathChar *outer = RealPath(folder), *inner = RealPath(path);
    bool inside = false;
    if (outer && inner) {
        size_t length = Length(outer);
        if (length && Slash(outer[length - 1])) --length;       /* a root */
        inside = Length(inner) > length && !memcmp(outer, inner, length * sizeof(*outer)) && Slash(inner[length]);
    }
    free(outer);
    free(inner);
    return inside;
}

static const char kFile[] = "pack.json";

/* Whether a path names the file itself, and not a folder like "my_pack.json". */
static bool NamesFile(const char *path, size_t length)
{
    const size_t size = sizeof(kFile) - 1;
    if (length < size) return false;
    for (size_t i = 0; i < size; ++i) {
        char c = path[length - size + i];
#ifdef _WIN32
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
#endif
        if (c != kFile[i]) return false;
    }
    if (length == size) return true;
    const char before = path[length - size - 1];
#ifdef _WIN32
    if (before == '\\' || before == ':') return true;
#endif
    return before == '/';
}

/* Opens the file of a song, and settles its loop. */
static bool Check(const KdcAudioPack *pack, unsigned song, KdcPackTrack *track, char *error, size_t size)
{
    char path[KDC_SOUNDTRACK_PATH_MAX + KDC_TRACK_FILE_MAX];
    snprintf(path, sizeof(path), "%s/%s", pack->folder, track->file);
    KdcDecoder *decoder = KdcDecoderOpen(path);
    if (!decoder) return Say(error, size, "%s: %s cannot be played.", KdcSongName(song), track->file);
    if (!Inside(pack->folder, path)) {
        KdcDecoderClose(decoder);
        return Say(error, size, "%s: the file must be inside the pack's folder.", KdcSongName(song));
    }
    const int64_t length = KdcDecoderLength(decoder);
    int64_t start, end;
    if (track->loop_start < 0 && track->loop_end < 0 && (track->loop || !track->loop_given) &&
        KdcDecoderLoop(decoder, &start, &end) && start < length) {
        track->loop = true;
        track->loop_start = start;
        /* The file's own comments may be wrong; then the loop ends where the file does. */
        track->loop_end = end > start && end <= length ? end : -1;
    }
    KdcDecoderClose(decoder);
    if (track->loop_start < 0) track->loop_start = 0;
    if (track->loop_end < 0) track->loop_end = length;
    if (track->loop_end > length || track->loop_start >= track->loop_end)
        return Say(error, size, "%s: the loop is outside %s, which has %lld samples.", KdcSongName(song), track->file,
                   (long long)length);
    return true;
}

bool KdcAudioPackLoad(const char *path, KdcAudioPack *pack, char *error, size_t size)
{
    memset(pack, 0, sizeof(*pack));
    if (error && size) *error = '\0';
    char folder[KDC_SOUNDTRACK_PATH_MAX], file[KDC_SOUNDTRACK_PATH_MAX + sizeof(kFile)];
    size_t length = strlen(path);
    if (!length || length >= sizeof(folder)) return Say(error, size, "Choose a pack.json.");
    strcpy(folder, path);
    if (NamesFile(folder, length)) {
        length -= sizeof(kFile) - 1;
        folder[length] = '\0';
        if (!length) strcpy(folder, ".");
    }
    while (length > 1 && (folder[length - 1] == '/' || folder[length - 1] == '\\')) folder[--length] = '\0';
    snprintf(file, sizeof(file), "%s/%s", folder, kFile);
    FILE *source = KdcOpenAudioFile(file);
    if (!source) return Say(error, size, "There is no pack.json in that folder.");
    char *text = malloc(PACK_TEXT_MAX + 1);
    const size_t got = text ? fread(text, 1, PACK_TEXT_MAX + 1, source) : 0;
    fclose(source);
    const bool parsed = text ? KdcAudioPackParse(text, got, pack, error, size) : Say(error, size, "Out of memory.");
    free(text);
    if (!parsed) return false;
    strcpy(pack->folder, folder);
    if (!pack->name[0]) {
        const char *last = folder;
        for (const char *c = folder; *c; ++c)
            if ((*c == '/' || *c == '\\') && c[1]) last = c + 1;
        snprintf(pack->name, sizeof(pack->name), "%.90s", last);
    }
    for (unsigned i = 0; i < KDC_SONGS; ++i) {
        KdcPackTrack *track = &pack->track[i];
        /* Keep the first complaint. */
        if (!track->file[0] || Check(pack, KDC_SONG_FIRST + i, track, pack->rejected ? NULL : error, size)) continue;
        track->file[0] = '\0';
        --pack->tracks;
        ++pack->rejected;
    }
    return pack->tracks != 0;
}

/* Keeps the name that sorts first. */
static void Consider(const char *folder, const char *name, char *path, size_t size, char *best)
{
    if (name[0] == '.' || strlen(name) >= KDC_TRACK_FILE_MAX || (best[0] && strcmp(name, best) >= 0)) return;
    char file[KDC_SOUNDTRACK_PATH_MAX + KDC_TRACK_FILE_MAX + 16];
    snprintf(file, sizeof(file), "%s/%s/pack.json", folder, name);
    FILE *source = KdcOpenAudioFile(file);
    if (!source) return;
    fclose(source);
    file[strlen(file) - strlen("/pack.json")] = '\0';
    if (strlen(file) >= size) return;
    strcpy(path, file);
    strcpy(best, name);
}

bool KdcAudioPackFind(const char *folder, char *path, size_t size)
{
    char best[KDC_TRACK_FILE_MAX] = "";
    if (strlen(folder) >= KDC_SOUNDTRACK_PATH_MAX) return false;
#ifdef _WIN32
    char pattern[KDC_SOUNDTRACK_PATH_MAX + 2];
    wchar_t wide[KDC_SOUNDTRACK_PATH_MAX + 2];
    snprintf(pattern, sizeof(pattern), "%s/*", folder);
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, pattern, -1, wide, KDC_SOUNDTRACK_PATH_MAX + 2)) return false;
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW(wide, &found);
    if (search == INVALID_HANDLE_VALUE) return false;
    do {
        char name[KDC_TRACK_FILE_MAX];
        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            WideCharToMultiByte(CP_UTF8, 0, found.cFileName, -1, name, sizeof(name), NULL, NULL))
            Consider(folder, name, path, size, best);
    } while (FindNextFileW(search, &found));
    FindClose(search);
#else
    DIR *directory = opendir(folder);
    if (!directory) return false;
    for (struct dirent *entry; (entry = readdir(directory)) != NULL;)
        Consider(folder, entry->d_name, path, size, best);
    closedir(directory);
#endif
    return best[0] != '\0';
}

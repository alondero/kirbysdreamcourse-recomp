/* See pack_reader.h. */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "pack_reader.h"

#include <math.h>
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

enum { JSON_DEPTH = 16 };

typedef struct {
    char *at, *end;
    unsigned used, room;
    KdcJson *nodes;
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

static KdcJson *Value(Reader *r, int depth);

static bool Members(Reader *r, KdcJson *parent, char close, int depth)
{
    KdcJson **link = &parent->child;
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
        KdcJson *value = Value(r, depth + 1);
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

static KdcJson *Value(Reader *r, int depth)
{
    Space(r);
    if (depth > JSON_DEPTH || r->used == r->room || r->at >= r->end) return NULL;
    KdcJson *value = &r->nodes[r->used++];
    *value = (KdcJson){.kind = J_NULL};
    static const struct { const char *text; KdcJsonKind kind; } kWords[] = {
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
    if (r->at < r->end && (*r->at == 'e' || *r->at == 'E')) {
        int power = 0;
        ++r->at;
        const bool small = r->at < r->end && *r->at == '-';
        if (small || (r->at < r->end && *r->at == '+')) ++r->at;
        if (r->at >= r->end || *r->at < '0' || *r->at > '9') return NULL;
        while (r->at < r->end && *r->at >= '0' && *r->at <= '9')
            power = power < 400 ? power * 10 + (*r->at++ - '0') : (++r->at, power);
        if (number) number *= pow(10, small ? -power : power);
    }
    if (!isfinite(number)) return NULL;
    value->kind = J_NUMBER;
    value->number = negative ? -number : number;
    return value;
}

const KdcJson *KdcJsonMember(const KdcJson *object, const char *key)
{
    for (const KdcJson *m = object && object->kind == J_OBJECT ? object->child : NULL; m; m = m->next)
        if (!strcmp(m->key, key)) return m;
    return NULL;
}

long KdcJsonIndex(const KdcJson *object, const char *key, long most, long missing)
{
    const KdcJson *value = KdcJsonMember(object, key);
    if (!value) return missing;
    if (value->kind != J_NUMBER || value->number < 0 || value->number > (double)most ||
        value->number != floor(value->number)) return -1;
    return (long)value->number;
}

KdcJsonText *KdcJsonRead(const char *json, size_t length, unsigned nodes)
{
    /* The root, the values and the copy of the text in one piece. */
    const size_t values = nodes * sizeof(KdcJson);
    KdcJsonText *result = malloc(sizeof(max_align_t) + values + length + 1);
    if (!result) return NULL;
    Reader r = {.room = nodes, .nodes = (KdcJson *)(void *)((char *)result + sizeof(max_align_t))};
    r.at = (char *)r.nodes + values;
    r.end = r.at + length;
    memcpy(r.at, json, length);
    *r.end = '\0';
    if (length >= 3 && !memcmp(r.at, "\xef\xbb\xbf", 3)) r.at += 3;
    result->root = Value(&r, 0);
    Space(&r);
    if (r.at != r.end) result->root = NULL;
    return result;
}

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
bool KdcPathInside(const char *folder, const char *path)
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

/* ---- Files --------------------------------------------------------------------------- */

FILE *KdcOpenFile(const char *path)
{
#ifdef _WIN32
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    wchar_t *wide = size > 0 ? malloc((size_t)size * sizeof(*wide)) : NULL;
    FILE *file = wide && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, size) ?
        _wfopen(wide, L"rb") : NULL;
    free(wide);
    return file;
#else
    return fopen(path, "rb");
#endif
}

/* Keeps the name that sorts first. */
static void Consider(const char *folder, const char *manifest, const char *name, char *path, size_t size, char *best)
{
    if (name[0] == '.' || strlen(name) >= KDC_PACK_NAME_MAX || (best[0] && strcmp(name, best) >= 0)) return;
    char file[KDC_PACK_PATH_MAX + KDC_PACK_NAME_MAX + 32];
    snprintf(file, sizeof(file), "%s/%s/%s", folder, name, manifest);
    FILE *source = KdcOpenFile(file);
    if (!source) return;
    fclose(source);
    file[strlen(file) - strlen(manifest) - 1] = '\0';
    if (strlen(file) >= size) return;
    strcpy(path, file);
    strcpy(best, name);
}

bool KdcPackFind(const char *folder, const char *manifest, char *path, size_t size)
{
    char best[KDC_PACK_NAME_MAX] = "";
    if (strlen(folder) >= KDC_PACK_PATH_MAX) return false;
#ifdef _WIN32
    char pattern[KDC_PACK_PATH_MAX + 2];
    wchar_t wide[KDC_PACK_PATH_MAX + 2];
    snprintf(pattern, sizeof(pattern), "%s/*", folder);
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, pattern, -1, wide, KDC_PACK_PATH_MAX + 2)) return false;
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW(wide, &found);
    if (search == INVALID_HANDLE_VALUE) return false;
    do {
        char name[KDC_PACK_NAME_MAX];
        if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
            WideCharToMultiByte(CP_UTF8, 0, found.cFileName, -1, name, sizeof(name), NULL, NULL))
            Consider(folder, manifest, name, path, size, best);
    } while (FindNextFileW(search, &found));
    FindClose(search);
#else
    DIR *directory = opendir(folder);
    if (!directory) return false;
    for (struct dirent *entry; (entry = readdir(directory)) != NULL;)
        Consider(folder, manifest, entry->d_name, path, size, best);
    closedir(directory);
#endif
    return best[0] != '\0';
}

bool KdcReplaceFile(const char *from, const char *to)
{
#ifdef _WIN32
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) != 0;
#else
    return rename(from, to) == 0;
#endif
}

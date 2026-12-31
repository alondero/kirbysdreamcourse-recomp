/* Share codes: every kind of hole comes back byte for byte, and nothing else comes in. */
#include "course_share_code.h"
#include "hole_editor.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

/* The hole editor wants to know where files go. None are written here. */
int snesrecomp_user_dir_path(const char *leaf, char *out, size_t size) { (void)leaf; (void)out; (void)size; return 0; }

static uint8_t back[KDC_SHARE_HOLE_BYTES];
static char code[KDC_SHARE_CODE_CHARS], other[2 * KDC_SHARE_CODE_CHARS];
static size_t size;
static uint32_t state = 12345;
static unsigned Random(unsigned below) { state = state * 1664525u + 1013904223u; return (state >> 8) % below; }

static size_t Round(const uint8_t *hole, size_t length)
{
    const size_t letters = KdcShareEncode(hole, length, code, sizeof(code));
    CHECK(letters && letters == strlen(code) && !strncmp(code, "KDC1-", 5));
    const KdcShareResult result = KdcShareDecode(code, letters, back, &size);
    if (result != KDC_SHARE_OK) fprintf(stderr, "%s\n", KdcShareProblem(result));
    CHECK(result == KDC_SHARE_OK && size == length && !memcmp(back, hole, length));
    CHECK(!KdcShareEncode(hole, length, other, letters));       /* no room for the zero */
    return letters;
}

static size_t ReadFile(const char *path, uint8_t *out)
{
    FILE *f = fopen(path, "rb");
    CHECK(f);
    const size_t got = fread(out, 1, KDC_SHARE_HOLE_BYTES, f);
    fclose(f);
    return got;
}

/* A file of the given version whose every cell is as wild as the format allows. */
static size_t Wild(unsigned version, uint8_t *out)
{
    const int side = version == 1 ? 12 : version == 2 ? 40 : 64, header = version == 3 ? 12 : 8;
    memset(out, 0, KDC_SHARE_HOLE_BYTES);
    memcpy(out, "KDCH", 4);
    out[4] = (uint8_t)version; out[5] = out[6] = (uint8_t)side;
    if (version == 3) { out[8] = (uint8_t)(1 + Random(64)); out[9] = (uint8_t)(1 + Random(64)); }
    uint8_t *at = out + header;
    static const uint8_t objects[] = {4, 2, 0x20, 0x30, 0x40, 0x41, 0x43, 0x48, 0x56, 0x70, 0x80, 0x90, 0xac, 0xb0, 0xb8};
    int foes = 0;
    KdcHoleEditor probe;
    for (int i = 0; i < side * side; ++i, at += version == 1 ? 3 : 4) {
        if (version == 1) {
            at[0] = (uint8_t)Random(2); at[1] = (uint8_t)Random(16);
            at[2] = Random(9) || foes == 8 ? (Random(5) ? 0 : 4) : (uint8_t)(0x40 + Random(2));
            foes += at[2] >= 0x40;
        } else {
            at[0] = (uint8_t)Random(28); at[1] = (uint8_t)(1 + Random(15)); at[3] = (uint8_t)Random(256);
        }
    }
    CHECK(!KdcEditorDecodeHole(out, (size_t)(at - out), &probe));
    if (version > 1)
        for (int i = 0; i < 400; ++i) {        /* objects where the format takes them */
            uint8_t *cell = out + header + 4 * Random((unsigned)(side * side));
            const uint8_t was = cell[2];
            cell[2] = objects[Random(sizeof(objects))];
            if (KdcEditorDecodeHole(out, (size_t)(at - out), &probe)) cell[2] = was;
        }
    return (size_t)(at - out);
}

int main(int argc, char **argv)
{
    static uint8_t hole[KDC_SHARE_HOLE_BYTES];
    CHECK(argc == 2);
    size_t length = ReadFile(argv[1], hole);
    size_t letters = Round(hole, length);
    printf("example: %zu bytes, %zu letters\n", length, letters);
    CHECK(letters < 200);

    /* What people make of it in a message. */
    snprintf(other, sizeof(other), "Try my hole!\n```\n%.30s\r\n  %s\n``` have fun", code, code + 30);
    for (char *c = other; *c; ++c) *c = (char)tolower((unsigned char)*c);
    for (char *c = other + 24; *c && *c != '`'; ++c) if (*c == '0') *c = 'o'; else if (*c == '1' && c[1] != '-') *c = 'l';
    CHECK(KdcShareDecode(other, strlen(other), back, &size) == KDC_SHARE_OK && size == length && !memcmp(back, hole, length));

    /* Every version, plain and as wild as it can be. */
    static KdcHoleEditor made;
    memset(&made, 0, sizeof(made));
    for (int y = 0; y < 30; ++y)
        for (int x = 0; x < 50; ++x)
            made.cells[y][x] = (KdcEditorCell){1, (uint8_t)((x + y) / 6), 0, (uint8_t)((x == 0) | (y == 0) << 1)};
    made.min_width = 50; made.min_height = 30;
    length = KdcEditorEncodeHole(&made, hole);
    CHECK(hole[4] == 3);
    printf("50x30, plain: %zu letters\n", Round(hole, length));
    memset(hole + 12, 0, sizeof(hole) - 12);
    printf("empty: %zu letters\n", Round(hole, length));
    size_t longest = 0;
    for (int i = 0; i < 60; ++i) {
        length = Wild(1 + (unsigned)i % 3, hole);
        letters = Round(hole, length);
        if (letters > longest) longest = letters;
    }
    printf("random noise: %zu letters\n", longest);
    CHECK(longest < KDC_SHARE_CODE_CHARS);

    /* Not a hole. */
    hole[4] = 9;
    CHECK(!KdcShareEncode(hole, length, code, sizeof(code)) && !KdcShareEncode(hole, 3, code, sizeof(code)));

    /* Damage. */
    length = ReadFile(argv[1], hole);
    letters = Round(hole, length);
    /* A mention of another format before the code does not hide it. */
    const int mention = snprintf(other, sizeof(other), "not KDC2-ABC but %s", code);
    CHECK(KdcShareDecode(other, (size_t)mention, back, &size) == KDC_SHARE_OK && size == length && !memcmp(back, hole, length));
    CHECK(KdcShareDecode("", 0, back, &size) == KDC_SHARE_NO_CODE);
    CHECK(KdcShareDecode("KDC1", 4, back, &size) == KDC_SHARE_NO_CODE);
    CHECK(KdcShareDecode("KDC1-", 5, back, &size) == KDC_SHARE_CUT_SHORT);
    CHECK(KdcShareDecode("KDC2-ABC-12345678", 17, back, &size) == KDC_SHARE_NEWER);
    CHECK(KdcShareDecode("KDC1-AB*C-12345678", 18, back, &size) == KDC_SHARE_BAD_LETTER);
    memset(other, 'A', sizeof(other));
    memcpy(other, "KDC1-", 5);
    CHECK(KdcShareDecode(other, sizeof(other), back, &size) == KDC_SHARE_TOO_LONG && size == 0);
    for (size_t cut = 0; cut < letters; ++cut) {
        /* Without its last bytes the code can end at any letter. */
        char *exact = malloc(cut + 1);
        memcpy(exact, code, cut);
        CHECK(KdcShareDecode(exact, cut, back, &size) != KDC_SHARE_OK && !size);
        free(exact);
    }
    for (int i = 0; i < 20000; ++i) {
        memcpy(other, code, letters);
        for (int n = 1 + (int)Random(3); n--;) {
            const size_t where = 5 + Random((unsigned)letters - 5);
            other[where] = i & 1 ? "0123456789ABCDEFGHJKMNPQRSTVWXYZ-"[Random(33)] : (char)Random(256);
        }
        const KdcShareResult result = KdcShareDecode(other, letters, back, &size);
        CHECK(result == KDC_SHARE_OK ? size == length && !memcmp(back, hole, length) : !size && *KdcShareProblem(result));
    }
    for (int i = 0; i < 300; ++i) {              /* no code at all behind the mark */
        const size_t many = 5 + Random(3000);
        for (size_t k = 5; k < many; ++k) other[k] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"[Random(32)];
        memcpy(other + many, "-12345678", 9);
        CHECK(KdcShareDecode(other, many + 9, back, &size) != KDC_SHARE_OK && !size);
    }
    puts("share codes passed");
    return 0;
}

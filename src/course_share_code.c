/* Holes as text. An adaptive range coder predicts every cell from its neighbors, so a plain
 * hole takes less than a hundred bytes; Crockford's base 32 survives chat programs, where
 * the _ of base 64 is markup, and its case does not matter. The size of what comes out is
 * given by the version of the file, so that a bad code cannot ask for memory. */
#include "course_share_code.h"

#include "hole_editor.h"

#include <string.h>

static const char kLetters[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
static const char kMark[] = "KDC1-";
enum { MARK = 5, PAYLOAD = 24000 };
enum { TERRAIN, HEIGHT, OBJECT, EDGES, PLANES };

const char *KdcShareProblem(KdcShareResult result)
{
    static const char *const text[] = {
        "", "There is no share code in that text", "That is too long for a share code",
        "The share code has a letter that does not belong there", "The share code is cut short",
        "The share code is from a newer version", "The share code is damaged. Copy all of it",
        "The share code has no playable hole",
    };
    return text[result];
}

uint32_t KdcShareCrc(const uint8_t *bytes, size_t size)
{
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (int k = 0; k < 8; ++k) crc = crc >> 1 ^ (0xedb88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

/* ---- Range coder ---------------------------------------------------- */

/* The chance of a 0, as the mean of a quick and a slow estimate. */
typedef struct { uint16_t quick, slow; } Chance;
typedef struct {
    Chance empty[8], zero[PLANES][32], slope[16], left[PLANES][16], up[PLANES][16], value[PLANES][256];
} Model;

typedef struct {
    uint8_t *bytes;
    size_t size, at;       /* capacity or length */
    bool writes, over;
    uint32_t range, code;
    uint64_t low;
    uint8_t cache;
    uint32_t pending;
    Model model;
} Coder;

static void Out(Coder *c, uint8_t byte)
{
    if (c->at < c->size) c->bytes[c->at++] = byte;
    else c->over = true;
}
static uint8_t In(Coder *c)
{
    return c->at < c->size ? c->bytes[c->at++] : 0;   /* the encoder leaves out zeros at the end */
}

static void Shift(Coder *c)
{
    if (c->low < 0xff000000u || c->low >> 32) {
        const uint8_t carry = (uint8_t)(c->low >> 32);
        if (c->pending) {
            Out(c, (uint8_t)(c->cache + carry));
            while (--c->pending) Out(c, (uint8_t)(0xff + carry));
        }
        c->cache = (uint8_t)(c->low >> 24);
    }
    ++c->pending;
    c->low = (c->low & 0x00ffffffu) << 8;
}

static void Start(Coder *c, uint8_t *bytes, size_t size, bool writes)
{
    memset(c, 0, sizeof(*c));
    c->bytes = bytes;
    c->size = size;
    c->writes = writes;
    c->range = 0xffffffffu;
    Chance *all = (Chance *)&c->model;
    for (size_t i = 0; i < sizeof(c->model) / sizeof(Chance); ++i) all[i].quick = all[i].slow = 0x8000;
    if (!writes) for (int i = 0; i < 4; ++i) c->code = c->code << 8 | In(c);
}

/* Writes `bit`, or reads and returns it. */
static bool Bit(Coder *c, Chance *p, bool bit)
{
    const uint32_t chance = ((uint32_t)p->quick + p->slow) >> 1;
    const uint32_t bound = (c->range >> 16) * chance;
    if (!c->writes) bit = c->code >= bound;
    if (!bit) {
        c->range = bound;
        p->quick = (uint16_t)(p->quick + ((0xffff - p->quick) >> 4));
        p->slow = (uint16_t)(p->slow + ((0xffff - p->slow) >> 7));
    } else {
        if (c->writes) c->low += bound;
        else c->code -= bound;
        c->range -= bound;
        p->quick = (uint16_t)(p->quick - (p->quick >> 4));
        p->slow = (uint16_t)(p->slow - (p->slow >> 7));
        if (p->quick < 64) p->quick = 64;
        if (p->slow < 64) p->slow = 64;
    }
    while (c->range < 1u << 24) {
        c->range <<= 8;
        if (c->writes) Shift(c);
        else c->code = c->code << 8 | In(c);
    }
    return bit;
}

static uint8_t Value(Coder *c, Chance tree[256], uint8_t value)
{
    unsigned node = 1;
    for (int i = 7; i >= 0; --i) node = node << 1 | Bit(c, &tree[node], value >> i & 1);
    return (uint8_t)node;
}

/* The cells of a file in order. Both directions make the same choices. */
static void Cells(Coder *c, uint8_t *cells, int side, int planes)
{
    static const uint8_t outside[PLANES];
    static const uint8_t order[PLANES] = {TERRAIN, OBJECT, HEIGHT, EDGES};
    for (int y = 0; y < side && !c->over; ++y)
        for (int x = 0; x < side; ++x) {
            uint8_t *cell = cells + (y * side + x) * planes;
            const uint8_t *left = x ? cell - planes : outside, *up = y ? cell - side * planes : outside;
            const uint8_t *corner = x && y ? cell - (side + 1) * planes : outside;
            for (int k = 0; k < PLANES; ++k) {
                const int plane = order[k];
                if (plane >= planes) continue;
                const uint8_t l = left[plane], u = up[plane], d = corner[plane];
                if (k == 1 && !cell[TERRAIN]) {       /* no land: nothing on it either */
                    bool more = false;
                    for (int i = 1; i < planes; ++i) more |= cell[i] != 0;
                    if (!Bit(c, &c->model.empty[0], more)) {
                        for (int i = 1; i < planes; ++i) cell[i] = 0;
                        break;
                    }
                }
                const int land = cell[TERRAIN] > 1 ? 2 : plane == TERRAIN ? 0 : cell[TERRAIN];
                if (plane == OBJECT || plane == EDGES) {
                    const int near = (l != 0) | (u != 0) << 1 | (left[TERRAIN] != 0) << 2 | (up[TERRAIN] != 0) << 3 |
                                     (plane == EDGES && cell[OBJECT]) << 4;
                    if (!Bit(c, &c->model.zero[plane][near], cell[plane] != 0)) { cell[plane] = 0; continue; }
                }
                const int same = (l == u) | (d == l) << 1 | (plane == TERRAIN ? (d == u) << 2 : land << 2);
                if (plane == HEIGHT) {                /* a hill goes on as it began */
                    const uint8_t on = (uint8_t)(l + u - d);
                    if (!Bit(c, &c->model.slope[same], cell[plane] != on)) { cell[plane] = on; continue; }
                }
                if (!Bit(c, &c->model.left[plane][same], cell[plane] != l)) { cell[plane] = l; continue; }
                if (l != u && !Bit(c, &c->model.up[plane][same], cell[plane] != u)) { cell[plane] = u; continue; }
                cell[plane] = Value(c, c->model.value[plane], cell[plane]);
            }
        }
}

/* ---- Text ----------------------------------------------------------- */

static int Side(unsigned version) { return version == 1 ? 12 : version == 2 ? 40 : version == 3 ? 64 : 0; }
static size_t Header(unsigned version) { return version == 3 ? 12 : 8; }
static int Planes(unsigned version) { return version == 1 ? 3 : 4; }

size_t KdcShareEncode(const uint8_t *hole, size_t size, char *code, size_t cap)
{
    static KdcHoleEditor probe;
    static uint8_t payload[PAYLOAD], cells[KDC_SHARE_HOLE_BYTES];
    static Coder coder;
    if (!hole || size < 8 || KdcEditorDecodeHole(hole, size, &probe)) return 0;
    const unsigned version = hole[4];
    const size_t header = Header(version);
    size_t length = 0;
    payload[length++] = (uint8_t)version;
    if (version == 3) { payload[length++] = hole[8]; payload[length++] = hole[9]; }
    memcpy(cells, hole + header, size - header);
    Start(&coder, payload + length, sizeof(payload) - length, true);
    Cells(&coder, cells, Side(version), Planes(version));
    for (int i = 0; i < 5; ++i) Shift(&coder);
    if (coder.over) return 0;
    length += coder.at;
    while (length > 1 && !payload[length - 1]) --length;

    const size_t letters = (length * 8 + 4) / 5;
    if (MARK + letters + 10 > cap) return 0;
    memcpy(code, kMark, MARK);
    char *out = code + MARK;
    uint32_t bits = 0;
    int have = 0;
    for (size_t i = 0; i < length; ++i) {
        bits = bits << 8 | payload[i];
        for (have += 8; have >= 5; have -= 5) *out++ = kLetters[bits >> (have - 5) & 31];
    }
    if (have) *out++ = kLetters[bits << (5 - have) & 31];
    *out++ = '-';
    const uint32_t crc = KdcShareCrc(hole, size);
    for (int i = 28; i >= 0; i -= 4) *out++ = kLetters[crc >> i & 15];
    *out = 0;
    return (size_t)(out - code);
}

static char Upper(char c) { return c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }

static int Letter(char c)
{
    c = Upper(c);
    if (c == 'O') c = '0';
    if (c == 'I' || c == 'L') c = '1';
    const char *at = c ? strchr(kLetters, c) : NULL;
    return at ? (int)(at - kLetters) : -1;
}
static bool Skipped(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

KdcShareResult KdcShareDecode(const char *text, size_t length, uint8_t hole[KDC_SHARE_HOLE_BYTES], size_t *size)
{
    static uint8_t payload[PAYLOAD + 8];
    static Coder coder;
    static KdcHoleEditor probe;
    *size = 0;
    size_t at = 0;
    bool newer = false;
    for (;; ++at) {
        int i = 0;
        while (i < MARK && at + (size_t)i < length && Upper(text[at + i]) == kMark[i]) ++i;
        if (i == MARK) break;
        /* KDC2- and so on, unless one of ours follows */
        if (i == 3 && at + 4 < length && text[at + 3] >= '2' && text[at + 3] <= '9' && text[at + 4] == '-')
            newer = true;
        if (at >= length) return newer ? KDC_SHARE_NEWER : KDC_SHARE_NO_CODE;
    }
    at += MARK;
    size_t bytes = 0;
    uint32_t bits = 0;
    int have = 0;
    for (;; ++at) {
        if (at >= length) return KDC_SHARE_CUT_SHORT;
        if (Skipped(text[at])) continue;
        if (text[at] == '-') break;
        const int value = Letter(text[at]);
        if (value < 0) return KDC_SHARE_BAD_LETTER;
        bits = bits << 5 | (uint32_t)value;
        if ((have += 5) >= 8) {
            if (bytes >= PAYLOAD) return KDC_SHARE_TOO_LONG;
            payload[bytes++] = (uint8_t)(bits >> (have -= 8));
        }
    }
    ++at;
    uint32_t want = 0;
    for (int i = 0; i < 8; ++at) {
        if (at >= length) return KDC_SHARE_CUT_SHORT;
        if (Skipped(text[at])) continue;
        const int value = Letter(text[at]);
        if (value < 0 || value > 15) return KDC_SHARE_BAD_LETTER;
        want = want << 4 | (uint32_t)value;
        ++i;
    }
    /* Zeros at the end are left out, also of the sizes; the check sum decides. */
    if (bytes < 1) return KDC_SHARE_CUT_SHORT;
    memset(payload + bytes, 0, 8);
    const unsigned version = payload[0];
    const int side = Side(version), planes = Planes(version);
    if (!side) return version > 3 ? KDC_SHARE_NEWER : KDC_SHARE_DAMAGED;
    const size_t header = Header(version), skip = version == 3 ? 3 : 1;
    const size_t whole = header + (size_t)(side * side * planes);
    static const uint8_t magic[4] = {'K', 'D', 'C', 'H'};
    memset(hole, 0, whole);
    memcpy(hole, magic, sizeof(magic));
    hole[4] = (uint8_t)version;
    hole[5] = hole[6] = (uint8_t)side;
    if (version == 3) { hole[8] = payload[1]; hole[9] = payload[2]; }
    Start(&coder, payload + skip, bytes > skip ? bytes - skip : 0, false);
    Cells(&coder, hole + header, side, planes);
    if (coder.over || KdcShareCrc(hole, whole) != want) return KDC_SHARE_DAMAGED;
    if (KdcEditorDecodeHole(hole, whole, &probe)) return KDC_SHARE_BAD_HOLE;
    *size = whole;
    return KDC_SHARE_OK;
}

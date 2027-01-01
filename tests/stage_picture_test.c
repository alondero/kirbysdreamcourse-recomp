/* What stays a picture among the solids, and the backdrop: src/stage_picture.c, src/stage_backdrop.c. */
#include "hd_pack.h"
#include "snes/ppu.h"
#include "stage_picture.h"
#include "stage_scene.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)
enum { VRAM_WORDS = 0x8000, GUARD = 64, WIDE = 64, HIGH = 48, SCALE = 4 };

/* The last words of video memory lie right before these, which nobody may read. */
static uint16_t vram[VRAM_WORDS + GUARD];
static uint16_t palette[256];
static Ppu ppu;

bool KdcHdPackAvailable(void) { return false; }
uint64_t KdcHdPackRevision(void) { return 0; }
bool KdcHdPackTile(const PpuHdTileQuery *q, uint32_t *pixels) { (void)q; (void)pixels; return false; }

static KdcStagePieces Square(int x, int y)
{
    KdcStagePieces p = {.count = 1};
    p.piece[0] = (KdcScenePiece){.x = (int16_t)x, .y = (int16_t)y, .attributes = 1};
    return p;
}

static uint32_t Middle(uint32_t picture)
{
    const KdcImage *image = KdcStagePictureImage(picture);
    CHECK(image && image->levels[0]);
    return image->levels[0][image->height / 2 * image->width + image->width / 2];
}

static void Pictures(void)
{
    for (unsigned i = 0; i < 8; ++i) vram[16 + i] = 0x00ff;         /* tile 1: all of color 1 */
    ppu.cgram[0x81] = 0x001f;
    memcpy(palette, ppu.cgram, sizeof(palette));
    /* The very first frame of the program has its pictures already. */
    KdcStagePicturesFrame();
    const KdcStagePieces square = Square(40, 50);
    const uint32_t red = KdcStagePictureOf(&ppu, palette, &square, 44, 54);
    CHECK(red && Middle(red) == 0xffff0000u);
    CHECK(KdcStagePictureOf(&ppu, palette, &square, 44, 54) == red);
    /* The colors are those of the players, not what the game keeps. */
    palette[0x81] = 0x7c00;
    const uint32_t blue = KdcStagePictureOf(&ppu, palette, &square, 44, 54);
    CHECK(blue && blue != red && Middle(blue) == 0xff0000ffu);
    /* More than there is room for: none that was asked for lately may go. */
    unsigned refused = 0;
    for (unsigned i = 0; i < 300; ++i) {
        palette[0x81] = (uint16_t)(i + 1);
        refused += !KdcStagePictureOf(&ppu, palette, &square, 44, 54);
    }
    CHECK(refused && KdcStagePictureImage(red) && KdcStagePictureImage(blue));
    for (unsigned i = 0; i < 4; ++i) KdcStagePicturesFrame();
    palette[0x81] = 0x03e0;
    CHECK(Middle(KdcStagePictureOf(&ppu, palette, &square, 44, 54)) == 0xff00ff00u);
}

static void Characters(void)
{
    uint16_t tiles[64];
    for (unsigned i = 0; i < VRAM_WORDS; ++i) vram[i] = (uint16_t)i;
    for (unsigned i = 0; i < GUARD; ++i) vram[VRAM_WORDS + i] = 0xdead;
    /* At the end of video memory it goes on at the start. */
    ppu.obsel = 3;
    KdcStageTiles(&ppu, 0x1ff, tiles, 64);
    for (unsigned i = 0; i < 64; ++i) CHECK(tiles[i] == ((0x7ff0 + i) & 0x7fff));
    /* The second page of characters can lie apart from the first. */
    ppu.obsel = 0x08 | 1;
    KdcStageTiles(&ppu, 0x102, tiles, 64);
    CHECK(tiles[0] == 0x2000 + 0x2000 + 0x20);
    KdcStageTiles(&ppu, 0x002, tiles, 64);
    CHECK(tiles[0] == 0x2020);
    ppu.obsel = 0;
}

static uint32_t field[WIDE * HIGH], large[WIDE * HIGH * SCALE * SCALE], whole[WIDE * HIGH * SCALE * SCALE];

static bool Backdrop(uint32_t *to) { return KdcStageBackdrop((uint8_t *)to, WIDE * SCALE * 4, (const uint8_t *)field, WIDE, HIGH, SCALE); }

static void Backdrops(void)
{
    for (int i = 0; i < WIDE * HIGH; ++i) field[i] = 0x203040;
    CHECK(Backdrop(large));
    for (int i = 0; i < WIDE * HIGH * SCALE * SCALE; ++i) CHECK(large[i] == 0xff203040u);
    /* Only what changed is made again, and the result is the same as all of it. */
    for (int y = 10; y < 20; ++y) for (int x = 20; x < 20 + y; ++x) field[y * WIDE + x] = 0xe0d0c0;
    CHECK(Backdrop(large));
    CHECK(large[15 * SCALE * WIDE * SCALE + 24 * SCALE] == 0xffe0d0c0u);
    uint32_t *at = &field[40 * WIDE + 3];
    const uint32_t was = *at;
    *at = 0x112233;
    CHECK(Backdrop(whole));
    *at = was;
    CHECK(Backdrop(whole) && !memcmp(large, whole, sizeof(large)));
    /* Too many colors, or another size than it was made for. */
    for (int i = 0; i < WIDE * HIGH; ++i) field[i] = (uint32_t)i;
    CHECK(!Backdrop(large));
    CHECK(!KdcStageBackdrop((uint8_t *)large, WIDE * 8, (const uint8_t *)field, WIDE, HIGH, 2));
}

int main(void)
{
    ppu.renderVram = vram;
    Pictures();
    Characters();
    Backdrops();
    return 0;
}

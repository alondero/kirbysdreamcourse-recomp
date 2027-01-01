/* When the player's progress is written, without a ROM. */
#include "progress_save.h"

#include "common_rtl.h"
#include "snes_osd.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static uint8_t battery[8192];
uint8_t *g_sram = battery;
int g_sram_size = sizeof(battery);
static const char *root = "saves";
static int writes, messages, last;
static bool full;

const char *RtlSaveRoot(void) { return root; }
void snes_osd_push(const char *text, int ms) { (void)text; (void)ms; ++messages; }
int RtlWriteSram(void)
{
    if (full) return 0;
    ++writes;
    last = battery[100];
    return 1;
}
static void Frames(int count, bool own) { while (count--) KdcProgressFrame(own); }

int main(void)
{
    Frames(500, true);
    CHECK(!writes);                          /* as it is on disk */
    for (int i = 1; i <= 30; ++i) { battery[100] = (uint8_t)i; Frames(10, true); }
    CHECK(!writes);                          /* the game is not done yet */
    Frames(60, true);
    CHECK(writes == 1 && last == 30);
    Frames(5000, true);
    CHECK(writes == 1);
    battery[100] = 31; Frames(5, true);      /* and back */
    battery[100] = 30; Frames(500, true);
    CHECK(writes == 1);
    /* Practice: written by itself, and the ordinary progress returns unchanged. */
    root = "saves/practice"; battery[100] = 99; Frames(500, false);
    root = "saves"; battery[100] = 30; Frames(500, true);
    CHECK(writes == 1);
    /* Another save, whoever switched has written the first. */
    root = "saves/casual"; battery[100] = 50; Frames(500, true);
    CHECK(writes == 1);
    /* A loaded state is not progress; what is won after it is. */
    battery[100] = 7; KdcProgressStateLoaded(); Frames(500, true);
    CHECK(writes == 1);
    battery[100] = 8; Frames(61, true);
    CHECK(writes == 2 && last == 8);
    /* No space: said, and tried again. */
    full = true; battery[100] = 9; Frames(100, true);
    CHECK(messages == 1 && writes == 2);
    full = false; Frames(1800, true);
    CHECK(writes == 3 && last == 9);
    return 0;
}

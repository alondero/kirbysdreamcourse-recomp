/* ROM-free check of the off-screen console with small programs: its bus, registers, frames,
 * watched PCs and isolation. Whether it plays the course as the game does needs the ROM:
 * tests/test_cpu_opponent.py. */
#include "cpu_seat.h"
#include "offscreen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The optional characters: nobody but Kirby here. */
struct CpuState;
void KdcCharacterTune(struct CpuState *cpu, uint32_t pc);
void KdcCharacterTune(struct CpuState *cpu, uint32_t pc) { (void)cpu; (void)pc; }

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static uint8_t rom[0x100000], work[KDC_OFFSCREEN_RAM], own[KDC_OFFSCREEN_RAM], other[KDC_OFFSCREEN_RAM];
static KdcOffscreen console, copy;
static bool interpret;

static unsigned Word(const uint8_t *r, unsigned a) { return r[a] | (unsigned)r[a + 1] << 8; }
static void Place(uint32_t pc, const uint8_t *code, size_t size)
{ memcpy(rom + ((pc >> 16 & 0x7f) << 15 | (pc & 0x7fff)), code, size); }
static void Begin(uint32_t pc)
{
    CpuState cpu = {.ram = work, .S = 0x1ff0};
    KdcOffscreenBegin(&console, own, &cpu, work, pc);
    console.interpret = interpret;
}
static bool Call(uint32_t pc, const uint8_t *code, size_t size)
{
    Place(pc, code, size);
    Begin(pc);
    return KdcOffscreenCall(&console);
}
#define CALL(pc, ...) Call(pc, (const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

static void Bus(void)
{
    /* A 16-bit read at the end of a bank's window goes on in the same bank. */
    rom[0xfffff] = 0xa5;                         /* $5F:7FFF */
    rom[0xf8000] = 0x5a;                         /* $5F:8000 */
    CHECK(CALL(0x818000, 0xaf, 0xff, 0x7f, 0x5f, 0x8d, 0x00, 0x00, 0x6b));
    CHECK(Word(own, 0) == 0x5aa5);
    rom[0x07fff] = 0x34;                         /* $40:7FFF */
    rom[0x00000] = 0x12;                         /* $40:8000 */
    rom[0x08000] = 0x99;                         /* $41:0000 */
    CHECK(CALL(0x818020, 0xaf, 0xff, 0x7f, 0x40, 0x8d, 0x02, 0x00, 0x6b));
    CHECK(Word(own, 2) == 0x1234);
    work[0x0ffff] = 0x11;                        /* $7E:FFFF */
    work[0x10000] = 0x22;                        /* $7F:0000 */
    CHECK(CALL(0x818040, 0xaf, 0xff, 0xff, 0x7e, 0x8d, 0x04, 0x00, 0x6b));
    CHECK(Word(own, 4) == 0x2211);
}

static void Registers(void)
{
    /* SEP #$20; 7 * 9 */
    CHECK(CALL(0x818060, 0xe2, 0x20, 0xa9, 7, 0x8d, 0x02, 0x42, 0xa9, 9, 0x8d, 0x03, 0x42,
               0xad, 0x16, 0x42, 0x8d, 0x06, 0x00, 0x6b));
    CHECK(own[6] == 63);
    /* 1000 / 7: LDA #1000; STA $4204; SEP #$20; LDA #7; STA $4206; REP #$20 */
    CHECK(CALL(0x818080, 0xa9, 0xe8, 0x03, 0x8d, 0x04, 0x42, 0xe2, 0x20, 0xa9, 7, 0x8d, 0x06, 0x42,
               0xc2, 0x20, 0xad, 0x14, 0x42, 0x8d, 0x08, 0x00, 0xad, 0x16, 0x42, 0x8d, 0x0a, 0x00, 0x6b));
    CHECK(Word(own, 8) == 142 && Word(own, 10) == 6);
    /* The signed multiplier of the picture processor: -2 * 3 */
    CHECK(CALL(0x8180c0, 0xe2, 0x20, 0xa9, 0xfe, 0x8d, 0x1b, 0x21, 0xa9, 0xff, 0x8d, 0x1b, 0x21,
               0xa9, 3, 0x8d, 0x1c, 0x21, 0xc2, 0x20, 0xad, 0x34, 0x21, 0x8d, 0x0c, 0x00, 0x6b));
    CHECK(Word(own, 12) == 0xfffa);
}

static unsigned watched;
static void Watch(void *context, KdcOffscreen *c, uint32_t pc)
{
    CHECK(context == &watched && c == &console && pc == 0x818100);
    ++watched;
    c->cpu.ram[0x20] = 0x77;
}

static void Frames(void)
{
    /* The main program: INC $14; back to the wait at $80:8471. On the way it passes $81:8100,
     * where the watcher writes $20: JSL $818100. */
    static const uint8_t main_program[] = {0xe6, 0x14, 0x22, 0x00, 0x81, 0x81, 0x80, 0xf8};
    static const uint8_t passed[] = {0xa5, 0x20, 0x85, 0x22, 0x6b};         /* $22 = $20 */
    static const uint8_t blank[] = {0x48, 0xe6, 0x10, 0xad, 0x1a, 0x42, 0x85, 0x12, 0x68, 0x40};
    static const uint32_t pcs[] = {0x818100};
    Place(0x808471, main_program, sizeof(main_program));
    Place(0x818100, passed, sizeof(passed));
    Place(0x809000, blank, sizeof(blank));
    rom[0x7fea] = 0x00; rom[0x7feb] = 0x90;
    CHECK(KdcOffscreenWatch(pcs, 1));
    watched = 0;
    Begin(0x808471);
    CHECK(KdcOffscreenFinishFrame(&console, Watch, &watched) && !watched && !Word(own, 0x14));
    console.pads[1] = 0x8000;
    for (unsigned i = 1; i <= 3; ++i) {
        CHECK(KdcOffscreenFrame(&console, Watch, &watched));
        CHECK(Word(own, 0x10) == i && Word(own, 0x14) == i && watched == i);
        CHECK(Word(own, 0x12) == 0x8000 && own[0x22] == 0x77 && console.cpu.S == 0x1ff0);
    }
    copy.cpu.ram = other;                        /* A copy goes its own way. */
    KdcOffscreenCopy(&copy, &console);
    CHECK(copy.cpu.ram == other && !memcmp(other, own, sizeof(own)));
    CHECK(KdcOffscreenFrame(&console, Watch, &watched));
    CHECK(Word(own, 0x14) == 4 && Word(other, 0x14) == 3);
}

/* The stand-in for $80:E5E2 leaves memory, A and the flags as its original would. */
static void MovedTask(void)
{
    static const uint16_t set[][2] = {{0xd2, 4}, {0x60a0, 0xffff}, {0x62a0, 1}, {0x5fa0, 1}, {0x61a0, 2},
                                      {0x6020, 0xffff}, {0x6220, 1}, {0x5f20, 0x7fff}};
    for (unsigned i = 0; i < sizeof(set) / sizeof(set[0]); ++i) {
        work[set[i][0]] = (uint8_t)set[i][1];
        work[set[i][0] + 1] = (uint8_t)(set[i][1] >> 8);
    }
    /* DB = $7E; JSL $80E5E2; PHP; STA $0030; the flags to $0032 */
    CHECK(CALL(0x818180, 0xa9, 0x7e, 0x7e, 0x48, 0xab, 0xab, 0x22, 0xe2, 0xe5, 0x80, 0x08, 0x8d, 0x30, 0x00,
               0xe2, 0x20, 0x68, 0x8d, 0x32, 0x00, 0xc2, 0x20, 0x6b));
    CHECK(!Word(own, 0x60a0) && Word(own, 0x5fa0) == 4 && !Word(own, 0x6020) && Word(own, 0x5f20) == 0x8000);
    CHECK(Word(own, 0x30) == 0x8000 && console.cpu.X == 4);
    CHECK((own[0x32] & 0xc3) == 0xc0);           /* N and V, not Z or C */
}

int main(void)
{
    static uint8_t before[KDC_OFFSCREEN_RAM];
    Begin(0x818000);
    CHECK(!KdcOffscreenSetRom(rom, sizeof(rom) - 1) && !KdcOffscreenCall(&console));
    CHECK(KdcOffscreenSetRom(rom, sizeof(rom)));
    for (unsigned pass = 0; pass < 2; ++pass) {
        interpret = pass;
        memset(rom, 0xea, sizeof(rom));
        memset(work, 0, sizeof(work));
        Bus();
        memcpy(before, work, sizeof(work));
        Registers();
        Frames();
        CHECK(!memcmp(before, work, sizeof(work))); /* The work RAM it started from is only read. */
        /* Code that never returns ends the run. */
        CHECK(!CALL(0x818140, 0x80, 0xfe));
        CHECK(!CALL(0x818140, 0xdb));
    }
    interpret = false;
    MovedTask();
    /* What the planner watches must stay interpreted; an entry of recovered code cannot be watched. */
    CHECK(KdcOffscreenWatch(kdc_cpu_seat_sites, KDC_CPU_SEAT_SITES));
    CHECK(!KdcOffscreenWatch((const uint32_t[]){0x80e5e2}, 1));
    /* $81:AA0E sets how far a level guide looks. RTL */
    interpret = true;
    Place(0x81aa0e, (const uint8_t[]){0x6b}, 1);
    for (unsigned lofted = 0; lofted < 2; ++lofted) {
        Begin(0x81aa0e);
        console.horizon = 240;
        own[0x6ad2] = 40;
        own[0x6ad6] = lofted ? 2 : 0;
        CHECK(KdcOffscreenCall(&console) && Word(own, 0x6ad2) == (lofted ? 40 : 240));
    }
    return 0;
}

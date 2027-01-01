#include "transitions.h"
#include "practice.h"
#include "cpu_state.h"
#include "flow_points.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static uint32_t sites[8];
static KdcFlowHandler hooks[8];
static unsigned count;
static bool enabled, dev;
static KdcPracticeView view;
static uint8_t ram[0x20000], before[0x20000];
static CpuState cpu;

bool KdcFasterTransitionsEnabled(void) { return enabled; }
int KdcDevEnabled(void) { return dev; }
static bool netplay, replaying;
bool KdcReplayIsPlaying(void) { return replaying; }
bool KdcNetplayGated(void) { return netplay; }
const KdcPracticeView *KdcPracticeCurrentView(void) { return &view; }
bool KdcFlowOn(uint32_t pc, KdcFlowHandler hook)
{
    CHECK(count < 8);
    sites[count] = pc; hooks[count++] = hook;
    return true;
}
static void At(uint32_t pc)
{
    CpuState original = cpu;
    memcpy(before, ram, sizeof(ram));
    for (unsigned i = 0; i < count; ++i) {
        if (sites[i] != pc) continue;
        hooks[i](&cpu, pc);
        CHECK(!memcmp(before, ram, sizeof(ram)));
        CHECK(!memcmp(&original, &cpu, sizeof(cpu)));
        return;
    }
    CHECK(0);
}
static void NewGame(void)
{
    KdcTransitionsReset();
    memset(ram, 0, sizeof(ram));
    view = (KdcPracticeView){0}; dev = false;
    At(0x80f1df);
}
/* The hole is over; then its score card is up. Until then nothing goes faster. */
static void Card(void)
{
    At(0x80f48c); CHECK(KdcTransitionsSpeed() == 1);
    At(0x83cf26);
}
int main(int argc, char **argv)
{
    (void)argv;
    cpu.ram = ram;
    KdcTransitionsInitialize();
    if (argc > 1) {
        enabled = true; NewGame(); Card();
        CHECK(KdcTransitionsSpeed() == 1); /* unqualified audio clock */
        return 0;
    }
    Card(); CHECK(KdcTransitionsSpeed() == 1); /* unknown scene */
    NewGame(); Card(); CHECK(KdcTransitionsSpeed() == 1); /* default */
    enabled = true;
    Card(); CHECK(KdcTransitionsSpeed() == 2);
    At(0x80f256); CHECK(KdcTransitionsSpeed() == 1);
    Card(); At(0x80f120); CHECK(KdcTransitionsSpeed() == 1);
    Card(); CHECK(KdcTransitionsSpeed() == 1);
    /* A replay in between changes nothing for the session. */
    NewGame(); replaying = true; Card(); CHECK(KdcTransitionsSpeed() == 1);
    At(0x80f120); replaying = false; Card(); CHECK(KdcTransitionsSpeed() == 2);
    /* One that starts over the score card runs at its own speed, and takes none of its time. */
    replaying = true; CHECK(KdcTransitionsSpeed() == 1);
    for (unsigned i = 0; i < 2000; ++i) KdcTransitionsFrame();
    replaying = false; CHECK(KdcTransitionsSpeed() == 2);
    /* Two players, extra courses, any course, but not what follows the last hole. */
    for (unsigned a = 0; a < 4; ++a) {
        NewGame();
        static const unsigned addresses[] = {0x17ff, 0xeab9, 0x6a5a, 0x6a5e};
        ram[addresses[a]] = a < 2 ? 1 : a == 2 ? 8 : 7;
        if (a == 3) { Card(); CHECK(KdcTransitionsSpeed() == 1); continue; } /* results and ceremony */
        Card(); CHECK(KdcTransitionsSpeed() == 2);
        At(0x83d518); CHECK(KdcTransitionsSpeed() == 1); /* the course map is played */
    }
    /* Matches against the CPU or on a custom course are games, practice is not. */
    NewGame(); view.active = true; view.cpu = 2;
    Card(); CHECK(KdcTransitionsSpeed() == 2);
    NewGame(); view.active = view.custom_match = true;
    Card(); CHECK(KdcTransitionsSpeed() == 2);
    NewGame(); netplay = true;
    Card(); CHECK(KdcTransitionsSpeed() == 1);
    netplay = false;
    for (unsigned course = 0; course < 8; ++course) {
        for (unsigned hole = 0; hole < 7; ++hole) {
            NewGame(); ram[0x6a5a] = (uint8_t)course; ram[0x6a5e] = (uint8_t)hole;
            Card(); CHECK(KdcTransitionsSpeed() == 2);
        }
    }
    for (int mode = 0; mode < 3; ++mode) {
        NewGame();
        if (mode == 0) view.active = true;
        if (mode == 1) dev = true;
        if (mode == 2) view.screen = 1;
        Card(); CHECK(KdcTransitionsSpeed() == 1);
    }
    NewGame(); Card();
    for (unsigned i = 0; i < 1799; ++i) KdcTransitionsFrame();
    CHECK(KdcTransitionsSpeed() == 2);
    KdcTransitionsFrame(); CHECK(KdcTransitionsSpeed() == 1);
    NewGame(); Card(); enabled = false;
    CHECK(KdcTransitionsSpeed() == 1);
    KdcTransitionsFrame(); enabled = true;
    CHECK(KdcTransitionsSpeed() == 1);
    Card(); KdcTransitionsReset(); /* reset/load fails closed */
    CHECK(KdcTransitionsSpeed() == 1);
    Card(); CHECK(KdcTransitionsSpeed() == 1);
    return 0;
}

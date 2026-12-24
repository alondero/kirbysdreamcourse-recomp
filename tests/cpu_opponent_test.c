/* ROM-free check of the CPU opponent's turn lifecycle. A stand-in for the game's aiming
 * guide draws a straight, slowing roll, and a stand-in for the off-screen course plays it. */
#include "cpu_opponent.h"
#include "cpu_plan.h"
#include "cpu_preview.h"
#include "offscreen.h"
#include "cpu_state.h"
#include "snes_overlay_draw.h"
#include "flow_points.h"
#include "snes/snes.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "CHECK %d: %s\n", __LINE__, #x); exit(1); } } while (0)

#define DECEL 0.0016
static uint8_t ram[0x20000], before[0x20000], guide[0x20000];
static uint32_t sites[16];
static KdcFlowHandler hooks[16];
static unsigned count, previews, rolled, max_loft, horizon_seen, bounces_seen;
static bool stone_course;
CpuState g_cpu;
const uint8_t *g_rom;
Snes *g_snes;

bool KdcFlowOn(uint32_t pc, KdcFlowHandler hook)
{ CHECK(count < 16); sites[count] = pc; hooks[count++] = hook; return true; }
static unsigned Word(unsigned a) { return ram[a] | (unsigned)ram[a + 1] << 8; }
static void Put(unsigned a, unsigned v) { ram[a] = (uint8_t)v; ram[a + 1] = (uint8_t)(v >> 8); }
static void Fixed(unsigned lo, unsigned hi, double v)
{ double w = floor(v); Put(hi, (unsigned)(int)w & 0xffff); Put(lo, (unsigned)((v - w) * 65536)); }
static void At(CpuState *cpu, uint32_t pc)
{
    for (unsigned i = 0; i < count; ++i)
        if (sites[i] == pc) { hooks[i](cpu, pc); return; }
    CHECK(0);
}


void KdcCpuPreviewObserve(uint8_t *r) { (void)r; CHECK(0); }
void KdcCpuPreviewReport(void) {}
bool KdcCpuPlanning(void) { return false; }

/* Where a shot from (2.5, 2.5) comes to rest along its angle. */
static double Speed(unsigned loft, unsigned power) { return power * 0.0025 * (stone_course && loft ? 1.4 : 1); }
static double Roll(unsigned power) { double v = Speed(0, power); return v * v / (2 * DECEL); }

const uint8_t *KdcCpuPreview(const CpuState *regs, const uint8_t *image, const KdcCpuShot *shot,
                             unsigned horizon, unsigned bounces)
{
    CHECK(regs->ram == ram && image != ram && !memcmp(image, before, sizeof(before)));
    ++previews;
    memcpy(guide, image, sizeof(guide));
    if (shot->loft > max_loft) max_loft = shot->loft;
    if (!shot->loft) horizon_seen = horizon;
    bounces_seen = bounces;
    const bool high = stone_course && shot->loft;
    const unsigned ticks = high ? 240 : horizon;
    const double a = shot->angle * 3.14159265358979323846 / 180;
    double v = Speed(shot->loft, shot->power), x = 2.5, y = 2.5;
    unsigned n = 0;
    uint8_t *r = guide;
    for (; n < ticks / 3 && v > 0; ++n, v -= DECEL) {
        KdcCpuPut(r, 0xbb46 + n * 2, (unsigned)(int)floor(x));
        KdcCpuPut(r, 0xb746 + n * 2, (unsigned)((x - floor(x)) * 65536));
        KdcCpuPut(r, 0xc346 + n * 2, (unsigned)(int)floor(y) & 0xffff);
        KdcCpuPut(r, 0xbf46 + n * 2, (unsigned)((y - floor(y)) * 65536));
        KdcCpuPut(r, 0xc746 + n * 2, 0);
        KdcCpuPut(r, 0xcb46 + n * 2, high ? 4 : 0);
        x += cos(a) * v; y += sin(a) * v;
    }
    KdcCpuPut(r, 0x6aee, n);
    return guide;
}

/* ---- A course to play off-screen ---- */
enum { TOY = 0x1000 };                           /* 0 aim, 1 spin, 2 power, 3 flight, 4 over */
static void ToyFixed(uint8_t *r, unsigned lo, unsigned hi, double v)
{ KdcCpuPut(r, hi, (unsigned)(int)floor(v) & 0xffff); KdcCpuPut(r, lo, (unsigned)((v - floor(v)) * 65536)); }
static void ToyFlight(uint8_t *r, bool b)
{
    const double a = KdcCpuWord(r, 0xd9b4) * 3.14159265358979323846 / 180;
    double v = KdcCpuWord(r, TOY + 2) / 65536.0;
    double x = KdcCpuFixed(r, 0xd9f0, 0xd9f2), y = KdcCpuFixed(r, 0xd9f4, 0xd9f6);
    if (b && KdcCpuWord(r, 0xd9c4) == 1 && !KdcCpuWord(r, 0xd9ca)) {
        KdcCpuPut(r, 0xd9ca, 0xffff);            /* Stone drops straight down. */
        KdcCpuPut(r, 0xd9ec, 0);
        v = 0;
    }
    x += cos(a) * v; y += sin(a) * v;
    ToyFixed(r, 0xd9f0, 0xd9f2, x); ToyFixed(r, 0xd9f4, 0xd9f6, y);
    KdcCpuTargets t;
    KdcCpuCollectTargets(r, &t);
    for (unsigned i = 0; i < t.count; ++i) {
        const double d = hypot(t.at[i].x - x, t.at[i].y - y);
        if (!KdcCpuWord(r, 0xd9ec) && (t.cup[i] ? v <= DECEL && d < 0.5 : !t.open && d < 0.2)) {
            if (t.cup[i]) { KdcCpuPut(r, 0x6b84, 1); continue; }
            for (unsigned o = 0; o < 64; o += 2) {
                if (KdcCpuWord(r, 0xb538 + o) != (unsigned)t.at[i].x ||
                    KdcCpuWord(r, 0xb578 + o) != (unsigned)t.at[i].y) continue;
                const unsigned slot = KdcCpuWord(r, 0xb4f8 + o);
                KdcCpuPut(r, 0x539c + slot, 1);
                KdcCpuPut(r, 0x6a12, KdcCpuWord(r, 0x6a12) + 1);
                if (t.gives_ability[i]) KdcCpuPut(r, 0xd9c4, KdcCpuWord(r, 0x531c + slot));
                break;
            }
        }
    }
    v = v > DECEL ? v - DECEL : 0;
    KdcCpuPut(r, TOY + 2, (unsigned)(v * 65536));
    if (v > 0) return;
    KdcCpuPut(r, TOY, 4);
    KdcCpuPut(r, 0xd844, 1);
    memcpy(r + 0xd8ac, r + 0xd9f0, 4); memcpy(r + 0xd8b0, r + 0xd9f2, 2);
    memcpy(r + 0xd8b4, r + 0xd9f4, 2); memcpy(r + 0xd8b8, r + 0xd9f6, 2);
}
static bool ToyFrame(KdcOffscreen *c, KdcOffscreenWatcher watcher, void *context)
{
    uint8_t *r = c->cpu.ram;
    CHECK(r != ram);
    ++rolled;
    switch (KdcCpuWord(r, TOY)) {
    case 0:
        watcher(context, c, 0x81a680);
        if (KdcCpuWord(r, 0x67) == 0x200) KdcCpuPut(r, 0xd9b4, (KdcCpuWord(r, 0xd9b4) + 1) % 360);
        if (KdcCpuWord(r, 0x67) == 0x100) KdcCpuPut(r, 0xd9b4, (KdcCpuWord(r, 0xd9b4) + 359) % 360);
        if (KdcCpuWord(r, 0x6b)) { KdcCpuPut(r, TOY, 1); KdcCpuPut(r, 0x6b50, 6); }
        break;
    case 1:
        watcher(context, c, 0x81bfa9);
        if (KdcCpuWord(r, 0x67) == 0x100) KdcCpuPut(r, 0x6b50, KdcCpuWord(r, 0x6b50) + 1);
        if (KdcCpuWord(r, 0x67) == 0x200) KdcCpuPut(r, 0x6b50, KdcCpuWord(r, 0x6b50) - 1);
        KdcCpuPut(r, 0x6b52, (KdcCpuWord(r, 0x6b52) + 1) % 13);
        watcher(context, c, 0x81bfb5);
        if (KdcCpuWord(r, 0x6b)) { KdcCpuPut(r, TOY, 2); KdcCpuPut(r, 0x6b3a, 0); }
        break;
    case 2:
        KdcCpuPut(r, 0x6b3a, KdcCpuWord(r, 0x6b3a) + 1);
        watcher(context, c, 0x81c005);
        if (!KdcCpuWord(r, 0x6b)) break;
        watcher(context, c, 0x81c04c);
        KdcCpuPut(r, TOY, 3);
        KdcCpuPut(r, 0x180b, 2);
        KdcCpuPut(r, 0xd842, 1); KdcCpuPut(r, 0xd844, 0);
        ToyFixed(r, 0xd9f0, 0xd9f2, 2.5); ToyFixed(r, 0xd9f4, 0xd9f6, 2.5);
        KdcCpuPut(r, TOY + 2, (unsigned)(Speed(KdcCpuWord(r, 0xd9b6), KdcCpuWord(r, 0x6b3a)) * 65536));
        if (stone_course && KdcCpuWord(r, 0xd9b6)) {
            KdcCpuPut(r, 0xd9ec, 1); KdcCpuPut(r, 0xd9fa, 4);
        }
        break;
    case 3: ToyFlight(r, c->pads[1] == 0x8000); break;
    default: CHECK(0);                           /* The planner stops when the shot is over. */
    }
    return true;
}
bool KdcOffscreenSetRom(const uint8_t *image, size_t size) { return image && size; }
bool KdcOffscreenWatch(const uint32_t *pcs, unsigned n)
{ return pcs == kdc_cpu_seat_sites && n == KDC_CPU_SEAT_SITES; }
void KdcOffscreenBegin(KdcOffscreen *c, uint8_t *own, const CpuState *cpu, const uint8_t *work, uint32_t pc)
{
    CHECK(own != ram && pc == 0x81a680);
    memset(c, 0, sizeof(*c));
    c->cpu = *cpu;
    c->cpu.ram = own;
    memcpy(own, work, KDC_OFFSCREEN_RAM);
    KdcCpuPut(own, TOY, 0);
}
void KdcOffscreenCopy(KdcOffscreen *to, const KdcOffscreen *from)
{
    uint8_t *own = to->cpu.ram;
    *to = *from;
    to->cpu.ram = own;
    memcpy(own, from->cpu.ram, KDC_OFFSCREEN_RAM);
}
bool KdcOffscreenFinishFrame(KdcOffscreen *c, KdcOffscreenWatcher watcher, void *context)
{ return ToyFrame(c, watcher, context); }
bool KdcOffscreenFrame(KdcOffscreen *c, KdcOffscreenWatcher watcher, void *context)
{ return ToyFrame(c, watcher, context); }

static void Course(unsigned d)
{
    memset(ram, 0, sizeof(ram));
    Put(0x17ff, 1);
    Put(0x8b92, 16); Put(0x8b94, 16);
    Put(0xb4b8, 8); Put(0xb4ba, 0xffff); Put(0xb4f8, 0); Put(0x4e1c, 0x49);
    Put(0xb538, 6); Put(0xb578, 5); /* The cup, 5 cells away at about 37 degrees. */
    /* Four closer stars must not crowd the open cup out of the search. */
    for (unsigned i = 1; i <= 4; ++i) {
        unsigned o = i * 2;
        Put(0xb4b8 + o, 0x40); Put(0xb4f8 + o, o); Put(0x4e1c + o, 0x49);
        Put(0xb538 + o, 2); Put(0xb578 + o, 2 + i);
    }
    Put(0xb4c2, 0xffff);
    Fixed(0xd8ac, 0xd8b0, 2.5); Fixed(0xd8b4, 0xd8b8, 2.5);
    unsigned level = KdcCpuHandicap(d);
    static const unsigned caps[] = {63, 58, 50};
    Put(0x6b3c, caps[level]);
    Put(0x6acc, 3 - level);
    Put(0x6b5e, 3 - level);
    Put(0x6b84, 0xffff);
    Put(0xd9b4, 300); /* The previous aim, well away from the cup. */
}

static unsigned ChooseAngle(CpuState *cpu)
{
    Put(0x1803, 2);
    At(cpu, 0x81a619);
    memcpy(before, ram, sizeof(ram));
    At(cpu, 0x81a680);
    for (unsigned f = 0; f < 800; ++f) {
        uint32_t input = 0;
        KdcCpuFrame(&input);
        At(cpu, 0x81a680);
        if (Word(0x6b) == 0x80) return Word(0xd9b4);
        unsigned a = Word(0xd9b4);
        if (Word(0x67) == 0x200) Put(0xd9b4, (a + 1) % 360);
        if (Word(0x67) == 0x100) Put(0xd9b4, (a + 359) % 360);
    }
    CHECK(0);
    return 0;
}

static void OrderRollStopsCpuDie(void)
{
    memset(ram, 0, sizeof(ram));
    KdcCpuSelect(KDC_CPU_EASY);
    Put(0x17ff, 1);
    Put(0xecf3, 2);
    Put(0xecf5, 0);
    Put(0xecf7, 0);

    unsigned delays[6] = {0};
    for (unsigned roll = 0; roll < 6; ++roll) {
        unsigned pressed = 0, press_frames = 0;
        for (unsigned frame = 1; frame <= 180; ++frame) {
            uint32_t input = 0;
            KdcCpuFrame(&input);
            if (input & (SNES_PAD_A << 12)) {
                ++press_frames;
                if (!pressed) pressed = frame;
            }
        }
        CHECK(pressed >= 30 && pressed <= 180);
        CHECK(press_frames <= 2);
        delays[roll] = pressed;
        Put(0xecf7, 3); /* Let the CPU see the finished roll, then start a tied one. */
        uint32_t input = 0;
        KdcCpuFrame(&input);
        CHECK(!(input & (SNES_PAD_A << 12)));
        Put(0xecf3, 2);
        Put(0xecf5, 0);
        Put(0xecf7, 0);
    }
    unsigned distinct = 0;
    for (unsigned i = 1; i < 6; ++i) if (delays[i] != delays[0]) ++distinct;
    CHECK(distinct >= 3);

    /* The same zero result appears in cold RAM; the dice-roll counter is the
     * evidence that the order roll is active. */
    Put(0xecf3, 0);
    Put(0xecf7, 0);
    for (unsigned frame = 0; frame < 200; ++frame) {
        uint32_t input = 0;
        KdcCpuFrame(&input);
        CHECK(!(input & (SNES_PAD_A << 12)));
    }
    KdcCpuSelect(0);
}

static void TargetPriorities(CpuState *cpu)
{
    for (unsigned d = 1; d <= 3; ++d) {
        KdcCpuSelect(d);
        Course(d);
        /* A cup is still valid after its old enemy task has gone away. */
        Put(0xb4f8, 0xffff);
        unsigned a = ChooseAngle(cpu);
        CHECK(a > 25 && a < 50);
        for (unsigned gift = 0; gift <= 2; ++gift) {
            KdcCpuSelect(d);
            Course(d);
            Put(0xb4b8, 0x40); Put(0xb4ba, 0x41); Put(0xb4bc, 0xffff);
            Put(0xb4f8, 0); Put(0xb4fa, 2);
            Put(0x4e1c, 0x49); Put(0x4e1e, 0x49);
            Put(0xb538, 6); Put(0xb578, 2);
            Put(0xb53a, 2); Put(0xb57a, 6);
            Put(0x539c, 2); Put(0x539e, gift == 2 ? 0 : 2);
            Put(0x531e, gift ? 3 : 0);
            a = ChooseAngle(cpu);
            if (gift == 1) CHECK(a > 80 && a < 100);
            else CHECK(a < 10 || a > 350); /* A star does not grant an ability. */
        }
    }
}

static unsigned Pad(void)
{
    uint32_t input = 0xabcdef;
    KdcCpuFrame(&input);
    CHECK((input & 0xfff) == 0xdef); /* Never take P1's controller. */
    return input >> 12;
}

static void Flight(CpuState *cpu, unsigned ability)
{
    Course(KDC_CPU_HARD);
    Put(0x1803, 2); Put(0x180b, 2);
    Put(0xd9c4, ability);
    Fixed(0xd9f0, 0xd9f2, 2.5); Fixed(0xd9f4, 0xd9f6, 2.5);
    Put(0xd9d4, 2097); Put(0xd9d6, 1573); /* Toward cup, would stop short. */
    At(cpu, 0x81a619);
    At(cpu, 0x81c04c);
}

static void PlannedStoneDrop(CpuState *cpu)
{
    stone_course = true;
    for (unsigned ability = 0; ability <= 1; ++ability) {
        KdcCpuSelect(KDC_CPU_HARD);
        Course(KDC_CPU_HARD);
        Put(0xb4ba, 0xffff); Put(0xb538, 12); Put(0xb578, 2);
        Put(0xd9c4, ability);
        unsigned a = ChooseAngle(cpu);
        CHECK(a < 10 || a > 350);
        /* Ground rolls cannot reach this cup. A loft crosses high above it, and only
         * Stone can end it there. */
        CHECK(Word(0xd9b6));
        Put(0x180b, 2); Put(0xd9ec, 1);
        Fixed(0xd9f8, 0xd9fa, 4); Put(0xd9d8, 0xff00);
        Put(0xd9d4, 3000); Put(0xd9d6, 0);
        At(cpu, 0x81c04c);
        Fixed(0xd9f0, 0xd9f2, 11.5); Fixed(0xd9f4, 0xd9f6, 2.5);
        CHECK(!Pad());
        Fixed(0xd9f0, 0xd9f2, 12.29);
        CHECK(!Pad());
        Fixed(0xd9f0, 0xd9f2, 12.31);
        CHECK(Pad() == (ability ? SNES_PAD_B : 0));
    }
    stone_course = false;
}

static void AbilityControls(CpuState *cpu)
{
    KdcCpuSelect(KDC_CPU_HARD);
    Flight(cpu, 3);
    memcpy(before, ram, sizeof(ram));
    CHECK(Pad() == SNES_PAD_B);
    CHECK(!memcmp(before, ram, sizeof(ram))); /* Controls, never patched physics. */
    ram[0x4b] = 1;                               /* The game is late: hold, and do not count. */
    for (unsigned f = 0; f < 20; ++f) CHECK(Pad() == SNES_PAD_B);
    ram[0x4b] = 0;
    for (unsigned f = 0; f < 12; ++f) CHECK(!Pad());
    CHECK(Pad() == SNES_PAD_B);
    Put(0xd9ca, 0xffff); CHECK(!Pad()); /* Guest consumed it. */
    Flight(cpu, 3); Put(0x180b, 0); CHECK(!Pad());
    Flight(cpu, 3); Put(0x1803, 0); CHECK(!Pad());
    Flight(cpu, 3); Put(0xed07, 1); CHECK(!Pad());
    Flight(cpu, 3); Put(0xda4a, 1); CHECK(!Pad());
    Flight(cpu, 3); Put(0xd9ee, 1); CHECK(!Pad());
    Flight(cpu, 3); Put(0xd9d2, 1); CHECK(!Pad());
    Flight(cpu, 0); CHECK(!Pad());
    Flight(cpu, 3); Put(0xd9d4, (unsigned)-2097); Put(0xd9d6, (unsigned)-1573);
    CHECK(!Pad()); /* Do not accelerate away from the objective. */
    Flight(cpu, 3); Fixed(0xd9f0, 0xd9f2, 6.4); Fixed(0xd9f4, 0xd9f6, 5.4);
    CHECK(!Pad()); /* Do not boost across the cup. */
    Flight(cpu, 1); Put(0xd9ec, 1); Fixed(0xd9f8, 0xd9fa, 1);
    Fixed(0xd9f0, 0xd9f2, 6.5); Fixed(0xd9f4, 0xd9f6, 5.5);
    Put(0xd9d4, 0); Put(0xd9d6, 0); Put(0xd9d8, 0xff00);
    CHECK(Pad() == SNES_PAD_B); /* Stone drop with zero horizontal speed. */
    Flight(cpu, 6); Put(0xd9c8, 6); Put(0xd9d6, 0);
    CHECK(Pad() == SNES_PAD_LEFT); /* Hard can correct an active wheel. */
    Flight(cpu, 10); Put(0xd9c8, 10);
    Fixed(0xd9f0, 0xd9f2, 6.5); Fixed(0xd9f4, 0xd9f6, 5.5);
    Put(0xd9d4, 0); Put(0xd9d6, 0);
    CHECK(Pad() == SNES_PAD_B); /* UFO ends flight even when stationary. */
    Flight(cpu, 7); CHECK(!Pad()); /* Spark is not a cup-entry tool. */
    Flight(cpu, 4);
    Fixed(0xd9f0, 0xd9f2, 6.4); Fixed(0xd9f4, 0xd9f6, 5.4);
    CHECK(Pad() == SNES_PAD_B); /* Needle stops an overshoot. */
    Flight(cpu, 2); Put(0xd9ec, 1); Put(0xd9d8, 0xff00);
    Fixed(0xd9f0, 0xd9f2, 6.1); Fixed(0xd9f4, 0xd9f6, 5.2);
    Put(0xd9d4, 6000); Put(0xd9d6, 4500);
    CHECK(Pad() == SNES_PAD_B); /* Parasol brakes a descending overshoot. */
    for (unsigned ability = 5; ability <= 10; ++ability) {
        Flight(cpu, ability);
        if (ability == 7 || ability == 9) {
            Put(0xb4b8, 0x40); Put(0xb4ba, 0xffff); Put(0x539c, 2);
            Fixed(0xd9f0, 0xd9f2, 6.1); Fixed(0xd9f4, 0xd9f6, 5.2);
        }
        CHECK(Pad() == SNES_PAD_B);
    }
    /* Mid-shot conversion: a new cup overrides the nearby star target. */
    Flight(cpu, 1); Put(0xd9ec, 1); Fixed(0xd9f8, 0xd9fa, 1);
    Fixed(0xd9f0, 0xd9f2, 2.5); Fixed(0xd9f4, 0xd9f6, 3.5);
    CHECK(!Pad());
    Put(0xb4b8, 0x40); Put(0xb4ba, 8);
    CHECK(Pad() == SNES_PAD_B);

    unsigned first[3] = {0};
    for (unsigned repeat = 0; repeat < 2; ++repeat) {
        for (unsigned d = 1; d <= 3; ++d) {
            unsigned used = 0;
            KdcCpuSelect(d);
            for (unsigned shot = 0; shot < 128; ++shot) {
                Flight(cpu, 3);
                for (unsigned f = 0; f < 120; ++f) {
                    if (Pad() & SNES_PAD_B) { ++used; Put(0xd9ca, 0xffff); }
                }
            }
            if (d == 1) CHECK(used >= 4 && used <= 30);
            if (d == 2) CHECK(used >= 75 && used <= 115);
            if (d == 3) CHECK(used == 128);
            if (repeat) CHECK(used == first[d - 1]);
            else first[d - 1] = used;
        }
    }
    KdcCpuSelect(0);
}

int main(void)
{
    CpuState cpu = {0};
    cpu.ram = g_cpu.ram = ram;
    KdcCpuInitialize();
    CHECK(!strcmp(KdcCpuName(KDC_CPU_EASY), "EASY") && !strcmp(KdcCpuName(KDC_CPU_MEDIUM), "MEDIUM") &&
          !strcmp(KdcCpuName(KDC_CPU_HARD), "HARD"));
    CHECK(KdcCpuHandicap(KDC_CPU_EASY) == 2 && KdcCpuHandicap(KDC_CPU_MEDIUM) == 1 &&
          KdcCpuHandicap(KDC_CPU_HARD) == 0);
    uint32_t input = 0xffffff;
    KdcCpuFrame(&input);
    CHECK(input == 0xffffff);
    for (unsigned d = 1; d <= 3; ++d) {
        KdcCpuSelect(d);
        input = 0xffffff;
        KdcCpuFrame(&input);
        CHECK(input == 0xfff);
        Course(d);
        /* A human turn changes nothing except the CPU's handicap column. */
        memcpy(before, ram, sizeof(ram));
        for (unsigned i = 0; i < count; ++i) At(&cpu, sites[i]);
        unsigned level = KdcCpuHandicap(d);
        CHECK(Word(0xecfd) == level && Word(0xed01) == level && Word(0xed05) == level);
        Put(0xecfd, 0); Put(0xed01, 0); Put(0xed05, 0);
        CHECK(!memcmp(before, ram, sizeof(ram)));

        Put(0x1803, 2);
        At(&cpu, 0x81a619);
        previews = rolled = max_loft = horizon_seen = 0;
        unsigned frames = 1;
        for (;; ++frames) {
            CHECK(frames <= KdcCpuPlanFrames(d) + 1); /* Under a second, and always the same. */
            unsigned start = previews, rolled_before = rolled;
            memcpy(before, ram, sizeof(ram));
            input = 0;
            KdcCpuFrame(&input);
            /* Planning is invisible: live RAM is exactly as it was. */
            CHECK(!memcmp(before, ram, sizeof(ram)));
            CHECK(previews - start <= (d == 3 ? 16u : d == 2 ? 8u : 4u));
            CHECK(rolled - rolled_before <= (d == 3 ? 160u : 120u));
            At(&cpu, 0x81a680);
            if (Word(0x67)) break; /* Decided: the cursor starts to move. */
            CHECK(Word(0xd9b4) == 300 && !Word(0x6b));
        }
        CHECK(frames == KdcCpuPlanFrames(d) + 1 && frames < 60);
        CHECK(previews >= 15 && (d == 1 ? !rolled : rolled > 200));
        CHECK(bounces_seen == 4 - (KdcCpuHandicap(d) + 1));
        CHECK(horizon_seen == (d == 3 ? 240u : d == 2 ? 120u : 40u));
        CHECK(max_loft == (d == 1 ? 0u : d == 2 ? 30u : 60u));

        /* The aim moves only through Left/Right, a degree at a time as the
         * game's rotation does: one on the press, then each frame once held. */
        unsigned moving = 0, held = 0;
        for (unsigned f = 0; f < 400 && !Word(0x6b); ++f) {
            unsigned pad = Word(0x67), angle = Word(0xd9b4);
            held = pad ? held + 1 : 0;
            unsigned step = held > 15 || held == 1 ? 1 : 0;
            if (pad == 0x200) angle = (angle + step) % 360;
            if (pad == 0x100) angle = (angle + 360 - step) % 360;
            if (angle != Word(0xd9b4)) ++moving;
            Put(0xd9b4, angle);
            At(&cpu, 0x81a680);
        }
        CHECK(Word(0x6b) == 0x80 && moving > 5);
        unsigned angle = Word(0xd9b4);
        CHECK(angle > 25 && angle < 50);
        if (d == 1) CHECK(!Word(0xd9b6) && Word(0xd9b8) == 6);

        /* Spin: the side marker follows Left/Right, the other marker sweeps. */
        unsigned x = 0, confirmed = 0;
        for (unsigned f = 0; f < 200 && !confirmed; ++f) {
            Put(0x6b50, x); Put(0x6b52, (f / 3) % 13);
            At(&cpu, 0x81bfa9);
            if (Word(0x67) == 0x100) ++x;
            if (Word(0x67) == 0x200) --x;
            Put(0x6b50, x); Put(0x6b, 0);
            At(&cpu, 0x81bfb5);
            confirmed = Word(0x6b) == 0x80;
        }
        CHECK(confirmed && x == Word(0xd9b8));
        CHECK(abs((int)Word(0x6b52) - (int)Word(0xd9ba)) <= 1);

        unsigned cap = Word(0x6b3c), power = 0;
        for (; power <= cap; ++power) {
            Put(0x6b3a, power);
            At(&cpu, 0x81c005);
            if (Word(0x6b) == 0x80) break;
        }
        CHECK(power >= 1 && power <= cap);
        double a = angle * 3.14159265358979323846 / 180, r = Roll(power);
        double dx = 2.5 + cos(a) * r - 6.5, dy = 2.5 + sin(a) * r - 5.5;
        CHECK(dx * dx + dy * dy < 0.5); /* Even Easy's guessed roll finds the cup. */
        At(&cpu, 0x81c04c);

        /* The scorecard waits two seconds before accepting a CPU win. */
        Put(0x1803, 0); Put(0x6b84, 1); Put(0x51, 0);
        At(&cpu, 0x80f48c);
        for (unsigned i = 0; i < 119; ++i) At(&cpu, 0x83d495);
        CHECK(!Word(0x51));
        At(&cpu, 0x83d495);
        CHECK(Word(0x51) == 0x80);
        Put(0x6b84, 0); Put(0x51, 0);
        At(&cpu, 0x83d495);
        CHECK(!Word(0x51));

        KdcCpuSelect(0);
        memcpy(before, ram, sizeof(ram));
        Put(0x1803, 2);
        for (unsigned i = 0; i < count; ++i) At(&cpu, sites[i]);
        Put(0x1803, 0);
        CHECK(!memcmp(before, ram, sizeof(ram)));
    }
    OrderRollStopsCpuDie();
    TargetPriorities(&cpu);
    AbilityControls(&cpu);
    PlannedStoneDrop(&cpu);
    return 0;
}

#include "offscreen.h"

#include <string.h>

#include "decomp_scene_ops.h"        /* with KDC_OFFSCREEN, on offscreen_guest.h */
#include "decomp_aim_preview.h"
#include "snes/interp816.h"

enum {
    STEPS = 200000,                  /* more than any frame or preview takes */
    NMI_VECTOR = 0xffea,
    BANKS = 8, MAX_BODIES = 4096,
    /* A mark: a flag, and WAIT or one more than an index of bodies. */
    WATCHED = 0x8000, BODY = 0x7fff, WAIT = 0x7fff,
};
/* Instructions of bank $80 that wait for the NMI handler, inside these routines. */
enum {
    FRAME_POLL = 0x8471,             /* KdcHleFrameWait */
    BLANK_POLL = 0x84cc,             /* KdcHleBlankWait */
    SCREEN_SHOW_POLL = 0x84e5,       /* ScreenShowWait */
    UPLOAD_QUEUE_POLL = 0x86fc,      /* KdcHleUploadQueue */
    UPLOAD_BUFFER_POLL = 0x878c,     /* KdcHleUploadBufferReserve */
};

const uint8_t *kdc_offscreen_rom;
uint32_t kdc_offscreen_rom_mask;
uint32_t kdc_offscreen_resume;
uint8_t kdc_offscreen_frame;
uint16_t g_guest_resume_pc;

static uint16_t marks[BANKS][0x8000];
/* Recovered code by the PC it can start at. `frame_size` 0: GuestEnter tells it. */
static struct {
    GuestBody body;
    uint16_t resume;                 /* 0: at the routine's top */
    uint8_t frame_size, status;
    bool any_status;                 /* the body tests the register widths itself */
} bodies[MAX_BODIES];
static unsigned body_count;

static uint16_t *Mark(uint32_t pc)
{
    return (pc & 0x7f8000u) < 0x088000u && (pc & 0x8000u)
        ? &marks[pc >> 16 & 7][pc & 0x7fff] : NULL;
}

/* ---- Recovered code ----------------------------------------------------------------- */

#define ENTRY(pc, name) RecompReturn name(CpuState *cpu);
#define TABLE(name) extern const KdcRoutine name##_routines[]; extern const unsigned name##_routine_count;
#include "offscreen_entries.h"
#undef ENTRY
#undef TABLE

static void AddBody(uint32_t pc, GuestBody body, uint16_t resume, uint8_t frame_size, uint8_t status,
                    bool any_status)
{
    uint16_t *mark = Mark(pc);
    if (!mark || *mark & BODY || body_count == MAX_BODIES) return;
    bodies[body_count].body = body;
    bodies[body_count].resume = resume;
    bodies[body_count].frame_size = frame_size;
    bodies[body_count].status = status;
    bodies[body_count].any_status = any_status;
    *mark |= (uint16_t)++body_count;
}
static void AddTable(const KdcRoutine *routines, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) {
        const KdcRoutine *r = &routines[i];
        AddBody(r->pc, r->body, 0, r->frame_size, r->status, false);
        for (const uint32_t *at = r->resume; at && *at; ++at)
            AddBody((r->pc & 0xff0000u) | ResumePc(*at), r->body, ResumePc(*at), r->frame_size,
                    ResumeStatus(*at), false);
    }
}
static uint16_t WordAt(const CpuState *cpu, unsigned at)
{
    return (uint16_t)(cpu->ram[at] | cpu->ram[at + 1] << 8);
}
static void SetWord(CpuState *cpu, unsigned at, unsigned v)
{
    cpu->ram[at] = (uint8_t)v;
    cpu->ram[at + 1] = (uint8_t)(v >> 8);
}

/* Queueing sprites and laying them out takes most of a frame. It reads the game, feeds the
 * picture and does nothing else, so it is left out. BodyAt lets these run with 16-bit
 * registers only, as the originals do. They leave A, X, Y and the flags as they were, which
 * the originals do not: no caller may use what a draw leaves in them. */
static RecompReturn SkipJsl(CpuState *cpu)
{
    cpu->S += 3;
    return RECOMP_RETURN_NORMAL;
}
static RecompReturn SkipJsr(CpuState *cpu)
{
    cpu->S += 2;
    return RECOMP_RETURN_NORMAL;
}
/* KdcHleSpritePositionUpdate, and KdcHleSpriteDrawWorld and KdcHleSpriteDrawScreen, which begin
 * with it: move a task. */
static RecompReturn TaskMove(CpuState *cpu)
{
    LdxDp(cpu, 0xe5e2, DP_TASK);
    LdaAbsX(cpu, 0xe5e4, TASK_SCREEN_Y_FRACTION);
    Clc(cpu, 0xe5e7);
    AdcAbsX(cpu, 0xe5e8, TASK_VELOCITY_Y_FRACTION);
    StaAbsX(cpu, 0xe5eb, TASK_SCREEN_Y_FRACTION);
    LdaAbsX(cpu, 0xe5ee, TASK_SCREEN_Y);
    AdcAbsX(cpu, 0xe5f1, TASK_VELOCITY_Y);
    StaAbsX(cpu, 0xe5f4, TASK_SCREEN_Y);
    LdaAbsX(cpu, 0xe5f7, TASK_SCREEN_X_FRACTION);
    Clc(cpu, 0xe5fa);
    AdcAbsX(cpu, 0xe5fb, TASK_VELOCITY_X_FRACTION);
    StaAbsX(cpu, 0xe5fe, TASK_SCREEN_X_FRACTION);
    LdaAbsX(cpu, 0xe601, TASK_SCREEN_X);
    AdcAbsX(cpu, 0xe604, TASK_VELOCITY_X);
    StaAbsX(cpu, 0xe607, TASK_SCREEN_X);
    return SkipJsl(cpu);
}
static void AddBodies(void)
{
    if (body_count) return;
    /* The loops in which the main program waits for the vertical blank. */
    static const uint16_t waits[] = {
        FRAME_POLL, BLANK_POLL, SCREEN_SHOW_POLL, UPLOAD_QUEUE_POLL, UPLOAD_BUFFER_POLL,
    };
    for (unsigned i = 0; i < sizeof(waits) / sizeof(waits[0]); ++i) *Mark(0x800000u | waits[i]) |= WAIT;
    static const uint32_t jsl[] = {
        AT(KdcSpriteQueueEnqueueStaged), AT(KdcSpriteQueueEnqueue),
        AT(KdcHleSpriteDrawWorldCull), AT(KdcHleSpriteDrawScreenCull),
        AT(KdcHleSpriteSubmitWorld), AT(KdcHleSpriteSubmitScreen),
        AT(KdcHleCourseActorSubmit), AT(KdcHleCourseActorCull),
    }, jsr[] = {
        AT(KdcSpriteQueueConsumeBuckets), AT(KdcHleActorSpriteSubmit), AT(KdcHleActorSpriteCull),
    }, moves[] = {
        AT(KdcHleSpriteDrawWorld), AT(KdcHleSpriteDrawScreen), AT(KdcHleSpritePositionUpdate),
    };
    for (unsigned i = 0; i < sizeof(jsl) / sizeof(jsl[0]); ++i) AddBody(jsl[i], SkipJsl, 0, 3, 0, false);
    for (unsigned i = 0; i < sizeof(jsr) / sizeof(jsr[0]); ++i) AddBody(jsr[i], SkipJsr, 0, 2, 0, false);
    for (unsigned i = 0; i < 3; ++i) AddBody(moves[i], TaskMove, 0, 3, 0, false);
#define ENTRY(pc, name) AddBody(pc, name, 0, 0, 0, true);
#define TABLE(name) AddTable(name##_routines, name##_routine_count);
#include "offscreen_entries.h"
#undef ENTRY
#undef TABLE
}

/* The three bytes above a stack pointer; the stack wraps in bank 0. */
static uint32_t ReturnFrame(const CpuState *cpu, uint16_t stack)
{
    return (uint32_t)(cpu->ram[(uint16_t)(stack + 1)] | cpu->ram[(uint16_t)(stack + 2)] << 8 |
                      cpu->ram[(uint16_t)(stack + 3)] << 16);
}

/* 0: none. */
static unsigned BodyAt(const CpuState *cpu, uint32_t pc)
{
    const uint16_t *mark = Mark(pc);
    const unsigned number = mark ? *mark & BODY : 0;
    if (!number || number == WAIT || bodies[number - 1].any_status)
        return number == WAIT ? 0 : number;
    const uint8_t status = (uint8_t)((cpu->m_flag ? CPU_P_M : 0) | (cpu->x_flag ? CPU_P_X : 0));
    return status == bodies[number - 1].status && GuestNative(cpu) ? number : 0;
}
static RecompReturn RunBody(CpuState *cpu, unsigned number)
{
    g_guest_resume_pc = bodies[number - 1].resume;
    RecompReturn result = bodies[number - 1].body(cpu);
    if (bodies[number - 1].frame_size) kdc_offscreen_frame = bodies[number - 1].frame_size;
    return result;
}
bool KdcOffscreenSetRom(const uint8_t *image, size_t size)
{
    const bool usable = image && size && !(size & (size - 1));
    kdc_offscreen_rom = usable ? image : NULL;
    kdc_offscreen_rom_mask = usable ? (uint32_t)size - 1 : 0;
    if (usable) AddBodies();
    return usable;
}

bool KdcOffscreenWatch(const uint32_t *pcs, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) {
        const uint16_t *mark = Mark(pcs[i]);
        if (!mark || *mark & BODY) return false;
    }
    for (unsigned i = 0; i < count; ++i) *Mark(pcs[i]) |= WATCHED;
    return true;
}

/* ---- Registers --------------------------------------------------------------------- */

/* CpuState is the first member of the console it belongs to. */
static KdcOffscreen *Console(CpuState *cpu) { return (KdcOffscreen *)cpu; }

uint8_t KdcOffscreenRegisterRead(CpuState *cpu, uint16_t a)
{
    KdcOffscreen *c = Console(cpu);
    const uint32_t matrix = (uint32_t)((int16_t)c->matrix_a * (int8_t)c->matrix_b);
    switch (a) {
    case MPYL: return (uint8_t)matrix;
    case MPYL + 1: return (uint8_t)(matrix >> 8);
    case MPYL + 2: return (uint8_t)(matrix >> 16);
    case HVBJOY: return c->blanking ^= 0xc0;
    case RDDIVL: return (uint8_t)c->quotient;
    case RDDIVL + 1: return (uint8_t)(c->quotient >> 8);
    case RDMPYL: return (uint8_t)c->product;
    case RDMPYL + 1: return (uint8_t)(c->product >> 8);
    case JOY1L: case JOY2L: return (uint8_t)c->pads[(a - JOY1L) / 2];
    case JOY1L + 1: case JOY2L + 1: return (uint8_t)(c->pads[(a - (JOY1L + 1)) / 2] >> 8);
    }
    return a >= APU_COMMAND && a < 0x2180 ? c->ports[a & 3] : 0;
}

void KdcOffscreenRegisterWrite(CpuState *cpu, uint16_t a, uint8_t v)
{
    KdcOffscreen *c = Console(cpu);
    switch (a) {
    case M7A: c->matrix_a = (uint16_t)(v << 8 | c->matrix_latch); c->matrix_latch = v; return;
    case M7B: c->matrix_b = c->matrix_latch = v; return;
    case WRMPYA: c->factor = v; return;
    case WRMPYB: c->product = (uint16_t)(c->factor * v); c->quotient = v; return;
    case WRDIVL: c->dividend = (uint16_t)((c->dividend & 0xff00) | v); return;
    case WRDIVH: c->dividend = (uint16_t)((c->dividend & 0x00ff) | v << 8); return;
    case WRDIVB:
        c->quotient = v ? c->dividend / v : 0xffff;
        c->product = v ? c->dividend % v : c->dividend;
        return;
    }
    if (a >= APU_COMMAND && a < 0x2180) c->ports[a & 3] = v;
}

static void ApplyHorizon(CpuState *cpu)
{
    const uint16_t horizon = Console(cpu)->horizon;
    if (horizon && !WordAt(cpu, PREVIEW_KIND)) SetWord(cpu, STEP_LIMIT, horizon);
}

/* The length of the predicted path has been chosen. */
RecompReturn KdcFlowPredictionLength(CpuState *cpu)
{
    ApplyHorizon(cpu);
    SetWord(cpu, AIRBORNE, WordAt(cpu, SHOT_ROLLS) ^ 1);
    return KdcAimPreviewFollow(cpu);
}

static uint8_t Read(void *memory, uint32_t ea) { return BusRead(memory, ea); }
static void Write(void *memory, uint32_t ea, uint8_t v) { BusWrite(memory, ea, v); }
static bool ReadWord(void *memory, uint32_t low, uint32_t high, uint16_t *out)
{
    if (high != low + 1 || (low & 0x1fff) == 0x1fff) return false;
    const uint8_t *at = OffscreenRam(memory, low);
    if (!at) at = OffscreenRom(low);
    if (at) *out = (uint16_t)(at[0] | at[1] << 8);
    return at != NULL;
}
static bool WriteWord(void *memory, uint32_t low, uint32_t high, uint16_t v, bool reversed)
{
    (void)reversed;
    if (high != low + 1 || (low & 0x1fff) == 0x1fff) return false;
    uint8_t *at = OffscreenRam(memory, low);
    if (!at) return false;
    at[0] = (uint8_t)v;
    at[1] = (uint8_t)(v >> 8);
    return true;
}

/* ---- Interpreter ------------------------------------------------------------------ */

static void Enter(const KdcOffscreen *c, Interp816 *in)
{
    const CpuState *s = &c->cpu;
    in->a = s->A; in->x = s->X; in->y = s->Y; in->sp = s->S; in->dp = s->D; in->db = s->DB;
    in->c = s->_flag_C; in->z = s->_flag_Z; in->v = s->_flag_V; in->n = s->_flag_N;
    in->i = s->_flag_I; in->d = s->_flag_D; in->mf = s->m_flag; in->xf = s->x_flag;
    in->e = s->emulation;
    in->k = (uint8_t)(c->pc >> 16); in->pc = (uint16_t)c->pc;
}
static void Leave(KdcOffscreen *c, const Interp816 *in)
{
    CpuState *s = &c->cpu;
    s->A = in->a; s->X = in->x; s->Y = in->y; s->S = in->sp; s->D = in->dp; s->DB = in->db;
    s->PB = in->k;
    s->_flag_C = in->c; s->_flag_Z = in->z; s->_flag_V = in->v; s->_flag_N = in->n;
    s->_flag_I = in->i; s->_flag_D = in->d; s->m_flag = in->mf; s->x_flag = in->xf;
    s->emulation = in->e;
    cpu_mirrors_to_p(s);
    c->pc = (uint32_t)in->k << 16 | in->pc;
}

#ifdef KDC_OFFSCREEN_PROFILE
extern void OffscreenProfile(uint32_t pc);
#else
#define OffscreenProfile(pc) ((void)0)
#endif

typedef enum { RETURNED, WAITING, STUCK } RunEnd;

/* Run until the stack rises above `stack` or the main program waits for a frame. `waited`:
 * the first instruction belongs to a wait that is over. */
static RunEnd Run(KdcOffscreen *c, uint16_t stack, bool waited)
{
    Interp816 in = {.mem = &c->cpu, .read = Read, .write = Write,
                    .read_word = ReadWord, .write_word = WriteWord};
    CpuState *cpu = &c->cpu;
    Enter(c, &in);
    bool interpret = waited;         /* this instruction, whatever is recovered */
    while (c->steps && c->steps--) {
        const uint32_t pc = (uint32_t)in.k << 16 | in.pc;
        const uint16_t *mark = Mark(pc);
        if (mark && *mark && !interpret) {
            Leave(c, &in);
            if (*mark & WATCHED && c->watcher) {
                c->watcher(c->context, c, pc);
                Enter(c, &in);
            }
            if ((*mark & BODY) == WAIT) return WAITING;
            if (c->interpret && (pc & 0x7fffff) == (AT(KdcFlowPredictionLength) & 0x7fffff))
                ApplyHorizon(cpu);
            const unsigned number = c->interpret ? 0 : BodyAt(cpu, pc);
            if (number) {
                const RecompReturn result = RunBody(cpu, number);
                if (result != RECOMP_RETURN_NORMAL) {
                    c->pc = kdc_offscreen_resume;
                } else {
                    /* What the return has popped is still below the stack. */
                    const uint32_t frame = ReturnFrame(cpu, (uint16_t)(cpu->S - kdc_offscreen_frame));
                    const uint16_t at = (uint16_t)(frame + 1);
                    if (kdc_offscreen_frame == 3) cpu->PB = (uint8_t)(frame >> 16);
                    c->pc = (uint32_t)cpu->PB << 16 | at;
                }
                interpret = c->pc == pc && result != RECOMP_RETURN_NORMAL;
                Enter(c, &in);
                if (in.sp > stack) {
                    Leave(c, &in);
                    return RETURNED;
                }
                continue;
            }
        }
        interpret = false;
        OffscreenProfile(pc);
        interp816_runOpcode(&in);
        ++c->instructions;
        if (in.waiting || in.stopped) return STUCK;
        if (in.sp > stack) {
            Leave(c, &in);
            return RETURNED;
        }
    }
    return STUCK;
}

/* Where recovered code is missing or leaves off, the interpreter finishes the routine right
 * here, so that its callers need not leave theirs. */
RecompReturn KdcOffscreenCallBody(CpuState *cpu, uint32_t pc)
{
    KdcOffscreen *c = Console(cpu);
    const uint16_t stack = cpu->S;
    const uint32_t from = ReturnFrame(cpu, stack);
    const unsigned number = BodyAt(cpu, pc);
    c->pc = pc;
    if (number) {
        const RecompReturn result = RunBody(cpu, number);
        if (result == RECOMP_RETURN_NORMAL) return result;
        c->pc = kdc_offscreen_resume;
    }
    if (cpu->S <= stack && Run(c, stack, number && c->pc == pc) == STUCK) c->stuck = true;
    const unsigned size = (uint16_t)(cpu->S - stack);
    if ((uint16_t)(c->pc - 1) == (uint16_t)from &&
        (size == 2 || (size == 3 && c->pc >> 16 == from >> 16))) {
        kdc_offscreen_frame = (uint8_t)size;
        return RECOMP_RETURN_NORMAL;
    }
    /* It went somewhere else, or waits: so do its callers. */
    kdc_offscreen_resume = c->pc;
    return (RecompReturn)RECOMP_RETURN_LLE_UNWIND_BASE;
}

/* ---- Entry points ------------------------------------------------------------------ */

void KdcOffscreenBegin(KdcOffscreen *c, uint8_t *ram, const CpuState *cpu,
                       const uint8_t *work_ram, uint32_t pc)
{
    memset(c, 0, sizeof(*c));
    c->cpu = *cpu;
    c->cpu.ram = ram;
    if (ram != work_ram) memcpy(ram, work_ram, KDC_OFFSCREEN_RAM);
    c->pc = pc;
}

void KdcOffscreenCopy(KdcOffscreen *to, const KdcOffscreen *from)
{
    uint8_t *ram = to->cpu.ram;
    *to = *from;
    to->cpu.ram = ram;
    memcpy(ram, from->cpu.ram, KDC_OFFSCREEN_RAM);
}

/* Until the next frame wait; the stack of the main program is empty at $1FFF. */
static bool RunToWait(KdcOffscreen *c, bool waited, KdcOffscreenWatcher watcher, void *context)
{
    c->watcher = watcher;
    c->context = context;
    c->steps = STEPS;
    const RunEnd end = Run(c, 0xffff, waited);
    c->watcher = NULL;
    return end == WAITING && !c->stuck;
}

bool KdcOffscreenCall(KdcOffscreen *c)
{
    c->steps = STEPS;
    return kdc_offscreen_rom && Run(c, c->cpu.S, false) == RETURNED && !c->stuck;
}

bool KdcOffscreenFinishFrame(KdcOffscreen *c, KdcOffscreenWatcher watcher, void *context)
{
    return kdc_offscreen_rom && RunToWait(c, false, watcher, context);
}

static void Push(KdcOffscreen *c, uint8_t v) { c->cpu.ram[c->cpu.S--] = v; }

bool KdcOffscreenFrame(KdcOffscreen *c, KdcOffscreenWatcher watcher, void *context)
{
    const uint16_t *mark = Mark(c->pc);
    if (!kdc_offscreen_rom || !mark || (*mark & BODY) != WAIT) return false;
    const uint32_t wait = c->pc;
    const uint16_t stack = c->cpu.S;
    cpu_mirrors_to_p(&c->cpu);
    Push(c, (uint8_t)(wait >> 16));
    Push(c, (uint8_t)(wait >> 8));
    Push(c, (uint8_t)wait);
    Push(c, c->cpu.P);
    c->cpu._flag_I = 1;
    c->cpu._flag_D = 0;
    c->steps = STEPS;
    c->pc = (uint32_t)(kdc_offscreen_rom[NMI_VECTOR - 0x8000] |
                       kdc_offscreen_rom[NMI_VECTOR - 0x7fff] << 8);
    if (Run(c, (uint16_t)(stack - 1), false) != RETURNED || c->cpu.S != stack) return false;
    /* The poll now reads the flag that the handler has set. */
    return RunToWait(c, true, watcher, context);
}

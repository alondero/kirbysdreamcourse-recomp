#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu_state.h"
#include "flow_points.h"
#include "recovered_entries.h"
#include "snes/interp_bridge.h"

/* $80:1000 lies in recovered code; nothing else does. */
bool KdcRecoveredEntryActive(uint32_t pc) { return (pc & 0x7fffff) == 0x1000; }

static uint32_t hooked_pc;
static InterpPreOpcodeHook hook;
static unsigned hooks;
bool interp_bridge_add_pre_opcode_hook(uint32_t pc, InterpPreOpcodeHook fn)
{
    hooked_pc = pc; hook = fn; ++hooks;
    return true;
}
static uint32_t interpreter_redirect;
void interp_bridge_pre_opcode_redirect(uint32_t pc) { interpreter_redirect = pc; }

static char order[16];
static unsigned length;
static void First(CpuState *cpu, uint32_t pc) { (void)cpu; (void)pc; order[length++] = '1'; }
static void Second(CpuState *cpu, uint32_t pc) { (void)cpu; (void)pc; order[length++] = '2'; }
static void Skip(CpuState *cpu, uint32_t pc)
{
    (void)cpu; (void)pc;
    order[length++] = 's';
    KdcFlowRedirect(0x809999);
}
/* The CPU opponent's preview runs game code, and so other points, in a handler. */
static void SkipThenRunGame(CpuState *cpu, uint32_t pc)
{
    Skip(cpu, pc);
    assert(KdcFlowReach(cpu, 0x802000) == 0);
}
static void Expect(const char *want)
{
    order[length] = 0;
    if (strcmp(order, want)) { fprintf(stderr, "ran %s, expected %s\n", order, want); abort(); }
    length = 0;
}

int main(void)
{
    static CpuState cpu;
    assert(KdcFlowOn(0x801000, First) && KdcFlowOn(0x801000, Second));
    assert(hooks == 0 && KdcFlowInterpreterHooks() == 0);
    assert(KdcFlowReach(&cpu, 0x001000) == 0);
    Expect("12");
    assert(KdcFlowReach(&cpu, 0x801001) == 0);
    Expect("");

    /* Outside recovered code: one interpreter hook, however many handlers. */
    assert(KdcFlowOn(0x802000, First) && KdcFlowOn(0x802000, Second));
    assert(hooks == 1 && hooked_pc == 0x802000 && KdcFlowInterpreterHooks() == 1);
    hook(&cpu, 0x802000);
    Expect("12");
    assert(interpreter_redirect == 0);

    /* A redirect ends the point and does not leak into the next one. */
    assert(KdcFlowOn(0x803000, Skip) && KdcFlowOn(0x803000, First));
    hook(&cpu, 0x803000);
    Expect("s");
    assert(interpreter_redirect == 0x809999);
    assert(KdcFlowReach(&cpu, 0x801000) == 0);
    Expect("12");

    assert(KdcFlowOn(0x804000, SkipThenRunGame));
    if (KdcFlowReach(&cpu, 0x804000) != 0x809999) {
        fprintf(stderr, "a nested point lost the outer redirect\n");
        return 1;
    }
    Expect("s12");

    /* Inside a recovered routine the interpreter is hooked as well, which is no fault. */
    assert(!KdcFlowOnInside(0x801000, First));
    hooks = 0;
    const unsigned outside = KdcFlowInterpreterHooks();
    assert(KdcFlowOnInside(0x801004, First) && hooks == 1 && KdcFlowInterpreterHooks() == outside);
    assert(KdcFlowOnInside(0x801004, First));       /* again: still once */
    assert(KdcFlowReach(&cpu, 0x801004) == 0);
    Expect("1");

    KdcFlowClear();
    assert(KdcFlowInterpreterHooks() == 0 && KdcFlowReach(&cpu, 0x801000) == 0);
    Expect("");
    puts("flow points passed");
    return 0;
}

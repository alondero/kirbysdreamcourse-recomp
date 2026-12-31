#include "flow_points.h"

#include "cpu_state.h"
#include "recovered_entries.h"
#include "snes/interp_bridge.h"

enum { MAX_HANDLERS = 128 };
static struct {
    uint32_t pc;
    KdcFlowHandler handler;
} handlers[MAX_HANDLERS];
static unsigned handler_count, interpreter_hooks;
static uint32_t redirect;

static uint32_t Key(uint32_t pc) { return pc & 0x7fffffu; }

static void InterpretedReach(CpuState *cpu, uint32_t pc)
{
    uint32_t next = KdcFlowReach(cpu, pc);
    if (next) interp_bridge_pre_opcode_redirect(next);
}

/* The same handler twice at one point would run twice. */
static bool Registered(uint32_t pc, KdcFlowHandler handler)
{
    for (unsigned i = 0; i < handler_count; ++i)
        if (handlers[i].pc == Key(pc) && handlers[i].handler == handler) return true;
    return false;
}

bool KdcFlowOn(uint32_t pc, KdcFlowHandler handler)
{
    if (!handler) return false;
    if (Registered(pc, handler)) return true;
    if (handler_count >= MAX_HANDLERS) return false;
    bool known = false;
    for (unsigned i = 0; i < handler_count; ++i) known |= handlers[i].pc == Key(pc);
    if (!known && !KdcRecoveredEntryActive(pc)) {
        if (!interp_bridge_add_pre_opcode_hook(pc, InterpretedReach)) return false;
        ++interpreter_hooks;
    }
    handlers[handler_count].pc = Key(pc);
    handlers[handler_count++].handler = handler;
    return true;
}

bool KdcFlowOnInside(uint32_t pc, KdcFlowHandler handler)
{
    /* interp_bridge keeps one hook for each point. Not one of interpreter_hooks: those are the
     * points that recovered code should have reached itself, and the game does not start with any. */
    if (!handler || KdcRecoveredEntryActive(pc)) return false;
    if (Registered(pc, handler)) return true;
    if (handler_count >= MAX_HANDLERS || !interp_bridge_add_pre_opcode_hook(pc, InterpretedReach)) return false;
    handlers[handler_count].pc = Key(pc);
    handlers[handler_count++].handler = handler;
    return true;
}

void KdcFlowRedirect(uint32_t pc) { redirect = pc; }

uint32_t KdcFlowReach(CpuState *cpu, uint32_t pc)
{
    uint32_t outer = redirect;    /* a handler may run game code, and so nest */
    redirect = 0;
    for (unsigned i = 0; i < handler_count && !redirect; ++i)
        if (handlers[i].pc == Key(pc)) handlers[i].handler(cpu, pc);
    uint32_t next = redirect;
    redirect = outer;
    return next;
}

unsigned KdcFlowInterpreterHooks(void) { return interpreter_hooks; }

void KdcFlowClear(void)
{
    handler_count = interpreter_hooks = 0;
    redirect = 0;
}

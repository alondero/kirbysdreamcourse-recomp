/* A deadline that unwinds through recovered C must leave the CPU at the PC it
 * publishes. Host calls restore their caller's bank on the way out, so a nested
 * body once left PB behind. Runs the real bridge on its own suite's fakes. */
#define main bridge_suite_main
#include "bridge_test.c"
#undef main

static RecompReturn nested_body(CpuState *cpu) {
    cpu->master_cycles = 200;
    const RecompReturn result =
        interp_bridge_lle_master_deadline_reached(cpu)
            ? interp_bridge_lle_yield_unwind(cpu, 0x819234) : RECOMP_RETURN_NORMAL;
    cpu->PB = 0x80;             /* as cpu_dispatch_call_pc_pushed does */
    return result;
}

static int stopped_at(const char *name, uint32_t entry, uint32_t expected) {
    interp_bridge_set_master_deadline(100);
    (void)interp_bridge_run_until_quiescent(&g_c, entry);
    interp_bridge_set_master_deadline(0);
    const uint32_t resume = interp_bridge_lle_resume_pc();
    if (resume == expected && g_c.PB == (uint8_t)(expected >> 16)) return 0;
    printf("FAIL %s: resume=%06X PB=%02X, expected %06X\n", name, (unsigned)resume,
           g_c.PB, (unsigned)expected);
    return 1;
}

int main(void) {
    static const uint8_t call[] = {0x22, 0x00, 0x81, 0x00};     /* JSL $00:8100 */
    int failures = 0;
    RAM = calloc(1, MEMSZ);
    g_test_cart.type = CART_LOROM;
    g_test_snes.cart = &g_test_cart;

    init_cpu();
    g_c.PB = 0x80;
    if (!interp_bridge_add_recovered_entry(0x808000, 3, 0, nested_body)) return 1;
    failures += stopped_at("recovered body", 0x808000, 0x819234);
    interp_bridge_clear_recovered_entries();

    init_cpu();
    g_c.PB = 0x80;
    memcpy(RAM + 0x808000, call, sizeof(call));
    g_aot_deadline_unwind = 1;
    failures += stopped_at("compiled body", 0x808000, 0x008100);
    return failures != 0;
}

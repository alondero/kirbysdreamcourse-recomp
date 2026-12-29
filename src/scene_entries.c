/* Entry points of the C that tools/scene_lifter generates. Built only with that C. */
#include "scene_entries.h"

#include <stdio.h>
#include <stdlib.h>

/* These run inside the NMI, everything else outside. */
enum {
    NMI_BODY = AT(NmiHandler) & 0x7fffff, VBLANK_CALLBACK = AT(CourseMapVblank) & 0x7fffff,
};

/* Every PC at which a routine can be entered, sorted; found by the framework's pc. */
typedef struct EntryPoint {
    uint32_t pc;                 /* without the FastROM bit */
    uint16_t resume;             /* 0: the routine's top */
    uint8_t status;              /* M and X that its C is written for */
    const KdcRoutine *routine;
} EntryPoint;
static EntryPoint *s_points;
static unsigned s_point_count;

static int ByPc(const void *a, const void *b) {
    const uint32_t x = ((const EntryPoint *)a)->pc, y = ((const EntryPoint *)b)->pc;
    return (x > y) - (x < y);
}

static const EntryPoint *FindPoint(uint32_t pc) {
    pc &= 0x7fffffu;
    unsigned low = 0, high = s_point_count;
    while (low < high) {
        const unsigned middle = (low + high) / 2;
        if (s_points[middle].pc < pc) low = middle + 1;
        else high = middle;
    }
    return low < s_point_count && s_points[low].pc == pc ? &s_points[low] : NULL;
}

/* The one body the framework knows. It asks where it was entered. */
static RecompReturn RunScene(CpuState *cpu) {
    const uint32_t pc = interp_bridge_recovered_pc();
    const EntryPoint *point = FindPoint(pc);
    cpu_mirrors_to_p(cpu);
    if (!point || !GuestNative(cpu) || (cpu->P & (CPU_P_M | CPU_P_X)) != point->status)
        return GuestDecline(cpu, (uint16_t)pc);
    g_guest_resume_pc = point->resume;
    const RecompReturn result = GuestContinue(cpu, (uint16_t)pc, point->routine->body);
    if (result == RECOMP_RETURN_NORMAL && !point->routine->frame_size) {
        /* The interpreter would continue at an address read from the wrong bytes. */
        fprintf(stderr, "Recovered $%06X returned, but its table says that it never does\n", (unsigned)pc);
        abort();
    }
    return result;
}

/* Visit every entry point: {pc, resume, status, routine}. */
static unsigned Collect(EntryPoint *out) {
    unsigned n = 0;
    for (unsigned u = 0; u < kdc_scene_unit_count; ++u)
        for (unsigned i = 0; i < *kdc_scene_units[u].count; ++i) {
            const KdcRoutine *routine = &kdc_scene_units[u].routines[i];
            const uint32_t pc = routine->pc & 0x7fffffu;
            if (out) out[n] = (EntryPoint){ pc, 0, routine->status, routine };
            ++n;
            for (const uint32_t *at = routine->resume; at && *at; ++at, ++n)
                if (out) out[n] = (EntryPoint){ (pc & 0x7f0000u) | ResumePc(*at), ResumePc(*at),
                                                ResumeStatus(*at), routine };
        }
    return n;
}

void KdcSceneEntriesInstall(void (*add)(uint32_t pc, uint8_t frame_size, unsigned flags,
                                        InterpRecoveredBody body)) {
    if (!s_points) {
        s_point_count = Collect(NULL);
        s_points = malloc(s_point_count * sizeof(*s_points));
        if (!s_points) {
            fputs("Out of memory for the recovered scenes\n", stderr);
            abort();
        }
        (void)Collect(s_points);
        qsort(s_points, s_point_count, sizeof(*s_points), ByPc);
    }
    for (unsigned i = 0; i < s_point_count; ++i) {
        const uint32_t pc = s_points[i].pc;
        const uint8_t frame_size = s_points[i].routine->frame_size;
        add(pc, frame_size ? frame_size : 3,        /* the framework wants a size */
            pc == NMI_BODY || pc == VBLANK_CALLBACK ? INTERP_RECOVERED_IN_INTERRUPT : 0, RunScene);
    }
}

bool KdcSceneEntryActive(uint32_t pc) { return s_points && FindPoint(pc); }

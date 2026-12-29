#include "decomp_projection.h"

#include <stdbool.h>
#include <setjmp.h>

#include "decomp_guest.h"
#include "course_sprites.h"
#include "snes/snes.h"
#include "snes/snes_cycles.h"

extern Snes *g_snes;

#include "decomp_projection_support.h"
#include "decomp_scene_memory.h"

#define CH(pc, op, taken) ProjectionCharge(cpu, pc, op, taken)
#define LDA_DP(pc, dp) do { CH(pc, 0xa5, 0); ProjectionLda(cpu, ProjectionReadDp(cpu, dp)); } while (0)
#define STA_DP(pc, dp) do { CH(pc, 0x85, 0); ProjectionWriteDp(cpu, dp, cpu->A); } while (0)
#define LDA_ABS(pc, addr) do { CH(pc, 0xad, 0); ProjectionLda(cpu, ProjectionReadAbs(cpu, addr)); } while (0)
#define STA_ABS(pc, addr) do { CH(pc, 0x8d, 0); ProjectionWriteAbs(cpu, addr, cpu->A); } while (0)

static bool SupportedNativeBinary16(CpuState *cpu) {
    return !cpu->emulation && !cpu->_flag_D && !cpu->m_flag && !cpu->x_flag;
}

static RecompReturn FinishLongCall(CpuState *cpu, uint16 pc) {
    ProjectionBeamBoundary(cpu, pc);
    ProjectionChargeNoBoundary(cpu, pc, 0x6b, 0);
    (void)ProjectionPop16(cpu);
    (void)ProjectionPop8(cpu);
    (void)GuestDeadlineDue(cpu); /* the caller's next boundary yields */
    return RECOMP_RETURN_NORMAL;
}

/* $81:A5CC. The projected point is complete. */
static RecompReturn ProjectPositionReturn(CpuState *cpu) {
    ProjectionBeamBoundary(cpu, 0xa5cc);
    KdcObserveProjection(cpu, 0x810000u | 0xa5cc);
    return FinishLongCall(cpu, 0xa5cc);
}

static RecompReturn KdcProjectPositionImpl(CpuState *cpu) {
    LDA_DP(0xa4c6, 0x40);
    CH(0xa4c8, 0x18, 0); ProjectionSetCarry(cpu, 0);
    CH(0xa4c9, 0x65, 0); ProjectionAdc(cpu, ProjectionReadDp(cpu, 0x44));
    STA_DP(0xa4cb, 0x50);
    LDA_DP(0xa4cd, 0x42);
    CH(0xa4cf, 0x65, 0); ProjectionAdc(cpu, ProjectionReadDp(cpu, 0x46));

    static const uint16 x_rotate_pcs[5] = {0xa4d1, 0xa4d4, 0xa4d7, 0xa4da, 0xa4dd};
    for (unsigned i = 0; i < 5; ++i) {
        CH(x_rotate_pcs[i], 0x26, 0); ProjectionRolDp(cpu, 0x50);
        CH((uint16)(x_rotate_pcs[i] + 2), 0x2a, 0); ProjectionRolA(cpu);
    }

    CH(0xa4e0, 0x18, 0); ProjectionSetCarry(cpu, 0);
    CH(0xa4e1, 0x6d, 0); ProjectionAdc(cpu, ProjectionReadAbs(cpu, 0x8b9c));
    STA_ABS(0xa4e4, 0x6a82);
    LDA_DP(0xa4e7, 0x50);
    STA_ABS(0xa4e9, 0x6a80);

    LDA_DP(0xa4ec, 0x44);
    CH(0xa4ee, 0x38, 0); ProjectionSetCarry(cpu, 1);
    CH(0xa4ef, 0xe5, 0); ProjectionSbc(cpu, ProjectionReadDp(cpu, 0x40));
    STA_DP(0xa4f1, 0x50);
    LDA_DP(0xa4f3, 0x46);
    CH(0xa4f5, 0xe5, 0); ProjectionSbc(cpu, ProjectionReadDp(cpu, 0x42));

    static const uint16 y_rotate_pcs[4] = {0xa4f7, 0xa4fa, 0xa4fd, 0xa500};
    for (unsigned i = 0; i < 4; ++i) {
        CH(y_rotate_pcs[i], 0x26, 0); ProjectionRolDp(cpu, 0x50);
        CH((uint16)(y_rotate_pcs[i] + 2), 0x2a, 0); ProjectionRolA(cpu);
    }
    STA_DP(0xa503, 0x52);

    LDA_DP(0xa505, 0x49);
    CH(0xa507, 0x08, 0); ProjectionPush8(cpu, cpu->P);
    CH(0xa508, 0xe2, 0); ProjectionSep(cpu, CPU_P_M);
    CH(0xa50a, 0x30, cpu->_flag_N);
    if (!cpu->_flag_N) {
        LDA_DP(0xa50c, 0x48);
        STA_DP(0xa50e, 0x54);
        CH(0xa510, 0xc2, 0); ProjectionRep(cpu, CPU_P_M);
        LDA_DP(0xa512, 0x49);
        CH(0xa514, 0x80, 1);
    } else {
        CH(0xa516, 0xa9, 0); ProjectionLda(cpu, 1);
        CH(0xa518, 0x0c, 0); ProjectionTsbAbs(cpu, FELL_OUT);
        CH(0xa51b, 0xa9, 0); ProjectionLda(cpu, 0);
        CH(0xa51d, 0x38, 0); ProjectionSetCarry(cpu, 1);
        CH(0xa51e, 0xe5, 0); ProjectionSbc(cpu, ProjectionReadDp(cpu, 0x48));
        STA_DP(0xa520, 0x54);
        CH(0xa522, 0xc2, 0); ProjectionRep(cpu, CPU_P_M);
        CH(0xa524, 0xa9, 0); ProjectionLda(cpu, 0);
        CH(0xa527, 0xe5, 0); ProjectionSbc(cpu, ProjectionReadDp(cpu, 0x49));
    }

    CH(0xa529, 0xa2, 0); ProjectionLdx(cpu, 0x2d42);
    CH(0xa52c, 0xa8, 0); ProjectionTay(cpu);
    CH(0xa52d, 0xe2, 0); ProjectionSep(cpu, CPU_P_M);
    CH(0xa52f, 0x8f, 0); ProjectionWriteLong(cpu, M7A, cpu->A);
    CH(0xa533, 0xeb, 0); ProjectionXba(cpu);
    CH(0xa534, 0x8f, 0); ProjectionWriteLong(cpu, M7A, cpu->A);
    CH(0xa538, 0x8a, 0); ProjectionTxa(cpu);
    CH(0xa539, 0x8f, 0); ProjectionWriteLong(cpu, M7B, cpu->A);
    LDA_DP(0xa53d, 0x54);
    CH(0xa53f, 0xeb, 0); ProjectionXba(cpu);
    CH(0xa540, 0xa9, 0); ProjectionLda(cpu, 0x2d);
    CH(0xa542, 0xc2, 0); ProjectionRep(cpu, CPU_P_M);
    CH(0xa544, 0x8f, 0); ProjectionWriteLong(cpu, WRMPYA, cpu->A);

    CH(0xa548, 0xaf, 0); ProjectionLda(cpu, ProjectionReadLong(cpu, MPYL));
    STA_DP(0xa54c, 0x90);
    CH(0xa54e, 0xaf, 0); ProjectionLda(cpu, ProjectionReadLong(cpu, MPYM));
    CH(0xa552, 0x29, 0); ProjectionAnd(cpu, 0xff00);
    CH(0xa555, 0x10, !cpu->_flag_N);
    if (cpu->_flag_N) {
        CH(0xa557, 0x09, 0); ProjectionOra(cpu, 0x00ff);
    }
    CH(0xa55a, 0xeb, 0); ProjectionXba(cpu);
    STA_DP(0xa55b, 0x92);

    CH(0xa55d, 0x8a, 0); ProjectionTxa(cpu);
    CH(0xa55e, 0xeb, 0); ProjectionXba(cpu);
    CH(0xa55f, 0xe2, 0); ProjectionSep(cpu, CPU_P_M);
    CH(0xa561, 0x8f, 0); ProjectionWriteLong(cpu, M7B, cpu->A);
    CH(0xa565, 0xc2, 0); ProjectionRep(cpu, CPU_P_M);
    CH(0xa567, 0xaf, 0); ProjectionLda(cpu, ProjectionReadLong(cpu, MPYL));
    CH(0xa56b, 0x29, 0); ProjectionAnd(cpu, 0x00ff);
    CH(0xa56e, 0xeb, 0); ProjectionXba(cpu);
    CH(0xa56f, 0x18, 0); ProjectionSetCarry(cpu, 0);
    CH(0xa570, 0x65, 0); ProjectionAdc(cpu, ProjectionReadDp(cpu, 0x90));
    STA_DP(0xa572, 0x90);
    CH(0xa574, 0xaf, 0); ProjectionLda(cpu, ProjectionReadLong(cpu, MPYM));
    CH(0xa578, 0x65, 0); ProjectionAdc(cpu, ProjectionReadDp(cpu, 0x92));
    STA_DP(0xa57a, 0x92);

    CH(0xa57c, 0x8a, 0); ProjectionTxa(cpu);
    CH(0xa57d, 0x29, 0); ProjectionAnd(cpu, 0x0080);
    CH(0xa580, 0xf0, cpu->_flag_Z);
    if (!cpu->_flag_Z) {
        CH(0xa582, 0x98, 0); ProjectionTya(cpu);
        CH(0xa583, 0x18, 0); ProjectionSetCarry(cpu, 0);
        CH(0xa584, 0x65, 0); ProjectionAdc(cpu, ProjectionReadDp(cpu, 0x91));
        STA_DP(0xa586, 0x91);
        CH(0xa588, 0x90, !cpu->_flag_C);
        if (cpu->_flag_C) {
            CH(0xa58a, 0xe6, 0); ProjectionIncDp(cpu, 0x93);
        }
        CH(0xa58c, 0x98, 0); ProjectionTya(cpu);
        CH(0xa58d, 0x10, !cpu->_flag_N);
        if (cpu->_flag_N) {
            CH(0xa58f, 0xc6, 0); ProjectionDecDp(cpu, 0x93);
        }
    }

    CH(0xa591, 0xaf, 0); ProjectionLda(cpu, ProjectionReadLong(cpu, RDMPYL));
    CH(0xa595, 0x28, 0); cpu->P = ProjectionPop8(cpu); cpu_p_to_mirrors(cpu);
    CH(0xa596, 0x30, cpu->_flag_N);
    if (!cpu->_flag_N) {
        CH(0xa598, 0x18, 0); ProjectionSetCarry(cpu, 0);
        CH(0xa599, 0x65, 0); ProjectionAdc(cpu, ProjectionReadDp(cpu, 0x50));
        CH(0xa59b, 0x90, !cpu->_flag_C);
        if (cpu->_flag_C) {
            CH(0xa59d, 0xe6, 0); ProjectionIncDp(cpu, 0x52);
        }
        CH(0xa59f, 0x18, 0); ProjectionSetCarry(cpu, 0);
        CH(0xa5a0, 0x65, 0); ProjectionAdc(cpu, ProjectionReadDp(cpu, 0x90));
        STA_ABS(0xa5a2, 0x6a84);
        LDA_DP(0xa5a5, 0x52);
        CH(0xa5a7, 0x65, 0); ProjectionAdc(cpu, ProjectionReadDp(cpu, 0x92));
        CH(0xa5a9, 0x80, 1);
    } else {
        STA_DP(0xa5ab, 0x54);
        LDA_DP(0xa5ad, 0x50);
        CH(0xa5af, 0x38, 0); ProjectionSetCarry(cpu, 1);
        CH(0xa5b0, 0xe5, 0); ProjectionSbc(cpu, ProjectionReadDp(cpu, 0x54));
        CH(0xa5b2, 0xb0, cpu->_flag_C);
        if (!cpu->_flag_C) {
            CH(0xa5b4, 0xc6, 0); ProjectionDecDp(cpu, 0x52);
        }
        CH(0xa5b6, 0x38, 0); ProjectionSetCarry(cpu, 1);
        CH(0xa5b7, 0xe5, 0); ProjectionSbc(cpu, ProjectionReadDp(cpu, 0x90));
        STA_ABS(0xa5b9, 0x6a84);
        LDA_DP(0xa5bc, 0x52);
        CH(0xa5be, 0xe5, 0); ProjectionSbc(cpu, ProjectionReadDp(cpu, 0x92));
    }

    CH(0xa5c0, 0x38, 0); ProjectionSetCarry(cpu, 1);
    CH(0xa5c1, 0xed, 0); ProjectionSbc(cpu, ProjectionReadAbs(cpu, 0x8b9e));
    CH(0xa5c4, 0x18, 0); ProjectionSetCarry(cpu, 0);
    CH(0xa5c5, 0x6d, 0); ProjectionAdc(cpu, ProjectionReadAbs(cpu, COURSE_PIXEL_HEIGHT));
    CH(0xa5c8, 0xbb, 0); ProjectionTyx(cpu);
    CH(0xa5c9, 0x8d, 0); ProjectionWriteAbs(cpu, WORLD_Y, cpu->A);
    return ProjectPositionReturn(cpu);
}

static void ScanOcclusionRecords(CpuState *cpu) {
    CH(0xf593, 0xbd, 0); ProjectionLda(cpu, ProjectionReadAbsIndex(cpu, 0xa3b2, cpu->X));
    CH(0xf596, 0x29, 0); ProjectionAnd(cpu, 0x00ff);
    CH(0xf599, 0xa8, 0); ProjectionTay(cpu);
    CH(0xf59a, 0xe8, 0); ProjectionInx(cpu);
    CH(0xf59b, 0xe2, 0); ProjectionSep(cpu, CPU_P_M);
    for (;;) {
        LDA_ABS(0xf59d, 0xd9f2);
        CH(0xf5a0, 0xdd, 0); ProjectionCmp(cpu, ProjectionReadAbsIndex(cpu, 0xa3b2, cpu->X));
        int skip_record = cpu->_flag_N;
        CH(0xf5a3, 0x30, skip_record);
        int found = 0;
        if (!skip_record) {
            CH(0xf5a5, 0xdd, 0); ProjectionCmp(cpu, ProjectionReadAbsIndex(cpu, 0xa3b3, cpu->X));
            found = !cpu->_flag_C;
            CH(0xf5a8, 0x90, found);
        }
        if (found) break;
        CH(0xf5aa, 0x88, 0); ProjectionDey(cpu);
        CH(0xf5ab, 0xf0, cpu->_flag_Z);
        if (cpu->_flag_Z) {
            CH(0xf5b4, 0xa2, 0); ProjectionLdx(cpu, 0);
            break;
        }
        CH(0xf5ad, 0xe8, 0); ProjectionInx(cpu);
        CH(0xf5ae, 0xe8, 0); ProjectionInx(cpu);
        CH(0xf5af, 0xe8, 0); ProjectionInx(cpu);
        CH(0xf5b0, 0xe8, 0); ProjectionInx(cpu);
        CH(0xf5b1, 0xe8, 0); ProjectionInx(cpu);
        CH(0xf5b2, 0x80, 1);
    }
    CH(0xf5b7, 0xc2, 0); ProjectionRep(cpu, CPU_P_M);
    CH(0xf5b9, 0x60, 0);
    (void)ProjectionPop16(cpu);
}

static void FindOcclusionRecord(CpuState *cpu) {
    LDA_ABS(0xf571, 0xd9f0);
    CH(0xf574, 0x18, 0); ProjectionSetCarry(cpu, 0);
    CH(0xf575, 0x6d, 0); ProjectionAdc(cpu, ProjectionReadAbs(cpu, Y_FRACTION));
    LDA_ABS(0xf578, 0xd9f2);
    CH(0xf57b, 0x6d, 0); ProjectionAdc(cpu, ProjectionReadAbs(cpu, Y_CELL));
    CH(0xf57e, 0x0a, 0); ProjectionAslA(cpu);
    STA_DP(0xf57f, 0x04);
    CH(0xf581, 0x64, 0); ProjectionWriteDp(cpu, 0x08, 0);
    CH(0xf583, 0x64, 0); ProjectionWriteDp(cpu, 0x0a, 0);
    CH(0xf585, 0xa6, 0); ProjectionLdx(cpu, ProjectionReadDp(cpu, 0x04));
    CH(0xf587, 0xbd, 0); ProjectionLda(cpu, ProjectionReadAbsIndex(cpu, 0xa3b2, cpu->X));
    CH(0xf58a, 0x30, cpu->_flag_N);
    if (!cpu->_flag_N) {
        CH(0xf58c, 0xaa, 0); ProjectionTax(cpu);
        CH(0xf58d, 0x20, 0); ProjectionPush16(cpu, 0xf58f);
        ScanOcclusionRecords(cpu);
        CH(0xf590, 0x86, 0); ProjectionWriteDp(cpu, 0x08, cpu->X);
    }
    CH(0xf592, 0x60, 0);
    (void)ProjectionPop16(cpu);
}

static RecompReturn KdcTerrainOcclusionClassifyImpl(CpuState *cpu) {
    CH(0xf4fd, 0x9c, 0); ProjectionWriteAbs(cpu, 0xecdd, 0);
    CH(0xf500, 0xa9, 0); ProjectionLda(cpu, 3);
    STA_DP(0xf503, 0x0c);
    LDA_ABS(0xf505, 0xd9fa);
    CH(0xf508, 0x30, cpu->_flag_N);
    if (cpu->_flag_N) goto class_one;

    CH(0xf50a, 0xae, 0); ProjectionLdx(cpu, ProjectionReadAbs(cpu, SHAPE));
    CH(0xf50d, 0xd0, !cpu->_flag_Z);
    if (!cpu->_flag_Z) goto finish;

    CH(0xf50f, 0xae, 0); ProjectionLdx(cpu, ProjectionReadAbs(cpu, X_CELL));
    CH(0xf512, 0x30, cpu->_flag_N);
    if (cpu->_flag_N) goto class_one;

    CH(0xf514, 0xae, 0); ProjectionLdx(cpu, ProjectionReadAbs(cpu, Y_CELL));
    CH(0xf517, 0x30, cpu->_flag_N);
    if (cpu->_flag_N) goto finish;

    CH(0xf519, 0xec, 0); ProjectionCpx(cpu, ProjectionReadAbs(cpu, COURSE_HEIGHT));
    CH(0xf51c, 0x90, !cpu->_flag_C);
    if (!cpu->_flag_C) goto scan;

class_one:
    CH(0xf51e, 0xa9, 0); ProjectionLda(cpu, 1);
    STA_DP(0xf521, 0x0c);
    CH(0xf523, 0x80, 1);
    goto occluded;

scan:
    CH(0xf525, 0x20, 0); ProjectionPush16(cpu, 0xf527);
    FindOcclusionRecord(cpu);
    CH(0xf528, 0xa9, 0); ProjectionLda(cpu, 3);
    STA_DP(0xf52b, 0x0c);
    CH(0xf52d, 0xa4, 0); ProjectionLdy(cpu, ProjectionReadDp(cpu, 0x08));
    CH(0xf52f, 0xf0, cpu->_flag_Z);
    if (cpu->_flag_Z) goto finish;

    CH(0xf531, 0xb9, 0); ProjectionLda(cpu, ProjectionReadAbsIndex(cpu, 0xa3b4, cpu->Y));
    CH(0xf534, 0x29, 0); ProjectionAnd(cpu, 0x00ff);
    STA_DP(0xf537, 0x0c);
    CH(0xf539, 0xb9, 0); ProjectionLda(cpu, ProjectionReadAbsIndex(cpu, 0xa3b5, cpu->Y));
    CH(0xf53c, 0xaa, 0); ProjectionTax(cpu);
    CH(0xf53d, 0xbd, 0); ProjectionLda(cpu, ProjectionReadAbsIndex(cpu, 0x7390, cpu->X));
    CH(0xf540, 0x29, 0); ProjectionAnd(cpu, 0x00ff);
    CH(0xf543, 0x1a, 0); ProjectionIncA(cpu);
    CH(0xf544, 0x0a, 0); ProjectionAslA(cpu);
    CH(0xf545, 0xaa, 0); ProjectionTax(cpu);
    CH(0xf546, 0xbf, 0); ProjectionLda(cpu, ProjectionReadLongIndex(cpu, 0x8880c8, cpu->X));
    CH(0xf54a, 0xcd, 0); ProjectionCmp(cpu, ProjectionReadAbs(cpu, Z_LEVEL));
    CH(0xf54d, 0xd0, !cpu->_flag_Z);
    if (cpu->_flag_Z) {
        CH(0xf54f, 0xbf, 0); ProjectionLda(cpu, ProjectionReadLongIndex(cpu, 0x888000, cpu->X));
        CH(0xf553, 0xcd, 0); ProjectionCmp(cpu, ProjectionReadAbs(cpu, Z_FRACTION));
    }
    CH(0xf556, 0x90, !cpu->_flag_C);
    if (!cpu->_flag_C) goto visible;

occluded:
    CH(0xf558, 0xa9, 0); ProjectionLda(cpu, 9);
    STA_ABS(0xf55b, 0xda6c);
    CH(0xf55e, 0xee, 0); ProjectionIncAbs(cpu, 0xecdd);
    CH(0xf561, 0x80, 1);
    goto finish;

visible:
    CH(0xf563, 0xa9, 0); ProjectionLda(cpu, 3);
    STA_DP(0xf566, 0x0c);

finish:
    LDA_DP(0xf568, 0x0c);
    CH(0xf56a, 0xae, 0); ProjectionLdx(cpu, ProjectionReadAbs(cpu, LIVE_PLAYER));
    CH(0xf56d, 0x9d, 0); ProjectionWriteAbsIndex(cpu, 0xd96a, cpu->X, cpu->A);
    return FinishLongCall(cpu, 0xf570);
}

RecompReturn KdcHleProjectPosition(CpuState *cpu) {
    if (!SupportedNativeBinary16(cpu))
        return GuestRunOriginal(cpu, 0xa4c6, 3);
    return ProjectionRunProtected(cpu, KdcProjectPositionImpl);
}

RecompReturn KdcHleTerrainOcclusionClassify(CpuState *cpu) {
    if (!SupportedNativeBinary16(cpu))
        return GuestRunOriginal(cpu, 0xf4fd, 3);
    return ProjectionRunProtected(cpu, KdcTerrainOcclusionClassifyImpl);
}

RecompReturn KdcHleProjectPositionReturn(CpuState *cpu) {
    return ProjectionRunProtected(cpu, ProjectPositionReturn);
}

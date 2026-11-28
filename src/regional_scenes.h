#ifndef KDC_REGIONAL_SCENES_H
#define KDC_REGIONAL_SCENES_H

#include "rom_region.h"

int KdcParseRegionalArgs(int *argc, char **argv);
const char *KdcPrepareRegionalScenes(const uint8_t *data, size_t size, const char *path);
void KdcRegionalInstallHooks(void);
void KdcRegionalBeforeFrame(uint32_t *inputs);
void KdcRegionalReset(void);
void KdcRegionalStateLoaded(void);
bool KdcRegionalMixEnabled(void);
bool KdcRegionalBorrowed(void);
bool KdcRegionalSeeking(void);
bool KdcUseUsEnhancements(void);

#endif

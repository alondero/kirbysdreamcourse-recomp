#ifndef KDC_REGIONAL_SCENES_H
#define KDC_REGIONAL_SCENES_H

#include "rom_region.h"

struct Ppu;

int KdcParseRegionalArgs(int *argc, char **argv);
const char *KdcPrepareRegionalScenes(const uint8_t *data, size_t size, const char *path);
void KdcRegionalInstallHooks(void);
void KdcRegionalBeforeFrame(uint32_t *inputs);
void KdcRegionalReset(bool keep_gameplay_rom);
void KdcRegionalStateLoaded(void);
/* Returns the artwork's region. Restore the live palette and OAM after
 * drawing if that region differs from the active cartridge. */
KdcRomRegion KdcRegionalApplyTitleArt(struct Ppu *ppu);
void KdcRegionalRestoreTitleArt(struct Ppu *ppu);
bool KdcRegionalMixEnabled(void);
bool KdcRegionalBorrowed(void);
bool KdcRegionalSeeking(void);
bool KdcUseUsEnhancements(void);

#endif

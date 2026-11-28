#ifndef KDC_ROM_REGION_H
#define KDC_ROM_REGION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define KDC_JAPAN_ROM_FILE "Kirby Bowl (Japan).sfc"
#define KDC_JAPAN_ROM_SIZE 1310720u
#define KDC_JAPAN_ROM_SHA256 "6c59767463e3d210dc24b5b341cc13b4972b07cec6ba70863b9a5c0af3b3b40a"
#define KDC_USA_ROM_SIZE 1048576u

typedef enum {
    KDC_ROM_UNKNOWN,
    KDC_ROM_USA,
    KDC_ROM_JAPAN,
} KdcRomRegion;

enum { kKdcRomPathMax = 1024 };

typedef struct {
    bool enabled;
    KdcRomRegion title;
    KdcRomRegion intro;
    char companion[kKdcRomPathMax];
} KdcRegionSettings;

KdcRomRegion KdcIdentifyRom(const uint8_t *rom, size_t size);
KdcRomRegion KdcActiveRegion(void);
void KdcSetActiveRegion(KdcRomRegion region);
KdcRegionSettings KdcReadRegionSettings(void);

#endif

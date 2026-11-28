#include "rom_region.h"
#include "common/sha256.h"
#include "cpu_state.h"
#include "snesrecomp_rom_identity.h"

#include <stdio.h>
#include <string.h>

static KdcRomRegion active_region = KDC_ROM_USA;

KdcRomRegion KdcIdentifyRom(const uint8_t *rom, size_t size)
{
    if (!rom || (size != KDC_USA_ROM_SIZE && size != KDC_JAPAN_ROM_SIZE))
        return KDC_ROM_UNKNOWN;
    uint8_t digest[32];
    char hex[65];
    recompui_sha256_compute(rom, size, digest);
    for (unsigned i = 0; i < sizeof(digest); ++i)
        snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    if (size == KDC_USA_ROM_SIZE && !strcmp(hex, SNESRECOMP_ROM_EXPECTED_SHA256))
        return KDC_ROM_USA;
    if (size == KDC_JAPAN_ROM_SIZE && !strcmp(hex, KDC_JAPAN_ROM_SHA256))
        return KDC_ROM_JAPAN;
    return KDC_ROM_UNKNOWN;
}

KdcRomRegion KdcActiveRegion(void)
{
    return active_region;
}

void KdcSetActiveRegion(KdcRomRegion region)
{
    active_region = region;
    cpu_dispatch_set_enabled(region == KDC_ROM_USA);
}

#pragma once
/* Ink over a picture, or over a layer that is laid over the picture later. ARGB, alpha not
 * multiplied in. */
#include <stdint.h>

static inline unsigned KdcDiv255(unsigned v)
{
    v += 128u;
    return (v + (v >> 8)) >> 8;
}

static inline uint32_t KdcBlend(uint32_t background, uint32_t ink)
{
    const unsigned a = ink >> 24, under = background >> 24;
    if (a == 255u) return ink;
    if (!a) return background;
    if (under != 255u) {
        const unsigned left = KdcDiv255(under * (255u - a)), sum = a + left;
        uint32_t out = sum << 24;
        for (unsigned shift = 0; shift < 24; shift += 8)
            out |= (((ink >> shift & 255u) * a + (background >> shift & 255u) * left) / sum) << shift;
        return out;
    }
    uint32_t out = 0xff000000u;
    for (unsigned shift = 0; shift < 24; shift += 8)
        out |= KdcDiv255((ink >> shift & 255u) * a + (background >> shift & 255u) * (255u - a)) << shift;
    return out;
}

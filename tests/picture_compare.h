#ifndef KDC_PICTURE_COMPARE_H
#define KDC_PICTURE_COMPARE_H

/* How alike two pictures of 0xAARRGGBB pixels are. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct PictureMatch {
    double ssim;              /* of the luma, the mean over 8 x 8 windows */
    double mae;               /* the worst channel's, in levels */
    unsigned astray;          /* pixels whose colour is not among the reference's neighbours */
    unsigned pixels;
} PictureMatch;

static double PictureLuma(uint32_t c)
{
    return 0.299 * ((c >> 16) & 255) + 0.587 * ((c >> 8) & 255) + 0.114 * (c & 255);
}

/* Two rasterizers may give a pixel on an edge to one side or the other. Elsewhere, and between the
 * colours on the edge's two sides, there is nothing to choose: `slack` levels are for rounding. */
static PictureMatch MatchPictures(const uint32_t *is, const uint32_t *should, int width, int height, int stride,
                                  int slack)
{
    PictureMatch match = {.pixels = (unsigned)(width * height)};
    double total = 0, off[3] = {0};
    unsigned windows = 0;
    for (int y0 = 0; y0 + 8 <= height; y0 += 4)
        for (int x0 = 0; x0 + 8 <= width; x0 += 4) {
            double a = 0, b = 0, aa = 0, bb = 0, ab = 0;
            for (int y = y0; y < y0 + 8; ++y)
                for (int x = x0; x < x0 + 8; ++x) {
                    const double p = PictureLuma(is[y * stride + x]), q = PictureLuma(should[y * stride + x]);
                    a += p; b += q; aa += p * p; bb += q * q; ab += p * q;
                }
            a /= 64; b /= 64;
            const double va = aa / 64 - a * a, vb = bb / 64 - b * b, cov = ab / 64 - a * b;
            const double c1 = 6.5025, c2 = 58.5225;
            total += (2 * a * b + c1) * (2 * cov + c2) / ((a * a + b * b + c1) * (va + vb + c2));
            ++windows;
        }
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const uint32_t p = is[y * stride + x], q = should[y * stride + x];
            if (!((p ^ q) & 0xffffff)) continue;
            int outside = 0;
            for (int k = 0; k < 3; ++k) {
                const int shift = 8 * k, v = (int)((p >> shift) & 255);
                off[k] += abs(v - (int)((q >> shift) & 255));
                int low = 255, high = 0;
                for (int j = -1; j <= 1; ++j)
                    for (int i = -1; i <= 1; ++i) {
                        if (x + i < 0 || y + j < 0 || x + i >= width || y + j >= height) continue;
                        const int n = (int)((should[(y + j) * stride + x + i] >> shift) & 255);
                        if (n < low) low = n;
                        if (n > high) high = n;
                    }
                outside |= v < low - slack || v > high + slack;
            }
            match.astray += (unsigned)outside;
        }
    match.ssim = windows ? total / windows : 1;
    match.mae = fmax(off[0], fmax(off[1], off[2])) / match.pixels;
    return match;
}

#endif

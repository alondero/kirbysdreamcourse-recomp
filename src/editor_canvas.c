#include "editor_canvas.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "editor_font.inc"

static float Clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

uint32_t KdcCanvasMix(uint32_t a, uint32_t b, float t)
{
    uint32_t out = 0;
    t = Clamp01(t);
    for (int shift = 0; shift < 32; shift += 8) {
        float p = (float)(a >> shift & 255), q = (float)(b >> shift & 255);
        out |= (uint32_t)(p + (q - p) * t + 0.5f) << shift;
    }
    return out;
}

/* alpha is 0..256 */
static uint32_t Over(uint32_t under, uint32_t color, unsigned alpha)
{
    uint32_t rb = under & 0xff00ff, g = under & 0x00ff00;
    rb += (((color & 0xff00ff) - rb) * alpha) >> 8;
    g += (((color & 0x00ff00) - g) * alpha) >> 8;
    return 0xff000000u | (rb & 0xff00ff) | (g & 0x00ff00);
}

/* The same on premultiplied pixels, whose alpha counts too. */
static uint32_t OverLayer(uint32_t under, uint32_t color, unsigned alpha)
{
    if (alpha >= 256) return color | 0xff000000u;
    const unsigned keep = 256 - alpha;
    const uint32_t rb = ((under & 0xff00ff) * keep + (color & 0xff00ff) * alpha) >> 8 & 0xff00ff;
    const uint32_t ag = ((under >> 8 & 0xff00ff) * keep + ((color >> 8 & 0xff) | 0xff0000) * alpha) & 0xff00ff00;
    return rb | ag;
}

static void Blend(const KdcCanvas *c, uint32_t *pixel, uint32_t color, float coverage)
{
    if (coverage <= 0) return;
    unsigned a = color >> 24;
    a = (unsigned)((float)(a + (a >> 7)) * (coverage > 1 ? 1 : coverage) * (1 - c->fade) + 0.5f);
    if (a) *pixel = c->layer ? OverLayer(*pixel, color, a) : Over(*pixel, color, a);
}

typedef struct { int x0, x1, y0, y1; } Bounds;

static Bounds Visible(const KdcCanvas *c, float x0, float y0, float x1, float y1)
{
    if (c->clip_x1 > c->clip_x0) {
        if (x0 < c->clip_x0) x0 = c->clip_x0;
        if (x1 > c->clip_x1) x1 = c->clip_x1;
    }
    Bounds b = {(int)floorf(x0 / c->aspect), (int)ceilf(x1 / c->aspect),
                (int)floorf(y0), (int)ceilf(y1)};
    if (b.x0 < 0) b.x0 = 0;
    if (b.x1 > c->width) b.x1 = c->width;
    if (b.y0 < c->clip_y0) b.y0 = c->clip_y0;
    if (b.y1 > c->clip_y1) b.y1 = c->clip_y1;
    return b;
}

/* Signed distance to a rounded rectangle, negative inside. */
static float RoundedDistance(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    float dx = fabsf(px - cx) - hw + r, dy = fabsf(py - cy) - hh + r;
    float ox = dx > 0 ? dx : 0, oy = dy > 0 ? dy : 0;
    float inner = dx > dy ? dx : dy;
    return (ox || oy ? sqrtf(ox * ox + oy * oy) : 0) + (inner < 0 ? inner : 0) - r;
}

static float LimitRadius(float r, float w, float h)
{
    float limit = (w < h ? w : h) * 0.5f;
    return r > limit ? limit : r;
}

void KdcCanvasRect(KdcCanvas *c, float x, float y, float w, float h, float radius,
                   uint32_t top, uint32_t bottom)
{
    if (w <= 0 || h <= 0) return;
    float r = LimitRadius(radius, w, h);
    Bounds b = Visible(c, x - 1, y - 1, x + w + 1, y + h + 1);
    for (int py = b.y0; py < b.y1; ++py) {
        uint32_t color = top == bottom ? top : KdcCanvasMix(top, bottom, ((float)py + 0.5f - y) / h);
        uint32_t *row = c->pixels + (size_t)py * c->stride;
        float ly = (float)py + 0.5f;
        bool straight = ly > y + r + 1 && ly < y + h - r - 1;
        for (int px = b.x0; px < b.x1; ++px) {
            float lx = ((float)px + 0.5f) * c->aspect;
            float cover = straight && lx > x + 1 && lx < x + w - 1 ? 1 :
                Clamp01(0.5f - RoundedDistance(lx, ly, x + w * 0.5f, y + h * 0.5f,
                                               w * 0.5f, h * 0.5f, r));
            Blend(c, &row[px], color, cover);
        }
    }
}

void KdcCanvasEllipse(KdcCanvas *c, float x, float y, float rx, float ry, float angle,
                      uint32_t top, uint32_t bottom)
{
    if (rx <= 0 || ry <= 0) return;
    const float cosine = cosf(angle), sine = sinf(angle);
    const float w = hypotf(rx * cosine, ry * sine), h = hypotf(rx * sine, ry * cosine);
    const Bounds b = Visible(c, x - w - 1, y - h - 1, x + w + 1, y + h + 1);
    for (int py = b.y0; py < b.y1; ++py) {
        const float dy = (float)py + 0.5f - y;
        const uint32_t color = top == bottom ? top : KdcCanvasMix(top, bottom, (dy + h) / (2 * h));
        uint32_t *row = c->pixels + (size_t)py * c->stride;
        for (int px = b.x0; px < b.x1; ++px) {
            const float dx = ((float)px + 0.5f) * c->aspect - x;
            const float u = (dx * cosine + dy * sine) / rx, v = (dy * cosine - dx * sine) / ry;
            const float at = sqrtf(u * u + v * v), slope = hypotf(u / rx, v / ry);
            /* The distance to the edge, to first order. */
            Blend(c, &row[px], color, slope > 0 ? Clamp01(0.5f - (at - 1) * at / slope) : 1);
        }
    }
}

void KdcCanvasSoftEllipse(KdcCanvas *c, float x, float y, float rx, float ry, float inner, uint32_t color)
{
    enum { STEPS = 64 };
    if (rx <= 0 || ry <= 0 || inner >= 1) return;
    /* As if many ellipses lay on each other, the next a little smaller. */
    float cover[STEPS + 1];
    const float clear = 1 - (float)(color >> 24) / 255;
    for (int i = 0; i <= STEPS; ++i) cover[i] = 1 - powf(clear, (float)i / STEPS);
    const Bounds b = Visible(c, x - rx, y - ry, x + rx, y + ry);
    for (int py = b.y0; py < b.y1; ++py) {
        const float v = ((float)py + 0.5f - y) / ry;
        uint32_t *row = c->pixels + (size_t)py * c->stride;
        for (int px = b.x0; px < b.x1; ++px) {
            const float u = (((float)px + 0.5f) * c->aspect - x) / rx;
            const float far = u * u + v * v;
            if (far >= 1) continue;
            const float at = Clamp01((1 - sqrtf(far)) / (1 - inner)) * STEPS;
            const int step = at >= STEPS ? STEPS - 1 : (int)at;
            Blend(c, &row[px], color | 0xff000000u, cover[step] + (cover[step + 1] - cover[step]) * (at - (float)step));
        }
    }
}

void KdcCanvasFrame(KdcCanvas *c, float x, float y, float w, float h, float radius,
                    float thickness, uint32_t color)
{
    if (w <= 0 || h <= 0) return;
    float r = LimitRadius(radius, w, h);
    Bounds b = Visible(c, x - 1, y - 1, x + w + 1, y + h + 1);
    float edge = r > thickness ? r : thickness;
    for (int py = b.y0; py < b.y1; ++py) {
        uint32_t *row = c->pixels + (size_t)py * c->stride;
        float ly = (float)py + 0.5f;
        bool middle = ly > y + edge + 1 && ly < y + h - edge - 1;
        for (int px = b.x0; px < b.x1; ++px) {
            float lx = ((float)px + 0.5f) * c->aspect;
            if (middle && lx > x + thickness + 1 && lx < x + w - thickness - 1) {
                int skip = (int)((x + w - thickness - 1) / c->aspect) - 1;
                if (skip > px) { px = skip; continue; }
            }
            float d = RoundedDistance(lx, ly, x + w * 0.5f, y + h * 0.5f, w * 0.5f, h * 0.5f, r);
            Blend(c, &row[px], color, Clamp01(0.5f - d) * Clamp01(d + thickness + 0.5f));
        }
    }
}

void KdcCanvasShadow(KdcCanvas *c, float x, float y, float w, float h, float radius,
                     float blur, uint32_t color)
{
    float r = LimitRadius(radius, w, h);
    Bounds b = Visible(c, x - blur, y - blur, x + w + blur, y + h + blur);
    for (int py = b.y0; py < b.y1; ++py) {
        uint32_t *row = c->pixels + (size_t)py * c->stride;
        for (int px = b.x0; px < b.x1; ++px) {
            float d = RoundedDistance(((float)px + 0.5f) * c->aspect, (float)py + 0.5f,
                                      x + w * 0.5f, y + h * 0.5f, w * 0.5f, h * 0.5f, r);
            float t = Clamp01(0.5f - d / (2 * blur));
            Blend(c, &row[px], color, t * t * (3 - 2 * t));
        }
    }
}

void KdcCanvasLine(KdcCanvas *c, float x0, float y0, float x1, float y1,
                   float thickness, uint32_t color)
{
    float half = thickness * 0.5f;
    Bounds b = Visible(c, fminf(x0, x1) - half - 1, fminf(y0, y1) - half - 1,
                       fmaxf(x0, x1) + half + 1, fmaxf(y0, y1) + half + 1);
    float dx = x1 - x0, dy = y1 - y0, length = dx * dx + dy * dy;
    for (int py = b.y0; py < b.y1; ++py) {
        uint32_t *row = c->pixels + (size_t)py * c->stride;
        for (int px = b.x0; px < b.x1; ++px) {
            float lx = ((float)px + 0.5f) * c->aspect - x0, ly = (float)py + 0.5f - y0;
            float t = length > 0 ? Clamp01((lx * dx + ly * dy) / length) : 0;
            float ex = lx - t * dx, ey = ly - t * dy, d2 = ex * ex + ey * ey;
            if (d2 > (half + 1) * (half + 1)) continue;
            Blend(c, &row[px], color, Clamp01(half + 0.5f - sqrtf(d2)));
        }
    }
}

void KdcCanvasArc(KdcCanvas *c, float x, float y, float radius, float a0, float a1,
                  float thickness, uint32_t color)
{
    float half = thickness * 0.5f, mid = (a0 + a1) * 0.5f, reach = (a1 - a0) * 0.5f;
    Bounds b = Visible(c, x - radius - half - 1, y - radius - half - 1,
                       x + radius + half + 1, y + radius + half + 1);
    float ex0 = x + radius * cosf(a0), ey0 = y + radius * sinf(a0);
    float ex1 = x + radius * cosf(a1), ey1 = y + radius * sinf(a1);
    for (int py = b.y0; py < b.y1; ++py) {
        uint32_t *row = c->pixels + (size_t)py * c->stride;
        for (int px = b.x0; px < b.x1; ++px) {
            float lx = ((float)px + 0.5f) * c->aspect, ly = (float)py + 0.5f;
            float d = fabsf(hypotf(lx - x, ly - y) - radius);
            if (d > half + 1 && d < radius - half - 1) continue;
            if (fabsf(remainderf(atan2f(ly - y, lx - x) - mid, 6.2831853f)) > reach)
                d = fminf(hypotf(lx - ex0, ly - ey0), hypotf(lx - ex1, ly - ey1));
            Blend(c, &row[px], color, Clamp01(half + 0.5f - d));
        }
    }
}

void KdcCanvasTriangle(KdcCanvas *c, float x0, float y0, float x1, float y1,
                       float x2, float y2, uint32_t color)
{
    if ((x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0) < 0) {
        float t = x1; x1 = x2; x2 = t;
        t = y1; y1 = y2; y2 = t;
    }
    const float ax[] = {x0, x1, x2}, ay[] = {y0, y1, y2};
    float nx[3], ny[3], nd[3];
    for (int i = 0; i < 3; ++i) {
        int j = (i + 1) % 3;
        float ex = ax[j] - ax[i], ey = ay[j] - ay[i], length = hypotf(ex, ey);
        if (length <= 0) return;
        nx[i] = -ey / length;
        ny[i] = ex / length;
        nd[i] = -(nx[i] * ax[i] + ny[i] * ay[i]);
    }
    Bounds b = Visible(c, fminf(x0, fminf(x1, x2)) - 1, fminf(y0, fminf(y1, y2)) - 1,
                       fmaxf(x0, fmaxf(x1, x2)) + 1, fmaxf(y0, fmaxf(y1, y2)) + 1);
    for (int py = b.y0; py < b.y1; ++py) {
        uint32_t *row = c->pixels + (size_t)py * c->stride;
        for (int px = b.x0; px < b.x1; ++px) {
            float lx = ((float)px + 0.5f) * c->aspect, ly = (float)py + 0.5f, d = 1;
            for (int i = 0; i < 3; ++i) d = fminf(d, nx[i] * lx + ny[i] * ly + nd[i] + 0.5f);
            Blend(c, &row[px], color, Clamp01(d));
        }
    }
}

bool KdcImageInit(KdcImage *image, uint32_t *pixels, int width, int height)
{
    memset(image, 0, sizeof(*image));
    if (!pixels || width < 1 || height < 1) return false;
    image->width = width;
    image->height = height;
    image->levels[0] = pixels;
    for (int level = 1; level < KDC_IMAGE_LEVELS; ++level) {
        int pw = (width + (1 << (level - 1)) - 1) >> (level - 1);
        int ph = (height + (1 << (level - 1)) - 1) >> (level - 1);
        int w = (pw + 1) / 2, h = (ph + 1) / 2;
        const uint32_t *from = image->levels[level - 1];
        uint32_t *to = malloc((size_t)w * h * sizeof(*to));
        if (!to) {
            KdcImageFree(image);
            return false;
        }
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uint32_t rb = 0x20002, ag = 0x20002;
                for (int i = 0; i < 4; ++i) {
                    int sx = 2 * x + (i & 1), sy = 2 * y + (i >> 1);
                    if (sx >= pw || sy >= ph) continue;
                    uint32_t p = from[(size_t)sy * pw + sx];
                    rb += p & 0xff00ff;
                    ag += p >> 8 & 0xff00ff;
                }
                to[(size_t)y * w + x] = (rb >> 2 & 0xff00ff) | (ag >> 2 & 0xff00ff) << 8;
            }
        image->levels[level] = to;
    }
    return true;
}

void KdcImageFree(KdcImage *image)
{
    for (int i = 0; i < KDC_IMAGE_LEVELS; ++i) free(image->levels[i]);
    memset(image, 0, sizeof(*image));
}

static uint32_t Texel(const uint32_t *pixels, int w, int h, int x, int y)
{
    return x < 0 || y < 0 || x >= w || y >= h ? 0 : pixels[(size_t)y * w + x];
}

void KdcCanvasImage(KdcCanvas *c, const KdcImage *image, float x, float y,
                    float scale_x, float scale_y, float alpha)
{
    alpha *= 1 - c->fade;
    if (!image->levels[0] || scale_x <= 0 || scale_y <= 0) return;
    int level = 0;
    float bigger = scale_x > scale_y ? scale_x : scale_y;
    while (level + 1 < KDC_IMAGE_LEVELS && image->levels[level + 1] && bigger * (float)(2 << level) <= 1.01f) ++level;
    int w = (image->width + (1 << level) - 1) >> level;
    int h = (image->height + (1 << level) - 1) >> level;
    const uint32_t *pixels = image->levels[level];
    float step_x = 1 / (scale_x * (float)(1 << level)), step_y = 1 / (scale_y * (float)(1 << level));
    float left = x - image->anchor_x * scale_x, top = y - image->anchor_y * scale_y;
    Bounds b = Visible(c, (left - 1) * c->aspect, top - 1,
                       (left + (float)image->width * scale_x + 1) * c->aspect,
                       top + (float)image->height * scale_y + 1);
    unsigned opacity = (unsigned)(Clamp01(alpha) * 256 + 0.5f);
    for (int py = b.y0; py < b.y1; ++py) {
        uint32_t *row = c->pixels + (size_t)py * c->stride;
        float sy = ((float)py + 0.5f - top) * step_y - 0.5f;
        int iy = (int)floorf(sy);
        unsigned fy = (unsigned)((sy - (float)iy) * 256);
        for (int px = b.x0; px < b.x1; ++px) {
            float sx = ((float)px + 0.5f - left) * step_x - 0.5f;
            int ix = (int)floorf(sx);
            unsigned fx = (unsigned)((sx - (float)ix) * 256);
            uint32_t p[4] = {Texel(pixels, w, h, ix, iy), Texel(pixels, w, h, ix + 1, iy),
                             Texel(pixels, w, h, ix, iy + 1), Texel(pixels, w, h, ix + 1, iy + 1)};
            if (!(p[0] | p[1] | p[2] | p[3])) continue;
            unsigned weight[4] = {(256 - fx) * (256 - fy) >> 8, fx * (256 - fy) >> 8,
                                  (256 - fx) * fy >> 8, 0};
            weight[3] = 256 - weight[0] - weight[1] - weight[2];
            uint32_t rb = 0, ag = 0;
            for (int i = 0; i < 4; ++i) {
                rb += (p[i] & 0xff00ff) * weight[i] >> 8 & 0xff00ff;
                ag += (p[i] >> 8 & 0xff00ff) * weight[i] >> 8 & 0xff00ff;
            }
            if (opacity < 256) {
                rb = rb * opacity >> 8 & 0xff00ff;
                ag = ag * opacity >> 8 & 0xff00ff;
            }
            unsigned a = ag >> 16, keep = 256 - a - (a >> 7);
            uint32_t under = row[px];
            uint32_t lo = ((under & 0xff00ff) * keep >> 8 & 0xff00ff) + rb;
            uint32_t hi = ((under >> 8 & 0xff) * keep >> 8) + (ag & 0xff);
            if ((lo & 0x1ff) > 255) lo = (lo & 0xffff0000u) | 255;
            if ((lo >> 16) > 255) lo = (lo & 0xffff) | 0xff0000;
            uint32_t alpha_out = 255;
            if (c->layer) {
                alpha_out = ((under >> 24) * keep >> 8) + a;
                if (alpha_out > 255) alpha_out = 255;
            }
            row[px] = alpha_out << 24 | lo | (hi > 255 ? 255 : hi) << 8;
        }
    }
}

float KdcCanvasTextWidth(const char *text, float size)
{
    float width = 0;
    for (; *text; ++text) {
        unsigned g = (unsigned char)*text;
        width += font_glyphs[g < 32 || g > 126 ? '?' - 32 : g - 32].advance;
    }
    return width * size / kFontEm;
}

void KdcCanvasText(KdcCanvas *c, float x, float y, float size, const char *text, uint32_t color)
{
    KdcCanvasTextWider(c, x, y, size, 0, text, color);
}

void KdcCanvasTextWider(KdcCanvas *c, float x, float y, float size, float wider, const char *text, uint32_t color)
{
    float scale = size / kFontEm;
    /* The field changes by 127 over kFontSpread texels of `scale` units. */
    float distance = kFontSpread * scale / 127.0f;
    for (; *text; ++text) {
        unsigned code = (unsigned char)*text;
        unsigned g = code < 32 || code > 126 ? '?' - 32 : code - 32;
        int w = font_glyphs[g].w, h = font_glyphs[g].h;
        if (w) {
            const uint8_t *field = font_field + font_glyphs[g].at;
            float left = x + font_glyphs[g].x * scale, top = y + font_glyphs[g].y * scale;
            Bounds b = Visible(c, left, top, left + (float)w * scale, top + (float)h * scale);
            for (int py = b.y0; py < b.y1; ++py) {
                uint32_t *row = c->pixels + (size_t)py * c->stride;
                float sy = ((float)py + 0.5f - top) / scale - 0.5f;
                int iy = (int)floorf(sy);
                float fy = sy - (float)iy;
                int y0 = iy < 0 ? 0 : iy, y1 = iy + 1 >= h ? h - 1 : iy + 1;
                for (int px = b.x0; px < b.x1; ++px) {
                    float sx = (((float)px + 0.5f) * c->aspect - left) / scale - 0.5f;
                    int ix = (int)floorf(sx);
                    float fx = sx - (float)ix;
                    int x0 = ix < 0 ? 0 : ix, x1 = ix + 1 >= w ? w - 1 : ix + 1;
                    if (x0 >= w || y0 >= h) continue;
                    float a = field[y0 * w + x0], p = field[y0 * w + x1];
                    float q = field[y1 * w + x0], r = field[y1 * w + x1];
                    float value = (a + (p - a) * fx) * (1 - fy) + (q + (r - q) * fx) * fy;
                    Blend(c, &row[px], color, Clamp01((value - 128) * distance + wider + 0.5f));
                }
            }
        }
        x += font_glyphs[g].advance * scale;
    }
}

void KdcCanvasTextCentered(KdcCanvas *c, float x, float y, float size, const char *text,
                           uint32_t color)
{
    KdcCanvasText(c, x - KdcCanvasTextWidth(text, size) * 0.5f, y, size, text, color);
}

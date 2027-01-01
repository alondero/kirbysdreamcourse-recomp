#ifndef KDC_EDITOR_CANVAS_H
#define KDC_EDITOR_CANVAS_H

#include <stdbool.h>
#include <stdint.h>

/* Antialiased drawing for the hole editor and for what lies over the window. Coordinates are square logical
 * units: `height` rows high, with `aspect` correcting the console's pixel
 * shape so circles and lettering are not stretched when it is presented. */
typedef struct {
    uint32_t *pixels; /* 0xAARRGGBB: opaque, or premultiplied with `layer` */
    int stride, width, height;
    float aspect; /* presented width of a pixel relative to its height */
    int clip_y0, clip_y1; /* rows this canvas may write; allows parallel bands */
    float clip_x0, clip_x1; /* logical columns; clip_x1 <= clip_x0 means everything */
    bool layer; /* the picture starts transparent and is laid over another one */
    float fade; /* 0 draws fully, 1 nothing */
} KdcCanvas;

/* Premultiplied ARGB with halved copies for clean reduction. */
enum { KDC_IMAGE_LEVELS = 5 };
typedef struct {
    int width, height; /* level 0 */
    float anchor_x, anchor_y;
    uint32_t *levels[KDC_IMAGE_LEVELS];
} KdcImage;

/* Takes ownership of premultiplied level 0 (malloc). */
bool KdcImageInit(KdcImage *image, uint32_t *pixels, int width, int height);
void KdcImageFree(KdcImage *image);

uint32_t KdcCanvasMix(uint32_t a, uint32_t b, float t);
/* Colours are straight-alpha ARGB. */
void KdcCanvasRect(KdcCanvas *c, float x, float y, float w, float h, float radius,
                   uint32_t top, uint32_t bottom);
/* Around its middle, turned clockwise by `angle` in radians. */
void KdcCanvasEllipse(KdcCanvas *c, float x, float y, float rx, float ry, float angle,
                      uint32_t top, uint32_t bottom);
/* A level ellipse that is `color` up to `inner` of its radius and from there fades out towards its edge. */
void KdcCanvasSoftEllipse(KdcCanvas *c, float x, float y, float rx, float ry, float inner, uint32_t color);
void KdcCanvasFrame(KdcCanvas *c, float x, float y, float w, float h, float radius,
                    float thickness, uint32_t color);
void KdcCanvasShadow(KdcCanvas *c, float x, float y, float w, float h, float radius,
                     float blur, uint32_t color);
void KdcCanvasLine(KdcCanvas *c, float x0, float y0, float x1, float y1,
                   float thickness, uint32_t color);
/* An arc from angle a0 to a1 in radians, clockwise on screen. */
void KdcCanvasArc(KdcCanvas *c, float x, float y, float radius, float a0, float a1,
                  float thickness, uint32_t color);
void KdcCanvasTriangle(KdcCanvas *c, float x0, float y0, float x1, float y1,
                       float x2, float y2, uint32_t color);
/* scale_x and scale_y are surface pixels per image pixel; x and y place the
 * image's anchor in surface pixels. */
void KdcCanvasImage(KdcCanvas *c, const KdcImage *image, float x, float y,
                    float scale_x, float scale_y, float alpha);

/* y is the top of the line box; size is the em height. */
float KdcCanvasTextWidth(const char *text, float size);
void KdcCanvasText(KdcCanvas *c, float x, float y, float size, const char *text, uint32_t color);
/* Letters that are `wider` pixels thicker on every side, for what lies around them. Up to an eighth of their size. */
void KdcCanvasTextWider(KdcCanvas *c, float x, float y, float size, float wider, const char *text, uint32_t color);
void KdcCanvasTextCentered(KdcCanvas *c, float x, float y, float size, const char *text,
                           uint32_t color);

#endif

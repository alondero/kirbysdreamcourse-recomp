#include "../src/course_orbit.c"
#include <assert.h>
#include <float.h>

Snes *g_snes;
uint8_t g_ram[0x20000];

bool KdcIsCourse(const Ppu *ppu) { (void)ppu; return true; }
bool KdcIsSoloFinale(const Ppu *ppu, const uint8_t *ram) { (void)ppu; (void)ram; return false; }
bool KdcHdEnabled(void) { return true; }
bool KdcHdPackAvailable(void) { return false; }
uint64_t KdcHdPackRevision(void) { return 0; }
bool KdcHdPackTile(const PpuHdTileQuery *q, uint32_t *pixels)
{ (void)q; (void)pixels; return false; }
bool KdcHudActive(const Ppu *ppu) { (void)ppu; return false; }
bool KdcHudHidden(void) { return false; }
bool KdcHudOverlayPixel(const Ppu *ppu, int x, int y)
{ (void)ppu; (void)x; (void)y; return false; }
bool KdcHudSample(const Ppu *ppu, unsigned layer, int x, int y,
                  uint16_t *tile, int *px, int *py, void *context)
{ (void)ppu; (void)layer; (void)x; (void)y; (void)tile; (void)px; (void)py; (void)context; return false; }
int KdcHudPortraitShift(const Ppu *ppu, int x, int y, uint16_t attributes)
{ (void)ppu; (void)x; (void)y; (void)attributes; return 0; }
void KdcVisitOrbitSprites(const Ppu *ppu, const uint8_t *ram,
                         KdcOrbitSpriteVisitor visitor, void *context)
{ (void)ppu; (void)ram; (void)visitor; (void)context; }

static int failures;
#define EXPECT(c) do { if (!(c)) { fprintf(stderr, "line %d: %s", __LINE__, #c); fputc(10, stderr); ++failures; } } while (0)

static const uint32_t red = 0xffff0000, green = 0xff00ff00;
static uint8_t texels[16];
static uint32_t colors[16];
static float owner_depth[16];
static uint32_t pixels[4];
static float depth[4];

static Face RectFace(int right, double u0, double u_step,
                     double source0, double source_step)
{
    Face face = {0};
    face.left = 0;
    face.right = right;
    face.top = 0;
    face.bottom = 0;
    for (unsigned k = 0; k < 3; ++k) face.weight[k][2] = 1;
    face.depth[2] = 1;
    face.u[0] = u_step;
    face.u[2] = u0;
    face.v[2] = 0.5;
    face.source_depth[0] = source_step;
    face.source_depth[2] = source0;
    face.sharp_u = face.sharp_v = 1;
    face.color = green;
    face.depth_tolerance = 1.5;
    face.textured = true;
    return face;
}

static void DrawFace(Face *face)
{
    for (unsigned i = 0; i < 4; ++i) {
        pixels[i] = 0;
        depth[i] = -FLT_MAX;
    }
    uint32_t band_faces[1] = {0};
    unsigned band_offset[2] = {0, 1};
    Texture texture = {
        .texels = texels, .stride = 4, .width = 4, .height = 4,
        .scale = 1, .colors = colors,
    };
    Render render = {
        .pixels = (uint8_t *)pixels, .pitch = sizeof(pixels), .width = 4, .height = 1,
        .scale = 1, .depth = depth, .texture = texture, .smooth = true, .samples = 1,
        .faces = face, .band_faces = band_faces, .band_offset = band_offset, .band_count = 1,
    };
    TerrainRows(&render, 0, 0, 1);
}

int main(void)
{
    for (unsigned i = 0; i < 16; ++i) texels[i] = 1;
    colors[1] = red;
    mesh.owner_depth = owner_depth;
    mesh.owner_width = mesh.owner_height = 4;
    mesh.owner_left = mesh.owner_top = 0;
    mesh.owner_valid = true;

    for (unsigned i = 0; i < 16; ++i) owner_depth[i] = 10;
    owner_depth[0] = owner_depth[4] = 0;
    Face boundary = RectFace(0, 1.0, 0, 4.0, 0);
    DrawFace(&boundary);
    const unsigned r = (pixels[0] >> 16) & 255;
    const unsigned g = (pixels[0] >> 8) & 255;
    const unsigned b = pixels[0] & 255;
    EXPECT(r > 32 && r < 224);
    EXPECT(g > 32 && g < 224);
    EXPECT(b < 32);

    for (unsigned i = 0; i < 16; ++i) owner_depth[i] = 10;
    Face cached = RectFace(1, 0.5, 0.5, 9.0, -1.0);
    DrawFace(&cached);
    EXPECT(pixels[0] == red);
    EXPECT(pixels[1] == green);
    return failures != 0;
}

/* The display shader presets on a synthetic frame, through the presenter's own preset renderer.
 * Usage: shader_presets_gpu_test DIRECTORY PRESET... */
#include "desktop/glsl_shader.h"
#include "config.h"
#include "gl_fixture.h"

#include <float.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { WIDTH = 684, HEIGHT = 448, STRIDE = 8 };
#define INTERFACE 3.0e38f
#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while (0)

Config g_config;
void Die(const char *error) { fprintf(stderr, "%s\n", error); exit(1); }

static uint32_t input[HEIGHT][WIDTH];
static float depths[HEIGHT][WIDTH];
static uint8_t output[HEIGHT][WIDTH][4];
static unsigned color, depth, target, target_fbo, vao;

static unsigned Texture(void)
{
    unsigned id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return id;
}

/* Output rows come out as input rows. */
static void Run(GlslShader *shader, bool with_depth)
{
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, WIDTH, HEIGHT, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, input);
    glBindTexture(GL_TEXTURE_2D, depth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, WIDTH, HEIGHT, 0, GL_RED, GL_FLOAT, depths);
    glBindVertexArray(vao);
    glBindFramebuffer(GL_FRAMEBUFFER, target_fbo);
    GlTextureWithSize frame = {color, WIDTH, HEIGHT};
    GlslShader_SetDepth(shader, with_depth ? depth : 0, 100, 1.0f / HEIGHT);
    GlslShader_Render(shader, &frame, 0, 0, WIDTH, HEIGHT);
    CHECK(glGetError() == GL_NO_ERROR);
    static uint8_t rows[HEIGHT][WIDTH][4];
    glReadPixels(0, 0, WIDTH, HEIGHT, GL_RGBA, GL_UNSIGNED_BYTE, rows);
    for (unsigned y = 0; y < HEIGHT; ++y) memcpy(output[y], rows[HEIGHT - 1 - y], sizeof(output[y]));
}

static double In(int x, int y)
{
    const uint32_t c = input[y][x];
    return 0.299 * ((c >> 16) & 255) + 0.587 * ((c >> 8) & 255) + 0.114 * (c & 255);
}
static double Out(int x, int y)
{
    return 0.299 * output[y][x][0] + 0.587 * output[y][x][1] + 0.114 * output[y][x][2];
}

static double Variance(double (*at)(int, int), int x0, int y0, int x1, int y1)
{
    double sum = 0, square = 0;
    const double n = (double)(x1 - x0) * (y1 - y0);
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) { const double v = at(x, y); sum += v; square += v * v; }
    return square / n - (sum / n) * (sum / n);
}
static double Mean(double (*at)(int, int), int x0, int y0, int x1, int y1)
{
    double sum = 0;
    for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) sum += at(x, y);
    return sum / ((double)(x1 - x0) * (y1 - y0));
}

/* A checked plane that recedes: nearest at the bottom, in focus across the middle. */
static void Checks(void)
{
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            const bool on = ((x / STRIDE) ^ (y / STRIDE)) & 1;
            input[y][x] = on ? 0xffa0a0a0 : 0xff505050;
            depths[y][x] = 100 + 3.0f * (y - HEIGHT / 2);
        }
}

static void DioramaCrisp(GlslShader *shader)
{
    /* A highlight in the dark. */
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 0; x < WIDTH; ++x) {
            const bool lamp = x >= 330 && x < 354 && y >= 212 && y < 236;
            input[y][x] = lamp ? 0xffffffff : 0xff0c0c0c;
            depths[y][x] = 100;
        }
    Run(shader, true);
    const double halo = Mean(Out, 356, 214, 362, 234) - Mean(In, 356, 214, 362, 234);
    const double dark = Mean(Out, 40, 40, 200, 160) - Mean(In, 40, 40, 200, 160);
    fprintf(stderr, "crisp: halo %+.2f, dark %+.2f\n", halo, dark);
    CHECK(halo > 1 && fabs(dark) < 0.5);
    /* The interface neither glows nor changes. */
    for (int y = 0; y < HEIGHT; ++y) for (int x = 0; x < WIDTH; ++x) depths[y][x] = INTERFACE;
    Run(shader, true);
    for (int y = 0; y < HEIGHT; ++y) for (int x = 0; x < WIDTH; ++x) CHECK(fabs(Out(x, y) - In(x, y)) < 1);
}

static void ToyTiltShift(GlslShader *shader)
{
    Checks();
    /* A panel of the interface at the bottom, where the course is far out of focus. */
    for (int y = 400; y < 440; ++y) for (int x = 80; x < 600; ++x) depths[y][x] = INTERFACE;
    Run(shader, true);
    const int m = HEIGHT / 2;
#define RATIO(x0, y0, x1, y1) (Variance(Out, x0, y0, x1, y1) / Variance(In, x0, y0, x1, y1))
    const double focus = RATIO(200, m - 16, 480, m + 16), far = RATIO(200, 0, 480, 48);
    const double near = RATIO(200, 340, 480, 388), panel = RATIO(88, 408, 592, 432);
    fprintf(stderr, "tilt: focus %.3f, far %.3f, near %.3f, interface %.3f\n", focus, far, near, panel);
    CHECK(focus > 0.95 && panel > 0.95 && far < 0.5 && near < 0.5);
    for (int y = 402; y < 438; ++y) for (int x = 82; x < 598; ++x) CHECK(fabs(Out(x, y) - In(x, y)) < 1);
    /* Without a depth nothing says what is the interface: all of it stays sharp. */
    Run(shader, false);
    const double band = RATIO(200, m - 16, 480, m + 16), top = RATIO(200, 0, 480, 32);
    const double bottom = RATIO(200, HEIGHT - 32, 480, HEIGHT);
    fprintf(stderr, "tilt without depth: middle %.3f, top %.3f, bottom %.3f\n", band, top, bottom);
    CHECK(band > 0.95 && top > 0.9 && bottom > 0.9);         /* the corners are darker */
}

int main(int argc, char **argv)
{
    CHECK(argc > 2);
    OpenGlFixture(3, 3);
    color = Texture();
    depth = Texture();
    target = Texture();
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, WIDTH, HEIGHT, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenFramebuffers(1, &target_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, target_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
    glGenVertexArrays(1, &vao);
    g_config.linear_filtering = true;
    for (int i = 2; i < argc; ++i) {
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s.glslp", argv[1], argv[i]);
        glBindVertexArray(vao);
        GlslShader *shader = GlslShader_CreateFromFile(path);
        if (!shader) { fprintf(stderr, "%s does not load\n", path); return 1; }
        CHECK(glGetError() == GL_NO_ERROR);
        Checks();
        Run(shader, true);
        CHECK(Mean(Out, 0, 0, WIDTH, HEIGHT) > 20);     /* a picture, not black */
        if (!strcmp(argv[i], "diorama-crisp")) DioramaCrisp(shader);
        if (!strcmp(argv[i], "toy-tilt-shift")) ToyTiltShift(shader);
        GlslShader_Destroy(shader);
        printf("%s ok\n", argv[i]);
    }
    CloseGlFixture();
    return 0;
}

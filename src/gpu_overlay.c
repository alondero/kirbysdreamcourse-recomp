#include "gpu_overlay.h"

#include "gl_core_3_1.h"
#include "hd_gpu.h"

#include <stdbool.h>
#include <stdio.h>

static const char kFragment[] = "#version 330 core\n"
    "uniform sampler2D picture;\n"
    "uniform ivec2 origin;\n"
    "layout(location = 0) out vec4 color;\n"
    "layout(location = 1) out float depth;\n"
    "void main() {\n"
    "    vec4 ink = texelFetch(picture, ivec2(gl_FragCoord.xy) - origin, 0);\n"
    "    if (ink.a == 0.0) discard;\n"
    "    color = ink;\n"
    "    depth = 3.0e38;\n"
    "}\n";

static GLuint program, framebuffer, vao, picture;
static GLint origin;
static int held_width, held_height;
static uint64_t held;
static bool failed;

static bool Init(void)
{
    if (program) return true;
    if (failed) return false;
    program = KdcGlProgram(kFragment);
    if (!program) { failed = true; return false; }
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "picture"), 0);
    origin = glGetUniformLocation(program, "origin");
    glUseProgram(0);
    glGenVertexArrays(1, &vao);
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &picture);
    return true;
}

unsigned KdcGpuFlatDepth(void)
{
    static unsigned texture;
    if (!texture) {
        const float interface = 3.0e38f;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, 1, 1, 0, GL_RED, GL_FLOAT, &interface);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    return texture;
}

int KdcGpuOverlay(unsigned texture, unsigned depth, int frame_width, int frame_height,
                  const uint32_t *pixels, int x, int y, int w, int h, uint64_t revision)
{
    if (!texture || w <= 0 || h <= 0 || x < 0 || y < 0 || x + w > frame_width ||
        y + h > frame_height || !Init()) return 0;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, frame_width);
    const uint32_t *first = pixels + (size_t)y * frame_width + x;
    if (w != held_width || h != held_height) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, first);
        held_width = w;
        held_height = h;
    } else if (!revision || revision != held) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, first);
    }
    held = revision;
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);

    GLint previous_vao;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previous_vao);
    const GLboolean dither = glIsEnabled(GL_DITHER), blend = glIsEnabled(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, depth, 0);
    static const GLenum targets[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(depth ? 2 : 1, targets);
    glViewport(x, y, w, h);
    glDisable(GL_DITHER);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glEnablei(GL_BLEND, 0);
    glDisablei(GL_BLEND, 1);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(program);
    glUniform2i(origin, x, y);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glUseProgram(0);
    glBindVertexArray((GLuint)previous_vao);
    if (dither) glEnable(GL_DITHER);
    if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, texture);
    return glGetError() == GL_NO_ERROR;
}

int KdcGpuRead(unsigned texture, int width, int height, uint32_t *pixels)
{
    if (!texture || !Init()) return 0;
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, 0, 0);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glReadPixels(0, 0, width, height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, pixels);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return glGetError() == GL_NO_ERROR;
}

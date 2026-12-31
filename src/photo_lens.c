/* Depth of field for photo mode: a second pass over the course's picture and its depth.
 * docs/photo-and-flyover.md. */
#include "photo_mode.h"

#include "course_orbit.h"
#include "gl_state.h"
#include "hd_gpu.h"

#include <math.h>
#include <stdio.h>

static const char kFragment[] = "#version 330 core\n"
    "uniform sampler2D picture;\n"
    "uniform sampler2D depths;\n"
    "uniform float focus, across, strength;\n"
    "layout(location = 0) out vec4 color;\n"
    /* Pixels of blur at a point. The sky has no depth, and is far away. */
    "float circle(ivec2 at) {\n"
    "    float d = texelFetch(depths, at, 0).r;\n"
    "    if (d > 1.0e37) return 0.0;\n"
    "    float off = clamp(abs(d - focus) * across - 0.07, 0.0, 1.1);\n"
    "    return strength * off;\n"
    "}\n"
    "void main() {\n"
    "    ivec2 size = textureSize(picture, 0), at = ivec2(gl_FragCoord.xy);\n"
    "    float own = circle(at), mine = texelFetch(depths, at, 0).r;\n"
    "    vec3 sum = texelFetch(picture, at, 0).rgb;\n"
    "    float weight = 1.0, turn = 0.0;\n"
    /* Points on a spiral. One that is nearer than this spreads by its own blur; one that is
     * farther counts only as far as this point is itself blurred, so sharp edges stay sharp. */
    "    for (int i = 1; i <= 72; ++i) {\n"
    "        turn += 2.39996323;\n"
    "        float r = sqrt(float(i) / 72.0) * strength * 1.1;\n"
    "        ivec2 there = clamp(at + ivec2(round(vec2(cos(turn), sin(turn)) * r)), ivec2(0), size - 1);\n"
    "        float theirs = circle(there), d = texelFetch(depths, there, 0).r;\n"
    "        if (d > 1.0e37) continue;\n"
    "        float reach = d > mine ? theirs : min(theirs, own);\n"
    "        float share = smoothstep(r - 1.0, r + 1.0, reach);\n"
    "        sum += texelFetch(picture, there, 0).rgb * share;\n"
    "        weight += share;\n"
    "    }\n"
    "    color = vec4(sum / weight, 1.0);\n"
    "}\n";

unsigned KdcPhotoLens(unsigned picture, unsigned depth, int width, int height)
{
    static GLuint program, framebuffer, vao, target;
    static GLint focus, across, strength;
    static int target_width, target_height;
    static bool failed;
    const KdcPhotoView *view = KdcPhotoCurrentView();
    if (!KdcPhotoOpened() || !picture || !depth || !view->blur || failed) return picture;
    if (!program) {
        program = KdcGlProgram(kFragment);
        if (!program) { failed = true; return picture; }
        glUseProgram(program);
        glUniform1i(glGetUniformLocation(program, "picture"), 0);
        glUniform1i(glGetUniformLocation(program, "depths"), 1);
        focus = glGetUniformLocation(program, "focus");
        across = glGetUniformLocation(program, "across");
        strength = glGetUniformLocation(program, "strength");
        glGenVertexArrays(1, &vao);
        glGenFramebuffers(1, &framebuffer);
        glGenTextures(1, &target);
        glUseProgram(0);
    }
    const KdcGlState before = KdcGlSave();
    GLint unit;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    glActiveTexture(GL_TEXTURE0);
    if (width != target_width || height != target_height) {
        glBindTexture(GL_TEXTURE_2D, target);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        target_width = width;
        target_height = height;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target, 0);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        fputs("Photo mode: no blur on this graphics card\n", stderr);
        failed = true;
        glActiveTexture((GLenum)unit);
        KdcGlRestore(&before);
        return picture;
    }
    for (unsigned i = 0; i < 5; ++i) glDisable(kKdcGlCaps[i]);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, depth);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, picture);
    double middle, scale;
    KdcOrbitFocus(&middle, &scale);
    glUseProgram(program);
    glUniform1f(across, (float)scale);
    glUniform1f(focus, (float)(middle + view->focus / 100.0 * (scale > 0 ? 1.2 / scale : 0)));
    glUniform1f(strength, (float)(height * 0.028 * view->blur / 100));
    glBindVertexArray(vao);
    /* In bands, so that no single draw keeps a slow graphics card for long. */
    enum { BANDS = 8 };
    for (int i = 0; i < BANDS; ++i) {
        const int from = height * i / BANDS, to = height * (i + 1) / BANDS;
        glViewport(0, from, width, to - from);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glFlush();
    }
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture((GLenum)unit);
    KdcGlRestore(&before);
    return target;
}

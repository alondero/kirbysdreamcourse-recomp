#pragma once
/* What our passes change of the OpenGL state that they share with the host's presenter. */
#include "gl_core_3_1.h"

#ifndef GL_TIME_ELAPSED
#define GL_TIME_ELAPSED 0x88BF      /* OpenGL 3.3, or ARB_timer_query */
#endif

typedef struct KdcGlState {
    GLint draw, read, vao, viewport[4], depth_func, blend[4];
    GLint stencil_mask;
    GLboolean depth_mask, enabled[5];
} KdcGlState;

static const GLenum kKdcGlCaps[5] = {GL_DITHER, GL_DEPTH_TEST, GL_BLEND, GL_CULL_FACE, GL_SCISSOR_TEST};

static inline KdcGlState KdcGlSave(void)
{
    KdcGlState s;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &s.draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &s.read);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &s.vao);
    glGetIntegerv(GL_VIEWPORT, s.viewport);
    glGetIntegerv(GL_DEPTH_FUNC, &s.depth_func);
    glGetIntegerv(GL_BLEND_SRC_RGB, &s.blend[0]);
    glGetIntegerv(GL_BLEND_DST_RGB, &s.blend[1]);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &s.blend[2]);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &s.blend[3]);
    glGetIntegerv(GL_STENCIL_WRITEMASK, &s.stencil_mask);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &s.depth_mask);
    for (unsigned i = 0; i < 5; ++i) s.enabled[i] = glIsEnabled(kKdcGlCaps[i]);
    return s;
}

/* Leaves no program in use. */
static inline void KdcGlRestore(const KdcGlState *s)
{
    glUseProgram(0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)s->draw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)s->read);
    glBindVertexArray((GLuint)s->vao);
    glViewport(s->viewport[0], s->viewport[1], s->viewport[2], s->viewport[3]);
    glDepthFunc((GLenum)s->depth_func);
    glBlendFuncSeparate((GLenum)s->blend[0], (GLenum)s->blend[1], (GLenum)s->blend[2], (GLenum)s->blend[3]);
    glStencilMask((GLuint)s->stencil_mask);
    glDepthMask(s->depth_mask);
    for (unsigned i = 0; i < 5; ++i)
        if (s->enabled[i]) glEnable(kKdcGlCaps[i]); else glDisable(kKdcGlCaps[i]);
}

/* One picture off a framebuffer's first attachment. */
static inline void KdcGlReadPixels(GLint row_length, int width, int height, void *pixels)
{
    GLint alignment, length;
    glGetIntegerv(GL_PACK_ALIGNMENT, &alignment);
    glGetIntegerv(GL_PACK_ROW_LENGTH, &length);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, row_length);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glReadPixels(0, 0, width, height, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, pixels);
    glPixelStorei(GL_PACK_ALIGNMENT, alignment);
    glPixelStorei(GL_PACK_ROW_LENGTH, length);
}

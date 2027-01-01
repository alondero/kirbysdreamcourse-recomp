#ifndef KDC_GL_FIXTURE_H
#define KDC_GL_FIXTURE_H

#include "gl_core_3_1.h"
#include "desktop/sdl_compat.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static SDL_Window *gpu_window;
static SDL_GLContext gpu_context;

static void SetGlAttribute(SDL_GLAttr attribute, int value)
{
#if SNESRECOMP_SDL3
    assert(SDL_GL_SetAttribute(attribute, value));
#else
    assert(SDL_GL_SetAttribute(attribute, value) == 0);
#endif
}

/* What the driver has against a call: undefined behaviour and errors, not advice about speed. */
static unsigned gl_complaints;
static void CODEGEN_FUNCPTR GlComplaint(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length,
                                 const GLchar *text, const void *context)
{
    (void)source; (void)id; (void)severity; (void)length; (void)context;
    if (type != 0x824C && type != 0x824E) return;        /* GL_DEBUG_TYPE_ERROR, _UNDEFINED_BEHAVIOR */
    if (gl_complaints++ < 10) fprintf(stderr, "OpenGL complains: %s\n", text);
}

static void WatchGl(void)
{
    typedef void (CODEGEN_FUNCPTR *Callback)(GLenum, GLenum, GLuint, GLenum, GLsizei, const GLchar *, const void *);
    void (CODEGEN_FUNCPTR *watch)(Callback, const void *) = NULL;
    void *found = (void *)SDL_GL_GetProcAddress("glDebugMessageCallbackKHR");
    if (!found) found = (void *)SDL_GL_GetProcAddress("glDebugMessageCallback");
    assert(found);
    memcpy(&watch, &found, sizeof(watch));
    glEnable(0x8242);                                     /* GL_DEBUG_OUTPUT_SYNCHRONOUS */
    glEnable(0x92E0);                                     /* GL_DEBUG_OUTPUT */
    watch(GlComplaint, NULL);
}

static bool gl_embedded;            /* OpenGL ES instead, set before OpenGlFixture */

static void OpenGlFixture(int major, int minor)
{
    if (gl_embedded) { major = 3; minor = 0; }
    assert(snesrecomp_sdl_init(SDL_INIT_VIDEO));
    SetGlAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                   gl_embedded ? SDL_GL_CONTEXT_PROFILE_ES : SDL_GL_CONTEXT_PROFILE_CORE);
    SetGlAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, major);
    SetGlAttribute(SDL_GL_CONTEXT_MINOR_VERSION, minor);
    gpu_window = snesrecomp_sdl_create_window("Renderer differential fixture", 256, 224,
                                             SDL_WINDOW_HIDDEN | SDL_WINDOW_OPENGL);
    assert(gpu_window);
    gpu_context = SDL_GL_CreateContext(gpu_window);
    assert(gpu_context);
    ogl_LoadFunctions();
    if (gl_embedded) assert(!strncmp((const char *)glGetString(GL_VERSION), "OpenGL ES 3", 11));
    else assert(ogl_IsVersionGEQ(major, minor));
}

static void CloseGlFixture(void)
{
#if SNESRECOMP_SDL3
    SDL_GL_DestroyContext(gpu_context);
#else
    SDL_GL_DeleteContext(gpu_context);
#endif
    SDL_DestroyWindow(gpu_window);
    SDL_Quit();
}

#endif

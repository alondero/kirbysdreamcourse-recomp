/* The course on the GPU's own rasterizer: triangles in a buffer that is filled once for each map,
 * a depth buffer that everything of the course shares, smooth edges, and levels of detail. Single
 * precision only, so OpenGL 3.3 and OpenGL ES 3.0 run the same shaders. docs/hd-performance.md. */
#include "course_orbit_raster.h"

#include "gl_core_3_1.h"
#include "course_orbit_gpu_shader.h"
#include "course_orbit_fx_shader.h"
#include "course_orbit_hw_shader.h"
#include "gl_state.h"
#include "snes/ppu.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

enum {
    TILE = 32, ATLAS_TILES = 64, SLOTS = ATLAS_TILES * ATLAS_TILES,
    KEPT_SLOTS = 3840,               /* the others hold the native tiles of one frame */
    ROW = 1024,                      /* words across a data texture */
    PIECE_WORDS = 32,
    SCENERIES = 48,
    SEGMENTS = 2,                    /* frames that the GPU may still be reading */
};

/* The texture units. */
enum {
    UNIT_TERRAIN, UNIT_PALETTE, UNIT_OWNER, UNIT_WALL, UNIT_MASK, UNIT_MINIFIED, UNIT_CELLS, UNIT_GRID,
    UNIT_DEPTH, UNIT_SURFACE, UNIT_ATLAS, UNIT_DATA, UNIT_PIECE_CELLS, UNIT_SCENERY, UNIT_HUD, UNIT_HUD_MASK,
    UNIT_FACE = UNIT_SURFACE,        /* the passes of the shapes do not read the surface */
};
static const struct { const char *name; GLint unit; } kSamplers[] = {
    {"terrain", UNIT_TERRAIN}, {"palette", UNIT_PALETTE}, {"terrainOwner", UNIT_OWNER},
    {"wallArt", UNIT_WALL}, {"terrainMask", UNIT_MASK}, {"minified", UNIT_MINIFIED},
    {"cellColors", UNIT_CELLS}, {"gridTex", UNIT_GRID}, {"depthTex", UNIT_DEPTH},
    {"surfaceTex", UNIT_SURFACE}, {"spriteAtlas", UNIT_ATLAS}, {"pieceData", UNIT_DATA},
    {"rectData", UNIT_DATA}, {"segmentData", UNIT_DATA}, {"particleData", UNIT_DATA},
    {"pieceCells", UNIT_PIECE_CELLS}, {"sceneryTex", UNIT_SCENERY}, {"hudMap", UNIT_HUD},
    {"hudMask", UNIT_HUD_MASK}, {"faceTex", UNIT_FACE},
};

enum { UNIFORMS = 48 };
typedef struct Program {
    GLuint id;
    unsigned count;
    struct { const char *name; GLint at; } uniform[UNIFORMS];
} Program;
static Program surface_pass, course_pass, minify_pass, sky_pass, scenery_pass, decal_pass, body_pass,
    particle_pass, ribbon_pass, rect_pass, screen_pass, hud_pass, depth_pass, prop_pass;

/* A texture and what it was last filled from. */
typedef struct Image {
    GLuint id;
    int width, height;
    const void *from;
    uint64_t revision;
} Image;
static Image terrain, palette, owner, wall_art, mask, cells, grid_image, atlas_image, piece_cells;
static struct Data { Image ring[SEGMENTS]; uint32_t *words; } pieces_data, rects_data, ribbon_data, particles_data;
static Image hud_map[4], hud_mask[4];
static unsigned hud_next, ring;
static struct { Image image; uint64_t used; } sceneries[SCENERIES];

static struct { GLuint id; int width, height; int step; uint64_t revision; uint32_t colors[128]; const void *from; } minified;
static GLuint minify_frame, empty_vao, course_vao, course_buffer;
static uint64_t course_revision;
static const void *course_from;
static size_t course_room;
static struct { GLuint vao, buffer; const void *from; uint64_t revision; size_t room; } prop_shapes[KDC_PROP_SOURCES];
static GLuint face_image;
static const void *face_from;

/* The picture. With smooth edges the course is drawn into `edges`, whose pixels hold several
 * samples, and then resolved into `picture`. */
static GLuint picture, surface, depth_image, depth_result;
static GLuint picture_frame, plain_frame, surface_frame, edges_frame, edges_plain_frame, edge_color, edge_depth, result_frame;
static int picture_width, picture_height, edge_samples = -1;
static int wanted_samples = 4;

static bool ready, unavailable, reported, embedded, depth_written;
static bool float_target;
static GLint max_size, max_samples;

static KdcOrbitGpuAtlas atlas;
static unsigned kept, uploaded, scratch;
static bool overflowed;
static uint32_t staging[SLOTS][TILE * TILE];

/* ---- Programs ------------------------------------------------------------------------ */

static GLuint Compile(GLenum type, const char *const *parts, unsigned count)
{
    const char *sources[8] = {embedded ? kHwVersionEs : kHwVersionGl};
    for (unsigned i = 0; i < count; ++i) sources[i + 1] = parts[i];
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, (GLsizei)count + 1, sources, NULL);
    glCompileShader(shader);
    GLint ok;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (ok) return shader;
    char log[1024] = {0};
    glGetShaderInfoLog(shader, sizeof(log), NULL, log);
    fprintf(stderr, "Course shader: %s\n", log);
    glDeleteShader(shader);
    return 0;
}

#define PARTS(...) (const char *const[]){__VA_ARGS__}, sizeof((const char *const[]){__VA_ARGS__}) / sizeof(char *)

static bool Link(Program *program, const char *const *vertex, unsigned vertex_count,
                 const char *const *fragment, unsigned fragment_count)
{
    const GLuint vs = Compile(GL_VERTEX_SHADER, vertex, vertex_count);
    const GLuint fs = Compile(GL_FRAGMENT_SHADER, fragment, fragment_count);
    GLint ok = 0;
    if (vs && fs) {
        program->id = glCreateProgram();
        glAttachShader(program->id, vs);
        glAttachShader(program->id, fs);
        glLinkProgram(program->id);
        glGetProgramiv(program->id, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[1024] = {0};
            glGetProgramInfoLog(program->id, sizeof(log), NULL, log);
            fprintf(stderr, "Course program: %s\n", log);
            glDeleteProgram(program->id);
            program->id = 0;
        }
    }
    if (vs) glDeleteShader(vs);
    if (fs) glDeleteShader(fs);
    if (!ok) return false;
    glUseProgram(program->id);
    for (unsigned i = 0; i < sizeof(kSamplers) / sizeof(kSamplers[0]); ++i) {
        const GLint at = glGetUniformLocation(program->id, kSamplers[i].name);
        if (at >= 0) glUniform1i(at, kSamplers[i].unit);
    }
    return true;
}

/* `name` is a string literal, so that its address finds it again. */
static GLint At(Program *program, const char *name)
{
    for (unsigned i = 0; i < program->count; ++i)
        if (program->uniform[i].name == name) return program->uniform[i].at;
    const GLint at = glGetUniformLocation(program->id, name);
    if (program->count < UNIFORMS) {
        program->uniform[program->count].name = name;
        program->uniform[program->count++].at = at;
    }
    return at;
}

static bool Extension(const char *name)
{
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i)
        if (!strcmp((const char *)glGetStringi(GL_EXTENSIONS, (GLuint)i), name)) return true;
    return false;
}

static void Filter(GLenum target, GLint min, GLint mag)
{
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, min);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, mag);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static void Use(unsigned unit, GLuint id)
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, id);
}

/* Binds the image and makes it this size. True if it still holds these contents. */
static bool Prepare(Image *image, unsigned unit, GLenum internal, GLenum format, GLenum type,
                    int width, int height, const void *from, uint64_t revision)
{
    if (!image->id) {
        glGenTextures(1, &image->id);
        Use(unit, image->id);
        Filter(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST);
    } else {
        Use(unit, image->id);
    }
    if (width != image->width || height != image->height) {
        glTexImage2D(GL_TEXTURE_2D, 0, (GLint)internal, width, height, 0, format, type, NULL);
        image->width = width;
        image->height = height;
    } else if (from == image->from && revision == image->revision) {
        return true;
    }
    image->from = from;
    image->revision = revision;
    return false;
}

static bool Init(void)
{
    const char *version = (const char *)glGetString(GL_VERSION);
    embedded = version && !strncmp(version, "OpenGL ES ", 10);
    if (embedded ? atoi(version + 10) < 3 : !ogl_IsVersionGEQ(3, 3)) return false;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_size);
    glGetIntegerv(GL_MAX_SAMPLES, &max_samples);
    if (max_size < TILE * ATLAS_TILES) return false;
    float_target = !embedded || Extension("GL_EXT_color_buffer_float");
    const char *full = kOrbitBgVertex;           /* on the far plane, where the depth is 0 */
    if (!Link(&surface_pass, PARTS(kHwProject, kHwCourseVertex), PARTS(kHwSurfaceFragment)) ||
        !Link(&course_pass, PARTS(kHwProject, kHwCourseVertex), PARTS(kOrbitShade, kHwCourseFragment)) ||
        !Link(&minify_pass, PARTS(full), PARTS(kHwMinifyFragment)) ||
        !Link(&sky_pass, PARTS(full), PARTS(kOrbitSkyFragment)) ||
        !Link(&scenery_pass, PARTS(full), PARTS(kOrbitBgFragment)) ||
        !Link(&decal_pass, PARTS(kHwPieceVertex), PARTS(kHwDepth, kOrbitShade, kHwPieceCommon, kHwDecalFragment)) ||
        !Link(&body_pass, PARTS(kHwPieceVertex), PARTS(kHwDepth, kHwPieceCommon, kHwBodyFragment)) ||
        !Link(&screen_pass, PARTS(kHwPieceVertex), PARTS(kHwPieceCommon, kHwScreenFragment)) ||
        !Link(&particle_pass, PARTS(kOrbitParticleVertex), PARTS(kHwDepth, kOrbitParticleFragment)) ||
        !Link(&ribbon_pass, PARTS(kOrbitTrajectoryVertex), PARTS(kHwDepth, kOrbitTrajectoryFragment)) ||
        !Link(&rect_pass, PARTS(kOrbitRectVertex), PARTS(kOrbitRectFragment)) ||
        !Link(&hud_pass, PARTS(kOrbitHudVertex), PARTS(kOrbitHudFragment)) ||
        !Link(&prop_pass, PARTS(kHwProject, kHwPropVertex), PARTS(kHwPropFragment)) ||
        !Link(&depth_pass, PARTS(full), PARTS(kHwDepth, kHwDepthFragment)))
        return false;
    glUseProgram(0);

    glGenVertexArrays(1, &empty_vao);
    glGenVertexArrays(1, &course_vao);
    glGenBuffers(1, &course_buffer);
    glBindVertexArray(course_vao);
    glBindBuffer(GL_ARRAY_BUFFER, course_buffer);
    const GLsizei stride = sizeof(KdcOrbitVertex);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(KdcOrbitVertex, x));
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(KdcOrbitVertex, u));
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, stride, (void *)offsetof(KdcOrbitVertex, tolerance));
    glVertexAttribPointer(3, 3, GL_BYTE, GL_TRUE, stride, (void *)offsetof(KdcOrbitVertex, normal));
    glVertexAttribIPointer(4, 2, GL_UNSIGNED_SHORT, stride, (void *)offsetof(KdcOrbitVertex, cell));
    _Static_assert(offsetof(KdcOrbitVertex, wall_bottom) == offsetof(KdcOrbitVertex, u) + 12 &&
                   offsetof(KdcOrbitVertex, texture_mode) == offsetof(KdcOrbitVertex, cell) + 2 &&
                   offsetof(KdcOrbitVertex, wall_side) == offsetof(KdcOrbitVertex, cell) + 3,
                   "the vertex shader reads these together");
    for (GLuint i = 0; i < 5; ++i) glEnableVertexAttribArray(i);
    for (unsigned i = 0; i < KDC_PROP_SOURCES; ++i) {
        glGenVertexArrays(1, &prop_shapes[i].vao);
        glGenBuffers(1, &prop_shapes[i].buffer);
        glBindVertexArray(prop_shapes[i].vao);
        glBindBuffer(GL_ARRAY_BUFFER, prop_shapes[i].buffer);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(KdcPropVertex), (void *)offsetof(KdcPropVertex, x));
        glVertexAttribPointer(1, 3, GL_BYTE, GL_TRUE, sizeof(KdcPropVertex), (void *)offsetof(KdcPropVertex, normal));
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(KdcPropVertex), (void *)offsetof(KdcPropVertex, color));
        for (GLuint k = 0; k < 3; ++k) glEnableVertexAttribArray(k);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    glGenTextures(1, &face_image);
    Use(0, face_image);
    Filter(GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);

    GLuint frames[7];
    glGenFramebuffers(7, frames);
    picture_frame = frames[0]; plain_frame = frames[1]; surface_frame = frames[2]; edges_frame = frames[3];
    edges_plain_frame = frames[4]; result_frame = frames[5]; minify_frame = frames[6];
    glGenRenderbuffers(1, &edge_color);
    glGenRenderbuffers(1, &edge_depth);
    GLuint *const targets[] = {&picture, &surface, &depth_image, &depth_result, &minified.id};
    for (unsigned i = 0; i < 5; ++i) {
        glGenTextures(1, targets[i]);
        Use(0, *targets[i]);
        Filter(GL_TEXTURE_2D, GL_NEAREST, GL_NEAREST);
    }
    Use(0, minified.id);
    Filter(GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR);
    if (Extension("GL_EXT_texture_filter_anisotropic") || Extension("GL_ARB_texture_filter_anisotropic")) {
        GLint most = 1;
        glGetIntegerv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &most);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, most < 8 ? most : 8);
    }
    Prepare(&atlas_image, UNIT_ATLAS, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT,
            TILE * ATLAS_TILES, TILE * ATLAS_TILES, NULL, 0);
    ready = glGetError() == GL_NO_ERROR;
    return ready;
}

/* ---- What a frame is made from ------------------------------------------------------- */

static unsigned AddHdTile(const uint32_t *pixels)
{
    if (kept >= KEPT_SLOTS) {
        overflowed = true;
        return 0;
    }
    memcpy(staging[kept], pixels, sizeof(staging[0]));
    return ++kept;
}

static unsigned AddNativeTile(const uint32_t *pixels)
{
    if (scratch >= SLOTS - KEPT_SLOTS) return 0;
    const unsigned slot = KEPT_SLOTS + scratch++;
    memcpy(staging[slot], pixels, 64 * sizeof(*pixels));
    return slot + 1;
}

static void UploadAtlas(void)
{
    if (uploaded == kept && !scratch) return;
    Use(UNIT_ATLAS, atlas_image.id);
    for (unsigned slot = uploaded; slot < KEPT_SLOTS + scratch; ++slot) {
        if (slot == kept) slot = KEPT_SLOTS;
        if (slot == KEPT_SLOTS + scratch) break;
        const int side = slot < KEPT_SLOTS ? TILE : 8;
        glTexSubImage2D(GL_TEXTURE_2D, 0, (GLint)(slot % ATLAS_TILES) * TILE, (GLint)(slot / ATLAS_TILES) * TILE,
                        side, side, GL_RED_INTEGER, GL_UNSIGNED_INT, staging[slot]);
    }
    uploaded = kept;
}

static bool UploadBytes(Image *image, unsigned unit, const uint8_t *from, int width, int height, int stride,
                        uint64_t revision, int dirty_y0, int dirty_y1)
{
    static const uint8_t none;
    if (!from || width < 1 || height < 1) { from = &none; width = height = stride = 1; revision = 0; }
    if (width > max_size || height > max_size) return false;
    const bool next = image->from == from && image->width == width && image->height == height &&
        revision == image->revision + 1 && dirty_y0 >= 0 && dirty_y1 <= height && dirty_y0 <= dirty_y1;
    if (Prepare(image, unit, GL_R8UI, GL_RED_INTEGER, GL_UNSIGNED_BYTE, width, height, from, revision)) return true;
    const int y0 = next ? dirty_y0 : 0, y1 = next ? dirty_y1 : height;
    if (y0 == y1) return true;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, stride);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, y0, width, y1 - y0, GL_RED_INTEGER, GL_UNSIGNED_BYTE,
                    from + (size_t)y0 * (size_t)stride);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    return true;
}

/* The owners' depths, each level holding the nearest of the four below it. */
static bool UploadOwner(const KdcOrbitGpuScene *scene)
{
    static const float none;
    const bool valid = scene->terrain_owner_depth && scene->terrain_owner_width > 0 && scene->terrain_owner_height > 0;
    const float *from = valid ? scene->terrain_owner_depth : &none;
    int width = valid ? scene->terrain_owner_width : 1, height = valid ? scene->terrain_owner_height : 1;
    if (width > max_size || height > max_size) return false;
    const bool fresh = !owner.id;
    if (Prepare(&owner, UNIT_OWNER, GL_R32F, GL_RED, GL_FLOAT, width, height, from,
                valid ? scene->terrain_owner_revision : 0)) return true;
    if (fresh) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
    float *level = malloc((size_t)width * height * sizeof(*level));
    if (!level) { owner.from = NULL; return false; }
    memcpy(level, from, (size_t)width * height * sizeof(*level));
    for (GLint number = 0;; ++number) {
        glTexImage2D(GL_TEXTURE_2D, number, GL_R32F, width, height, 0, GL_RED, GL_FLOAT, level);
        if (width == 1 && height == 1) break;
        const int w = width > 1 ? width / 2 : 1, h = height > 1 ? height / 2 : 1;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                /* An odd size leaves a last row or column over: it belongs to its neighbour. */
                float most = -3.4028234e38f;
                const int x1 = x + 1 == w ? width : 2 * x + 2, y1 = y + 1 == h ? height : 2 * y + 2;
                for (int j = 2 * y; j < y1; ++j)
                    for (int i = 2 * x; i < x1; ++i) most = fmaxf(most, level[(size_t)j * width + i]);
                level[(size_t)y * w + x] = most;
            }
        width = w;
        height = h;
    }
    free(level);
    return true;
}

static bool UploadScenery(const KdcOrbitGpuScene *scene)
{
    static uint64_t clock;
    const uint8_t *from = scene->has_scenery ? scene->scenery_texels : NULL;
    const int side = !from ? 1 : scene->scenery_hd ? 1024 : 256;
    unsigned at = 0;
    for (unsigned i = 0; i < SCENERIES; ++i) {
        const Image *image = &sceneries[i].image;
        if (from && image->from == from && image->width == side && image->revision == scene->scenery_revision) {
            at = i;
            break;
        }
        if (sceneries[i].used < sceneries[at].used) at = i;
    }
    sceneries[at].used = ++clock;
    return UploadBytes(&sceneries[at].image, UNIT_SCENERY, from, side, side, side, scene->scenery_revision, 1, 0);
}

static bool UploadGrid(const KdcCourseGrid *grid)
{
    static float texels[2][KDC_GRID_CELLS][4];
    if (Prepare(&grid_image, UNIT_GRID, GL_RGBA32F, GL_RGBA, GL_FLOAT, KDC_GRID_CELLS, 2, grid, grid->revision))
        return true;
    for (unsigned i = 0; i < KDC_GRID_CELLS; ++i) {
        memcpy(texels[0][i], grid->cells[i], sizeof(texels[0][i]));
        memcpy(texels[1][i], grid->cells[i] + 4, sizeof(texels[1][i]));
    }
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, KDC_GRID_CELLS, 2, GL_RGBA, GL_FLOAT, texels);
    return true;
}

static bool UploadTerrain(const KdcOrbitGpuScene *scene)
{
    static const uint32_t black[128];
    const KdcOrbitTexture *t = scene->texture;
    const uint32_t *colors = t && t->colors ? t->colors : black;
    if (!UploadBytes(&terrain, UNIT_TERRAIN, t ? t->texels : NULL, t ? t->width : 0, t ? t->height : 0,
                     t ? t->stride : 0, t ? t->revision : 0, t ? t->dirty_y0 : 0, t ? t->dirty_y1 : 0) ||
        !UploadBytes(&wall_art, UNIT_WALL, scene->wall_art, scene->wall_art_width, scene->wall_art_height,
                     scene->wall_art_width, scene->wall_art_revision, 1, 0) ||
        !UploadBytes(&mask, UNIT_MASK, scene->terrain_mask, scene->terrain_width, scene->terrain_height,
                     scene->terrain_width, scene->terrain_mask_revision, scene->terrain_dirty_y0,
                     scene->terrain_dirty_y1) ||
        !UploadOwner(scene)) return false;
    Prepare(&palette, UNIT_PALETTE, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, 128, 1, NULL, 0);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 128, 1, GL_RED_INTEGER, GL_UNSIGNED_INT, colors);

    /* 0xMMRRGGBB as bytes of red, green, blue and material. */
    static uint32_t held[KDC_ORBIT_COLORS];
    static uint8_t bytes[KDC_ORBIT_COLORS][4];
    if (scene->mesh.colors) {
        const bool same = Prepare(&cells, UNIT_CELLS, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 64,
                                  KDC_ORBIT_COLORS / 64, held, 0);
        if (!same || memcmp(held, scene->mesh.colors, sizeof(held))) {
            memcpy(held, scene->mesh.colors, sizeof(held));
            for (unsigned i = 0; i < KDC_ORBIT_COLORS; ++i)
                for (unsigned k = 0; k < 4; ++k) bytes[i][k] = (uint8_t)(held[i] >> (k < 3 ? 16 - 8 * k : 24));
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 64, KDC_ORBIT_COLORS / 64, GL_RGBA, GL_UNSIGNED_BYTE, bytes);
        }
    }
    return true;
}

static void UploadCourse(const KdcOrbitMesh *mesh)
{
    if (mesh->vertices == course_from && mesh->revision == course_revision) return;
    const size_t size = (size_t)mesh->vertex_count * sizeof(*mesh->vertices);
    glBindBuffer(GL_ARRAY_BUFFER, course_buffer);
    if (size > course_room) {
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)size, mesh->vertices, GL_STATIC_DRAW);
        course_room = size;
    } else if (size) {
        glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)size, mesh->vertices);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    course_from = mesh->vertices;
    course_revision = mesh->revision;
}

static void UploadProps(const KdcProps *props)
{
    for (unsigned i = 0; i < KDC_PROP_SOURCES; ++i) {
        const size_t size = (size_t)props->sources[i].count * sizeof(KdcPropVertex);
        if (!size || (prop_shapes[i].from == props->sources[i].vertices &&
                      prop_shapes[i].revision == props->sources[i].revision)) continue;
        glBindBuffer(GL_ARRAY_BUFFER, prop_shapes[i].buffer);
        if (size > prop_shapes[i].room) {
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)size, props->sources[i].vertices, GL_STATIC_DRAW);
            prop_shapes[i].room = size;
        } else glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)size, props->sources[i].vertices);
        prop_shapes[i].from = props->sources[i].vertices;
        prop_shapes[i].revision = props->sources[i].revision;
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    if (props->face && face_from != props->face) {
        Use(UNIT_FACE, face_image);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, KDC_FACE_SIDE, KDC_FACE_SIDE, 0, GL_RGBA, GL_UNSIGNED_BYTE, props->face);
        glGenerateMipmap(GL_TEXTURE_2D);
        Use(UNIT_FACE, 0);
        face_from = props->face;
    }
}

/* Room for `count` words in this frame's texture. They are sent by SendWords. */
static uint32_t *Words(struct Data *data, size_t count)
{
    Image *image = &data->ring[ring];
    const int rows = (int)((count + ROW - 1) / ROW);
    if (rows > max_size) return NULL;
    int most = 0;
    for (unsigned i = 0; i < SEGMENTS; ++i) if (data->ring[i].height > most) most = data->ring[i].height;
    const int height = rows <= most ? most : rows > 2 * most ? rows : 2 * most;
    if (height > most || !data->words) {
        uint32_t *grown = realloc(data->words, (size_t)height * ROW * sizeof(*grown));
        if (!grown) return NULL;
        data->words = grown;
    }
    Prepare(image, UNIT_DATA, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, ROW, height, NULL, 0);
    return data->words;
}

static void SendWords(struct Data *data, size_t count)
{
    const size_t rows = (count + ROW - 1) / ROW;
    memset(data->words + count, 0, (rows * ROW - count) * sizeof(uint32_t));
    Use(UNIT_DATA, data->ring[ring].id);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ROW, (GLsizei)rows, GL_RED_INTEGER, GL_UNSIGNED_INT, data->words);
}

static void PackPiece(uint32_t out[PIECE_WORDS], const KdcOrbitGpuPiece *p, const KdcOrbitGpuScene *scene,
                      bool decal)
{
    float value[PIECE_WORDS] = {(float)p->x0, (float)p->x1, (float)p->y0, (float)p->y1};
    const double left = p->native_x + p->offset_x, top = p->native_y + p->offset_y;
    if (decal) {
        /* Positions from the pivot, and in the piece's own pixels. */
        const double corner[3] = {left, top, 0};
        for (unsigned k = 0; k < 3; ++k) {
            value[8 + k] = (float)(p->inverse[0][k] + p->inverse[1][k] * scene->pivot_x +
                                   p->inverse[2][k] * scene->pivot_y - corner[k]);
            for (unsigned i = 1; i < 4; ++i) value[8 + 4 * i + k] = (float)p->inverse[i][k];
        }
        value[11] = (float)p->step;
        value[15] = (float)p->sprite_z;
        value[19] = (float)p->near_scale;
        for (unsigned k = 0; k < 2; ++k) {
            value[24 + k] = (float)(p->plane[0][k] + p->plane[1][k] * scene->pivot_x +
                                    p->plane[2][k] * scene->pivot_y - corner[k]);
            value[26 + k] = (float)p->plane[1][k];
            value[28 + k] = (float)p->plane[2][k];
        }
    } else {
        const float inverse = (float)(1 / p->scale);
        const float body[12] = {(float)p->left, (float)p->top, inverse, inverse / (float)p->samples,
            (float)p->point_y, (float)p->point_depth, (float)p->down, (float)p->up,
            p->tint[0], p->tint[1], p->tint[2], p->rim};
        memcpy(value + 8, body, sizeof(body));
    }
    memcpy(out, value, sizeof(value));
    const bool masked = p->masked && scene->terrain_mask;
    out[4] = (uint32_t)p->size | (uint32_t)p->samples << 8;
    out[5] = (p->attributes & 0xffffu) | (masked ? 0x10000u : 0);
    out[6] = p->cell_offset;
    out[7] = !masked ? 0 : ((uint32_t)((int)floor(left) - scene->terrain_left) & 0xffffu) |
        (uint32_t)((int)floor(top) - scene->terrain_top) << 16;
}

static bool UploadPieces(const KdcOrbitGpuScene *scene)
{
    const unsigned total = scene->decal_count + scene->body_count + scene->screen_count;
    if (total) {
        uint32_t *words = Words(&pieces_data, (size_t)total * PIECE_WORDS);
        if (!words) return false;
        for (unsigned i = 0; i < total; ++i, words += PIECE_WORDS) {
            const unsigned body = i - scene->decal_count, screen = body - scene->body_count;
            if (i < scene->decal_count) PackPiece(words, &scene->decals[i], scene, true);
            else PackPiece(words, body < scene->body_count ? &scene->bodies[body] : &scene->screen[screen], scene, false);
        }
        SendWords(&pieces_data, (size_t)total * PIECE_WORDS);
    }
    if (scene->piece_cell_count) {
        static uint32_t padded[16 * ROW];
        const unsigned rows = (scene->piece_cell_count + ROW - 1) / ROW;
        if (rows > 16) return false;
        memcpy(padded, scene->piece_cells, scene->piece_cell_count * sizeof(uint32_t));
        Prepare(&piece_cells, UNIT_PIECE_CELLS, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, ROW, 16, NULL, 0);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, ROW, (GLsizei)rows, GL_RED_INTEGER, GL_UNSIGNED_INT, padded);
    }
    return true;
}

static bool UploadCopies(struct Data *data, const void *from, size_t words)
{
    if (!words) return true;
    uint32_t *to = Words(data, words);
    if (!to) return false;
    memcpy(to, from, words * sizeof(*to));
    SendWords(data, words);
    return true;
}

static bool UploadRects(const KdcOrbitGpuScene *scene)
{
    _Static_assert(sizeof(KdcOrbitGpuRect) == 4 * sizeof(uint32_t), "the shader reads a rectangle as four words");
    _Static_assert(sizeof(KdcTrajectorySegment) == KDC_TRAJECTORY_WORDS * sizeof(uint32_t),
                   "the shader reads a segment as packed words");
    _Static_assert(sizeof(KdcParticleInstance) == KDC_PARTICLE_WORDS * sizeof(uint32_t),
                   "the shader reads a particle as packed words");
    return UploadCopies(&rects_data, scene->window_rects, (size_t)scene->window_rect_count * 4) &&
        UploadCopies(&ribbon_data, scene->trajectory, (size_t)scene->trajectory_count * KDC_TRAJECTORY_WORDS) &&
        UploadCopies(&particles_data, scene->particles, (size_t)scene->particle_count * KDC_PARTICLE_WORDS);
}

/* ---- Targets ------------------------------------------------------------------------- */

static void Storage(GLuint id, GLenum internal, GLenum format, GLenum type, int width, int height)
{
    Use(0, id);
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)internal, width, height, 0, format, type, NULL);
}

static void Attach(GLuint frame, GLenum attachment, GLuint id)
{
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, id, 0);
}

static bool Complete(GLuint frame)
{
    glBindFramebuffer(GL_FRAMEBUFFER, frame);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

static bool EnsureTargets(int width, int height)
{
    int samples = wanted_samples < max_samples ? wanted_samples : max_samples;
    if (samples < 2) samples = 0;
    if (width == picture_width && height == picture_height && samples == edge_samples) return true;
    if (width > max_size || height > max_size) return false;
    picture_width = 0;
    Storage(picture, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, width, height);
    Storage(surface, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, width, height);
    /* The stencil marks the mouth of the cup. */
    Storage(depth_image, GL_DEPTH32F_STENCIL8, GL_DEPTH_STENCIL, GL_FLOAT_32_UNSIGNED_INT_24_8_REV, width, height);
    Attach(picture_frame, GL_COLOR_ATTACHMENT0, picture);
    Attach(picture_frame, GL_DEPTH_STENCIL_ATTACHMENT, depth_image);
    Attach(plain_frame, GL_COLOR_ATTACHMENT0, picture);
    Attach(surface_frame, GL_COLOR_ATTACHMENT0, surface);
    Attach(surface_frame, GL_DEPTH_STENCIL_ATTACHMENT, depth_image);
    if (!Complete(picture_frame) || !Complete(plain_frame) || !Complete(surface_frame)) return false;
    if (float_target) {
        Storage(depth_result, GL_R32F, GL_RED, GL_FLOAT, width, height);
        Attach(result_frame, GL_COLOR_ATTACHMENT1, depth_result);
        static const GLenum second[] = {GL_NONE, GL_COLOR_ATTACHMENT1};
        glDrawBuffers(2, second);
        if (!Complete(result_frame)) return false;
    }
    if (samples) {
        glBindRenderbuffer(GL_RENDERBUFFER, edge_color);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_RGBA8, width, height);
        glBindRenderbuffer(GL_RENDERBUFFER, edge_depth);
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH32F_STENCIL8, width, height);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, edges_frame);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, edge_color);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, edge_depth);
        glBindFramebuffer(GL_FRAMEBUFFER, edges_plain_frame);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, edge_color);
        if (!Complete(edges_frame) || !Complete(edges_plain_frame)) return false;
    }
    if (glGetError() != GL_NO_ERROR) return false;
    picture_width = width;
    picture_height = height;
    edge_samples = samples;
    return true;
}

/* Whether some of the course is so far away that a pixel covers several texels. */
static bool NeedsMinified(const KdcOrbitGpuScene *scene)
{
    const KdcOrbitTexture *t = scene->texture;
    if (!t || !t->texels) return false;
    if (scene->perspective <= 0) return scene->samples > 1;
    const float *o = scene->mesh.origin;
    float least = 1e30f, across = 1e-6f, along = 1e-6f;
    const unsigned width = scene->grid ? scene->grid->width : 64, height = scene->grid ? scene->grid->height : 64;
    for (unsigned i = 0; i < 4; ++i)
        least = fminf(least, o[2] + (i & 1 ? (float)width * scene->mesh.axes[0][2] : 0) +
                             (i & 2 ? (float)height * scene->mesh.axes[1][2] : 0));
    /* Output pixels per native one: across, where a cell is 64 wide, and down, where it is 32. */
    for (unsigned k = 0; k < 2; ++k) {
        across = hypotf(across, scene->mesh.axes[k][0] / 45.25f);
        along = hypotf(along, scene->mesh.axes[k][1] / 22.63f);
    }
    const float w = 1 - (float)scene->perspective * least;
    return (float)t->scale * w / fminf(across, along) >= 1.5f;
}

static bool Minify(const KdcOrbitGpuScene *scene)
{
    const KdcOrbitTexture *t = scene->texture;
    const int step = t->scale > 1 ? 2 : 1;
    const int width = t->width / step, height = t->height / step;
    if (minified.revision == t->revision && minified.from == t->texels && minified.width == width &&
        minified.height == height && !memcmp(minified.colors, t->colors, sizeof(minified.colors))) return true;
    if (minified.width != width || minified.height != height) {
        Use(UNIT_MINIFIED, minified.id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        Attach(minify_frame, GL_COLOR_ATTACHMENT0, minified.id);
        minified.width = width;
        minified.height = height;
        if (!Complete(minify_frame)) { minified.width = 0; return false; }
    }
    Use(UNIT_MINIFIED, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, minify_frame);
    glViewport(0, 0, width, height);
    glUseProgram(minify_pass.id);
    glUniform1i(At(&minify_pass, "step_"), step);
    glBindVertexArray(empty_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    Use(UNIT_MINIFIED, minified.id);
    glGenerateMipmap(GL_TEXTURE_2D);
    minified.step = step;
    minified.revision = t->revision;
    minified.from = t->texels;
    memcpy(minified.colors, t->colors, sizeof(minified.colors));
    return true;
}

/* ---- Passes -------------------------------------------------------------------------- */

static bool HasLight(const KdcOrbitGpuScene *scene)
{
    return scene->grid && (scene->light.mode != KDC_LIGHT_OFF || scene->light.contact_shadows);
}

static float DepthScale(const KdcOrbitGpuScene *scene)
{
    return scene->perspective > 0 ? (float)scene->perspective / 4 : 1 / 16384.0f;
}

static void SetDepth(Program *p, const KdcOrbitGpuScene *scene)
{
    glUniform1f(At(p, "perspective"), (float)scene->perspective);
    glUniform1f(At(p, "depthScale"), DepthScale(scene));
}

static void SetCamera(Program *p, const KdcOrbitGpuScene *scene)
{
    glUseProgram(p->id);
    SetDepth(p, scene);
    glUniform3fv(At(p, "origin"), 1, scene->mesh.origin);
    glUniformMatrix3fv(At(p, "axes"), 1, GL_FALSE, scene->mesh.axes[0]);
    glUniform2f(At(p, "pivot"), (float)scene->pivot_x, (float)scene->pivot_y);
    glUniform2f(At(p, "outputSize"), (float)scene->width, (float)scene->height);
}

static void SetLight(Program *p, const KdcOrbitGpuScene *scene)
{
    const KdcLight *light = &scene->light;
    glUniform3fv(At(p, "sun"), 1, light->sun);
    glUniform3fv(At(p, "sunColor"), 1, light->sun_color);
    glUniform3fv(At(p, "skyColor"), 1, light->sky_color);
    glUniform3fv(At(p, "groundColor"), 1, light->ground_color);
    /* Towards the viewer: the way that only the depth grows. */
    float view[3], length = 0;
    for (unsigned k = 0; k < 3; ++k) {
        view[k] = scene->to_world[6 + k] * (float)(k < 2 ? KDC_CELL_LENGTH : KDC_STEP_LENGTH);
        length += view[k] * view[k];
    }
    length = sqrtf(length);
    glUniform3f(At(p, "view"), view[0] / length, view[1] / length, view[2] / length);
    glUniform2i(At(p, "gridSize"), (GLint)scene->grid->width, (GLint)scene->grid->height);
    glUniform1f(At(p, "gridTop"), scene->grid->top);
    glUniform1f(At(p, "contrast"), light->contrast);
    glUniform1f(At(p, "contact"), light->contact_shadows ? 1.0f : 0.0f);
    glUniform1f(At(p, "time"), (float)scene->seconds);
    float at[KDC_ORBIT_CASTERS][4], heights[KDC_ORBIT_CASTERS];
    const unsigned count = scene->caster_count < KDC_ORBIT_CASTERS ? scene->caster_count : KDC_ORBIT_CASTERS;
    for (unsigned i = 0; i < count; ++i) {
        memcpy(at[i], &scene->casters[i].x, sizeof(at[i]));
        heights[i] = scene->casters[i].height;
    }
    if (count) {
        glUniform4fv(At(p, "casters"), (GLsizei)count, at[0]);
        glUniform1fv(At(p, "casterHeights"), (GLsizei)count, heights);
    }
    glUniform1i(At(p, "casterCount"), (GLint)count);
}

static void DrawCourse(const KdcOrbitGpuScene *scene, Program *p)
{
    if (!scene->mesh.vertex_count) return;
    const KdcOrbitTexture *t = scene->texture;
    const float scale = t && t->scale > 0 ? (float)t->scale : 1;
    SetCamera(p, scene);
    glUniform2f(At(p, "textureOrigin"), t ? (float)t->left : 0, t ? (float)t->top : 0);
    glUniform1f(At(p, "textureScale"), scale);
    if (p == &course_pass) {
        const bool light = HasLight(scene);
        glUniform2f(At(p, "wallOrigin"), scene->mesh.wall_origin[0], scene->mesh.wall_origin[1]);
        glUniform1f(At(p, "minifiedScale"), 1.0f / (float)(minified.step ? minified.step : 1));
        glUniform1i(At(p, "samples"), scene->samples);
        glUniform1i(At(p, "hasOwner"), scene->terrain_owner_depth != NULL);
        glUniform1i(At(p, "smoothTexture"), scene->smooth);
        glUniform1i(At(p, "textured"), t && t->texels);
        glUniform1i(At(p, "hasWallArt"), scene->mesh.wall_art && scene->wall_art);
        glUniform1i(At(p, "hasMinified"), NeedsMinified(scene));
        glUniform1i(At(p, "lit"), light);
        if (light) SetLight(p, scene);
    }
    glBindVertexArray(course_vao);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)scene->mesh.vertex_count);
    glBindVertexArray(empty_vao);
}

static void DrawBackground(const KdcOrbitGpuScene *scene)
{
    if (scene->sky.enabled) {
        Program *p = &sky_pass;
        const KdcSky *sky = &scene->sky;
        glUseProgram(p->id);
        glUniform2f(At(p, "outputSize"), (float)scene->width, (float)scene->height);
        glUniform2f(At(p, "travel"), (float)scene->target_x, (float)scene->target_y);
        glUniform1f(At(p, "yaw"), (float)scene->yaw);
        glUniform1f(At(p, "pitch"), (float)scene->pitch);
        glUniform1f(At(p, "time"), (float)scene->seconds);
        glUniform1i(At(p, "stars"), sky->stars);
        glUniform3fv(At(p, "nearColor"), 1, sky->near_color);
        glUniform3fv(At(p, "farColor"), 1, sky->far_color);
        glUniform3fv(At(p, "patchColor"), 1, sky->patch_color);
        glUniform3fv(At(p, "cloudColor"), 1, sky->cloud_color);
        glUniform3fv(At(p, "hazeColor"), 1, sky->haze_color);
    } else {
        Program *p = &scenery_pass;
        glUseProgram(p->id);
        if (scene->has_scenery && scene->scenery_colors)
            glUniform1uiv(At(p, "sceneryColors"), 32, scene->scenery_colors);
        glUniform1ui(At(p, "backdrop"), scene->backdrop);
        glUniform1i(At(p, "scale"), scene->scale);
        glUniform1i(At(p, "extra"), (scene->width / scene->scale - 256) / 2);
        glUniform1i(At(p, "hScroll"), (GLint)scene->scenery_hscroll);
        glUniform1i(At(p, "vScroll"), (GLint)scene->scenery_vscroll);
        glUniform1i(At(p, "hasScenery"), scene->has_scenery && scene->scenery_texels);
        glUniform1i(At(p, "sceneryHd"), scene->scenery_hd);
    }
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

static void DrawPieces(Program *p, const KdcOrbitGpuScene *scene, unsigned first, unsigned count)
{
    glUniform2f(At(p, "outputSize"), (float)scene->width, (float)scene->height);
    glUniform1i(At(p, "firstPiece"), (GLint)first);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)count);
}

static void DrawDecals(const KdcOrbitGpuScene *scene)
{
    Program *p = &decal_pass;
    const bool light = HasLight(scene);
    glUseProgram(p->id);
    SetDepth(p, scene);
    glUniform2f(At(p, "pivot"), (float)scene->pivot_x, (float)scene->pivot_y);
    glUniform1i(At(p, "lit"), light);
    if (light) {
        glUniformMatrix3fv(At(p, "toWorld"), 1, GL_FALSE, scene->to_world);
        glUniform3fv(At(p, "worldOrigin"), 1, scene->world_origin);
        SetLight(p, scene);
    }
    Use(UNIT_DATA, pieces_data.ring[ring].id);
    DrawPieces(p, scene, 0, scene->decal_count);
}

static void DrawBodies(const KdcOrbitGpuScene *scene)
{
    Program *p = &body_pass;
    const bool lit = HasLight(scene) && scene->light.mode != KDC_LIGHT_OFF;
    glUseProgram(p->id);
    SetDepth(p, scene);
    glUniform1i(At(p, "cue"), 0);
    glUniform1i(At(p, "lit"), lit);
    if (lit) {
        /* The sun's place relative to the picture's axes gives the step towards it. */
        const float *m = scene->to_world, *sun = scene->light.sun;
        float right = 0, down = 0, rights = 0, downs = 0;
        for (unsigned k = 0; k < 3; ++k) {
            const float metric = (float)(k < 2 ? KDC_CELL_LENGTH : KDC_STEP_LENGTH);
            right += m[k] * metric * sun[k];
            down += m[3 + k] * metric * sun[k];
            rights += m[k] * metric * m[k] * metric;
            downs += m[3 + k] * metric * m[3 + k] * metric;
        }
        right /= sqrtf(rights);
        down /= sqrtf(downs);
        const float size = fmaxf(0.2f, sqrtf(right * right + down * down));
        glUniform2f(At(p, "rimStep"), 1.1f * right / size, 1.1f * down / size);
    }
    Use(UNIT_DATA, pieces_data.ring[ring].id);
    glDepthMask(GL_TRUE);
    DrawPieces(p, scene, scene->decal_count, scene->body_count);
    /* A bright checker where the course hides a player. */
    glDepthFunc(GL_LESS);
    glDepthMask(GL_FALSE);
    glUniform1i(At(p, "cue"), 1);
    for (unsigned i = 0; i < scene->body_count; ++i)
        if (scene->bodies[i].silhouette) DrawPieces(p, scene, scene->decal_count + i, 1);
    glDepthFunc(GL_GEQUAL);
}

/* ---- Solid shapes */

/* The place of the viewer on the course, in native pixels, or only the way to it. */
static bool Eye(const KdcOrbitGpuScene *scene, float eye[4])
{
    const float (*a)[3] = scene->mesh.axes, *o = scene->mesh.origin;
    /* The screen's own axes in cells and steps: the columns of the inverse. */
    const float c0[3] = {a[1][1] * a[2][2] - a[2][1] * a[1][2], a[2][1] * a[0][2] - a[0][1] * a[2][2],
                         a[0][1] * a[1][2] - a[1][1] * a[0][2]};
    const float size = a[0][0] * c0[0] + a[1][0] * c0[1] + a[2][0] * c0[2];
    if (fabsf(size) < 1e-12f) return false;
    const float inverse[3][3] = {      /* row: course axis; column: right, down, near */
        {c0[0] / size, (a[2][0] * a[1][2] - a[1][0] * a[2][2]) / size, (a[1][0] * a[2][1] - a[2][0] * a[1][1]) / size},
        {c0[1] / size, (a[0][0] * a[2][2] - a[2][0] * a[0][2]) / size, (a[2][0] * a[0][1] - a[0][0] * a[2][1]) / size},
        {c0[2] / size, (a[1][0] * a[0][2] - a[0][0] * a[1][2]) / size, (a[0][0] * a[1][1] - a[1][0] * a[0][1]) / size}};
    const float k = (float)scene->perspective;
    for (unsigned row = 0; row < 3; ++row) {
        const float metric = (float)(row < 2 ? KDC_CELL_LENGTH : KDC_STEP_LENGTH), *m = inverse[row];
        eye[row] = metric * (k > 0 ? m[2] / k - (m[0] * o[0] + m[1] * o[1] + m[2] * o[2]) : m[2]);
    }
    eye[3] = k > 0;
    return true;
}

static void SetProps(const KdcOrbitGpuScene *scene)
{
    Program *p = &prop_pass;
    SetCamera(p, scene);
    float eye[4] = {0, 0, 1, 0};
    Eye(scene, eye);
    glUniform4fv(At(p, "eye"), 1, eye);
    /* Without the course's light, a lamp in the same place. */
    KdcLight light = scene->light;
    const bool own = light.mode == KDC_LIGHT_OFF;
    if (own) KdcLightFor(KDC_LIGHT_RICH, false, 0x808080, &light);
    float above[3], below[3], lamp[3];
    for (unsigned k = 0; k < 3; ++k) {
        lamp[k] = light.sun_color[k] / 0.42f;
        above[k] = light.sky_color[k] / 0.58f;
        below[k] = light.ground_color[k] / 0.58f;
    }
    glUniform3fv(At(p, "lamp"), 1, light.sun);
    glUniform3fv(At(p, "lampColor"), 1, lamp);
    glUniform3fv(At(p, "above"), 1, above);
    glUniform3fv(At(p, "below"), 1, below);
    Use(UNIT_FACE, face_image);
}

static void DrawProp(const KdcProps *props, const KdcProp *prop, bool cue)
{
    Program *p = &prop_pass;
    if (prop->first >= props->sources[prop->source].count ||
        prop->count > props->sources[prop->source].count - prop->first) return;
    float place[16] = {0}, turn[9], colors[KDC_PROP_COLORS][3];
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned k = 0; k < 4; ++k) place[k * 4 + row] = prop->at[row * 4 + k];
    place[15] = 1;
    for (unsigned row = 0; row < 3; ++row)
        for (unsigned k = 0; k < 3; ++k) turn[k * 3 + row] = prop->normal[row * 3 + k];
    for (unsigned i = 0; i < KDC_PROP_COLORS; ++i)
        for (unsigned k = 0; k < 3; ++k) colors[i][k] = (float)(prop->colors[i] >> (16 - 8 * k) & 255) / 255;
    glUniformMatrix4fv(At(p, "place"), 1, GL_FALSE, place);
    glUniformMatrix3fv(At(p, "turn"), 1, GL_FALSE, turn);
    glUniform3fv(At(p, "colors"), KDC_PROP_COLORS, colors[0]);
    glUniform1f(At(p, "opacity"), prop->opacity);
    glUniform1f(At(p, "glow"), prop->glow);
    glUniform1f(At(p, "gloss"), prop->gloss);
    glUniform1f(At(p, "reaches"), prop->reaches);
    glUniform1i(At(p, "kind"), (GLint)prop->kind);
    glUniform1i(At(p, "round_"), prop->round);
    glUniform1i(At(p, "ramp"), prop->ramp);
    glUniform1i(At(p, "face"), prop->face && props->face ? prop->asleep ? 2 : 1 : 0);
    glUniform1f(At(p, "smile"), prop->smile);
    glUniform1i(At(p, "joy"), prop->joy);
    glUniform1i(At(p, "ahead"), prop->ahead);
    glUniform1i(At(p, "cue"), cue);
    glBindVertexArray(prop_shapes[prop->source].vao);
    glDrawArrays(GL_TRIANGLES, (GLint)prop->first, (GLsizei)prop->count);
}

static void DrawSolids(const KdcOrbitGpuScene *scene)
{
    const KdcProps *props = scene->props;
    SetProps(scene);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_GEQUAL);
    /* A well is below the ground. Its mouth is marked where nothing hides it, and there the well
     * replaces the ground and its depth, so that a ball can go down into it. */
    bool any = false;
    for (unsigned i = 0; i < props->count; ++i) {
        const KdcProp *prop = &props->items[i];
        if (prop->kind != KDC_PROP_WELL) continue;
        KdcShapeRange ranges[KDC_SHAPES];
        unsigned count;
        KdcShapeVertices(ranges, &count);
        KdcProp mouth = *prop;
        mouth.first = ranges[KDC_SHAPE_CUP_MOUTH].first;
        mouth.count = ranges[KDC_SHAPE_CUP_MOUTH].count;
        mouth.kind = KDC_PROP_SOLID;
        if (!any) {
            const GLint zero = 0;
            glStencilMask(255);
            glClearBufferiv(GL_STENCIL, 0, &zero);
        }
        any = true;
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(GL_ALWAYS, 1, 255);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_FALSE);
        DrawProp(props, &mouth, false);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        glStencilFunc(GL_EQUAL, 1, 255);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        glDepthFunc(GL_ALWAYS);
        DrawProp(props, prop, false);
        glDepthFunc(GL_GEQUAL);
        glDisable(GL_STENCIL_TEST);
    }
    for (unsigned i = 0; i < props->count; ++i)
        if (props->items[i].kind == KDC_PROP_SOLID && props->items[i].opacity >= 1) DrawProp(props, &props->items[i], false);
    Use(UNIT_FACE, 0);
    glBindVertexArray(empty_vao);
    glDepthMask(GL_FALSE);
}

/* Glows and shades, shapes that are coming or going, and what the course hides. */
static void DrawVeils(const KdcOrbitGpuScene *scene)
{
    const KdcProps *props = scene->props;
    SetProps(scene);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    for (unsigned i = 0; i < props->count; ++i)
        if (props->items[i].kind == KDC_PROP_GLOW) DrawProp(props, &props->items[i], false);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    for (unsigned i = 0; i < props->count; ++i) {
        const KdcProp *prop = &props->items[i];
        if (prop->kind == KDC_PROP_SOLID && prop->opacity > 0 && prop->opacity < 1) DrawProp(props, prop, false);
    }
    glDepthFunc(GL_LESS);
    for (unsigned i = 0; i < props->count; ++i)
        if (props->items[i].cue && props->items[i].opacity > 0) DrawProp(props, &props->items[i], true);
    glDepthFunc(GL_GEQUAL);
    Use(UNIT_FACE, 0);
    glBindVertexArray(empty_vao);
}

/* A driver finishes a program at its first draw. For the particles and the ribbon that would be
 * in the middle of a shot, so each draws nothing once, as soon as there is a course. */
static void WarmPrograms(void)
{
    static GLuint warmed;
    if (warmed == particle_pass.id) return;
    warmed = particle_pass.id;
    const GLuint program[] = {decal_pass.id, body_pass.id, screen_pass.id, prop_pass.id, particle_pass.id, ribbon_pass.id};
    /* They need no buffers, and their samplers were set when they were linked. */
    glBindVertexArray(empty_vao);
    for (unsigned i = 0; i < sizeof(program) / sizeof(program[0]); ++i) {
        if (!program[i]) continue;
        glUseProgram(program[i]);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 1);
    }
}

static void DrawBlended(const KdcOrbitGpuScene *scene)
{
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    if (scene->props && scene->props->count) DrawVeils(scene);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    WarmPrograms();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    if (scene->particle_count) {
        glUseProgram(particle_pass.id);
        SetDepth(&particle_pass, scene);
        glUniform2f(At(&particle_pass, "outputSize"), (float)scene->width, (float)scene->height);
        Use(UNIT_DATA, particles_data.ring[ring].id);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)scene->particle_count);
    }
    if (scene->trajectory_count) {
        glUseProgram(ribbon_pass.id);
        SetDepth(&ribbon_pass, scene);
        glUniform2i(At(&ribbon_pass, "outputSize"), scene->width, scene->height);
        Use(UNIT_DATA, ribbon_data.ring[ring].id);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)scene->trajectory_count);
    }
    glDisable(GL_BLEND);
}

static void DrawHudMap(const KdcOrbitGpuScene *scene, const uint32_t *map, const uint8_t *shown,
                       int y0, int y1, int mode, bool blend)
{
    enum { ROWS = 240 };
    if (!map || y0 < 0 || y0 >= y1 || y1 - y0 > ROWS) return;
    const int width = scene->width / scene->scale, rows = y1 - y0;
    Image *image = &hud_map[hud_next % 4], *shown_image = &hud_mask[hud_next % 4];
    ++hud_next;
    Prepare(image, UNIT_HUD, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, width, ROWS, NULL, 0);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, rows, GL_RED_INTEGER, GL_UNSIGNED_INT, map);
    Prepare(shown_image, UNIT_HUD_MASK, GL_R8UI, GL_RED_INTEGER, GL_UNSIGNED_BYTE, width, ROWS, NULL, 0);
    if (shown) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, rows, GL_RED_INTEGER, GL_UNSIGNED_BYTE, shown);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    }
    if (blend) glEnable(GL_BLEND);
    Program *p = &hud_pass;
    glUseProgram(p->id);
    glUniform2i(At(p, "outputSize"), scene->width, scene->height);
    glUniform2i(At(p, "yRange"), y0 * scene->scale, y1 * scene->scale);
    glUniform1i(At(p, "scale"), scene->scale);
    glUniform1i(At(p, "rowOffset"), y0);
    glUniform1i(At(p, "hudMode"), mode);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);
}

/* The interface: its colours, or only that it is there. A blended target of floats is not to be
 * had everywhere, so those are two passes. */
static void DrawInterface(const KdcOrbitGpuScene *scene, bool colors)
{
    if (scene->hd_hud) {
        if (scene->window_rect_count) {
            Program *p = &rect_pass;
            glUseProgram(p->id);
            glUniform2i(At(p, "outputSize"), scene->width, scene->height);
            glUniform1ui(At(p, "rectColor"), scene->window_color);
            Use(UNIT_DATA, rects_data.ring[ring].id);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)scene->window_rect_count);
        }
    } else {
        DrawHudMap(scene, scene->pre_hud, NULL, scene->pre_hud_y0, scene->pre_hud_y1, 0, false);
    }
    if (scene->screen_count) {
        if (colors) glEnable(GL_BLEND);
        glUseProgram(screen_pass.id);
        Use(UNIT_DATA, pieces_data.ring[ring].id);
        DrawPieces(&screen_pass, scene, scene->decal_count + scene->body_count, scene->screen_count);
        glDisable(GL_BLEND);
    }
    if (scene->hd_hud) {
        DrawHudMap(scene, scene->post_hd_hud, NULL, scene->post_hd_hud_y0, scene->post_hd_hud_y1, 2, colors);
    } else if (scene->restore_mask) {
        DrawHudMap(scene, scene->restore_pixels, scene->restore_mask, scene->restore_y0, scene->restore_y1, 1, false);
    }
}

static void Resolve(GLbitfield what)
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, edges_frame);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, picture_frame);
    glBlitFramebuffer(0, 0, picture_width, picture_height, 0, 0, picture_width, picture_height, what, GL_NEAREST);
}

static bool Compose(const KdcOrbitGpuScene *scene)
{
    ring = (ring + 1) % SEGMENTS;
    if (!EnsureTargets(scene->width, scene->height) || (HasLight(scene) && !UploadGrid(scene->grid)) ||
        !UploadTerrain(scene) || !UploadScenery(scene) || !UploadPieces(scene) || !UploadRects(scene)) return false;
    UploadCourse(&scene->mesh);
    if (scene->props) UploadProps(scene->props);
    UploadAtlas();
    glDisable(GL_DITHER);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    if (NeedsMinified(scene) && !Minify(scene)) return false;
    glViewport(0, 0, scene->width, scene->height);
    glBindVertexArray(empty_vao);
    glActiveTexture(GL_TEXTURE0 + UNIT_DEPTH);
    glBindTexture(GL_TEXTURE_2D, 0);
    Use(UNIT_SURFACE, 0);

    /* The course's depth first, so that its costly colours are worked out once for each pixel. */
    const float nothing = 0, black[4] = {0, 0, 0, 0};
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GEQUAL);
    glDepthMask(GL_TRUE);
    glBindFramebuffer(GL_FRAMEBUFFER, surface_frame);
    glClearBufferfv(GL_DEPTH, 0, &nothing);
    glClearBufferfv(GL_COLOR, 0, black);
    DrawCourse(scene, &surface_pass);

    const GLuint whole = edge_samples ? edges_frame : picture_frame;
    glBindFramebuffer(GL_FRAMEBUFFER, whole);
    if (edge_samples) {
        glClearBufferfv(GL_DEPTH, 0, &nothing);
        if (HasLight(scene)) {
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
            DrawCourse(scene, &surface_pass);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        }
    }
    DrawCourse(scene, &course_pass);
    glDepthFunc(GL_EQUAL);
    glDepthMask(GL_FALSE);
    DrawBackground(scene);

    if (scene->decal_count) {
        /* These read the depth, so it may not be attached. */
        glBindFramebuffer(GL_FRAMEBUFFER, edge_samples ? edges_plain_frame : plain_frame);
        glDisable(GL_DEPTH_TEST);
        Use(UNIT_DEPTH, depth_image);
        Use(UNIT_SURFACE, surface);
        DrawDecals(scene);
        Use(UNIT_DEPTH, 0);
        Use(UNIT_SURFACE, 0);
        glEnable(GL_DEPTH_TEST);
        glBindFramebuffer(GL_FRAMEBUFFER, whole);
    }
    glDepthFunc(GL_GEQUAL);
    if (scene->props && scene->props->count) DrawSolids(scene);
    if (scene->body_count) DrawBodies(scene);
    DrawBlended(scene);
    const bool depth = scene->want_depth && float_target;
    if (edge_samples) Resolve(GL_COLOR_BUFFER_BIT | (depth ? GL_DEPTH_BUFFER_BIT : 0));

    glDisable(GL_DEPTH_TEST);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    glBindFramebuffer(GL_FRAMEBUFFER, plain_frame);
    DrawInterface(scene, true);
    if (depth) {
        glBindFramebuffer(GL_FRAMEBUFFER, result_frame);
        Use(UNIT_DEPTH, depth_image);
        glUseProgram(depth_pass.id);
        SetDepth(&depth_pass, scene);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        Use(UNIT_DEPTH, 0);
        DrawInterface(scene, false);
    }
    depth_written = depth;
    return glGetError() == GL_NO_ERROR;
}

/* ---- Interface ----------------------------------------------------------------------- */

static bool Start(void)
{
    if (ready) return true;
    if (unavailable) return false;
    const KdcGlState before = KdcGlSave();
    if (!Init()) unavailable = true;
    KdcGlRestore(&before);
    glActiveTexture(GL_TEXTURE0);
    while (glGetError() != GL_NO_ERROR) {}
    return ready;
}

void KdcOrbitHwSetSamples(int samples) { wanted_samples = samples; }

const KdcOrbitGpuAtlas *KdcOrbitHwBegin(void)
{
    if (!Start()) return NULL;
    if (overflowed || !atlas.epoch || kept >= KEPT_SLOTS) {
        kept = uploaded = 0;
        overflowed = false;
        ++atlas.epoch;
    }
    scratch = 0;
    atlas.add_hd_tile = AddHdTile;
    atlas.add_native_tile = AddNativeTile;
    atlas.projects = true;
    return &atlas;
}

unsigned KdcOrbitHwCompose(const KdcOrbitGpuScene *scene)
{
    depth_written = false;
    if (!ready || !scene || scene->scale < 1) return 0;
    const KdcGlState before = KdcGlSave();
    const bool timed = KdcOrbitTimeCourse();
    const bool made = Compose(scene);
    if (timed) glEndQuery(GL_TIME_ELAPSED);
    KdcGlRestore(&before);
    glActiveTexture(GL_TEXTURE0);
    if (!made) return 0;
    glBindTexture(GL_TEXTURE_2D, picture);
    if (!reported) {
        fprintf(stderr, "GPU orbit composition active (rasterizer, %d samples)\n", edge_samples ? edge_samples : 1);
        reported = true;
    }
    return picture;
}

unsigned KdcOrbitHwDepth(void) { return depth_written ? depth_result : 0; }

/* Drivers finish a program at its first use: a small scene uses them all while the game starts. */
void KdcOrbitHwPrewarm(int width, int height)
{
    static bool warm;
    if (warm || !KdcOrbitHwBegin()) return;
    warm = true;
    static KdcCourseGrid flat = {.width = 1, .height = 1, .revision = 1};
    static const KdcOrbitVertex corners[3] = {{.x = 0, .normal = {0, 0, 127, 0}}, {.x = 1, .normal = {0, 0, 127, 0}},
                                              {.y = 1, .normal = {0, 0, 127, 0}}};
    static const uint32_t colors[KDC_ORBIT_COLORS], none[128], line[16];
    static const uint8_t texel = 1;
    const KdcOrbitTexture art = {.texels = &texel, .stride = 1, .width = 1, .height = 1, .scale = 1,
                                 .colors = none, .revision = 1};
    const KdcOrbitGpuPiece piece = {.x1 = 8, .y1 = 8, .size = 8, .samples = 1, .scale = 1, .silhouette = true};
    const KdcTrajectorySegment segment = {.a_half = 1, .b_half = 1, .bx = 4};
    const KdcParticleInstance particle = {.half = 4};
    const KdcOrbitGpuRect rect = {0, 4, 0, 4};
    KdcOrbitGpuScene scene = {
        .width = width > 16 ? width : 16, .height = height > 16 ? height : 16, .scale = 1, .samples = 2,
        .mesh = {.vertices = corners, .vertex_count = 3, .revision = 0, .colors = colors,
                 .axes = {{16, 0, 0}, {0, 16, 0}, {0, 0, 1}}},
        .texture = &art, .grid = &flat, .to_world = {1, 0, 0, 0, 1, 0, 0, 0, 1},
        .light = {.mode = KDC_LIGHT_RICH, .contact_shadows = true, .sun = {0.5f, 0, 0.87f}, .contrast = 1},
        .decals = &piece, .decal_count = 1, .bodies = &piece, .body_count = 1, .screen = &piece, .screen_count = 1,
        .piece_cells = none, .piece_cell_count = 1, .trajectory = &segment, .trajectory_count = 1,
        .particles = &particle, .particle_count = 1, .window_rects = &rect, .window_rect_count = 1,
        .hd_hud = true, .post_hd_hud = line, .want_depth = true,
    };
    if (scene.width > kPpuBufWidth * 4) return;
    const bool was = reported;
    reported = true;
    KdcOrbitHwCompose(&scene);
    scene.sky.enabled = true;
    KdcOrbitHwCompose(&scene);
    reported = was;
    glFinish();
    while (glGetError() != GL_NO_ERROR) {}
}

bool KdcOrbitHwReadback(unsigned texture, uint8_t *pixels, size_t pitch, int width, int height)
{
    if (!texture || texture != picture || !pixels || pitch < (size_t)width * 4) return false;
    GLint previous;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, plain_frame);
    if (!embedded) {
        KdcGlReadPixels((GLint)(pitch / 4), width, height, pixels);
    } else {
        glPixelStorei(GL_PACK_ROW_LENGTH, (GLint)(pitch / 4));
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        for (int y = 0; y < height; ++y)
            for (uint8_t *p = pixels + (size_t)y * pitch, *end = p + 4 * (size_t)width; p < end; p += 4) {
                const uint8_t red = p[0];
                p[0] = p[2];
                p[2] = red;
            }
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)previous);
    return glGetError() == GL_NO_ERROR;
}

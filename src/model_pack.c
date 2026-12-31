/* Packs of 3D models. See model_pack.h. */
#include "model_pack.h"
#include "pack_reader.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    GLB_MAGIC = 0x46546c67, GLB_JSON = 0x4e4f534a, GLB_BIN = 0x004e4942,
    JSON_NODES = 32768, MANIFEST_MAX = 256 << 10, PATH_MAX_ = 1024, FILE_MAX_ = 240,
    FLOAT_COMPONENT = 5126, TRIANGLES = 4,
};
/* A model larger than the course is a mistake, and huge numbers would spoil the arithmetic. */
static const float kFarthest = 1e5f;

static bool Say(char *error, size_t size, const char *format, ...)
{
    if (error && size) {
        va_list values;
        va_start(values, format);
        vsnprintf(error, size, format, values);
        va_end(values);
    }
    return false;
}

/* ---- Binary glTF --------------------------------------------------------------------- */

typedef struct Glb {
    const KdcJson *root;
    const uint8_t *bin;
    size_t bin_size;
    KdcModel *model;
    unsigned vertex_room, key_room, keys;
    int node_of[KDC_MODEL_NODES];   /* place in the model, by place in the file */
    const char *wrong;
} Glb;

static uint32_t Word32(const uint8_t *p)
{
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static const KdcJson *Item(const KdcJson *array, long index)
{
    const KdcJson *item = array && array->kind == J_ARRAY && index >= 0 ? array->child : NULL;
    while (item && index-- > 0) item = item->next;
    return item;
}

static unsigned Items(const KdcJson *array)
{
    unsigned count = 0;
    for (const KdcJson *item = array && array->kind == J_ARRAY ? array->child : NULL; item; item = item->next) ++count;
    return count;
}

static bool Numbers(const KdcJson *object, const char *key, float *out, unsigned count, float most)
{
    const KdcJson *array = KdcJsonMember(object, key);
    if (!array) return true;                        /* `out` keeps its default */
    if (Items(array) != count) return false;
    const KdcJson *item = array->child;
    for (unsigned i = 0; i < count; ++i, item = item->next) {
        if (item->kind != J_NUMBER || !(fabs(item->number) <= most)) return false;
        out[i] = (float)item->number;
    }
    return true;
}

typedef struct Accessor {
    const uint8_t *data;
    unsigned count, stride, component, width;       /* width: numbers in an element */
    bool normalized;
} Accessor;

static unsigned ComponentSize(unsigned component)
{
    return component == 5120 || component == 5121 ? 1 : component == 5122 || component == 5123 ? 2 :
           component == 5125 || component == FLOAT_COMPONENT ? 4 : 0;
}

/* An accessor whose every element lies in the binary chunk. */
static bool Access(const Glb *g, long index, const char *type, Accessor *out)
{
    const KdcJson *a = Item(KdcJsonMember(g->root, "accessors"), index);
    const KdcJson *kind = KdcJsonMember(a, "type");
    if (!a || a->kind != J_OBJECT || KdcJsonMember(a, "sparse") || !kind || kind->kind != J_STRING ||
        strcmp(kind->text, type)) return false;
    const KdcJson *view = Item(KdcJsonMember(g->root, "bufferViews"), KdcJsonIndex(a, "bufferView", 1 << 20, -1));
    if (!view || KdcJsonIndex(view, "buffer", 0, -1) != 0) return false;
    const long offset = KdcJsonIndex(a, "byteOffset", KDC_MODEL_FILE_MAX, 0);
    const long view_offset = KdcJsonIndex(view, "byteOffset", KDC_MODEL_FILE_MAX, 0);
    const long length = KdcJsonIndex(view, "byteLength", KDC_MODEL_FILE_MAX, -1);
    const long count = KdcJsonIndex(a, "count", KDC_MODEL_FILE_MAX, -1);
    const long stride = KdcJsonIndex(view, "byteStride", 252, 0);
    const long component = KdcJsonIndex(a, "componentType", 6000, -1);
    if (offset < 0 || view_offset < 0 || length < 1 || count < 1 || stride < 0 || component < 0) return false;
    const unsigned width = !strcmp(type, "SCALAR") ? 1 : (unsigned)(type[3] - '0');
    const unsigned size = ComponentSize((unsigned)component);
    if (!size) return false;
    const unsigned element = size * width, step = stride ? (unsigned)stride : element;
    if (step < element || step % size || (offset + view_offset) % size) return false;
    if ((size_t)view_offset > g->bin_size || (size_t)length > g->bin_size - (size_t)view_offset ||
        (uint64_t)offset + (uint64_t)step * (uint64_t)(count - 1) + element > (uint64_t)length) return false;
    const KdcJson *normalized = KdcJsonMember(a, "normalized");
    *out = (Accessor){.data = g->bin + view_offset + offset, .count = (unsigned)count, .stride = step,
                      .component = (unsigned)component, .width = width,
                      .normalized = normalized && normalized->kind == J_TRUE};
    return true;
}

static float Number(const Accessor *a, unsigned element, unsigned k)
{
    const uint8_t *p = a->data + (size_t)element * a->stride + k * ComponentSize(a->component);
    float value;
    switch (a->component) {
    case 5120: return fmaxf((float)(int8_t)p[0] / 127, -1);
    case 5121: return (float)p[0] / 255;
    case 5122: return fmaxf((float)(int16_t)(p[0] | p[1] << 8) / 32767, -1);
    case 5123: return (float)(p[0] | p[1] << 8) / 65535;
    default: {
        const uint32_t bits = Word32(p);
        memcpy(&value, &bits, sizeof(value));
        return value;
    }
    }
}

static unsigned Index(const Accessor *a, unsigned element)
{
    const uint8_t *p = a->data + (size_t)element * a->stride;
    return a->component == 5121 ? p[0] : a->component == 5123 ? (unsigned)(p[0] | p[1] << 8) : Word32(p);
}

static uint8_t Byte(float share) { return (uint8_t)lrintf(255 * fminf(1, fmaxf(0, share))); }
/* Files hold colours in linear light. */
static float Encoded(float c) { return c <= 0.0031308f ? 12.92f * c : 1.055f * powf(c, 1 / 2.4f) - 0.055f; }

static bool Primitive(Glb *g, const KdcJson *primitive, unsigned node)
{
    if (KdcJsonIndex(primitive, "mode", 6, TRIANGLES) != TRIANGLES) return g->wrong = "only triangles can be drawn", false;
    const KdcJson *attributes = KdcJsonMember(primitive, "attributes");
    Accessor position, normal = {0}, color = {0}, index = {0};
    if (!Access(g, KdcJsonIndex(attributes, "POSITION", 1 << 20, -1), "VEC3", &position) ||
        position.component != FLOAT_COMPONENT) return g->wrong = "a mesh has no sound positions", false;
    const bool has_normal = KdcJsonMember(attributes, "NORMAL") != NULL;
    const bool has_color = KdcJsonMember(attributes, "COLOR_0") != NULL;
    const bool indexed = KdcJsonMember(primitive, "indices") != NULL;
    if (has_normal && (!Access(g, KdcJsonIndex(attributes, "NORMAL", 1 << 20, -1), "VEC3", &normal) ||
                       normal.component != FLOAT_COMPONENT || normal.count != position.count))
        return g->wrong = "a mesh has bad normals", false;
    if (has_color) {
        const long at = KdcJsonIndex(attributes, "COLOR_0", 1 << 20, -1);
        if ((!Access(g, at, "VEC4", &color) && !Access(g, at, "VEC3", &color)) || color.count != position.count ||
            (color.component != FLOAT_COMPONENT && !(color.normalized && color.component != 5125)))
            return g->wrong = "a mesh has bad colours", false;
    }
    if (indexed && (!Access(g, KdcJsonIndex(primitive, "indices", 1 << 20, -1), "SCALAR", &index) ||
                    (index.component != 5121 && index.component != 5123 && index.component != 5125)))
        return g->wrong = "a mesh has bad indices", false;
    const unsigned corners = indexed ? index.count : position.count;
    KdcModel *m = g->model;
    if (corners % 3) return g->wrong = "a triangle is not complete", false;
    if (corners > KDC_MODEL_VERTICES - m->vertex_count || m->part_count == KDC_MODEL_PARTS)
        return g->wrong = "the model is too large", false;
    float base[4] = {1, 1, 1, 1};
    if (KdcJsonMember(primitive, "material")) {
        const KdcJson *material = Item(KdcJsonMember(g->root, "materials"),
                                       KdcJsonIndex(primitive, "material", 1 << 16, -1));
        if (!material || !Numbers(KdcJsonMember(material, "pbrMetallicRoughness"), "baseColorFactor", base, 4, 1))
            return g->wrong = "a material is not sound", false;
    }
    if (m->vertex_count + corners > g->vertex_room) {
        const unsigned room = m->vertex_count + corners;
        KdcPropVertex *grown = realloc(m->vertices, room * sizeof(*grown));
        if (!grown) return g->wrong = "out of memory", false;
        m->vertices = grown;
        g->vertex_room = room;
    }
    KdcPropVertex *out = m->vertices + m->vertex_count;
    for (unsigned i = 0; i < corners; ++i) {
        const unsigned v = indexed ? Index(&index, i) : i;
        if (v >= position.count) return g->wrong = "an index is past the vertices", false;
        float at[3], up[3] = {0, 0, 0}, share[3];
        for (unsigned k = 0; k < 3; ++k) {
            at[k] = Number(&position, v, k);
            if (!(fabsf(at[k]) <= kFarthest)) return g->wrong = "a position is out of range", false;
            if (has_normal) up[k] = Number(&normal, v, k);
            if (!(fabsf(up[k]) <= 2)) return g->wrong = "a mesh has bad normals", false;
            share[k] = base[k] * (has_color ? Number(&color, v, k) : 1);
            if (!(share[k] >= 0 && share[k] <= 1)) return g->wrong = "a colour is out of range", false;
        }
        out[i] = (KdcPropVertex){.x = at[0], .y = at[1], .z = at[2],
            .color = {Byte(Encoded(share[0])), Byte(Encoded(share[1])), Byte(Encoded(share[2])), 255}};
        const float length = sqrtf(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
        for (unsigned k = 0; k < 3; ++k) out[i].normal[k] = (int8_t)lrintf(127 * up[k] / fmaxf(length, 1e-6f));
    }
    for (unsigned i = 0; i < corners && !has_normal; i += 3) {
        /* Flat triangles. */
        const KdcPropVertex *p = out + i;
        const float a[3] = {p[1].x - p[0].x, p[1].y - p[0].y, p[1].z - p[0].z};
        const float b[3] = {p[2].x - p[0].x, p[2].y - p[0].y, p[2].z - p[0].z};
        const float n[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        const float length = fmaxf(sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), 1e-20f);
        for (unsigned c = 0; c < 3; ++c)
            for (unsigned k = 0; k < 3; ++k) out[i + c].normal[k] = (int8_t)lrintf(127 * n[k] / length);
    }
    m->parts[m->part_count++] = (KdcModelPart){m->vertex_count, corners, node};
    m->vertex_count += corners;
    return true;
}

static bool Nodes(Glb *g, const KdcJson *list, int parent);

static bool Node(Glb *g, long index, int parent)
{
    KdcModel *m = g->model;
    const KdcJson *node = Item(KdcJsonMember(g->root, "nodes"), index);
    if (!node || index >= KDC_MODEL_NODES || m->node_count == KDC_MODEL_NODES) return g->wrong = "too many nodes", false;
    if (g->node_of[index] >= 0) return g->wrong = "the nodes are not a tree", false;
    const unsigned at = m->node_count++;
    g->node_of[index] = (int)at;
    KdcModelNode *out = &m->nodes[at];
    *out = (KdcModelNode){.parent = parent, .turn = {0, 0, 0, 1}, .scale = {1, 1, 1}};
    if (KdcJsonMember(node, "matrix")) return g->wrong = "a node has a matrix; export places, turns and scales", false;
    if (!Numbers(node, "translation", out->move, 3, kFarthest) || !Numbers(node, "rotation", out->turn, 4, 1.01f) ||
        !Numbers(node, "scale", out->scale, 3, 1e4f)) return g->wrong = "a node is not sound", false;
    if (KdcJsonMember(node, "mesh")) {
        const KdcJson *mesh = Item(KdcJsonMember(g->root, "meshes"), KdcJsonIndex(node, "mesh", 1 << 16, -1));
        const KdcJson *primitives = KdcJsonMember(mesh, "primitives");
        if (!primitives || primitives->kind != J_ARRAY) return g->wrong = "a node has no mesh", false;
        for (const KdcJson *p = primitives->child; p; p = p->next)
            if (!Primitive(g, p, at)) return false;
    }
    const KdcJson *children = KdcJsonMember(node, "children");
    return !children || Nodes(g, children, (int)at);
}

/* A node is visited once, so this ends. */
static bool Nodes(Glb *g, const KdcJson *list, int parent)
{
    for (const KdcJson *n = list->kind == J_ARRAY ? list->child : NULL; n; n = n->next) {
        if (n->kind != J_NUMBER || !(n->number >= 0 && n->number < KDC_MODEL_NODES) || n->number != floor(n->number))
            return g->wrong = "too many nodes", false;
        if (!Node(g, (long)n->number, parent)) return false;
    }
    return true;
}

static const float *Keys(Glb *g, const Accessor *a, float most)
{
    const unsigned count = a->count * a->width;
    if (a->component != FLOAT_COMPONENT || a->count > KDC_MODEL_KEYS || count > KDC_MODEL_KEYS - g->keys) return NULL;
    float *out = g->model->keys + g->keys;
    for (unsigned i = 0; i < a->count; ++i)
        for (unsigned k = 0; k < a->width; ++k) {
            const float value = Number(a, i, k);
            if (!(fabsf(value) <= most)) return NULL;
            out[i * a->width + k] = value;
        }
    g->keys += count;
    return out;
}

static bool Animation(Glb *g)
{
    static const char *const kPaths[] = {"translation", "rotation", "scale"};
    KdcModel *m = g->model;
    const KdcJson *animation = Item(KdcJsonMember(g->root, "animations"), 0);
    if (!animation) return true;
    const KdcJson *channels = KdcJsonMember(animation, "channels"), *samplers = KdcJsonMember(animation, "samplers");
    m->keys = malloc(KDC_MODEL_KEYS * sizeof(*m->keys));
    if (!m->keys) return g->wrong = "out of memory", false;
    for (const KdcJson *c = channels && channels->kind == J_ARRAY ? channels->child : NULL; c; c = c->next) {
        const KdcJson *target = KdcJsonMember(c, "target"), *path = KdcJsonMember(target, "path");
        const long node = KdcJsonIndex(target, "node", KDC_MODEL_NODES - 1, -1);
        const KdcJson *sampler = Item(samplers, KdcJsonIndex(c, "sampler", 1 << 16, -1));
        const KdcJson *blend = KdcJsonMember(sampler, "interpolation");
        unsigned kind = 0;
        while (kind < 3 && !(path && path->kind == J_STRING && !strcmp(path->text, kPaths[kind]))) ++kind;
        if (kind == 3 || node < 0 || g->node_of[node] < 0) continue;       /* morphs, or outside the scene */
        Accessor times, values;
        if (m->track_count == KDC_MODEL_TRACKS ||
            !Access(g, KdcJsonIndex(sampler, "input", 1 << 20, -1), "SCALAR", &times) ||
            !Access(g, KdcJsonIndex(sampler, "output", 1 << 20, -1), kind == 1 ? "VEC4" : "VEC3", &values) ||
            times.count != values.count || (blend && (blend->kind != J_STRING || !strcmp(blend->text, "CUBICSPLINE"))))
            return g->wrong = "an animation is not sound", false;
        KdcModelTrack *track = &m->tracks[m->track_count];
        *track = (KdcModelTrack){.node = (unsigned)g->node_of[node], .path = kind, .count = times.count,
            .steps = blend && !strcmp(blend->text, "STEP"),
            .times = Keys(g, &times, 3600), .values = Keys(g, &values, kind == 1 ? 1.01f : kFarthest)};
        if (!track->times || !track->values) return g->wrong = "an animation is not sound", false;
        for (unsigned i = 0; i < track->count; ++i)
            if (track->times[i] < (i ? track->times[i - 1] : 0)) return g->wrong = "an animation is not sound", false;
        m->seconds = fmaxf(m->seconds, track->times[track->count - 1]);
        ++m->track_count;
    }
    return true;
}

static bool Fill(Glb *g)
{
    const KdcJson *version = KdcJsonMember(KdcJsonMember(g->root, "asset"), "version");
    if (!version || version->kind != J_STRING || strncmp(version->text, "2.", 2))
        return g->wrong = "it is not glTF 2", false;
    const KdcJson *buffers = KdcJsonMember(g->root, "buffers");
    if (Items(buffers) > 1 || KdcJsonMember(Item(buffers, 0), "uri"))
        return g->wrong = "its data must be in the file itself", false;
    if (Items(KdcJsonMember(g->root, "extensionsRequired"))) return g->wrong = "it requires an extension", false;
    const KdcJson *scene = Item(KdcJsonMember(g->root, "scenes"), KdcJsonIndex(g->root, "scene", 1 << 10, 0));
    const KdcJson *nodes = KdcJsonMember(scene, "nodes");
    for (unsigned i = 0; i < KDC_MODEL_NODES; ++i) g->node_of[i] = -1;
    if (nodes && !Nodes(g, nodes, -1)) return false;
    if (!g->model->vertex_count) return g->wrong = "there is nothing to draw in it", false;
    return Animation(g);
}

KdcModel *KdcModelParse(const uint8_t *glb, size_t size, char *error, size_t error_size)
{
    if (!glb || size < 20 || size > KDC_MODEL_FILE_MAX || Word32(glb) != GLB_MAGIC || Word32(glb + 4) != 2 ||
        Word32(glb + 8) != size || Word32(glb + 16) != GLB_JSON || Word32(glb + 12) > size - 20)
        return Say(error, error_size, "it is not a binary glTF 2 file"), NULL;
    const size_t text = Word32(glb + 12), next = 20 + ((text + 3) & ~(size_t)3);
    Glb g = {0};
    if (next + 8 <= size && Word32(glb + next + 4) == GLB_BIN && Word32(glb + next) <= size - next - 8) {
        g.bin = glb + next + 8;
        g.bin_size = Word32(glb + next);
    }
    KdcJsonText *json = KdcJsonRead((const char *)glb + 20, text, JSON_NODES);
    g.model = calloc(1, sizeof(*g.model));
    if (!json || !g.model) g.wrong = "out of memory";
    else if (!json->root || json->root->kind != J_OBJECT) g.wrong = "its description is not valid JSON";
    else {
        g.root = json->root;
        if (Fill(&g)) {
            free(json);
            return g.model;
        }
    }
    free(json);
    KdcModelFree(g.model);
    Say(error, error_size, "%s", g.wrong);
    return NULL;
}

void KdcModelFree(KdcModel *model)
{
    if (!model) return;
    free(model->vertices);
    free(model->keys);
    free(model);
}

/* ---- Poses --------------------------------------------------------------------------- */

static void Sample(const KdcModelTrack *t, float seconds, float *out)
{
    const unsigned width = t->path == 1 ? 4 : 3;
    unsigned next = 0;
    while (next < t->count && t->times[next] <= seconds) ++next;
    const unsigned to = next < t->count ? next : t->count - 1, from = next ? next - 1 : 0;
    const float *a = t->values + from * width, *b = t->values + to * width;
    const float span = t->times[to] - t->times[from];
    float share = span > 0 && !t->steps ? (seconds - t->times[from]) / span : 0;
    float sign = 1;
    if (t->path == 1) sign = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0 ? -1.0f : 1.0f;
    for (unsigned k = 0; k < width; ++k) out[k] = a[k] + (sign * b[k] - a[k]) * share;
}

void KdcModelPose(const KdcModel *model, double seconds, float at[KDC_MODEL_NODES][12])
{
    const float when = model->seconds > 0 ? (float)fmod(fmax(0, seconds), model->seconds) : 0;
    KdcModelNode nodes[KDC_MODEL_NODES];
    memcpy(nodes, model->nodes, model->node_count * sizeof(*nodes));
    for (unsigned i = 0; i < model->track_count; ++i) {
        const KdcModelTrack *t = &model->tracks[i];
        KdcModelNode *n = &nodes[t->node];
        Sample(t, when, t->path == 0 ? n->move : t->path == 1 ? n->turn : n->scale);
    }
    for (unsigned i = 0; i < model->node_count; ++i) {
        const KdcModelNode *n = &nodes[i];
        const float length = fmaxf(sqrtf(n->turn[0] * n->turn[0] + n->turn[1] * n->turn[1] +
                                         n->turn[2] * n->turn[2] + n->turn[3] * n->turn[3]), 1e-6f);
        const float x = n->turn[0] / length, y = n->turn[1] / length, z = n->turn[2] / length, w = n->turn[3] / length;
        const float r[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                               {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                               {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
        float own[12];
        for (unsigned row = 0; row < 3; ++row) {
            for (unsigned k = 0; k < 3; ++k) own[row * 4 + k] = r[row][k] * n->scale[k];
            own[row * 4 + 3] = n->move[row];
        }
        if (n->parent < 0) { memcpy(at[i], own, sizeof(own)); continue; }
        const float *p = at[n->parent];             /* parents come first */
        for (unsigned row = 0; row < 3; ++row)
            for (unsigned k = 0; k < 4; ++k)
                at[i][row * 4 + k] = p[row * 4] * own[k] + p[row * 4 + 1] * own[4 + k] + p[row * 4 + 2] * own[8 + k] +
                                     (k == 3 ? p[row * 4 + 3] : 0);
    }
}

/* ---- Packs --------------------------------------------------------------------------- */

struct KdcModelPack {
    char name[96];
    unsigned count, rejected, models;
    KdcModelBinding bindings[KDC_MODELS];
    char files[KDC_MODELS][FILE_MAX_];
    KdcModel *model[KDC_MODELS];
};

bool KdcModelFileAllowed(const char *file)
{
    const size_t length = file ? strlen(file) : 0;
    if (length < 5 || length >= FILE_MAX_ || strcmp(file + length - 4, ".glb") || file[0] == '/') return false;
    for (const char *c = file; *c; ++c)
        if ((unsigned char)*c < 0x20 || strchr("\\:*?\"<>|", *c)) return false;
    /* No empty part, and none of dots alone. */
    for (const char *part = file; part;) {
        const char *end = strchr(part, '/');
        const size_t size = end ? (size_t)(end - part) : strlen(part);
        if (!size || strspn(part, ".") >= size) return false;
        part = end ? end + 1 : NULL;
    }
    return true;
}

/* "ball:0", "foe:12", "task:73", "star". */
static bool Role(const char *key, KdcModelRole *role, unsigned *id)
{
    static const struct { const char *name; unsigned ids; } kRoles[KDC_MODEL_ROLES] = {
        [KDC_MODEL_BALL] = {"ball", 2}, [KDC_MODEL_FOE] = {"foe", 24},
        [KDC_MODEL_TASK] = {"task", 128}, [KDC_MODEL_STAR] = {"star", 1}};
    for (unsigned i = 0; i < KDC_MODEL_ROLES; ++i) {
        const size_t length = strlen(kRoles[i].name);
        if (strncmp(key, kRoles[i].name, length)) continue;
        const char *rest = key + length;
        unsigned value = 0;
        if (kRoles[i].ids > 1) {
            if (*rest++ != ':' || !*rest || strlen(rest) > 3) return false;
            for (; *rest; ++rest) {
                if (*rest < '0' || *rest > '9') return false;
                value = value * 10 + (unsigned)(*rest - '0');
            }
            if (value >= kRoles[i].ids) return false;
        } else if (*rest) return false;
        *role = (KdcModelRole)i;
        *id = value;
        return true;
    }
    return false;
}

/* The whole of a file, or NULL if it is missing or too large. */
static uint8_t *Contents(const char *path, size_t most, size_t *size)
{
    FILE *source = KdcOpenFile(path);
    if (!source) return NULL;
    uint8_t *data = NULL;
    size_t room = 0;
    *size = 0;
    for (;;) {
        if (*size == room) {
            room = room ? room * 2 : 65536;
            uint8_t *grown = room <= 2 * most + 65536 ? realloc(data, room) : NULL;
            if (!grown) break;
            data = grown;
        }
        const size_t got = fread(data + *size, 1, room - *size, source);
        *size += got;
        if (*size > most) break;
        if (!got) {
            fclose(source);
            return data;
        }
    }
    fclose(source);
    free(data);
    return NULL;
}

static bool Bind(KdcModelPack *pack, const char *folder, const KdcJson *entry, size_t *used, char *error, size_t size)
{
    KdcModelBinding b = {.scale = 1};
    const char *key = entry->key;
    if (!Role(key, &b.role, &b.id)) return Say(error, size, "%.40s: there is no such thing on the course.", key);
    const KdcJson *file = entry->kind == J_OBJECT ? KdcJsonMember(entry, "file") : entry;
    float turn = 0;
    const KdcJson *scale = KdcJsonMember(entry, "scale"), *way = KdcJsonMember(entry, "turn");
    if (scale) b.scale = scale->kind == J_NUMBER ? (float)scale->number : 0;
    if (way) turn = way->kind == J_NUMBER ? (float)way->number : 1000;
    if (!file || file->kind != J_STRING || !(b.scale >= 0.001f && b.scale <= 1000) || !(fabsf(turn) <= 360))
        return Say(error, size, "%s: expected a file, and perhaps a scale and a turn in degrees.", key);
    b.turn = turn * 0.017453293f;
    if (!KdcModelFileAllowed(file->text))
        return Say(error, size, "%s: the file must be a .glb inside the pack's folder.", key);
    for (unsigned i = 0; i < pack->count; ++i)
        if (pack->bindings[i].role == b.role && pack->bindings[i].id == b.id)
            return Say(error, size, "%s: named twice.", key);
    unsigned at = 0;
    while (at < pack->models && strcmp(pack->files[at], file->text)) ++at;
    if (at == pack->models) {
        char path[PATH_MAX_ + FILE_MAX_ + 2], why[160] = "";
        snprintf(path, sizeof(path), "%s/%s", folder, file->text);
        if (!KdcPathInside(folder, path))
            return Say(error, size, "%s: %s is not in the pack's folder.", key, file->text);
        size_t length;
        uint8_t *data = Contents(path, KDC_MODEL_FILE_MAX, &length);
        if (!data) return Say(error, size, "%s: %s is too large.", key, file->text);
        if (length > KDC_MODEL_PACK_MAX - *used) {
            free(data);
            return Say(error, size, "%s: the pack is too large.", key);
        }
        *used += length;
        KdcModel *model = KdcModelParse(data, length, why, sizeof(why));
        free(data);
        if (!model) return Say(error, size, "%s: %s: %s.", key, file->text, why);
        snprintf(pack->files[at], sizeof(pack->files[at]), "%s", file->text);
        pack->model[pack->models++] = model;
    }
    b.index = at;
    b.model = pack->model[at];
    pack->bindings[pack->count++] = b;
    return true;
}

KdcModelPack *KdcModelPackLoad(const char *path, char *error, size_t size)
{
    static const char kFile[] = "manifest.json";
    if (error && size) *error = '\0';
    char folder[PATH_MAX_], file[PATH_MAX_ + sizeof(kFile) + 1];
    size_t length = path ? strlen(path) : 0;
    if (!length || length >= sizeof(folder)) return Say(error, size, "Choose a manifest.json."), NULL;
    strcpy(folder, path);
    if (length > sizeof(kFile) - 1 && !strcmp(folder + length - (sizeof(kFile) - 1), kFile) &&
        strchr("/\\", folder[length - sizeof(kFile)])) folder[length -= sizeof(kFile) - 1] = '\0';
    while (length > 1 && strchr("/\\", folder[length - 1])) folder[--length] = '\0';
    snprintf(file, sizeof(file), "%s/%s", folder, kFile);
    size_t bytes = 0;
    uint8_t *text = Contents(file, MANIFEST_MAX, &bytes);
    if (!text) return Say(error, size, "There is no manifest.json in that folder, or it is too large."), NULL;
    KdcJsonText *json = KdcJsonRead((const char *)text, bytes, 1024);
    free(text);
    KdcModelPack *pack = calloc(1, sizeof(*pack));
    const KdcJson *root = json ? json->root : NULL, *models = KdcJsonMember(root, "models");
    if (!json || !pack) Say(error, size, "Out of memory.");
    else if (!root) Say(error, size, "manifest.json is not valid JSON.");
    else if (KdcJsonIndex(root, "format", 1 << 20, 0) != 1) Say(error, size, "manifest.json must say \"format\": 1.");
    else if (!models || models->kind != J_OBJECT || !models->child) Say(error, size, "manifest.json names no models.");
    else {
        const KdcJson *name = KdcJsonMember(root, "name");
        const char *last = folder;
        for (const char *c = folder; *c; ++c)
            if ((*c == '/' || *c == '\\') && c[1]) last = c + 1;
        snprintf(pack->name, sizeof(pack->name), "%.90s", name && name->kind == J_STRING && *name->text ? name->text : last);
        size_t used = 0;
        for (const KdcJson *m = models->child; m; m = m->next)
            /* Keep the first complaint. */
            if (pack->count == KDC_MODELS ||
                !Bind(pack, folder, m, &used, pack->rejected ? NULL : error, size)) ++pack->rejected;
    }
    free(json);
    if (pack && pack->count) return pack;
    KdcModelPackFree(pack);
    return NULL;
}

void KdcModelPackFree(KdcModelPack *pack)
{
    if (!pack) return;
    for (unsigned i = 0; i < pack->models; ++i) KdcModelFree(pack->model[i]);
    free(pack);
}

const char *KdcModelPackName(const KdcModelPack *pack) { return pack->name; }

unsigned KdcModelPackCount(const KdcModelPack *pack, unsigned *rejected)
{
    if (rejected) *rejected = pack->rejected;
    return pack->count;
}

const KdcModel *KdcModelPackModel(const KdcModelPack *pack, unsigned index)
{
    return pack && index < pack->models ? pack->model[index] : NULL;
}

const KdcModelBinding *KdcModelPackFind(const KdcModelPack *pack, KdcModelRole role, unsigned id)
{
    for (unsigned i = 0; pack && i < pack->count; ++i)
        if (pack->bindings[i].role == role && pack->bindings[i].id == id) return &pack->bindings[i];
    return NULL;
}

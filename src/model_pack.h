#ifndef KDC_MODEL_PACK_H
#define KDC_MODEL_PACK_H

/* 3D models that the player supplies: a folder with a manifest.json that names a binary glTF file
 * (.glb) for things on the course. What has no model keeps the game's own look. docs/models.md.
 * Every number of a file is checked before it is used; nothing here knows the emulated machine. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct KdcPropVertex {
    float x, y, z;
    int8_t normal[4];
    /* Red, green, blue, and 255; or a brightness three times, and a place in the prop's own colours. */
    uint8_t color[4];
} KdcPropVertex;

/* What a model can stand for. The numbers are the game's: docs/course-foes.md, docs/course-actors.md. */
typedef enum KdcModelRole {
    KDC_MODEL_BALL,                 /* id: the player, 0 or 1 */
    KDC_MODEL_FOE,                  /* id: FOE_KIND, 0 to 23 */
    KDC_MODEL_TASK,                 /* id: the task type of any other actor, 0 to 127 */
    KDC_MODEL_STAR,                 /* the star that a foe turns into */
    KDC_MODEL_ROLES
} KdcModelRole;

enum {
    KDC_MODELS = 64,
    KDC_MODEL_NODES = 128, KDC_MODEL_PARTS = 128, KDC_MODEL_TRACKS = 256,
    KDC_MODEL_KEYS = 65536,         /* numbers, in all tracks of a file */
    KDC_MODEL_VERTICES = 196608,    /* corners of triangles in a file */
    KDC_MODEL_FILE_MAX = 16 << 20,
    KDC_MODEL_PACK_MAX = 96 << 20,  /* all files of a pack together */
};

typedef struct KdcModelNode {
    int parent;                     /* an earlier node, or -1 */
    float move[3], turn[4], scale[3];
} KdcModelNode;
typedef struct KdcModelPart { unsigned first, count, node; } KdcModelPart;
typedef struct KdcModelTrack {
    unsigned node, path, count;     /* path: 0 move, 1 turn, 2 scale */
    bool steps;                     /* holds each key instead of blending */
    const float *times, *values;
} KdcModelTrack;

typedef struct KdcModel {
    KdcPropVertex *vertices;
    unsigned vertex_count, part_count, node_count, track_count;
    KdcModelPart parts[KDC_MODEL_PARTS];
    KdcModelNode nodes[KDC_MODEL_NODES];
    KdcModelTrack tracks[KDC_MODEL_TRACKS];
    float *keys;
    float seconds;                  /* of the first animation; 0 without one */
} KdcModel;

/* Rows of three by four: what a node does to its vertices, `seconds` into the animation. */
void KdcModelPose(const KdcModel *model, double seconds, float at[KDC_MODEL_NODES][12]);
/* A .glb in memory. NULL, with the reason in `error`, for anything that is not entirely sound. */
KdcModel *KdcModelParse(const uint8_t *glb, size_t size, char *error, size_t error_size);
void KdcModelFree(KdcModel *model);

typedef struct KdcModelBinding {
    KdcModelRole role;
    unsigned id;
    float scale, turn;              /* cells for one unit of the file; radians */
    const KdcModel *model;
    unsigned index;                 /* of the model in its pack */
} KdcModelBinding;

typedef struct KdcModelPack KdcModelPack;
/* Reads `path`, a folder or the manifest.json in it. Files that are not sound are left out and
 * `error` says why the first one was; NULL when nothing is left. */
KdcModelPack *KdcModelPackLoad(const char *path, char *error, size_t size);
void KdcModelPackFree(KdcModelPack *pack);
const char *KdcModelPackName(const KdcModelPack *pack);
unsigned KdcModelPackCount(const KdcModelPack *pack, unsigned *rejected);
const KdcModel *KdcModelPackModel(const KdcModelPack *pack, unsigned index);
/* NULL: draw it as if there were no pack. */
const KdcModelBinding *KdcModelPackFind(const KdcModelPack *pack, KdcModelRole role, unsigned id);
/* Whether the text may name a file of a pack: relative, and without a way up or out. */
bool KdcModelFileAllowed(const char *file);

#endif

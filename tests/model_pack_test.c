/* Reads what tests/test_course_3d_props.py makes: src/model_pack.c, without a GPU or a ROM. */
#include "model_pack.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *Read(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    if (!file) exit(3);
    fseek(file, 0, SEEK_END);
    *size = (size_t)ftell(file);
    rewind(file);
    uint8_t *data = malloc(*size);
    if (fread(data, 1, *size, file) != *size) exit(3);
    fclose(file);
    return data;
}

static int Parse(const char *path, double seconds)
{
    size_t size;
    char error[200] = "";
    uint8_t *data = Read(path, &size);
    KdcModel *model = KdcModelParse(data, size, error, sizeof(error));
    free(data);
    if (!model) return printf("refused: %s\n", error), 0;
    static float at[KDC_MODEL_NODES][12];
    KdcModelPose(model, seconds, at);
    float low[3] = {1e9f, 1e9f, 1e9f}, high[3] = {-1e9f, -1e9f, -1e9f};
    for (unsigned p = 0; p < model->part_count; ++p)
        for (unsigned i = 0; i < model->parts[p].count; ++i) {
            const KdcPropVertex *v = &model->vertices[model->parts[p].first + i];
            for (unsigned k = 0; k < 3; ++k) {
                const float *m = at[model->parts[p].node] + 4 * k, x = m[0] * v->x + m[1] * v->y + m[2] * v->z + m[3];
                low[k] = fminf(low[k], x);
                high[k] = fmaxf(high[k], x);
            }
        }
    printf("vertices %u parts %u nodes %u tracks %u seconds %.2f\n", model->vertex_count, model->part_count,
           model->node_count, model->track_count, model->seconds);
    printf("box %.3f %.3f %.3f to %.3f %.3f %.3f\n", low[0], low[1], low[2], high[0], high[1], high[2]);
    const KdcPropVertex *v = model->vertices;
    printf("first %d %d %d color %02x%02x%02x\n", v->normal[0], v->normal[1], v->normal[2], v->color[0], v->color[1], v->color[2]);
    KdcModelFree(model);
    return 0;
}

/* Broken copies of a sound file. The sanitizers watch. */
static int Fuzz(const char *path, unsigned rounds)
{
    size_t size;
    uint8_t *whole = Read(path, &size);
    unsigned long long state = 88172645463325252ull;
    unsigned sound = 0;
#define RANDOM() (state ^= state << 13, state ^= state >> 7, state ^= state << 17, (unsigned)(state >> 20))
    for (unsigned round = 0; round < rounds; ++round) {
        size_t length = round % 4 ? size : RANDOM() % (size + 1);
        uint8_t *copy = malloc(length ? length : 1);        /* its own block, so that a read past it shows */
        memcpy(copy, whole, length);
        for (unsigned n = RANDOM() % 6 + (round % 4 != 0); n && length; --n) {
            const size_t at = RANDOM() % length;
            const unsigned way = RANDOM() % 4;
            /* Digits stay digits, so that the text still reads and the numbers are wrong. */
            if (copy[at] >= '0' && copy[at] <= '9') copy[at] = (uint8_t)('0' + RANDOM() % 10);
            else if (way == 0) copy[at] = (uint8_t)RANDOM();
            else if (way == 1) copy[at] ^= (uint8_t)(1u << RANDOM() % 8);
            else if (way == 2) copy[at] = 0xff;
        }
        if (length >= 12 && round % 3) for (unsigned k = 0; k < 4; ++k) copy[8 + k] = (uint8_t)(length >> 8 * k);
        char error[64];
        KdcModel *model = KdcModelParse(copy, length, error, sizeof(error));
        free(copy);
        if (!model) continue;
        ++sound;
        static float at[KDC_MODEL_NODES][12];
        KdcModelPose(model, RANDOM() % 100 / 10.0, at);
        for (unsigned p = 0; p < model->part_count; ++p)
            if (model->parts[p].node >= model->node_count ||
                model->parts[p].first + model->parts[p].count > model->vertex_count) return 4;
        KdcModelFree(model);
    }
    free(whole);
    printf("fuzzed %u, %u still sound\n", rounds, sound);
    return 0;
}

static int Load(const char *path)
{
    char error[256] = "";
    KdcModelPack *pack = KdcModelPackLoad(path, error, sizeof(error));
    if (!pack) return printf("none: %s\n", error), 0;
    unsigned rejected;
    const unsigned count = KdcModelPackCount(pack, &rejected);
    printf("%s: %u models, %u left out: %s\n", KdcModelPackName(pack), count, rejected, error);
    static const char *const kNames[KDC_MODEL_ROLES] = {"ball", "foe", "task", "star"};
    static const unsigned kIds[KDC_MODEL_ROLES] = {2, 24, 128, 1};
    for (unsigned role = 0; role < KDC_MODEL_ROLES; ++role)
        for (unsigned id = 0; id < kIds[role]; ++id) {
            const KdcModelBinding *b = KdcModelPackFind(pack, (KdcModelRole)role, id);
            if (b) printf("%s %u: model %u, %u vertices, scale %.2f turn %.2f\n", kNames[role], id, b->index,
                          b->model->vertex_count, b->scale, b->turn);
        }
    KdcModelPackFree(pack);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[1], "parse")) return Parse(argv[2], atof(argv[3]));
    if (argc == 4 && !strcmp(argv[1], "fuzz")) return Fuzz(argv[2], (unsigned)atoi(argv[3]));
    if (argc == 3 && !strcmp(argv[1], "load")) return Load(argv[2]);
    if (argc == 3 && !strcmp(argv[1], "allowed")) return puts(KdcModelFileAllowed(argv[2]) ? "yes" : "no"), 0;
    return 2;
}

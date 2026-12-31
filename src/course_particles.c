/* Particles of the course view: sparks, dust, rings, stars, confetti and drops. They live in the
 * course's space, move once per simulated frame and always the same way for the same events. */
#include "course_effects.h"

#include <math.h>
#include <string.h>

typedef struct Particle {
    KdcParticleKind kind;
    double x, y, z, was_x, was_y, was_z, vx, vy, vz;
    double size, turn, spin;
    unsigned age, life;            /* life 0: a free place */
    uint32_t color;
} Particle;

typedef struct Nature {
    double gravity, drag, bounce;  /* steps per frame squared; share of speed kept; of a fall */
    double grow;                   /* size at the end over size at the start */
    bool flat;                     /* lies on the course */
} Nature;
static const Nature kNature[KDC_PARTICLE_KINDS] = {
    [KDC_PARTICLE_SPARK] = {0.010, 0.94, 0.45, 0.4, false},
    [KDC_PARTICLE_PUFF] = {-0.0012, 0.90, 0, 2.1, false},
    [KDC_PARTICLE_RING] = {0, 0, 0, 6.0, true},
    [KDC_PARTICLE_STAR] = {0.007, 0.96, 0.55, 0.7, false},
    [KDC_PARTICLE_CONFETTI] = {0.0045, 0.955, 0, 1.0, false},
    [KDC_PARTICLE_DROP] = {0.014, 0.985, 0, 0.7, false},
};

static Particle particles[KDC_PARTICLES];
static unsigned next;
static uint32_t noise;
static bool used;

static double Random(double low, double high)
{
    noise ^= noise << 13;
    noise ^= noise >> 17;
    noise ^= noise << 5;
    return low + (high - low) * (noise / 4294967296.0);
}

void KdcParticlesReset(void)
{
    if (!used) return;             /* this is called often */
    used = false;
    memset(particles, 0, sizeof(particles));
    next = 0;
    noise = 0x4b44432d;
}

void KdcParticlesEmit(const KdcBurst *burst)
{
    if ((unsigned)burst->kind >= KDC_PARTICLE_KINDS || !burst->life || !burst->colors || !burst->color_count ||
        !(burst->size > 0) || !isfinite(burst->x + burst->y + burst->z)) return;
    if (!noise) noise = 0x4b44432d;
    used = true;
    const double phase = Random(0, 2 * KDC_CAMERA_PI);
    for (unsigned i = 0; i < burst->count && i < KDC_PARTICLES; ++i) {
        Particle *p = &particles[next];
        next = (next + 1) % KDC_PARTICLES;
        /* Evenly around, each a little off. */
        const double turn = phase + 2 * KDC_CAMERA_PI * (i + Random(-0.4, 0.4)) / burst->count;
        const double speed = burst->speed * Random(0.45, 1), start = burst->spread * Random(0.2, 1);
        *p = (Particle){
            .kind = burst->kind,
            .x = burst->x + start * cos(turn), .y = burst->y + start * sin(turn), .z = burst->z,
            .vx = speed * cos(turn), .vy = speed * sin(turn), .vz = burst->lift * Random(0.5, 1.1),
            .size = burst->size * (kNature[burst->kind].flat ? 1 : Random(0.65, 1.2)),
            .turn = Random(0, 2 * KDC_CAMERA_PI), .spin = Random(-0.3, 0.3),
            .life = (unsigned)(burst->life * (kNature[burst->kind].flat ? 1 : Random(0.7, 1)) + 1),
            .color = burst->colors[i % burst->color_count],
        };
        p->was_x = p->x;
        p->was_y = p->y;
        p->was_z = p->z;
    }
}

void KdcParticlesStep(const KdcCourseGeometry *geometry)
{
    for (unsigned i = 0; i < KDC_PARTICLES; ++i) {
        Particle *p = &particles[i];
        if (!p->life) continue;
        if (++p->age >= p->life) { p->life = 0; continue; }
        const Nature *n = &kNature[p->kind];
        p->was_x = p->x;
        p->was_y = p->y;
        p->was_z = p->z;
        p->vz -= n->gravity;
        p->vx *= n->drag;
        p->vy *= n->drag;
        if (p->kind == KDC_PARTICLE_CONFETTI) {
            /* It flutters: falls no faster than paper, and sways. */
            p->vz = fmax(p->vz, -0.06);
            p->vx += 0.0016 * sin(p->turn + p->age * 0.21);
            p->vy += 0.0016 * cos(p->turn * 1.7 + p->age * 0.17);
        }
        p->x += p->vx;
        p->y += p->vy;
        p->z += p->vz;
        p->turn += p->spin;
        double ground;
        if (n->flat || n->gravity <= 0 || p->vz >= 0 || !geometry ||
            !KdcCourseGeometrySample(geometry, p->x, p->y, &ground) ||
            p->z > ground || p->was_z < ground - 1) continue;
        p->z = ground;
        p->vz = -p->vz * n->bounce;
        if (n->bounce == 0) p->vx = p->vy = p->vz = p->spin = 0;
    }
}

unsigned KdcParticlesAlive(void)
{
    unsigned alive = 0;
    for (unsigned i = 0; i < KDC_PARTICLES; ++i) alive += particles[i].life != 0;
    return alive;
}

unsigned KdcParticlesDraw(double alpha, const KdcCourseCamera *camera, int width, int height,
                          int scale, KdcParticleInstance *out, unsigned capacity)
{
    unsigned count = 0;
    if (!(camera->zoom > 0)) return 0;
    alpha = isfinite(alpha) ? fmax(0, fmin(1, alpha)) : 1;
    const KdcCameraLean lean = KdcCameraLeanOf(camera);
    const double k = KdcCameraPerspective(camera, height);
    (void)scale;
    for (unsigned at = 0; at < KDC_PARTICLES && count < capacity; ++at) {
        /* The oldest first, so newer ones lie on top. */
        const Particle *p = &particles[(next + at) % KDC_PARTICLES];
        if (!p->life) continue;
        const Nature *n = &kNature[p->kind];
        const KdcCameraPoint point = KdcCameraProject(camera, p->was_x + (p->x - p->was_x) * alpha,
            p->was_y + (p->y - p->was_y) * alpha, p->was_z + (p->z - p->was_z) * alpha, width, height);
        if (k > 0 && 1 - k * point.depth < KDC_CAMERA_NEAR) continue;
        const double age = fmin(1, fmax(0, (p->age - 1 + alpha) / p->life));
        const double swell = n->flat ? 1 - (1 - age) * (1 - age) : age;
        const double half = 0.5 * p->size * (1 + (n->grow - 1) * swell) * KdcCameraScaleAt(camera, point.depth, height);
        if (point.x + half < 0 || point.y + half < 0 || point.x - half > width || point.y - half > height)
            continue;
        out[count++] = (KdcParticleInstance){
            .x = (float)point.x, .y = (float)point.y, .half = (float)half,
            .depth = (float)(point.depth + 6), .turn = (float)(p->turn + p->spin * (alpha - 1)),
            .squash = (float)(n->flat ? fmin(1, lean.down) : 1), .age = (float)age,
            .color = p->color, .kind = (uint32_t)p->kind,
        };
    }
    return count;
}

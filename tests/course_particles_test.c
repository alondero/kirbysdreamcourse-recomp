/* Particles and trails: life, repeatability, interpolation, bouncing and reset. */
#include "course_effects.h"
#include "course_trajectory.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static const uint32_t colors[2] = {0xffffffff, 0xffffd23f};
static KdcParticleInstance now[KDC_PARTICLES], before[KDC_PARTICLES], after[KDC_PARTICLES];
static KdcCourseCamera camera;

static unsigned Draw(double alpha, KdcParticleInstance *out)
{
    return KdcParticlesDraw(alpha, &camera, 256, 224, 1, out, KDC_PARTICLES);
}

static void Emit(KdcParticleKind kind, unsigned count, unsigned life)
{
    KdcParticlesEmit(&(KdcBurst){kind, count, 4, 4, 2, 0.1, 0.05, 0.12, 8, life, colors, 2});
}

static void Life(void)
{
    for (unsigned kind = 0; kind < KDC_PARTICLE_KINDS; ++kind) {
        KdcParticlesReset();
        assert(KdcParticlesAlive() == 0 && Draw(1, now) == 0);
        Emit(kind, 9, 12);
        assert(KdcParticlesAlive() == 9);
        unsigned last = 9;
        for (unsigned i = 0; i < 13; ++i) {
            KdcParticlesStep(NULL);
            assert(KdcParticlesAlive() <= last);
            last = KdcParticlesAlive();
            const unsigned drawn = Draw(1, now);
            for (unsigned p = 0; p < drawn; ++p) assert(now[p].kind == kind && now[p].age >= 0 && now[p].age <= 1);
        }
        assert(last == 0 && Draw(1, now) == 0);
    }
    /* More than there is room for replaces the oldest. */
    for (unsigned i = 0; i < 30; ++i) Emit(KDC_PARTICLE_SPARK, 100, 60);
    assert(KdcParticlesAlive() == KDC_PARTICLES);
    KdcParticlesReset();
    assert(KdcParticlesAlive() == 0);
    /* Nothing sensible to emit. */
    KdcParticlesEmit(&(KdcBurst){KDC_PARTICLE_SPARK, 5, NAN, 0, 0, 0, 0, 0, 8, 10, colors, 2});
    KdcParticlesEmit(&(KdcBurst){KDC_PARTICLE_KINDS, 5, 0, 0, 0, 0, 0, 0, 8, 10, colors, 2});
    KdcParticlesEmit(&(KdcBurst){KDC_PARTICLE_SPARK, 5, 0, 0, 0, 0, 0, 0, 8, 10, colors, 0});
    assert(KdcParticlesAlive() == 0);
}

static void Repeats(void)
{
    unsigned counts[2];
    for (unsigned run = 0; run < 2; ++run) {
        KdcParticlesReset();
        for (unsigned i = 0; i < 20; ++i) {
            if (i % 5 == 0) Emit(i % KDC_PARTICLE_KINDS, 7, 30);
            KdcParticlesStep(NULL);
        }
        counts[run] = Draw(0.3, run ? after : before);
    }
    assert(counts[0] && counts[0] == counts[1] && !memcmp(before, after, counts[0] * sizeof(before[0])));
}

static void Between(void)
{
    KdcParticlesReset();
    Emit(KDC_PARTICLE_SPARK, 12, 40);
    for (unsigned i = 0; i < 6; ++i) KdcParticlesStep(NULL);
    const unsigned count = Draw(0, before);
    assert(count == 12 && Draw(0.5, now) == count && Draw(1, after) == count);
    double moved = 0;
    for (unsigned i = 0; i < count; ++i) {
        assert(fabs(now[i].x - (before[i].x + after[i].x) / 2) < 1e-3);
        assert(fabs(now[i].y - (before[i].y + after[i].y) / 2) < 1e-3);
        moved += fabs(after[i].x - before[i].x);
    }
    assert(moved > 0.1);
}

static void Trails(void)
{
    static KdcTrajectorySegment segments[256];
    KdcTrailsReset();
    assert(KdcTrailsDraw(KDC_TRAIL_VIBRANT, 0, 1, 0, &camera, 256, 224, 1, segments, 256) == 0);
    for (unsigned i = 0; i < 40; ++i) KdcTrailsStep(0, 2 + i * 0.08, 4, 2, 0, true, 0xffff80c0);
    assert(KdcTrailsDraw(KDC_TRAIL_OFF, 0, 1, 40, &camera, 256, 224, 1, segments, 256) == 0);
    const unsigned drawn = KdcTrailsDraw(KDC_TRAIL_VIBRANT, 0, 1, 40, &camera, 256, 224, 1, segments, 256);
    assert(drawn > 8 && drawn <= 256);
    const unsigned clear = KdcTrailsDraw(KDC_TRAIL_VIBRANT, 12, 1, 40, &camera, 256, 224, 1, segments, 256);
    assert(clear > 4 && clear < drawn);
    /* It ends behind the ball once the ball stops. */
    for (unsigned i = 0; i < KDC_TRAIL_FRAMES + 2; ++i) KdcTrailsStep(0, 5.12, 4, 2, 0, false, 0xffff80c0);
    assert(KdcTrailsDraw(KDC_TRAIL_VIBRANT, 0, 1, 70, &camera, 256, 224, 1, segments, 256) == 0);
}

int main(void)
{
    KdcCameraReset(&camera);
    camera.target_x = camera.target_y = 4;
    Life();
    Repeats();
    Between();
    Trails();
    puts("particles ok");
    return 0;
}

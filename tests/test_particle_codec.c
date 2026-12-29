#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "particle_codec.h"

static int failures = 0;

#define CHECK(cond, msg)                                              \
    do {                                                              \
        if (!(cond)) {                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, msg); \
            failures++;                                               \
        }                                                             \
    } while (0)

static int near(float a, float b, float tol)
{
    return fabsf(a - b) <= tol;
}

static void test_layout_extremes(void)
{
    ParticleState s = { -1.0f, -1.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0u };
    ParticleWord w = particle_pack(&s);
    CHECK(w.x == 0u, "min position packs to zero low word");
    CHECK(w.y == 0u, "min position, zero velocity and phase pack to zero high word");

    s.px = s.py = s.pz = 1.0f;
    w = particle_pack(&s);
    CHECK(w.x == 0xFFFFFFFFu, "max x/y pack to all ones in low word");
    CHECK(w.y == 0xFFu, "max z packs to 0xFF in high word with zero velocity");

    s.px = s.py = s.pz = 0.0f;
    s.phase = 63u;
    w = particle_pack(&s);
    CHECK((w.y >> 26) == 63u, "phase occupies bits 26..31");
    CHECK((w.y & 0xFFu) == 128u, "z=0 maps to mid-range unorm8 code");
}

static void test_roundtrip_tolerance(void)
{
    const float pos_tol_xy = 2.0f / 65535.0f;
    const float pos_tol_z = 2.0f / 255.0f;
    const float vel_tol = PARTICLE_VEL_MAX / 31.0f;
    float worst_xy = 0.0f;
    float worst_z = 0.0f;
    float worst_v = 0.0f;
    uint32_t phase_errors = 0u;

    for (uint32_t i = 0; i < 4096u; ++i) {
        ParticleState in;
        ParticleState out;
        particle_init(i, &in);
        ParticleWord w = particle_pack(&in);
        particle_unpack(w, &out);

        float dxy = fmaxf(fabsf(out.px - in.px), fabsf(out.py - in.py));
        float dz = fabsf(out.pz - in.pz);
        float dv = fmaxf(fabsf(out.vx - in.vx), fmaxf(fabsf(out.vy - in.vy), fabsf(out.vz - in.vz)));
        if (dxy > worst_xy) worst_xy = dxy;
        if (dz > worst_z) worst_z = dz;
        if (dv > worst_v) worst_v = dv;
        if (out.phase != in.phase) phase_errors++;
    }
    CHECK(worst_xy <= pos_tol_xy, "xy position roundtrip exceeds unorm16 half step");
    CHECK(worst_z <= pos_tol_z, "z position roundtrip exceeds unorm8 half step");
    CHECK(worst_v <= vel_tol, "velocity roundtrip exceeds snorm6 half step");
    CHECK(phase_errors == 0u, "phase roundtrip must be exact");
}

static void test_out_of_range_is_clamped(void)
{
    ParticleState in = { 5.0f, -7.0f, 2.0f, 1.0f, -1.0f, 0.0f, 64u };
    ParticleState out;
    particle_unpack(particle_pack(&in), &out);
    CHECK(near(out.px, 1.0f, 1e-4f), "x above range clamps to +1");
    CHECK(near(out.py, -1.0f, 1e-4f), "y below range clamps to -1");
    CHECK(near(out.pz, 1.0f, 1e-2f), "z above range clamps to +1");
    CHECK(near(out.vx, PARTICLE_VEL_MAX, PARTICLE_VEL_MAX / 31.0f), "velocity above range clamps to +VEL_MAX");
    CHECK(out.phase == 0u, "phase is masked to 6 bits");
}

static void test_step_reflects_at_bounds(void)
{
    ParticleState s = { 0.995f, 0.0f, 0.0f, 0.01f, 0.0f, 0.0f, 0u };
    particle_step(&s, 1.0f);
    CHECK(near(s.px, 0.995f, 1e-5f), "reflected position mirrors back inside the box");
    CHECK(near(s.vx, -0.01f, 1e-6f), "velocity flips after reflection");

    ParticleState t = { -0.995f, 0.0f, 0.0f, -0.01f, 0.0f, 0.0f, 0u };
    particle_step(&t, 1.0f);
    CHECK(near(t.px, -0.995f, 1e-5f), "lower bound reflection");
    CHECK(near(t.vx, 0.01f, 1e-6f), "lower bound flips velocity to positive");
}

static void test_step_keeps_particles_bounded(void)
{
    ParticleState s;
    particle_init(12345u, &s);
    for (uint32_t k = 0; k < 20000u; ++k) {
        particle_step(&s, 1.0f);
        if (s.px > 1.0f || s.px < -1.0f || s.py > 1.0f || s.py < -1.0f || s.pz > 1.0f || s.pz < -1.0f) {
            CHECK(0, "particle escaped the [-1, 1] box");
            break;
        }
    }
}

static void test_words_reference_is_deterministic(void)
{
    ParticleWord *a = malloc(4096u * sizeof(*a));
    ParticleWord *b = malloc(4096u * sizeof(*b));
    if (!a || !b) {
        fprintf(stderr, "allocation failed\n");
        free(a);
        free(b);
        exit(1);
    }
    particle_init_words(a, 4096u);
    particle_init_words(b, 4096u);
    particle_step_words(a, 4096u, 50u, 1.0f);
    particle_step_words(b, 4096u, 50u, 1.0f);
    int same = 1;
    int distinct_x = 0;
    for (uint32_t i = 0; i < 4096u; ++i) {
        if (a[i].x != b[i].x || a[i].y != b[i].y) same = 0;
        if (a[i].x != a[0].x) distinct_x = 1;
    }
    CHECK(same, "identical inputs must produce identical words");
    CHECK(distinct_x, "init must spread particles across the box");
    free(a);
    free(b);
}

int main(void)
{
    test_layout_extremes();
    test_roundtrip_tolerance();
    test_out_of_range_is_clamped();
    test_step_reflects_at_bounds();
    test_step_keeps_particles_bounded();
    test_words_reference_is_deterministic();
    if (failures) {
        fprintf(stderr, "%d particle codec check(s) failed\n", failures);
        return 1;
    }
    printf("particle codec tests passed\n");
    return 0;
}

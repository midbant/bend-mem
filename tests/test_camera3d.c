#include <math.h>
#include <stdio.h>

#include "camera3d.h"

static int failures = 0;

static void check(int ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

static void transform(const float m[16], const float p[3], float out[4])
{
    for (int row = 0; row < 4; ++row) {
        out[row] = m[0 * 4 + row] * p[0] + m[1 * 4 + row] * p[1] + m[2 * 4 + row] * p[2] + m[3 * 4 + row];
    }
}

static void to_ndc(const float m[16], const float p[3], float ndc[3])
{
    float clip[4];
    transform(m, p, clip);
    ndc[0] = clip[0] / clip[3];
    ndc[1] = clip[1] / clip[3];
    ndc[2] = clip[2] / clip[3];
}

static int near_f(float a, float b) { return fabsf(a - b) < 1e-4f; }

int main(void)
{
    const float aspect = 16.0f / 9.0f;
    const float fov = 50.0f * 3.14159265f / 180.0f;
    float m[16];

    camera3d_orbit_view_proj(0.0f, 0.0f, 3.5f, aspect, fov, m);
    float ndc[3];
    const float origin[3] = { 0.0f, 0.0f, 0.0f };
    to_ndc(m, origin, ndc);
    check(near_f(ndc[0], 0.0f) && near_f(ndc[1], 0.0f), "orbit: origin projects to screen centre");
    check(ndc[2] > 0.0f && ndc[2] < 1.0f, "orbit: depth of origin lies in Vulkan [0, 1]");

    const float up_point[3] = { 0.0f, 1.0f, 0.0f };
    to_ndc(m, up_point, ndc);
    check(ndc[1] < 0.0f, "orbit: world +Y is towards the top of the screen (Vulkan Y-down NDC)");

    const float near_point[3] = { 0.0f, 0.0f, 0.0f };
    const float far_point[3] = { 0.0f, 0.0f, -1.0f };
    float depth_near[3], depth_far[3];
    camera3d_orbit_view_proj(0.0f, 0.0f, 3.0f, aspect, fov, m);
    to_ndc(m, near_point, depth_near);
    to_ndc(m, far_point, depth_far);
    check(depth_near[2] < depth_far[2], "orbit: nearer point has smaller depth");

    const float pitch_extreme = 3.14159265f / 2.0f;
    camera3d_orbit_view_proj(0.3f, pitch_extreme, 3.5f, aspect, fov, m);
    int finite = 1;
    for (int i = 0; i < 16; ++i) finite = finite && isfinite(m[i]);
    check(finite, "orbit: pitch at 90 degrees is clamped and stays finite");

    const float cam_pos[3] = { 0.0f, 0.0f, -5.0f };
    camera3d_free_view_proj(cam_pos, 0.0f, 0.0f, aspect, fov, m);
    to_ndc(m, origin, ndc);
    check(near_f(ndc[0], 0.0f) && near_f(ndc[1], 0.0f), "free: origin is centred when looking straight at it");
    check(ndc[2] > 0.0f && ndc[2] < 1.0f, "free: origin depth lies in [0, 1]");

    float identity[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    float product[16];
    camera3d_multiply(identity, m, product);
    int same = 1;
    for (int i = 0; i < 16; ++i) same = same && near_f(product[i], m[i]);
    check(same, "multiply: identity is neutral");

    if (failures) {
        fprintf(stderr, "%d camera3d check(s) failed\n", failures);
        return 1;
    }
    printf("camera3d: all checks passed\n");
    return 0;
}

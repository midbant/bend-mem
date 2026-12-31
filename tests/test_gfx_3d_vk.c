#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <GLFW/glfw3.h>

#include "buffer_bridge.h"
#include "gfx.h"
#include "io_glfw_bridge.h"
#include "particle_codec.h"

/*
 * Headless check of the 3D points path on a real Vulkan device (run under Xvfb with lavapipe).
 * Stubs replace the Bend runtime: buffer handle 1 is the 1M uvec2 particle buffer and window
 * handle 1 is a hidden GLFW window. Run with VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation to
 * have validation messages printed; the caller counts them.
 * Usage: test_gfx_3d_vk <init.spv> <step.spv> <points.vert.spv> <points.frag.spv> <frames> <legacy.vert.spv> <legacy.frag.spv>
 * Also runs the legacy 64-byte instanced path so the 2D pipelines are covered.
 */

#define REQUIRE(call, what)                                              \
    do {                                                                 \
        int code_ = (call);                                              \
        if (code_ != 0) {                                                \
            fprintf(stderr, "%s failed (code %d)\n", what, code_);       \
            return 1;                                                    \
        }                                                                \
    } while (0)

static uint32_t *g_particles = NULL;
static size_t g_particles_size = 0;
static float *g_legacy = NULL;
static size_t g_legacy_size = 0;
static GLFWwindow *g_window = NULL;

int bend_buffer_view(uint32_t handle, void **ptr, size_t *size, uint32_t *stride)
{
    if (handle == 2u && g_legacy) {
        *ptr = g_legacy;
        *size = g_legacy_size;
        *stride = 64u;
        return 0;
    }
    if (handle != 1u || !g_particles)
        return EINVAL;
    *ptr = g_particles;
    *size = g_particles_size;
    *stride = PARTICLE_BYTES;
    return 0;
}

int io_glfw_get_window(uint32_t handle, struct GLFWwindow **out_window)
{
    if (handle != 1u || !g_window)
        return EINVAL;
    *out_window = g_window;
    return 0;
}

/* Bend runtime hooks referenced by the *_run wrappers; the harness never calls those wrappers. */
uintptr_t io_res(void *env, void *work, uintptr_t value)
{
    (void)env;
    (void)work;
    return value;
}

void io_eff(uint32_t id, uintptr_t (*fn)(void *, uintptr_t *, void *))
{
    (void)id;
    (void)fn;
}

char *io_cstr(void *env, uintptr_t term, uint64_t *length)
{
    (void)env;
    (void)term;
    *length = 0;
    return NULL;
}

int main(int argc, char **argv)
{
    if (argc < 8) {
        fprintf(stderr, "usage: %s <init.spv> <step.spv> <points.vert.spv> <points.frag.spv> <frames> <legacy.vert.spv> <legacy.frag.spv>\n", argv[0]);
        return 2;
    }
    uint32_t frames = (uint32_t)strtoul(argv[5], NULL, 10);
    const uint32_t count = PARTICLE_COUNT_1M;
    const uint32_t workgroups = (count + PARTICLE_WORKGROUP_SIZE - 1u) / PARTICLE_WORKGROUP_SIZE;

    g_particles_size = (size_t)count * PARTICLE_BYTES;
    g_particles = calloc(count, PARTICLE_BYTES);
    if (!g_particles) return 1;

    if (!glfwInit()) {
        fprintf(stderr, "glfwInit failed\n");
        return 1;
    }
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    g_window = glfwCreateWindow(640, 360, "gfx 3d headless", NULL, NULL);
    if (!g_window) {
        fprintf(stderr, "glfwCreateWindow failed\n");
        glfwTerminate();
        return 1;
    }

    uint32_t gfx = 0;
    REQUIRE(gfx_init(1u, &gfx), "gfx_init");

    uint32_t instance = 0;
    REQUIRE(gfx_bind_instance_buffer(gfx, 1u, PARTICLE_BYTES, &instance), "gfx_bind_instance_buffer (stride 8)");

    uint32_t init_pipeline = 0, step_pipeline = 0;
    REQUIRE(gfx_create_compute_pipeline(gfx, argv[1], &init_pipeline), "create init pipeline");
    REQUIRE(gfx_create_compute_pipeline(gfx, argv[2], &step_pipeline), "create step pipeline");
    REQUIRE(gfx_bind_compute_buffer(gfx, init_pipeline, 0, 1u), "bind init buffer");
    REQUIRE(gfx_bind_compute_buffer(gfx, step_pipeline, 0, 1u), "bind step buffer");
    REQUIRE(gfx_dispatch_compute(gfx, init_pipeline, workgroups, 1, 1), "dispatch init");

    uint32_t points = 0;
    REQUIRE(gfx_create_points_pipeline(gfx, argv[3], argv[4], &points), "create points pipeline");
    REQUIRE(gfx_set_orbit_camera(gfx, 0.6f, 0.35f, 3.5f), "set orbit camera");

    for (uint32_t f = 0; f < frames; ++f) {
        REQUIRE(gfx_dispatch_compute(gfx, step_pipeline, workgroups, 1, 1), "dispatch step");
        REQUIRE(gfx_begin_frame(gfx, 0.01f, 0.02f, 0.04f, 1.0f), "begin_frame");
        REQUIRE(gfx_draw_points(gfx, points, 1u, count), "draw_points 1M");
        if (gfx_draw_points(gfx, points, 1u, count + 1u) != EINVAL) {
            fprintf(stderr, "draw_points accepted a count larger than the buffer\n");
            return 1;
        }
        REQUIRE(gfx_end_frame(gfx), "end_frame");
    }

    if (gfx_set_free_camera(gfx, 0.0f, 0.5f, -4.0f, 0.0f, 0.1f) != 0) {
        fprintf(stderr, "set free camera failed\n");
        return 1;
    }
    REQUIRE(gfx_begin_frame(gfx, 0.0f, 0.0f, 0.0f, 1.0f), "begin_frame (free camera)");
    REQUIRE(gfx_draw_points(gfx, points, 1u, count), "draw_points (free camera)");
    REQUIRE(gfx_end_frame(gfx), "end_frame (free camera)");

    /* Resize: forces swapchain recreation, which must also rebuild depth and the points pipeline. */
    glfwSetWindowSize(g_window, 800, 450);
    glfwPollEvents();
    for (uint32_t f = 0; f < 3u; ++f) {
        REQUIRE(gfx_dispatch_compute(gfx, step_pipeline, workgroups, 1, 1), "dispatch step (resize)");
        REQUIRE(gfx_begin_frame(gfx, 0.0f, 0.0f, 0.0f, 1.0f), "begin_frame (resize)");
        REQUIRE(gfx_draw_points(gfx, points, 1u, count), "draw_points (resize)");
        REQUIRE(gfx_end_frame(gfx), "end_frame (resize)");
    }

    REQUIRE(gfx_shutdown(gfx), "gfx_shutdown");

    /* Legacy 2D instanced path (64-byte instances, no depth test): must still render unchanged. */
    g_legacy_size = (size_t)1000 * 64u;
    g_legacy = calloc(1000u, 64u);
    if (!g_legacy) return 1;
    REQUIRE(gfx_init(1u, &gfx), "gfx_init (legacy 2D)");
    uint32_t legacy_instances = 0;
    REQUIRE(gfx_bind_instance_buffer(gfx, 2u, 64u, &legacy_instances), "bind 64-byte instances");
    uint32_t legacy_shader = 0;
    REQUIRE(gfx_create_shader(gfx, argv[6], argv[7], &legacy_shader), "create 2D shader");
    for (uint32_t f = 0; f < 2u; ++f) {
        REQUIRE(gfx_begin_frame(gfx, 0.0f, 0.0f, 0.0f, 1.0f), "begin_frame (legacy 2D)");
        REQUIRE(gfx_draw_instanced(gfx, legacy_shader, 2u, 1000u), "draw_instanced (legacy 2D)");
        REQUIRE(gfx_end_frame(gfx), "end_frame (legacy 2D)");
    }
    REQUIRE(gfx_shutdown(gfx), "gfx_shutdown (legacy 2D)");
    free(g_legacy);

    glfwDestroyWindow(g_window);
    glfwTerminate();
    free(g_particles);
    printf("gfx 3d headless: %u points-frames + 1 free-camera frame, %u points; legacy 2D: 2 frames\n", frames, count);
    return 0;
}

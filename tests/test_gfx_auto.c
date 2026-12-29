#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "buffer_bridge.h"
#include "gfx_select.h"
#include "ui.h"

/*
 * Headless-capable UI check for the gfx dispatcher: opens a window through io_glfw_init_auto,
 * draws a few UI frames (panel, text, button, slider, progress bar) and shuts down.
 * BEND_EXPECT_BACKEND=vulkan|opengl-fallback makes the run fail if another backend was chosen.
 * The UI path does not use buffers; the stub only satisfies the linker.
 */

int io_glfw_init_auto(uint32_t width, uint32_t height, uint32_t *out_handle);
int io_glfw_shutdown_auto(uint32_t handle);

int bend_buffer_view(uint32_t handle, void **ptr, size_t *size, uint32_t *stride)
{
    (void)handle;
    (void)ptr;
    (void)size;
    (void)stride;
    return ENOTSUP;
}

#define CHECK(expr)                                                              \
    do {                                                                         \
        if (!(expr)) {                                                           \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #expr); \
            return 1;                                                            \
        }                                                                        \
    } while (0)

int main(void)
{
    uint32_t window = 0u;
    int code = io_glfw_init_auto(640u, 360u, &window);
    if (code) {
        fprintf(stderr, "window creation failed (code %d)\n", code);
        return 1;
    }
    uint32_t ui = 0u;
    code = ui_init(window, &ui);
    if (code) {
        fprintf(stderr, "ui_init failed (code %d)\n", code);
        return 1;
    }
    const char *backend = gfx_backend_name();
    const char *expected = getenv("BEND_EXPECT_BACKEND");
    if (expected && strcmp(expected, backend) != 0) {
        fprintf(stderr, "expected backend %s, got %s\n", expected, backend);
        return 1;
    }

    uint32_t clicked = 0u;
    float slider_value = 0.4f;
    float slider_out = slider_value;
    for (int frame = 0; frame < 5; ++frame) {
        CHECK(ui_begin(ui) == 0);
        CHECK(ui_panel(ui, 24.0f, 24.0f, 420.0f, 200.0f, 0x1E2330FFu) == 0);
        CHECK(ui_text(ui, 40.0f, 40.0f, "bend-SDK UI", 0xE6EDF3FFu) == 0);
        CHECK(ui_button(ui, 40.0f, 80.0f, 140.0f, 32.0f, "Click", &clicked) == 0);
        CHECK(ui_slider_f32(ui, 40.0f, 130.0f, 300.0f, 24.0f, slider_value, 0.0f, 1.0f, &slider_out) == 0);
        slider_value = slider_out;
        CHECK(ui_progress_bar(ui, 40.0f, 170.0f, 300.0f, 16.0f, slider_value) == 0);
        CHECK(ui_end(ui) == 0);
    }
    CHECK(ui_shutdown(ui) == 0);
    CHECK(io_glfw_shutdown_auto(window) == 0);
    printf("gfx fallback UI: %d frames on backend %s\n", 5, backend);
    return 0;
}

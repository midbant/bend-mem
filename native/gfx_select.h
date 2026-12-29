#ifndef BEND_GFX_SELECT_H
#define BEND_GFX_SELECT_H

#include <stdint.h>

/*
 * Backend selection for the gfx API. The Vulkan backend is preferred when the window was
 * created for Vulkan (see io_glfw_init_auto); otherwise the OpenGL fallback is used.
 * Only one backend is active per process.
 */

typedef enum GfxBackendRequest {
    GFX_REQUEST_AUTO = 0,
    GFX_REQUEST_VK = 1,
    GFX_REQUEST_FALLBACK = 2
} GfxBackendRequest;

/*
 * Reads --gfx=auto|vk|fallback from the command line (Linux, /proc/self/cmdline), then the
 * BEND_GFX environment variable. The command line wins. Default is auto.
 */
int gfx_backend_request_from_environment(GfxBackendRequest *out);

/*
 * Light Vulkan check that needs glfwInit(): loader, instance, a hidden test surface and a
 * device with swapchain, graphics+compute and present support. No logical device, swapchain or
 * buffers are created. Returns 1 when Vulkan can be used.
 */
int gfx_vulkan_probe(void);

/* "vulkan", "opengl-fallback" or "none" (no active backend). */
const char *gfx_backend_name(void);

int gfx_sync_compute_buffer(uint32_t gfx, uint32_t buffer, uint32_t to_host);

#endif

#include "gfx_select.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef BEND_GFX_NO_VULKAN
#include <vulkan/vulkan.h>
#endif
#include <GLFW/glfw3.h>

#include "gfx.h"
#include "io_glfw_bridge.h"

/*
 * Define BEND_GFX_NO_VULKAN for a fallback-only build: the Vulkan entry points become stubs
 * that report ENOTSUP, and the probe always fails, so no Vulkan symbols are linked.
 */
#ifndef BEND_GFX_NO_VULKAN
int vk_gfx_init(uint32_t window, uint32_t *out);
int vk_gfx_begin_frame(uint32_t gfx, float r, float g, float b, float a);
int vk_gfx_create_shader(uint32_t gfx, const char *vs, const char *fs, uint32_t *out);
int vk_gfx_bind_instance_buffer(uint32_t gfx, uint32_t buffer, uint32_t stride, uint32_t *out);
int vk_gfx_draw_instanced(uint32_t gfx, uint32_t shader, uint32_t buffer, uint32_t count);
int vk_gfx_end_frame(uint32_t gfx);
int vk_gfx_shutdown(uint32_t gfx);
int vk_gfx_create_compute_pipeline(uint32_t gfx, const char *spirv_path, uint32_t *out);
int vk_gfx_bind_compute_buffer(uint32_t gfx, uint32_t pipeline, uint32_t binding, uint32_t buffer);
int vk_gfx_dispatch_compute(uint32_t gfx, uint32_t pipeline, uint32_t gx, uint32_t gy, uint32_t gz);
int vk_gfx_sync_compute_buffer(uint32_t gfx, uint32_t buffer, uint32_t to_host);
int vk_gfx_draw_rect(uint32_t gfx, float x, float y, float w, float h, uint32_t rgba);
int vk_gfx_draw_text(uint32_t gfx, float x, float y, const char *text, uint32_t rgba);
int vk_gfx_draw_graph(uint32_t gfx, float x, float y, float w, float h, const float *samples, uint32_t count);
#else
static int vk_gfx_init(uint32_t window, uint32_t *out) { (void)window; (void)out; return ENOTSUP; }
static int vk_gfx_begin_frame(uint32_t gfx, float r, float g, float b, float a) { (void)gfx; (void)r; (void)g; (void)b; (void)a; return ENOTSUP; }
static int vk_gfx_create_shader(uint32_t gfx, const char *vs, const char *fs, uint32_t *out) { (void)gfx; (void)vs; (void)fs; (void)out; return ENOTSUP; }
static int vk_gfx_bind_instance_buffer(uint32_t gfx, uint32_t buffer, uint32_t stride, uint32_t *out) { (void)gfx; (void)buffer; (void)stride; (void)out; return ENOTSUP; }
static int vk_gfx_draw_instanced(uint32_t gfx, uint32_t shader, uint32_t buffer, uint32_t count) { (void)gfx; (void)shader; (void)buffer; (void)count; return ENOTSUP; }
static int vk_gfx_end_frame(uint32_t gfx) { (void)gfx; return ENOTSUP; }
static int vk_gfx_shutdown(uint32_t gfx) { (void)gfx; return ENOTSUP; }
static int vk_gfx_create_compute_pipeline(uint32_t gfx, const char *spirv_path, uint32_t *out) { (void)gfx; (void)spirv_path; (void)out; return ENOTSUP; }
static int vk_gfx_bind_compute_buffer(uint32_t gfx, uint32_t pipeline, uint32_t binding, uint32_t buffer) { (void)gfx; (void)pipeline; (void)binding; (void)buffer; return ENOTSUP; }
static int vk_gfx_dispatch_compute(uint32_t gfx, uint32_t pipeline, uint32_t gx, uint32_t gy, uint32_t gz) { (void)gfx; (void)pipeline; (void)gx; (void)gy; (void)gz; return ENOTSUP; }
static int vk_gfx_sync_compute_buffer(uint32_t gfx, uint32_t buffer, uint32_t to_host) { (void)gfx; (void)buffer; (void)to_host; return ENOTSUP; }
static int vk_gfx_draw_rect(uint32_t gfx, float x, float y, float w, float h, uint32_t rgba) { (void)gfx; (void)x; (void)y; (void)w; (void)h; (void)rgba; return ENOTSUP; }
static int vk_gfx_draw_text(uint32_t gfx, float x, float y, const char *text, uint32_t rgba) { (void)gfx; (void)x; (void)y; (void)text; (void)rgba; return ENOTSUP; }
static int vk_gfx_draw_graph(uint32_t gfx, float x, float y, float w, float h, const float *samples, uint32_t count) { (void)gfx; (void)x; (void)y; (void)w; (void)h; (void)samples; (void)count; return ENOTSUP; }
#endif

int gl_gfx_init(uint32_t window, uint32_t *out);
int gl_gfx_begin_frame(uint32_t gfx, float r, float g, float b, float a);
int gl_gfx_create_shader(uint32_t gfx, const char *vs, const char *fs, uint32_t *out);
int gl_gfx_bind_instance_buffer(uint32_t gfx, uint32_t buffer, uint32_t stride, uint32_t *out);
int gl_gfx_draw_instanced(uint32_t gfx, uint32_t shader, uint32_t buffer, uint32_t count);
int gl_gfx_end_frame(uint32_t gfx);
int gl_gfx_shutdown(uint32_t gfx);
int gl_gfx_create_compute_pipeline(uint32_t gfx, const char *spirv_path, uint32_t *out);
int gl_gfx_bind_compute_buffer(uint32_t gfx, uint32_t pipeline, uint32_t binding, uint32_t buffer);
int gl_gfx_dispatch_compute(uint32_t gfx, uint32_t pipeline, uint32_t gx, uint32_t gy, uint32_t gz);
int gl_gfx_draw_rect(uint32_t gfx, float x, float y, float w, float h, uint32_t rgba);
int gl_gfx_draw_text(uint32_t gfx, float x, float y, const char *text, uint32_t rgba);
int gl_gfx_draw_graph(uint32_t gfx, float x, float y, float w, float h, const float *samples, uint32_t count);

typedef enum ActiveBackend {
    ACTIVE_NONE = 0,
    ACTIVE_VULKAN = 1,
    ACTIVE_FALLBACK = 2
} ActiveBackend;

static ActiveBackend active = ACTIVE_NONE;

static int parse_request(const char *text, GfxBackendRequest *out)
{
    if (strcmp(text, "auto") == 0)
        *out = GFX_REQUEST_AUTO;
    else if (strcmp(text, "vk") == 0)
        *out = GFX_REQUEST_VK;
    else if (strcmp(text, "fallback") == 0)
        *out = GFX_REQUEST_FALLBACK;
    else
        return EINVAL;
    return 0;
}

#ifdef __linux__
/* Scans /proc/self/cmdline for the last --gfx= argument. found is 0 when there is none. */
static int request_from_command_line(GfxBackendRequest *out, int *found)
{
    *found = 0;
    FILE *file = fopen("/proc/self/cmdline", "rb");
    if (!file)
        return 0;
    size_t capacity = 4096u, length = 0u;
    char *buffer = malloc(capacity);
    if (!buffer) {
        fclose(file);
        return ENOMEM;
    }
    for (;;) {
        if (length == capacity) {
            if (capacity >= (1u << 20))
                break;
            char *grown = realloc(buffer, capacity * 2u);
            if (!grown) {
                free(buffer);
                fclose(file);
                return ENOMEM;
            }
            buffer = grown;
            capacity *= 2u;
        }
        size_t read = fread(buffer + length, 1u, capacity - length, file);
        if (read == 0u)
            break;
        length += read;
    }
    fclose(file);
    int code = 0;
    size_t start = 0u;
    for (size_t i = 0u; i <= length; ++i) {
        if (i < length && buffer[i] != '\0')
            continue;
        if (i > start && strncmp(buffer + start, "--gfx=", 6) == 0) {
            code = parse_request(buffer + start + 6, out);
            *found = 1;
            if (code)
                break;
        }
        start = i + 1u;
    }
    free(buffer);
    return code;
}
#endif

int gfx_backend_request_from_environment(GfxBackendRequest *out)
{
    if (!out)
        return EINVAL;
    *out = GFX_REQUEST_AUTO;
#ifdef __linux__
    int found = 0;
    int code = request_from_command_line(out, &found);
    if (code || found)
        return code;
#endif
    const char *env = getenv("BEND_GFX");
    if (env && *env)
        return parse_request(env, out);
    return 0;
}

#ifndef BEND_GFX_NO_VULKAN
static int device_is_suitable(VkPhysicalDevice device, VkSurfaceKHR surface)
{
    uint32_t extension_count = 0u;
    if (vkEnumerateDeviceExtensionProperties(device, NULL, &extension_count, NULL) != VK_SUCCESS)
        return 0;
    VkExtensionProperties *extensions = calloc(extension_count ? extension_count : 1u, sizeof(*extensions));
    if (!extensions)
        return 0;
    int has_swapchain = 0;
    if (vkEnumerateDeviceExtensionProperties(device, NULL, &extension_count, extensions) == VK_SUCCESS) {
        for (uint32_t i = 0u; i < extension_count; ++i) {
            if (strcmp(extensions[i].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0)
                has_swapchain = 1;
        }
    }
    free(extensions);
    if (!has_swapchain)
        return 0;

    uint32_t family_count = 0u;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count, NULL);
    VkQueueFamilyProperties *families = calloc(family_count ? family_count : 1u, sizeof(*families));
    if (!families)
        return 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count, families);
    int suitable = 0;
    const VkQueueFlags wanted = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
    for (uint32_t q = 0u; q < family_count && !suitable; ++q) {
        if ((families[q].queueFlags & wanted) != wanted || families[q].queueCount == 0u)
            continue;
        VkBool32 present = VK_FALSE;
        if (vkGetPhysicalDeviceSurfaceSupportKHR(device, q, surface, &present) == VK_SUCCESS && present)
            suitable = 1;
    }
    free(families);
    return suitable;
}

/* Creates an instance and a surface for the probe window, then looks for a suitable device. */
static int surface_check(GLFWwindow *window)
{
    uint32_t extension_count = 0u;
    const char **extensions = glfwGetRequiredInstanceExtensions(&extension_count);
    if (!extensions)
        return 0;
    VkApplicationInfo application = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "bend-SDK probe",
        .apiVersion = VK_API_VERSION_1_0
    };
    VkInstanceCreateInfo create = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &application,
        .enabledExtensionCount = extension_count,
        .ppEnabledExtensionNames = extensions
    };
    VkInstance instance = VK_NULL_HANDLE;
    if (vkCreateInstance(&create, NULL, &instance) != VK_SUCCESS)
        return 0;
    int ok = 0;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (glfwCreateWindowSurface(instance, window, NULL, &surface) == VK_SUCCESS) {
        uint32_t device_count = 0u;
        if (vkEnumeratePhysicalDevices(instance, &device_count, NULL) == VK_SUCCESS && device_count) {
            VkPhysicalDevice *devices = calloc(device_count, sizeof(*devices));
            if (devices && vkEnumeratePhysicalDevices(instance, &device_count, devices) == VK_SUCCESS) {
                for (uint32_t d = 0u; d < device_count && !ok; ++d)
                    ok = device_is_suitable(devices[d], surface);
            }
            free(devices);
        }
        vkDestroySurfaceKHR(instance, surface, NULL);
    }
    vkDestroyInstance(instance, NULL);
    return ok;
}

int gfx_vulkan_probe(void)
{
    if (!glfwInit() || !glfwVulkanSupported())
        return 0;
    glfwDefaultWindowHints();
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    GLFWwindow *probe = glfwCreateWindow(16, 16, "bend-SDK probe", NULL, NULL);
    if (!probe)
        return 0;
    int ok = surface_check(probe);
    glfwDestroyWindow(probe);
    return ok;
}
#else
int gfx_vulkan_probe(void)
{
    return 0;
}
#endif

const char *gfx_backend_name(void)
{
    switch (active) {
    case ACTIVE_VULKAN:
        return "vulkan";
    case ACTIVE_FALLBACK:
        return "opengl-fallback";
    default:
        return "none";
    }
}

/*
 * The window's client API decides the backend: a Vulkan window (GLFW_NO_API) selects Vulkan,
 * an OpenGL window selects the fallback. A request that does not match the window fails.
 */
int gfx_init(uint32_t window, uint32_t *out)
{
    if (!out)
        return EINVAL;
    *out = 0u;
    if (active != ACTIVE_NONE)
        return EBUSY;
    GfxBackendRequest request;
    if (gfx_backend_request_from_environment(&request))
        return EINVAL;
    GLFWwindow *native = NULL;
    if (io_glfw_get_window(window, &native) || !native)
        return EINVAL;
    int vulkan_window = glfwGetWindowAttrib(native, GLFW_CLIENT_API) == GLFW_NO_API;
    if (request == GFX_REQUEST_VK && !vulkan_window)
        return ENOTSUP;
    if (request == GFX_REQUEST_FALLBACK && vulkan_window)
        return ENOTSUP;
    int code;
    if (vulkan_window) {
        code = vk_gfx_init(window, out);
        if (code == 0) {
            active = ACTIVE_VULKAN;
            fprintf(stderr, "gfx backend: vulkan\n");
        }
    } else {
        code = gl_gfx_init(window, out);
        if (code == 0) {
            active = ACTIVE_FALLBACK;
            fprintf(stderr, "gfx backend: opengl-fallback\n");
        }
    }
    return code;
}

int gfx_begin_frame(uint32_t gfx, float r, float g, float b, float a)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_begin_frame(gfx, r, g, b, a);
    if (active == ACTIVE_FALLBACK) return gl_gfx_begin_frame(gfx, r, g, b, a);
    return EINVAL;
}

int gfx_create_shader(uint32_t gfx, const char *vs, const char *fs, uint32_t *out)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_create_shader(gfx, vs, fs, out);
    if (active == ACTIVE_FALLBACK) return gl_gfx_create_shader(gfx, vs, fs, out);
    return EINVAL;
}

int gfx_bind_instance_buffer(uint32_t gfx, uint32_t buffer, uint32_t stride, uint32_t *out)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_bind_instance_buffer(gfx, buffer, stride, out);
    if (active == ACTIVE_FALLBACK) return gl_gfx_bind_instance_buffer(gfx, buffer, stride, out);
    return EINVAL;
}

int gfx_draw_instanced(uint32_t gfx, uint32_t shader, uint32_t buffer, uint32_t count)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_draw_instanced(gfx, shader, buffer, count);
    if (active == ACTIVE_FALLBACK) return gl_gfx_draw_instanced(gfx, shader, buffer, count);
    return EINVAL;
}

int gfx_end_frame(uint32_t gfx)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_end_frame(gfx);
    if (active == ACTIVE_FALLBACK) return gl_gfx_end_frame(gfx);
    return EINVAL;
}

int gfx_shutdown(uint32_t gfx)
{
    int code = EINVAL;
    if (active == ACTIVE_VULKAN) code = vk_gfx_shutdown(gfx);
    else if (active == ACTIVE_FALLBACK) code = gl_gfx_shutdown(gfx);
    if (code == 0)
        active = ACTIVE_NONE;
    return code;
}

int gfx_create_compute_pipeline(uint32_t gfx, const char *spirv_path, uint32_t *out)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_create_compute_pipeline(gfx, spirv_path, out);
    if (active == ACTIVE_FALLBACK) return gl_gfx_create_compute_pipeline(gfx, spirv_path, out);
    return EINVAL;
}

int gfx_bind_compute_buffer(uint32_t gfx, uint32_t pipeline, uint32_t binding, uint32_t buffer)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_bind_compute_buffer(gfx, pipeline, binding, buffer);
    if (active == ACTIVE_FALLBACK) return gl_gfx_bind_compute_buffer(gfx, pipeline, binding, buffer);
    return EINVAL;
}

int gfx_dispatch_compute(uint32_t gfx, uint32_t pipeline, uint32_t gx, uint32_t gy, uint32_t gz)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_dispatch_compute(gfx, pipeline, gx, gy, gz);
    if (active == ACTIVE_FALLBACK) return gl_gfx_dispatch_compute(gfx, pipeline, gx, gy, gz);
    return EINVAL;
}

int gfx_sync_compute_buffer(uint32_t gfx, uint32_t buffer, uint32_t to_host)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_sync_compute_buffer(gfx, buffer, to_host);
    return ENOTSUP;
}

int gfx_draw_rect(uint32_t gfx, float x, float y, float w, float h, uint32_t rgba)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_draw_rect(gfx, x, y, w, h, rgba);
    if (active == ACTIVE_FALLBACK) return gl_gfx_draw_rect(gfx, x, y, w, h, rgba);
    return EINVAL;
}

int gfx_draw_text(uint32_t gfx, float x, float y, const char *text, uint32_t rgba)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_draw_text(gfx, x, y, text, rgba);
    if (active == ACTIVE_FALLBACK) return gl_gfx_draw_text(gfx, x, y, text, rgba);
    return EINVAL;
}

int gfx_draw_graph(uint32_t gfx, float x, float y, float w, float h, const float *samples, uint32_t count)
{
    if (active == ACTIVE_VULKAN) return vk_gfx_draw_graph(gfx, x, y, w, h, samples, count);
    if (active == ACTIVE_FALLBACK) return gl_gfx_draw_graph(gfx, x, y, w, h, samples, count);
    return EINVAL;
}

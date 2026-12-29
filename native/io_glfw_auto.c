/*
 * Window creation and UI input for the gfx fallback build. The window is created for Vulkan
 * (GLFW_NO_API) or OpenGL depending on the request and the probe in gfx_select.c, and
 * gfx_init then selects the backend that matches the window.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <GLFW/glfw3.h>

#include "gfx_select.h"
#include "io_glfw_bridge.h"
#include "ui_io_bridge.h"

static GLFWwindow *auto_window = NULL;
static int auto_mouse_down = 0;
static uint32_t auto_codepoint = 0u;

static void auto_character(GLFWwindow *window, unsigned int codepoint)
{
    (void)window;
    auto_codepoint = codepoint;
}

int io_glfw_init_auto(uint32_t width, uint32_t height, uint32_t *out_handle)
{
    if (!out_handle)
        return EINVAL;
    *out_handle = 0u;
    if (auto_window)
        return EBUSY;
    GfxBackendRequest request;
    if (gfx_backend_request_from_environment(&request))
        return EINVAL;
    if (!glfwInit())
        return EIO;
    int use_vulkan = 0;
    if (request == GFX_REQUEST_VK) {
        use_vulkan = gfx_vulkan_probe();
        if (!use_vulkan) {
            glfwTerminate();
            return ENOTSUP;
        }
    } else if (request == GFX_REQUEST_AUTO) {
        use_vulkan = gfx_vulkan_probe();
    }
    glfwDefaultWindowHints();
    if (use_vulkan) {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    } else {
        /* Default OpenGL hints give a compatibility profile, which the immediate-mode overlay needs. */
        glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
    }
    auto_window = glfwCreateWindow((int)width, (int)height,
                                   use_vulkan ? "bend-SDK (Vulkan)" : "bend-SDK (OpenGL fallback)",
                                   NULL, NULL);
    if (!auto_window) {
        glfwTerminate();
        return EIO;
    }
    glfwSetCharCallback(auto_window, auto_character);
    *out_handle = 1u;
    return 0;
}

int io_glfw_shutdown_auto(uint32_t handle)
{
    if (handle != 1u || !auto_window)
        return EINVAL;
    glfwDestroyWindow(auto_window);
    auto_window = NULL;
    glfwTerminate();
    return 0;
}

int io_glfw_get_window(uint32_t handle, GLFWwindow **out_window)
{
    if (handle != 1u || !auto_window || !out_window)
        return EINVAL;
    *out_window = auto_window;
    return 0;
}

int io_glfw_ui_get_input(uint32_t handle, IoUiInput *out_input)
{
    if (handle != 1u || !auto_window || !out_input)
        return EINVAL;
    glfwPollEvents();
    memset(out_input, 0, sizeof(*out_input));
    double x = 0.0, y = 0.0;
    glfwGetCursorPos(auto_window, &x, &y);
    int width = 0, height = 0;
    glfwGetFramebufferSize(auto_window, &width, &height);
    out_input->mouse_x = (float)x;
    out_input->mouse_y = (float)y;
    out_input->width = (uint32_t)width;
    out_input->height = (uint32_t)height;
    int down = glfwGetMouseButton(auto_window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    out_input->mouse_buttons = down ? 1u : 0u;
    if (down && !auto_mouse_down)
        out_input->mouse_pressed = 1u;
    if (!down && auto_mouse_down)
        out_input->mouse_released = 1u;
    auto_mouse_down = down;
    out_input->should_close = glfwWindowShouldClose(auto_window) ? 1u : 0u;
    out_input->text_codepoint = auto_codepoint;
    auto_codepoint = 0u;
    if (glfwGetKey(auto_window, GLFW_KEY_BACKSPACE) == GLFW_PRESS)
        out_input->keys |= IO_UI_KEY_BACKSPACE;
    if (glfwGetKey(auto_window, GLFW_KEY_ENTER) == GLFW_PRESS ||
        glfwGetKey(auto_window, GLFW_KEY_KP_ENTER) == GLFW_PRESS)
        out_input->keys |= IO_UI_KEY_ENTER;
    if (glfwGetKey(auto_window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ||
        glfwGetKey(auto_window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS)
        out_input->keys |= 2u;
    if (glfwGetKey(auto_window, GLFW_KEY_V) == GLFW_PRESS)
        out_input->keys |= 4u;
    if ((out_input->keys & 6u) == 6u) {
        const char *clipboard = glfwGetClipboardString(auto_window);
        if (clipboard)
            (void)snprintf(out_input->clipboard, sizeof(out_input->clipboard), "%s", clipboard);
    }
    return 0;
}

int io_glfw_ui_wait_events(uint32_t handle)
{
    if (handle != 1u || !auto_window)
        return EINVAL;
    glfwWaitEventsTimeout(0.016);
    return 0;
}

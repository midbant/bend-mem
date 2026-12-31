#ifndef BEND_IO_GLFW_BRIDGE_H
#define BEND_IO_GLFW_BRIDGE_H
#include <stdint.h>
#include "ui_io_bridge.h"
struct GLFWwindow;
int io_glfw_get_window(uint32_t handle, struct GLFWwindow **out_window);
int io_glfw_ui_get_input(uint32_t window, IoUiInput *out_input);
int io_glfw_ui_wait_events(uint32_t window);
#endif

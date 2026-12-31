#ifndef BEND_UI_IO_BRIDGE_H
#define BEND_UI_IO_BRIDGE_H

#include <stdint.h>

/* Level-triggered bits in IoUiInput.keys; ui.c derives press edges from them. */
#define IO_UI_KEY_BACKSPACE 16u
#define IO_UI_KEY_ENTER 32u

typedef struct IoUiInput {
    float mouse_x;
    float mouse_y;
    float scroll_y;
    uint32_t mouse_buttons;
    uint32_t mouse_pressed;
    uint32_t mouse_released;
    uint32_t keys;
    uint32_t text_codepoint;
    uint32_t width;
    uint32_t height;
    uint32_t should_close;
    char clipboard[128];
} IoUiInput;

int io_glfw_ui_get_input(uint32_t window, IoUiInput *out_input);
int io_glfw_ui_wait_events(uint32_t window);

#endif

#ifndef BEND_UI_H
#define BEND_UI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BendUiRect {
    float x;
    float y;
    float width;
    float height;
} BendUiRect;

typedef enum BendUiCommandType {
    BEND_UI_FILLED_RECT = 1,
    BEND_UI_RECT_OUTLINE = 2,
    BEND_UI_LINE = 3,
    BEND_UI_TEXT = 4
} BendUiCommandType;

typedef struct BendUiCommand {
    BendUiCommandType type;
    BendUiRect bounds;
    BendUiRect clip;
    float thickness;
    uint32_t rgba;
    char text[96];
} BendUiCommand;

int ui_init(uint32_t window, uint32_t *out_ui);
int ui_init_with_gfx(uint32_t window, uint32_t gfx, uint32_t *out_ui);
int ui_begin(uint32_t ui);
int ui_filled_rect(uint32_t ui, float x, float y, float width, float height, uint32_t rgba);
int ui_rect_outline(uint32_t ui, float x, float y, float width, float height,
                    float thickness, uint32_t rgba);
int ui_line(uint32_t ui, float x1, float y1, float x2, float y2, uint32_t rgba);
int ui_glyph(uint32_t ui, float x, float y, uint32_t codepoint, uint32_t rgba);
int ui_scissor_push(uint32_t ui, float x, float y, float width, float height);
int ui_scissor_pop(uint32_t ui);
int ui_panel(uint32_t ui, float x, float y, float width, float height, uint32_t rgba);
int ui_panel_begin(uint32_t ui, float x, float y, float width, float height, uint32_t rgba);
int ui_panel_end(uint32_t ui);
int ui_viewport(uint32_t ui, float x, float y, float width, float height);
int ui_text(uint32_t ui, float x, float y, const char *value, uint32_t rgba);
int ui_button(uint32_t ui, float x, float y, float width, float height, const char *label,
              uint32_t *out_clicked);
int ui_checkbox(uint32_t ui, float x, float y, const char *label, uint32_t checked,
                uint32_t *out_checked);
int ui_slider_f32(uint32_t ui, float x, float y, float width, float height, float value,
                  float minimum, float maximum, float *out_value);
int ui_progress_bar(uint32_t ui, float x, float y, float width, float height, float value);
int ui_tab(uint32_t ui, float x, float y, float width, float height, const char *label,
           uint32_t active, uint32_t *out_clicked);
int ui_layout_button(uint32_t ui, float width, float height, const char *label,
                     uint32_t *out_clicked);
int ui_end(uint32_t ui);
int ui_should_close(uint32_t ui, uint32_t *out_closed);
int ui_needs_redraw(uint32_t ui, uint32_t *out_needs_redraw);
int ui_wait_events(uint32_t ui);
int ui_shutdown(uint32_t ui);
int ui_width(uint32_t ui, float *out_width);
int ui_height(uint32_t ui, float *out_height);
int ui_log(uint32_t ui, const char *value);
int ui_console(uint32_t ui, float x, float y, float width, float height);
int ui_inspector(uint32_t ui, float x, float y);

#ifdef __cplusplus
}
#endif
#endif

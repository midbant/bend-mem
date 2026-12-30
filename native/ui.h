#ifndef BEND_UI_H
#define BEND_UI_H

#include <stddef.h>
#include <stdint.h>

#include "ui_theme.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BendUiRect {
    float x;
    float y;
    float width;
    float height;
} BendUiRect;

typedef enum BendUiTextStyle {
    BEND_UI_TEXT_CAPTION = 0,
    BEND_UI_TEXT_BODY = 1,
    BEND_UI_TEXT_HEADING = 2,
    BEND_UI_TEXT_TITLE = 3,
    BEND_UI_TEXT_CODE = 4
} BendUiTextStyle;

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
    float font_scale;
    uint32_t rgba;
    char text[96];
} BendUiCommand;

int ui_init(uint32_t window, uint32_t *out_ui);
int ui_set_theme(uint32_t ui, const BendUiTheme *theme);
int ui_get_theme(uint32_t ui, BendUiTheme *out_theme);
int ui_set_font(uint32_t ui, const char *path, uint32_t pixel_size);
int ui_measure_text(uint32_t ui, const char *text, uint32_t *out_width, uint32_t *out_height);
int ui_text_styled(uint32_t ui, float x, float y, const char *value, BendUiTextStyle style, uint32_t rgba);
int ui_measure_text_styled(uint32_t ui, const char *value, BendUiTextStyle style, uint32_t *out_width, uint32_t *out_height);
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
int ui_splitter(uint32_t ui, uint32_t key, float x, float y, float width, float height,
                uint32_t vertical, float initial, float minimum, float maximum,
                float *out_value);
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
int ui_row_begin(uint32_t ui);
int ui_row_end(uint32_t ui);
int ui_same_line(uint32_t ui);
int ui_input_text(uint32_t ui, float x, float y, float width, float height,
                  const char *label, const char *value, uint32_t *out_committed);
int ui_input_text_byte(uint32_t ui, uint32_t index, uint32_t *out_byte);
int ui_input_f32(uint32_t ui, float x, float y, float width, float height,
                 const char *label, float value, float *out_value);
int ui_layout_input_f32(uint32_t ui, float width, float height, const char *label,
                        float value, float *out_value);
int ui_dropdown(uint32_t ui, float x, float y, float width, float height,
                const char *label, const char *items, uint32_t selected,
                uint32_t *out_selected);
int ui_layout_dropdown(uint32_t ui, float width, float height, const char *label,
                       const char *items, uint32_t selected, uint32_t *out_selected);
int ui_layout_text(uint32_t ui, float width, float height, const char *value, uint32_t rgba);
int ui_layout_tab(uint32_t ui, float width, float height, const char *label, uint32_t active,
                  uint32_t *out_clicked);
int ui_layout_input_text(uint32_t ui, float width, float height, const char *label,
                         const char *value, uint32_t *out_committed);
int ui_input_text_draft_byte(uint32_t ui, uint32_t index, uint32_t *out_byte);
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
int ui_inspector_bind(uint32_t ui, uint32_t arena_handle, uint32_t buffer_handle);
int ui_hex_u32(uint32_t ui, float x, float y, const char *label, uint32_t value,
               uint32_t rgba);
int ui_hex_bytes(uint32_t ui, float x, float y, const uint8_t *bytes, size_t size,
                 uint32_t base_addr, uint32_t rgba);
int ui_command_count(uint32_t ui, uint32_t *out_count);
int ui_get_command(uint32_t ui, uint32_t index, BendUiCommand *out_command);

#ifdef __cplusplus
}
#endif
#endif

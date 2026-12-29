#include "ui.h"

#include "gfx.h"
#include "gfx_font8x8.h"
#include "io_glfw_bridge.h"
#include "mem_handle.h"
#include "ui_io_bridge.h"

#include <errno.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef io_res
typedef uintptr_t Term;
typedef void *Env;
typedef struct IoWork {
    int code;
    const char *text;
} IoWork;
extern Term io_res(Env env, IoWork *work, Term value);
extern Term term_pak(uint32_t cid, uint32_t value);
extern void io_eff(uint32_t cid, Term (*run)(Env, Term *, IoWork *));
extern char *io_cstr(Env env, Term value, uint64_t *out_length);
#endif

#ifndef CID
#define C_ID(x) UINT32_MAX
#define CID C_ID
#endif

#define UI_CAPACITY 16u
#define UI_COMMAND_CAPACITY 4096u
#define UI_CLIP_CAPACITY 16u
#define UI_LAYOUT_CAPACITY 16u
#define UI_LOG_CAPACITY 32u
#define UI_LOG_LENGTH 128u
#define UI_SLOT_MASK 255u
#define UI_GENERATION_MAX (UINT32_MAX >> 8)
#define UI_TEXT_SCALE 2.0f

#define UI_COLOR_TEXT 0xFFFFFFFFu
#define UI_COLOR_PANEL 0x202833E8u
#define UI_COLOR_BORDER 0x526070FFu
#define UI_COLOR_BUTTON 0x354354FFu
#define UI_COLOR_HOVER 0x49617CFFu
#define UI_COLOR_ACTIVE 0x244E78FFu
#define UI_COLOR_ACCENT 0x53B7F5FFu

enum {
    UI_KEY_ESCAPE = 1u << 0,
    UI_KEY_CONTROL = 1u << 1,
    UI_KEY_V = 1u << 2,
    UI_KEY_C = 1u << 3
};

typedef struct UiLayout {
    BendUiRect bounds;
    BendUiRect clip;
    float cursor_y;
    float scroll_y;
} UiLayout;

typedef struct UiContext {
    uint32_t window;
    uint32_t gfx;
    uint32_t generation;
    uint32_t active_id;
    uint32_t hovered_id;
    uint32_t capture_id;
    uint32_t previous_buttons;
    uint32_t should_close;
    uint32_t needs_redraw;
    uint32_t command_count;
    uint32_t clip_count;
    uint32_t layout_count;
    uint32_t log_count;
    uint32_t log_start;
    uint32_t input_keys;
    uint32_t input_text;
    uint32_t inspected_arena;
    uint32_t inspected_buffer;
    float width;
    float height;
    float mouse_x;
    float mouse_y;
    float scroll_y;
    float layout_scroll;
    uint64_t frame_hash;
    uint64_t last_hash;
    BendMemHandle command_memory;
    BendUiCommand *commands;
    BendUiRect clips[UI_CLIP_CAPACITY];
    UiLayout layouts[UI_LAYOUT_CAPACITY];
    char logs[UI_LOG_CAPACITY][UI_LOG_LENGTH];
    IoUiInput input;
    int active;
    int retired;
} UiContext;

static UiContext ui_contexts[UI_CAPACITY];

static int ui_lookup(uint32_t handle, UiContext **out)
{
    uint32_t slot = handle & UI_SLOT_MASK;
    uint32_t generation = handle >> 8;
    if (!out || slot == 0u || slot > UI_CAPACITY || generation == 0u)
        return EINVAL;
    UiContext *ui = &ui_contexts[slot - 1u];
    if (!ui->active || ui->generation != generation)
        return EINVAL;
    *out = ui;
    return 0;
}

static int ui_point_in_rect(float x, float y, BendUiRect rect)
{
    return x >= rect.x && y >= rect.y &&
           x < rect.x + rect.width && y < rect.y + rect.height;
}

static BendUiRect ui_intersect(BendUiRect a, BendUiRect b)
{
    float right = fminf(a.x + a.width, b.x + b.width);
    float bottom = fminf(a.y + a.height, b.y + b.height);
    BendUiRect result = {
        .x = fmaxf(a.x, b.x),
        .y = fmaxf(a.y, b.y),
        .width = 0.0f,
        .height = 0.0f
    };
    if (right > result.x && bottom > result.y) {
        result.width = right - result.x;
        result.height = bottom - result.y;
    }
    return result;
}

static BendUiRect ui_current_clip(const UiContext *ui)
{
    if (ui->clip_count == 0u)
        return (BendUiRect){ 0.0f, 0.0f, ui->width, ui->height };
    return ui->clips[ui->clip_count - 1u];
}

static uint32_t ui_hash_bytes(uint32_t hash, const void *data, size_t size)
{
    const unsigned char *bytes = data;
    for (size_t i = 0; i < size; ++i) {
        hash = (hash ^ bytes[i]) * 16777619u;
    }
    return hash;
}

static uint32_t ui_widget_id(const char *label, float x, float y)
{
    uint32_t hash = 2166136261u;
    hash = ui_hash_bytes(hash, label, strlen(label));
    hash = ui_hash_bytes(hash, &x, sizeof(x));
    hash = ui_hash_bytes(hash, &y, sizeof(y));
    if (hash == 0u)
        hash = 1u;
    return hash;
}

static int ui_push_command(UiContext *ui, BendUiCommandType type,
                           BendUiRect bounds, float thickness, uint32_t rgba,
                           const char *text)
{
    if (ui->command_count >= UI_COMMAND_CAPACITY)
        return ENOSPC;
    BendUiRect clip = ui_current_clip(ui);
    if (type == BEND_UI_FILLED_RECT)
        bounds = ui_intersect(bounds, clip);
    if (type == BEND_UI_FILLED_RECT &&
        (bounds.width <= 0.0f || bounds.height <= 0.0f))
        return 0;
    BendUiCommand *command = &ui->commands[ui->command_count++];
    memset(command, 0, sizeof(*command));
    command->type = type;
    command->bounds = bounds;
    command->clip = clip;
    command->thickness = thickness;
    command->rgba = rgba;
    if (text)
        (void)snprintf(command->text, sizeof(command->text), "%s", text);
    ui->frame_hash = (ui->frame_hash ^ ui_hash_bytes(2166136261u, command,
                                                     sizeof(*command))) *
                     16777619u;
    return 0;
}

static int ui_add_rect(UiContext *ui, float x, float y, float width, float height,
                       uint32_t rgba)
{
    if (!isfinite(x) || !isfinite(y) || !isfinite(width) || !isfinite(height) ||
        width <= 0.0f || height <= 0.0f)
        return 0;
    return ui_push_command(ui, BEND_UI_FILLED_RECT,
                           (BendUiRect){ x, y, width, height }, 0.0f, rgba, NULL);
}

static int ui_add_outline(UiContext *ui, float x, float y, float width, float height,
                          float thickness, uint32_t rgba)
{
    if (!isfinite(x) || !isfinite(y) || !isfinite(width) || !isfinite(height) ||
        !isfinite(thickness) || width <= 0.0f || height <= 0.0f ||
        thickness <= 0.0f)
        return 0;
    return ui_push_command(ui, BEND_UI_RECT_OUTLINE,
                           (BendUiRect){ x, y, width, height }, thickness, rgba, NULL);
}

static int ui_emit_text(UiContext *ui, float x, float y, const char *text, uint32_t rgba)
{
    if (!text || !isfinite(x) || !isfinite(y))
        return EINVAL;
    return ui_push_command(ui, BEND_UI_TEXT,
                           (BendUiRect){ x, y, 0.0f, 0.0f }, 0.0f, rgba, text);
}

static uint32_t ui_clicked(UiContext *ui, const char *label, float x, float y,
                           float width, float height)
{
    uint32_t id = ui_widget_id(label, x, y);
    int hovered = ui_point_in_rect(ui->mouse_x, ui->mouse_y,
                                   (BendUiRect){ x, y, width, height }) &&
                  ui_point_in_rect(ui->mouse_x, ui->mouse_y, ui_current_clip(ui));
    uint32_t clicked = 0u;
    if (hovered)
        ui->hovered_id = id;
    if (hovered && ((ui->input.mouse_pressed & 1u) != 0u ||
                    ((ui->input.mouse_buttons & 1u) != 0u &&
                     (ui->previous_buttons & 1u) == 0u))) {
        ui->active_id = id;
        ui->capture_id = id;
    }
    if (ui->capture_id == id &&
        (((ui->input.mouse_released & 1u) != 0u) ||
         (ui->input.mouse_buttons & 1u) == 0u)) {
        clicked = hovered ? 1u : 0u;
        ui->capture_id = 0u;
        ui->active_id = 0u;
    }
    return clicked;
}

static uint32_t ui_widget_color(UiContext *ui, const char *label,
                                float x, float y, float width, float height)
{
    uint32_t id = ui_widget_id(label, x, y);
    int hovered = ui_point_in_rect(ui->mouse_x, ui->mouse_y,
                                   (BendUiRect){ x, y, width, height }) &&
                  ui_point_in_rect(ui->mouse_x, ui->mouse_y, ui_current_clip(ui));
    if (hovered)
        ui->hovered_id = id;
    if (ui->active_id == id)
        return UI_COLOR_ACTIVE;
    if (ui->hovered_id == id)
        return UI_COLOR_HOVER;
    return UI_COLOR_BUTTON;
}

static int ui_draw(UiContext *ui)
{
    int code = gfx_begin_frame(ui->gfx, 0.055f, 0.065f, 0.08f, 1.0f);
    if (code)
        return code;
    for (uint32_t i = 0u; i < ui->command_count && code == 0; ++i) {
        const BendUiCommand *command = &ui->commands[i];
        if (command->type == BEND_UI_TEXT) {
            float cursor_x = command->bounds.x;
            float cursor_y = command->bounds.y;
            for (size_t j = 0u; command->text[j] != '\0' && code == 0; ++j) {
                unsigned char ch = (unsigned char)command->text[j];
                if (ch == '\n') {
                    cursor_x = command->bounds.x;
                    cursor_y += 8.0f * UI_TEXT_SCALE;
                    continue;
                }
                for (uint32_t row = 0u; row < 8u && code == 0; ++row) {
                    uint8_t bits = gfx_font8x8_glyph_row(ch, row);
                    for (uint32_t col = 0u; col < 8u && code == 0; ++col) {
                        if ((bits & (1u << (7u - col))) == 0u)
                            continue;
                        BendUiRect pixel = {
                            cursor_x + (float)col * UI_TEXT_SCALE,
                            cursor_y + (float)row * UI_TEXT_SCALE,
                            UI_TEXT_SCALE,
                            UI_TEXT_SCALE
                        };
                        pixel = ui_intersect(pixel, command->clip);
                        if (pixel.width > 0.0f && pixel.height > 0.0f)
                            code = gfx_draw_rect(ui->gfx, pixel.x, pixel.y,
                                                 pixel.width, pixel.height,
                                                 command->rgba);
                    }
                }
                cursor_x += 8.0f * UI_TEXT_SCALE;
            }
        } else if (command->type == BEND_UI_FILLED_RECT &&
                   command->bounds.width > 0.0f && command->bounds.height > 0.0f) {
            code = gfx_draw_rect(ui->gfx, command->bounds.x, command->bounds.y,
                                 command->bounds.width, command->bounds.height,
                                 command->rgba);
        } else if (command->type == BEND_UI_RECT_OUTLINE) {
            float thickness = command->thickness;
            BendUiRect edges[4] = {
                { command->bounds.x, command->bounds.y, command->bounds.width, thickness },
                { command->bounds.x, command->bounds.y + command->bounds.height - thickness,
                  command->bounds.width, thickness },
                { command->bounds.x, command->bounds.y + thickness, thickness,
                  command->bounds.height - 2.0f * thickness },
                { command->bounds.x + command->bounds.width - thickness,
                  command->bounds.y + thickness, thickness,
                  command->bounds.height - 2.0f * thickness }
            };
            for (size_t edge = 0u; edge < 4u && code == 0; ++edge) {
                BendUiRect clipped = ui_intersect(edges[edge], command->clip);
                if (clipped.width > 0.0f && clipped.height > 0.0f)
                    code = gfx_draw_rect(ui->gfx, clipped.x, clipped.y,
                                         clipped.width, clipped.height,
                                         command->rgba);
            }
        } else if (command->type == BEND_UI_LINE) {
            float steps = fmaxf(fabsf(command->bounds.width),
                                fabsf(command->bounds.height));
            uint32_t count = (uint32_t)ceilf(steps);
            if (count == 0u)
                count = 1u;
            for (uint32_t step = 0u; step <= count && code == 0; ++step) {
                float ratio = (float)step / (float)count;
                BendUiRect pixel = {
                    command->bounds.x + command->bounds.width * ratio,
                    command->bounds.y + command->bounds.height * ratio,
                    1.0f,
                    1.0f
                };
                pixel = ui_intersect(pixel, command->clip);
                if (pixel.width > 0.0f && pixel.height > 0.0f)
                    code = gfx_draw_rect(ui->gfx, pixel.x, pixel.y,
                                         pixel.width, pixel.height,
                                         command->rgba);
            }
        }
    }
    int end_code = gfx_end_frame(ui->gfx);
    return code == 0 ? end_code : code;
}

static void ui_clamp_scroll(UiContext *ui, UiLayout *layout)
{
    float maximum = layout->cursor_y - layout->bounds.y - layout->bounds.height;
    if (maximum < 0.0f)
        maximum = 0.0f;
    if (layout->scroll_y < 0.0f)
        layout->scroll_y = 0.0f;
    if (layout->scroll_y > maximum)
        layout->scroll_y = maximum;
    ui->layout_scroll = layout->scroll_y;
}

static int ui_push_layout(UiContext *ui, float x, float y, float width, float height,
                          uint32_t rgba)
{
    if (ui->layout_count >= UI_LAYOUT_CAPACITY || width <= 0.0f || height <= 0.0f)
        return ENOSPC;
    int code = ui_add_rect(ui, x, y, width, height, rgba);
    if (code)
        return code;
    BendUiRect bounds = { x, y, width, height };
    if (ui_point_in_rect(ui->mouse_x, ui->mouse_y, bounds) && ui->scroll_y != 0.0f) {
        ui->layouts[ui->layout_count].scroll_y -= ui->scroll_y * 24.0f;
        ui->scroll_y = 0.0f;
    }
    UiLayout *layout = &ui->layouts[ui->layout_count++];
    layout->bounds = bounds;
    layout->clip = ui_intersect(bounds, ui_current_clip(ui));
    layout->cursor_y = y + 8.0f;
    if (ui->clip_count >= UI_CLIP_CAPACITY)
        return ENOSPC;
    ui->clips[ui->clip_count++] = layout->clip;
    return 0;
}

static int ui_pop_layout(UiContext *ui)
{
    if (ui->layout_count == 0u || ui->clip_count == 0u)
        return EINVAL;
    ui_clamp_scroll(ui, &ui->layouts[ui->layout_count - 1u]);
    --ui->layout_count;
    --ui->clip_count;
    return 0;
}

static int ui_layout_place(UiContext *ui, float width, float height,
                           float *out_x, float *out_y, float *out_width)
{
    if (!out_x || !out_y || !out_width || ui->layout_count == 0u)
        return EINVAL;
    UiLayout *layout = &ui->layouts[ui->layout_count - 1u];
    *out_x = layout->bounds.x + 8.0f;
    *out_y = layout->cursor_y - layout->scroll_y;
    layout->cursor_y += height + 8.0f;
    if (width > layout->bounds.width - 16.0f)
        width = layout->bounds.width - 16.0f;
    *out_width = width;
    return 0;
}

static int ui_init_backend(uint32_t window, uint32_t backend_gfx, uint32_t *out_ui)
{
    if (!window || !out_ui)
        return EINVAL;
    *out_ui = 0u;
    for (uint32_t i = 0u; i < UI_CAPACITY; ++i) {
        UiContext *ui = &ui_contexts[i];
        if (ui->active || ui->retired)
            continue;
        if (ui->generation == 0u)
            ui->generation = 1u;
        uint32_t generation = ui->generation;
        BendMemHandle memory = 0u;
        size_t bytes = (size_t)UI_COMMAND_CAPACITY * sizeof(BendUiCommand);
        if (bend_mem_handle_alloc(bytes, &memory) != BEND_MEM_OK)
            return ENOMEM;
        void *commands = NULL;
        size_t actual_bytes = 0u;
        if (bend_mem_handle_view(memory, &commands, &actual_bytes) != BEND_MEM_OK ||
            !commands || actual_bytes != bytes) {
            (void)bend_mem_handle_free(memory);
            return EIO;
        }
        uint32_t gfx = backend_gfx;
        int code = backend_gfx == 0u ? gfx_init(window, &gfx) : 0;
        if (code != 0) {
            (void)bend_mem_handle_free(memory);
            return code;
        }
        memset(ui, 0, sizeof(*ui));
        ui->generation = generation;
        ui->window = window;
        ui->gfx = gfx;
        ui->command_memory = memory;
        ui->commands = commands;
        ui->width = 960.0f;
        ui->height = 640.0f;
        ui->needs_redraw = 1u;
        ui->active = 1;
        *out_ui = (ui->generation << 8) | (i + 1u);
        return 0;
    }
    return ENOSPC;
}

int ui_init(uint32_t window, uint32_t *out_ui)
{
    return ui_init_backend(window, 0u, out_ui);
}

int ui_init_with_gfx(uint32_t window, uint32_t gfx, uint32_t *out_ui)
{
    if (gfx == 0u)
        return EINVAL;
    return ui_init_backend(window, gfx, out_ui);
}

int ui_begin(uint32_t handle)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    IoUiInput input;
    memset(&input, 0, sizeof(input));
    code = io_glfw_ui_get_input(ui->window, &input);
    if (code)
        return code;
    int changed = input.mouse_x != ui->mouse_x || input.mouse_y != ui->mouse_y ||
                  input.mouse_buttons != ui->previous_buttons ||
                  input.mouse_pressed != 0u || input.mouse_released != 0u ||
                  input.scroll_y != 0.0f || input.keys != ui->input_keys ||
                  input.text_codepoint != ui->input_text ||
                  strcmp(input.clipboard, ui->input.clipboard) != 0 ||
                  input.width != (uint32_t)ui->width ||
                  input.height != (uint32_t)ui->height ||
                  input.should_close != ui->should_close;
    ui->input = input;
    ui->mouse_x = input.mouse_x;
    ui->mouse_y = input.mouse_y;
    ui->scroll_y = input.scroll_y;
    ui->input_keys = input.keys;
    ui->input_text = input.text_codepoint;
    ui->should_close = input.should_close;
    ui->width = (float)input.width;
    ui->height = (float)input.height;
    ui->hovered_id = 0u;
    ui->command_count = 0u;
    ui->clip_count = 0u;
    ui->layout_count = 0u;
    ui->frame_hash = 2166136261u;
    if (changed)
        ui->needs_redraw = 1u;
    return 0;
}

int ui_filled_rect(uint32_t handle, float x, float y, float width, float height,
                   uint32_t rgba)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    return code ? code : ui_add_rect(ui, x, y, width, height, rgba);
}

int ui_rect_outline(uint32_t handle, float x, float y, float width, float height,
                    float thickness, uint32_t rgba)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    return code ? code : ui_add_outline(ui, x, y, width, height, thickness, rgba);
}

int ui_line(uint32_t handle, float x1, float y1, float x2, float y2, uint32_t rgba)
{
    UiContext *ui = NULL;
    if (!isfinite(x1) || !isfinite(y1) || !isfinite(x2) || !isfinite(y2))
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    float steps = fmaxf(fabsf(x2 - x1), fabsf(y2 - y1));
    if (steps >= (float)UI_COMMAND_CAPACITY)
        return E2BIG;
    return ui_push_command(ui, BEND_UI_LINE,
                           (BendUiRect){ x1, y1, x2 - x1, y2 - y1 },
                           1.0f, rgba, NULL);
}

int ui_glyph(uint32_t handle, float x, float y, uint32_t codepoint, uint32_t rgba)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    char glyph[2] = { codepoint <= 0x7Fu ? (char)codepoint : '?', '\0' };
    return ui_emit_text(ui, x, y, glyph, rgba);
}

int ui_scissor_push(uint32_t handle, float x, float y, float width, float height)
{
    UiContext *ui = NULL;
    if (!isfinite(x) || !isfinite(y) || !isfinite(width) || !isfinite(height) ||
        width < 0.0f || height < 0.0f)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (ui->clip_count >= UI_CLIP_CAPACITY)
        return ENOSPC;
    BendUiRect clip = ui_intersect((BendUiRect){ x, y, width, height },
                                   ui_current_clip(ui));
    ui->clips[ui->clip_count] = clip;
    ++ui->clip_count;
    return 0;
}

int ui_scissor_pop(uint32_t handle)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (ui->clip_count == 0u)
        return EINVAL;
    --ui->clip_count;
    return 0;
}

int ui_panel(uint32_t handle, float x, float y, float width, float height, uint32_t rgba)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    return code ? code : ui_add_rect(ui, x, y, width, height, rgba);
}

int ui_panel_begin(uint32_t handle, float x, float y, float width, float height,
                   uint32_t rgba)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    return code ? code : ui_push_layout(ui, x, y, width, height, rgba);
}

int ui_panel_end(uint32_t handle)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    return code ? code : ui_pop_layout(ui);
}

int ui_viewport(uint32_t handle, float x, float y, float width, float height)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    code = ui_add_rect(ui, x, y, width, height, 0x141B24FFu);
    if (!code)
        code = ui_add_outline(ui, x, y, width, height, 1.0f, UI_COLOR_BORDER);
    return code;
}

int ui_text(uint32_t handle, float x, float y, const char *value, uint32_t rgba)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    return code ? code : ui_emit_text(ui, x, y, value, rgba);
}

int ui_button(uint32_t handle, float x, float y, float width, float height,
              const char *label, uint32_t *out_clicked)
{
    UiContext *ui = NULL;
    if (!out_clicked || !label)
        return EINVAL;
    *out_clicked = 0u;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    uint32_t color = ui_widget_color(ui, label, x, y, width, height);
    code = ui_add_rect(ui, x, y, width, height, color);
    if (!code)
        code = ui_add_outline(ui, x, y, width, height, 1.0f, UI_COLOR_BORDER);
    if (!code)
        code = ui_emit_text(ui, x + 10.0f, y + (height - 16.0f) * 0.5f,
                            label, UI_COLOR_TEXT);
    if (!code)
        *out_clicked = ui_clicked(ui, label, x, y, width, height);
    return code;
}

int ui_checkbox(uint32_t handle, float x, float y, const char *label,
                uint32_t checked, uint32_t *out_checked)
{
    UiContext *ui = NULL;
    if (!label || !out_checked)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    float width = 22.0f + (float)strlen(label) * 16.0f;
    uint32_t clicked = ui_clicked(ui, label, x, y, width, 24.0f);
    *out_checked = clicked ? (checked ? 0u : 1u) : (checked != 0u);
    uint32_t color = ui_widget_color(ui, label, x, y, width, 24.0f);
    code = ui_add_rect(ui, x, y + 2.0f, 20.0f, 20.0f, color);
    if (!code)
        code = ui_add_outline(ui, x, y + 2.0f, 20.0f, 20.0f, 1.0f,
                              UI_COLOR_BORDER);
    if (!code && *out_checked)
        code = ui_add_rect(ui, x + 5.0f, y + 7.0f, 10.0f, 10.0f, UI_COLOR_ACCENT);
    if (!code)
        code = ui_emit_text(ui, x + 28.0f, y + 4.0f, label, UI_COLOR_TEXT);
    return code;
}

int ui_slider_f32(uint32_t handle, float x, float y, float width, float height,
                  float value, float minimum, float maximum, float *out_value)
{
    UiContext *ui = NULL;
    if (!out_value || !isfinite(value) || !isfinite(minimum) ||
        !isfinite(maximum) || maximum <= minimum || width <= 0.0f)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    static const char label[] = "##slider";
    uint32_t id = ui_widget_id(label, x, y);
    int hovered = ui_point_in_rect(ui->mouse_x, ui->mouse_y,
                                   (BendUiRect){ x, y, width, height }) &&
                  ui_point_in_rect(ui->mouse_x, ui->mouse_y, ui_current_clip(ui));
    if (hovered)
        ui->hovered_id = id;
    if (hovered && ((ui->input.mouse_pressed & 1u) != 0u ||
                    ((ui->input.mouse_buttons & 1u) != 0u &&
                     (ui->previous_buttons & 1u) == 0u))) {
        ui->active_id = id;
        ui->capture_id = id;
    }
    *out_value = value;
    if (ui->capture_id == id &&
        (((ui->input.mouse_buttons & 1u) != 0u) ||
         ((ui->input.mouse_pressed & 1u) != 0u))) {
        float ratio = (ui->mouse_x - x) / width;
        if (ratio < 0.0f)
            ratio = 0.0f;
        if (ratio > 1.0f)
            ratio = 1.0f;
        *out_value = minimum + ratio * (maximum - minimum);
        ui->needs_redraw = 1u;
    }
    if (ui->capture_id == id &&
        (((ui->input.mouse_released & 1u) != 0u) ||
         (ui->input.mouse_buttons & 1u) == 0u)) {
        ui->capture_id = 0u;
        ui->active_id = 0u;
    }
    uint32_t color = ui->active_id == id ? UI_COLOR_ACTIVE :
                     (hovered ? UI_COLOR_HOVER : UI_COLOR_BUTTON);
    float ratio = (*out_value - minimum) / (maximum - minimum);
    code = ui_add_rect(ui, x, y, width, height, color);
    if (!code)
        code = ui_add_rect(ui, x, y, width * ratio, height, UI_COLOR_ACCENT);
    if (!code)
        code = ui_add_outline(ui, x, y, width, height, 1.0f, UI_COLOR_BORDER);
    return code;
}

int ui_progress_bar(uint32_t handle, float x, float y, float width, float height,
                    float value)
{
    UiContext *ui = NULL;
    if (!isfinite(value))
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (value < 0.0f)
        value = 0.0f;
    if (value > 1.0f)
        value = 1.0f;
    code = ui_add_rect(ui, x, y, width, height, UI_COLOR_BUTTON);
    if (!code)
        code = ui_add_rect(ui, x, y, width * value, height, UI_COLOR_ACCENT);
    if (!code)
        code = ui_add_outline(ui, x, y, width, height, 1.0f, UI_COLOR_BORDER);
    return code;
}

int ui_tab(uint32_t handle, float x, float y, float width, float height,
           const char *label, uint32_t active, uint32_t *out_clicked)
{
    UiContext *ui = NULL;
    if (!label || !out_clicked)
        return EINVAL;
    *out_clicked = 0u;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    uint32_t clicked = ui_clicked(ui, label, x, y, width, height);
    uint32_t color = active ? UI_COLOR_ACTIVE :
                     (ui_widget_color(ui, label, x, y, width, height));
    code = ui_add_rect(ui, x, y, width, height, color);
    if (!code)
        code = ui_emit_text(ui, x + 8.0f, y + (height - 16.0f) * 0.5f,
                            label, UI_COLOR_TEXT);
    if (!code && (active || clicked))
        code = ui_add_rect(ui, x + 6.0f, y + height - 2.0f,
                           width - 12.0f, 2.0f, UI_COLOR_ACCENT);
    if (!code)
        *out_clicked = clicked;
    return code;
}

int ui_layout_button(uint32_t handle, float width, float height, const char *label,
                     uint32_t *out_clicked)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    float x = 0.0f;
    float y = 0.0f;
    code = ui_layout_place(ui, width, height, &x, &y, &width);
    if (!code)
        code = ui_button(handle, x, y, width, height, label, out_clicked);
    return code;
}

int ui_end(uint32_t handle)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (ui->frame_hash != ui->last_hash)
        ui->needs_redraw = 1u;
    if (ui->needs_redraw) {
        code = ui_draw(ui);
        if (code)
            return code;
        ui->last_hash = ui->frame_hash;
        ui->needs_redraw = 0u;
    }
    ui->previous_buttons = ui->input.mouse_buttons;
    return 0;
}

int ui_should_close(uint32_t handle, uint32_t *out_closed)
{
    UiContext *ui = NULL;
    if (!out_closed)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (!code)
        *out_closed = ui->should_close;
    return code;
}

int ui_needs_redraw(uint32_t handle, uint32_t *out_needs_redraw)
{
    UiContext *ui = NULL;
    if (!out_needs_redraw)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (!code)
        *out_needs_redraw = ui->needs_redraw;
    return code;
}

int ui_wait_events(uint32_t handle)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    return code ? code : io_glfw_ui_wait_events(ui->window);
}

int ui_shutdown(uint32_t handle)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    code = gfx_shutdown(ui->gfx);
    if (code)
        return code;
    if (bend_mem_handle_free(ui->command_memory) != BEND_MEM_OK)
        return EIO;
    uint32_t generation = ui->generation;
    int retired = generation == UI_GENERATION_MAX;
    memset(ui, 0, sizeof(*ui));
    ui->generation = retired ? generation : generation + 1u;
    ui->retired = retired;
    return 0;
}

int ui_width(uint32_t handle, float *out_width)
{
    UiContext *ui = NULL;
    if (!out_width)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (!code)
        *out_width = ui->width;
    return code;
}

int ui_height(uint32_t handle, float *out_height)
{
    UiContext *ui = NULL;
    if (!out_height)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (!code)
        *out_height = ui->height;
    return code;
}

int ui_log(uint32_t handle, const char *value)
{
    UiContext *ui = NULL;
    if (!value)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    uint32_t index;
    if (ui->log_count < UI_LOG_CAPACITY) {
        index = (ui->log_start + ui->log_count++) % UI_LOG_CAPACITY;
    } else {
        index = ui->log_start;
        ui->log_start = (ui->log_start + 1u) % UI_LOG_CAPACITY;
    }
    (void)snprintf(ui->logs[index], UI_LOG_LENGTH, "%s", value);
    ui->needs_redraw = 1u;
    return 0;
}

int ui_console(uint32_t handle, float x, float y, float width, float height)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (ui->clip_count >= UI_CLIP_CAPACITY)
        return ENOSPC;
    BendUiRect clip = ui_intersect((BendUiRect){ x, y, width, height },
                                   ui_current_clip(ui));
    ui->clips[ui->clip_count] = clip;
    ++ui->clip_count;
    for (uint32_t i = 0u; i < ui->log_count && !code; ++i) {
        uint32_t index = (ui->log_start + i) % UI_LOG_CAPACITY;
        code = ui_emit_text(ui, x, y + (float)i * 20.0f, ui->logs[index],
                            UI_COLOR_TEXT);
    }
    --ui->clip_count;
    return code;
}

static uint32_t ui_crc32(const void *data, size_t size)
{
    const uint8_t *bytes = data;
    uint32_t crc = 0xFFFFFFFFu;
    if (!bytes && size > 0u)
        return 0u;
    for (size_t i = 0u; i < size; ++i) {
        crc ^= bytes[i];
        for (uint32_t bit = 0u; bit < 8u; ++bit) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

int ui_hex_u32(uint32_t handle, float x, float y, const char *label,
               uint32_t value, uint32_t rgba)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    char line[sizeof(((BendUiCommand *)0)->text)];
    if (label && label[0] != '\0')
        (void)snprintf(line, sizeof(line), "%s: %08X", label, value);
    else
        (void)snprintf(line, sizeof(line), "%08X", value);
    return ui_emit_text(ui, x, y, line, rgba);
}

int ui_hex_bytes(uint32_t handle, float x, float y, const uint8_t *bytes,
                 size_t size, uint32_t base_addr, uint32_t rgba)
{
    static const char hex_digits[] = "0123456789ABCDEF";
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (size == 0u)
        return 0;
    if (!bytes)
        return EINVAL;

    const size_t bytes_per_row = 4u;
    const size_t max_rows = 16u;
    size_t offset = 0u;
    size_t row = 0u;
    while (offset < size && row < max_rows && !code) {
        char line[sizeof(((BendUiCommand *)0)->text)];
        uint32_t addr = base_addr + (uint32_t)offset;
        int written = (addr <= 0xFFFFu)
                          ? snprintf(line, sizeof(line), "%04X:", addr)
                          : snprintf(line, sizeof(line), "%08X:", addr);
        if (written < 0)
            return EIO;
        size_t pos = (size_t)written;
        if (pos >= sizeof(line))
            pos = sizeof(line) - 1u;
        size_t count = size - offset;
        if (count > bytes_per_row)
            count = bytes_per_row;
        for (size_t i = 0u; i < count && pos + 3u < sizeof(line); ++i) {
            uint8_t byte = bytes[offset + i];
            line[pos++] = ' ';
            line[pos++] = hex_digits[(byte >> 4) & 0x0Fu];
            line[pos++] = hex_digits[byte & 0x0Fu];
        }
        line[pos] = '\0';
        code = ui_emit_text(ui, x, y + (float)row * 20.0f, line, rgba);
        offset += count;
        ++row;
    }
    return code;
}

int ui_inspector_bind(uint32_t handle, uint32_t arena_handle,
                      uint32_t buffer_handle)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    ui->inspected_arena = arena_handle;
    ui->inspected_buffer = buffer_handle;
    return 0;
}

int ui_command_count(uint32_t handle, uint32_t *out_count)
{
    UiContext *ui = NULL;
    if (!out_count)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (!code)
        *out_count = ui->command_count;
    return code;
}

int ui_get_command(uint32_t handle, uint32_t index, BendUiCommand *out_command)
{
    UiContext *ui = NULL;
    if (!out_command)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (index >= ui->command_count)
        return EINVAL;
    *out_command = ui->commands[index];
    return 0;
}

int ui_inspector(uint32_t handle, float x, float y)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;

    uint32_t cmd_count = ui->command_count;
    size_t cmd_bytes = (size_t)cmd_count * sizeof(BendUiCommand);
    uint32_t cmd_crc = ui_crc32(ui->commands, cmd_bytes);
    void *mem_ptr = NULL;
    size_t mem_cap = 0u;
    if (bend_mem_handle_view(ui->command_memory, &mem_ptr, &mem_cap) !=
        BEND_MEM_OK) {
        mem_ptr = NULL;
        mem_cap = 0u;
    }

    code = ui_emit_text(ui, x, y, "INSPECTOR", UI_COLOR_TEXT);
    if (!code)
        code = ui_hex_u32(handle, x, y + 24.0f, "MEM",
                          (uint32_t)(ui->command_memory & 0xFFFFFFFFu),
                          0x9AAABDFFu);
    if (!code)
        code = ui_hex_u32(handle, x, y + 44.0f, "CMD", cmd_count, 0x9AAABDFFu);
    if (!code)
        code = ui_hex_u32(handle, x, y + 64.0f, "CAP", (uint32_t)mem_cap,
                          0x9AAABDFFu);
    if (!code)
        code = ui_hex_u32(handle, x, y + 84.0f, "CRC", cmd_crc, 0x53B7F5FFu);
    if (!code)
        code = ui_hex_u32(handle, x, y + 104.0f, "ARENA", ui->inspected_arena,
                          0x9AAABDFFu);
    if (!code)
        code = ui_hex_u32(handle, x, y + 124.0f, "BUF", ui->inspected_buffer,
                          0x9AAABDFFu);
    if (!code) {
        if (mem_ptr && cmd_bytes > 0u) {
            size_t preview = cmd_bytes < 16u ? cmd_bytes : 16u;
            code = ui_hex_bytes(handle, x, y + 148.0f, (const uint8_t *)mem_ptr,
                                preview, 0u, 0x9AAABDFFu);
        } else {
            code = ui_emit_text(ui, x, y + 148.0f, "MEM: EMPTY", 0x9AAABDFFu);
        }
    }
    return code;
}

#ifndef CID____src_ui_panel_begin
#define CID____src_ui_panel_begin UINT32_MAX
#endif
#ifndef CID____src_ui_panel_end
#define CID____src_ui_panel_end UINT32_MAX
#endif
#ifndef CID____src_ui_layout_button
#define CID____src_ui_layout_button UINT32_MAX
#endif
#ifndef CID____src_ui_needs_redraw
#define CID____src_ui_needs_redraw UINT32_MAX
#endif
#ifndef CID____src_ui_inspector_bind
#define CID____src_ui_inspector_bind UINT32_MAX
#endif
#ifndef CID____src_ui_hex_u32
#define CID____src_ui_hex_u32 UINT32_MAX
#endif

static Term ui_result(Env env, IoWork *work, Term value, int code)
{
    work->code = code;
    work->text = NULL;
    return io_res(env, work, value);
}

static float ui_term_f32(Term value)
{
    uint32_t bits = (uint32_t)value;
    float result = 0.0f;
    memcpy(&result, &bits, sizeof(result));
    return result;
}

static Term ui_f32_term(float value)
{
    uint32_t bits = 0u;
    memcpy(&bits, &value, sizeof(bits));
    return (Term)bits;
}

static char *ui_term_string(Env env, Term value)
{
    uint64_t length = 0u;
    return io_cstr(env, value, &length);
}

Term ui_init_run(Env env, Term *args, IoWork *work)
{
    uint32_t ui = 0u;
    int code = ui_init((uint32_t)args[0], &ui);
    return ui_result(env, work, (Term)ui, code);
}
static void __attribute__((constructor)) ui_init_use(void)
{
    uint32_t id = CID(init);
    if (id != UINT32_MAX)
        io_eff(id, ui_init_run);
}

Term ui_init_with_gfx_run(Env env, Term *args, IoWork *work)
{
    uint32_t ui = 0u;
    int code = ui_init_with_gfx((uint32_t)args[0], (uint32_t)args[1], &ui);
    return ui_result(env, work, (Term)ui, code);
}
static void __attribute__((constructor)) ui_init_with_gfx_use(void)
{
    uint32_t id = CID(init_with_gfx);
    if (id != UINT32_MAX)
        io_eff(id, ui_init_with_gfx_run);
}

Term ui_begin_run(Env env, Term *args, IoWork *work)
{
    int code = ui_begin((uint32_t)args[0]);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_begin_use(void)
{
    uint32_t id = CID(begin);
    if (id != UINT32_MAX)
        io_eff(id, ui_begin_run);
}

Term ui_panel_run(Env env, Term *args, IoWork *work)
{
    int code = ui_panel((uint32_t)args[0], ui_term_f32(args[1]),
                        ui_term_f32(args[2]), ui_term_f32(args[3]),
                        ui_term_f32(args[4]), (uint32_t)args[5]);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_panel_use(void)
{
    uint32_t id = CID(panel);
    if (id != UINT32_MAX)
        io_eff(id, ui_panel_run);
}

Term ui_panel_begin_run(Env env, Term *args, IoWork *work)
{
    int code = ui_panel_begin((uint32_t)args[0], ui_term_f32(args[1]),
                              ui_term_f32(args[2]), ui_term_f32(args[3]),
                              ui_term_f32(args[4]), (uint32_t)args[5]);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_panel_begin_use(void)
{
    uint32_t id = CID(panel_begin);
    if (id != UINT32_MAX)
        io_eff(id, ui_panel_begin_run);
}

Term ui_panel_end_run(Env env, Term *args, IoWork *work)
{
    int code = ui_panel_end((uint32_t)args[0]);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_panel_end_use(void)
{
    uint32_t id = CID(panel_end);
    if (id != UINT32_MAX)
        io_eff(id, ui_panel_end_run);
}

Term ui_viewport_run(Env env, Term *args, IoWork *work)
{
    int code = ui_viewport((uint32_t)args[0], ui_term_f32(args[1]),
                           ui_term_f32(args[2]), ui_term_f32(args[3]),
                           ui_term_f32(args[4]));
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_viewport_use(void)
{
    uint32_t id = CID(viewport);
    if (id != UINT32_MAX)
        io_eff(id, ui_viewport_run);
}

Term ui_text_run(Env env, Term *args, IoWork *work)
{
    char *text = ui_term_string(env, args[3]);
    if (!text)
        return ui_result(env, work, term_pak(CID(Unit), 0u), ENOMEM);
    int code = ui_text((uint32_t)args[0], ui_term_f32(args[1]),
                       ui_term_f32(args[2]), text, (uint32_t)args[4]);
    free(text);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_text_use(void)
{
    uint32_t id = CID(text);
    if (id != UINT32_MAX)
        io_eff(id, ui_text_run);
}

Term ui_button_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[5]);
    if (!label)
        return ui_result(env, work, 0, ENOMEM);
    uint32_t clicked = 0u;
    int code = ui_button((uint32_t)args[0], ui_term_f32(args[1]),
                         ui_term_f32(args[2]), ui_term_f32(args[3]),
                         ui_term_f32(args[4]), label, &clicked);
    free(label);
    return ui_result(env, work, (Term)clicked, code);
}
static void __attribute__((constructor)) ui_button_use(void)
{
    uint32_t id = CID(button);
    if (id != UINT32_MAX)
        io_eff(id, ui_button_run);
}

Term ui_checkbox_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[3]);
    if (!label)
        return ui_result(env, work, 0, ENOMEM);
    uint32_t checked = 0u;
    int code = ui_checkbox((uint32_t)args[0], ui_term_f32(args[1]),
                           ui_term_f32(args[2]), label, (uint32_t)args[4],
                           &checked);
    free(label);
    return ui_result(env, work, (Term)checked, code);
}
static void __attribute__((constructor)) ui_checkbox_use(void)
{
    uint32_t id = CID(checkbox);
    if (id != UINT32_MAX)
        io_eff(id, ui_checkbox_run);
}

Term ui_slider_f32_run(Env env, Term *args, IoWork *work)
{
    float value = 0.0f;
    int code = ui_slider_f32((uint32_t)args[0], ui_term_f32(args[1]),
                             ui_term_f32(args[2]), ui_term_f32(args[3]),
                             ui_term_f32(args[4]), ui_term_f32(args[5]),
                             ui_term_f32(args[6]), ui_term_f32(args[7]), &value);
    return ui_result(env, work, ui_f32_term(value), code);
}
static void __attribute__((constructor)) ui_slider_f32_use(void)
{
    uint32_t id = CID(slider_f32);
    if (id != UINT32_MAX)
        io_eff(id, ui_slider_f32_run);
}

Term ui_progress_bar_run(Env env, Term *args, IoWork *work)
{
    int code = ui_progress_bar((uint32_t)args[0], ui_term_f32(args[1]),
                               ui_term_f32(args[2]), ui_term_f32(args[3]),
                               ui_term_f32(args[4]), ui_term_f32(args[5]));
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_progress_bar_use(void)
{
    uint32_t id = CID(progress_bar);
    if (id != UINT32_MAX)
        io_eff(id, ui_progress_bar_run);
}

Term ui_tab_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[5]);
    if (!label)
        return ui_result(env, work, 0, ENOMEM);
    uint32_t clicked = 0u;
    int code = ui_tab((uint32_t)args[0], ui_term_f32(args[1]),
                      ui_term_f32(args[2]), ui_term_f32(args[3]),
                      ui_term_f32(args[4]), label, (uint32_t)args[6], &clicked);
    free(label);
    return ui_result(env, work, (Term)clicked, code);
}
static void __attribute__((constructor)) ui_tab_use(void)
{
    uint32_t id = CID(tab);
    if (id != UINT32_MAX)
        io_eff(id, ui_tab_run);
}

Term ui_layout_button_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[3]);
    if (!label)
        return ui_result(env, work, 0, ENOMEM);
    uint32_t clicked = 0u;
    int code = ui_layout_button((uint32_t)args[0], ui_term_f32(args[1]),
                                ui_term_f32(args[2]), label, &clicked);
    free(label);
    return ui_result(env, work, (Term)clicked, code);
}
static void __attribute__((constructor)) ui_layout_button_use(void)
{
    uint32_t id = CID(layout_button);
    if (id != UINT32_MAX)
        io_eff(id, ui_layout_button_run);
}

Term ui_end_run(Env env, Term *args, IoWork *work)
{
    int code = ui_end((uint32_t)args[0]);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_end_use(void)
{
    uint32_t id = CID(end);
    if (id != UINT32_MAX)
        io_eff(id, ui_end_run);
}

Term ui_should_close_run(Env env, Term *args, IoWork *work)
{
    uint32_t closed = 0u;
    int code = ui_should_close((uint32_t)args[0], &closed);
    return ui_result(env, work, (Term)closed, code);
}
static void __attribute__((constructor)) ui_should_close_use(void)
{
    uint32_t id = CID(should_close);
    if (id != UINT32_MAX)
        io_eff(id, ui_should_close_run);
}

Term ui_needs_redraw_run(Env env, Term *args, IoWork *work)
{
    uint32_t needs_redraw = 0u;
    int code = ui_needs_redraw((uint32_t)args[0], &needs_redraw);
    return ui_result(env, work, (Term)needs_redraw, code);
}
static void __attribute__((constructor)) ui_needs_redraw_use(void)
{
    uint32_t id = CID(needs_redraw);
    if (id != UINT32_MAX)
        io_eff(id, ui_needs_redraw_run);
}

Term ui_wait_events_run(Env env, Term *args, IoWork *work)
{
    int code = ui_wait_events((uint32_t)args[0]);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_wait_events_use(void)
{
    uint32_t id = CID(wait_events);
    if (id != UINT32_MAX)
        io_eff(id, ui_wait_events_run);
}

Term ui_shutdown_run(Env env, Term *args, IoWork *work)
{
    int code = ui_shutdown((uint32_t)args[0]);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_shutdown_use(void)
{
    uint32_t id = CID(shutdown);
    if (id != UINT32_MAX)
        io_eff(id, ui_shutdown_run);
}

Term ui_width_run(Env env, Term *args, IoWork *work)
{
    float value = 0.0f;
    int code = ui_width((uint32_t)args[0], &value);
    return ui_result(env, work, ui_f32_term(value), code);
}
static void __attribute__((constructor)) ui_width_use(void)
{
    uint32_t id = CID(width);
    if (id != UINT32_MAX)
        io_eff(id, ui_width_run);
}

Term ui_height_run(Env env, Term *args, IoWork *work)
{
    float value = 0.0f;
    int code = ui_height((uint32_t)args[0], &value);
    return ui_result(env, work, ui_f32_term(value), code);
}
static void __attribute__((constructor)) ui_height_use(void)
{
    uint32_t id = CID(height);
    if (id != UINT32_MAX)
        io_eff(id, ui_height_run);
}

Term ui_log_run(Env env, Term *args, IoWork *work)
{
    char *text = ui_term_string(env, args[1]);
    if (!text)
        return ui_result(env, work, term_pak(CID(Unit), 0u), ENOMEM);
    int code = ui_log((uint32_t)args[0], text);
    free(text);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_log_use(void)
{
    uint32_t id = CID(log);
    if (id != UINT32_MAX)
        io_eff(id, ui_log_run);
}

Term ui_console_run(Env env, Term *args, IoWork *work)
{
    int code = ui_console((uint32_t)args[0], ui_term_f32(args[1]),
                          ui_term_f32(args[2]), ui_term_f32(args[3]),
                          ui_term_f32(args[4]));
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_console_use(void)
{
    uint32_t id = CID(console);
    if (id != UINT32_MAX)
        io_eff(id, ui_console_run);
}

Term ui_inspector_run(Env env, Term *args, IoWork *work)
{
    int code = ui_inspector((uint32_t)args[0], ui_term_f32(args[1]),
                            ui_term_f32(args[2]));
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_inspector_use(void)
{
    uint32_t id = CID(inspector);
    if (id != UINT32_MAX)
        io_eff(id, ui_inspector_run);
}

Term ui_inspector_bind_run(Env env, Term *args, IoWork *work)
{
    int code = ui_inspector_bind((uint32_t)args[0], (uint32_t)args[1],
                                 (uint32_t)args[2]);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_inspector_bind_use(void)
{
    uint32_t id = CID(inspector_bind);
    if (id != UINT32_MAX)
        io_eff(id, ui_inspector_bind_run);
}

Term ui_hex_u32_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[3]);
    if (!label)
        return ui_result(env, work, term_pak(CID(Unit), 0u), ENOMEM);
    int code = ui_hex_u32((uint32_t)args[0], ui_term_f32(args[1]),
                          ui_term_f32(args[2]), label, (uint32_t)args[4],
                          (uint32_t)args[5]);
    free(label);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_hex_u32_use(void)
{
    uint32_t id = CID(hex_u32);
    if (id != UINT32_MAX)
        io_eff(id, ui_hex_u32_run);
}

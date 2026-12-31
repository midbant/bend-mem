#include "ui.h"

#include "gfx.h"
#include "ui_font_atlas.h"
#include "ui_font_freetype.h"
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
#define UI_COMMAND_CAPACITY 16384u
#define UI_OVERLAY_CAPACITY 1024u
#define UI_INPUT_LENGTH 64u
#define UI_ITEM_GAP 8.0f
#define UI_CLIP_CAPACITY 16u
#define UI_LAYOUT_CAPACITY 16u
#define UI_LOG_CAPACITY 32u
#define UI_LOG_LENGTH 128u
#define UI_SLOT_MASK 255u
#define UI_GENERATION_MAX (UINT32_MAX >> 8)
#define UI_TEXT_SCALE 2.0f


enum {
    UI_KEY_ESCAPE = 1u << 0,
    UI_KEY_CONTROL = 1u << 1,
    UI_KEY_V = 1u << 2,
    UI_KEY_C = 1u << 3,
    UI_KEY_BACKSPACE = IO_UI_KEY_BACKSPACE,
    UI_KEY_ENTER = IO_UI_KEY_ENTER
};

typedef struct UiLayout {
    BendUiRect bounds;
    BendUiRect clip;
    float cursor_y;
    float scroll_y;
    float row_x;
    float row_top;
    float row_height;
    uint32_t row_items;
    uint32_t row_open;
    uint32_t same_line;
} UiLayout;

typedef struct UiSplitterState {
    uint32_t id;
    float value;
    float drag_offset;
    int used;
    int dragging;
} UiSplitterState;

typedef struct UiContext {
    BendUiTheme theme;
    BendUiFontAtlas font_atlas;
    BendUiFont font;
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
    uint32_t keys_pressed;
    uint32_t focus_id;
    uint32_t focus_touched;
    uint32_t open_id;
    uint32_t deferred;
    uint32_t overlay_count;
    uint32_t edit_length;
    uint32_t result_length;
    BendUiRect overlay_block;
    BendUiRect overlay_block_next;
    char edit[UI_INPUT_LENGTH];
    char result[UI_INPUT_LENGTH];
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
    UiSplitterState splitters[16];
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

static int ui_hovered(const UiContext *ui, float x, float y, float width, float height)
{
    if (!ui_point_in_rect(ui->mouse_x, ui->mouse_y, (BendUiRect){ x, y, width, height }) ||
        !ui_point_in_rect(ui->mouse_x, ui->mouse_y, ui_current_clip(ui)))
        return 0;
    return !ui_point_in_rect(ui->mouse_x, ui->mouse_y, ui->overlay_block);
}

static int ui_pressed(const UiContext *ui)
{
    return (ui->input.mouse_pressed & 1u) != 0u ||
           ((ui->input.mouse_buttons & 1u) != 0u &&
            (ui->previous_buttons & 1u) == 0u);
}

static int ui_released(const UiContext *ui)
{
    return (ui->input.mouse_released & 1u) != 0u ||
           ((ui->input.mouse_buttons & 1u) == 0u &&
            (ui->previous_buttons & 1u) != 0u);
}

static int ui_push_command(UiContext *ui, BendUiCommandType type,
                           BendUiRect bounds, float thickness, float font_scale, uint32_t rgba,
                           const char *text)
{
    BendUiRect clip = ui_current_clip(ui);
    if (ui->deferred) {
        if (ui->overlay_count >= UI_OVERLAY_CAPACITY)
            return ENOSPC;
        clip = (BendUiRect){ 0.0f, 0.0f, ui->width, ui->height };
    } else if (ui->command_count >= UI_COMMAND_CAPACITY) {
        return ENOSPC;
    }
    if (type == BEND_UI_FILLED_RECT)
        bounds = ui_intersect(bounds, clip);
    if (type == BEND_UI_FILLED_RECT &&
        (bounds.width <= 0.0f || bounds.height <= 0.0f))
        return 0;
    BendUiCommand *command = ui->deferred
        ? &ui->commands[UI_COMMAND_CAPACITY + ui->overlay_count++]
        : &ui->commands[ui->command_count++];
    memset(command, 0, sizeof(*command));
    command->type = type;
    command->bounds = bounds;
    command->clip = clip;
    command->thickness = thickness;
    command->font_scale = font_scale;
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
                           (BendUiRect){ x, y, width, height }, 0.0f, 1.0f, rgba, NULL);
}

static int ui_add_outline(UiContext *ui, float x, float y, float width, float height,
                          float thickness, uint32_t rgba)
{
    if (!isfinite(x) || !isfinite(y) || !isfinite(width) || !isfinite(height) ||
        !isfinite(thickness) || width <= 0.0f || height <= 0.0f ||
        thickness <= 0.0f)
        return 0;
    return ui_push_command(ui, BEND_UI_RECT_OUTLINE,
                           (BendUiRect){ x, y, width, height }, thickness, 1.0f, rgba, NULL);
}

static int ui_emit_text_scaled(UiContext *ui, float x, float y, const char *text,
                                 float scale, uint32_t rgba)
{
    if (!text || !isfinite(x) || !isfinite(y) || !isfinite(scale) ||
        scale <= 0.0f)
        return EINVAL;
    return ui_push_command(ui, BEND_UI_TEXT,
                           (BendUiRect){ x, y, 0.0f, 0.0f }, 0.0f, scale, rgba, text);
}

static float ui_text_style_scale(const UiContext *ui, BendUiTextStyle style);

static int ui_emit_text(UiContext *ui, float x, float y, const char *text, uint32_t rgba)
{
    return ui_emit_text_scaled(ui, x, y, text,
                               ui_text_style_scale(ui, BEND_UI_TEXT_BODY), rgba);
}

static float ui_text_style_size(const UiContext *ui, BendUiTextStyle style)
{
    switch (style) {
    case BEND_UI_TEXT_CAPTION: return ui->theme.font_size_small;
    case BEND_UI_TEXT_BODY: return ui->theme.font_size_body;
    case BEND_UI_TEXT_HEADING: return ui->theme.font_size_heading;
    case BEND_UI_TEXT_TITLE: return ui->theme.font_size_title;
    case BEND_UI_TEXT_CODE: return ui->theme.font_size_code;
    default: return 0.0f;
    }
}

static float ui_text_style_scale(const UiContext *ui, BendUiTextStyle style)
{
    float size = ui_text_style_size(ui, style);
    float base = ui->font.loaded ? (float)ui->font.pixel_size : 16.0f;
    return size > 0.0f && base > 0.0f ? size / base : 0.0f;
}

static uint32_t ui_clicked(UiContext *ui, const char *label, float x, float y,
                           float width, float height)
{
    uint32_t id = ui_widget_id(label, x, y);
    int hovered = ui_hovered(ui, x, y, width, height);
    uint32_t clicked = 0u;
    if (hovered)
        ui->hovered_id = id;
    if (hovered && ui_pressed(ui)) {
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
    int hovered = ui_hovered(ui, x, y, width, height);
    if (hovered)
        ui->hovered_id = id;
    if (ui->active_id == id)
        return ui->theme.surface_active;
    if (ui->hovered_id == id)
        return ui->theme.surface_hover;
    return ui->theme.surface;
}

static int ui_draw(UiContext *ui)
{
    uint32_t bg = ui->theme.window_bg;
    int code = gfx_begin_frame(ui->gfx,
                               (float)((bg >> 24) & 0xFFu) / 255.0f,
                               (float)((bg >> 16) & 0xFFu) / 255.0f,
                               (float)((bg >> 8) & 0xFFu) / 255.0f,
                               (float)(bg & 0xFFu) / 255.0f);
    if (code)
        return code;
    for (uint32_t i = 0u; i < ui->command_count && code == 0; ++i) {
        const BendUiCommand *command = &ui->commands[i];
        if (command->type == BEND_UI_TEXT) {
            float scale = command->font_scale > 0.0f ? command->font_scale : 1.0f;
            if (ui->font.loaded) {
                float cursor_x = command->bounds.x;
                float baseline = command->bounds.y + (float)ui->font.ascender * scale;
                for (size_t j = 0u; command->text[j] != '\0' && code == 0; ++j) {
                    unsigned char ch = (unsigned char)command->text[j];
                    if (ch == '\n') {
                        cursor_x = command->bounds.x;
                        baseline += (float)ui->font.line_height * scale;
                        continue;
                    }
                    const BendUiFontGlyph *glyph = bend_ui_font_get_glyph(&ui->font, ch);
                    if (!glyph)
                        continue;
                    for (uint32_t row = 0u; row < glyph->height && code == 0; ++row) {
                        for (uint32_t col = 0u; col < glyph->width && code == 0;) {
                            uint8_t coverage = bend_ui_font_get_pixel(
                                &ui->font, glyph->x + col, glyph->y + row);
                            if (coverage == 0u) {
                                ++col;
                                continue;
                            }
                            uint32_t run_end = col + 1u;
                            while (run_end < glyph->width &&
                                   bend_ui_font_get_pixel(&ui->font, glyph->x + run_end,
                                                          glyph->y + row) == coverage)
                                ++run_end;
                            BendUiRect pixel = {
                                cursor_x + ((float)glyph->bearing_x + (float)col) * scale,
                                baseline + ((float)row - (float)glyph->bearing_y) * scale,
                                (float)(run_end - col) * scale,
                                scale
                            };
                            pixel = ui_intersect(pixel, command->clip);
                            if (pixel.width > 0.0f && pixel.height > 0.0f) {
                                uint32_t alpha = command->rgba & 0xFFu;
                                alpha = (alpha * coverage + 127u) / 255u;
                                uint32_t color = (command->rgba & 0xFFFFFF00u) | alpha;
                                code = gfx_draw_rect(ui->gfx, pixel.x, pixel.y,
                                                     pixel.width, pixel.height, color);
                            }
                            col = run_end;
                        }
                    }
                    cursor_x += (float)glyph->advance * scale;
                }
            } else {
                float cursor_x = command->bounds.x;
                float cursor_y = command->bounds.y;
                for (size_t j = 0u; command->text[j] != '\0' && code == 0; ++j) {
                    unsigned char ch = (unsigned char)command->text[j];
                    if (ch == '\n') {
                        cursor_x = command->bounds.x;
                        cursor_y += (float)BEND_UI_FONT_ATLAS_LINE_HEIGHT * UI_TEXT_SCALE * scale;
                        continue;
                    }
                    for (uint32_t row = 0u; row < 8u && code == 0; ++row) {
                        uint8_t bits = bend_ui_font_atlas_glyph_row(&ui->font_atlas, ch, row);
                        for (uint32_t col = 0u; col < 8u && code == 0;) {
                            if ((bits & (1u << (7u - col))) == 0u) {
                                ++col;
                                continue;
                            }
                            uint32_t run_end = col;
                            while (run_end < 8u && (bits & (1u << (7u - run_end))) != 0u)
                                ++run_end;
                            BendUiRect pixel = {
                                cursor_x + (float)col * UI_TEXT_SCALE * scale,
                                cursor_y + (float)row * UI_TEXT_SCALE * scale,
                                (float)(run_end - col) * UI_TEXT_SCALE * scale,
                                UI_TEXT_SCALE * scale
                            };
                            pixel = ui_intersect(pixel, command->clip);
                            if (pixel.width > 0.0f && pixel.height > 0.0f)
                                code = gfx_draw_rect(ui->gfx, pixel.x, pixel.y,
                                                     pixel.width, pixel.height,
                                                     command->rgba);
                            col = run_end;
                        }
                    }
                    cursor_x += (float)bend_ui_font_atlas_glyph_advance(ch) * UI_TEXT_SCALE * scale;
                }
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
    layout->cursor_y = y + UI_ITEM_GAP;
    layout->row_x = x + UI_ITEM_GAP;
    layout->row_top = layout->cursor_y;
    layout->row_height = 0.0f;
    layout->row_items = 0u;
    layout->row_open = 0u;
    layout->same_line = 0u;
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

static UiLayout *ui_current_layout(UiContext *ui)
{
    return ui->layout_count == 0u ? NULL : &ui->layouts[ui->layout_count - 1u];
}

/*
 * Items stack vertically unless they continue a row: inside ui_row_begin/ui_row_end
 * or after ui_same_line. A row's cursor_y advances by its tallest item.
 */
static int ui_layout_place(UiContext *ui, float width, float height,
                           float *out_x, float *out_y, float *out_width,
                           float *out_anchor_y)
{
    UiLayout *layout = ui_current_layout(ui);
    if (!out_x || !out_y || !out_width || !out_anchor_y || !layout)
        return EINVAL;
    int continue_row = layout->row_items > 0u &&
                       (layout->row_open || layout->same_line);
    if (!continue_row) {
        layout->row_top = layout->cursor_y;
        layout->row_x = layout->bounds.x + UI_ITEM_GAP;
        layout->row_height = 0.0f;
        layout->row_items = 0u;
    }
    layout->same_line = 0u;
    float available = layout->bounds.x + layout->bounds.width - UI_ITEM_GAP - layout->row_x;
    if (width > available)
        width = available;
    if (width < 0.0f)
        width = 0.0f;
    *out_x = layout->row_x;
    *out_y = layout->row_top - layout->scroll_y;
    *out_width = width;
    *out_anchor_y = layout->row_top;
    layout->row_x += width + UI_ITEM_GAP;
    if (height > layout->row_height)
        layout->row_height = height;
    ++layout->row_items;
    layout->cursor_y = layout->row_top + layout->row_height + UI_ITEM_GAP;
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
        bend_ui_font_unload(&ui->font);
        uint32_t generation = ui->generation;
        BendMemHandle memory = 0u;
        size_t bytes = (size_t)(UI_COMMAND_CAPACITY + UI_OVERLAY_CAPACITY) *
                       sizeof(BendUiCommand);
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
        ui->theme = bend_ui_theme_default();
        bend_ui_font_atlas_init(&ui->font_atlas);
        (void)bend_ui_font_load_default(&ui->font, 16u);
        ui->needs_redraw = 1u;
        ui->active = 1;
        *out_ui = (ui->generation << 8) | (i + 1u);
        return 0;
    }
    return ENOSPC;
}

int ui_set_theme(uint32_t handle, const BendUiTheme *theme)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (!bend_ui_theme_validate(theme))
        return EINVAL;
    ui->theme = *theme;
    ui->needs_redraw = 1u;
    return 0;
}

int ui_get_theme(uint32_t handle, BendUiTheme *out_theme)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (!out_theme)
        return EINVAL;
    *out_theme = ui->theme;
    return 0;
}

int ui_set_font(uint32_t handle, const char *path, uint32_t pixel_size)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    BendUiFont next;
    memset(&next, 0, sizeof(next));
    code = bend_ui_font_load(&next, path, pixel_size);
    if (code)
        return code;
    bend_ui_font_unload(&ui->font);
    ui->font = next;
    ui->needs_redraw = 1u;
    return 0;
}

int ui_measure_text(uint32_t handle, const char *text, uint32_t *out_width,
                    uint32_t *out_height)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (!text || !out_width || !out_height)
        return EINVAL;
    uint32_t line_width = 0u;
    uint32_t max_width = 0u;
    uint32_t line_count = 1u;
    for (size_t i = 0u; text[i] != '\0'; ++i) {
        if (text[i] == '\n') {
            if (line_width > max_width)
                max_width = line_width;
            line_width = 0u;
            if (line_count == UINT32_MAX)
                return EOVERFLOW;
            ++line_count;
            continue;
        }
        uint32_t advance = 0u;
        if (ui->font.loaded) {
            const BendUiFontGlyph *glyph =
                bend_ui_font_get_glyph(&ui->font, (unsigned char)text[i]);
            if (!glyph)
                return EIO;
            advance = glyph->advance;
        } else {
            advance = BEND_UI_FONT_ATLAS_GLYPH_ADVANCE * (uint32_t)UI_TEXT_SCALE;
        }
        if (line_width > UINT32_MAX - advance)
            return EOVERFLOW;
        line_width += advance;
    }
    if (line_width > max_width)
        max_width = line_width;
    uint32_t line_height = ui->font.loaded
        ? ui->font.line_height
        : BEND_UI_FONT_ATLAS_LINE_HEIGHT * (uint32_t)UI_TEXT_SCALE;
    if (line_height == 0u || line_count > UINT32_MAX / line_height)
        return EOVERFLOW;
    *out_width = max_width;
    *out_height = line_count * line_height;
    return 0;
}

int ui_text_styled(uint32_t handle, float x, float y, const char *value,
                    BendUiTextStyle style, uint32_t rgba)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    float scale = ui_text_style_scale(ui, style);
    if (scale <= 0.0f || scale > 8.0f)
        return EINVAL;
    return ui_emit_text_scaled(ui, x, y, value, scale, rgba);
}

int ui_measure_text_styled(uint32_t handle, const char *value, BendUiTextStyle style,
                           uint32_t *out_width, uint32_t *out_height)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (!value || !out_width || !out_height)
        return EINVAL;
    float scale = ui_text_style_scale(ui, style);
    if (scale <= 0.0f || scale > 8.0f)
        return EINVAL;
    uint32_t width = 0u;
    uint32_t height = 0u;
    code = ui_measure_text(handle, value, &width, &height);
    if (code)
        return code;
    double scaled_width = ceil((double)width * (double)scale);
    double scaled_height = ceil((double)height * (double)scale);
    if (scaled_width > (double)UINT32_MAX || scaled_height > (double)UINT32_MAX)
        return EOVERFLOW;
    *out_width = (uint32_t)scaled_width;
    *out_height = (uint32_t)scaled_height;
    return 0;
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
    ui->keys_pressed = input.keys & ~ui->input_keys;
    ui->input_keys = input.keys;
    ui->input_text = input.text_codepoint;
    ui->should_close = input.should_close;
    ui->width = (float)input.width;
    ui->height = (float)input.height;
    ui->hovered_id = 0u;
    ui->command_count = 0u;
    ui->overlay_count = 0u;
    ui->deferred = 0u;
    ui->focus_touched = 0u;
    ui->clip_count = 0u;
    ui->layout_count = 0u;
    ui->overlay_block = ui->overlay_block_next;
    ui->overlay_block_next = (BendUiRect){ 0.0f, 0.0f, 0.0f, 0.0f };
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
                           1.0f, 1.0f, rgba, NULL);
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

int ui_splitter(uint32_t handle, uint32_t key, float x, float y,
                float width, float height, uint32_t vertical, float initial,
                float minimum, float maximum, float *out_value)
{
    UiContext *ui = NULL;
    if (!out_value || key == 0u || !isfinite(x) || !isfinite(y) ||
        !isfinite(width) || !isfinite(height) || !isfinite(initial) ||
        !isfinite(minimum) || !isfinite(maximum) || width <= 0.0f ||
        height <= 0.0f || maximum < minimum)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    UiSplitterState *state = NULL;
    UiSplitterState *available = NULL;
    for (size_t i = 0u; i < sizeof(ui->splitters) / sizeof(ui->splitters[0]); ++i) {
        if (ui->splitters[i].used && ui->splitters[i].id == key) {
            state = &ui->splitters[i];
            break;
        }
        if (!ui->splitters[i].used && !available)
            available = &ui->splitters[i];
    }
    if (!state) {
        if (!available)
            return ENOSPC;
        state = available;
        state->id = key;
        state->value = initial;
        state->used = 1;
    }
    if (state->value < minimum)
        state->value = minimum;
    if (state->value > maximum)
        state->value = maximum;

    float draw_x = vertical != 0u ? state->value - width * 0.5f : x;
    float draw_y = vertical != 0u ? y : state->value - height * 0.5f;
    BendUiRect bounds = { draw_x, draw_y, width, height };
    int hovered = ui_point_in_rect(ui->mouse_x, ui->mouse_y, bounds) &&
                  ui_point_in_rect(ui->mouse_x, ui->mouse_y, ui_current_clip(ui)) &&
                  !ui_point_in_rect(ui->mouse_x, ui->mouse_y, ui->overlay_block);
    uint32_t id = 2166136261u;
    id = ui_hash_bytes(id, &key, sizeof(key));
    if (id == 0u)
        id = 1u;
    if (hovered)
        ui->hovered_id = id;
    if (hovered && ui_pressed(ui)) {
        state->drag_offset = (vertical != 0u ? ui->mouse_x : ui->mouse_y) -
                             state->value;
        state->dragging = 1;
        ui->capture_id = id;
        ui->active_id = id;
    }
    if (ui->capture_id == id && state->dragging) {
        if ((ui->input.mouse_buttons & 1u) != 0u) {
            state->value = (vertical != 0u ? ui->mouse_x : ui->mouse_y) -
                           state->drag_offset;
            if (state->value < minimum)
                state->value = minimum;
            if (state->value > maximum)
                state->value = maximum;
            ui->needs_redraw = 1u;
        }
        if (ui_released(ui)) {
            state->dragging = 0;
            ui->capture_id = 0u;
            ui->active_id = 0u;
        }
    }
    uint32_t color = state->dragging ? ui->theme.accent :
                     (hovered ? ui->theme.surface_hover : ui->theme.border);
    code = ui_add_rect(ui, draw_x, draw_y, width, height, color);
    *out_value = state->value;
    return code;
}

int ui_viewport(uint32_t handle, float x, float y, float width, float height)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    code = ui_add_rect(ui, x, y, width, height, 0x141B24FFu);
    if (!code)
        code = ui_add_outline(ui, x, y, width, height, 1.0f, ui->theme.border);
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
        code = ui_add_outline(ui, x, y, width, height, 1.0f, ui->theme.border);
    if (!code)
        code = ui_emit_text(ui, x + 10.0f, y + (height - 16.0f) * 0.5f,
                            label, ui->theme.text);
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
                              ui->theme.border);
    if (!code && *out_checked)
        code = ui_add_rect(ui, x + 5.0f, y + 7.0f, 10.0f, 10.0f, ui->theme.accent);
    if (!code)
        code = ui_emit_text(ui, x + 28.0f, y + 4.0f, label, ui->theme.text);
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
    int hovered = ui_hovered(ui, x, y, width, height);
    if (hovered)
        ui->hovered_id = id;
    if (hovered && ui_pressed(ui)) {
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
    uint32_t color = ui->active_id == id ? ui->theme.surface_active :
                     (hovered ? ui->theme.surface_hover : ui->theme.surface);
    float ratio = (*out_value - minimum) / (maximum - minimum);
    code = ui_add_rect(ui, x, y, width, height, color);
    if (!code)
        code = ui_add_rect(ui, x, y, width * ratio, height, ui->theme.accent);
    if (!code)
        code = ui_add_outline(ui, x, y, width, height, 1.0f, ui->theme.border);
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
    code = ui_add_rect(ui, x, y, width, height, ui->theme.surface);
    if (!code)
        code = ui_add_rect(ui, x, y, width * value, height, ui->theme.accent);
    if (!code)
        code = ui_add_outline(ui, x, y, width, height, 1.0f, ui->theme.border);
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
    uint32_t hover_color = ui_widget_color(ui, label, x, y, width, height);
    uint32_t color = active ? ui->theme.surface_active :
                     (hover_color == ui->theme.surface ? ui->theme.panel_header : hover_color);
    code = ui_add_rect(ui, x, y, width, height, color);
    if (!code)
        code = ui_emit_text(ui, x + 8.0f, y + (height - 16.0f) * 0.5f,
                            label, active ? ui->theme.text : ui->theme.text_muted);
    if (!code && (active || clicked))
        code = ui_add_rect(ui, x + 6.0f, y + height - 2.0f,
                           width - 12.0f, 2.0f, ui->theme.accent);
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
    float anchor_y = 0.0f;
    code = ui_layout_place(ui, width, height, &x, &y, &width, &anchor_y);
    if (!code)
        code = ui_button(handle, x, y, width, height, label, out_clicked);
    return code;
}

static void ui_copy_text(char *dest, size_t capacity, uint32_t *length, const char *source)
{
    size_t size = strlen(source);
    if (size >= capacity)
        size = capacity - 1u;
    memcpy(dest, source, size);
    dest[size] = '\0';
    *length = (uint32_t)size;
}

static int ui_input_accepts(uint32_t codepoint, int numeric)
{
    if (codepoint < 0x20u || codepoint > 0x7Eu)
        return 0;
    return !numeric || strchr("0123456789+-.eE", (int)codepoint) != NULL;
}

static void ui_input_append(UiContext *ui, uint32_t codepoint, int numeric)
{
    if (!ui_input_accepts(codepoint, numeric) ||
        ui->edit_length + 1u >= UI_INPUT_LENGTH)
        return;
    ui->edit[ui->edit_length++] = (char)codepoint;
    ui->edit[ui->edit_length] = '\0';
}

typedef struct UiInputState {
    uint32_t focused;
    uint32_t committed;
    uint32_t color;
} UiInputState;

/* Click focuses a field (seeding the edit buffer from `initial`); click elsewhere cancels. */
static void ui_input_interact(UiContext *ui, float x, float y, float id_y, float width,
                              float height, const char *label, const char *initial,
                              int numeric, UiInputState *state)
{
    uint32_t id = ui_widget_id(label, x, id_y);
    int hovered = ui_hovered(ui, x, y, width, height);
    int pressed = hovered && ui_pressed(ui);
    if (hovered)
        ui->hovered_id = id;
    if (pressed && ui->focus_id != id) {
        ui->focus_id = id;
        ui_copy_text(ui->edit, sizeof(ui->edit), &ui->edit_length, initial);
    }
    if (hovered && ui->focus_id == id)
        ui->focus_touched = 1u;
    state->committed = 0u;
    state->focused = ui->focus_id == id;
    if (state->focused) {
        if (ui->input.text_codepoint != 0u)
            ui_input_append(ui, ui->input.text_codepoint, numeric);
        if ((ui->keys_pressed & UI_KEY_BACKSPACE) != 0u && ui->edit_length > 0u) {
            ui->edit[--ui->edit_length] = '\0';
        }
        if ((ui->keys_pressed & UI_KEY_V) != 0u &&
            (ui->input.keys & UI_KEY_CONTROL) != 0u) {
            for (size_t i = 0u; ui->input.clipboard[i] != '\0'; ++i)
                ui_input_append(ui, (unsigned char)ui->input.clipboard[i], numeric);
        }
        if ((ui->keys_pressed & UI_KEY_ENTER) != 0u) {
            ui_copy_text(ui->result, sizeof(ui->result), &ui->result_length, ui->edit);
            ui->focus_id = 0u;
            state->committed = 1u;
            state->focused = 0u;
        }
    }
    state->color = ui->focus_id == id ? ui->theme.surface_active :
                   (hovered ? ui->theme.surface_hover : ui->theme.surface);
}

static int ui_input_draw(UiContext *ui, float x, float y, float width, float height,
                         const UiInputState *state, const char *text)
{
    size_t length = strlen(text);
    size_t visible = width > 16.0f ? (size_t)((width - 16.0f) / 16.0f) : 0u;
    size_t start = length > visible ? length - visible : 0u;
    int code = ui_add_rect(ui, x, y, width, height, state->color);
    if (!code)
        code = ui_add_outline(ui, x, y, width, height, 1.0f,
                              state->focused ? ui->theme.accent : ui->theme.border);
    if (!code)
        code = ui_emit_text(ui, x + 8.0f, y + (height - 16.0f) * 0.5f,
                            text + start, ui->theme.text);
    if (!code && state->focused) {
        float caret = x + 8.0f + (float)(length - start) * 16.0f;
        float limit = x + width - 10.0f;
        if (caret > limit)
            caret = limit;
        code = ui_add_rect(ui, caret, y + (height - 16.0f) * 0.5f, 2.0f, 16.0f,
                           ui->theme.accent);
    }
    return code;
}

static uint32_t ui_item_count(const char *items)
{
    if (items[0] == '\0')
        return 0u;
    uint32_t count = 1u;
    for (const char *p = items; *p != '\0'; ++p) {
        if (*p == '\n')
            ++count;
    }
    return count;
}

static void ui_item_copy(const char *items, uint32_t index, char *out, size_t size)
{
    const char *start = items;
    for (uint32_t i = 0u; i < index; ++i) {
        start = strchr(start, '\n');
        if (!start) {
            out[0] = '\0';
            return;
        }
        ++start;
    }
    size_t length = strcspn(start, "\n");
    if (length >= size)
        length = size - 1u;
    memcpy(out, start, length);
    out[length] = '\0';
}

static void ui_flush_overlay(UiContext *ui)
{
    if (ui->overlay_count == 0u)
        return;
    memmove(&ui->commands[ui->command_count], &ui->commands[UI_COMMAND_CAPACITY],
            (size_t)ui->overlay_count * sizeof(BendUiCommand));
    ui->command_count += ui->overlay_count;
    ui->overlay_count = 0u;
}

int ui_row_begin(uint32_t handle)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    UiLayout *layout = ui_current_layout(ui);
    if (!layout)
        return EINVAL;
    layout->row_open = 1u;
    layout->row_items = 0u;
    layout->same_line = 0u;
    return 0;
}

int ui_row_end(uint32_t handle)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    UiLayout *layout = ui_current_layout(ui);
    if (!layout)
        return EINVAL;
    layout->row_open = 0u;
    layout->row_items = 0u;
    layout->same_line = 0u;
    return 0;
}

int ui_same_line(uint32_t handle)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    UiLayout *layout = ui_current_layout(ui);
    if (!layout)
        return EINVAL;
    layout->same_line = 1u;
    return 0;
}

static int ui_input_text_at(UiContext *ui, float x, float y, float id_y, float width,
                            float height, const char *label, const char *value,
                            uint32_t *out_committed)
{
    UiInputState state;
    ui_input_interact(ui, x, y, id_y, width, height, label, value, 0, &state);
    *out_committed = state.committed;
    const char *shown = state.committed ? ui->result :
                        (state.focused ? ui->edit : value);
    return ui_input_draw(ui, x, y, width, height, &state, shown);
}

int ui_input_text(uint32_t handle, float x, float y, float width, float height,
                  const char *label, const char *value, uint32_t *out_committed)
{
    UiContext *ui = NULL;
    if (!label || !value || !out_committed)
        return EINVAL;
    *out_committed = 0u;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    return ui_input_text_at(ui, x, y, y, width, height, label, value, out_committed);
}

int ui_input_text_byte(uint32_t handle, uint32_t index, uint32_t *out_byte)
{
    UiContext *ui = NULL;
    if (!out_byte)
        return EINVAL;
    *out_byte = 0u;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (index < ui->result_length)
        *out_byte = (unsigned char)ui->result[index];
    return 0;
}

static int ui_input_f32_impl(UiContext *ui, float x, float y, float id_y, float width,
                             float height, const char *label, float value, float *out_value)
{
    char text[UI_INPUT_LENGTH];
    (void)snprintf(text, sizeof(text), "%.6g", (double)value);
    UiInputState state;
    ui_input_interact(ui, x, y, id_y, width, height, label, text, 1, &state);
    if (state.committed) {
        char *end = NULL;
        float parsed = strtof(ui->result, &end);
        if (end != ui->result && *end == '\0' && isfinite(parsed))
            *out_value = parsed;
        (void)snprintf(text, sizeof(text), "%.6g", (double)*out_value);
    }
    const char *shown = state.focused ? ui->edit : text;
    return ui_input_draw(ui, x, y, width, height, &state, shown);
}

int ui_input_f32(uint32_t handle, float x, float y, float width, float height,
                 const char *label, float value, float *out_value)
{
    UiContext *ui = NULL;
    if (!label || !out_value || !isfinite(value))
        return EINVAL;
    *out_value = value;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    return ui_input_f32_impl(ui, x, y, y, width, height, label, value, out_value);
}

int ui_layout_input_f32(uint32_t handle, float width, float height, const char *label,
                        float value, float *out_value)
{
    UiContext *ui = NULL;
    if (!label || !out_value || !isfinite(value))
        return EINVAL;
    *out_value = value;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    float x = 0.0f;
    float y = 0.0f;
    float anchor_y = 0.0f;
    code = ui_layout_place(ui, width, height, &x, &y, &width, &anchor_y);
    if (!code)
        code = ui_input_f32_impl(ui, x, y, anchor_y, width, height, label, value, out_value);
    return code;
}

static int ui_dropdown_impl(UiContext *ui, float x, float y, float id_y, float width,
                            float height, const char *label, const char *items,
                            uint32_t selected, uint32_t *out_selected)
{
    uint32_t id = ui_widget_id(label, x, id_y);
    uint32_t count = ui_item_count(items);
    int hovered = ui_hovered(ui, x, y, width, height);
    int pressed = ui_pressed(ui);
    int header_pressed = hovered && pressed;
    if (hovered)
        ui->hovered_id = id;
    if (header_pressed)
        ui->open_id = ui->open_id == id ? 0u : id;
    *out_selected = selected;
    int open = ui->open_id == id && count > 0u;
    if (open && pressed && !header_pressed) {
        BendUiRect list = { x, y + height, width, (float)count * height };
        int in_list = ui_point_in_rect(ui->mouse_x, ui->mouse_y, list);
        for (uint32_t i = 0u; i < count && in_list; ++i) {
            BendUiRect row = { x, y + height * (float)(i + 1u), width, height };
            if (ui_point_in_rect(ui->mouse_x, ui->mouse_y, row)) {
                *out_selected = i;
                break;
            }
        }
        ui->open_id = 0u;
        open = 0;
    }

    char header[sizeof(((BendUiCommand *)0)->text)];
    char item[sizeof(((BendUiCommand *)0)->text)];
    if (*out_selected < count) {
        ui_item_copy(items, *out_selected, item, sizeof(item));
        (void)snprintf(header, sizeof(header), "%.40s: %.48s", label, item);
    } else {
        (void)snprintf(header, sizeof(header), "%.80s", label);
    }
    uint32_t color = open ? ui->theme.surface_active :
                     (hovered ? ui->theme.surface_hover : ui->theme.surface);
    int code = ui_add_rect(ui, x, y, width, height, color);
    if (!code)
        code = ui_add_outline(ui, x, y, width, height, 1.0f, ui->theme.border);
    if (!code)
        code = ui_emit_text(ui, x + 10.0f, y + (height - 16.0f) * 0.5f, header, ui->theme.text);
    if (code || !open)
        return code;

    /* Rendered in the overlay pass so later widgets cannot draw over the list. */
    float list_y = y + height;
    float list_height = (float)count * height;
    ui->overlay_block_next = (BendUiRect){ x, list_y, width, list_height };
    ui->deferred = 1u;
    code = ui_add_rect(ui, x, list_y, width, list_height, ui->theme.panel_bg);
    if (!code)
        code = ui_add_outline(ui, x, list_y, width, list_height, 1.0f, ui->theme.border);
    for (uint32_t i = 0u; i < count && !code; ++i) {
        float item_y = list_y + (float)i * height;
        int item_hovered = ui_point_in_rect(ui->mouse_x, ui->mouse_y,
                                            (BendUiRect){ x, item_y, width, height });
        uint32_t item_color = i == *out_selected ? ui->theme.surface_active :
                              (item_hovered ? ui->theme.surface_hover : ui->theme.panel_bg);
        ui_item_copy(items, i, item, sizeof(item));
        code = ui_add_rect(ui, x, item_y, width, height, item_color);
        if (!code)
            code = ui_emit_text(ui, x + 10.0f, item_y + (height - 16.0f) * 0.5f,
                                item, ui->theme.text);
    }
    ui->deferred = 0u;
    return code;
}

int ui_dropdown(uint32_t handle, float x, float y, float width, float height,
                const char *label, const char *items, uint32_t selected,
                uint32_t *out_selected)
{
    UiContext *ui = NULL;
    if (!label || !items || !out_selected)
        return EINVAL;
    *out_selected = selected;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    return ui_dropdown_impl(ui, x, y, y, width, height, label, items, selected, out_selected);
}

int ui_layout_dropdown(uint32_t handle, float width, float height, const char *label,
                       const char *items, uint32_t selected, uint32_t *out_selected)
{
    UiContext *ui = NULL;
    if (!label || !items || !out_selected)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    float x = 0.0f;
    float y = 0.0f;
    float anchor_y = 0.0f;
    code = ui_layout_place(ui, width, height, &x, &y, &width, &anchor_y);
    if (!code)
        code = ui_dropdown_impl(ui, x, y, anchor_y, width, height, label, items,
                                selected, out_selected);
    return code;
}

int ui_layout_text(uint32_t handle, float width, float height, const char *value,
                   uint32_t rgba)
{
    UiContext *ui = NULL;
    if (!value)
        return EINVAL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    float x = 0.0f;
    float y = 0.0f;
    float anchor_y = 0.0f;
    code = ui_layout_place(ui, width, height, &x, &y, &width, &anchor_y);
    if (!code)
        code = ui_emit_text(ui, x, y + (height - 16.0f) * 0.5f, value, rgba);
    return code;
}

int ui_layout_tab(uint32_t handle, float width, float height, const char *label,
                  uint32_t active, uint32_t *out_clicked)
{
    UiContext *ui = NULL;
    if (!label || !out_clicked)
        return EINVAL;
    *out_clicked = 0u;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    float x = 0.0f;
    float y = 0.0f;
    float anchor_y = 0.0f;
    code = ui_layout_place(ui, width, height, &x, &y, &width, &anchor_y);
    if (!code)
        code = ui_tab(handle, x, y, width, height, label, active, out_clicked);
    return code;
}

int ui_layout_input_text(uint32_t handle, float width, float height, const char *label,
                         const char *value, uint32_t *out_committed)
{
    UiContext *ui = NULL;
    if (!label || !value || !out_committed)
        return EINVAL;
    *out_committed = 0u;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    float x = 0.0f;
    float y = 0.0f;
    float anchor_y = 0.0f;
    code = ui_layout_place(ui, width, height, &x, &y, &width, &anchor_y);
    if (!code)
        code = ui_input_text_at(ui, x, y, anchor_y, width, height, label, value,
                                out_committed);
    return code;
}

/* Byte `index` of the focused field's unsubmitted text; 0 when no field has focus. */
int ui_input_text_draft_byte(uint32_t handle, uint32_t index, uint32_t *out_byte)
{
    UiContext *ui = NULL;
    if (!out_byte)
        return EINVAL;
    *out_byte = 0u;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (ui->focus_id != 0u && index < ui->edit_length)
        *out_byte = (unsigned char)ui->edit[index];
    return 0;
}

int ui_end(uint32_t handle)
{
    UiContext *ui = NULL;
    int code = ui_lookup(handle, &ui);
    if (code)
        return code;
    if (ui->focus_id != 0u && ui->focus_touched == 0u && ui_released(ui))
        ui->focus_id = 0u;
    (void)ui_flush_overlay(ui);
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
    bend_ui_font_unload(&ui->font);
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
        code = ui_emit_text_scaled(ui, x, y + (float)i * 20.0f,
                                   ui->logs[index],
                                   ui_text_style_scale(ui, BEND_UI_TEXT_CODE),
                                   ui->theme.text);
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
    return ui_emit_text_scaled(ui, x, y, line,
                               ui_text_style_scale(ui, BEND_UI_TEXT_CODE), rgba);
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
        code = ui_emit_text_scaled(ui, x, y + (float)row * 20.0f, line,
                                   ui_text_style_scale(ui, BEND_UI_TEXT_CODE), rgba);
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

    code = ui_emit_text_scaled(ui, x, y, "INSPECTOR",
                               ui_text_style_scale(ui, BEND_UI_TEXT_HEADING),
                               ui->theme.text);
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
#ifndef CID____src_ui_row_begin
#define CID____src_ui_row_begin UINT32_MAX
#endif
#ifndef CID____src_ui_row_end
#define CID____src_ui_row_end UINT32_MAX
#endif
#ifndef CID____src_ui_same_line
#define CID____src_ui_same_line UINT32_MAX
#endif
#ifndef CID____src_ui_input_text
#define CID____src_ui_input_text UINT32_MAX
#endif
#ifndef CID____src_ui_input_text_byte
#define CID____src_ui_input_text_byte UINT32_MAX
#endif
#ifndef CID____src_ui_input_f32
#define CID____src_ui_input_f32 UINT32_MAX
#endif
#ifndef CID____src_ui_layout_input_f32
#define CID____src_ui_layout_input_f32 UINT32_MAX
#endif
#ifndef CID____src_ui_dropdown
#define CID____src_ui_dropdown UINT32_MAX
#endif
#ifndef CID____src_ui_layout_dropdown
#define CID____src_ui_layout_dropdown UINT32_MAX
#endif
#ifndef CID____src_ui_button
#define CID____src_ui_button UINT32_MAX
#endif
#ifndef CID____src_ui_checkbox
#define CID____src_ui_checkbox UINT32_MAX
#endif
#ifndef CID____src_ui_slider_f32
#define CID____src_ui_slider_f32 UINT32_MAX
#endif
#ifndef CID____src_ui_progress_bar
#define CID____src_ui_progress_bar UINT32_MAX
#endif
#ifndef CID____src_ui_tab
#define CID____src_ui_tab UINT32_MAX
#endif
#ifndef CID____src_ui_panel
#define CID____src_ui_panel UINT32_MAX
#endif
#ifndef CID____src_ui_text
#define CID____src_ui_text UINT32_MAX
#endif
#ifndef CID____src_ui_text_styled
#define CID____src_ui_text_styled UINT32_MAX
#endif
#ifndef CID____src_ui_measure_text_styled_width
#define CID____src_ui_measure_text_styled_width UINT32_MAX
#endif
#ifndef CID____src_ui_measure_text_styled_height
#define CID____src_ui_measure_text_styled_height UINT32_MAX
#endif
#ifndef CID____src_ui_viewport
#define CID____src_ui_viewport UINT32_MAX
#endif
#ifndef CID____src_ui_splitter
#define CID____src_ui_splitter UINT32_MAX
#endif
#ifndef CID____src_ui_inspector
#define CID____src_ui_inspector UINT32_MAX
#endif
#ifndef CID____src_ui_console
#define CID____src_ui_console UINT32_MAX
#endif
#ifndef CID____src_ui_init_with_gfx
#define CID____src_ui_init_with_gfx UINT32_MAX
#endif
#ifndef CID____src_ui_set_font
#define CID____src_ui_set_font UINT32_MAX
#endif
#ifndef CID____src_ui_measure_text_width
#define CID____src_ui_measure_text_width UINT32_MAX
#endif
#ifndef CID____src_ui_measure_text_height
#define CID____src_ui_measure_text_height UINT32_MAX
#endif
#ifndef CID____src_ui_wait_events
#define CID____src_ui_wait_events UINT32_MAX
#endif
#ifndef CID____src_ui_height
#define CID____src_ui_height UINT32_MAX
#endif
#ifndef CID____src_ui_layout_text
#define CID____src_ui_layout_text UINT32_MAX
#endif
#ifndef CID____src_ui_layout_tab
#define CID____src_ui_layout_tab UINT32_MAX
#endif
#ifndef CID____src_ui_layout_input_text
#define CID____src_ui_layout_input_text UINT32_MAX
#endif
#ifndef CID____src_ui_input_text_draft_byte
#define CID____src_ui_input_text_draft_byte UINT32_MAX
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

Term ui_set_font_run(Env env, Term *args, IoWork *work)
{
    char *path = ui_term_string(env, args[1]);
    int code = path ? ui_set_font((uint32_t)args[0], path, (uint32_t)args[2]) : EINVAL;
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_set_font_use(void)
{
    uint32_t id = CID(set_font);
    if (id != UINT32_MAX)
        io_eff(id, ui_set_font_run);
}

static Term ui_measure_text_component(Env env, Term *args, IoWork *work, int height)
{
    char *text = ui_term_string(env, args[1]);
    uint32_t width_value = 0u;
    uint32_t height_value = 0u;
    int code = text ? ui_measure_text((uint32_t)args[0], text,
                                      &width_value, &height_value) : EINVAL;
    return ui_result(env, work, (Term)(height ? height_value : width_value), code);
}

Term ui_measure_text_width_run(Env env, Term *args, IoWork *work)
{
    return ui_measure_text_component(env, args, work, 0);
}
static void __attribute__((constructor)) ui_measure_text_width_use(void)
{
    uint32_t id = CID(measure_text_width);
    if (id != UINT32_MAX)
        io_eff(id, ui_measure_text_width_run);
}

Term ui_measure_text_height_run(Env env, Term *args, IoWork *work)
{
    return ui_measure_text_component(env, args, work, 1);
}
static void __attribute__((constructor)) ui_measure_text_height_use(void)
{
    uint32_t id = CID(measure_text_height);
    if (id != UINT32_MAX)
        io_eff(id, ui_measure_text_height_run);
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

Term ui_splitter_run(Env env, Term *args, IoWork *work)
{
    float value = ui_term_f32(args[7]);
    int code = ui_splitter((uint32_t)args[0], (uint32_t)args[1],
                           ui_term_f32(args[2]), ui_term_f32(args[3]),
                           ui_term_f32(args[4]), ui_term_f32(args[5]),
                           (uint32_t)args[6], value, ui_term_f32(args[8]),
                           ui_term_f32(args[9]), &value);
    return ui_result(env, work, ui_f32_term(value), code);
}
static void __attribute__((constructor)) ui_splitter_use(void)
{
    uint32_t id = CID(splitter);
    if (id != UINT32_MAX)
        io_eff(id, ui_splitter_run);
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

Term ui_text_styled_run(Env env, Term *args, IoWork *work)
{
    char *value = ui_term_string(env, args[3]);
    int code = value ? ui_text_styled((uint32_t)args[0], ui_term_f32(args[1]),
                                      ui_term_f32(args[2]), value,
                                      (BendUiTextStyle)args[4], (uint32_t)args[5])
                     : ENOMEM;
    free(value);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_text_styled_use(void)
{
    uint32_t id = CID(text_styled);
    if (id != UINT32_MAX)
        io_eff(id, ui_text_styled_run);
}

static Term ui_measure_text_styled_component(Env env, Term *args, IoWork *work,
                                             int height)
{
    char *value = ui_term_string(env, args[1]);
    uint32_t width_value = 0u;
    uint32_t height_value = 0u;
    int code = value ? ui_measure_text_styled((uint32_t)args[0], value,
                                               (BendUiTextStyle)args[2],
                                               &width_value, &height_value)
                     : ENOMEM;
    free(value);
    return ui_result(env, work, (Term)(height ? height_value : width_value), code);
}
Term ui_measure_text_styled_width_run(Env env, Term *args, IoWork *work)
{
    return ui_measure_text_styled_component(env, args, work, 0);
}
static void __attribute__((constructor)) ui_measure_text_styled_width_use(void)
{
    uint32_t id = CID(measure_text_styled_width);
    if (id != UINT32_MAX)
        io_eff(id, ui_measure_text_styled_width_run);
}
Term ui_measure_text_styled_height_run(Env env, Term *args, IoWork *work)
{
    return ui_measure_text_styled_component(env, args, work, 1);
}
static void __attribute__((constructor)) ui_measure_text_styled_height_use(void)
{
    uint32_t id = CID(measure_text_styled_height);
    if (id != UINT32_MAX)
        io_eff(id, ui_measure_text_styled_height_run);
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

Term ui_row_begin_run(Env env, Term *args, IoWork *work)
{
    int code = ui_row_begin((uint32_t)args[0]);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_row_begin_use(void)
{
    uint32_t id = CID(row_begin);
    if (id != UINT32_MAX)
        io_eff(id, ui_row_begin_run);
}

Term ui_row_end_run(Env env, Term *args, IoWork *work)
{
    int code = ui_row_end((uint32_t)args[0]);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_row_end_use(void)
{
    uint32_t id = CID(row_end);
    if (id != UINT32_MAX)
        io_eff(id, ui_row_end_run);
}

Term ui_same_line_run(Env env, Term *args, IoWork *work)
{
    int code = ui_same_line((uint32_t)args[0]);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_same_line_use(void)
{
    uint32_t id = CID(same_line);
    if (id != UINT32_MAX)
        io_eff(id, ui_same_line_run);
}

Term ui_input_text_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[5]);
    if (!label)
        return ui_result(env, work, 0, ENOMEM);
    char *value = ui_term_string(env, args[6]);
    if (!value) {
        free(label);
        return ui_result(env, work, 0, ENOMEM);
    }
    uint32_t committed = 0u;
    int code = ui_input_text((uint32_t)args[0], ui_term_f32(args[1]),
                             ui_term_f32(args[2]), ui_term_f32(args[3]),
                             ui_term_f32(args[4]), label, value, &committed);
    free(label);
    free(value);
    return ui_result(env, work, (Term)committed, code);
}
static void __attribute__((constructor)) ui_input_text_use(void)
{
    uint32_t id = CID(input_text);
    if (id != UINT32_MAX)
        io_eff(id, ui_input_text_run);
}

Term ui_input_text_byte_run(Env env, Term *args, IoWork *work)
{
    uint32_t byte = 0u;
    int code = ui_input_text_byte((uint32_t)args[0], (uint32_t)args[1], &byte);
    return ui_result(env, work, (Term)byte, code);
}
static void __attribute__((constructor)) ui_input_text_byte_use(void)
{
    uint32_t id = CID(input_text_byte);
    if (id != UINT32_MAX)
        io_eff(id, ui_input_text_byte_run);
}

Term ui_input_f32_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[5]);
    if (!label)
        return ui_result(env, work, ui_f32_term(0.0f), ENOMEM);
    float value = 0.0f;
    int code = ui_input_f32((uint32_t)args[0], ui_term_f32(args[1]),
                            ui_term_f32(args[2]), ui_term_f32(args[3]),
                            ui_term_f32(args[4]), label, ui_term_f32(args[6]),
                            &value);
    free(label);
    return ui_result(env, work, ui_f32_term(value), code);
}
static void __attribute__((constructor)) ui_input_f32_use(void)
{
    uint32_t id = CID(input_f32);
    if (id != UINT32_MAX)
        io_eff(id, ui_input_f32_run);
}

Term ui_layout_input_f32_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[3]);
    if (!label)
        return ui_result(env, work, ui_f32_term(0.0f), ENOMEM);
    float value = 0.0f;
    int code = ui_layout_input_f32((uint32_t)args[0], ui_term_f32(args[1]),
                                   ui_term_f32(args[2]), label,
                                   ui_term_f32(args[4]), &value);
    free(label);
    return ui_result(env, work, ui_f32_term(value), code);
}
static void __attribute__((constructor)) ui_layout_input_f32_use(void)
{
    uint32_t id = CID(layout_input_f32);
    if (id != UINT32_MAX)
        io_eff(id, ui_layout_input_f32_run);
}

Term ui_dropdown_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[5]);
    if (!label)
        return ui_result(env, work, 0, ENOMEM);
    char *items = ui_term_string(env, args[6]);
    if (!items) {
        free(label);
        return ui_result(env, work, 0, ENOMEM);
    }
    uint32_t selected = 0u;
    int code = ui_dropdown((uint32_t)args[0], ui_term_f32(args[1]),
                           ui_term_f32(args[2]), ui_term_f32(args[3]),
                           ui_term_f32(args[4]), label, items,
                           (uint32_t)args[7], &selected);
    free(label);
    free(items);
    return ui_result(env, work, (Term)selected, code);
}
static void __attribute__((constructor)) ui_dropdown_use(void)
{
    uint32_t id = CID(dropdown);
    if (id != UINT32_MAX)
        io_eff(id, ui_dropdown_run);
}

Term ui_layout_dropdown_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[3]);
    if (!label)
        return ui_result(env, work, 0, ENOMEM);
    char *items = ui_term_string(env, args[4]);
    if (!items) {
        free(label);
        return ui_result(env, work, 0, ENOMEM);
    }
    uint32_t selected = 0u;
    int code = ui_layout_dropdown((uint32_t)args[0], ui_term_f32(args[1]),
                                  ui_term_f32(args[2]), label, items,
                                  (uint32_t)args[5], &selected);
    free(label);
    free(items);
    return ui_result(env, work, (Term)selected, code);
}
static void __attribute__((constructor)) ui_layout_dropdown_use(void)
{
    uint32_t id = CID(layout_dropdown);
    if (id != UINT32_MAX)
        io_eff(id, ui_layout_dropdown_run);
}

Term ui_layout_text_run(Env env, Term *args, IoWork *work)
{
    char *value = ui_term_string(env, args[3]);
    if (!value)
        return ui_result(env, work, term_pak(CID(Unit), 0u), ENOMEM);
    int code = ui_layout_text((uint32_t)args[0], ui_term_f32(args[1]),
                              ui_term_f32(args[2]), value, (uint32_t)args[4]);
    free(value);
    return ui_result(env, work, term_pak(CID(Unit), 0u), code);
}
static void __attribute__((constructor)) ui_layout_text_use(void)
{
    uint32_t id = CID(layout_text);
    if (id != UINT32_MAX)
        io_eff(id, ui_layout_text_run);
}

Term ui_layout_tab_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[3]);
    if (!label)
        return ui_result(env, work, 0, ENOMEM);
    uint32_t clicked = 0u;
    int code = ui_layout_tab((uint32_t)args[0], ui_term_f32(args[1]),
                             ui_term_f32(args[2]), label, (uint32_t)args[4],
                             &clicked);
    free(label);
    return ui_result(env, work, (Term)clicked, code);
}
static void __attribute__((constructor)) ui_layout_tab_use(void)
{
    uint32_t id = CID(layout_tab);
    if (id != UINT32_MAX)
        io_eff(id, ui_layout_tab_run);
}

Term ui_layout_input_text_run(Env env, Term *args, IoWork *work)
{
    char *label = ui_term_string(env, args[3]);
    if (!label)
        return ui_result(env, work, 0, ENOMEM);
    char *value = ui_term_string(env, args[4]);
    if (!value) {
        free(label);
        return ui_result(env, work, 0, ENOMEM);
    }
    uint32_t committed = 0u;
    int code = ui_layout_input_text((uint32_t)args[0], ui_term_f32(args[1]),
                                    ui_term_f32(args[2]), label, value, &committed);
    free(label);
    free(value);
    return ui_result(env, work, (Term)committed, code);
}
static void __attribute__((constructor)) ui_layout_input_text_use(void)
{
    uint32_t id = CID(layout_input_text);
    if (id != UINT32_MAX)
        io_eff(id, ui_layout_input_text_run);
}

Term ui_input_text_draft_byte_run(Env env, Term *args, IoWork *work)
{
    uint32_t byte = 0u;
    int code = ui_input_text_draft_byte((uint32_t)args[0], (uint32_t)args[1], &byte);
    return ui_result(env, work, (Term)byte, code);
}
static void __attribute__((constructor)) ui_input_text_draft_byte_use(void)
{
    uint32_t id = CID(input_text_draft_byte);
    if (id != UINT32_MAX)
        io_eff(id, ui_input_text_draft_byte_run);
}

#include "mem_handle.h"
#include "ui.h"
#include "ui_io_bridge.h"

#include <assert.h>
#include <errno.h>
#include <stdint.h>

typedef uintptr_t Term;
typedef void *Env;
typedef struct IoWork {
    int code;
    const char *text;
} IoWork;

static IoUiInput test_input;
static uint32_t test_draw_count;
static uint32_t test_wait_count;
static uint32_t test_gfx_init_count;

Term io_res(Env env, IoWork *work, Term value)
{
    (void)env;
    (void)work;
    return value;
}

Term term_pak(uint32_t cid, uint32_t value)
{
    return ((Term)cid << 32) | value;
}

void io_eff(uint32_t cid, Term (*run)(Env, Term *, IoWork *))
{
    (void)cid;
    (void)run;
}

char *io_cstr(Env env, Term value, uint64_t *out_length)
{
    (void)env;
    (void)value;
    if (out_length)
        *out_length = 0u;
    return NULL;
}

int io_glfw_ui_get_input(uint32_t window, IoUiInput *out_input)
{
    if (window != 1u || !out_input)
        return EINVAL;
    *out_input = test_input;
    return 0;
}

int io_glfw_ui_wait_events(uint32_t window)
{
    if (window != 1u)
        return EINVAL;
    ++test_wait_count;
    return 0;
}

int gfx_init(uint32_t window, uint32_t *out)
{
    if (window != 1u || !out)
        return EINVAL;
    ++test_gfx_init_count;
    *out = 2u;
    return 0;
}

int gfx_begin_frame(uint32_t gfx, float r, float g, float b, float a)
{
    (void)r;
    (void)g;
    (void)b;
    (void)a;
    if (gfx != 2u)
        return EINVAL;
    test_draw_count = 0u;
    return 0;
}

int gfx_draw_rect(uint32_t gfx, float x, float y, float w, float h, uint32_t rgba)
{
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)rgba;
    if (gfx != 2u)
        return EINVAL;
    ++test_draw_count;
    return 0;
}

int gfx_end_frame(uint32_t gfx)
{
    return gfx == 2u ? 0 : EINVAL;
}

int gfx_shutdown(uint32_t gfx)
{
    return gfx == 2u ? 0 : EINVAL;
}

int main(void)
{
    uint32_t ui = 0u;
    uint32_t clicked = 0u;
    uint32_t checked = 0u;
    float slider = 0.0f;
    uint32_t needs_redraw = 1u;

    test_input.width = 320u;
    test_input.height = 240u;
    test_input.mouse_x = 50.0f;
    test_input.mouse_y = 50.0f;
    assert(ui_init(1u, &ui) == 0);
    assert(ui_begin(ui) == 0);
    assert(ui_button(ui, 40.0f, 40.0f, 100.0f, 32.0f, "Click", &clicked) == 0);
    assert(clicked == 0u);
    assert(ui_end(ui) == 0);
    assert(test_draw_count > 0u);
    uint32_t previous_draw_count = test_draw_count;

    assert(ui_begin(ui) == 0);
    assert(ui_button(ui, 40.0f, 40.0f, 100.0f, 32.0f, "Click", &clicked) == 0);
    assert(ui_end(ui) == 0);
    assert(test_draw_count == previous_draw_count);
    assert(ui_needs_redraw(ui, &needs_redraw) == 0 && needs_redraw == 0u);

    test_input.mouse_x = 210.0f;
    test_input.mouse_pressed = 1u;
    test_input.mouse_released = 1u;
    assert(ui_begin(ui) == 0);
    assert(ui_button(ui, 200.0f, 40.0f, 100.0f, 32.0f, "Tap", &clicked) == 0);
    assert(clicked == 1u);
    assert(ui_end(ui) == 0);
    test_input.mouse_pressed = 0u;
    test_input.mouse_released = 0u;
    test_input.mouse_x = 50.0f;

    test_input.mouse_buttons = 1u;
    assert(ui_begin(ui) == 0);
    assert(ui_button(ui, 40.0f, 40.0f, 100.0f, 32.0f, "Click", &clicked) == 0);
    assert(clicked == 0u);
    assert(ui_end(ui) == 0);
    test_input.mouse_buttons = 0u;
    assert(ui_begin(ui) == 0);
    assert(ui_button(ui, 40.0f, 40.0f, 100.0f, 32.0f, "Click", &clicked) == 0);
    assert(clicked == 1u);
    assert(ui_end(ui) == 0);

    test_input.mouse_x = 60.0f;
    test_input.mouse_y = 100.0f;
    test_input.mouse_buttons = 1u;
    assert(ui_begin(ui) == 0);
    assert(ui_slider_f32(ui, 40.0f, 90.0f, 100.0f, 20.0f, 0.0f, 0.0f, 1.0f,
                         &slider) == 0);
    assert(slider > 0.19f && slider < 0.21f);
    assert(ui_progress_bar(ui, 40.0f, 120.0f, 100.0f, 12.0f, slider) == 0);
    assert(ui_end(ui) == 0);

    test_input.mouse_buttons = 0u;
    assert(ui_begin(ui) == 0);
    assert(ui_slider_f32(ui, 40.0f, 90.0f, 100.0f, 20.0f, slider, 0.0f, 1.0f,
                         &slider) == 0);
    assert(ui_end(ui) == 0);

    test_input.mouse_x = 50.0f;
    test_input.mouse_y = 150.0f;
    test_input.mouse_buttons = 1u;
    assert(ui_begin(ui) == 0);
    assert(ui_checkbox(ui, 40.0f, 140.0f, "Enable", 0u, &checked) == 0);
    assert(checked == 0u);
    assert(ui_end(ui) == 0);

    test_input.mouse_buttons = 0u;
    assert(ui_begin(ui) == 0);
    assert(ui_checkbox(ui, 40.0f, 140.0f, "Enable", 0u, &checked) == 0);
    assert(checked == 1u);
    assert(ui_end(ui) == 0);

    assert(ui_begin(ui) == 0);
    assert(ui_checkbox(ui, 40.0f, 140.0f, "Enable", checked, &checked) == 0);
    assert(ui_panel_begin(ui, 10.0f, 180.0f, 160.0f, 50.0f, 0x202020FFu) == 0);
    assert(ui_layout_button(ui, 100.0f, 24.0f, "Nested", &clicked) == 0);
    assert(ui_panel_end(ui) == 0);
    assert(ui_scissor_push(ui, 0.0f, 0.0f, 200.0f, 200.0f) == 0);
    assert(ui_line(ui, 0.0f, 0.0f, 10.0f, 10.0f, 0xFFFFFFFFu) == 0);
    assert(ui_glyph(ui, 10.0f, 10.0f, 'A', 0xFFFFFFFFu) == 0);
    assert(ui_scissor_pop(ui) == 0);
    assert(ui_end(ui) == 0);

    assert(ui_wait_events(ui) == 0 && test_wait_count == 1u);
    assert(ui_shutdown(ui) == 0);
    assert(ui_width(ui, &slider) == EINVAL);

    uint32_t external_ui = 0u;
    assert(ui_init_with_gfx(1u, 2u, &external_ui) == 0);
    assert(test_gfx_init_count == 1u);
    assert(ui_begin(external_ui) == 0);
    assert(ui_end(external_ui) == 0);
    assert(ui_shutdown(external_ui) == 0);
    return 0;
}

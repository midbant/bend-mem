#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <GLFW/glfw3.h>
#include <GL/gl.h>
#include "gfx_font8x8.h"
#include "io_glfw_bridge.h"

#ifndef UI_NO_BEND_FFI
#ifndef io_res
typedef uintptr_t Term;
typedef void *Env;
typedef struct IoWork { int code; const char *text; } IoWork;
extern Term io_res(Env, IoWork *, Term);
extern void io_eff(uint32_t, Term (*)(Env, Term *, IoWork *));
extern char *io_cstr(Env, Term, uint64_t *);
extern Term term_pak(uint32_t, uint32_t);


#endif

#ifndef CID
#define C_ID(x) 0
#define CID C_ID
#endif

#define UI_SLOT_BITS 8u
#define UI_SLOT_MASK 255u
#define UI_CAPACITY 16u

typedef struct UiState {
    GLFWwindow *window;
    uint32_t generation;
    int active;
    int mouse_down;
    int mouse_pressed;
    int orbit_drag;
    double orbit_last_x;
    double orbit_last_y;
    double scroll_delta;
    float orbit_yaw;
    float orbit_pitch;
    float orbit_distance;
    int framebuffer_width;
    int framebuffer_height;
    float scale_x;
    float scale_y;
    char log_lines[8][160];
    uint32_t log_head;
    uint32_t log_count;
} UiState;

static UiState ui_states[UI_CAPACITY];

static void ui_scroll_callback(GLFWwindow *window, double xoffset, double yoffset)
{
    (void)xoffset;
    for (uint32_t i = 0; i < UI_CAPACITY; ++i) {
        if (ui_states[i].active && ui_states[i].window == window)
            ui_states[i].scroll_delta += yoffset;
    }
}

static uint32_t ui_handle(uint32_t generation, uint32_t slot)
{
    return (generation << UI_SLOT_BITS) | (slot + 1u);
}

static UiState *ui_lookup(uint32_t handle)
{
    uint32_t slot_code = handle & UI_SLOT_MASK;
    uint32_t generation = handle >> UI_SLOT_BITS;
    if (!slot_code || slot_code > UI_CAPACITY || !generation)
        return NULL;
    UiState *ui = &ui_states[slot_code - 1u];
    if (!ui->active || ui->generation != generation)
        return NULL;
    return ui;
}

static Term ui_result(Env env, IoWork *work, Term value, int code)
{
    work->code = code;
    work->text = NULL;
    return io_res(env, work, value);
}

static float ui_bits_to_f32(Term value)
{
    uint32_t bits = (uint32_t)value;
    float result = 0.0f;
    memcpy(&result, &bits, sizeof(result));
    return result;
}

static uint32_t ui_color(uint32_t rgba)
{
    return rgba;
}

static void ui_fill(UiState *ui, float x, float y, float width, float height,
                    uint32_t rgba)
{
    if (!ui || width <= 0.0f || height <= 0.0f)
        return;
    int sx = (int)(x * ui->scale_x);
    int sy = ui->framebuffer_height - (int)((y + height) * ui->scale_y);
    int sw = (int)(width * ui->scale_x);
    int sh = (int)(height * ui->scale_y);
    if (sw < 1) sw = 1;
    if (sh < 1) sh = 1;
    glScissor(sx, sy, sw, sh);
    glClearColor((float)((rgba >> 24) & 255u) / 255.0f,
                 (float)((rgba >> 16) & 255u) / 255.0f,
                 (float)((rgba >> 8) & 255u) / 255.0f,
                 (float)(rgba & 255u) / 255.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

static void ui_draw_text(UiState *ui, float x, float y, const char *text,
                         uint32_t rgba, float scale)
{
    if (!ui || !text)
        return;
    float cursor_x = x;
    float cursor_y = y;
    for (size_t i = 0; text[i] != '\0'; ++i) {
        unsigned char ch = (unsigned char)text[i];
        if (ch == '\n') {
            cursor_x = x;
            cursor_y += 8.0f * scale;
            continue;
        }
        for (uint32_t row = 0; row < 8u; ++row) {
            uint8_t bits = gfx_font8x8_glyph_row(ch, row);
            uint32_t col = 0;
            while (col < 8u) {
                while (col < 8u && !(bits & (1u << (7u - col))))
                    ++col;
                uint32_t start = col;
                while (col < 8u && (bits & (1u << (7u - col))))
                    ++col;
                if (col > start)
                    ui_fill(ui, cursor_x + (float)start * scale,
                            cursor_y + (float)row * scale,
                            (float)(col - start) * scale, scale, rgba);
            }
        }
        cursor_x += 8.0f * scale;
    }
}

int ui_create(uint32_t window_handle, uint32_t *out_handle)
{
    GLFWwindow *window = NULL;
    if (!out_handle)
        return EINVAL;
    *out_handle = 0;
    int code = io_glfw_get_window(window_handle, &window);
    if (code || !window)
        return code ? code : EINVAL;
    for (uint32_t i = 0; i < UI_CAPACITY; ++i) {
        UiState *ui = &ui_states[i];
        if (!ui->active) {
            if (!ui->generation)
                ui->generation = 1u;
            ui->window = window;
            ui->mouse_down = 0;
            ui->orbit_drag = 0;
            ui->scroll_delta = 0.0;
            memset(ui->log_lines, 0, sizeof(ui->log_lines));
            ui->log_head = 0;
            ui->log_count = 0;
            ui->orbit_yaw = 35.0f;
            ui->orbit_pitch = 48.0f;
            ui->orbit_distance = 13.0f;
            ui->active = 1;
            glfwSetScrollCallback(window, ui_scroll_callback);
            *out_handle = ui_handle(ui->generation, i);
            return 0;
        }
    }
    return ENOSPC;
}

int ui_begin_frame(uint32_t handle)
{
    UiState *ui = ui_lookup(handle);
    if (!ui)
        return EINVAL;
    glfwMakeContextCurrent(ui->window);
    glfwPollEvents();
    int mouse_down = glfwGetMouseButton(ui->window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    ui->mouse_pressed = mouse_down && !ui->mouse_down;
    ui->mouse_down = mouse_down;
    glfwGetFramebufferSize(ui->window, &ui->framebuffer_width,
                           &ui->framebuffer_height);
    int window_width = 0;
    int window_height = 0;
    glfwGetWindowSize(ui->window, &window_width, &window_height);
    if (window_width <= 0 || window_height <= 0 ||
        ui->framebuffer_width <= 0 || ui->framebuffer_height <= 0)
        return EINVAL;
    ui->scale_x = (float)ui->framebuffer_width / (float)window_width;
    ui->scale_y = (float)ui->framebuffer_height / (float)window_height;
    glViewport(0, 0, ui->framebuffer_width, ui->framebuffer_height);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.055f, 0.067f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    return glGetError() == GL_NO_ERROR ? 0 : EIO;
}

int ui_panel(uint32_t handle, float x, float y, float width, float height,
             uint32_t rgba)
{
    UiState *ui = ui_lookup(handle);
    if (!ui)
        return EINVAL;
    ui_fill(ui, x, y, width, height, ui_color(rgba));
    return glGetError() == GL_NO_ERROR ? 0 : EIO;
}


int ui_viewport(uint32_t handle, float x, float y, float width, float height)
{
    UiState *ui = ui_lookup(handle);
    if (!ui || width <= 0.0f || height <= 0.0f)
        return EINVAL;

    int sx = (int)(x * ui->scale_x);
    int sy = ui->framebuffer_height - (int)((y + height) * ui->scale_y);
    int sw = (int)(width * ui->scale_x);
    int sh = (int)(height * ui->scale_y);
    if (sx < 0) { sw += sx; sx = 0; }
    if (sy < 0) { sh += sy; sy = 0; }
    if (sx + sw > ui->framebuffer_width) sw = ui->framebuffer_width - sx;
    if (sy + sh > ui->framebuffer_height) sh = ui->framebuffer_height - sy;
    if (sw <= 0 || sh <= 0)
        return 0;

    double mouse_x = 0.0;
    double mouse_y = 0.0;
    glfwGetCursorPos(ui->window, &mouse_x, &mouse_y);
    int down = glfwGetMouseButton(ui->window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    int inside = mouse_x >= x && mouse_x <= x + width &&
                 mouse_y >= y && mouse_y <= y + height;
    if (down && inside) {
        if (ui->orbit_drag) {
            ui->orbit_yaw += (float)(mouse_x - ui->orbit_last_x) * 0.45f;
            ui->orbit_pitch += (float)(mouse_y - ui->orbit_last_y) * 0.35f;
            if (ui->orbit_pitch < 8.0f) ui->orbit_pitch = 8.0f;
            if (ui->orbit_pitch > 85.0f) ui->orbit_pitch = 85.0f;
        }
        ui->orbit_drag = 1;
    } else if (!down) {
        ui->orbit_drag = 0;
    }
    ui->orbit_last_x = mouse_x;
    ui->orbit_last_y = mouse_y;

    ui->orbit_distance -= (float)ui->scroll_delta * 1.1f;
    if (ui->orbit_distance < 3.0f) ui->orbit_distance = 3.0f;
    if (ui->orbit_distance > 40.0f) ui->orbit_distance = 40.0f;
    ui->scroll_delta = 0.0;

    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glViewport(sx, sy, sw, sh);
    glEnable(GL_SCISSOR_TEST);
    glScissor(sx, sy, sw, sh);
    glClearColor(0.035f, 0.045f, 0.065f, 1.0f);
    glClearDepth(1.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);

    float aspect = (float)sw / (float)sh;
    float near_plane = 0.1f;
    float top = near_plane * 0.57735026919f;
    float right = top * aspect;
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glFrustum(-right, right, -top, top, near_plane, 100.0);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glTranslatef(0.0f, 0.0f, -ui->orbit_distance);
    glRotatef(ui->orbit_pitch, 1.0f, 0.0f, 0.0f);
    glRotatef(ui->orbit_yaw, 0.0f, 1.0f, 0.0f);
    glTranslatef(0.0f, -0.7f, 0.0f);

    glLineWidth(1.0f);
    glBegin(GL_LINES);
    for (int i = -10; i <= 10; ++i) {
        float v = (float)i;
        float shade = (i % 5 == 0) ? 0.30f : 0.16f;
        glColor3f(shade, shade + 0.025f, shade + 0.05f);
        glVertex3f(-10.0f, -1.0f, v);
        glVertex3f(10.0f, -1.0f, v);
        glVertex3f(v, -1.0f, -10.0f);
        glVertex3f(v, -1.0f, 10.0f);
    }
    glColor3f(0.85f, 0.25f, 0.22f);
    glVertex3f(0.0f, -1.0f, 0.0f);
    glVertex3f(2.5f, -1.0f, 0.0f);
    glColor3f(0.28f, 0.78f, 0.42f);
    glVertex3f(0.0f, -1.0f, 0.0f);
    glVertex3f(0.0f, 1.5f, 0.0f);
    glColor3f(0.28f, 0.52f, 0.95f);
    glVertex3f(0.0f, -1.0f, 0.0f);
    glVertex3f(0.0f, -1.0f, 2.5f);
    glEnd();

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
    glViewport(0, 0, ui->framebuffer_width, ui->framebuffer_height);
    return glGetError() == GL_NO_ERROR ? 0 : EIO;
}


int ui_log(uint32_t handle, const char *text)
{
    UiState *ui = ui_lookup(handle);
    if (!ui || !text)
        return EINVAL;
    char *line = ui->log_lines[ui->log_head];
    size_t i = 0;
    while (text[i] != '\0' && i < sizeof(ui->log_lines[0]) - 1u) {
        char ch = text[i];
        line[i] = (ch == '\n' || ch == '\r') ? ' ' : ch;
        ++i;
    }
    line[i] = '\0';
    ui->log_head = (ui->log_head + 1u) % 8u;
    if (ui->log_count < 8u)
        ui->log_count += 1u;
    return 0;
}

int ui_console(uint32_t handle, float x, float y, float width, float height)
{
    UiState *ui = ui_lookup(handle);
    if (!ui || width <= 0.0f || height <= 0.0f)
        return EINVAL;
    int sx = (int)(x * ui->scale_x);
    int sy = ui->framebuffer_height - (int)((y + height) * ui->scale_y);
    int sw = (int)(width * ui->scale_x);
    int sh = (int)(height * ui->scale_y);
    if (sx < 0) { sw += sx; sx = 0; }
    if (sy < 0) { sh += sy; sy = 0; }
    if (sx + sw > ui->framebuffer_width) sw = ui->framebuffer_width - sx;
    if (sy + sh > ui->framebuffer_height) sh = ui->framebuffer_height - sy;
    if (sw <= 0 || sh <= 0)
        return 0;
    glEnable(GL_SCISSOR_TEST);
    glScissor(sx, sy, sw, sh);
    uint32_t rows = (uint32_t)((height - 4.0f) / 18.0f);
    if (rows > 8u) rows = 8u;
    if (rows > ui->log_count) rows = ui->log_count;
    uint32_t first = (ui->log_head + 8u - rows) % 8u;
    for (uint32_t i = 0; i < rows; ++i) {
        uint32_t index = (first + i) % 8u;
        float line_y = y + 2.0f + (float)i * 18.0f;
        char visible[160];
        size_t max_chars = (size_t)(width / 12.0f);
        if (max_chars >= sizeof(visible))
            max_chars = sizeof(visible) - 1u;
        size_t copy_len = strlen(ui->log_lines[index]);
        if (copy_len > max_chars)
            copy_len = max_chars;
        memcpy(visible, ui->log_lines[index], copy_len);
        visible[copy_len] = '\0';
        ui_draw_text(ui, x, line_y, visible,
                     i + 1u == rows ? 0xD7E2F0FFu : 0x9EADC2FFu, 1.5f);
    }
    glDisable(GL_SCISSOR_TEST);
    return glGetError() == GL_NO_ERROR ? 0 : EIO;
}

int ui_text(uint32_t handle, float x, float y, const char *text, uint32_t rgba)
{
    UiState *ui = ui_lookup(handle);
    if (!ui || !text)
        return EINVAL;
    ui_draw_text(ui, x, y, text, rgba, 2.0f);
    return glGetError() == GL_NO_ERROR ? 0 : EIO;
}

int ui_button(uint32_t handle, float x, float y, float width, float height,
              const char *label, uint32_t *out_clicked)
{
    UiState *ui = ui_lookup(handle);
    if (!ui || !label || !out_clicked || width <= 0.0f || height <= 0.0f)
        return EINVAL;
    double mouse_x = 0.0;
    double mouse_y = 0.0;
    glfwGetCursorPos(ui->window, &mouse_x, &mouse_y);
    int hovered = mouse_x >= x && mouse_x <= x + width &&
                  mouse_y >= y && mouse_y <= y + height;
    *out_clicked = (uint32_t)(ui->mouse_pressed && hovered);
    uint32_t color = hovered ? 0x477FDFFFu : 0x315FAFFFu;
    ui_fill(ui, x, y, width, height, color);
    ui_fill(ui, x, y, width, 2.0f, 0x72A5EFFFu);
    size_t label_size = strlen(label);
    float text_width = (float)label_size * 16.0f;
    float text_x = x + (width - text_width) * 0.5f;
    float text_y = y + (height - 16.0f) * 0.5f;
    ui_draw_text(ui, text_x, text_y, label, 0xFFFFFFFFu, 2.0f);
    return glGetError() == GL_NO_ERROR ? 0 : EIO;
}

int ui_end_frame(uint32_t handle)
{
    UiState *ui = ui_lookup(handle);
    if (!ui)
        return EINVAL;
    glDisable(GL_SCISSOR_TEST);
    glfwSwapBuffers(ui->window);
    return 0;
}

int ui_should_close(uint32_t handle)
{
    UiState *ui = ui_lookup(handle);
    return !ui || glfwWindowShouldClose(ui->window);
}

int ui_destroy(uint32_t handle)
{
    UiState *ui = ui_lookup(handle);
    if (!ui)
        return EINVAL;
    glfwSetScrollCallback(ui->window, NULL);
    ui->active = 0;
    ui->window = NULL;
    ui->mouse_down = 0;
    if (ui->generation < (UINT32_MAX >> UI_SLOT_BITS))
        ui->generation += 1u;
    return 0;
}

Term ui_init_run(Env env, Term *args, IoWork *work)
{
    uint32_t handle = 0;
    int code = ui_create((uint32_t)args[0], &handle);
    return ui_result(env, work, (Term)handle, code);
}
static void __attribute__((constructor)) ui_init_use(void)
{
    io_eff(CID(init), ui_init_run);
}

Term ui_begin_run(Env env, Term *args, IoWork *work)
{
    int code = ui_begin_frame((uint32_t)args[0]);
    return ui_result(env, work, term_pak(CID(Unit), 0), code);
}
static void __attribute__((constructor)) ui_begin_use(void)
{
    io_eff(CID(begin), ui_begin_run);
}

Term ui_panel_run(Env env, Term *args, IoWork *work)
{
    int code = ui_panel((uint32_t)args[0], ui_bits_to_f32(args[1]),
                        ui_bits_to_f32(args[2]), ui_bits_to_f32(args[3]),
                        ui_bits_to_f32(args[4]), (uint32_t)args[5]);
    return ui_result(env, work, term_pak(CID(Unit), 0), code);
}
static void __attribute__((constructor)) ui_panel_use(void)
{
    io_eff(CID(panel), ui_panel_run);
}


Term ui_viewport_run(Env env, Term *args, IoWork *work)
{
    int code = ui_viewport((uint32_t)args[0], ui_bits_to_f32(args[1]),
                           ui_bits_to_f32(args[2]), ui_bits_to_f32(args[3]),
                           ui_bits_to_f32(args[4]));
    return ui_result(env, work, term_pak(CID(Unit), 0), code);
}
static void __attribute__((constructor)) ui_viewport_use(void)
{
    io_eff(CID(viewport), ui_viewport_run);
}

Term ui_text_run(Env env, Term *args, IoWork *work)
{
    uint64_t length = 0;
    char *text = io_cstr(env, args[3], &length);
    if (!text)
        return ui_result(env, work, 0, ENOMEM);
    int code = ui_text((uint32_t)args[0], ui_bits_to_f32(args[1]),
                       ui_bits_to_f32(args[2]), text, (uint32_t)args[4]);
    free(text);
    return ui_result(env, work, term_pak(CID(Unit), 0), code);
}
static void __attribute__((constructor)) ui_text_use(void)
{
    io_eff(CID(text), ui_text_run);
}

Term ui_button_run(Env env, Term *args, IoWork *work)
{
    uint64_t length = 0;
    char *label = io_cstr(env, args[5], &length);
    if (!label)
        return ui_result(env, work, 0, ENOMEM);
    uint32_t clicked = 0;
    int code = ui_button((uint32_t)args[0], ui_bits_to_f32(args[1]),
                         ui_bits_to_f32(args[2]), ui_bits_to_f32(args[3]),
                         ui_bits_to_f32(args[4]), label, &clicked);
    free(label);
    return ui_result(env, work, (Term)clicked, code);
}
static void __attribute__((constructor)) ui_button_use(void)
{
    io_eff(CID(button), ui_button_run);
}

Term ui_end_run(Env env, Term *args, IoWork *work)
{
    int code = ui_end_frame((uint32_t)args[0]);
    return ui_result(env, work, term_pak(CID(Unit), 0), code);
}
static void __attribute__((constructor)) ui_end_use(void)
{
    io_eff(CID(end), ui_end_run);
}

Term ui_should_close_run(Env env, Term *args, IoWork *work)
{
    return ui_result(env, work, (Term)(ui_should_close((uint32_t)args[0]) != 0), 0);
}
static void __attribute__((constructor)) ui_should_close_use(void)
{
    io_eff(CID(should_close), ui_should_close_run);
}

Term ui_shutdown_run(Env env, Term *args, IoWork *work)
{
    int code = ui_destroy((uint32_t)args[0]);
    return ui_result(env, work, term_pak(CID(Unit), 0), code);
}
static void __attribute__((constructor)) ui_shutdown_use(void)
{
    io_eff(CID(shutdown), ui_shutdown_run);
}

Term ui_log_run(Env env, Term *args, IoWork *work)
{
    uint64_t length = 0;
    char *message = io_cstr(env, args[1], &length);
    if (!message)
        return ui_result(env, work, 0, ENOMEM);
    int code = ui_log((uint32_t)args[0], message);
    free(message);
    return ui_result(env, work, term_pak(CID(Unit), 0), code);
}
static void __attribute__((constructor)) ui_log_use(void)
{
    io_eff(CID(log), ui_log_run);
}

Term ui_console_run(Env env, Term *args, IoWork *work)
{
    int code = ui_console((uint32_t)args[0], ui_bits_to_f32(args[1]),
                          ui_bits_to_f32(args[2]), ui_bits_to_f32(args[3]),
                          ui_bits_to_f32(args[4]));
    return ui_result(env, work, term_pak(CID(Unit), 0), code);
}
static void __attribute__((constructor)) ui_console_use(void)
{
    io_eff(CID(console), ui_console_run);
}

Term ui_width_run(Env env, Term *args, IoWork *work)
{
    UiState *ui = ui_lookup((uint32_t)args[0]);
    if (!ui)
        return ui_result(env, work, 0, EINVAL);
    int width = 0;
    int height = 0;
    glfwGetWindowSize(ui->window, &width, &height);
    float value = (float)width;
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    return ui_result(env, work, (Term)bits, 0);
}
static void __attribute__((constructor)) ui_width_use(void)
{
    io_eff(CID(width), ui_width_run);
}

Term ui_height_run(Env env, Term *args, IoWork *work)
{
    UiState *ui = ui_lookup((uint32_t)args[0]);
    if (!ui)
        return ui_result(env, work, 0, EINVAL);
    int width = 0;
    int height = 0;
    glfwGetWindowSize(ui->window, &width, &height);
    float value = (float)height;
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    return ui_result(env, work, (Term)bits, 0);
}
static void __attribute__((constructor)) ui_height_use(void)
{
    io_eff(CID(height), ui_height_run);
}

#endif

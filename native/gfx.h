#ifndef BEND_GFX_H
#define BEND_GFX_H
#include <stdint.h>
int gfx_init(uint32_t window, uint32_t *out);
int gfx_begin_frame(uint32_t gfx, float r, float g, float b, float a);
int gfx_create_shader(uint32_t gfx, const char *vs, const char *fs, uint32_t *out);
int gfx_bind_instance_buffer(uint32_t gfx, uint32_t buffer, uint32_t stride, uint32_t *out);
int gfx_draw_instanced(uint32_t gfx, uint32_t shader, uint32_t buffer, uint32_t count);
int gfx_end_frame(uint32_t gfx);
int gfx_shutdown(uint32_t gfx);
int gfx_create_compute_pipeline(uint32_t gfx, const char *spirv_path, uint32_t *out);
int gfx_bind_compute_buffer(uint32_t gfx, uint32_t pipeline, uint32_t binding, uint32_t buffer);
int gfx_dispatch_compute(uint32_t gfx, uint32_t pipeline, uint32_t gx, uint32_t gy, uint32_t gz);
int gfx_sync_compute_buffer(uint32_t gfx, uint32_t buffer, uint32_t to_host);
int gfx_draw_rect(uint32_t gfx, float x, float y, float w, float h, uint32_t rgba);
int gfx_draw_text(uint32_t gfx, float x, float y, const char *text, uint32_t rgba);
int gfx_draw_graph(uint32_t gfx, float x, float y, float w, float h, const float *samples, uint32_t count);
int gfx_create_points_pipeline(uint32_t gfx, const char *vertex_path, const char *fragment_path, uint32_t *out);
int gfx_set_orbit_camera(uint32_t gfx, float yaw, float pitch, float distance);
int gfx_set_free_camera(uint32_t gfx, float x, float y, float z, float yaw, float pitch);
int gfx_draw_points(uint32_t gfx, uint32_t pipeline, uint32_t buffer, uint32_t count);
#endif

#include "camera3d.h"

#include <math.h>

#define CAMERA3D_PITCH_LIMIT 1.55334306f /* ~89 degrees, keeps look-at away from the up vector */

static float clamp_pitch(float pitch)
{
    if (pitch > CAMERA3D_PITCH_LIMIT) return CAMERA3D_PITCH_LIMIT;
    if (pitch < -CAMERA3D_PITCH_LIMIT) return -CAMERA3D_PITCH_LIMIT;
    return pitch;
}

static void direction(float yaw, float pitch, float out[3])
{
    float cp = cosf(pitch);
    out[0] = cp * sinf(yaw);
    out[1] = sinf(pitch);
    out[2] = cp * cosf(yaw);
}

static void normalize3(float v[3])
{
    float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (len > 0.0f) {
        v[0] /= len;
        v[1] /= len;
        v[2] /= len;
    }
}

static void cross3(const float a[3], const float b[3], float out[3])
{
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

static float dot3(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

void camera3d_perspective(float fov_y_rad, float aspect, float near_z, float far_z, float out[16])
{
    float f = 1.0f / tanf(fov_y_rad * 0.5f);
    for (int i = 0; i < 16; ++i) out[i] = 0.0f;
    out[0] = f / aspect;
    out[5] = -f; /* Vulkan NDC has Y pointing down */
    out[10] = far_z / (near_z - far_z);
    out[11] = -1.0f;
    out[14] = (near_z * far_z) / (near_z - far_z);
}

void camera3d_look_at(const float eye[3], const float target[3], const float up[3], float out[16])
{
    float f[3] = { target[0] - eye[0], target[1] - eye[1], target[2] - eye[2] };
    normalize3(f);
    float s[3];
    cross3(f, up, s);
    normalize3(s);
    float u[3];
    cross3(s, f, u);
    out[0] = s[0];  out[4] = s[1];  out[8] = s[2];   out[12] = -dot3(s, eye);
    out[1] = u[0];  out[5] = u[1];  out[9] = u[2];   out[13] = -dot3(u, eye);
    out[2] = -f[0]; out[6] = -f[1]; out[10] = -f[2]; out[14] = dot3(f, eye);
    out[3] = 0.0f;  out[7] = 0.0f;  out[11] = 0.0f;  out[15] = 1.0f;
}

void camera3d_multiply(const float a[16], const float b[16], float out[16])
{
    float r[16];
    for (int col = 0; col < 4; ++col) {
        for (int row = 0; row < 4; ++row) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) sum += a[k * 4 + row] * b[col * 4 + k];
            r[col * 4 + row] = sum;
        }
    }
    for (int i = 0; i < 16; ++i) out[i] = r[i];
}

void camera3d_orbit_view_proj(float yaw, float pitch, float distance, float aspect,
                              float fov_y_rad, float out[16])
{
    float dir[3];
    direction(yaw, clamp_pitch(pitch), dir);
    const float target[3] = { 0.0f, 0.0f, 0.0f };
    const float up[3] = { 0.0f, 1.0f, 0.0f };
    float eye[3] = { dir[0] * distance, dir[1] * distance, dir[2] * distance };
    float view[16], proj[16];
    camera3d_look_at(eye, target, up, view);
    camera3d_perspective(fov_y_rad, aspect, 0.05f, 100.0f, proj);
    camera3d_multiply(proj, view, out);
}

void camera3d_free_view_proj(const float position[3], float yaw, float pitch,
                             float aspect, float fov_y_rad, float out[16])
{
    float dir[3];
    pitch = clamp_pitch(pitch);
    direction(yaw, pitch, dir);
    float target[3] = { position[0] + dir[0], position[1] + dir[1], position[2] + dir[2] };
    const float up[3] = { 0.0f, 1.0f, 0.0f };
    float view[16], proj[16];
    camera3d_look_at(position, target, up, view);
    camera3d_perspective(fov_y_rad, aspect, 0.05f, 100.0f, proj);
    camera3d_multiply(proj, view, out);
}

#ifndef BEND_CAMERA3D_H
#define BEND_CAMERA3D_H

#include <stdint.h>

/*
 * Column-major 4x4 matrices (GLSL layout). Projection targets Vulkan clip space:
 * depth in [0, 1] and Y pointing down in NDC.
 */

void camera3d_perspective(float fov_y_rad, float aspect, float near_z, float far_z, float out[16]);
void camera3d_look_at(const float eye[3], const float target[3], const float up[3], float out[16]);
void camera3d_multiply(const float a[16], const float b[16], float out[16]);

/* Orbit camera around the origin: yaw/pitch in radians, distance in world units. */
void camera3d_orbit_view_proj(float yaw, float pitch, float distance, float aspect,
                              float fov_y_rad, float out[16]);

/* Free camera: eye position plus yaw/pitch of the look direction. */
void camera3d_free_view_proj(const float position[3], float yaw, float pitch,
                             float aspect, float fov_y_rad, float out[16]);

#endif

#version 450
/*
 * Vertex pulling for the 1M uvec2 particle buffer (8 bytes per particle, POINT_LIST).
 * The bit layout mirrors native/particle_codec.h; keep both in sync.
 * gl_VertexIndex is the particle index, so no vertex input state is needed.
 */
layout(std430, set = 0, binding = 0) readonly buffer ParticleWords {
    uvec2 words[];
};

layout(push_constant) uniform PushConstants {
    mat4 view_proj;
    float point_size;
    float pad0;
    float pad1;
    float pad2;
} pc;

layout(location = 0) out vec4 particle_color;

void main() {
    uvec2 w = words[gl_VertexIndex];
    vec3 p;
    p.x = float(w.x & 0xFFFFu) / 65535.0 * 2.0 - 1.0;
    p.y = float(w.x >> 16) / 65535.0 * 2.0 - 1.0;
    p.z = float(w.y & 0xFFu) / 255.0 * 2.0 - 1.0;
    float phase = float(w.y >> 26) / 63.0;
    gl_Position = pc.view_proj * vec4(p, 1.0);
    gl_PointSize = pc.point_size;
    particle_color = vec4(0.25 + 0.75 * phase, 0.55, 1.0 - 0.6 * phase, 1.0);
}

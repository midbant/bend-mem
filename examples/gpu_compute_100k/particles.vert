#version 450
layout(location = 0) in vec4 instance_data;
layout(location = 0) out vec4 particle_color;

void main() {
    const vec2 vertices[3] = vec2[3](
        vec2(-0.7, -0.6),
        vec2(0.7, -0.6),
        vec2(0.0, 0.8)
    );
    float gx = float(gl_InstanceIndex % 400) * 0.0048 - 0.96;
    float gy = float(gl_InstanceIndex / 400) * 0.0075 - 0.94;
    vec2 position = vertices[gl_VertexIndex] * 0.0017 + instance_data.xy + vec2(gx, gy);
    gl_Position = vec4(position, 0.0, 1.0);
    particle_color = vec4(instance_data.w, 0.45, 1.0 - instance_data.w, 1.0);
}

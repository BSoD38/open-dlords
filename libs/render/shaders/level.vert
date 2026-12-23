#version 450

layout(push_constant) uniform Frame {
    mat4 to_clip;
} frame;

layout(location = 0) in vec3 position;
layout(location = 1) in vec2 texture_coordinates;

layout(location = 0) out vec2 out_coordinates;

void main() {
    gl_Position = frame.to_clip * vec4(position, 1.0);
    out_coordinates = texture_coordinates;
}

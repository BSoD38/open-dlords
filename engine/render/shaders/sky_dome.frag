#version 450

layout(push_constant) uniform Frame {
    mat4 view_projection;
    vec4 viewer;
    vec4 light;
    vec4 colour;
} frame;

layout(set = 0, binding = 0) uniform sampler2D image;

layout(location = 0) in vec2 coordinates;
layout(location = 1) in vec3 position;
layout(location = 2) in vec3 normal;

layout(location = 0) out vec4 colour;

void main() {
    // The main light of docs/systems/model-drawing.md#lighting-formulas, alone and without an ambient term.
    vec3 to_light = frame.light.xyz - position;
    float distance_to_light = length(to_light);
    vec3 incoming = frame.colour.rgb * (max(frame.light.w - distance_to_light, 0.0) / frame.light.w);
    float n_dot_l = distance_to_light > 0.0 ? max(dot(normalize(normal), to_light / distance_to_light), 0.0) : 0.0;
    colour = vec4(texture(image, coordinates).rgb * min(incoming, vec3(1.0)) * min(n_dot_l, 1.0), frame.colour.a);
}

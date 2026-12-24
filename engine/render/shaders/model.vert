#version 450

layout(set = 0, binding = 0) uniform Frame {
    mat4 to_clip;
    mat4 to_world;
    vec4 eye;
    vec4 fog_colour; // a: 0 without fog
    vec4 fog;        // where it starts and ends, from the eye
} frame;

layout(push_constant) uniform Batch {
    mat4 placement;
    vec2 scroll;
    float alpha_reference;
    float lit;
    float keeps_alpha;
    uint lighting;
    uint first_skin_matrix;
} batch;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 texture_coordinates;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) out vec3 out_position;
layout(location = 2) out vec3 out_outward;

void main() {
    vec4 placed = batch.placement * vec4(position, 1.0);
    gl_Position = frame.to_clip * placed;
    out_coordinates = texture_coordinates + batch.scroll;
    out_position = (frame.to_world * placed).xyz;
    out_outward = mat3(frame.to_world) * (mat3(batch.placement) * normal);
}

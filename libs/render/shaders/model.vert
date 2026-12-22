#version 450

layout(set = 0, binding = 0) uniform Frame {
    mat4 to_clip;
    mat4 to_world;
    vec4 light_direction; // towards the light, in the world
    vec4 light_colour;
    vec4 ambient;
} frame;

layout(push_constant) uniform Batch {
    mat4 placement;
    vec2 scroll;
    float alpha_reference;
    float lit;
    float keeps_alpha;
} batch;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 texture_coordinates;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) out vec3 out_light;

void main() {
    gl_Position = frame.to_clip * (batch.placement * vec4(position, 1.0));
    out_coordinates = texture_coordinates + batch.scroll;
    out_light = vec3(1.0);
    if (batch.lit != 0.0) {
        vec3 outward = mat3(frame.to_world) * (mat3(batch.placement) * normal);
        float size = length(outward);
        float facing = size > 0.0 ? max(dot(outward / size, frame.light_direction.xyz), 0.0) : 0.0;
        out_light = min(frame.ambient.rgb + frame.light_colour.rgb * facing, vec3(1.0));
    }
}

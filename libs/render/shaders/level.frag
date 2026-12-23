#version 450

layout(push_constant) uniform Frame {
    mat4 to_clip;
    vec2 lightmap_texel;
    float lightmap_shift;
    float textured;
    float lit;
} frame;

layout(set = 0, binding = 0) uniform sampler2D picture;
layout(set = 0, binding = 1) uniform sampler2D lightmap;

layout(location = 0) in vec2 coordinates;
layout(location = 1) in vec2 lightmap_coordinates;

layout(location = 0) out vec4 colour;

void main() {
    vec3 wall = frame.textured != 0.0 ? texture(picture, coordinates).rgb : vec3(1.0);
    vec3 light = frame.lit != 0.0 ? texture(lightmap, lightmap_coordinates).rgb : vec3(1.0);
    colour = vec4(wall * light, 1.0);
}

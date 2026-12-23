#version 450

layout(push_constant) uniform Frame {
    mat4 to_clip;
    vec2 lightmap_texel; // one texel of the lightmap, in its coordinates
    float lightmap_shift; // in texels
    float textured;
    float lit;
} frame;

layout(location = 0) in vec3 position;
layout(location = 1) in vec2 texture_coordinates;
layout(location = 2) in vec2 lightmap_coordinates;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) out vec2 out_lightmap_coordinates;

void main() {
    gl_Position = frame.to_clip * vec4(position, 1.0);
    out_coordinates = texture_coordinates;
    out_lightmap_coordinates = (lightmap_coordinates + frame.lightmap_shift) * frame.lightmap_texel;
}

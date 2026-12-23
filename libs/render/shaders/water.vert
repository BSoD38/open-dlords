#version 450

layout(push_constant) uniform Frame {
    mat4 to_clip;
    vec4 eye;
    vec2 lightmap_texel;
    vec2 slide;
    vec2 turn;
    float lightmap_shift;
    float lit;
} frame;

layout(location = 0) in vec3 position;
layout(location = 1) in vec2 wave_coordinates;
layout(location = 2) in vec2 lightmap_coordinates;

layout(location = 0) out vec2 out_wave_coordinates;
layout(location = 1) out vec2 out_lightmap_coordinates;
layout(location = 2) out vec3 out_to_eye;

void main() {
    gl_Position = frame.to_clip * vec4(position, 1.0);
    out_wave_coordinates = wave_coordinates + frame.slide;
    out_lightmap_coordinates = (lightmap_coordinates + frame.lightmap_shift) * frame.lightmap_texel;
    out_to_eye = frame.eye.xyz - position;
}

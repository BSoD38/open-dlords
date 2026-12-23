#version 450
#extension GL_GOOGLE_include_directive : require

#include "level_frame.glsl"
#include "water_surface.glsl"

layout(push_constant) uniform Water {
    mat4 to_clip;
    vec4 eye;
    vec2 slide;
    vec2 turn; // cosine and sine
} water;

layout(set = 0, binding = 0) uniform sampler2D waves;
layout(set = 0, binding = 1) uniform sampler2D mirrored;
layout(set = 0, binding = 2) uniform sampler2D lightmap;

layout(location = 0) in vec2 wave_coordinates;
layout(location = 1) in vec2 lightmap_coordinates;
layout(location = 2) in vec3 to_eye;
layout(location = 3) in vec3 position;
layout(location = 4) flat in vec3 normal;
layout(location = 5) flat in vec3 along_s;
layout(location = 6) flat in vec3 along_t;

layout(location = 0) out vec4 colour;

void main() {
    vec4 surface = water_surface(waves, mirrored, wave_coordinates, water.turn, normalize(to_eye));
    vec3 light = vec3(1.0);
    if (frame.lit != 0.0) {
        light = max(texture(lightmap, lightmap_coordinates).rgb, moving_light(position, normal, along_s, along_t));
    }
    float left = fog_left(frame.fog.z, frame.fog.w, length(to_eye));
    colour = vec4(in_fog(surface.rgb * light, left), surface.a);
}

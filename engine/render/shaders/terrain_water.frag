#version 450
#extension GL_GOOGLE_include_directive : require

#include "terrain_frame.glsl"
#include "water_surface.glsl"

layout(push_constant) uniform Water {
    mat4 to_clip;
    vec4 from_eye;
    vec2 slide;
    vec2 turn; // cosine and sine
} water;

layout(set = 0, binding = 0) uniform sampler2D waves;
layout(set = 0, binding = 1) uniform sampler2D mirrored;

layout(location = 0) in vec2 wave_coordinates;
layout(location = 1) in vec3 to_eye;
layout(location = 2) in vec3 light;

layout(location = 0) out vec4 colour;

void main() {
    vec4 surface = water_surface(waves, mirrored, wave_coordinates, water.turn, normalize(to_eye));
    float left = fog_left(frame.fog.z, frame.fog.w, length(to_eye));
    colour = vec4(in_fog(clamp(surface.rgb * light, 0.0, 1.0), left), surface.a);
}

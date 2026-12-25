#version 450
#extension GL_GOOGLE_include_directive : require

#include "terrain_frame.glsl"
#include "water_surface.glsl"

layout(push_constant) uniform Water {
    mat4 to_clip;
    vec4 from_camera;
    vec2 scroll;
    vec2 rotation; // cosine and sine
} water;

layout(set = 0, binding = 0) uniform sampler2D bump_map;
layout(set = 0, binding = 1) uniform sampler2D reflection;

layout(location = 0) in vec2 wave_coordinates;
layout(location = 1) in vec3 to_camera;
layout(location = 2) in vec3 light;

layout(location = 0) out vec4 colour;

void main() {
    vec4 surface = water_surface(bump_map, reflection, wave_coordinates, water.rotation, normalize(to_camera));
    float left = fog_factor(frame.fog.z, frame.fog.w, length(to_camera));
    colour = vec4(in_fog(clamp(surface.rgb * light, 0.0, 1.0), left), surface.a);
}

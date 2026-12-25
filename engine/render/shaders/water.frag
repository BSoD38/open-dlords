#version 450
#extension GL_GOOGLE_include_directive : require

#include "level_frame.glsl"
#include "water_surface.glsl"

layout(push_constant) uniform Water {
    mat4 to_clip;
    vec4 camera_position;
    vec2 scroll;
    vec2 rotation; // cosine and sine
} water;

layout(set = 0, binding = 0) uniform sampler2D bump_map;
layout(set = 0, binding = 1) uniform sampler2D reflection;
layout(set = 0, binding = 2) uniform sampler2D lightmap;

layout(location = 0) in vec2 wave_coordinates;
layout(location = 1) in vec2 lightmap_coordinates;
layout(location = 2) in vec3 to_camera;
layout(location = 3) in vec3 position;
layout(location = 4) flat in vec3 normal;
layout(location = 5) flat in vec3 along_s;
layout(location = 6) flat in vec3 along_t;

layout(location = 0) out vec4 colour;

void main() {
    vec4 surface = water_surface(bump_map, reflection, wave_coordinates, water.rotation, normalize(to_camera));
    vec3 light = vec3(1.0);
    if (frame.lit != 0.0) {
        light = max(texture(lightmap, lightmap_coordinates).rgb, moving_light(position, normal, along_s, along_t));
    }
    float left = fog_factor(frame.fog.z, frame.fog.w, length(to_camera));
    colour = vec4(in_fog(surface.rgb * light, left), surface.a);
}

#version 450
#extension GL_GOOGLE_include_directive : require

#include "level_frame.glsl"

layout(push_constant) uniform Water {
    mat4 to_clip;
    vec4 camera_position;
    vec2 scroll;
    vec2 rotation;
} water;

layout(location = 0) in vec3 position;
layout(location = 1) in vec2 wave_coordinates;
layout(location = 2) in vec2 lightmap_coordinates;
layout(location = 3) in vec3 normal;
layout(location = 4) in uvec2 lightmap_axes;

layout(location = 0) out vec2 out_wave_coordinates;
layout(location = 1) out vec2 out_lightmap_coordinates;
layout(location = 2) out vec3 out_to_camera;
layout(location = 3) out vec3 out_position;
layout(location = 4) flat out vec3 out_normal;
layout(location = 5) flat out vec3 out_along_s;
layout(location = 6) flat out vec3 out_along_t;

void main() {
    gl_Position = water.to_clip * vec4(position, 1.0);
    out_wave_coordinates = wave_coordinates + water.scroll;
    out_lightmap_coordinates = (lightmap_coordinates + frame.lightmap_offset) * frame.lightmap_texel;
    out_to_camera = water.camera_position.xyz - position;
    out_position = position;
    out_normal = normal;
    out_along_s = axis(lightmap_axes.x);
    out_along_t = axis(lightmap_axes.y);
}

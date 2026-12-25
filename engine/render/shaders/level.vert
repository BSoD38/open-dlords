#version 450
#extension GL_GOOGLE_include_directive : require

#include "level_frame.glsl"

layout(push_constant) uniform Model {
    mat4 to_clip;
    mat4 transform; // the model's transform in the level
} model;

layout(location = 0) in vec3 position;
layout(location = 1) in vec2 texture_coordinates;
layout(location = 2) in vec2 lightmap_coordinates;
layout(location = 3) in vec3 normal;
layout(location = 4) in uvec2 lightmap_axes;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) out vec2 out_lightmap_coordinates;
layout(location = 2) out vec3 out_position;
layout(location = 3) flat out vec3 out_normal;
layout(location = 4) flat out vec3 out_along_s;
layout(location = 5) flat out vec3 out_along_t;

void main() {
    vec4 world_position = model.transform * vec4(position, 1.0);
    mat3 rotation = mat3(model.transform);
    gl_Position = model.to_clip * world_position;
    out_coordinates = texture_coordinates;
    out_lightmap_coordinates = (lightmap_coordinates + frame.lightmap_offset) * frame.lightmap_texel;
    out_position = world_position.xyz;
    out_normal = rotation * normal;
    out_along_s = rotation * axis(lightmap_axes.x);
    out_along_t = rotation * axis(lightmap_axes.y);
}

#version 450
#extension GL_GOOGLE_include_directive : require

#include "terrain_frame.glsl"

layout(push_constant) uniform Water {
    mat4 to_clip;
    vec4 from_camera; // the block's origin, relative to the camera
    vec2 scroll;
    vec2 rotation;
} water;

layout(location = 0) in vec3 position;
// The height and shade of the ground point under this vertex.
layout(location = 1) in float ground;
layout(location = 2) in uint shade;

layout(location = 0) out vec2 out_wave_coordinates;
layout(location = 1) out vec3 out_to_camera;
layout(location = 2) out vec3 out_light;

// How many world units the game's wave bump map spans along each axis (1.5C 00537020).
const float wave_texture_span = 16384.0;

void main() {
    gl_Position = water.to_clip * vec4(position, 1.0);
    out_wave_coordinates = position.xz / wave_texture_span + water.scroll;
    out_to_camera = -(position + water.from_camera.xyz);
    vec3 ground_point = vec3(position.x, ground, position.z) + water.from_camera.xyz;
    float lit_shade = lit_by_ground_lights(ground_point, float(shade)).x;
    // odl::terrain::water_colour. Adding 0.5 keeps floor() from rounding an exact quotient down by one.
    vec3 own = floor((frame.water.rgb * lit_shade + 0.5) / 255.0);
    out_light = in_daylight(own, frame.water_day.rgb);
}

#version 450
#extension GL_GOOGLE_include_directive : require

#include "terrain_frame.glsl"

layout(push_constant) uniform Water {
    mat4 to_clip;
    vec4 from_eye; // where the block's corner lies, counted from the eye
    vec2 slide;
    vec2 turn;
} water;

layout(location = 0) in vec3 position;
layout(location = 1) in uvec4 own_colour;

layout(location = 0) out vec2 out_wave_coordinates;
layout(location = 1) out vec3 out_to_eye;
layout(location = 2) out vec3 out_light;

// How many world units the game's wave picture covers each way (1.5C 00537020).
const float wave_picture_span = 16384.0;

void main() {
    gl_Position = water.to_clip * vec4(position, 1.0);
    out_wave_coordinates = position.xz / wave_picture_span + water.slide;
    out_to_eye = -(position + water.from_eye.xyz);
    out_light = in_daylight(vec3(own_colour.rgb), frame.water_day.rgb);
}

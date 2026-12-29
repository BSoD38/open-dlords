// The per-frame data of the ground cover: docs/systems/terrain-drawing.md#the-ground-cover.

#include "ground_light_data.glsl"

layout(std140, set = 0, binding = 0) uniform Frame {
    mat4 view_projection;
    vec4 width_axis;       // a sprite's width axis: horizontal, and perpendicular to the camera's view direction
    vec4 right;      // the camera's right axis
    vec4 view_direction;      // the camera's view direction
    vec4 day;        // the daylight on the ground, out of 255; a: 0 for unlit sprites
    vec4 fog_colour; // a: 0 without fog
    vec4 distances;      // x, y: the fog's start and end, by view depth; z, w: a sprite's fade start and fade end
    vec4 sway;       // x: how far the wind sways a sprite; y: the phase of the wind's sway, in 1/1024 of a turn
    GroundLights ground_lights;
} frame;

#include "ground_lights.glsl"

// Per sprite kind in a block.
layout(push_constant) uniform Batch {
    vec3 origin;  // the origin of the block's sprite positions, relative to the camera
    float sway;   // the fraction of the wind's sway that the kind takes
    vec2 uv_extent;   // how far across and down its texture a sprite's texture coordinates extend
} batch;

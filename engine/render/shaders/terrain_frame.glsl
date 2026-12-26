// The per-frame lighting and fog of the overworld's ground and water:
// docs/systems/terrain-drawing.md.

#include "fog.glsl"
#include "ground_light_data.glsl"

layout(std140, set = 1, binding = 0) uniform Frame {
    vec4 fog_colour; // a: 0 without fog
    vec4 fog;        // start and end by depth, then start and end by distance
    vec4 day;        // the daylight on the ground, out of 255; a: 0 for unlit ground
    vec4 water_day;  // the same for the water
    vec4 shown;      // x: 0 without textures, y: 0 without roads, z: the inset of a texture from its edges
    vec4 water;      // the water's colour over ground of full shade, out of 255
    GroundLights ground_lights;
} frame;

#include "ground_lights.glsl"

// A colour out of 255 in a light out of 255, truncated to an integer the way the game does.
vec3 in_daylight(vec3 colour, vec3 day) {
    return frame.day.a != 0.0 ? floor(colour * day / 255.0) / 255.0 : vec3(1.0);
}

vec3 in_fog(vec3 colour, float left) {
    return frame.fog_colour.a != 0.0 ? mix(frame.fog_colour.rgb, colour, left) : colour;
}

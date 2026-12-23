// What a frame lays over the overworld's ground and water: docs/systems/terrain-drawing.md.

#include "fog.glsl"

layout(std140, set = 1, binding = 0) uniform Frame {
    vec4 fog_colour; // a: 0 without fog
    vec4 fog;        // start and end by depth, then start and end by distance
    vec4 day;        // the light of the day on the ground, of 255; a: 0 for ground without it
    vec4 water_day;  // the same for the water
    vec4 shown;      // x: 0 without textures, y: 0 without roads, z: how far short of its edge a picture is cut
} frame;

// A colour of 255 in a light of 255, cut to a whole number the way the game cuts it.
vec3 in_daylight(vec3 colour, vec3 day) {
    return frame.day.a != 0.0 ? floor(colour * day / 255.0) / 255.0 : vec3(1.0);
}

vec3 in_fog(vec3 colour, float left) {
    return frame.fog_colour.a != 0.0 ? mix(frame.fog_colour.rgb, colour, left) : colour;
}

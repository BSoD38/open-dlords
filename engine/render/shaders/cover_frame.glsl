// What a frame draws the ground cover by: docs/systems/terrain-drawing.md#the-ground-cover.
layout(std140, set = 0, binding = 0) uniform Frame {
    mat4 eye_to_clip;
    vec4 side;       // the way along which a sprite is wide: level, and across where the camera looks
    vec4 right;      // the camera's, and
    vec4 ahead;      // the way it looks
    vec4 day;        // the light of the day on the ground, of 255; a: 0 for sprites without it
    vec4 fog_colour; // a: 0 without fog
    vec4 reach;      // x, y: where the fog starts and ends, by depth; z, w: where a sprite starts to fade and is gone
    vec4 sway;       // x: how far the wind sways a sprite; y: how far through its sway the wind is, in 1/1024 of a turn
} frame;

// Of a kind of sprite in a block.
layout(push_constant) uniform Batch {
    vec3 origin;  // of the block's places, from the eye
    float sway;   // what the kind takes of the wind's
    vec2 shown;   // how far across and down its picture a sprite reaches
} batch;

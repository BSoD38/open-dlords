layout(set = 0, binding = 0) uniform Frame {
    mat4 to_clip;
    mat4 to_world;
    vec4 eye;
    vec4 fog_colour; // a: 0 without fog
    vec4 fog;        // where it starts and ends, from the eye
    // Of the sun: see model_sun.glsl.
    vec4 sun_aside;   // xyz: for each unit of a ball's radius; w: its reach for each unit
    vec4 sun_raised;
    vec4 sun_colour;
    vec4 sun_ambient;
    vec4 sun_lift;    // x: in full shade; y: more in none
    mat4 world_to_clip;
    vec4 leaf_wind;   // x: how far a leaf rolls; y: how far through its sway the wind is; in 1/1024 of a turn
} frame;

// Of a pipeline: whether the copies it draws are each lit by the sun, and not by a lighting.
layout(constant_id = 0) const bool in_the_sun = false;

// Of a batch, for every copy of its model that one draw makes.
layout(push_constant) uniform Batch {
    vec2 scroll;
    float alpha_reference;
    float lit;
    float keeps_alpha;
    uint skin_matrix; // of a rigid mesh, by its place in a posture
    uint lighting;
    // Of the one copy that a draw of a skinned mesh makes.
    uint first_skin_matrix;
    mat4 placement;
    vec4 ball;
    float shade;
} batch;

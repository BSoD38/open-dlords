layout(set = 0, binding = 0) uniform Frame {
    mat4 to_clip;
    mat4 to_world;
    vec4 camera_position;
    vec4 fog_colour; // a: 0 without fog
    vec4 fog;        // its start and end distances from the camera
    // Of the sun: see model_sun.glsl.
    vec4 sun_offset_per_radius;   // xyz: for each unit of a bounding sphere's radius; w: its range for each unit
    vec4 sun_offset;
    vec4 sun_colour;
    vec4 sun_ambient;
    vec4 sun_ambient_boost;    // x: in full shade; y: more in none
    mat4 world_to_clip;
    vec4 leaf_wind;   // x: a leaf's roll amplitude; y: the phase of the wind's sway; in 1/1024 of a turn
} frame;

// Per pipeline: whether the instances it draws are each lit by the sun, and not by a lighting.
layout(constant_id = 0) const bool sunlit = false;

// Per batch, for every instance of its model that one draw call draws.
layout(push_constant) uniform Batch {
    vec2 scroll;
    float alpha_reference;
    float lit;
    float alpha_factor; // 0: opaque, whatever the texture's alpha
    uint skin_matrix; // of a rigid mesh, as an index into a pose
    uint lighting;    // of instances in the sun, what lights them besides it: see model_lighting.glsl
    // Of the one instance that a draw call of a skinned mesh draws.
    uint first_skin_matrix;
    mat4 transform;
    vec4 sphere;
    float shade;
} batch;

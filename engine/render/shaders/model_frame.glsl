layout(set = 0, binding = 0) uniform Frame {
    mat4 to_clip;
    mat4 to_world;
    vec4 camera_position;
    vec4 fog_colour; // a: 0 without fog
    vec4 fog;        // its start and end distances from the camera
    // The sun's parameters: see model_sun.glsl.
    vec4 sun_offset_per_radius;   // xyz: light offset per unit of sphere radius; w: light range per unit
    vec4 sun_offset;
    vec4 sun_colour;
    vec4 sun_ambient;
    vec4 sun_ambient_boost;    // x: the ambient boost in full shade; y: the extra boost when unshaded
    mat4 world_to_clip;
    vec4 leaf_wind;   // x: a leaf's roll amplitude; y: the phase of the wind's sway; in 1/1024 of a turn
} frame;

// Per pipeline: whether its instances are lit by the sun instead of by a `Lighting`.
layout(constant_id = 0) const bool sunlit = false;

// Per batch, shared by all instances of one draw call.
layout(push_constant) uniform Batch {
    vec2 scroll;
    float alpha_reference;
    float lit;
    float alpha_factor; // 0: opaque, whatever the texture's alpha
    uint skin_matrix; // of a rigid mesh, as an index into a pose
    uint lighting;    // for sunlit instances, the lighting besides the sun: see model_lighting.glsl
    // For skinned meshes only: the data of the draw call's single instance.
    uint first_skin_matrix;
    mat4 transform;
    vec4 sphere;
    float shade;
} batch;

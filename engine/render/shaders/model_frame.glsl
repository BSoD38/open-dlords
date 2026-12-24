layout(set = 0, binding = 0) uniform Frame {
    mat4 to_clip;
    mat4 to_world;
    vec4 eye;
    vec4 fog_colour; // a: 0 without fog
    vec4 fog;        // where it starts and ends, from the eye
} frame;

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
} batch;

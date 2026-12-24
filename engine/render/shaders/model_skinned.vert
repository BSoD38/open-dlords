#version 450

layout(set = 0, binding = 0) uniform Frame {
    mat4 to_clip;
    mat4 to_world;
    vec4 eye;
    vec4 fog_colour; // a: 0 without fog
    vec4 fog;        // where it starts and ends, from the eye
} frame;

// Of every posture of the frame.
layout(std430, set = 1, binding = 2) readonly buffer SkinMatrices {
    mat4 skin_matrices[];
};

layout(push_constant) uniform Batch {
    mat4 placement;
    vec2 scroll;
    float alpha_reference;
    float lit;
    float keeps_alpha;
    uint lighting;
    uint first_skin_matrix;
} batch;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 texture_coordinates;
// The skin matrices of the bones that move the vertex, by their place in its posture, and the
// weight of each. The weights that count come first.
layout(location = 3) in uvec4 first_bones;
layout(location = 4) in uvec4 more_bones;
layout(location = 5) in vec4 first_weights;
layout(location = 6) in vec4 more_weights;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) out vec3 out_position;
layout(location = 2) out vec3 out_outward;

void main() {
    vec3 skinned = vec3(0.0);
    vec3 facing = vec3(0.0);
    for (int i = 0; i < 8; ++i) {
        float weight = i < 4 ? first_weights[i] : more_weights[i - 4];
        if (weight == 0.0) {
            break;
        }
        mat4 skin = skin_matrices[batch.first_skin_matrix + (i < 4 ? first_bones[i] : more_bones[i - 4])];
        skinned += (skin * vec4(position, 1.0)).xyz * weight;
        facing += (mat3(skin) * normal) * weight;
    }
    vec4 placed = batch.placement * vec4(skinned, 1.0);
    gl_Position = frame.to_clip * placed;
    out_coordinates = texture_coordinates + batch.scroll;
    out_position = (frame.to_world * placed).xyz;
    out_outward = mat3(frame.to_world) * (mat3(batch.placement) * facing);
}

#version 450
#extension GL_GOOGLE_include_directive : require

#include "model_frame.glsl"
#include "model_skin_matrices.glsl"
#include "model_sun.glsl"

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
layout(location = 3) flat out Sun out_sun;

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
    if (in_the_sun) {
        out_sun = sun_of(batch.ball, batch.shade);
    }
}

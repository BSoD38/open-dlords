#version 450
#extension GL_GOOGLE_include_directive : require

#include "model_frame.glsl"
#include "model_skin_matrices.glsl"
#include "model_sun.glsl"

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 texture_coordinates;
// Of the copy of the model that is drawn, one for each instance: where it is, where the skin
// matrices of its posture start, and for a copy in the sun its ball and its shade.
layout(location = 3) in mat4 placement;
layout(location = 7) in uint first_skin_matrix;
layout(location = 8) in vec4 ball;
layout(location = 9) in float shade;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) out vec3 out_position;
layout(location = 2) out vec3 out_outward;
layout(location = 3) flat out Sun out_sun;

void main() {
    mat4 of_the_mesh = skin_matrices[first_skin_matrix + batch.skin_matrix];
    vec4 placed = placement * (of_the_mesh * vec4(position, 1.0));
    gl_Position = frame.to_clip * placed;
    out_coordinates = texture_coordinates + batch.scroll;
    out_position = (frame.to_world * placed).xyz;
    out_outward = mat3(frame.to_world) * (mat3(placement) * (mat3(of_the_mesh) * normal));
    if (in_the_sun) {
        out_sun = sun_of(ball, shade);
    }
}

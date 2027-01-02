#version 450
#extension GL_GOOGLE_include_directive : require

#include "model_frame.glsl"
#include "model_skin_matrices.glsl"
#include "model_sun.glsl"

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 texture_coordinates;
// Per-instance attributes: the instance's world transform, the index of the first skinning
// matrix of its pose, and for an instance in the sun its bounding sphere and its shade.
layout(location = 3) in mat4 transform;
layout(location = 7) in uint first_skin_matrix;
layout(location = 8) in vec4 sphere;
layout(location = 9) in float shade;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) out vec3 out_position;
layout(location = 2) out vec3 out_normal;
layout(location = 3) flat out Sun out_sun;

void main() {
    mat4 mesh_transform = skin_matrices[first_skin_matrix + batch.skin_matrix];
    vec4 placed = transform * (mesh_transform * vec4(position, 1.0));
    gl_Position = frame.to_clip * placed;
    out_coordinates = texture_coordinates + batch.scroll;
    out_position = (frame.to_world * placed).xyz;
    out_normal = mat3(frame.to_world) * (mat3(transform) * (mat3(mesh_transform) * normal));
    if (sunlit) {
        out_sun = sun_of(sphere, shade);
    }
}

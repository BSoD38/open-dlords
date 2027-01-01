#version 450
#extension GL_GOOGLE_include_directive : require

#include "fog.glsl"
#include "model_frame.glsl"
#include "model_skin_matrices.glsl"
#include "model_sun.glsl"
#include "model_lighting.glsl"

// A corner of a leaf: docs/formats/tables/model-table.md#leaves.
// xyz: the leaf's bind position; w: the size of the quad in model units
layout(location = 0) in vec4 bind_position_and_size;
layout(location = 1) in vec3 corner_and_lead; // xy: corner of a centred unit quad; z: phase lead on the wind
layout(location = 2) in uint skin_matrix;
// Per-instance attributes, as in model.vert.
layout(location = 3) in mat4 transform;
layout(location = 7) in uint first_skin_matrix;
layout(location = 8) in vec4 sphere;
layout(location = 9) in float shade;

layout(location = 0) out vec2 out_coordinates;
// The game's shaders light a model per vertex, and a leaf is flat between its corners.
layout(location = 1) out vec3 out_diffuse;
layout(location = 2) out vec3 out_specular;
layout(location = 3) out float out_fog_factor;

const float turn = 6.283185307179586 / 1024.0;
// How far a leaf slides along its own axes as it rolls, in units of its size.
const vec2 slide = vec2(0.05, 0.033);

void main() {
    mat4 to_world = frame.to_world * transform;
    vec3 centre = (to_world *
                   (skin_matrices[first_skin_matrix + skin_matrix] * vec4(bind_position_and_size.xyz, 1.0))).xyz;
    float size = bind_position_and_size.w * length(to_world[0].xyz);

    // The quad faces the camera, aligned to the up axis unless it is seen from nearly above or below.
    vec3 view_direction = normalize(centre - frame.camera_position.xyz);
    vec3 level = vec3(view_direction.z, 0.0, -view_direction.x);
    vec3 right;
    vec3 up;
    if (dot(level, level) >= 0.1) {
        right = normalize(level);
        up = normalize(cross(view_direction, level));
    } else {
        up = normalize(vec3(0.0, view_direction.z, -view_direction.y));
        right = normalize(cross(up, view_direction));
    }

    float swing = sin((corner_and_lead.z + frame.leaf_wind.y) * turn);
    float roll = frame.leaf_wind.x * swing * turn;
    vec2 corner = corner_and_lead.xy;
    vec2 rolled = vec2(corner.x * cos(roll) - corner.y * sin(roll), corner.x * sin(roll) + corner.y * cos(roll)) +
                  swing * slide;
    vec3 position = centre + size * (rolled.x * right + rolled.y * up);
    gl_Position = frame.world_to_clip * vec4(position, 1.0);
    out_coordinates = vec2(corner.x + 0.5, 0.5 - corner.y);
    Lit by;
    if (sunlit) {
        by = lit_by_the_sun(sun_of(sphere, shade), batch.lighting, position, -view_direction);
    } else {
        by = lit_by(batch.lighting, position, -view_direction);
    }
    out_diffuse = by.diffuse;
    out_specular = by.specular;
    bool in_a_fog = frame.fog_colour.a != 0.0;
    out_fog_factor = in_a_fog ? fog_factor(frame.fog.x, frame.fog.y, distance(frame.camera_position.xyz, position))
                              : 1.0;
}

#version 450
#extension GL_GOOGLE_include_directive : require

#include "fog.glsl"
#include "model_frame.glsl"
#include "model_skin_matrices.glsl"
#include "model_sun.glsl"
#include "model_lighting.glsl"

// A corner of a leaf: docs/formats/model-table.md#leaves.
layout(location = 0) in vec4 rest_and_side; // where its bone is stored, and the side of the square in the model
layout(location = 1) in vec3 corner_and_lead; // of a square of side 1 about its middle; ahead of the wind
layout(location = 2) in uint skin_matrix;
// Of the copy of the model, as in model.vert.
layout(location = 3) in mat4 placement;
layout(location = 7) in uint first_skin_matrix;
layout(location = 8) in vec4 ball;
layout(location = 9) in float shade;

layout(location = 0) out vec2 out_coordinates;
// The game's shaders light a model at its vertices, and a leaf is flat between its corners.
layout(location = 1) out vec3 out_share;
layout(location = 2) out vec3 out_glint;
layout(location = 3) out float out_left_by_the_fog;

const float turn = 6.283185307179586 / 1024.0;
// How far a leaf slides along its own sides as it rolls, in its sides.
const vec2 slide = vec2(0.05, 0.033);

void main() {
    mat4 to_world = frame.to_world * placement;
    vec3 middle = (to_world * (skin_matrices[first_skin_matrix + skin_matrix] * vec4(rest_and_side.xyz, 1.0))).xyz;
    float side = rest_and_side.w * length(to_world[0].xyz);

    // The square faces the eye, upright unless it is seen from nearly above or below.
    vec3 away = normalize(middle - frame.eye.xyz);
    vec3 level = vec3(away.z, 0.0, -away.x);
    vec3 right;
    vec3 up;
    if (dot(level, level) >= 0.1) {
        right = normalize(level);
        up = normalize(cross(away, level));
    } else {
        up = normalize(vec3(0.0, away.z, -away.y));
        right = normalize(cross(up, away));
    }

    float swing = sin((corner_and_lead.z + frame.leaf_wind.y) * turn);
    float roll = frame.leaf_wind.x * swing * turn;
    vec2 corner = corner_and_lead.xy;
    vec2 rolled = vec2(corner.x * cos(roll) - corner.y * sin(roll), corner.x * sin(roll) + corner.y * cos(roll)) +
                  swing * slide;
    vec3 place = middle + side * (rolled.x * right + rolled.y * up);
    gl_Position = frame.world_to_clip * vec4(place, 1.0);
    out_coordinates = vec2(corner.x + 0.5, 0.5 - corner.y);
    Lit by;
    if (in_the_sun) {
        by = lit_by_the_sun(sun_of(ball, shade), place, -away);
    } else {
        by = lit_by(batch.lighting, place, -away);
    }
    out_share = by.share;
    out_glint = by.glint;
    bool in_a_fog = frame.fog_colour.a != 0.0;
    out_left_by_the_fog = in_a_fog ? fog_left(frame.fog.x, frame.fog.y, distance(frame.eye.xyz, place)) : 1.0;
}

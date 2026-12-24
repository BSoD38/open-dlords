#version 450
#extension GL_GOOGLE_include_directive : require

#include "cover_frame.glsl"
#include "fog.glsl"

// A sprite: its middle from the block's origin, how far through the sway it is ahead of the wind,
// half its width and height, its shade of 255, and 1 when its picture is the other way round.
layout(location = 0) in vec4 place_and_lead;
layout(location = 1) in vec4 shape;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) flat out vec3 out_light;
layout(location = 2) flat out float out_opacity;
layout(location = 3) out float out_left_by_the_fog;

const float turn = 6.283185307179586 / 1024.0;
const float whole = 255.0;
// How far a sprite's top goes into the view and out of it, for each unit it goes aside.
const float sway_in_depth = 1.5;
const float depth_ahead = 768.0;

void main() {
    // A strip: the two corners of the top, then the two of the bottom.
    bool top = gl_VertexIndex < 2;
    bool first_side = (gl_VertexIndex & 1) == 0;

    vec3 middle = batch.origin + place_and_lead.xyz;
    float away = length(middle);
    float fading_over = frame.reach.w - frame.reach.z;
    float gone = away > frame.reach.z ? floor(min(away - frame.reach.z, fading_over) * whole / fading_over) : 0.0;
    out_opacity = (whole - gone) / whole;

    vec3 place = middle + (first_side ? shape.x : -shape.x) * frame.side.xyz;
    place.y += top ? shape.y : -shape.y;
    if (top) {
        float along = place_and_lead.w + frame.sway.y;
        float aside = sin(along * turn);
        float deeper = sway_in_depth * sin((along + depth_ahead) * turn);
        place += frame.sway.x * batch.sway * (aside * frame.right.xyz + deeper * frame.ahead.xyz);
    }
    // A sprite that is gone has its corners in one place, and so no pixels.
    gl_Position = gone < whole ? frame.eye_to_clip * vec4(place, 1.0) : vec4(0.0, 0.0, 0.0, 1.0);

    bool from_the_start = first_side != (shape.w != 0.0);
    out_coordinates = vec2(from_the_start ? 0.0 : batch.shown.x, top ? 0.0 : batch.shown.y);
    out_light = frame.day.a != 0.0 ? floor(shape.z * frame.day.rgb * (1.0 / whole)) / whole : vec3(1.0);
    // The projection leaves in w how deep into the view the corner lies.
    out_left_by_the_fog = frame.fog_colour.a != 0.0 ? fog_left(frame.reach.x, frame.reach.y, gl_Position.w) : 1.0;
}

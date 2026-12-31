#version 450
#extension GL_GOOGLE_include_directive : require

#include "cover_frame.glsl"
#include "fog.glsl"

// One instance per sprite. place_and_lead: the centre relative to the block's origin, which is on
// the ground's grid, and the phase lead over the wind's sway. shape: half width, half height, the
// shade out of 255, and 1 when the texture is mirrored.
layout(location = 0) in vec4 place_and_lead;
layout(location = 1) in vec4 shape;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) flat out vec3 out_light;
layout(location = 2) flat out float out_opacity;
layout(location = 3) out float out_fog_factor;

const float turn = 6.283185307179586 / 1024.0;
const float max_channel = 255.0;
const float cell_size = 1024.0;
// The amplitude of a sprite top's sway along the view direction, relative to the sideways amplitude.
const float sway_in_depth = 1.5;
const float depth_ahead = 768.0;

void main() {
    // A triangle strip: the two top corners, then the two bottom corners.
    bool top = gl_VertexIndex < 2;
    bool first_edge = (gl_VertexIndex & 1) == 0;

    vec3 centre = batch.origin + place_and_lead.xyz;
    float distance_to_camera = length(centre);
    float fading_over = frame.distances.w - frame.distances.z;
    float past_fade_start = min(distance_to_camera - frame.distances.z, fading_over);
    float faded = distance_to_camera > frame.distances.z ? floor(past_fade_start * max_channel / fading_over) : 0.0;
    out_opacity = (max_channel - faded) / max_channel;

    vec3 position = centre + (first_edge ? shape.x : -shape.x) * frame.width_axis.xyz;
    position.y += top ? shape.y : -shape.y;
    if (top) {
        float along = place_and_lead.w + frame.sway.y;
        float aside = sin(along * turn);
        float deeper = sway_in_depth * sin((along + depth_ahead) * turn);
        position += frame.sway.x * batch.sway * (aside * frame.right.xyz + deeper * frame.view_direction.xyz);
    }
    // A sprite that has faded out is a degenerate quad, and so rasterises no fragments.
    gl_Position = faded < max_channel ? frame.view_projection * vec4(position, 1.0) : vec4(0.0, 0.0, 0.0, 1.0);

    bool from_the_start = first_edge != (shape.w != 0.0);
    out_coordinates = vec2(from_the_start ? 0.0 : batch.uv_extent.x, top ? 0.0 : batch.uv_extent.y);
    // The ground lights affect the sprite as they affect the ground under it.
    vec3 cell_corner = vec3(floor(place_and_lead.x / cell_size) * cell_size, place_and_lead.y - shape.y,
                            floor(place_and_lead.z / cell_size) * cell_size);
    vec2 lit = lit_under_ground_lights(batch.origin + cell_corner, shape.z);
    out_light = frame.day.a != 0.0 ? ground_colour(vec3(lit.x), frame.day.rgb, lit.y) : vec3(1.0);
    // The projection leaves the view depth of the corner in w.
    out_fog_factor = frame.fog_colour.a != 0.0 ? fog_factor(frame.distances.x, frame.distances.y, gl_Position.w) : 1.0;
}

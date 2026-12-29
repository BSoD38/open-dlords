#version 450

layout(set = 0, binding = 0) uniform Frame {
    mat4 view_projection;
} frame;

// A bolt, in the units of the projection and relative to the camera.
layout(push_constant) uniform Bolt {
    vec3 start;
    float opacity;
    vec3 end;
    float texture_start;
    vec3 start_tangent;
    float texture_length;
    vec3 end_tangent;
    float world_unit;
    vec3 colour;
    vec3 end_colour;
} bolt;

// x: the distance along the bolt, in texture lengths; y: the position across it, from 0 to 1.
layout(location = 0) out vec2 out_coordinates;
layout(location = 1) out vec4 out_core;
layout(location = 2) out vec4 out_glow;

const int points = 24;
const float tip_share = 0.0025;
const float glow_opacity_at_the_end = 128.0 / 255.0;
// x: a fraction of the curve's length; y: half the bolt's width there, in world units.
const int width_count = 5;
const vec2 half_widths[width_count] =
    vec2[](vec2(0.0, 61.44), vec2(0.2, 307.2), vec2(0.5, 204.8), vec2(0.8, 614.4), vec2(1.0, 122.88));

vec3 on_curve(float share) {
    vec3 way = bolt.end - bolt.start;
    vec3 squared = 3.0 * way - 2.0 * bolt.start_tangent - bolt.end_tangent;
    vec3 cubed = bolt.start_tangent + bolt.end_tangent - 2.0 * way;
    return bolt.start + share * (bolt.start_tangent + share * (squared + share * cubed));
}

float half_width_at(float share) {
    int next = 1;
    while (next < width_count - 1 && share > half_widths[next].x) {
        ++next;
    }
    vec2 from = half_widths[next - 1];
    vec2 to = half_widths[next];
    return mix(from.y, to.y, (share - from.x) / (to.x - from.x));
}

void main() {
    // A triangle strip: a transparent tip, two vertices for each point of the curve and another tip.
    int point = (gl_VertexIndex + 1) / 2 - 1;
    int nearest = clamp(point, 0, points - 1);
    vec3 tip = (bolt.end - bolt.start) * tip_share;
    vec3 position = bolt.start - tip;
    vec3 heading = vec3(0.0);
    float along = 0.0;
    for (int i = 0; i <= nearest; ++i) {
        vec3 next = on_curve(float(i) / float(points - 1));
        heading = next - position;
        along += length(heading);
        position = next;
    }
    float share = float(nearest) / float(points - 1);
    float side = 0.0;
    float opacity = 0.0;
    if (point == nearest) {
        side = (gl_VertexIndex & 1) == 0 ? 1.0 : -1.0;
        opacity = bolt.opacity;
        vec3 across = cross(heading, position);
        // Zero where the camera looks straight along the curve.
        float size = length(across);
        position += size > 0.0 ? across * (side * half_width_at(share) * bolt.world_unit / size) : vec3(0.0);
    } else {
        position += point < 0 ? -tip : tip;
    }
    gl_Position = frame.view_projection * vec4(position, 1.0);
    out_coordinates = vec2(bolt.texture_start + along / bolt.texture_length, 0.5 + 0.5 * side);
    out_core = vec4(bolt.colour, opacity);
    out_glow = vec4(mix(bolt.colour, bolt.end_colour, share), opacity * mix(1.0, glow_opacity_at_the_end, share));
}

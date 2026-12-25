#version 450
#extension GL_GOOGLE_include_directive : require

#include "terrain_frame.glsl"

layout(set = 0, binding = 0) uniform sampler2DArray ground;
layout(set = 0, binding = 1) uniform sampler2DArray road_pieces;

layout(location = 0) in vec4 within_tiles;
layout(location = 1) in vec3 light;
layout(location = 2) flat in vec2 odd_tile;
layout(location = 3) flat in uvec2 images;
layout(location = 4) flat in mat2 uv_transform;
layout(location = 6) flat in vec2 uv_origin;
layout(location = 7) flat in mat2 road_uv_transform;
layout(location = 9) flat in vec2 road_uv_origin;

layout(location = 0) out vec4 colour;

const uint no_road = 255u;

void main() {
    vec3 shown = vec3(1.0);
    if (frame.shown.x != 0.0) {
        vec2 within = mix(within_tiles.xy, within_tiles.zw, odd_tile);
        shown = texture(ground, vec3(uv_origin + uv_transform * within, float(images.x))).rgb;
        if (frame.shown.y != 0.0 && images.y != no_road) {
            vec4 road = texture(road_pieces, vec3(road_uv_origin + road_uv_transform * within, float(images.y)));
            shown = mix(shown, road.rgb, road.a);
        }
    }
    // The projection leaves the view depth of the point in w.
    float depth = 1.0 / gl_FragCoord.w;
    colour = vec4(in_fog(shown * light, fog_factor(frame.fog.x, frame.fog.y, depth)), 1.0);
}

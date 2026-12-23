#version 450
#extension GL_GOOGLE_include_directive : require

#include "terrain_frame.glsl"

layout(set = 0, binding = 0) uniform sampler2DArray ground;
layout(set = 0, binding = 1) uniform sampler2DArray road_pieces;

layout(location = 0) in vec4 within_tiles;
layout(location = 1) in vec3 light;
layout(location = 2) flat in vec2 odd_tile;
layout(location = 3) flat in uvec2 pictures;
layout(location = 4) flat in mat2 laid;
layout(location = 6) flat in vec2 laid_from;
layout(location = 7) flat in mat2 road_laid;
layout(location = 9) flat in vec2 road_laid_from;

layout(location = 0) out vec4 colour;

const uint no_road = 255u;

void main() {
    vec3 shown = vec3(1.0);
    if (frame.shown.x != 0.0) {
        vec2 within = mix(within_tiles.xy, within_tiles.zw, odd_tile);
        shown = texture(ground, vec3(laid_from + laid * within, float(pictures.x))).rgb;
        if (frame.shown.y != 0.0 && pictures.y != no_road) {
            vec4 road = texture(road_pieces, vec3(road_laid_from + road_laid * within, float(pictures.y)));
            shown = mix(shown, road.rgb, road.a);
        }
    }
    // The projection leaves in w how deep into the view the point lies.
    float depth = 1.0 / gl_FragCoord.w;
    colour = vec4(in_fog(shown * light, fog_left(frame.fog.x, frame.fog.y, depth)), 1.0);
}

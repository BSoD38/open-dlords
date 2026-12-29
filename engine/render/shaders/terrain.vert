#version 450
#extension GL_GOOGLE_include_directive : require

#include "terrain_frame.glsl"

layout(push_constant) uniform Block {
    mat4 to_clip;
    vec4 from_camera; // the block's origin, relative to the camera
} block;

layout(location = 0) in float height;
layout(location = 1) in uvec4 noise_and_shade;
// For the tile centred on this point: texture (two bytes), road, laying (orientation).
layout(location = 2) in uvec4 tile;

// The point's position within a tile along x and z, from 0 to 1: in xy for a tile of even index
// along that axis, in zw for one of odd index. A point between two tiles is at 1 in the one and
// at 0 in the other, and values this small interpolate between the points without loss.
layout(location = 0) out vec4 out_within;
layout(location = 1) out vec3 out_light;
// Flat outputs: a triangle takes them from its provoking vertex, which is the centre of its tile.
// 1 along an axis where the tile's index is odd.
layout(location = 2) flat out vec2 out_odd_tile;
layout(location = 3) flat out uvec2 out_textures;
layout(location = 4) flat out mat2 out_laid;
layout(location = 6) flat out vec2 out_laid_from;
layout(location = 7) flat out mat2 out_road_laid;
layout(location = 9) flat out vec2 out_road_laid_from;

// A block's grid, as in odl::formats::Terrain.
const int points_per_side = 129;
const float cell_size = 1024.0;
const float cells_per_tile = 2.0;

// The constants of the game's vertex routine (1.5C 00536760).
const float noise_strength = 0.140625;
const float noise_centre = 18.0;

// odl::terrain::tile_texture_coordinates, before the inset.
vec2 tile_texture_coordinates(vec2 within, uint laying) {
    bool mirrored = (laying & 4u) != 0u;
    vec2 at = vec2(mirrored ? 1.0 - within.x : within.x, 1.0 - within.y);
    for (uint turn = 0u; turn < (laying & 3u); ++turn) {
        at = mirrored ? vec2(1.0 - at.y, at.x) : vec2(at.y, 1.0 - at.x);
    }
    return at;
}

// A texture's coordinates are `from` + `uv_transform` * (the position within the tile, from 0 to 1 along
// x and z), with the texture inset from its edges by the frame's inset.
void lay(uint laying, out mat2 uv_transform, out vec2 from) {
    float kept = 1.0 - 2.0 * frame.shown.z;
    vec2 corner = tile_texture_coordinates(vec2(0.0), laying);
    uv_transform = mat2(tile_texture_coordinates(vec2(1.0, 0.0), laying) - corner,
                        tile_texture_coordinates(vec2(0.0, 1.0), laying) - corner) * kept;
    from = frame.shown.z + corner * kept;
}

void main() {
    ivec2 point = ivec2(gl_VertexIndex % points_per_side, gl_VertexIndex / points_per_side);
    vec3 position = vec3(float(point.x) * cell_size, height, float(point.y) * cell_size);
    gl_Position = block.to_clip * vec4(position, 1.0);
    out_within = vec4(point % 4, (point + 2) % 4) / cells_per_tile;
    vec2 lit = lit_by_ground_lights(position + block.from_camera.xyz, float(noise_and_shade.a));
    vec3 own = clamp(lit.x + vec3(noise_and_shade.rgb) * noise_strength - noise_centre, 0.0, 255.0);
    out_light = frame.day.a != 0.0 ? ground_colour(own, frame.day.rgb, lit.y) : vec3(1.0);

    out_odd_tile = vec2(((point - 1) / 2) & 1);
    out_textures = uvec2(tile.x | tile.y << 8, tile.z);
    lay(tile.w, out_laid, out_laid_from);
    lay(tile.w >> 3, out_road_laid, out_road_laid_from);
}

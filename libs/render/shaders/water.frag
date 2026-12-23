#version 450

layout(push_constant) uniform Frame {
    mat4 to_clip;
    vec4 eye;
    vec2 lightmap_texel;
    vec2 slide;
    vec2 turn; // cosine and sine
    float lightmap_shift;
    float lit;
} frame;

layout(set = 0, binding = 0) uniform sampler2D waves;
layout(set = 0, binding = 1) uniform sampler2D mirrored;
layout(set = 0, binding = 2) uniform sampler2D lightmap;

layout(location = 0) in vec2 wave_coordinates;
layout(location = 1) in vec2 lightmap_coordinates;
layout(location = 2) in vec3 to_eye;

layout(location = 0) out vec4 colour;

// The numbers the game gives its shaders BumpWaveF and BumpWaveP (docs/systems/level-drawing.md).
const float bend = 0.04;
const float lean = 0.02;
const vec3 glint = vec3(0.5, 0.45, 0.35);
const float thinnest = 0.75;

void main() {
    vec2 slope = texture(waves, wave_coordinates).rg;
    vec2 with_turn = frame.turn.x * slope;
    vec2 across_turn = frame.turn.y * slope;
    vec3 towards_eye = normalize(to_eye);

    vec2 seen = 0.5 - towards_eye.xz + bend * vec2(with_turn.x + across_turn.y, with_turn.y - across_turn.x);
    vec4 mirror = texture(mirrored, seen);

    vec2 leaning = clamp(lean * vec2(with_turn.x - across_turn.y, across_turn.x + with_turn.y), 0.0, 1.0);
    float facing = clamp(dot(vec3(leaning.x, 1.0, leaning.y), towards_eye), 0.0, 1.0);

    vec3 water = clamp(mirror.rgb * (1.0 - facing) + glint * mirror.a, 0.0, 1.0);
    vec3 light = frame.lit != 0.0 ? texture(lightmap, lightmap_coordinates).rgb : vec3(1.0);
    colour = vec4(water * light, min(thinnest * (2.0 - facing), 1.0));
}

#version 450

layout(set = 0, binding = 1) uniform sampler2DArray frames;

layout(location = 0) in vec2 coordinates;
layout(location = 1) in vec4 core;
layout(location = 2) in vec4 glow;

layout(location = 0) out vec4 colour;

// The game's alpha test keeps a pixel of lightning from this alpha.
const float least_alpha = 25.0 / 255.0;

void main() {
    // The core is the upper half of the texture, white where it is opaque, and the glow the lower.
    vec4 core_texel = texture(frames, vec3(coordinates.x, coordinates.y * 0.5, 0.0));
    vec4 glow_texel = texture(frames, vec3(coordinates.x, coordinates.y * 0.5 + 0.5, 0.0));
    float core_alpha = core_texel.a * core.a;
    float glow_alpha = glow_texel.a * glow.a;
    vec3 light = step(least_alpha, core_alpha) * core_alpha * mix(core.rgb, core_texel.rgb, core_texel.a) +
                 step(least_alpha, glow_alpha) * glow_alpha * glow.rgb * glow_texel.rgb;
    colour = vec4(light, 1.0);
}

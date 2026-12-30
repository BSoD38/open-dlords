#version 450

// Its colours are multiplied by their alpha.
layout(set = 0, binding = 0) uniform sampler2D image;

layout(location = 0) in vec2 coordinates;
layout(location = 1) flat in vec4 bounds;
layout(location = 2) flat in vec4 tint;

layout(location = 0) out vec4 colour;

void main() {
    // A filtered sample at the edge of the source would take in the texel beside it, which
    // belongs to another sprite of the texture.
    colour = texture(image, clamp(coordinates, bounds.xy, bounds.zw)) * tint;
}

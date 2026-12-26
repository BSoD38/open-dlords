#version 450

layout(set = 0, binding = 1) uniform sampler2DArray frames;

layout(location = 0) in vec3 coordinates;
layout(location = 1) flat in float opacity;

layout(location = 0) out vec4 colour;

void main() {
    vec4 texel = texture(frames, coordinates);
    float alpha = texel.a * opacity;
    // Direct3D's alpha test compares the alpha as an integer out of 255, and the game draws a
    // pixel of an effect from 1.
    if (floor(alpha * 255.0 + 0.5) < 1.0) {
        discard;
    }
    colour = vec4(texel.rgb, alpha);
}

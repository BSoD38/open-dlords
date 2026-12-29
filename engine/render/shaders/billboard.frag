#version 450

layout(set = 0, binding = 1) uniform sampler2DArray frames;

layout(location = 0) in vec3 coordinates;
// rgb: multiplies the texture's colour; a: the opacity.
layout(location = 1) flat in vec4 tint;

layout(location = 0) out vec4 colour;

void main() {
    vec4 texel = texture(frames, coordinates);
    float alpha = texel.a * tint.a;
    // Direct3D's alpha test compares the alpha as an integer out of 255, and the game draws an
    // effect's pixel only if it is at least 1.
    if (floor(alpha * 255.0 + 0.5) < 1.0) {
        discard;
    }
    colour = vec4(texel.rgb * tint.rgb, alpha);
}

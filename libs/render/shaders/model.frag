#version 450

layout(set = 0, binding = 1) uniform sampler2D picture;

layout(push_constant) uniform Batch {
    mat4 placement;
    vec2 scroll;
    float alpha_reference;
    float lit;
    float keeps_alpha;
} batch;

layout(location = 0) in vec2 coordinates;
layout(location = 1) in vec3 light;

layout(location = 0) out vec4 colour;

void main() {
    vec4 texel = texture(picture, coordinates);
    float alpha = batch.keeps_alpha != 0.0 ? texel.a : 1.0;
    // Direct3D tests the alpha as a whole number of 255.
    if (floor(alpha * 255.0 + 0.5) < batch.alpha_reference) {
        discard;
    }
    colour = vec4(texel.rgb * light, alpha);
}

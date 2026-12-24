#version 450
#extension GL_GOOGLE_include_directive : require

#include "model_frame.glsl"

layout(set = 0, binding = 1) uniform sampler2D picture;

// From the corners of the leaf: model_leaf.vert.
layout(location = 0) in vec2 coordinates;
layout(location = 1) in vec3 share;
layout(location = 2) in vec3 glint;
layout(location = 3) in float left_by_the_fog;

layout(location = 0) out vec4 colour;

void main() {
    vec4 texel = texture(picture, coordinates);
    // Direct3D tests the alpha as a whole number of 255.
    if (floor(texel.a * 255.0 + 0.5) < batch.alpha_reference) {
        discard;
    }
    colour = vec4(mix(frame.fog_colour.rgb, share * texel.rgb + glint, left_by_the_fog), texel.a);
}

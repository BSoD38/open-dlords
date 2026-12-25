#version 450
#extension GL_GOOGLE_include_directive : require

#include "cover_frame.glsl"

layout(set = 0, binding = 1) uniform sampler2D image;

layout(location = 0) in vec2 coordinates;
layout(location = 1) flat in vec3 light;
layout(location = 2) flat in float opacity;
layout(location = 3) in float left_by_the_fog;

layout(location = 0) out vec4 colour;

// Out of 255. Direct3D's alpha test passes a pixel whose alpha is at least the reference.
const float alpha_reference = 40.0;

void main() {
    vec4 texel = texture(image, coordinates);
    float alpha = texel.a * opacity;
    // Direct3D's alpha test compares the alpha as an integer out of 255.
    if (floor(alpha * 255.0 + 0.5) < alpha_reference) {
        discard;
    }
    // Only a sprite that fades is alpha-blended.
    colour = vec4(mix(frame.fog_colour.rgb, texel.rgb * light, left_by_the_fog), opacity < 1.0 ? alpha : 1.0);
}

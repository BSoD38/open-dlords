#version 450
#extension GL_GOOGLE_include_directive : require

#include "fog.glsl"
#include "model_frame.glsl"
#include "model_sun.glsl"
#include "model_lighting.glsl"

layout(set = 0, binding = 1) uniform sampler2D picture;

layout(location = 0) in vec2 coordinates;
layout(location = 1) in vec3 position;
layout(location = 2) in vec3 outward;
// Of a copy in the sun.
layout(location = 3) flat in Sun sun;

layout(location = 0) out vec4 colour;

vec3 lit(vec3 surface) {
    vec3 facing_out = pointing(outward);
    Lit by;
    if (in_the_sun) {
        by = lit_by_the_sun(sun, position, facing_out);
    } else {
        by = lit_by(batch.lighting, position, facing_out);
    }
    return by.share * surface + by.glint;
}

void main() {
    vec4 texel = texture(picture, coordinates);
    float alpha = batch.keeps_alpha != 0.0 ? texel.a : 1.0;
    // Direct3D tests the alpha as a whole number of 255.
    if (floor(alpha * 255.0 + 0.5) < batch.alpha_reference) {
        discard;
    }
    colour = vec4(batch.lit != 0.0 ? lit(texel.rgb) : texel.rgb, alpha);
    if (frame.fog_colour.a != 0.0) {
        float away = distance(frame.eye.xyz, position);
        colour.rgb = mix(frame.fog_colour.rgb, colour.rgb, fog_left(frame.fog.x, frame.fog.y, away));
    }
}

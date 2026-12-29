#version 450
#extension GL_GOOGLE_include_directive : require

#include "fog.glsl"
#include "model_frame.glsl"
#include "model_sun.glsl"
#include "model_lighting.glsl"

layout(set = 0, binding = 1) uniform sampler2D image;

layout(location = 0) in vec2 coordinates;
layout(location = 1) in vec3 position;
layout(location = 2) in vec3 interpolated_normal;
// Only set for instances lit by the sun.
layout(location = 3) flat in Sun sun;

layout(location = 0) out vec4 colour;

vec3 lit(vec3 surface) {
    vec3 normal = normalized_or_zero(interpolated_normal);
    Lit by;
    if (sunlit) {
        by = lit_by_the_sun(sun, batch.lighting, position, normal);
    } else {
        by = lit_by(batch.lighting, position, normal);
    }
    return by.diffuse * surface + by.specular;
}

void main() {
    vec4 texel = texture(image, coordinates);
    float alpha = batch.alpha_factor != 0.0 ? texel.a * batch.alpha_factor : 1.0;
    // Direct3D's alpha test compares the alpha as an integer out of 255.
    if (floor(alpha * 255.0 + 0.5) < batch.alpha_reference) {
        discard;
    }
    colour = vec4(batch.lit != 0.0 ? lit(texel.rgb) : texel.rgb, alpha);
    if (frame.fog_colour.a != 0.0) {
        float distance_to_camera = distance(frame.camera_position.xyz, position);
        colour.rgb = mix(frame.fog_colour.rgb, colour.rgb, fog_factor(frame.fog.x, frame.fog.y, distance_to_camera));
    }
}

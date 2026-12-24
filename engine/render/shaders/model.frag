#version 450
#extension GL_GOOGLE_include_directive : require

#include "model_frame.glsl"

layout(set = 0, binding = 1) uniform sampler2D picture;

struct Lighting {
    vec4 ambient;
    vec4 highlight;
    uint first_light;
    uint light_count;
};

struct Light {
    // xyz: where it is; w: how far it reaches. w 0: a far light, xyz the way towards it.
    vec4 place;
    vec4 colour;
};

layout(std430, set = 1, binding = 0) readonly buffer Lightings {
    Lighting lightings[];
};

layout(std430, set = 1, binding = 1) readonly buffer Lights {
    Light lights[];
};

layout(location = 0) in vec2 coordinates;
layout(location = 1) in vec3 position;
layout(location = 2) in vec3 outward;
// Of a copy in the sun: its light, the one of model_sun.glsl.
layout(location = 3) flat in vec4 sun_place;
layout(location = 4) flat in vec3 sun_colour;
layout(location = 5) flat in vec3 sun_ambient;

layout(location = 0) out vec4 colour;

vec3 pointing(vec3 direction) {
    float size = length(direction);
    return size > 0.0 ? direction / size : vec3(0.0);
}

// The sums of the game's shaders for a model: docs/systems/model-drawing.md.
vec3 lit(vec3 surface) {
    vec3 facing_out = pointing(outward);
    if (in_the_sun) {
        // The main light alone, which mirrors nothing.
        vec3 away = sun_place.xyz - position;
        vec3 reaching = sun_colour * (max(sun_place.w - length(away), 0.0) / sun_place.w);
        float facing = max(dot(facing_out, pointing(away)), 0.0);
        return min(min(reaching, vec3(1.0)) * min(facing, 1.0) + min(sun_ambient, vec3(1.0)), vec3(1.0)) * surface;
    }
    Lighting lighting = lightings[batch.lighting];
    vec3 from_main = vec3(0.0);
    vec3 from_the_rest = lighting.ambient.rgb;
    float glint = 0.0;
    for (uint i = 0; i < lighting.light_count; ++i) {
        Light light = lights[lighting.first_light + i];
        vec3 towards = light.place.xyz;
        float strength = 1.0;
        if (light.place.w > 0.0) {
            vec3 away = light.place.xyz - position;
            towards = pointing(away);
            strength = max(light.place.w - length(away), 0.0) / light.place.w;
        }
        float facing = max(dot(facing_out, towards), 0.0);
        vec3 reaching = light.colour.rgb * strength;
        if (i == 0) {
            from_main = min(reaching, vec3(1.0)) * min(facing, 1.0);
            vec3 halfway = (towards + pointing(frame.eye.xyz - position)) * 0.5;
            glint = clamp(dot(facing_out, halfway), 0.0, 1.0);
            glint = clamp(glint * (2.0 * glint - 1.0), 0.0, 1.0);
            glint = clamp(glint * (2.0 * glint - 1.0), 0.0, 1.0);
            glint *= glint;
        } else {
            from_the_rest += reaching * facing;
        }
    }
    return min(from_main + min(from_the_rest, vec3(1.0)), vec3(1.0)) * surface + glint * lighting.highlight.rgb;
}

// What a point that far from the eye keeps of its own colour.
float fog_left(float away) {
    float start = frame.fog.x;
    float end = frame.fog.y;
    if (away <= start || end < start) {
        return 1.0;
    }
    return end > start ? clamp(1.0 - (away - start) / (end - start), 0.0, 1.0) : 0.0;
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
        colour.rgb = mix(frame.fog_colour.rgb, colour.rgb, fog_left(distance(frame.eye.xyz, position)));
    }
}

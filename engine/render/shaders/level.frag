#version 450
#extension GL_GOOGLE_include_directive : require

#include "level_frame.glsl"

layout(set = 0, binding = 0) uniform sampler2D image;
layout(set = 0, binding = 1) uniform sampler2D lightmap;

layout(location = 0) in vec2 coordinates;
layout(location = 1) in vec2 lightmap_coordinates;
layout(location = 2) in vec3 position;
layout(location = 3) flat in vec3 normal;
layout(location = 4) flat in vec3 along_s;
layout(location = 5) flat in vec3 along_t;

layout(location = 0) out vec4 colour;

void main() {
    vec3 wall = frame.textured != 0.0 ? texture(image, coordinates).rgb : vec3(1.0);
    vec3 light = vec3(1.0);
    if (frame.lit != 0.0) {
        light = max(texture(lightmap, lightmap_coordinates).rgb, moving_light(position, normal, along_s, along_t));
    }
    // The projection leaves the view depth of the point in w.
    float depth = 1.0 / gl_FragCoord.w;
    float left = mix(1.0, fog_factor(frame.fog.x, frame.fog.y, depth), frame.fog_colour.a);
    colour = vec4(in_fog(wall * light, left), 1.0);
}

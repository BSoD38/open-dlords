#version 450

layout(set = 0, binding = 0) uniform sampler2D large_cloud;
layout(set = 0, binding = 1) uniform sampler2D small_cloud;
layout(set = 0, binding = 2) uniform sampler2D moon;

layout(location = 0) in vec2 coordinates;
layout(location = 1) in vec4 light;
layout(location = 2) flat in float picture;

layout(location = 0) out vec4 colour;

void main() {
    // The pictures have one level of detail each.
    vec4 texel = picture < 0.5   ? textureLod(large_cloud, coordinates, 0.0)
                 : picture < 1.5 ? textureLod(small_cloud, coordinates, 0.0)
                                 : textureLod(moon, coordinates, 0.0);
    colour = vec4(texel.rgb * light.rgb, texel.a * light.a);
}

#version 450

// docs/systems/sky-drawing.md
layout(push_constant) uniform Frame {
    mat4 view_projection;
} frame;

// xyz: camera-relative; w: the texture index.
layout(location = 0) in vec4 position_and_texture;
layout(location = 1) in vec2 coordinates;
// rgb: the light; a: multiplies the texture's alpha.
layout(location = 2) in vec4 light;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) out vec4 out_light;
layout(location = 2) flat out float out_texture;

void main() {
    vec4 clip = frame.view_projection * vec4(position_and_texture.xyz, 1.0);
    // At the middle of the depth range, so that neither the near nor the far plane clips the sky.
    gl_Position = vec4(clip.xy, 0.5 * clip.w, clip.w);
    out_coordinates = coordinates;
    out_light = light;
    out_texture = position_and_texture.w;
}

#version 450

// docs/systems/sky-drawing.md#the-steam-releases-sky-of-models
layout(push_constant) uniform Frame {
    mat4 view_projection;
    vec4 viewer; // xyz: the viewer's camera-relative position
    vec4 light;  // xyz: its position, relative to the viewer; w: its range
    vec4 colour; // rgb: the light's colour; a: the model's opacity
} frame;

// Relative to the viewer.
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 coordinates;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) out vec3 out_position;
layout(location = 2) out vec3 out_normal;

void main() {
    vec4 clip = frame.view_projection * vec4(frame.viewer.xyz + position, 1.0);
    // At the middle of the depth range, so that neither the near nor the far plane clips the sky.
    gl_Position = vec4(clip.xy, 0.5 * clip.w, clip.w);
    out_coordinates = coordinates;
    out_position = position;
    out_normal = normal;
}

#version 450

// docs/systems/sky-drawing.md
layout(push_constant) uniform Frame {
    mat4 eye_to_clip;
} frame;

// xyz: from the eye; w: which picture.
layout(location = 0) in vec4 place_and_picture;
layout(location = 1) in vec2 coordinates;
// a: how much of the picture's alpha is kept.
layout(location = 2) in vec4 light;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) out vec4 out_light;
layout(location = 2) flat out float out_picture;

void main() {
    vec4 clip = frame.eye_to_clip * vec4(place_and_picture.xyz, 1.0);
    // In the middle of the view's depth, so that neither end of the view cuts the sky.
    gl_Position = vec4(clip.xy, 0.5 * clip.w, clip.w);
    out_coordinates = coordinates;
    out_light = light;
    out_picture = place_and_picture.w;
}

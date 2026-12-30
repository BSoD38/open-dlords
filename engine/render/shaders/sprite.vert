#version 450

layout(push_constant) uniform Frame {
    // How far one pixel of the screen moves a vertex in clip space.
    vec2 clip_per_pixel;
} frame;

// One instance per sprite. target: the left, the top, the width and the height on the screen, in
// pixels from its top left corner. source: the same in the texture, in texture coordinates.
// bounds: the centres of the first and of the last texel of the source, in texture coordinates.
// tint: multiplies each texel, its colour multiplied by its alpha as the texels are.
layout(location = 0) in vec4 target;
layout(location = 1) in vec4 source;
layout(location = 2) in vec4 bounds;
layout(location = 3) in vec4 tint;

layout(location = 0) out vec2 out_coordinates;
layout(location = 1) flat out vec4 out_bounds;
layout(location = 2) flat out vec4 out_tint;

void main() {
    // A triangle strip: the two top corners, then the two bottom corners.
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    gl_Position = vec4((target.xy + corner * target.zw) * frame.clip_per_pixel - 1.0, 0.0, 1.0);
    out_coordinates = source.xy + corner * source.zw;
    out_bounds = bounds;
    out_tint = tint;
}

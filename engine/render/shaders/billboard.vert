#version 450

layout(set = 0, binding = 0) uniform Frame {
    mat4 view_projection;
    // How far a unit across and a unit up the view moves a vertex in clip space.
    vec4 clip_per_unit;
} frame;

layout(push_constant) uniform Batch {
    // How far across and down the texture a billboard's texture coordinates extend.
    vec2 uv_extent;
} batch;

// A billboard, one per instance: its centre relative to the camera with its opacity, then half
// its width and height with the layer of its frame, then what its texture is multiplied by.
layout(location = 0) in vec4 centre_and_opacity;
layout(location = 1) in vec4 shape;
layout(location = 2) in vec3 colour;

layout(location = 0) out vec3 out_coordinates;
layout(location = 1) flat out vec4 out_colour;

void main() {
    // A triangle strip: the two top corners, then the two bottom corners.
    bool top = gl_VertexIndex < 2;
    bool left = (gl_VertexIndex & 1) == 0;
    // Every corner is at the view depth of the centre: the quad faces the view plane.
    gl_Position = frame.view_projection * vec4(centre_and_opacity.xyz, 1.0);
    gl_Position.x += (left ? -shape.x : shape.x) * frame.clip_per_unit.x;
    gl_Position.y += (top ? -shape.y : shape.y) * frame.clip_per_unit.y;
    out_coordinates = vec3(left ? 0.0 : batch.uv_extent.x, top ? 0.0 : batch.uv_extent.y, shape.z);
    out_colour = vec4(colour, centre_and_opacity.w);
}

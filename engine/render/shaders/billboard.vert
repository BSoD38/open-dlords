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
// its width and height with the layer of its frame and whether it lies along its own axes, then
// what its texture is multiplied by and those axes.
layout(location = 0) in vec4 centre_and_opacity;
layout(location = 1) in vec4 shape;
layout(location = 2) in vec3 colour;
layout(location = 3) in vec3 across;
layout(location = 4) in vec3 up;

layout(location = 0) out vec3 out_coordinates;
layout(location = 1) flat out vec4 out_colour;

void main() {
    // A triangle strip: the two top corners, then the two bottom corners.
    bool top = gl_VertexIndex < 2;
    bool left = (gl_VertexIndex & 1) == 0;
    if (shape.w != 0.0) {
        vec3 corner = centre_and_opacity.xyz + across * (left ? -shape.x : shape.x) +
                      up * (top ? shape.y : -shape.y);
        gl_Position = frame.view_projection * vec4(corner, 1.0);
    } else {
        // Every corner is at the view depth of the centre: the quad faces the view plane.
        gl_Position = frame.view_projection * vec4(centre_and_opacity.xyz, 1.0);
        gl_Position.x += (left ? -shape.x : shape.x) * frame.clip_per_unit.x;
        gl_Position.y += (top ? -shape.y : shape.y) * frame.clip_per_unit.y;
    }
    out_coordinates = vec3(left ? 0.0 : batch.uv_extent.x, top ? 0.0 : batch.uv_extent.y, shape.z);
    out_colour = vec4(colour, centre_and_opacity.w);
}

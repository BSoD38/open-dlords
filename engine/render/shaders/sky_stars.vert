#version 450

// docs/systems/sky-drawing.md#the-stars
layout(push_constant) uniform Frame {
    mat4 view_projection;
    vec4 fog;      // rgb: the fog colour, out of 255; a: the intensity of the stars
    vec2 extent;   // in pixels
    float size;    // the size of a star, in whole pixels
    uint clock;    // in units of 1/256 of the time between two twinkles
} frame;

// xyz: the unit direction from the camera; w: the brightness, out of 255.
layout(location = 0) in vec4 star;

layout(location = 0) flat out vec3 out_colour;

const float max_channel = 255.0;
// sky::star_twinkle
const float least_twinkle = -16.0;
const float twinkle_step = 6.0;

// sky::scrambled
uint scrambled(uint value) {
    value ^= value >> 16;
    value *= 0x7FEB352Du;
    value ^= value >> 15;
    value *= 0x846CA68Bu;
    value ^= value >> 16;
    return value;
}

void main() {
    vec4 clip = frame.view_projection * vec4(star.xyz, 0.0);
    // A star behind the camera is a degenerate quad, and so rasterises no fragments.
    if (clip.w <= 0.0) {
        gl_Position = vec4(0.0, 0.0, 0.0, 1.0);
        out_colour = vec3(0.0);
        return;
    }
    // Corners are snapped to whole pixels, so that rasterizer rounding gives every star the same pixel count.
    vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    vec2 at = (clip.xy / clip.w * 0.5 + 0.5) * frame.extent;
    vec2 first = floor(at - 0.5 * (frame.size - 1.0));
    gl_Position = vec4((first + corner * frame.size) / frame.extent * 2.0 - 1.0, 0.0, 1.0);

    // sky::star_chance and sky::star_colour
    uint own = scrambled(uint(gl_InstanceIndex));
    uint twinkle = (frame.clock + (own & 255u)) >> 8;
    float chance = float(scrambled(own + twinkle) >> 29);
    float grey = clamp(star.w + least_twinkle + twinkle_step * chance, 0.0, max_channel);
    out_colour = floor((grey - frame.fog.rgb) * frame.fog.a + frame.fog.rgb) / max_channel;
}

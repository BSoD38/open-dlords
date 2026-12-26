// The light sources on the overworld's ground, as a member `ground_lights` of a shader's `frame`
// uniform block: docs/systems/terrain-drawing.md#lights.
const int max_ground_lights = 16;

struct GroundLight {
    vec4 position; // relative to the camera; w: the radius
    vec4 strength; // x: what it raises the ground's shade to at its centre, out of 255
};

struct GroundLights {
    vec4 rules; // x: how many lights; y: how much of a point's light is blended in; z: 1 where that is the tint
    vec4 tint;  // out of 255
    GroundLight lights[max_ground_lights];
};

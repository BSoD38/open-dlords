// The light that an instance in the sun has of its own: docs/systems/model-drawing.md#the-sun.
struct Sun {
    vec4 position; // w: its range
    vec3 colour;
    vec3 ambient;
};

// `sphere` is the instance's bounding sphere, in world space as `frame.camera_position` is, and `shade` the
// fraction of the sunlight that reaches the instance, from 0 to 1.
Sun sun_of(vec4 sphere, float shade) {
    Sun sun;
    sun.position.xyz = sphere.xyz + frame.sun_offset_per_radius.xyz * sphere.w + frame.sun_offset.xyz;
    sun.position.w = max(frame.sun_offset_per_radius.w * sphere.w, 1.0);
    sun.colour = frame.sun_colour.rgb * shade;
    sun.ambient = frame.sun_ambient.rgb * shade +
        clamp(frame.sun_ambient_boost.x + frame.sun_ambient_boost.y * shade, 0.0, 1.0);
    return sun;
}

// The light that a copy in the sun has of its own: docs/systems/model-drawing.md#the-sun.
struct Sun {
    vec4 place; // w: how far it reaches
    vec3 colour;
    vec3 ambient;
};

// `ball` is the one the copy is taken for, where the eye of the view is, and `shade` what the
// copy has of the day's light, from 0 to 1.
Sun sun_of(vec4 ball, float shade) {
    Sun sun;
    sun.place.xyz = ball.xyz + frame.sun_aside.xyz * ball.w + frame.sun_raised.xyz;
    sun.place.w = max(frame.sun_aside.w * ball.w, 1.0);
    sun.colour = frame.sun_colour.rgb * shade;
    sun.ambient = frame.sun_ambient.rgb * shade + clamp(frame.sun_lift.x + frame.sun_lift.y * shade, 0.0, 1.0);
    return sun;
}

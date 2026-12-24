// The light that a copy in the sun has of its own: docs/systems/model-drawing.md#the-sun.
layout(location = 3) flat out vec4 out_sun_place; // w: how far it reaches
layout(location = 4) flat out vec3 out_sun_colour;
layout(location = 5) flat out vec3 out_sun_ambient;

// `ball` is the one the copy is taken for, where the eye of the view is, and `shade` what the
// copy has of the day's light, from 0 to 1.
void light_by_the_sun(vec4 ball, float shade) {
    out_sun_place = vec4(ball.xyz + frame.sun_aside.xyz * ball.w + frame.sun_raised.xyz,
                         max(frame.sun_aside.w * ball.w, 1.0));
    out_sun_colour = frame.sun_colour.rgb * shade;
    out_sun_ambient = frame.sun_ambient.rgb * shade + clamp(frame.sun_lift.x + frame.sun_lift.y * shade, 0.0, 1.0);
}

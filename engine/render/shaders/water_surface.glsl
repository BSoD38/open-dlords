// The numbers the game gives its water shaders (docs/systems/level-drawing.md).
const float water_bend = 0.04;
const float water_lean = 0.02;
const vec3 water_glint = vec3(0.5, 0.45, 0.35);
const float water_thinnest = 0.75;

// The colour of the game's water before its light, and how much it hides of what is under it.
// `turn` is the cosine and the sine of the angle the waves are turned by.
vec4 water_surface(sampler2D waves, sampler2D mirrored, vec2 wave_coordinates, vec2 turn, vec3 towards_eye) {
    vec2 slope = texture(waves, wave_coordinates).rg;
    vec2 with_turn = turn.x * slope;
    vec2 across_turn = turn.y * slope;

    vec2 seen = 0.5 - towards_eye.xz + water_bend * vec2(with_turn.x + across_turn.y, with_turn.y - across_turn.x);
    vec4 mirror = texture(mirrored, seen);

    vec2 leaning = clamp(water_lean * vec2(with_turn.x - across_turn.y, across_turn.x + with_turn.y), 0.0, 1.0);
    float facing = clamp(dot(vec3(leaning.x, 1.0, leaning.y), towards_eye), 0.0, 1.0);

    vec3 surface = clamp(mirror.rgb * (1.0 - facing) + water_glint * mirror.a, 0.0, 1.0);
    return vec4(surface, min(water_thinnest * (2.0 - facing), 1.0));
}

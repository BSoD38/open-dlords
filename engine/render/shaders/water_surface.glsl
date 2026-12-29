// The constants the game gives its water shaders (docs/systems/level-drawing.md).
const float water_bend = 0.04;
const float water_lean = 0.02;
const vec3 water_specular = vec3(0.5, 0.45, 0.35);
const float water_min_opacity = 0.75;

// rgb: the colour of the game's water before lighting; a: its opacity. `rotation` is the cosine and the
// sine of the angle the waves are rotated by.
vec4 water_surface(sampler2D bump_map, sampler2D reflection, vec2 wave_coordinates, vec2 rotation,
                   vec3 towards_camera) {
    vec2 slope = texture(bump_map, wave_coordinates).rg;
    vec2 with_rotation = rotation.x * slope;
    vec2 across_rotation = rotation.y * slope;

    vec2 seen = 0.5 - towards_camera.xz +
        water_bend * vec2(with_rotation.x + across_rotation.y, with_rotation.y - across_rotation.x);
    vec4 reflected = texture(reflection, seen);

    vec2 leaning = clamp(water_lean * vec2(with_rotation.x - across_rotation.y, across_rotation.x + with_rotation.y),
                         0.0, 1.0);
    float facing = clamp(dot(vec3(leaning.x, 1.0, leaning.y), towards_camera), 0.0, 1.0);

    vec3 surface = clamp(reflected.rgb * (1.0 - facing) + water_specular * reflected.a, 0.0, 1.0);
    return vec4(surface, min(water_min_opacity * (2.0 - facing), 1.0));
}

// The sums of the game's shaders for a model: docs/systems/model-drawing.md#the-sums.
struct Lighting {
    vec4 ambient;
    vec4 highlight;
    uint first_light;
    uint light_count;
};

struct Light {
    // xyz: where it is; w: how far it reaches. w 0: a far light, xyz the way towards it.
    vec4 place;
    vec4 colour;
};

layout(std430, set = 1, binding = 0) readonly buffer Lightings {
    Lighting lightings[];
};

layout(std430, set = 1, binding = 1) readonly buffer Lights {
    Light lights[];
};

// What a point shows of its surface's colour, and what it shows besides.
struct Lit {
    vec3 share;
    vec3 glint;
};

vec3 pointing(vec3 direction) {
    float size = length(direction);
    return size > 0.0 ? direction / size : vec3(0.0);
}

// `facing_out` has a length of 1, here and below.
Lit lit_by_the_sun(Sun sun, vec3 position, vec3 facing_out) {
    // The main light alone, which mirrors nothing.
    vec3 away = sun.place.xyz - position;
    vec3 reaching = sun.colour * (max(sun.place.w - length(away), 0.0) / sun.place.w);
    float facing = max(dot(facing_out, pointing(away)), 0.0);
    return Lit(min(min(reaching, vec3(1.0)) * min(facing, 1.0) + min(sun.ambient, vec3(1.0)), vec3(1.0)), vec3(0.0));
}

Lit lit_by(uint lighting_index, vec3 position, vec3 facing_out) {
    Lighting lighting = lightings[lighting_index];
    vec3 from_main = vec3(0.0);
    vec3 from_the_rest = lighting.ambient.rgb;
    float glint = 0.0;
    for (uint i = 0; i < lighting.light_count; ++i) {
        Light light = lights[lighting.first_light + i];
        vec3 towards = light.place.xyz;
        float strength = 1.0;
        if (light.place.w > 0.0) {
            vec3 away = light.place.xyz - position;
            towards = pointing(away);
            strength = max(light.place.w - length(away), 0.0) / light.place.w;
        }
        float facing = max(dot(facing_out, towards), 0.0);
        vec3 reaching = light.colour.rgb * strength;
        if (i == 0) {
            from_main = min(reaching, vec3(1.0)) * min(facing, 1.0);
            vec3 halfway = (towards + pointing(frame.eye.xyz - position)) * 0.5;
            glint = clamp(dot(facing_out, halfway), 0.0, 1.0);
            glint = clamp(glint * (2.0 * glint - 1.0), 0.0, 1.0);
            glint = clamp(glint * (2.0 * glint - 1.0), 0.0, 1.0);
            glint *= glint;
        } else {
            from_the_rest += reaching * facing;
        }
    }
    return Lit(min(from_main + min(from_the_rest, vec3(1.0)), vec3(1.0)), glint * lighting.highlight.rgb);
}

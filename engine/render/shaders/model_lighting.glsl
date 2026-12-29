// The lighting sums of the game's shaders for a model: docs/systems/model-drawing.md#the-sums.
struct Lighting {
    vec4 ambient;
    vec4 specular;
    uint first_light;
    uint light_count;
};

struct Light {
    // xyz: its position; w: its range. w 0: a directional light, xyz the direction towards it.
    vec4 position;
    vec4 colour;
};

layout(std430, set = 1, binding = 0) readonly buffer Lightings {
    Lighting lightings[];
};

layout(std430, set = 1, binding = 1) readonly buffer Lights {
    Light lights[];
};

// The light multiplied into a point's surface colour, and the specular highlight added to it.
struct Lit {
    vec3 diffuse;
    vec3 specular;
};

vec3 normalized_or_zero(vec3 direction) {
    float size = length(direction);
    return size > 0.0 ? direction / size : vec3(0.0);
}

// A light at a surface point: the light that reaches the point, the direction towards the light,
// and the cosine of the angle of incidence, clamped to at least 0.
struct Incident {
    vec3 colour;
    vec3 direction;
    float n_dot_l;
};

// `normal` is the unit surface normal, here and below.
Incident incident(Light light, vec3 position, vec3 normal) {
    vec3 direction = light.position.xyz;
    float attenuation = 1.0;
    if (light.position.w > 0.0) {
        vec3 to_light = light.position.xyz - position;
        direction = normalized_or_zero(to_light);
        attenuation = max(light.position.w - length(to_light), 0.0) / light.position.w;
    }
    return Incident(light.colour.rgb * attenuation, direction, max(dot(normal, direction), 0.0));
}

// The fraction of the specular colour that a main light from `light_direction` adds.
float highlight(vec3 light_direction, vec3 position, vec3 normal) {
    vec3 halfway = (light_direction + normalized_or_zero(frame.camera_position.xyz - position)) * 0.5;
    float specular = clamp(dot(normal, halfway), 0.0, 1.0);
    specular = clamp(specular * (2.0 * specular - 1.0), 0.0, 1.0);
    specular = clamp(specular * (2.0 * specular - 1.0), 0.0, 1.0);
    return specular * specular;
}

// The lighting index that means no lighting.
const uint no_lighting = 0xFFFFFFFFu;

// The sun is the main light, without a specular highlight. `beside` is the index of the lighting
// other than the sun, or `no_lighting`. Its ambient light is added to the sun's. If the alpha of
// that ambient light is not 0, its first light is the main light instead of the sun.
Lit lit_by_the_sun(Sun sun, uint beside, vec3 position, vec3 normal) {
    vec3 to_sun = sun.position.xyz - position;
    vec3 from_the_sun = sun.colour * (max(sun.position.w - length(to_sun), 0.0) / sun.position.w);
    float sun_n_dot_l = max(dot(normal, normalized_or_zero(to_sun)), 0.0);
    vec3 from_main = min(from_the_sun, vec3(1.0)) * min(sun_n_dot_l, 1.0);
    vec3 from_the_rest = sun.ambient;
    vec3 specular = vec3(0.0);
    if (beside != no_lighting) {
        Lighting lighting = lightings[beside];
        from_the_rest += lighting.ambient.rgb;
        for (uint i = 0; i < lighting.light_count; ++i) {
            Incident light = incident(lights[lighting.first_light + i], position, normal);
            if (i == 0 && lighting.ambient.a != 0.0) {
                from_the_rest += from_the_sun * sun_n_dot_l;
                from_main = min(light.colour, vec3(1.0)) * min(light.n_dot_l, 1.0);
                specular = highlight(light.direction, position, normal) * lighting.specular.rgb;
            } else {
                from_the_rest += light.colour * light.n_dot_l;
            }
        }
    }
    return Lit(min(from_main + min(from_the_rest, vec3(1.0)), vec3(1.0)), specular);
}

Lit lit_by(uint lighting_index, vec3 position, vec3 normal) {
    Lighting lighting = lightings[lighting_index];
    vec3 from_main = vec3(0.0);
    vec3 from_the_rest = lighting.ambient.rgb;
    float specular = 0.0;
    for (uint i = 0; i < lighting.light_count; ++i) {
        Incident light = incident(lights[lighting.first_light + i], position, normal);
        if (i == 0) {
            from_main = min(light.colour, vec3(1.0)) * min(light.n_dot_l, 1.0);
            specular = highlight(light.direction, position, normal);
        } else {
            from_the_rest += light.colour * light.n_dot_l;
        }
    }
    return Lit(min(from_main + min(from_the_rest, vec3(1.0)), vec3(1.0)), specular * lighting.specular.rgb);
}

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

// `normal`, the surface normal, is of unit length, here and below.
Lit lit_by_the_sun(Sun sun, vec3 position, vec3 normal) {
    // The main light alone, without a specular highlight.
    vec3 to_light = sun.position.xyz - position;
    vec3 incoming = sun.colour * (max(sun.position.w - length(to_light), 0.0) / sun.position.w);
    float n_dot_l = max(dot(normal, normalized_or_zero(to_light)), 0.0);
    return Lit(min(min(incoming, vec3(1.0)) * min(n_dot_l, 1.0) + min(sun.ambient, vec3(1.0)), vec3(1.0)), vec3(0.0));
}

Lit lit_by(uint lighting_index, vec3 position, vec3 normal) {
    Lighting lighting = lightings[lighting_index];
    vec3 from_main = vec3(0.0);
    vec3 from_the_rest = lighting.ambient.rgb;
    float specular = 0.0;
    for (uint i = 0; i < lighting.light_count; ++i) {
        Light light = lights[lighting.first_light + i];
        vec3 light_direction = light.position.xyz;
        float attenuation = 1.0;
        if (light.position.w > 0.0) {
            vec3 to_light = light.position.xyz - position;
            light_direction = normalized_or_zero(to_light);
            attenuation = max(light.position.w - length(to_light), 0.0) / light.position.w;
        }
        float n_dot_l = max(dot(normal, light_direction), 0.0);
        vec3 incoming = light.colour.rgb * attenuation;
        if (i == 0) {
            from_main = min(incoming, vec3(1.0)) * min(n_dot_l, 1.0);
            vec3 halfway = (light_direction + normalized_or_zero(frame.camera_position.xyz - position)) * 0.5;
            specular = clamp(dot(normal, halfway), 0.0, 1.0);
            specular = clamp(specular * (2.0 * specular - 1.0), 0.0, 1.0);
            specular = clamp(specular * (2.0 * specular - 1.0), 0.0, 1.0);
            specular *= specular;
        } else {
            from_the_rest += incoming * n_dot_l;
        }
    }
    return Lit(min(from_main + min(from_the_rest, vec3(1.0)), vec3(1.0)), specular * lighting.specular.rgb);
}

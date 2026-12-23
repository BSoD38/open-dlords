// What a frame lays over a level's walls and water: docs/systems/level-drawing.md.

struct MovingLight {
    vec4 place;  // xyz: where it is; w: its radius
    vec4 colour; // rgb; a: what a face away from it gets back of the reach
};

layout(std140, set = 1, binding = 0) uniform Frame {
    vec4 fog_colour;      // a: 0 without fog
    vec4 fog;             // start and end by depth, then start and end by distance
    vec2 lightmap_texel;  // one texel of the lightmap, in its coordinates
    float lightmap_shift; // in texels
    float textured;
    float lit;
    uint light_count;
    MovingLight lights[31];
} frame;

vec3 axis(uint number) {
    return vec3(number == 0u ? 1.0 : 0.0, number == 1u ? 1.0 : 0.0, number == 2u ? 1.0 : 0.0);
}

// The most that any moving light gives a point of a face with that plane and those lightmap axes.
vec3 moving_light(vec3 point, vec3 normal, vec3 along_s, vec3 along_t) {
    vec3 most = vec3(0.0);
    for (uint i = 0u; i < frame.light_count; ++i) {
        MovingLight light = frame.lights[i];
        float full_reach = max(light.place.w, 1.0);
        vec3 away = light.place.xyz - point;
        float from_plane = dot(normal, away);
        float reach = min(full_reach, full_reach - abs(from_plane) + light.colour.a);
        vec3 to_foot = away - from_plane * normal;
        float s = abs(dot(to_foot, along_s));
        float t = abs(dot(to_foot, along_t));
        float from_foot = max(s, t) + 0.5 * min(s, t);
        if (reach >= 1.0 && from_foot < reach) {
            most = max(most, light.colour.rgb * ((reach - from_foot) / full_reach));
        }
    }
    return most;
}

// What a point keeps of its own colour in a fog that it is `along` into.
float fog_left(float start, float end, float along) {
    if (along <= start || end < start) {
        return 1.0;
    }
    return end > start ? clamp(1.0 - (along - start) / (end - start), 0.0, 1.0) : 0.0;
}

vec3 in_fog(vec3 colour, float left) {
    return frame.fog_colour.a != 0.0 ? mix(frame.fog_colour.rgb, colour, left) : colour;
}

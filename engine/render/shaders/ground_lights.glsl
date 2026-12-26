// What the light sources of `frame.ground_lights` make of the ground, as odl::terrain has it in
// ground_light.h. To be included after the `frame` uniform block.

// A point's shade as the lights raise it, and how much of them reaches the point, both out of
// 255: odl::terrain::lit.
vec2 lit_by_ground_lights(vec3 from_camera, float shade) {
    float light = 0.0;
    int count = int(frame.ground_lights.rules.x);
    for (int i = 0; i < count; ++i) {
        vec4 at = frame.ground_lights.lights[i].position;
        float distance_to_light = distance(at.xyz, from_camera);
        if (distance_to_light <= at.w) {
            float reaches = 1.0 - distance_to_light / at.w;
            shade = max(shade, floor(frame.ground_lights.lights[i].strength.x * reaches));
            light = max(light, floor(255.0 * reaches));
        }
    }
    return vec2(shade, light);
}

// The same for what stands on the ground: odl::terrain::lit_under. `corner` is the grid's point
// at the corner of its cell, at the height of the ground under it.
vec2 lit_under_ground_lights(vec3 corner, float shade) {
    const float cell_size = 1024.0;
    if (frame.ground_lights.rules.x == 0.0) {
        return vec2(shade, 0.0);
    }
    vec2 own = lit_by_ground_lights(corner, 0.0);
    float raised = own.x * 8.0;
    for (int z = -1; z <= 1; ++z) {
        for (int x = -1; x <= 1; ++x) {
            if (x != 0 || z != 0) {
                raised += lit_by_ground_lights(corner + vec3(x, 0, z) * cell_size, 0.0).x;
            }
        }
    }
    return vec2(max(shade, floor(raised / 16.0)), own.y);
}

// A colour of the ground out of 255, in a daylight out of 255, with `light` of the light sources
// on it: odl::terrain::ground_colour, out of 1.
vec3 ground_colour(vec3 own, vec3 day, float light) {
    vec3 lit = own * day / 255.0;
    float weight = light * frame.ground_lights.rules.y;
    if (frame.ground_lights.rules.z != 0.0) {
        vec3 tinted = (weight * frame.ground_lights.tint.rgb + (255.0 - weight) * lit) / 255.0;
        return floor(weight > 0.0 ? tinted : lit) / 255.0;
    }
    vec3 colour = floor(lit);
    return (weight > 0.0 ? floor((weight * own + (255.0 - weight) * colour) / 255.0) : colour) / 255.0;
}

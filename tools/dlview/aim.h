#pragma once

#include "engine/formats/vec3.h"
#include "engine/simulation/actor.h"

#include <optional>
#include <span>

// What the camera points at.
struct Aimed {
    odl::simulation::Actor* actor = nullptr;
    // Distance from the eye.
    float distance = 0;
};

// The nearest visible creature on the line of sight within `reach`, in world units.
std::optional<Aimed> aimed_at(std::span<odl::simulation::Actor> actors, const odl::formats::Vec3& eye,
                              const odl::formats::Vec3& ahead, float reach);

// The visible creature nearest to `place`. Null when no creature is visible.
odl::simulation::Actor* nearest_to(std::span<odl::simulation::Actor> actors, const odl::formats::Vec3& place);

// Tests the line of sight against a sphere. Returns the distance along the line to the sphere's centre, or nothing on
// a miss.
std::optional<float> meets(const odl::formats::Vec3& eye, const odl::formats::Vec3& ahead,
                           const odl::formats::Vec3& centre, float radius);

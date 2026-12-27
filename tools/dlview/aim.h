#pragma once

#include "engine/formats/vec3.h"
#include "engine/simulation/actor.h"

#include <optional>
#include <span>

// What the camera points at.
struct Aimed {
    odl::simulation::Actor* actor = nullptr;
    // From the eye.
    float distance = 0;
};

// The nearest creature that shows on the line of sight within `reach`, in world units.
std::optional<Aimed> aimed_at(std::span<odl::simulation::Actor> actors, const odl::formats::Vec3& eye,
                              const odl::formats::Vec3& ahead, float reach);

// The creature that shows nearest to a place. Null without one.
odl::simulation::Actor* nearest_to(std::span<odl::simulation::Actor> actors, const odl::formats::Vec3& place);

// Whether the line of sight meets a sphere: how far along it the middle is.
std::optional<float> meets(const odl::formats::Vec3& eye, const odl::formats::Vec3& ahead,
                           const odl::formats::Vec3& centre, float radius);

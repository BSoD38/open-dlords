#include "aim.h"

using namespace odl;

std::optional<float> meets(const formats::Vec3& eye, const formats::Vec3& ahead, const formats::Vec3& centre,
                           float radius) {
    const auto to_centre = centre - eye;
    const float along = dot(to_centre, ahead);
    const bool met = along > 0.0F && length(to_centre - ahead * along) <= radius;
    return met ? std::optional(along) : std::nullopt;
}

std::optional<Aimed> find_aimed(std::span<simulation::Actor> actors, const formats::Vec3& eye,
                                const formats::Vec3& ahead, float reach) {
    std::optional<Aimed> nearest;
    for (auto& actor : actors) {
        const auto along =
            actor.is_seen() ? meets(eye, ahead, actor.middle(), actor.life.body().height / 2.0F) : std::nullopt;
        if (along && *along < (nearest ? nearest->distance : reach)) {
            nearest = Aimed{&actor, *along};
        }
    }
    return nearest;
}

simulation::Actor* nearest_to(std::span<simulation::Actor> actors, const formats::Vec3& place) {
    simulation::Actor* nearest = nullptr;
    for (auto& actor : actors) {
        if (actor.is_seen() &&
            (nearest == nullptr || length(actor.middle() - place) < length(nearest->middle() - place))) {
            nearest = &actor;
        }
    }
    return nearest;
}

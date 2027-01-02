#include "engine/level/props.h"
#include "engine/simulation/simulation.h"

#include <algorithm>
#include <cmath>
#include <limits>

// Steam `0044b450`, `005306e0`.

namespace odl::simulation {

namespace {

using formats::PropRecord;
using formats::Vec3;

struct Ray {
    Vec3 from;
    // Of length 1.
    Vec3 along;
    float length = 0;

    bool reaches(float depth) const { return depth >= 0.0F && depth <= length; }

    // Whether it passes the straight side from `a` to `b` no farther away than `margin`.
    bool passes(const Vec3& a, const Vec3& b, float margin) const {
        const auto flat = [this](const Vec3& offset) { return offset - along * dot(offset, along); };
        const auto to_a = flat(a - from);
        const auto side = flat(b - a);
        const float square = dot(side, side);
        const float share = square > 0.0F ? std::clamp(-dot(to_a, side) / square, 0.0F, 1.0F) : 0.0F;
        const auto nearest = a + (b - a) * share;
        return formats::length(flat(nearest - from)) <= margin && reaches(dot(nearest - from, along));
    }
    bool meets(const Vec3& a, const Vec3& b, const Vec3& c, float margin) const {
        return meets_a_triangle(from, along * length, a, b, c) || passes(a, b, margin) || passes(b, c, margin) ||
               passes(c, a, margin);
    }
    // Whether it goes through a level disc.
    bool meets_a_disc(const Vec3& centre, float radius) const {
        const float depth = (centre.y - from.y) / along.y;
        const auto at = from + along * depth - centre;
        return reaches(depth) && std::hypot(at.x, at.z) <= radius;
    }
};

Vec3 over(const Vec3& place, float height) { return place + Vec3{0.0F, height, 0.0F}; }

// shortcut: the game tests the triangles of the model, as it does for a prop; do so once an item is missed that is much
// longer or higher than these.
bool meets_an_item(const Ray& ray, const Vec3& place) {
    constexpr float radius = 256.0F;
    return ray.meets_a_disc(over(place, 64.0F), radius) || ray.passes(place, over(place, 256.0F), radius / 2.0F);
}

// shortcut: the game tests the triangles of the posed model with a margin of 256, which a capsule as wide as the record
// says comes close to; test the model once the tooltip of a creature shows visibly beside it.
bool meets_a_creature(const Ray& ray, const Actor& actor) {
    const auto& feet = actor.creature.position;
    const float height = actor.life.body_height();
    const float radius = actor.life.record_radius();
    if (actor.life.dead()) {
        return ray.meets_a_disc(over(feet, 128.0F), std::max(radius, height / 2.0F));
    }
    const float lowest = std::min(radius, height / 2.0F);
    return ray.passes(over(feet, lowest), over(feet, height - lowest), radius);
}

bool meets_a_prop(const Ray& ray, const model::Drawable& drawable, const model::Pose& pose,
                  const model::Matrix& transform) {
    constexpr float margin = 64.0F;
    const auto triangles = level::solid_triangles(drawable, pose, transform);
    for (std::size_t i = 0; i + 2 < triangles.size(); i += 3) {
        if (ray.meets(triangles[i], triangles[i + 1], triangles[i + 2], margin)) {
            return true;
        }
    }
    return false;
}

} // namespace

Simulation::Interactable Simulation::mouse_pick(const Vec3& from, const Vec3& to) const {
    constexpr float reach = 2048.0F;
    constexpr std::uint16_t item_seen_from_afar = 212;
    constexpr float its_reach = 6144.0F;
    if (!player_) {
        return {};
    }
    const auto offset = paths_.meets_the_level(from, to).value_or(to) - from;
    const float length = formats::length(offset);
    if (length == 0.0F) {
        return {};
    }
    const Ray ray{from, offset * (1.0F / length), length};
    const auto& feet = player_->movement.feet();

    Interactable found;
    float nearest = std::numeric_limits<float>::infinity();
    const auto take = [&](const Vec3& place, const Interactable& thing) {
        if (const float away = formats::length(place - from); away < nearest) {
            nearest = away;
            found = thing;
        }
    };
    for (const auto& item : ground_items_.all()) {
        const auto& lying = item.ground_item;
        if (formats::length(lying.position - feet) < (lying.item == item_seen_from_afar ? its_reach : reach) &&
            can_be_picked_up(item) && meets_an_item(ray, lying.position)) {
            take(lying.position, {.item = item.id});
        }
    }
    for (const auto& [object, prop] : standing_props_) {
        if ((prop.flags & PropRecord::Usable) == 0 || formats::length(prop.position - feet) >= reach ||
            !is_usable(object)) {
            continue;
        }
        const auto active =
            std::ranges::find(props_, object, [](const ActiveProp& each) { return each.prop().object; });
        const bool is_met =
            active == props_.end()
                ? meets_a_prop(ray, *prop.drawable, prop.drawable->initial_pose(), prop.transform)
                : !active->broken() &&
                      meets_a_prop(ray, *active->shown().drawable, active->pose(now_), active->prop().transform);
        if (is_met) {
            take(prop.position, {.prop = object});
        }
    }
    for (std::size_t i = 0; i < actors_.size(); ++i) {
        if (actors_[i].is_seen() && meets_a_creature(ray, actors_[i])) {
            take(actors_[i].creature.position, {.creature = i});
        }
    }
    return found;
}

} // namespace odl::simulation

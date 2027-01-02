#include "engine/effects/light.h"

#include "engine/level/props.h"

#include <algorithm>
#include <cmath>

namespace odl::effects {

namespace {

constexpr float full = 255.0F;
constexpr float min_radius = 160.0F;
constexpr float min_extra = 16.0F;
constexpr float radii = 32.0F;
constexpr float extras = 16.0F;

// Maps `drawn`, in [0, 1), to a whole number from 0 to `count - 1`.
float draw_index(float count, float drawn) {
    return std::clamp(std::floor(drawn * count), 0.0F, count - 1.0F);
}

std::array<float, 3> colour_of(LitKind kind, const Flicker& flicker) {
    if (kind == LitKind::ShadowMissile || kind == LitKind::ShadowFlare) {
        return {128.0F + draw_index(128.0F, flicker.tint), 0.0F, full};
    }
    return {full, 180.0F + draw_index(32.0F, flicker.tint), draw_index(128.0F, flicker.shade)};
}

formats::Vec3 in_level_units(const formats::Vec3& position) {
    constexpr float scale = 1.0F / level::world_units_per_level_unit;
    return {position.x * scale, position.y * scale, position.z * scale};
}

level::Colour to_light_colour(const std::array<float, 3>& colour) {
    return {colour[0] / full, colour[1] / full, colour[2] / full};
}

// The game passes whole numbers to the ground and object lighting.
std::array<float, 3> truncated(const std::array<float, 3>& colour) {
    return {std::trunc(colour[0]), std::trunc(colour[1]), std::trunc(colour[2])};
}

} // namespace

std::optional<LitKind> lit_kind(unsigned number) {
    for (const auto kind : {LitKind::Burst, LitKind::FireMissile, LitKind::Bolt, LitKind::Flare, LitKind::Orb,
                            LitKind::Swirl, LitKind::ShadowMissile, LitKind::ShadowFlare}) {
        if (number == static_cast<unsigned>(kind)) {
            return kind;
        }
    }
    return std::nullopt;
}

std::optional<Light> light_of(LitKind kind, float brightness, const Flicker& flicker) {
    if (!(brightness > 0.0F)) {
        return std::nullopt;
    }
    const float share = std::min(brightness, 1.0F);
    Light light{colour_of(kind, flicker), min_radius + draw_index(radii, flicker.radius),
                min_extra + draw_index(extras, flicker.extra)};
    for (auto& part : light.colour) {
        part *= share;
    }
    light.radius *= share;
    light.extra *= share;
    return light;
}

level::MovingLight Light::on_walls(const formats::Vec3& position) const {
    return {in_level_units(position), radius, extra, to_light_colour(colour)};
}

level::PointLight Light::on_level_objects(const formats::Vec3& position) const {
    return {in_level_units(position), radius, to_light_colour(truncated(colour)), false, true};
}

terrain::GroundLight Light::on_ground(const formats::Vec3& position) const {
    return {position, radius * level::world_units_per_level_unit, truncated(colour)};
}

terrain::ObjectLight Light::on_overworld_objects(const formats::Vec3& position) const {
    return {position, radius * level::world_units_per_level_unit, to_light_colour(truncated(colour)), true};
}

} // namespace odl::effects

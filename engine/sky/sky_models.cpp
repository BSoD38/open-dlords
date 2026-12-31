#include "engine/sky/sky_models.h"

#include "engine/model/pose.h"
#include "engine/model/world_transform.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace odl::sky {

namespace {

constexpr float start_of_day = 6.0F;
constexpr float start_of_dusk = 18.0F;
constexpr float start_of_night = 20.0F;

constexpr std::uint32_t hours_to_a_new_weather = 12;

constexpr float full = 255.0F;
constexpr std::size_t last_fog_rule_of_the_day = 1;
constexpr std::array<float, 3> overcast_fog_of_blue = {0.48F * 0.8F, 0.63F * 0.8F, 0.69F * 0.8F};
constexpr float overcast_light = 102.0F;
constexpr float range_per_radius = 32.0F;

formats::Vec3 unit(const formats::Vec3& v) {
    const float length = formats::length(v);
    return length > 0.0F ? formats::Vec3{v.x / length, v.y / length, v.z / length} : v;
}

} // namespace

std::size_t sky_at(float hour, bool under_red_sky) {
    if (under_red_sky) {
        return red_sky;
    }
    if (hour < start_of_day || hour >= start_of_night) {
        return night_sky;
    }
    return hour < start_of_dusk ? day_sky : dusk_sky;
}

std::size_t weather_after_an_hour(Random& random, std::size_t weather) {
    if (random.below(hours_to_a_new_weather) != 0) {
        return weather;
    }
    return random.below(static_cast<std::uint32_t>(weather_count));
}

data::FogColour::Rgb fog_colour(std::span<const data::FogColour> rules, std::size_t number, float daylight,
                                std::size_t weather) {
    if (number >= rules.size()) {
        return {};
    }
    const auto& rule = rules[number];
    if (weather != overcast || number > last_fog_rule_of_the_day) {
        return rule.at(daylight);
    }
    const float share = std::clamp(daylight, 0.0F, 1.0F);
    const float blue = static_cast<float>(rule.night[2]) +
                       share * (static_cast<float>(rule.day[2]) - static_cast<float>(rule.night[2]));
    data::FogColour::Rgb colour{};
    for (std::size_t part = 0; part < colour.size(); ++part) {
        colour[part] = static_cast<std::uint8_t>(std::lround(std::clamp(blue * overcast_fog_of_blue[part], 0.0F, full)));
    }
    return colour;
}

void SkyModels::advance(float seconds, std::size_t sky, std::size_t weather) {
    if (incoming_) {
        fade_ += std::max(seconds, 0.0F) / fade_seconds;
        if (fade_ >= 1.0F) {
            shown_ = *incoming_;
            incoming_.reset();
        }
    }
    const Model wanted{sky, weather};
    const Model& heading_for = incoming_ ? *incoming_ : shown_;
    if (wanted == heading_for) {
        return;
    }
    // A model more than half faded in counts as the current one when the sky changes again, but not when the weather
    // changes.
    if (incoming_ && weather == incoming_->weather && fade_ > 0.5F) {
        shown_ = *incoming_;
    }
    fade_ = 0.0F;
    incoming_ = wanted;
    if (wanted == shown_) {
        incoming_.reset();
    }
}

Dome dome_of(const model::Drawable& drawable) {
    const auto pose = drawable.initial_pose();
    const auto placed = model::world_transform({0.0F, -Dome::depth, 0.0F}, {}, Dome::scale);
    constexpr float max_float = std::numeric_limits<float>::max();
    formats::Vec3 min_corner{max_float, max_float, max_float};
    formats::Vec3 max_corner{-max_float, -max_float, -max_float};

    Dome dome;
    for (std::size_t index = 0; index < drawable.meshes.size(); ++index) {
        const auto& mesh = drawable.meshes[index];
        const auto first_vertex = static_cast<std::uint32_t>(dome.vertices.size());
        const auto first_index = static_cast<std::uint32_t>(dome.indices.size());
        for (auto vertex : drawable.skinned_vertices(pose, index)) {
            vertex.position = to_world_axes(model::transform_point(placed, vertex.position));
            vertex.normal = unit(to_world_axes(model::transform_direction(placed, vertex.normal)));
            min_corner = {std::min(min_corner.x, vertex.position.x), std::min(min_corner.y, vertex.position.y),
                          std::min(min_corner.z, vertex.position.z)};
            max_corner = {std::max(max_corner.x, vertex.position.x), std::max(max_corner.y, vertex.position.y),
                          std::max(max_corner.z, vertex.position.z)};
            dome.vertices.push_back(vertex);
        }
        for (const auto vertex : mesh.indices) {
            dome.indices.push_back(first_vertex + vertex);
        }
        for (const auto& batch : mesh.batches) {
            dome.parts.push_back({first_index + batch.first_index, batch.index_count, batch.texture});
        }
    }
    if (!dome.vertices.empty()) {
        dome.radius = length(max_corner - min_corner) / 2.0F;
    }
    return dome;
}

terrain::Sunlight dome_light(const Dome& dome, const std::array<float, 3>& day, std::size_t weather,
                             const data::LightFactors& factors) {
    terrain::Sunlight light;
    light.range = std::max(range_per_radius * dome.radius, 1.0F);
    for (std::size_t part = 0; part < 3; ++part) {
        const float of_day = weather == overcast ? day[2] * day[2] / 256.0F * overcast_light / full
                                                 : day[part] * day[part] / 256.0F;
        light.colour[part] = factors.diffuse * of_day / full;
    }
    return light;
}

terrain::Sunlight dome_light_under_water(const Dome& dome, const data::FogColour::Rgb& fog,
                                         const data::LightFactors& factors) {
    constexpr std::array<float, 3> gains{3.0F * 1.9F, 1.35F * 1.9F, 0.5F * 1.9F};
    terrain::Sunlight light;
    light.range = std::max(range_per_radius * dome.radius, 1.0F);
    for (std::size_t part = 0; part < 3; ++part) {
        light.colour[part] = factors.diffuse * static_cast<float>(fog[part]) * gains[part] / full;
    }
    return light;
}

} // namespace odl::sky

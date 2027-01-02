#include "engine/sky/sky.h"

#include "engine/terrain/day.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

namespace odl::sky {

namespace {

constexpr double angle_units_per_turn = 1024.0;
constexpr double radians_per_angle_unit = 2.0 * std::numbers::pi / angle_units_per_turn;

// The fog's colour rule of the segments that the loader sets the sky up for.
constexpr std::uint8_t day_fog = 1;
constexpr std::size_t sky_level_segment = 46;

constexpr float daylight_without_stars = 0.8F;

constexpr double minutes_per_day = 1440.0;
// In angle units a minute.
constexpr double moon_turn_rate = 160.0 / 240.0;
constexpr double moon_at_midnight = 256.0;

constexpr std::uint32_t cloud_field_steps = 0x1800;
constexpr std::uint32_t cloud_height_steps = 0x400;
constexpr float min_cloud_height = 1024.0F;
constexpr double cloud_units_per_pixel = 2048.0 / 256.0;
// How far a cloud's far edge sags, for each texel of its texture's height, at the edge of the cloud field.
constexpr double cloud_sag_per_pixel = 128.0 / 256.0;
constexpr double cloud_fade_start = 1536.0;

formats::Vec3 direction_from_angles(double first, double second) {
    const double level = std::cos(first * radians_per_angle_unit);
    return {static_cast<float>(level * std::cos(second * radians_per_angle_unit)),
            static_cast<float>(level * std::sin(second * radians_per_angle_unit)),
            static_cast<float>(std::sin(first * radians_per_angle_unit))};
}

} // namespace

bool under_red_sky(const Rules& rules, std::size_t segment, double x, double z) {
    return terrain::under_red_sky(x, z) && (rules.red_sky_in_every_segment || segment == red_sky_segment);
}

bool has_red_sky_clouds(std::size_t segment, double x, double z) {
    return segment == red_sky_segment && terrain::under_red_sky(x, z);
}

bool over_level(const data::SegmentTable& segments, std::size_t segment, std::size_t level) {
    if (segment >= segments.segments.size()) {
        return false;
    }
    const auto& settings = segments.segments[segment].settings;
    if (!settings || settings->terrain || settings->fog_colour != day_fog) {
        return false;
    }
    return segment != sky_level_segment || level < 2;
}

std::vector<Star> stars(Random& random) {
    std::vector<Star> made(star_count);
    for (auto& star : made) {
        const double first = random.below(static_cast<std::uint32_t>(angle_units_per_turn));
        const double second = random.below(static_cast<std::uint32_t>(angle_units_per_turn));
        star.direction = direction_from_angles(first, second);
        star.brightness = static_cast<std::uint8_t>(random.below(256));
    }
    return made;
}

float star_intensity(float daylight) {
    return std::max(daylight_without_stars - daylight, 0.0F);
}

int star_twinkle(std::uint32_t chance) {
    return static_cast<int>(chance) * 6 - 16;
}

std::array<std::uint8_t, 3> star_colour(std::uint8_t brightness, int twinkle, const std::array<std::uint8_t, 3>& fog,
                                        float intensity) {
    const auto grey = static_cast<float>(std::clamp(int{brightness} + twinkle, 0, 255));
    std::array<std::uint8_t, 3> colour{};
    for (std::size_t part = 0; part < colour.size(); ++part) {
        const auto fog_channel = static_cast<float>(fog[part]);
        colour[part] = static_cast<std::uint8_t>((grey - fog_channel) * intensity + fog_channel);
    }
    return colour;
}

std::uint32_t scrambled(std::uint32_t value) {
    value ^= value >> 16;
    value *= 0x7FEB352DU;
    value ^= value >> 15;
    value *= 0x846CA68BU;
    value ^= value >> 16;
    return value;
}

std::uint32_t star_chance(std::uint32_t star, std::uint32_t clock) {
    const std::uint32_t own = scrambled(star);
    const std::uint32_t twinkle = (clock + (own & 255U)) >> 8;
    return scrambled(own + twinkle) >> 29;
}

formats::Vec3 moon_direction(float hour) {
    double minutes = double{hour} * 60.0;
    if (minutes < minutes_per_day / 2.0) {
        minutes += minutes_per_day;
    }
    return direction_from_angles(0.0, (minutes - minutes_per_day) * moon_turn_rate + moon_at_midnight);
}

std::array<formats::Vec3, 4> moon_corners(const formats::Vec3& direction, const formats::Vec3& right,
                                          const formats::Vec3& up, std::uint32_t texture_width,
                                          std::uint32_t texture_height) {
    const float aside = static_cast<float>(texture_width) * moon_units_per_pixel * 0.5F;
    const float above = static_cast<float>(texture_height) * moon_units_per_pixel * 0.5F;
    const auto corner = [&](float along_right, float along_up) {
        return formats::Vec3{direction.x * moon_distance + right.x * along_right + up.x * along_up,
                             direction.y * moon_distance + right.y * along_right + up.y * along_up,
                             direction.z * moon_distance + right.z * along_right + up.z * along_up};
    };
    return {corner(-aside, above), corner(aside, above), corner(aside, -above), corner(-aside, -above)};
}

Clouds::Clouds(Random random, const std::array<CloudTexture, 2>& textures)
    : random_(random), textures_(textures), clouds_(count), order_(count) {
    for (auto& cloud : clouds_) {
        cloud.x = static_cast<float>(random_.below(cloud_field_steps)) - field;
        cloud.z = static_cast<float>(random_.below(cloud_field_steps)) - field;
        cloud.y = static_cast<float>(random_.below(cloud_height_steps)) + min_cloud_height;
        cloud.texture = random_.below(2);
        size(cloud);
    }
    sort();
}

void Clouds::size(Cloud& cloud) const {
    const auto& image = textures_[cloud.texture];
    cloud.width = static_cast<float>(std::trunc(image.width * cloud_units_per_pixel));
    cloud.depth = static_cast<float>(std::trunc(image.height * cloud_units_per_pixel));
}

void Clouds::respawn(Cloud& cloud) {
    cloud.x = static_cast<float>(random_.below(cloud_field_steps)) - field;
    cloud.y = static_cast<float>(random_.below(cloud_height_steps)) + min_cloud_height;
    cloud.texture = random_.below(2);
    size(cloud);
    cloud.z = -field - cloud.depth;
}

void Clouds::sort() {
    // Sorts as the game does, starting from index order every time, so that clouds of equal height get the game's
    // order.
    std::iota(order_.begin(), order_.end(), std::size_t{0});
    for (std::size_t i = 0; i < order_.size(); ++i) {
        for (std::size_t j = i + 1; j < order_.size(); ++j) {
            if (clouds_[order_[i]].y < clouds_[order_[j]].y) {
                std::swap(order_[i], order_[j]);
            }
        }
    }
}

void Clouds::advance(float seconds) {
    for (float left = seconds; left > 0.0F; left -= max_time_step) {
        step(std::min(left, max_time_step));
    }
}

void Clouds::step(float seconds) {
    for (const auto number : order_) {
        clouds_[number].z += seconds * drift;
    }
    for (const auto number : order_) {
        if (clouds_[number].z >= field) {
            respawn(clouds_[number]);
        }
    }
    sort();
}

std::vector<CloudQuad> Clouds::quads() const {
    std::vector<CloudQuad> quads;
    quads.reserve(count);
    for (const auto number : order_) {
        const Cloud& cloud = clouds_[number];
        const double beyond = std::abs(double{cloud.z}) - cloud_fade_start;
        const int opacity =
            beyond > 0.0 ? static_cast<int>(full_opacity - beyond * full_opacity / cloud_fade_start) : full_opacity;
        if (opacity <= 0) {
            continue;
        }
        const double sag =
            std::abs(double{cloud.z}) / field * (textures_[cloud.texture].height * cloud_sag_per_pixel);
        const auto hanging = static_cast<float>(double{cloud.y} - sag);
        const float south = cloud.z < 0.0F ? hanging : cloud.y;
        const float north = cloud.z > 0.0F ? hanging : cloud.y;
        const float east = cloud.x + cloud.width;
        const float far_north = cloud.z + cloud.depth;
        quads.push_back({{{{cloud.x, south, cloud.z},
                           {east, south, cloud.z},
                           {east, north, far_north},
                           {cloud.x, north, far_north}}},
                         cloud.texture,
                         static_cast<std::uint8_t>(opacity)});
    }
    return quads;
}

} // namespace odl::sky

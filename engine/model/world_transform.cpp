#include "engine/model/world_transform.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace odl::model {

namespace {

struct Turn {
    float sine = 0;
    float cosine = 1;
};

Turn rotation_of(float angle) {
    float wrapped = std::fmod(angle, angle_units_per_turn);
    if (wrapped < 0.0F) {
        wrapped += angle_units_per_turn;
    }
    const float radians = wrapped * (2.0F * std::numbers::pi_v<float> / angle_units_per_turn);
    return {std::sin(radians), std::cos(radians)};
}

Matrix about_x(Turn t) {
    return {1, 0, 0, 0, 0, t.cosine, t.sine, 0, 0, -t.sine, t.cosine, 0, 0, 0, 0, 1};
}

Matrix about_y(Turn t) {
    return {t.cosine, 0, -t.sine, 0, 0, 1, 0, 0, t.sine, 0, t.cosine, 0, 0, 0, 0, 1};
}

Matrix about_z(Turn t) {
    return {t.cosine, t.sine, 0, 0, -t.sine, t.cosine, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
}

} // namespace

Matrix world_transform(const formats::Vec3& position, const formats::Vec3& angles, float scale) {
    Matrix placed =
        multiply(multiply(about_x(rotation_of(angles.x)), about_z(rotation_of(angles.y))),
                 about_y(rotation_of(angles.z)));
    for (std::size_t i = 0; i < 12; ++i) {
        placed[i] *= scale;
    }
    placed[12] = position.x;
    placed[13] = -position.z;
    placed[14] = position.y;
    return placed;
}

Matrix put_at(const Matrix& transform, const formats::Vec3& position, const std::optional<formats::Vec3>& angles) {
    const float scale = std::hypot(transform[0], transform[1], transform[2]);
    auto put = angles ? world_transform(position, *angles, scale) : transform;
    put[12] = position.x;
    put[13] = -position.z;
    put[14] = position.y;
    return put;
}

formats::Vec3 angles_of(const Matrix& transform) {
    const auto row = [&](std::size_t number) {
        const auto* first = &transform[number * 4];
        return formats::Vec3{first[0], first[1], first[2]} * (1.0F / std::hypot(first[0], first[1], first[2]));
    };
    const auto in_units = [](float radians) {
        return radians * (angle_units_per_turn / (2.0F * std::numbers::pi_v<float>));
    };
    const auto x = row(0);
    const auto y = row(1);
    const auto z = row(2);
    const float upright = std::asin(std::clamp(x.y, -1.0F, 1.0F));
    // There, the turns about X and Y are about the same axis.
    constexpr float nearly_all = 0.99999F;
    if (std::abs(x.y) > nearly_all) {
        return {0.0F, in_units(upright), in_units(std::atan2(z.x, z.z))};
    }
    return {in_units(std::atan2(-z.y, y.y)), in_units(upright), in_units(std::atan2(-x.z, x.x))};
}

Matrix mirrored(const Matrix& transform) {
    Matrix turned_round = transform;
    for (std::size_t i = 0; i < 3; ++i) {
        turned_round[i] = -turned_round[i];
    }
    return turned_round;
}

float size_against_body(float scale, float body_scale) {
    // The game leaves an object at the body's scale where the body's scale is 0.
    return body_scale != 0.0F ? scale / body_scale : 1.0F;
}

} // namespace odl::model

#include "engine/model/placement.h"

#include <cmath>
#include <numbers>

namespace odl::model {

namespace {

struct Turn {
    float sine = 0;
    float cosine = 1;
};

Turn turn_of(float angle) {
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

Matrix placement(const formats::Vec3& position, const formats::Vec3& angles, float scale) {
    Matrix placed =
        product(product(about_x(turn_of(angles.x)), about_z(turn_of(angles.y))), about_y(turn_of(angles.z)));
    for (std::size_t i = 0; i < 12; ++i) {
        placed[i] *= scale;
    }
    placed[12] = position.x;
    placed[13] = -position.z;
    placed[14] = position.y;
    return placed;
}

Matrix mirrored(const Matrix& placement) {
    Matrix turned_round = placement;
    for (std::size_t i = 0; i < 3; ++i) {
        turned_round[i] = -turned_round[i];
    }
    return turned_round;
}

float size_against_body(float scale, float body_scale) {
    // The game leaves a thing as large as the body makes it where the body has no size.
    return body_scale != 0.0F ? scale / body_scale : 1.0F;
}

} // namespace odl::model

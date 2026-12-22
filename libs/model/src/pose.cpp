#include "pose.h"

#include <algorithm>
#include <cmath>

namespace odl::model {

namespace {

using formats::Gr2Scene;

// A curve without knots leaves its part of the transform out; one in a form the reader does not
// take apart keeps the bone's own. The value at the start is taken to be the first control.
template <std::size_t N>
void start(std::array<float, N>& value, const std::optional<Gr2Scene::Curve>& curve, const std::array<float, N>& none) {
    if (!curve) {
        return;
    }
    if (curve->knots.empty() || curve->controls.size() < N) {
        value = none;
        return;
    }
    std::copy_n(curve->controls.begin(), N, value.begin());
}

void normalise(std::array<float, 4>& quaternion) {
    float length = 0;
    for (const float part : quaternion) {
        length += part * part;
    }
    length = std::sqrt(length);
    if (length > 0.0F && std::isfinite(length)) {
        for (float& part : quaternion) {
            part /= length;
        }
    }
}

} // namespace

Matrix matrix_of(const formats::Gr2Transform& transform) {
    const float x = transform.orientation[0];
    const float y = transform.orientation[1];
    const float z = transform.orientation[2];
    const float w = transform.orientation[3];
    const std::array<float, 9> turn{1 - 2 * (y * y + z * z), 2 * (x * y - z * w),     2 * (x * z + y * w),
                                    2 * (x * y + z * w),     1 - 2 * (x * x + z * z), 2 * (y * z - x * w),
                                    2 * (x * z - y * w),     2 * (y * z + x * w),     1 - 2 * (x * x + y * y)};
    // Granny scales and shears a point, then turns it, then moves it.
    Matrix matrix{};
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 3; ++column) {
            for (std::size_t k = 0; k < 3; ++k) {
                matrix[row * 4 + column] += turn[column * 3 + k] * transform.scale_shear[k * 3 + row];
            }
        }
        matrix[12 + row] = transform.position[row];
    }
    matrix[15] = 1;
    return matrix;
}

Matrix product(const Matrix& first, const Matrix& second) {
    Matrix result{};
    for (std::size_t row = 0; row < 4; ++row) {
        for (std::size_t column = 0; column < 4; ++column) {
            for (std::size_t k = 0; k < 4; ++k) {
                result[row * 4 + column] += first[row * 4 + k] * second[k * 4 + column];
            }
        }
    }
    return result;
}

formats::Vec3 turned(const Matrix& m, const formats::Vec3& v) {
    return {v.x * m[0] + v.y * m[4] + v.z * m[8], v.x * m[1] + v.y * m[5] + v.z * m[9],
            v.x * m[2] + v.y * m[6] + v.z * m[10]};
}

formats::Vec3 moved(const Matrix& m, const formats::Vec3& point) {
    const auto v = turned(m, point);
    return {v.x + m[12], v.y + m[13], v.z + m[14]};
}

std::vector<formats::Gr2Transform> starting_pose(const Gr2Scene& scene, const Gr2Scene::Model& model) {
    std::vector<formats::Gr2Transform> pose;
    if (!model.skeleton || *model.skeleton >= scene.skeletons.size()) {
        return pose;
    }
    const auto& bones = scene.skeletons[*model.skeleton].bones;
    for (const auto& bone : bones) {
        pose.push_back(bone.transform);
    }
    if (scene.animations.empty()) {
        return pose;
    }
    // Granny gives a model the track group of its name.
    const Gr2Scene::TrackGroup* group = nullptr;
    for (const auto index : scene.animations.front().track_groups) {
        if (index < scene.track_groups.size() && scene.track_groups[index].name == model.name) {
            group = &scene.track_groups[index];
            break;
        }
    }
    if (group == nullptr) {
        return pose;
    }
    for (std::size_t i = 0; i < bones.size(); ++i) {
        const auto track = std::find_if(group->transform_tracks.begin(), group->transform_tracks.end(),
                                        [&](const Gr2Scene::TransformTrack& t) { return t.name == bones[i].name; });
        if (track == group->transform_tracks.end()) {
            continue;
        }
        start(pose[i].position, track->position, {0, 0, 0});
        start(pose[i].orientation, track->orientation, {0, 0, 0, 1});
        start(pose[i].scale_shear, track->scale_shear, {1, 0, 0, 0, 1, 0, 0, 0, 1});
        normalise(pose[i].orientation);
    }
    return pose;
}

std::vector<Matrix> composites(const Gr2Scene::Skeleton& skeleton, std::span<const formats::Gr2Transform> pose) {
    std::vector<Matrix> world(skeleton.bones.size());
    std::vector<Matrix> result(skeleton.bones.size());
    for (std::size_t i = 0; i < skeleton.bones.size(); ++i) {
        const auto& bone = skeleton.bones[i];
        world[i] = matrix_of(i < pose.size() ? pose[i] : bone.transform);
        if (bone.parent && *bone.parent < i) {
            world[i] = product(world[i], world[*bone.parent]);
        }
        result[i] = product(bone.inverse_world, world[i]);
    }
    return result;
}

} // namespace odl::model

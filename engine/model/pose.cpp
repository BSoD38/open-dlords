#include "engine/model/pose.h"

namespace odl::model {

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

std::vector<Matrix> world_pose(std::span<const formats::Gr2Scene::Bone> bones,
                               std::span<const formats::Gr2Transform> pose) {
    std::vector<Matrix> world(bones.size());
    for (std::size_t i = 0; i < bones.size(); ++i) {
        const auto& bone = bones[i];
        world[i] = matrix_of(i < pose.size() ? pose[i] : bone.transform);
        if (bone.parent && *bone.parent < i) {
            world[i] = product(world[i], world[*bone.parent]);
        }
    }
    return world;
}

std::vector<Matrix> composites(std::span<const formats::Gr2Scene::Bone> bones,
                               std::span<const formats::Gr2Transform> pose) {
    auto result = world_pose(bones, pose);
    for (std::size_t i = 0; i < bones.size(); ++i) {
        result[i] = product(bones[i].inverse_world, result[i]);
    }
    return result;
}

} // namespace odl::model

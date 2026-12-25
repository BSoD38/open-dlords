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
    // Granny scales and shears a point, then rotates it, then translates it.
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

Matrix multiply(const Matrix& first, const Matrix& second) {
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

formats::Vec3 transform_direction(const Matrix& m, const formats::Vec3& v) {
    return {v.x * m[0] + v.y * m[4] + v.z * m[8], v.x * m[1] + v.y * m[5] + v.z * m[9],
            v.x * m[2] + v.y * m[6] + v.z * m[10]};
}

formats::Vec3 transform_point(const Matrix& m, const formats::Vec3& point) {
    const auto v = transform_direction(m, point);
    return {v.x + m[12], v.y + m[13], v.z + m[14]};
}

formats::Vec3 preimage_of_origin(const Matrix& m) {
    // The rows of the inverse of its upper 3x3, each times the determinant.
    const std::array<float, 9> cofactors{
        m[5] * m[10] - m[6] * m[9], m[2] * m[9] - m[1] * m[10], m[1] * m[6] - m[2] * m[5],
        m[6] * m[8] - m[4] * m[10], m[0] * m[10] - m[2] * m[8], m[2] * m[4] - m[0] * m[6],
        m[4] * m[9] - m[5] * m[8],  m[1] * m[8] - m[0] * m[9],  m[0] * m[5] - m[1] * m[4]};
    const float determinant = m[0] * cofactors[0] + m[1] * cofactors[3] + m[2] * cofactors[6];
    if (determinant == 0.0F) {
        return {};
    }
    const auto part = [&](std::size_t column) {
        return -(m[12] * cofactors[column] + m[13] * cofactors[3 + column] + m[14] * cofactors[6 + column]) /
               determinant;
    };
    return {part(0), part(1), part(2)};
}

std::vector<Matrix> world_pose(std::span<const formats::Gr2Scene::Bone> bones,
                               std::span<const formats::Gr2Transform> local_pose) {
    std::vector<Matrix> world(bones.size());
    for (std::size_t i = 0; i < bones.size(); ++i) {
        const auto& bone = bones[i];
        world[i] = matrix_of(i < local_pose.size() ? local_pose[i] : bone.transform);
        if (bone.parent && *bone.parent < i) {
            world[i] = multiply(world[i], world[*bone.parent]);
        }
    }
    return world;
}

} // namespace odl::model

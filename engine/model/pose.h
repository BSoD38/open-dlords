#pragma once

#include "engine/formats/gr2_scene.h"
#include "engine/formats/vec3.h"

#include <array>
#include <span>
#include <vector>

namespace odl::model {

// A row-major 4x4 matrix for row vectors, as Granny stores it.
using Matrix = std::array<float, 16>;

inline constexpr Matrix identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

Matrix matrix_of(const formats::Gr2Transform& transform);
Matrix multiply(const Matrix& first, const Matrix& second);
formats::Vec3 transform_point(const Matrix& matrix, const formats::Vec3& point);
formats::Vec3 transform_direction(const Matrix& matrix, const formats::Vec3& direction);
// The point that the matrix maps to the origin: the origin itself for a singular matrix.
formats::Vec3 preimage_of_origin(const Matrix& matrix);

// The model-space transform of each bone: Granny's world pose. `local_pose` holds the
// bone-to-parent transforms, and a bone it leaves out keeps its own transform.
std::vector<Matrix> world_pose(std::span<const formats::Gr2Scene::Bone> bones,
                               std::span<const formats::Gr2Transform> local_pose);

} // namespace odl::model

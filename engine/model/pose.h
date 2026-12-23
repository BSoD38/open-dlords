#pragma once

#include "engine/formats/gr2_scene.h"
#include "engine/formats/vec3.h"

#include <array>
#include <span>
#include <vector>

namespace odl::model {

// Sixteen numbers by rows, for a vector written as a row, the way Granny stores a matrix.
using Matrix = std::array<float, 16>;

inline constexpr Matrix identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

Matrix matrix_of(const formats::Gr2Transform& transform);
Matrix product(const Matrix& first, const Matrix& second);
formats::Vec3 moved(const Matrix& matrix, const formats::Vec3& point);
formats::Vec3 turned(const Matrix& matrix, const formats::Vec3& direction);

// For each bone, where the pose puts it in its model: Granny's world pose. `pose` says where each
// bone is in its parent, and a bone it leaves out is where its own transform has it.
std::vector<Matrix> world_pose(std::span<const formats::Gr2Scene::Bone> bones,
                               std::span<const formats::Gr2Transform> pose);

// For each bone, what takes a vertex from where its file stores it to where the pose puts it:
// Granny's composite matrices. `pose` says where each bone is in its parent, and a bone it leaves
// out is where its own transform has it.
std::vector<Matrix> composites(std::span<const formats::Gr2Scene::Bone> bones,
                               std::span<const formats::Gr2Transform> pose);

} // namespace odl::model

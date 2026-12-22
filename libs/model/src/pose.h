#pragma once

#include "odl/formats/gr2_scene.h"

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

// Where each bone of a model is in its parent as the file's first animation starts, which is how
// the game shows a model it has just made. A bone the animation does not move keeps its own
// transform, and so does every bone of a model the animation does not name.
std::vector<formats::Gr2Transform> starting_pose(const formats::Gr2Scene& scene, const formats::Gr2Scene::Model& model);

// For each bone, what takes a vertex from where its file stores it to where the pose puts it:
// Granny's composite matrices.
std::vector<Matrix> composites(const formats::Gr2Scene::Skeleton& skeleton,
                               std::span<const formats::Gr2Transform> pose);

} // namespace odl::model

#pragma once

#include "engine/formats/vec3.h"
#include "engine/model/pose.h"

#include <optional>

namespace odl::model {

inline constexpr float angle_units_per_turn = 1024.0F;

// The world transform that the game gives a model instance (`00470130`), still in model-space axes:
// the game afterwards rotates the result about X, as it does for every model. `position` and
// `angles` are the object's, in world space.
//
// The object is rotated about model-space X by its X angle, then about model-space Z, which is the
// world's up axis, by its Y angle, then about model-space Y by its Z angle.
Matrix world_transform(const formats::Vec3& position, const formats::Vec3& angles, float scale);

// `transform` with the object at another position and, if `angles` are given, turned by them instead.
Matrix put_at(const Matrix& transform, const formats::Vec3& position,
              const std::optional<formats::Vec3>& angles = std::nullopt);

// The angles that `world_transform` makes this rotation from, whatever the scale and the position.
formats::Vec3 angles_of(const Matrix& transform);

// A world transform with the model-space X axis negated, which is how the game places an object
// that it draws mirrored (`004735d0`).
Matrix mirrored(const Matrix& transform);

// The scale of an object that a body holds relative to the scale of the body's world transform:
// the object is as large as the scale of its own model makes it, whatever the body's
// (`0048dad0`).
float size_against_body(float scale, float body_scale);

} // namespace odl::model

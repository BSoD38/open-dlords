#pragma once

#include "engine/formats/vec3.h"
#include "engine/model/pose.h"

namespace odl::model {

inline constexpr float angle_units_per_turn = 1024.0F;

// What takes a vertex of a model's file to where the game stands an object of the model
// (`00470130`), still in the axes of the file: the game turns the whole about X afterwards, as
// it does every model. `position` and `angles` are the object's, in the axes of the world.
//
// The object turns about the file's X by its X angle, then about the file's Z, which is the
// world's upright, by its Y angle, then about the file's Y by its Z angle.
Matrix placement(const formats::Vec3& position, const formats::Vec3& angles, float scale);

} // namespace odl::model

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

// A placement with the file's first axis turned round, which is how the game stands an object
// that it draws mirrored (`004735d0`).
Matrix mirrored(const Matrix& placement);

// How many times as large as a body's placement would make it a thing is that the body holds:
// the thing is as large as the scale of its own model makes it, whatever the body's
// (`0048dad0`).
float size_against_body(float scale, float body_scale);

} // namespace odl::model

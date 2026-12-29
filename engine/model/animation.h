#pragma once

#include "engine/formats/gr2_scene.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace odl::model {

// Which ends of a curve wrap around, as in a looping animation: the start wraps when a loop came
// before, the end when another follows. At an end that does not wrap, the curve holds its first or
// last control point.
struct Wrap {
    bool start = false;
    bool end = false;
};

// Evaluates an animation curve at a time, as Granny does. `value` has the curve's dimension (3 for
// a position, 4 for an orientation, 9 for a scale and shear) and is left unchanged when the curve
// has no knots. If the end of the curve wraps, its last control point stands for the first of the
// next loop and is not read.
void sample(const formats::Gr2Scene::Curve& curve, float seconds, Wrap wrap, std::span<float> value);

// One of a file's models: the skeleton that its meshes are bound to.
struct Model {
    std::string name;
    std::vector<formats::Gr2Scene::Bone> bones;
};

// An animation bound to the bones of one model.
struct Animation {
    float duration = 0;
    // The transform track of each bone of the model, if it has one.
    std::vector<std::optional<formats::Gr2Scene::TransformTrack>> tracks;

    // Binds animation `index` of `scene` to `model`. Empty when the animation has no track group
    // with the model's name, in which case Granny does not play it on the model.
    static std::optional<Animation> bind(const formats::Gr2Scene& scene, std::size_t index, const Model& model);

    // The local pose (bone-to-parent transforms) of `model` `seconds` after the animation began.
    // `loops` is Granny's loop count, the number of times the animation plays: 0 loops forever,
    // which the game uses for a newly created model. After the last loop the pose holds the end of
    // the animation. A bone without a track keeps its own transform.
    std::vector<formats::Gr2Transform> local_pose(const Model& model, float seconds, std::uint32_t loops = 0) const;

    // Whether the model stays in one pose for the whole animation: the control points of every
    // curve are all equal.
    bool still() const;
};

// One of the animations that play on a model at once, `seconds` after it began.
struct Weighted {
    const Animation* animation = nullptr;
    float seconds = 0;
    std::uint32_t loops = 0;
    float weight = 1;
};

// The local pose of `model` under animations that play at once, blended as Granny does. Each bone
// gets the weighted average of the animations that have a track for it. When their weights add up
// to less than 0.2, the bone's own transform makes up the difference.
std::vector<formats::Gr2Transform> blended_pose(const Model& model, std::span<const Weighted> playing);

} // namespace odl::model

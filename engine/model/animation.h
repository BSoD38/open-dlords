#pragma once

#include "engine/formats/gr2_scene.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace odl::model {

// The ends past which a curve is read from its other end, as a looping animation has them: the
// start when a loop came before, the end when another follows. Past an end that does not wrap,
// the curve holds its first or last control.
struct Wrap {
    bool start = false;
    bool end = false;
};

// The value of an animation's curve at a time, evaluated as Granny does. `value` has the curve's
// dimension, 3 for a position, 4 for an orientation and 9 for a scale and shear, and is left
// alone when the curve has no knots. The last control of a curve whose end wraps stands for the
// first of the next loop and is not read.
void sample(const formats::Gr2Scene::Curve& curve, float seconds, Wrap wrap, std::span<float> value);

// One of a file's models: the skeleton that its meshes are bound to.
struct Model {
    std::string name;
    std::vector<formats::Gr2Scene::Bone> bones;
};

// An animation bound to the bones of one model.
struct Animation {
    float duration = 0;
    // For each bone of the model, its transform track.
    std::vector<std::optional<formats::Gr2Scene::TransformTrack>> tracks;

    // Animation `index` of `scene` for `model`: nothing when it has no track group of the model's
    // name, which is when Granny does not play it on the model.
    static std::optional<Animation> bind(const formats::Gr2Scene& scene, std::size_t index, const Model& model);

    // The local pose (bone-to-parent transforms) of `model` `seconds` after the animation began.
    // `loops` is how many times it is played, Granny's loop count: 0 loops forever, which is what
    // the game asks of a model it has just made, and after the last of a number it holds its end.
    // A bone without a track keeps its own transform.
    std::vector<formats::Gr2Transform> local_pose(const Model& model, float seconds, std::uint32_t loops = 0) const;

    // Whether the model is in one pose throughout: no curve of a track changes from one control
    // to the next.
    bool still() const;
};

// One of the animations that play on a model at once, `seconds` after it began.
struct Weighted {
    const Animation* animation = nullptr;
    float seconds = 0;
    std::uint32_t loops = 0;
    float weight = 1;
};

// The local pose of `model` under animations that play at once, blended as Granny does: each bone
// has the average of those with a track for it by their weights, and its own transform as far as
// these add up to less than 0.2.
std::vector<formats::Gr2Transform> blended_pose(const Model& model, std::span<const Weighted> playing);

} // namespace odl::model

#pragma once

#include "engine/formats/gr2_scene.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace odl::model {

// The ends past which a curve is read from its other end, as an animation that is repeated has
// them: the start when a round came before, the end when another follows. Past an end that does
// not wrap, the curve holds its first or last control.
struct Wrap {
    bool start = false;
    bool end = false;
};

// The value of an animation's curve at a time, worked out as Granny does. `value` has the curve's
// dimension, 3 for a position, 4 for an orientation and 9 for a scale and shear, and is left
// alone when the curve has no knots. The last control of a curve whose end wraps stands for the
// first of the next round and is not read.
void sample(const formats::Gr2Scene::Curve& curve, float seconds, Wrap wrap, std::span<float> value);

// One of a file's models: the bones that its meshes follow.
struct Model {
    std::string name;
    std::vector<formats::Gr2Scene::Bone> bones;
};

// What an animation does to the bones of one model.
struct Animation {
    float duration = 0;
    // For each bone of the model, the track that moves it.
    std::vector<std::optional<formats::Gr2Scene::TransformTrack>> tracks;

    // Animation `index` of `scene` for `model`: nothing when it has no track group of the model's
    // name, which is when Granny does not play it on the model.
    static std::optional<Animation> bind(const formats::Gr2Scene& scene, std::size_t index, const Model& model);

    // Where each bone of `model` is in its parent `seconds` after the animation began. `rounds`
    // is how many times it is played, Granny's loop count: 0 is without end, which is what the
    // game asks of a model it has just made, and after the last of a number it stays at its end.
    // A bone without a track is where its own transform has it.
    std::vector<formats::Gr2Transform> pose(const Model& model, float seconds, std::uint32_t rounds = 0) const;
};

} // namespace odl::model

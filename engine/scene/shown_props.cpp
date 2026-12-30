#include "engine/scene/shown_props.h"

#include <algorithm>
#include <utility>

namespace odl::scene {

void ShownProps::add(std::size_t model, std::optional<std::size_t> second_model, const glm::mat4& transform) {
    models_.push_back({model, second_model});
    instances_.push_back({model, transform});
}

std::vector<std::size_t> ShownProps::update(std::span<const simulation::ActiveProp> props, double now) {
    std::vector<std::size_t> changed;
    for (std::size_t i = 0; i < std::min(props.size(), instances_.size()); ++i) {
        const auto& prop = props[i];
        const auto& [first, second] = models_[i];
        const auto model = prop.shows_second_model() && second ? *second : first;
        const auto& shown = prop.shown();
        const auto* pose =
            prop.playing() != nullptr ? poses_.at(*shown.drawable, *shown.animations, *prop.playing(), now) : nullptr;
        auto& instance = instances_[i];
        const bool other_model = std::exchange(instance.model, model) != model;
        if (std::exchange(instance.pose, pose) != pose || other_model) {
            changed.push_back(i);
        }
    }
    poses_.forget_unused();
    return changed;
}

void ShownProps::clear() {
    models_.clear();
    instances_.clear();
    poses_.clear();
}

} // namespace odl::scene

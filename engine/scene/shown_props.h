#pragma once

#include "engine/render/model_renderer.h"
#include "engine/scene/own_poses.h"
#include "engine/simulation/active_prop.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace odl::scene {

// How the props that a simulation turns and breaks are drawn, in a level and on the overworld alike: one instance for
// each of `Simulation::props()`, in their order, with the model that the prop shows now and the pose that it has
// taken. The scene gives each instance its light.
class ShownProps {
public:
    // Adds the instance of the prop that the simulation added last. `model` and `second_model` are the scene's own
    // numbers of the prop's model and of the model that it shows once it is opened or broken. `transform` is the
    // model-to-world matrix.
    void add(std::size_t model, std::optional<std::size_t> second_model, const glm::mat4& transform);
    // Brings the models and the poses up to `now`. Returns the indices of the instances that it changed.
    std::vector<std::size_t> update(std::span<const simulation::ActiveProp> props, double now);
    // A null pose stands for the pose of the model. Any other lasts until `update` changes the instance.
    std::span<const render::ModelRenderer::Instance> instances() const { return instances_; }
    void clear();

private:
    struct Models {
        std::size_t first = 0;
        std::optional<std::size_t> second;
    };

    std::vector<Models> models_;
    std::vector<render::ModelRenderer::Instance> instances_;
    OwnPoses poses_;
};

} // namespace odl::scene

#include "engine/scene/shown_props.h"
#include "engine/simulation/prop_animation.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <optional>
#include <vector>

using namespace odl;
namespace animation = simulation::prop_animation;

namespace {

model::Drawable one_bone() {
    model::Drawable drawable;
    drawable.models.push_back({"box", {{"bone", std::nullopt, {}, model::identity}}});
    return drawable;
}

} // namespace

TEST_CASE("the instance of a prop has the model that the prop shows now, and a pose while the prop is turned") {
    const auto unbroken = one_bone();
    const auto pieces = one_bone();
    model::AnimationSet animations;
    for (const auto number : {animation::off, animation::turning_on, animation::on}) {
        animations.animations[number].duration = 1.0F;
    }
    animations.first = animation::off;
    simulation::ModelledProp chest;
    chest.model = {&unbroken, &animations, std::nullopt};
    auto crate = chest;
    crate.kind.flags = formats::PropRecord::Breakable;
    crate.second_model = simulation::PropModel{&pieces, &animations, std::nullopt};
    std::vector<simulation::ActiveProp> props;
    props.emplace_back(chest);
    props.emplace_back(chest);
    props.emplace_back(crate);
    const auto pass = [&](double now) {
        for (auto& prop : props) {
            prop.update(now);
        }
    };

    scene::ShownProps shown;
    shown.add(4, std::nullopt, glm::mat4(1.0F));
    shown.add(4, std::nullopt, glm::mat4(1.0F));
    shown.add(5, 6, glm::mat4(1.0F));
    const auto instances = shown.instances();
    REQUIRE(instances.size() == 3);
    CHECK(shown.update(props, 0.0).empty());
    CHECK(instances[0].pose == nullptr);
    CHECK(instances[2].model == 5);

    for (auto& prop : props) {
        prop.turn(true, 0.0);
    }
    CHECK(shown.update(props, 0.25) == std::vector<std::size_t>{0, 1, 2});
    CHECK(instances[0].pose != nullptr);
    // The two chests opened at the same time.
    CHECK(instances[0].pose == instances[1].pose);
    CHECK(instances[2].pose != instances[0].pose);
    CHECK(instances[2].model == 6);
    pass(0.5);
    CHECK(shown.update(props, 0.5).empty());

    // At rest in the animation that it shows while on.
    pass(3.0);
    CHECK(shown.update(props, 3.0).size() == 3);
    pass(4.0);
    CHECK(shown.update(props, 4.0).empty());

    props[0].turn(false, 4.0);
    props[2].turn(false, 4.0);
    CHECK(shown.update(props, 4.0) == std::vector<std::size_t>{0, 2});
    CHECK(instances[0].pose == nullptr);
    CHECK(instances[1].pose != nullptr);
    CHECK(instances[2].model == 5);
}

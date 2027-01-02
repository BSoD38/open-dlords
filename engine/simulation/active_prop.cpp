#include "engine/simulation/active_prop.h"

#include "engine/model/world_transform.h"
#include "engine/simulation/prop_animation.h"

#include <cstdint>
#include <utility>

namespace odl::simulation {

namespace {

bool has(const PropModel& model, std::uint8_t animation) { return model.animations->find(animation) != nullptr; }

} // namespace

ActiveProp::ActiveProp(const ModelledProp& made) : made_(made), moves_(made.model.loops()) {
    const auto& animations = *made_.model.animations;
    if (animations.first) {
        playback_.play(animations, *animations.first, 0.0);
    }
}

bool ActiveProp::can_turn() const {
    return made_.second_model || has(made_.model, prop_animation::on) || has(made_.model, prop_animation::turning_on);
}

// Plays the turn-on or turn-off action, or jumps to the end state when the model has no animation for the transition.
void ActiveProp::turn(bool on, double now) {
    const auto& model = on && made_.second_model ? *made_.second_model : made_.model;
    const auto animation = on ? prop_animation::turning_on : prop_animation::turning_off;
    const auto action = on ? PropAction::TurnOn : PropAction::TurnOff;
    const auto without = on ? PropAction::StayOn : PropAction::StayOff;
    act(has(model, animation) ? action : without, now);
}

// The game never repairs a prop that shows its second model.
void ActiveProp::act(PropAction action, double now) {
    on_ = action != PropAction::StayOff && action != PropAction::TurnOff;
    changed_ = true;
    turned_ = on_ || !made_.second_model;
    if (!turned_) {
        playback_ = {};
        moves_ = made_.model.loops();
        return;
    }
    simulation::act(playback_, *shown().animations, action, made_.prop.kind, now);
    update(now);
}

void ActiveProp::put(const formats::Vec3& position, const std::optional<formats::Vec3>& angles) {
    auto& prop = made_.prop;
    const auto by = (position - prop.position) * (1.0F / level::world_units_per_level_unit);
    prop.transform = model::put_at(prop.transform, position, angles);
    prop.position = position;
    prop.angles = angles.value_or(prop.angles);
    changed_ = true;
    for (auto* model : {&made_.model, made_.second_model ? &*made_.second_model : nullptr}) {
        if (model != nullptr && model->sphere) {
            model->sphere->centre = model->sphere->centre + by;
        }
    }
}

void ActiveProp::update(double now) {
    if (!turned_) {
        return;
    }
    const auto& animations = *shown().animations;
    playback_.update(now);
    moves_ = !playback_.is_pose_constant(animations);
    const auto* playing = playback_.find(model::Playback::Role::Base);
    // Back in the default pose of its model.
    if (!on_ && !moves_ && playing != nullptr && playing->number == animations.first) {
        turned_ = false;
        moves_ = made_.model.loops();
    }
}

model::Pose ActiveProp::pose(double now) const {
    const auto& [drawable, animations, sphere] = shown();
    return turned_           ? model::pose_at(*drawable, *animations, playback_, now)
           : shown().loops() ? drawable->pose(&*drawable->animation, static_cast<float>(now))
                             : drawable->initial_pose();
}

void ActiveProp::set_passable(bool is_passable) {
    changed_ = changed_ || is_passable != is_passable_;
    is_passable_ = is_passable;
}

std::optional<SolidProp> ActiveProp::solid(double now) const {
    if (has_second_model() || is_passable_) {
        return std::nullopt;
    }
    return solid_prop(made_.kind, made_.prop.position, *made_.model.drawable, pose(now), made_.prop.transform);
}

bool ActiveProp::take_changed() { return std::exchange(changed_, moves_) || moves_; }

} // namespace odl::simulation

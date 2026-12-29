#include "engine/scene/segment_logic.h"

#include "engine/formats/data_tables.h"

#include <exception>
#include <string>
#include <utility>

namespace odl::scene {

SegmentLogic::SegmentLogic(const assets::Install& install, std::optional<std::size_t> segment,
                           simulation::WorldFlags* flags, const data::SegmentState* state)
    : flags_(flags != nullptr ? flags : &own_flags_),
      logic_(segment ? assets::scene_logic(install, *segment) : std::nullopt) {
    if (logic_) {
        events_.emplace(static_cast<std::int32_t>(*segment), std::move(logic_->tables), logic_->scripts, *flags_,
                        state);
    }
}

effects::Obstacle nearest_of(effects::Obstacle obstacle, const simulation::Obstacles& obstacles) {
    return [obstacle = std::move(obstacle), &obstacles](const formats::Vec3& from, const formats::Vec3& to) {
        const auto reached = obstacle(from, to);
        const auto prop = obstacles.meets_a_prop(from, reached.value_or(to));
        return prop ? prop : reached;
    };
}

std::optional<std::size_t> Cast::add(simulation::Simulation& simulation, const level::Creature& creature) {
    const auto kind = formats::MonsterRecord::parse(tables_->monsters->record(creature.kind));
    const auto& items = tables_->items;
    const auto actor = simulation.add_creature(
        creature, kind, assets::character_script(*install_, *tables_, creature, kind), tables_->actions,
        creature.weapon != 0 && creature.weapon <= items.count() ? &items.item(creature.weapon) : nullptr);
    if (actor) {
        const auto& numbers = simulation.actors()[*actor].animations();
        played_[creature.body_type].insert(numbers.begin(), numbers.end());
    }
    return actor;
}

void Cast::add(const simulation::PartyMember& member) {
    const auto numbers = member.animations();
    played_[member.body_type()].insert(numbers.begin(), numbers.end());
    styles_[member.body_type()] = member.style();
}

model::AnimationSet Cast::animations(std::size_t body_type, const model::Model& model) const {
    const auto numbers = played_.find(body_type);
    if (numbers == played_.end()) {
        return {};
    }
    try {
        const auto& bodies = tables_->bodies;
        const auto of_a_member = styles_.find(body_type);
        const bool has_styles = bodies.body_type(body_type).style_set < bodies.style_sets.size();
        const auto style =
            of_a_member != styles_.end() && has_styles ? std::optional(of_a_member->second)
                                                        : bodies.body_type(body_type).style;
        return models_->body_animations(body_type, style, model, numbers->second);
    } catch (const std::exception& error) {
        install_->report("the animations of body type " + std::to_string(body_type) + ": " + error.what());
        return {};
    }
}

} // namespace odl::scene

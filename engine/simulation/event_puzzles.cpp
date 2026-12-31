#include "engine/simulation/simulation.h"

#include <algorithm>
#include <utility>

namespace odl::simulation {

using formats::Vec3;
using PlacedItem = data::SegmentState::PlacedItem;

void Simulation::follow_placed_items() {
    if (items_ == nullptr || item_models_ == nullptr) {
        return;
    }
    const auto wanted = events_->placed_items();
    const auto is_among = [](std::span<const PlacedItem> items, const PlacedItem& item) {
        return std::ranges::find(items, item) != items.end();
    };
    std::erase_if(placed_items_, [&](const PlacedItem& item) {
        const bool goes = !is_among(wanted, item);
        if (goes) {
            ground_items_.take_from_slot(item.slot);
        }
        return goes;
    });
    for (const auto& item : wanted) {
        const auto prop = item.prop.level() == id_of(0).level() ? events_->prop_position(item.prop) : std::nullopt;
        if (!prop || is_among(placed_items_, item)) {
            continue;
        }
        if (const auto made =
                level::ground_item(item.item, *prop + item.offset, {0.0F, item.heading, 0.0F}, *items_, *item_models_)
                    .item) {
            ground_items_.put_in_slot(item.slot, *made);
        }
        placed_items_.push_back(item);
    }
}

bool Simulation::is_usable_in_slot(std::int32_t slot) const {
    const auto found = std::ranges::find(placed_items_, slot, &PlacedItem::slot);
    return found != placed_items_.end() && found->usable;
}

void Simulation::move_chessman(const SceneEvents::ChessMove& move) {
    auto* actor = creature_with(move.creature);
    if (scene_rules_ == nullptr || actor == nullptr) {
        return;
    }
    if (move.square) {
        const auto& row = scene_rules_->chess.squares.at(static_cast<std::size_t>(move.man));
        actor->life.send_to({level_, std::nullopt, row.at(static_cast<std::size_t>(*move.square))});
    }
    if (move.set_free) {
        actor->life.set_free();
    }
}

// 1.5C `0045df00` and `0045dcc0`, Steam `0046d130` and `0046cef0`.
// shortcut: the party's member does not fade in, as after any move of the party; fade it once the renderer can.
void Simulation::reset_chess(const SceneEvents::Chessmen& men) {
    constexpr float heading = 512.0F;
    constexpr std::uint8_t beam_of_a_teleport = 123;
    constexpr Vec3 up{0.0F, 1152.0F, 0.0F};
    if (scene_rules_ == nullptr) {
        return;
    }
    const auto& chess = scene_rules_->chess;
    for (std::size_t man = 0; man < men.size(); ++man) {
        auto* actor = creature_with(men[man]);
        if (actor == nullptr) {
            continue;
        }
        if (actor->life.dead() || actor->life.gone() || actor->life.can_be_hurt()) {
            spawn_anew(*actor, chess.men_start[man], heading);
        } else {
            put_elsewhere(*actor, level_, chess.men_start[man], false);
            actor->life.face(heading);
            actor->life.stand_by();
        }
    }
    if (leader_) {
        const auto from = leader_->movement.feet();
        const auto to = on_the_ground(chess.party_start.front()).value_or(chess.party_start.front());
        effects_to_come_.push_back({beam_of_a_teleport, from, from + up});
        effects_to_come_.push_back({beam_of_a_teleport, to, to + up});
        events_->move_party({std::nullopt, level_, to, false});
    }
}

void Simulation::spawn_anew(Actor& actor, const Vec3& place, float heading) {
    const auto object = std::exchange(actor.creature.object, 0U);
    actor.life.leave();
    actor.moved = true;
    std::erase_if(remembered_, [&](const data::CreatureState& was) { return was.object == object; });
    spawns_.push_back({actor.creature.kind, on_the_ground(place).value_or(place), {0.0F, heading, 0.0F}, 0,
                       next_spawned_++, actor.creature.instance, object});
}

} // namespace odl::simulation

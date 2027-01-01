#include "engine/simulation/simulation.h"

#include <algorithm>

// The spawners that events start (docs/systems/event-instructions.md#spawners).
namespace odl::simulation {

namespace {

// `D6PROP.DAT`: a creature that comes out of this prop appears high up on it.
constexpr std::size_t demon_gate_wall = 506;

std::int32_t max_group_size(const formats::MonsterRecord& kind) {
    return static_cast<std::int32_t>(kind.group.count * kind.group.sides + kind.group.base);
}

} // namespace

bool Simulation::is_alive(std::uint32_t spawned_creature) const {
    return std::ranges::find(spawns_, spawned_creature, &level::Spawn::number) != spawns_.end() ||
           std::ranges::any_of(actors_, [&](const Actor& actor) {
               return actor.creature.number == spawned_creature && !actor.life.dead() && !actor.life.gone();
           });
}

void Simulation::update_spawners(float seconds, std::span<const SceneEvents::Occupant> occupants) {
    if (spawning_) {
        // shortcut: a spawner rests while the player is on another level; run it there once several levels run at a
        // time.
        std::erase_if(events_->spawners(), [&](Spawner& spawner) {
            return spawner.next.level == level_ && !update_spawner(spawner, seconds, occupants);
        });
    }
}

// 1.5C `0045ca10` and `0045cec0`, Steam `0046bca0` and `0046c110`.
bool Simulation::update_spawner(Spawner& spawner, float seconds, std::span<const SceneEvents::Occupant> occupants) {
    auto& next = spawner.next;
    if (next.monster < 1 || static_cast<std::size_t>(next.monster) > spawning_->monsters->count()) {
        return false;
    }
    const auto kind_of_the_next = [&] {
        return formats::MonsterRecord::parse(spawning_->monsters->record(static_cast<std::size_t>(next.monster)));
    };
    const auto segment = events_->segment();
    if (!spawner.counts && spawner.flag != 0 && flags_->get(segment, spawner.flag) == 0) {
        return false;
    }
    const auto* prop = standing_prop(spawner.prop);
    if (spawner.prop.value != 0 && prop == nullptr && level_ == overworld_level) {
        // Its block is not loaded yet.
        return true;
    }
    if (!spawner.left_in_group) {
        spawner.left_in_group = max_group_size(kind_of_the_next());
        if (prop != nullptr && prop->kind == demon_gate_wall) {
            next.position.y = prop->position.y + spawner.effect_height;
            spawner.prop = {};
        }
    }
    if (seconds < spawner.seconds_left) {
        spawner.seconds_left -= seconds;
        return true;
    }
    spawner.seconds_left = 0.0F;
    const bool is_clear = !events_->is_occupied(spawner.area, occupants);
    if (!spawner.effect_shown) {
        if (spawner.limit > 0) {
            std::erase_if(spawner.living, [&](std::uint32_t number) { return !is_alive(number); });
            if (std::ssize(spawner.living) >= spawner.limit) {
                return true;
            }
            if (spawner.counts && spawner.spawned >= spawner.limit) {
                if (spawner.living.empty() && spawner.flag != 0) {
                    flags_->set(segment, spawner.flag, 1);
                }
                return !spawner.living.empty();
            }
        }
        if (is_clear) {
            if (spawner.effect >= 0) {
                const auto from = spawner.prop.value != 0 && prop != nullptr ? prop->position : next.position;
                const formats::Vec3 to{from.x, from.y + spawner.effect_height, from.z};
                effects_to_come_.push_back({static_cast<std::uint8_t>(spawner.effect), from, to});
                start_sound(spawner.effect_sound, to);
            }
            spawner.effect_shown = true;
            spawner.seconds_left = spawner.delay;
        }
        return true;
    }
    if (!is_clear) {
        return true;
    }
    const auto spawned = spawn_one(next);
    if (spawned) {
        ++spawner.spawned;
        spawner.living.push_back(*spawned);
    }
    spawner.effect_shown = false;
    spawner.seconds_left = spawner.pause;
    const bool goes_by_the_group = !spawner.counts && spawner.flag == 0;
    if (goes_by_the_group && --*spawner.left_in_group > 0) {
        return true;
    }
    // At the strength 0 and after no group, the chance is that of the record alone.
    const auto companion = spawning_->rules.companion(kind_of_the_next(), 0, 0, random_).value_or(0);
    if (companion != 0) {
        next.monster = companion;
        spawner.left_in_group.reset();
    }
    return companion != 0 || !goes_by_the_group;
}

} // namespace odl::simulation

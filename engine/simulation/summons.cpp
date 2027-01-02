#include "engine/simulation/simulation.h"

#include "engine/rules/dice.h"
#include "engine/rules/summoning.h"

#include <algorithm>
#include <array>

// The creatures that spells summon (docs/systems/spells.md).
namespace odl::simulation {

using formats::Vec3;

const data::LevelState::Summoned* Simulation::summoned(const Actor& actor) const {
    const auto spawned = spawned_.find(actor.creature.number);
    return spawned != spawned_.end() && spawned->second.summoned ? &*spawned->second.summoned : nullptr;
}

int Simulation::summoned_by_players() const {
    return static_cast<int>(std::ranges::count_if(spawned_, [](const auto& spawned) {
        return spawned.second.summoned && spawned.second.summoned->owner == level::player_number;
    }));
}

// 1.5C `00465740` and `00463fd0`, Steam `0047bb20`.
int Simulation::summon(std::uint32_t caster, std::size_t spell, int above, float factor) {
    constexpr std::array<float, 9> turns{64.0F, -64.0F, -128.0F, 128.0F, 0.0F, 192.0F, -192.0F, -256.0F, 256.0F};
    constexpr float caster_forward_offset = 1536.0F;
    constexpr std::uint8_t arrival_effect = 65;
    constexpr std::int32_t comes = 66;
    const bool is_player = caster == level::player_number;
    const auto* creature = is_player ? nullptr : actor_with(caster);
    if (!spawning_ || !combat_rules_ || (is_player ? !player_ : creature == nullptr)) {
        return 0;
    }
    rules::Summoner by{.is_player = is_player,
                       .above = above,
                       .factor = factor,
                       .body_type = is_player ? player_->body_type() : creature->creature.body_type,
                       .has_player_side = summoned_by_players()};
    int there = 0;
    for (const auto& [number, spawned] : spawned_) {
        there += spawned.summoned ? 1 : 0;
        by.own += spawned.summoned && spawned.summoned->owner == caster ? 1 : 0;
    }
    const auto what = rules::summoning(combat_rules_->is_steam_version(), spell, by, random_);
    if (!what || what->monster > spawning_->monsters->count()) {
        return 0;
    }
    const float half_height = (is_player ? player_->movement.body().height : creature->life.body_height()) / 2.0F;
    const auto middle =
        (is_player ? player_->movement.feet() : creature->life.position()) + Vec3{0.0F, half_height, 0.0F};
    const float heading = is_player ? player_->movement.heading() : creature->life.heading();
    std::optional<Vec3> spot;
    for (const float turn : turns) {
        spot = place_on_ground(middle + direction_of(heading + turn) * (half_height + caster_forward_offset));
        if (spot && is_free(*spot, creature_room)) {
            break;
        }
        spot.reset();
    }
    const auto in_water = [&](const Vec3& place) { return paths_.liquid_at(place) == Liquid::Water; };
    if (!spot || in_water(*spot) ||
        data::any_box_holds(spawning_->places->empty_boxes, spawning_->segment, current_level(), *spot)) {
        return 0;
    }
    const auto kind = formats::MonsterRecord::parse(spawning_->monsters->record(what->monster));
    const float height = body_of(formats::MonsterRecord{}).height;
    const int count = std::clamp(rules::roll(kind.group, random_), 1, what->count);
    int come = 0;
    for (int tried = 0; tried < static_cast<int>(data::EncounterTable::cell_count) && come < count &&
                        there + come <= rules::max_earlier_summons;
         ++tried) {
        const auto place = cell_position(*spot, tried, min_cell_width, true);
        if (!place || in_water(*place) ||
            (come > 0 && paths_.level() != nullptr && !paths_.sees(*place, height, *spot, height))) {
            continue;
        }
        spawn_at(what->monster, *place, heading, level::Hides, what->stronger).summoned = {caster, what->seconds,
                                                                                           what->loyal_seconds};
        pending_effects_.push_back({arrival_effect, *place, *place});
        if (come == 0) {
            start_sound(comes, *place);
        }
        ++come;
    }
    return come;
}

void Simulation::start_summoned(Actor& actor, const data::LevelState::Summoned& summoned) {
    constexpr float time_to_arrive = 1.0F;
    actor.life.arrive(time_to_arrive);

    if (summoned.owner == level::player_number) {
        actor.life.side_with_player(true);
        actor.life.follow(summoned.owner);
    }
}

// 1.5C `00497340`, Steam `004b1110`.
// shortcut: it is gone at once, and keeps the quest items that it would drop; fade it over half a second once the
// renderer can blend the meshes of creatures.
void Simulation::update_summoned(float seconds) {
    std::erase_if(spawned_, [&](auto& entry) {
        auto& [number, spawned] = entry;
        if (!spawned.summoned) {
            return false;
        }
        auto& [owner, seconds_left, loyal_seconds] = *spawned.summoned;
        auto* actor = actor_with(number);
        seconds_left -= seconds;
        if (seconds_left <= 0.0F || (actor != nullptr && actor->life.dead())) {
            if (actor != nullptr) {
                actor->life.leave();
                actor->moved = true;
            }
            return true;
        }
        if (loyal_seconds && (*loyal_seconds -= seconds) <= 0.0F) {
            loyal_seconds = rules::seconds_between_escapes;
            if (actor != nullptr && owner && !actor->life.target() && rules::roll_escape(random_)) {
                owner.reset();
                actor->life.side_with_player(false);
                actor->life.follow(std::nullopt);
            }
        }
        return false;
    });
}

} // namespace odl::simulation

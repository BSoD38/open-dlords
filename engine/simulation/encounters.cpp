#include "engine/simulation/simulation.h"

#include "engine/rules/dice.h"
#include "engine/simulation/collision.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <tuple>

namespace odl::simulation {

namespace {

using formats::MonsterRecord;
using formats::Vec3;

constexpr float half_a_turn = heading_units_per_turn / 2.0F;
constexpr float side_of_the_overworld = data::EncounterTable::blocks_per_side * data::EncounterTable::block_size;

float seconds_of(std::int32_t milliseconds) { return static_cast<float>(milliseconds) / 1000.0F; }

} // namespace

rules::Players Simulation::players() const {
    const auto* character = player_->character;
    // shortcut: there is one player character; count them once there are more.
    return character != nullptr ? rules::Players{1, character->level, character->experience, summoned_by_players()}
                                : rules::Players{};
}

std::optional<std::uint8_t> Simulation::level_of_the_place() const {
    return level_ == overworld_level ? std::nullopt : std::optional(static_cast<std::uint8_t>(level_));
}

bool Simulation::in_a_talk() const {
    return std::ranges::any_of(actors_, [](const Actor& actor) {
        const auto* script = actor.life.script();
        return script != nullptr && (script->talks() || script->waits_to_be_read());
    });
}

bool Simulation::is_held(const Actor& actor) const {
    const auto* script = actor.life.script();
    return creatures_held_ && !(in_a_conversation_ && script != nullptr &&
                                (script->talks() || script->goes_about_during_a_talk()));
}

Simulation::SpawnCounts Simulation::count_spawned() const {
    SpawnCounts counts;
    for (const auto& actor : actors_) {
        const auto spawned = spawned_.find(actor.creature.number);
        if (spawned != spawned_.end() && !spawned->second.summoned && !actor.life.gone()) {
            ++counts.all;
            ++(spawned->second.bystander ? counts.bystanders : counts.fighting);
        }
    }
    return counts;
}

std::optional<Vec3> Simulation::on_the_ground(const Vec3& place) const {
    constexpr float under_everything = -1.0e6F;
    constexpr float max_ground_distance = 4096.0F;
    if (paths_.level() == nullptr) {
        return Vec3{place.x, paths_.ground({place.x, under_everything, place.z}), place.z};
    }
    const auto floor = floor_near(paths_, place, 0.0F, max_ground_distance);
    return floor ? std::optional(Vec3{place.x, floor->height, place.z}) : std::nullopt;
}

bool Simulation::is_free(const Vec3& feet, float radius) const {
    if (paths_.level() == nullptr) {
        const auto on_the_map = [](float at) { return at >= 0.0F && at < side_of_the_overworld; };
        if (!on_the_map(feet.x) || !on_the_map(feet.z)) {
            return false;
        }
    } else if (!paths_.is_open_space(feet, body_of(MonsterRecord{}).height, Medium::Both, obstacles_)) {
        return false;
    }
    return obstacles_.has_room(feet, radius);
}

// shortcut: only one player can be near the spot; keep it 28,672 units from each once there are more.
std::optional<std::pair<Vec3, float>> Simulation::spot_on_the_overworld(float away) const {
    constexpr std::array<float, 8> turns{0.0F, 128.0F, -128.0F, -256.0F, 256.0F, 384.0F, -384.0F, 512.0F};
    constexpr float from_the_edge = 4096.0F;
    constexpr float room = 1024.0F;
    const auto inside = [](float at) { return at >= from_the_edge && at < side_of_the_overworld - from_the_edge; };
    for (const float turn : turns) {
        const float heading = player_->movement.heading() + turn;
        const auto ahead = player_->movement.feet() + direction_of(heading) * away;
        if (!inside(ahead.x) || !inside(ahead.z)) {
            continue;
        }
        if (const auto spot = on_the_ground(ahead); spot && is_free(*spot, room)) {
            return std::pair(*spot, heading);
        }
    }
    return std::nullopt;
}

// shortcut: only one player may see the spot; ask each once there are more.
std::optional<std::pair<Vec3, float>> Simulation::spot_by_the_waypoints() {
    constexpr float in_sight = 28672.0F;
    const auto& movement = player_->movement;
    const auto feet = movement.feet();
    const auto from = paths_.nearest({feet.x, feet.y + Walk::eye_height, feet.z}, Medium::Land);
    if (!from) {
        return std::nullopt;
    }
    const float height = body_of(MonsterRecord{}).height;
    const auto is_good = [&](const Vec3& waypoint) {
        const Vec3 stands{waypoint.x, paths_.standing_height(waypoint), waypoint.z};
        return is_free(stands, room_of_a_creature) &&
               (length(stands - feet) >= in_sight || !paths_.sees(feet, movement.body().height, stands, height));
    };
    const auto found = paths_.place_for_an_encounter(*from, is_good, random_);
    if (!found) {
        return std::nullopt;
    }
    const auto spot = paths_.position(*found);
    const float turn = std::atan2(spot.x - feet.x, spot.z - feet.z) / (2.0F * std::numbers::pi_v<float>);
    return std::pair(spot, turn * heading_units_per_turn);
}

bool Simulation::is_left_behind(const Actor& actor) const {
    constexpr float near = 49152.0F;
    constexpr float far_on_the_overworld = 98304.0F;
    const auto spawned = spawned_.find(actor.creature.number);
    if (!player_ || spawned == spawned_.end() || spawned->second.stays || spawned->second.summoned ||
        actor.life.dead() || actor.life.gone()) {
        return false;
    }
    const auto& movement = player_->movement;
    const float away = length(actor.creature.position - movement.feet());
    if (away <= near) {
        return false;
    }
    return paths_.level() == nullptr ? away > far_on_the_overworld
                                     : !paths_.sees(actor.creature.position, actor.life.body_height(), movement.feet(),
                                                    movement.body().height);
}

void Simulation::update_encounter_clock(float seconds, float walked) {
    if (!spawning_ || encounters_paused_ || player_->dead()) {
        return;
    }
    if (!(events_ != nullptr ? events_->encounters_on() : std::nullopt).value_or(spawning_->timing.on)) {
        return;
    }
    const auto& by = *spawning_;
    const auto timing = by.rules.timing(by.timing);
    auto& clock = *encounter_clock_;
    if (std::ranges::any_of(actors_, [](const Actor& actor) { return actor.life.in_combat(); })) {
        clock.wait = seconds_of(timing.wait_after_fight);
        return;
    }
    // A talk holds the wait (1.5C `00778b94`), and the distance, which the player of the game cannot go then.
    const bool talk = in_a_talk();
    clock.walked += talk ? 0.0F : walked;
    const bool by_distance = clock.walked > static_cast<float>(timing.distance);
    if (by_distance) {
        clock.walked = 0.0F;
    }
    if (seconds < clock.rest) {
        clock.rest -= seconds;
        clock.since_rest = 0.0F;
    } else {
        clock.rest = 0.0F;
        clock.since_rest += seconds;
    }
    if (talk) {
        return;
    }
    if (!by_distance && seconds < clock.wait) {
        clock.wait -= seconds;
        return;
    }
    clock.wait = seconds_of(timing.wait);
    const auto counts = count_spawned();
    if (data::any_box_holds(by.places->quiet_boxes, by.segment, level_of_the_place(), player_->movement.feet()) ||
        !by.rules.starts(by.segment, by.with_terrain, players(), counts.all, counts.fighting, clock.since_rest,
                         random_)) {
        return;
    }
    clock.since_rest = 0.0F;
    spawn({});
    clock.rest = seconds_of(timing.rest);
    clock.wait = 0.0F;
}

Simulation::Spawned& Simulation::spawn_at(std::uint16_t monster, const Vec3& place, float heading, std::uint32_t flags,
                                          int stronger) {
    const auto number = next_spawned_++;
    spawns_.push_back({monster, place, {0.0F, heading, 0.0F}, flags, number});
    return spawned_[number] = {flags, stronger};
}

// 1.5C `00465220` and `00465340`, Steam `0047b660` and `0047b770`.
std::optional<std::uint32_t> Simulation::spawn_one(const SceneEvents::NewCreature& wanted) {
    if (!spawning_ || wanted.monster < 1 || static_cast<std::size_t>(wanted.monster) > spawning_->monsters->count()) {
        return std::nullopt;
    }
    const auto spot = wanted.onto_the_ground ? on_the_ground(wanted.position).value_or(wanted.position)
                                             : wanted.position;
    const bool exactly_there = (wanted.spawn_flags & SceneEvents::NewCreature::exactly_there) != 0;
    if (!exactly_there &&
        (data::any_box_holds(spawning_->places->empty_boxes, spawning_->segment, level_of_the_place(), spot) ||
         !is_free(spot, wanted.radius))) {
        return std::nullopt;
    }
    const std::uint32_t flags = exactly_there ? level::Hides | level::KeepsPosition
                                              : (wanted.spawn_flags & ~level::HidesUntilWoken) | level::Hides;
    const bool stays = (flags & level::KeepsPosition) != 0;
    spawn_at(static_cast<std::uint16_t>(wanted.monster), stays ? spot : on_the_ground(spot).value_or(spot),
             wanted.heading, flags, 0);
    if (!exactly_there) {
        start_sound(wanted.sound, spot);
    }
    return spawns_.back().number;
}

void Simulation::ambush(const SceneEvents::Ambush& ambush) {
    constexpr float raise = 160.0F;
    if (const auto* prop = standing_prop(ambush.prop)) {
        spawn_one({.monster = ambush.monster,
                  .position = prop->position + Vec3{0.0F, ambush.raised ? raise : 0.0F, 0.0F},
                  .heading = prop->heading,
                  .spawn_flags = SceneEvents::NewCreature::exactly_there});
    }
}

std::optional<Vec3> Simulation::place_in_a_cell(const Vec3& spot, int tried, float width,
                                                bool onto_the_ground) const {
    constexpr float lift = 512.0F;
    constexpr int cells_per_side = static_cast<int>(data::EncounterTable::cells_per_side);
    const int cell = spawning_->places->cell_order[static_cast<std::size_t>(tried)];
    std::optional place = Vec3{spot.x + static_cast<float>(cell % cells_per_side) * width - 2.0F * width, spot.y,
                               spot.z + static_cast<float>(cell / cells_per_side) * width - 2.0F * width};
    if (onto_the_ground) {
        place = on_the_ground({place->x, place->y + lift, place->z});
    }
    return place && is_free(*place, room_of_a_creature) ? place : std::nullopt;
}

void Simulation::spawn(const EncounterRequest& request) {
    constexpr float away = 36864.0F;
    constexpr float away_for_one_that_hides = 10240.0F;
    constexpr float beside_a_wide_monster = 256.0F;
    constexpr int cell_count = static_cast<int>(data::EncounterTable::cell_count);
    if (!spawning_ || !player_) {
        return;
    }
    const auto& by = *spawning_;
    const bool at_random = !request.at;
    const bool on_the_overworld = paths_.level() == nullptr;
    const auto level = level_of_the_place();
    const auto kept_out = [&](const Vec3& place) {
        return data::any_box_holds(by.places->empty_boxes, by.segment, level, place);
    };
    Vec3 spot;
    // The heading from the player to the spot.
    float towards = player_->movement.heading();
    if (request.at) {
        spot = *request.at;
    } else if (const auto found = on_the_overworld ? spot_on_the_overworld(away) : spot_by_the_waypoints()) {
        std::tie(spot, towards) = *found;
    } else {
        return;
    }
    if (kept_out(spot)) {
        return;
    }
    if (request.onto_the_ground) {
        spot = on_the_ground(spot).value_or(spot);
    }
    const auto in_water = [&](const Vec3& place) { return paths_.liquid_at(place) == Liquid::Water; };
    const bool wet = by.rules.distinguishes_water(by.segment) && in_water(spot);
    auto monster = request.monster.value_or(0);
    if (!request.monster) {
        const auto given = events_ != nullptr ? events_->encounter_tables() : std::span<const data::GivenEncounterTable>();
        const auto table = by.places->table_at(by.segment, level, spot.x, spot.z, given);
        monster = by.rules.monster(*by.places, table, by.segment, wet, random_);
    }
    if (monster == 0 || monster > by.monsters->count()) {
        return;
    }
    auto kind = MonsterRecord::parse(by.monsters->record(monster));
    if (on_the_overworld && by.rules.brings_nearer(by.segment, kind)) {
        if (const auto nearer = spot_on_the_overworld(away_for_one_that_hides); nearer && !kept_out(nearer->first)) {
            spot = nearer->first;
        }
    }
    const auto counts = count_spawned();
    if ((kind.flags & MonsterRecord::Bystander) != 0 && counts.bystanders > rules::Encounters::max_bystanders) {
        return;
    }
    const float width = static_cast<float>(kind.radius) > min_cell_width
                            ? static_cast<float>(kind.radius) + beside_a_wide_monster
                            : min_cell_width;
    const auto group = players();
    auto plan = by.rules.plan(by.segment, group, kind, !at_random, std::clamp(request.count, 0, cell_count), random_);
    const int cells = request.cells < 1 || request.cells > cell_count ? cell_count : request.cells;
    const float back = towards - half_a_turn;
    const float heading = back - heading_units_per_turn * std::floor(back / heading_units_per_turn);
    const std::uint32_t kept_flags =
        request.flags & ~(at_random ? level::HidesUntilWoken | level::HidesIndoors : level::HidesUntilWoken);
    const std::uint32_t flags = kept_flags | level::Hides;
    const auto place_of = [&](int tried) {
        const auto place = place_in_a_cell(spot, tried, width, request.onto_the_ground);
        return place && in_water(*place) == wet ? place : std::nullopt;
    };
    const float height = body_of(MonsterRecord{}).height;
    int tried = 0;
    int spawned = 0;
    for (int groups = 1;; ++groups) {
        std::optional<Vec3> place;
        while (!(place = place_of(tried))) {
            if (++tried >= cells) {
                return;
            }
        }
        spawn_at(monster, *place, heading, flags, rules::below(random_, plan.strength + 1));
        ++spawned;
        ++tried;
        const int size = by.rules.group(kind, plan.strength, group.count, random_);
        for (int in_the_group = 1; in_the_group < size; ++tried) {
            if (tried >= cells || spawned >= plan.limit) {
                return;
            }
            place = place_of(tried);
            if (!place || (!on_the_overworld && !paths_.sees(*place, height, spot, height))) {
                continue;
            }
            if (counts.all + spawned >= rules::Encounters::max_active) {
                return;
            }
            spawn_at(monster, *place, heading, flags, rules::below(random_, plan.strength + 1));
            ++spawned;
            ++in_the_group;
        }
        if (tried >= cells) {
            return;
        }
        if (plan.strength > 2) {
            plan.strength -= rules::below(random_, 2);
        }
        if (plan.counted ? spawned >= plan.limit : groups > plan.strength) {
            return;
        }
        if (const auto next = by.rules.companion(kind, plan.strength, groups, random_)) {
            if (*next == 0 || *next > by.monsters->count()) {
                return;
            }
            monster = *next;
            kind = MonsterRecord::parse(by.monsters->record(monster));
        } else if (!plan.counted) {
            return;
        }
    }
}

} // namespace odl::simulation

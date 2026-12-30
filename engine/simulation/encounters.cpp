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
// The radius that the game tests the place of a made creature with.
constexpr float room_of_a_creature = 544.0F;
constexpr float side_of_the_overworld = data::EncounterTable::blocks_per_side * data::EncounterTable::block_size;

Vec3 along(float heading) {
    const float angle = heading * 2.0F * std::numbers::pi_v<float> / heading_units_per_turn;
    return {std::sin(angle), 0.0F, std::cos(angle)};
}

float seconds_of(std::int32_t milliseconds) { return static_cast<float>(milliseconds) / 1000.0F; }

} // namespace

rules::Party Simulation::party() const {
    const auto* character = leader_->character;
    // shortcut: the party has one member; count them once there are more.
    return character != nullptr ? rules::Party{1, character->level, character->experience} : rules::Party{};
}

std::optional<std::uint8_t> Simulation::level_of_the_place() const {
    return level_ == the_open ? std::nullopt : std::optional(static_cast<std::uint8_t>(level_));
}

bool Simulation::in_a_talk() const {
    return std::ranges::any_of(actors_, [](const Actor& actor) {
        const auto* script = actor.life.script();
        return script != nullptr && (script->talks() || script->waits_to_be_read());
    });
}

Simulation::About Simulation::made_about() const {
    About about;
    for (const auto& actor : actors_) {
        const auto made = made_.find(actor.creature.number);
        if (made != made_.end() && !actor.life.gone()) {
            ++about.all;
            ++(made->second.bystander ? about.bystanders : about.fighting);
        }
    }
    return about;
}

std::optional<Vec3> Simulation::on_the_ground(const Vec3& place) const {
    constexpr float under_everything = -1.0e6F;
    constexpr float farthest_ground = 4096.0F;
    if (paths_.level() == nullptr) {
        return Vec3{place.x, paths_.ground({place.x, under_everything, place.z}), place.z};
    }
    const auto floor = floor_near(paths_, place, 0.0F, farthest_ground);
    return floor ? std::optional(Vec3{place.x, floor->height, place.z}) : std::nullopt;
}

bool Simulation::is_free(const Vec3& feet, float radius) const {
    const float height = body_of(MonsterRecord{}).height;
    if (paths_.level() == nullptr) {
        const auto on_the_map = [](float at) { return at >= 0.0F && at < side_of_the_overworld; };
        if (!on_the_map(feet.x) || !on_the_map(feet.z)) {
            return false;
        }
    } else if (!paths_.in_the_open(feet, height, Medium::Both, obstacles_)) {
        return false;
    }
    return obstacles_.has_room({radius, height}, feet);
}

// shortcut: no member other than the leader can be near the spot; keep the spot 28,672 units from each once there is
// a party.
std::optional<std::pair<Vec3, float>> Simulation::spot_in_the_open(float away) const {
    constexpr std::array<float, 8> turns{0.0F, 128.0F, -128.0F, -256.0F, 256.0F, 384.0F, -384.0F, 512.0F};
    constexpr float from_the_edge = 4096.0F;
    constexpr float room = 1024.0F;
    const auto inside = [](float at) { return at >= from_the_edge && at < side_of_the_overworld - from_the_edge; };
    for (const float turn : turns) {
        const float heading = leader_->movement.heading() + turn;
        const auto ahead = leader_->movement.feet() + along(heading) * away;
        if (!inside(ahead.x) || !inside(ahead.z)) {
            continue;
        }
        if (const auto spot = on_the_ground(ahead); spot && is_free(*spot, room)) {
            return std::pair(*spot, heading);
        }
    }
    return std::nullopt;
}

// shortcut: the leader is the one member that may see the spot; ask each once there is a party.
std::optional<std::pair<Vec3, float>> Simulation::spot_by_the_waypoints() {
    constexpr float in_sight = 28672.0F;
    const auto& movement = leader_->movement;
    const auto feet = movement.feet();
    const auto from = paths_.nearest({feet.x, feet.y + Walk::eye_height, feet.z}, Medium::Land);
    if (!from) {
        return std::nullopt;
    }
    const float tall = body_of(MonsterRecord{}).height;
    const auto is_good = [&](const Vec3& waypoint) {
        const Vec3 stands{waypoint.x, paths_.standing_height(waypoint), waypoint.z};
        return is_free(stands, room_of_a_creature) &&
               (length(stands - feet) >= in_sight || !paths_.sees(feet, movement.body().height, stands, tall));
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
    constexpr float far_in_the_open = 98304.0F;
    const auto made = made_.find(actor.creature.number);
    if (!leader_ || made == made_.end() || made->second.stays || actor.life.dead() || actor.life.gone()) {
        return false;
    }
    const auto& movement = leader_->movement;
    const float away = length(actor.creature.position - movement.feet());
    if (away <= near) {
        return false;
    }
    return paths_.level() == nullptr
               ? away > far_in_the_open
               : !paths_.sees(actor.creature.position, actor.life.tall(), movement.feet(), movement.body().height);
}

void Simulation::pass_encounter_time(float seconds, float walked) {
    if (!making_ || encounters_held_ || leader_->dead()) {
        return;
    }
    if (!(events_ != nullptr ? events_->encounters_on() : std::nullopt).value_or(making_->timing.on)) {
        return;
    }
    const auto& by = *making_;
    const auto timing = by.rules.timing(by.timing);
    auto& clock = encounter_clock_;
    if (std::ranges::any_of(actors_, [](const Actor& actor) { return actor.life.in_a_fight(); })) {
        clock.wait = seconds_of(timing.wait_after_fight);
        return;
    }
    // A talk holds the wait (1.5C `00778b94`), and the way, which the party of the game cannot go then.
    const bool talk = in_a_talk();
    clock.walked += talk ? 0.0F : walked;
    const bool by_the_way = clock.walked > static_cast<float>(timing.way);
    if (by_the_way) {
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
    if (!by_the_way && seconds < clock.wait) {
        clock.wait -= seconds;
        return;
    }
    clock.wait = seconds_of(timing.wait);
    const auto about = made_about();
    if (data::any_box_holds(by.places->quiet_boxes, by.segment, level_of_the_place(), leader_->movement.feet()) ||
        !by.rules.starts(by.segment, by.with_terrain, party(), about.all, about.fighting, clock.since_rest, random_)) {
        return;
    }
    clock.since_rest = 0.0F;
    make({});
    clock.rest = seconds_of(timing.rest);
    clock.wait = 0.0F;
}

void Simulation::put(std::uint16_t monster, const Vec3& place, float heading, std::uint32_t flags) {
    const auto number = next_made_++;
    made_[number].spawn_flags = flags;
    spawns_.push_back({monster, place, {0.0F, heading, 0.0F}, flags, number});
}

// shortcut: the game makes each of these creatures a little stronger than its kind, by a tenth of a number below the
// strength plus one (1.5C `00603be4`); add it with the difficulty's own scaling of a creature.
void Simulation::make(const Wanted& wanted) {
    constexpr float away = 36864.0F;
    constexpr float away_for_one_that_hides = 10240.0F;
    constexpr float least_cell = 1280.0F;
    constexpr float beside_a_wide_monster = 256.0F;
    constexpr float lift = 512.0F;
    constexpr int cells_per_side = static_cast<int>(data::EncounterTable::cells_per_side);
    constexpr int cell_count = static_cast<int>(data::EncounterTable::cell_count);
    if (!making_ || !leader_) {
        return;
    }
    const auto& by = *making_;
    const bool at_random = !wanted.at;
    const bool in_the_open = paths_.level() == nullptr;
    const auto level = level_of_the_place();
    const auto kept_out = [&](const Vec3& place) {
        return data::any_box_holds(by.places->empty_boxes, by.segment, level, place);
    };
    Vec3 spot;
    // The heading from the leader to the spot.
    float towards = leader_->movement.heading();
    if (wanted.at) {
        spot = *wanted.at;
    } else if (const auto found = in_the_open ? spot_in_the_open(away) : spot_by_the_waypoints()) {
        std::tie(spot, towards) = *found;
    } else {
        return;
    }
    if (kept_out(spot)) {
        return;
    }
    if (wanted.onto_the_ground) {
        spot = on_the_ground(spot).value_or(spot);
    }
    const auto in_water = [&](const Vec3& place) { return paths_.liquid_at(place) == Liquid::Water; };
    const bool wet = by.rules.minds_water(by.segment) && in_water(spot);
    auto monster = wanted.monster.value_or(0);
    if (!wanted.monster) {
        const auto given = events_ != nullptr ? events_->encounter_tables() : std::span<const data::GivenEncounterTable>();
        const auto table = by.places->table_at(by.segment, level, spot.x, spot.z, given);
        monster = by.rules.monster(*by.places, table, by.segment, wet, random_);
    }
    if (monster == 0 || monster > by.monsters->count()) {
        return;
    }
    auto kind = MonsterRecord::parse(by.monsters->record(monster));
    if (in_the_open && by.rules.brings_nearer(by.segment, kind)) {
        if (const auto nearer = spot_in_the_open(away_for_one_that_hides); nearer && !kept_out(nearer->first)) {
            spot = nearer->first;
        }
    }
    const auto about = made_about();
    if ((kind.flags & MonsterRecord::Bystander) != 0 && about.bystanders > rules::Encounters::most_bystanders) {
        return;
    }
    const float width = static_cast<float>(kind.radius) > least_cell
                            ? static_cast<float>(kind.radius) + beside_a_wide_monster
                            : least_cell;
    const auto members = party();
    auto plan = by.rules.plan(by.segment, members, kind, !at_random, std::clamp(wanted.count, 0, cell_count), random_);
    const int cells = wanted.cells < 1 || wanted.cells > cell_count ? cell_count : wanted.cells;
    const float back = towards - half_a_turn;
    const float heading = back - heading_units_per_turn * std::floor(back / heading_units_per_turn);
    const std::uint32_t kept_flags =
        wanted.flags & ~(at_random ? level::HidesUntilWoken | level::HidesIndoors : level::HidesUntilWoken);
    const std::uint32_t flags = kept_flags | level::Hides;
    // The place of a cell of the square around the spot, by its place in the order. Nothing when no creature can be
    // put there.
    const auto place_of = [&](int tried) -> std::optional<Vec3> {
        const int cell = by.places->cell_order[static_cast<std::size_t>(tried)];
        Vec3 place{spot.x + static_cast<float>(cell % cells_per_side) * width - 2.0F * width, spot.y,
                   spot.z + static_cast<float>(cell / cells_per_side) * width - 2.0F * width};
        if (wanted.onto_the_ground) {
            const auto ground = on_the_ground({place.x, place.y + lift, place.z});
            if (!ground) {
                return std::nullopt;
            }
            place = *ground;
        }
        return is_free(place, room_of_a_creature) && in_water(place) == wet ? std::optional(place) : std::nullopt;
    };
    const float tall = body_of(MonsterRecord{}).height;
    int tried = 0;
    int made = 0;
    for (int groups = 1;; ++groups) {
        std::optional<Vec3> place;
        while (!(place = place_of(tried))) {
            if (++tried >= cells) {
                return;
            }
        }
        put(monster, *place, heading, flags);
        ++made;
        ++tried;
        const int size = by.rules.group(kind, plan.strength, members.members, random_);
        for (int in_the_group = 1; in_the_group < size; ++tried) {
            if (tried >= cells || made >= plan.limit) {
                return;
            }
            place = place_of(tried);
            if (!place || (!in_the_open && !paths_.sees(*place, tall, spot, tall))) {
                continue;
            }
            if (about.all + made >= rules::Encounters::most_about) {
                return;
            }
            put(monster, *place, heading, flags);
            ++made;
            ++in_the_group;
        }
        if (tried >= cells) {
            return;
        }
        if (plan.strength > 2) {
            plan.strength -= rules::below(random_, 2);
        }
        if (plan.counted ? made >= plan.limit : groups > plan.strength) {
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

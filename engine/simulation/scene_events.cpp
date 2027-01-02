#include "engine/simulation/scene_events.h"

#include "engine/rules/dice.h"
#include "engine/simulation/prop_animation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>
#include <numbers>
#include <string>
#include <utility>

namespace odl::simulation {

using formats::EventScripts;
using formats::SceneBounds;
using formats::SceneObjectId;
using formats::SceneRepeat;
using formats::SceneSpecials;
using formats::SceneSwitches;
using formats::SceneTriggers;
using formats::Vec3;

namespace {

// The maximum number of instructions per update or per use of a prop: triggers can call each other in a circle.
constexpr int max_steps = 4096;

// A level operand of a prop walk: the target is relative to where the prop is.
constexpr std::int32_t relative_to_prop = -2;

// In units of angle.
constexpr float full_turn = 1024.0F;

// The chess puzzle: its segment, and the flags that its triggers, its areas and the scripts of its men share.
namespace chess {
constexpr std::int32_t segment = 45;
constexpr std::int32_t men = static_cast<std::int32_t>(data::ChessPuzzle::men);
constexpr std::int32_t squares = static_cast<std::int32_t>(data::ChessPuzzle::squares_per_man);
// One flag for each man.
constexpr std::int32_t has_moved = 40;
constexpr std::int32_t is_free = 44;
constexpr std::int32_t no_more_moves = 48;
constexpr std::int32_t has_free_man = 49;
// One for each square, row by row: a player stands on it.
constexpr std::int32_t is_taken = 50;
// Has the scripts of the men put them on the board.
constexpr std::int32_t are_men_placed = 67;
} // namespace chess

// Two rules of the shadow ruins that are in no table. Flag 137, which shows a gate, is set once flags 126 and 136 are
// (1.5C `0045c090`, Steam `00472d60`). The areas under the isles, 255 to 266, count a player in any condition
// (1.5C `0045c170`, Steam `00472e50`).
namespace shadow_ruins {
constexpr std::int32_t segment = chess::segment;
constexpr std::int32_t gate_is_shown = 137;
constexpr std::int32_t gate_conditions[] = {126, 136};
constexpr std::size_t first_area_below = 255;
constexpr std::size_t last_area_below = 266;
} // namespace shadow_ruins

// The changes that an event makes to a prop (1.5C `004a7f90`, Steam `004c20d0`).
namespace prop_change {
constexpr std::int32_t show = 1;
constexpr std::int32_t remove_radius = 2;
constexpr std::int32_t lower_transparency = 6;
constexpr std::int32_t raise_transparency = 7;
constexpr std::int32_t set_collisions = 8;
} // namespace prop_change

constexpr std::int32_t action_of(PropAction action) { return static_cast<std::int32_t>(action); }

// The record of that number, counted from 1.
template <typename Record>
Record* record_of(std::vector<Record>& records, std::int32_t number) {
    return number > 0 && static_cast<std::size_t>(number) <= records.size()
               ? &records[static_cast<std::size_t>(number) - 1]
               : nullptr;
}

bool contains(const SceneBounds::Area& area, const Vec3& place) {
    return area.min.x <= place.x && place.x < area.max.x && area.min.y <= place.y && place.y < area.max.y &&
           area.min.z <= place.z && place.z < area.max.z;
}

bool watches(const SceneBounds::Area& area, const SceneEvents::Occupant& occupant) {
    using Watch = SceneBounds::Watch;
    switch (area.watch) {
    case Watch::Player:
    case Watch::PlayerSlot:
    case Watch::WholeParty: return !occupant.creature;
    case Watch::OtherCreature: return occupant.creature.has_value();
    case Watch::NamedCreature: return occupant.creature == area.creature;
    case Watch::Creature:
    case Watch::CreatureUnfiltered: return true;
    }
    return false;
}

// The argument of its trigger that an instruction names in place `i`. Null when it names none.
std::int32_t* argument(SceneTriggers::Trigger& trigger, const EventScripts::Instruction& instruction, std::size_t i) {
    const auto which = i < instruction.arguments.size() ? instruction.arguments[i] : trigger.arguments.size();
    return which < trigger.arguments.size() ? &trigger.arguments[which] : nullptr;
}

// 0 when the instruction names no argument in that place.
std::int32_t operand_of(SceneTriggers::Trigger& trigger, const EventScripts::Instruction& instruction, std::size_t i) {
    const auto* value = argument(trigger, instruction, i);
    return value != nullptr ? *value : 0;
}

bool is_double_door_opcode(std::uint16_t opcode) {
    return opcode == EventScripts::OpenDoors || opcode == EventScripts::ShutDoors;
}

void ask_for_creatures(std::vector<SceneEvents::SpawnRequest>& requests, SceneTriggers::Trigger& trigger,
                       const EventScripts::Instruction& instruction) {
    const auto operand = [&](std::size_t i) { return operand_of(trigger, instruction, i); };
    const Vec3 position{static_cast<float>(operand(1)), static_cast<float>(operand(2)),
                        static_cast<float>(operand(3))};
    requests.push_back({operand(0), operand(4), position, static_cast<std::uint32_t>(operand(5)), operand(6),
                        operand(7), operand(8) == 0});
}

// Opcode 104 (1.5C `00463310`). Its operands: 1 to turn the random encounters of the segment on, 0 off; a table; the
// level that gets the table, counted from 1. -1 leaves the encounters, or the tables, as they are, and as a level it
// stands for every record of the segment.
void change_encounters(std::optional<bool>& on, std::vector<data::GivenEncounterTable>& given,
                       SceneTriggers::Trigger& trigger, const EventScripts::Instruction& instruction) {
    constexpr std::int32_t unchanged = -1;
    constexpr std::int32_t every_record = -1;
    const auto operand = [&](std::size_t i) { return operand_of(trigger, instruction, i); };
    if (operand(0) != unchanged) {
        on = operand(0) != 0;
    }
    const auto table = operand(1);
    const auto level = operand(2);
    // No record has a level below 1.
    if (table == unchanged || (level != every_record && (level < 1 || level > 255))) {
        return;
    }
    const data::GivenEncounterTable to{
        level == every_record ? std::nullopt : std::optional(static_cast<std::uint8_t>(level)),
        static_cast<std::uint8_t>(std::clamp(table, 0, 255))};
    std::erase_if(given, [&](const data::GivenEncounterTable& was) { return !to.level || was.level == to.level; });
    given.push_back(to);
}

// Removes the entries of `all` whose object is on `level`, and returns them.
template <typename Entry, typename Object>
std::vector<Entry> on_level(std::vector<Entry>& all, std::uint32_t level, Object object) {
    const auto first = std::stable_partition(all.begin(), all.end(), [&](const Entry& entry) {
        return std::invoke(object, entry).level() != level;
    });
    std::vector<Entry> taken(std::make_move_iterator(first), std::make_move_iterator(all.end()));
    all.erase(first, all.end());
    return taken;
}

// The same for what an event spawns or launches, whose `level` is a number of the scene tables.
template <typename Request>
std::vector<Request> take_level_requests(std::vector<Request>& all, std::uint32_t level) {
    return on_level(all, level, [](const Request& request) {
        return SceneObjectId{static_cast<std::uint32_t>(std::max(request.level, 0)) * SceneObjectId::ids_per_level};
    });
}

} // namespace

SceneEvents::SceneEvents(std::int32_t segment, SceneTables tables, const EventScripts& scripts, WorldFlags& flags,
                         const data::SegmentState* state)
    : segment_(segment), initial_playback_(tables), tables_(std::move(tables)), scripts_(&scripts), flags_(&flags),
      last_seen_(tables_.triggers.triggers.size()), was_inside_(tables_.bounds.areas.size()),
      rolls_(tables_.traps.traps.size()) {
    if (state != nullptr) {
        resume(*state);
        return;
    }
    for (const auto& candidate : tables_.switches.switches) {
        if (candidate.on && candidate.target >= 0) {
            set_flag(candidate.target, 1);
        }
    }
}

data::SegmentState SceneEvents::state() const {
    data::SegmentState state;
    const auto number_of = [](std::size_t index) { return static_cast<std::int32_t>(index) + 1; };
    const auto& triggers = tables_.triggers.triggers;
    for (std::size_t i = 0; i < triggers.size(); ++i) {
        const auto& now = triggers[i];
        const auto& made = initial_playback_.triggers.triggers[i];
        const bool same = now.arguments == made.arguments;
        if (now.active != made.active || last_seen_[i] != 0 || !same) {
            state.triggers.push_back({number_of(i), now.active, last_seen_[i], {}});
            if (!same) {
                state.triggers.back().arguments.assign(now.arguments.begin(), now.arguments.end());
            }
        }
    }
    for (std::size_t i = 0; i < tables_.bounds.areas.size(); ++i) {
        const bool active = tables_.bounds.areas[i].active;
        if (active != initial_playback_.bounds.areas[i].active || was_inside_[i]) {
            state.areas.push_back({number_of(i), active, was_inside_[i]});
        }
    }
    for (std::size_t i = 0; i < tables_.switches.switches.size(); ++i) {
        const auto& now = tables_.switches.switches[i];
        const auto& made = initial_playback_.switches.switches[i];
        if (now.on != made.on || now.enabled != made.enabled || now.unlocked) {
            state.switches.push_back({number_of(i), now.on, now.enabled, now.unlocked});
        }
    }
    for (std::size_t i = 0; i < tables_.specials.specials.size(); ++i) {
        if (tables_.specials.specials[i].active != initial_playback_.specials.specials[i].active) {
            state.specials.push_back(number_of(i));
        }
    }
    for (std::size_t i = 0; i < tables_.traps.traps.size(); ++i) {
        if (tables_.traps.traps[i].armed != initial_playback_.traps.traps[i].armed) {
            state.traps.push_back(i);
        }
        if (const auto& rolled = rolls_[i]; rolled && tables_.traps.traps[i].armed) {
            state.rolled_traps.push_back({i, rolled->effect, rolled->jammed, rolled->times_sprung});
        }
    }
    for (const auto& [id, prop] : props_) {
        if (prop.now != data::SegmentState::Prop{SceneObjectId{id}}) {
            state.props.push_back(prop.now);
        }
    }
    state.waiting = waiting_;
    state.woken = outcome_.woken;
    state.vulnerabilities = outcome_.vulnerabilities;
    state.attached = outcome_.attached;
    state.encounters_on = encounters_on_;
    state.encounter_tables = encounter_tables_;
    state.spawners = spawners_;
    state.beams = beams_;
    state.stops_healing = stops_healing_;
    state.placed_items = placed_items_;
    state.chessmen = chessmen_;
    return state;
}

// Skips records that the tables do not have: the saved game may come from different tables.
void SceneEvents::resume(const data::SegmentState& state) {
    for (const auto& was : state.triggers) {
        if (auto* trigger = record_of(tables_.triggers.triggers, was.number)) {
            trigger->active = was.active;
            last_seen_[static_cast<std::size_t>(was.number) - 1] = was.last_seen;
            if (was.arguments.size() == trigger->arguments.size()) {
                std::ranges::copy(was.arguments, trigger->arguments.begin());
            }
        }
    }
    for (const auto& was : state.areas) {
        if (auto* area = record_of(tables_.bounds.areas, was.number)) {
            area->active = was.active;
            was_inside_[static_cast<std::size_t>(was.number) - 1] = was.inside;
        }
    }
    for (const auto& was : state.switches) {
        if (auto* one = record_of(tables_.switches.switches, was.number)) {
            if (one->on != was.on) {
                show_switch(*one, was.on, true);
            }
            one->on = was.on;
            one->enabled = was.enabled;
            one->unlocked = was.unlocked;
        }
    }
    for (const auto number : state.specials) {
        if (auto* special = record_of(tables_.specials.specials, number)) {
            special->active = false;
        }
    }
    for (const auto index : state.traps) {
        if (index < tables_.traps.traps.size()) {
            tables_.traps.traps[index].armed = false;
            outcome_.opened.push_back(tables_.traps.traps[index].object);
        }
    }
    for (const auto& was : state.rolled_traps) {
        if (was.trap >= rolls_.size() || was.effect < 0 || was.effect >= formats::SceneTraps::effect_count) {
            continue;
        }
        const auto& trap = tables_.traps.traps[was.trap];
        if (trap.armed && (trap.effects >> was.effect & 1U) != 0) {
            rolls_[was.trap] = Roll{was.effect, was.jammed, std::max(was.times_sprung, 0)};
        }
    }
    for (const auto& was : state.props) {
        props_[was.prop.value].now = was;
        if (was.shown) {
            outcome_.shown.push_back({was.prop, *was.shown});
        }
        if (was.on) {
            outcome_.switched.push_back({was.prop, *was.on, true});
        }
        if (was.offset != Vec3{} || was.in_place_of != SceneObjectId{} || was.circle) {
            outcome_.walked.push_back(was.prop);
        }
        if (was.is_passable || was.transparency) {
            outcome_.changed.push_back(was.prop);
        }
    }
    std::ranges::copy_if(state.waiting, std::back_inserter(waiting_), [&](const Waiting& waiting) {
        const auto& triggers = tables_.triggers.triggers;
        const auto* event = waiting.trigger < triggers.size() ? scripts_->find(triggers[waiting.trigger].event) : nullptr;
        return event != nullptr && waiting.at < event->instructions.size() && (waiting.door || !waiting.awaited_flag);
    });
    outcome_.woken = state.woken;
    outcome_.vulnerabilities = state.vulnerabilities;
    outcome_.attached = state.attached;
    encounters_on_ = state.encounters_on;
    encounter_tables_ = state.encounter_tables;
    spawners_ = state.spawners;
    beams_ = state.beams;
    stops_healing_ = state.stops_healing;
    placed_items_ = state.placed_items;
    chessmen_ = state.chessmen;
}

void SceneEvents::begin(data::Character* character) {
    character_ = character;
    steps_left_ = max_steps;
}

void SceneEvents::update(float seconds, std::int32_t level, std::span<const Occupant> occupants,
                         const std::function<bool(SceneObjectId)>& gone, data::Character* character,
                         const std::optional<Vec3>& dead_player) {
    begin(character);
    seconds_ = seconds;
    level_ = level;
    const auto found = std::ranges::find_if(occupants, [](const Occupant& occupant) { return !occupant.creature; });
    player_ = found != occupants.end() ? std::optional(*found) : std::nullopt;
    walk_props(seconds);
    fade_props(seconds);
    pass_time(seconds);
    test_areas(occupants, dead_player);
    test_specials(gone);
    follow_flags();
}

bool SceneEvents::inside(const SceneBounds::Area& area, const Occupant& occupant) const {
    return area.level == level_ && watches(area, occupant) && contains(area, occupant.position);
}

bool SceneEvents::is_occupied(std::int32_t area, std::span<const Occupant> occupants) const {
    const auto& areas = tables_.bounds.areas;
    if (area < 1 || static_cast<std::size_t>(area) > areas.size()) {
        return false;
    }
    const auto& box = areas[static_cast<std::size_t>(area) - 1];
    return box.level == level_ && std::ranges::any_of(occupants, [&](const Occupant& occupant) {
        return contains(box, occupant.position);
    });
}

void SceneEvents::test_areas(std::span<const Occupant> everybody, const std::optional<Vec3>& dead_player) {
    std::vector<Occupant> with_dead_player;
    if (dead_player && segment_ == shadow_ruins::segment) {
        with_dead_player.assign(everybody.begin(), everybody.end());
        with_dead_player.push_back({*dead_player, std::nullopt});
    }
    for (std::size_t i = 0; i < tables_.bounds.areas.size(); ++i) {
        auto& area = tables_.bounds.areas[i];
        if (!area.active) {
            continue;
        }
        const bool counts_dead_player = !with_dead_player.empty() && area.watch == SceneBounds::Watch::Player &&
                                        i + 1 >= shadow_ruins::first_area_below &&
                                        i + 1 <= shadow_ruins::last_area_below;
        const auto occupants = counts_dead_player ? std::span<const Occupant>(with_dead_player) : everybody;
        const auto is_inside = [&](const Occupant& occupant) { return inside(area, occupant); };
        if (area.trigger <= 0) {
            const bool occupied = std::ranges::any_of(occupants, is_inside);
            set_flag(area.state, occupied ? 1 : 0);
            area.active = !occupied || area.repeat == SceneRepeat::Always;
            continue;
        }
        auto* trigger = record_of(tables_.triggers.triggers, area.trigger);
        const bool was_inside = was_inside_[i];
        was_inside_[i] = false;
        for (const auto& occupant : occupants) {
            if (trigger == nullptr || !trigger->active || !is_inside(occupant)) {
                continue;
            }
            if (!occupant.creature && trigger->condition == SceneTriggers::Condition::Rising) {
                was_inside_[i] = true;
                if (was_inside) {
                    continue;
                }
            }
            fire(*trigger, occupant);
            area.active = area.active && area.repeat == SceneRepeat::Always;
        }
    }
}

void SceneEvents::test_specials(const std::function<bool(SceneObjectId)>& gone) {
    for (auto& special : tables_.specials.specials) {
        if (!special.active || special.kind != SceneSpecials::Kind::CreaturesGone) {
            continue;
        }
        const bool holds = std::ranges::all_of(special.values, [&](std::uint32_t id) {
            return static_cast<std::int32_t>(id) <= 0 || gone(SceneObjectId{id});
        });
        if (special.trigger <= 0) {
            set_flag(special.state, holds ? 1 : 0);
        } else if (auto* trigger = record_of(tables_.triggers.triggers, special.trigger);
                   holds && trigger != nullptr && trigger->active) {
            fire(*trigger, std::nullopt);
        }
        special.active = !holds || !special.once;
    }
}

void SceneEvents::follow_flags() {
    using Condition = SceneTriggers::Condition;
    if (segment_ == shadow_ruins::segment && flag(shadow_ruins::gate_is_shown) == 0 &&
        std::ranges::all_of(shadow_ruins::gate_conditions, [&](std::int32_t each) { return flag(each) != 0; })) {
        set_flag(shadow_ruins::gate_is_shown, 1);
    }
    for (std::size_t i = 0; i < tables_.triggers.triggers.size(); ++i) {
        auto& trigger = tables_.triggers.triggers[i];
        const auto now = flag(trigger.state);
        if (!trigger.active || now == last_seen_[i]) {
            continue;
        }
        last_seen_[i] = now;
        if (trigger.condition == Condition::Always || (trigger.condition == Condition::Rising) == (now != 0)) {
            fire(trigger, std::nullopt);
        }
    }
}

void SceneEvents::pass_time(float seconds) {
    for (auto& waiting : waiting_) {
        waiting.seconds_left -= waiting.door ? 0.0F : seconds;
    }
    const auto is_due = [&](const Waiting& waiting) {
        return waiting.awaited_flag ? flag(*waiting.awaited_flag) == 0 : !waiting.door && waiting.seconds_left <= 0.0F;
    };
    std::vector<Waiting> due;
    std::ranges::copy_if(waiting_, std::back_inserter(due), is_due);
    std::erase_if(waiting_, is_due);
    for (const auto& waited : due) {
        if (waited.awaited_flag) {
            outcome_.stopped.push_back(*waited.door);
        }
        run(tables_.triggers.triggers[waited.trigger], waited.actor, waited.at + 1);
    }
}

void SceneEvents::walk_props(float seconds) {
    // A walk ends when less than this distance is left.
    constexpr float near_enough = 1.0F;
    for (auto& [id, known] : props_) {
        auto& prop = known.now;
        if (auto& circle = prop.circle) {
            circle->angle = std::fmod(circle->angle + circle->speed * seconds, full_turn);
            has_moved(prop.prop);
            continue;
        }
        if (prop.speed <= 0.0F) {
            continue;
        }
        const auto left = prop.target_offset - prop.offset;
        const float step = prop.speed * seconds;
        if (length(left) - step < near_enough) {
            prop.offset = prop.target_offset;
            prop.speed = 0.0F;
        } else {
            prop.offset = prop.offset + left * (step / length(left));
        }
        has_moved(prop.prop);
    }
}

void SceneEvents::has_moved(SceneObjectId prop) {
    if (std::ranges::find(outcome_.walked, prop) == outcome_.walked.end()) {
        outcome_.walked.push_back(prop);
    }
}

// 1.5C `0045e500`, Steam `0046d730`.
void SceneEvents::fade_props(float seconds) {
    constexpr float units_per_second = 64.0F;
    for (auto& [id, known] : props_) {
        auto& prop = known.now;
        if (!prop.fade_target) {
            continue;
        }
        const float target = *prop.fade_target;
        const float from = prop.transparency.value_or(known.made_transparency);
        const float step = units_per_second * seconds;
        prop.transparency = target < from ? std::max(from - step, target) : std::min(from + step, target);
        if (*prop.transparency == target) {
            prop.fade_target.reset();
        }
        has_changed(prop.prop);
    }
}

void SceneEvents::has_changed(SceneObjectId prop) {
    if (std::ranges::find(outcome_.changed, prop) == outcome_.changed.end()) {
        outcome_.changed.push_back(prop);
    }
}

void SceneEvents::change_prop(SceneObjectId id, std::int32_t change, std::int32_t value) {
    auto& prop = prop_with(id);
    switch (change) {
    case prop_change::show:
        prop.now.shown = value != 0;
        outcome_.shown.push_back({id, value != 0});
        break;
    case prop_change::remove_radius:
        prop.now.is_passable = true;
        has_changed(id);
        break;
    case prop_change::set_collisions:
        // shortcut: the radius that change 2 takes away and the flag of change 8 are one mark here, so a value other
        // than 0 also puts back in the way a prop that change 2 took out of it; keep the two apart once a trigger
        // sends both changes to one prop.
        prop.now.is_passable = value == 0;
        has_changed(id);
        break;
    case prop_change::lower_transparency:
    case prop_change::raise_transparency: {
        // The game keeps the low byte of the value. A fade that would go the other way does nothing.
        const auto target = static_cast<float>(static_cast<std::uint8_t>(value));
        const float from = prop.now.transparency.value_or(prop.made_transparency);
        if (change == prop_change::lower_transparency ? target < from : target > from) {
            prop.now.fade_target = target;
        }
        break;
    }
    default: break;
    }
}

void SceneEvents::set_made_transparency(SceneObjectId prop, float transparency) {
    prop_with(prop).made_transparency = transparency;
}

float SceneEvents::transparency(SceneObjectId prop) const {
    const auto found = props_.find(prop.value);
    return found != props_.end() ? found->second.now.transparency.value_or(found->second.made_transparency) : 0.0F;
}

bool SceneEvents::is_passable(SceneObjectId prop) const {
    const auto found = props_.find(prop.value);
    return found != props_.end() && found->second.now.is_passable;
}

void SceneEvents::place_prop(SceneObjectId prop, const Vec3& position) { prop_with(prop).made_at = position; }

std::optional<Vec3> SceneEvents::place_of(const Prop& prop) const {
    if (prop.now.in_place_of == SceneObjectId{}) {
        return prop.made_at;
    }
    const auto other = props_.find(prop.now.in_place_of.value);
    return other != props_.end() ? other->second.made_at : std::nullopt;
}

Vec3 SceneEvents::prop_offset(SceneObjectId prop) const {
    const auto found = props_.find(prop.value);
    if (found == props_.end()) {
        return {};
    }
    const auto position = prop_position(prop);
    return position && found->second.made_at ? *position - *found->second.made_at : found->second.now.offset;
}

std::optional<Vec3> SceneEvents::prop_position(SceneObjectId prop) const {
    if (const auto* circle = circle_of(prop)) {
        const float angle = circle->angle * (2.0F * std::numbers::pi_v<float> / full_turn);
        return circle->centre + Vec3{std::sin(angle), 0.0F, std::cos(angle)} * circle->radius;
    }
    const auto found = props_.find(prop.value);
    const auto place = found != props_.end() ? place_of(found->second) : std::nullopt;
    return place ? std::optional(*place + found->second.now.offset) : std::nullopt;
}

const data::SegmentState::Circle* SceneEvents::circle_of(SceneObjectId prop) const {
    const auto found = props_.find(prop.value);
    return found != props_.end() && found->second.now.circle ? &*found->second.now.circle : nullptr;
}

const data::SegmentState::AddedLight* SceneEvents::light_of(SceneObjectId prop) const {
    const auto found = props_.find(prop.value);
    return found != props_.end() && found->second.now.light ? &*found->second.now.light : nullptr;
}

std::set<std::uint32_t> SceneEvents::moving_objects() const {
    std::set<std::uint32_t> objects;
    for (auto trigger : tables_.triggers.triggers) {
        const auto* event = scripts_->find(trigger.event);
        for (std::size_t i = 0; event != nullptr && i < event->instructions.size(); ++i) {
            const auto& instruction = event->instructions[i];
            const auto opcode = instruction.opcode;
            const std::size_t named = opcode == EventScripts::SwapProps ? 2
                                      : opcode == EventScripts::WalkProp || opcode == EventScripts::CircleProp ? 1
                                                                                                               : 0;
            for (std::size_t each = 0; each < named; ++each) {
                objects.insert(object_of(operand_of(trigger, instruction, each)).value);
            }
            const auto change = opcode == EventScripts::ChangeProp ? operand_of(trigger, instruction, 1) : 0;
            if (change == prop_change::remove_radius || change == prop_change::set_collisions) {
                objects.insert(object_of(operand_of(trigger, instruction, 0)).value);
            }
        }
    }
    return objects;
}

void SceneEvents::door_arrived(SceneObjectId door, bool open, bool is_at_end, data::Character* character) {
    const auto found = std::ranges::find(waiting_, std::optional(door), &Waiting::door);
    if (found == waiting_.end()) {
        return;
    }
    const auto waited = *found;
    waiting_.erase(found);
    auto& trigger = tables_.triggers.triggers[waited.trigger];
    const auto& instruction = scripts_->find(trigger.event)->instructions[waited.at];
    const auto* waypoint = argument(trigger, instruction, is_double_door_opcode(instruction.opcode) ? 3 : 2);
    if (is_at_end && waypoint != nullptr && *waypoint > 0) {
        outcome_.waypoints.push_back({door, static_cast<std::uint16_t>(*waypoint), !open});
    }
    if (auto* direction = instruction.opcode == EventScripts::MoveDoor ? argument(trigger, instruction, 5) : nullptr) {
        // A door that has reached an end moves the other way next time.
        *direction = open == is_at_end ? 1 : 0;
    }
    begin(character);
    run(trigger, waited.actor, waited.at + 1);
}

SceneEvents::Outcome SceneEvents::take_outcome(std::uint32_t level) {
    auto launched = std::exchange(outcome_.launched, {});
    auto blasts = std::exchange(outcome_.blasts, {});
    auto sounds = std::exchange(outcome_.sounds, {});
    std::erase_if(sounds, [&](const Sound& sound) { return sound.prop && sound.prop->level() != level; });
    std::optional<Chessmen> chess_reset;
    if (outcome_.chess_reset && outcome_.chess_reset->front().level() == level) {
        chess_reset = std::exchange(outcome_.chess_reset, std::nullopt);
    }
    return {on_level(outcome_.woken, level, std::identity{}),
            on_level(outcome_.vulnerabilities, level, &Vulnerability::creature),
            on_level(outcome_.switched, level, &SwitchedProp::prop),
            on_level(outcome_.opened, level, std::identity{}),
            on_level(outcome_.treasures, level, &Treasure::prop),
            on_level(outcome_.sprung, level, &Sprung::prop),
            on_level(outcome_.ambushes, level, &Ambush::prop),
            on_level(outcome_.doors, level, &SentDoor::door),
            on_level(outcome_.stopped, level, std::identity{}),
            on_level(outcome_.waypoints, level, &DoorWaypoint::door),
            on_level(outcome_.teleports, level, [](const Teleport& teleport) { return *teleport.creature; }),
            on_level(outcome_.shown, level, &ShownProp::prop),
            on_level(outcome_.walked, level, std::identity{}),
            on_level(outcome_.changed, level, std::identity{}),
            take_level_requests(outcome_.spawn_requests, level),
            take_level_requests(outcome_.new_creatures, level),
            on_level(outcome_.attached, level, &AttachedItem::prop),
            take_level_requests(launched, level),
            take_level_requests(blasts, level),
            on_level(outcome_.chess_moves, level, &ChessMove::creature),
            chess_reset,
            std::move(sounds)};
}

void SceneEvents::roll(std::size_t trap) {
    const auto& record = tables_.traps.traps[trap];
    std::array<int, formats::SceneTraps::effect_count> effects{};
    int count = 0;
    for (int effect = 0; effect < formats::SceneTraps::effect_count; ++effect) {
        if ((record.effects >> effect & 1U) != 0) {
            effects[static_cast<std::size_t>(count++)] = effect;
        }
    }
    if (rules::below(random_, 100) >= record.harmless_chance && count > 0) {
        rolls_[trap] = Roll{effects[static_cast<std::size_t>(rules::below(random_, count))]};
    } else if (rules::below(random_, 100) < record.ambush_chance && record.ambush_monster > 0) {
        constexpr std::uint8_t raised = 0x01;
        outcome_.ambushes.push_back(
            {record.object, static_cast<std::uint16_t>(record.ambush_monster), (record.flags & raised) != 0});
    }
}

void SceneEvents::resolve_trap(formats::SceneTraps::Trap& trap) {
    trap.armed = false;
    if (trap.state > 0) {
        set_flag(trap.state, 1);
    }
    outcome_.opened.push_back(trap.object);
    outcome_.treasures.push_back(
        {trap.object, static_cast<std::size_t>(std::max<int>(trap.treasure, 0)), trap.level});
}

std::vector<SceneSwitches::Switch>::iterator SceneEvents::switch_on(SceneObjectId prop) {
    return std::ranges::find_if(tables_.switches.switches, [&](const auto& candidate) {
        return !candidate.level_part && candidate.object == prop;
    });
}

// 1.5C `00454d50`, Steam `00474740`.
bool SceneEvents::operate_switch(SceneObjectId prop, bool forced) {
    const auto found = switch_on(prop);
    if (found == tables_.switches.switches.end()) {
        return false;
    }
    const auto has = [&](SceneSwitches::Flag flag) { return (found->flags & flag) != 0; };
    const bool is_locked = found->key > 0 && !found->unlocked;
    const bool asks_for_key = is_locked && (!found->on || has(SceneSwitches::LockedBothWays)) &&
                              !(forced && has(SceneSwitches::LockStandsIn));
    if (!found->enabled) {
        return true;
    }
    if (asks_for_key && character_ != nullptr) {
        const auto kind = has_matching_key(*found) ? Notice::Kind::KeyUsed : Notice::Kind::KeyMissing;
        notices_.push_back({.kind = kind, .item = {.item = found->key}});
    }
    if (asks_for_key && !has_matching_key(*found)) {
        return true;
    }
    turn(static_cast<std::int32_t>(found - tables_.switches.switches.begin()) + 1, !found->on, false);
    if (is_locked) {
        const bool uses_up = asks_for_key && has(SceneSwitches::ConsumesKey);
        if (uses_up) {
            character_->take(found->key);
        }
        if (found->on) {
            if (uses_up && has(SceneSwitches::HoldsKey)) {
                outcome_.attached.push_back({prop, found->key, true});
            }
            found->unlocked = has(SceneSwitches::StaysUnlocked) &&
                              (has(SceneSwitches::ConsumesKey) || (forced && has(SceneSwitches::LockStandsIn)));
        } else if (has(SceneSwitches::GivesKeyBack) && !forced && character_ != nullptr) {
            character_->give(found->key);
            notices_.push_back({.kind = Notice::Kind::Item, .item = {.item = found->key}});
        }
    }
    if (auto* trigger = record_of(tables_.triggers.triggers, -std::int32_t{found->target})) {
        run(*trigger, Occupant{});
    }
    return true;
}

bool SceneEvents::operate(SceneObjectId prop, data::Character* character) {
    if (!usable(prop).value_or(true)) {
        return false;
    }
    begin(character);
    const auto trap = std::ranges::find(tables_.traps.traps, prop, &formats::SceneTraps::Trap::object);
    const bool armed = trap != tables_.traps.traps.end() && trap->armed;
    const auto behind = switch_on(prop);
    const bool has_key = behind != tables_.switches.switches.end() && has_matching_key(*behind);
    if (armed) {
        const auto index = static_cast<std::size_t>(trap - tables_.traps.traps.begin());
        if (!rolls_[index]) {
            roll(index);
        }
        const auto& rolled = rolls_[index];
        if (rolled && !has_key) {
            attempt_ = Attempt{prop, rolled->effect, trap->level, rolled->jammed};
            return true;
        }
        resolve_trap(*trap);
    }
    return operate_switch(prop, armed && !has_key) || armed;
}

bool SceneEvents::conclude(SceneObjectId prop, rules::LockAttempt::Outcome outcome, bool steam_version,
                           data::Character* character) {
    using Result = rules::LockAttempt::Outcome;
    begin(character);
    const auto trap = std::ranges::find(tables_.traps.traps, prop, &formats::SceneTraps::Trap::object);
    if (trap == tables_.traps.traps.end() || !trap->armed) {
        return false;
    }
    auto& rolled = rolls_[static_cast<std::size_t>(trap - tables_.traps.traps.begin())];
    if (!rolled) {
        return false;
    }
    bool done = outcome == Result::Solved || outcome == Result::Bashed;
    if (rolled->effect == 0) {
        rolled->jammed = rolled->jammed || outcome == Result::Failed;
    } else {
        // Steam's Bash opens a trap without setting it off, and a Bash that fails wears a trap out as a failure does.
        const bool wears = outcome == Result::Failed || (steam_version && outcome == Result::BashFailed);
        if (wears || outcome == Result::BashFailed || (!steam_version && outcome == Result::Bashed)) {
            outcome_.sprung.push_back({prop, rolled->effect, trap->level});
        }
        if (wears && trap->has_wear) {
            done = rolled->times_sprung > 2 * trap->level;
            rolled->times_sprung += done ? 0 : 1;
        }
    }
    if (done) {
        resolve_trap(*trap);
        operate_switch(prop, true);
    }
    return true;
}

bool SceneEvents::can_operate(SceneObjectId prop) const {
    return std::ranges::any_of(tables_.traps.traps,
                               [&](const auto& trap) { return trap.armed && trap.object == prop; }) ||
           std::ranges::any_of(tables_.switches.switches, [&](const auto& candidate) {
               return !candidate.level_part && candidate.object == prop;
           });
}

std::optional<bool> SceneEvents::usable(SceneObjectId prop) const {
    const auto found = props_.find(prop.value);
    return found != props_.end() ? found->second.now.usable : std::nullopt;
}

bool SceneEvents::has_turned_on(SceneObjectId prop, bool is_container) const {
    if (const auto found = props_.find(prop.value); found != props_.end() && found->second.now.on) {
        return *found->second.now.on;
    }
    const auto& traps = tables_.traps.traps;
    for (std::size_t i = 0; is_container && i < traps.size(); ++i) {
        if (traps[i].object == prop && !traps[i].armed && initial_playback_.traps.traps[i].armed) {
            return true;
        }
    }
    return std::ranges::any_of(tables_.switches.switches, [&](const auto& one) {
        return !one.level_part && (one.flags & formats::SceneSwitches::Switch::turns_prop) != 0 &&
               one.object == prop && one.on;
    });
}

void SceneEvents::turn(std::int32_t number, bool on, bool at_rest) {
    if (const auto* first = record_of(tables_.switches.switches, number); first != nullptr && first->target >= 0) {
        set_flag(first->target, on ? 1 : 0);
    }
    auto next = number;
    for (std::size_t turned = 0; turned < tables_.switches.switches.size(); ++turned) {
        auto* one = record_of(tables_.switches.switches, next);
        if (one == nullptr) {
            return;
        }
        if (one->on != on) {
            one->on = on;
            one->enabled = one->enabled && !one->once;
            show_switch(*one, on, at_rest);
            // shortcut: a door that is a switch is silent; play its sound at the door once a table of the game or of
            // a mod gives one.
            if (!one->level_part) {
                outcome_.sounds.push_back({one->sound, one->object});
            }
            if (!on && !one->level_part && one->key > 0 && (one->flags & SceneSwitches::HoldsKey) != 0) {
                outcome_.attached.push_back({one->object});
            }
        }
        next = static_cast<std::int32_t>(one->next);
        if (next == number) {
            return;
        }
    }
}

void SceneEvents::show_switch(const formats::SceneSwitches::Switch& one, bool on, bool at_rest) {
    if (!one.level_part && (one.flags & formats::SceneSwitches::Switch::turns_prop) != 0) {
        outcome_.switched.push_back({one.object, on, at_rest});
    }
}

void SceneEvents::turn_by_event(std::int32_t number, bool on) {
    turn(number, on, true);
    const auto* one = record_of(tables_.switches.switches, number);
    if (one == nullptr || one->target < 0) {
        return;
    }
    for (std::size_t i = 0; i < last_seen_.size(); ++i) {
        if (const auto& trigger = tables_.triggers.triggers[i]; trigger.active && trigger.state == one->target) {
            last_seen_[i] = on ? 0 : 1;
        }
    }
}

void SceneEvents::fire(Trigger& trigger, const Actor& actor) {
    run(trigger, actor);
    has_fired(trigger);
}

void SceneEvents::has_fired(Trigger& trigger) {
    trigger.active = trigger.active && trigger.repeat == SceneRepeat::Always;
}

std::vector<SceneEvents::SentDoor> SceneEvents::take_doors_under_way(std::uint32_t level) {
    on_level(outcome_.doors, level, &SentDoor::door);
    std::vector<SentDoor> doors;
    for (const auto& waiting : waiting_) {
        if (waiting.door && waiting.door->level() == level) {
            auto& trigger = tables_.triggers.triggers[waiting.trigger];
            doors.push_back(order_of(trigger, scripts_->find(trigger.event)->instructions[waiting.at]));
        }
    }
    return doors;
}

SceneEvents::SentDoor SceneEvents::order_of(Trigger& trigger, const EventScripts::Instruction& instruction) {
    const auto operand = [&](std::size_t i) { return operand_of(trigger, instruction, i); };
    const auto opcode = instruction.opcode;
    const bool two = is_double_door_opcode(opcode);
    const SceneObjectId door{static_cast<std::uint32_t>(operand(0))};
    SentDoor sent{door, std::nullopt, opcode == EventScripts::OpenDoor || opcode == EventScripts::OpenDoors,
                  static_cast<float>(operand(two ? 2 : 1)), std::nullopt};
    sent.sounds = operand(two || opcode == EventScripts::RotateDoor ? 4 : opcode == EventScripts::MoveDoor ? 6 : 3);
    if (two) {
        // The game looks for the second door in the level of the first.
        const SceneObjectId second{static_cast<std::uint32_t>(operand(1))};
        sent.with = SceneObjectId{door.level() * SceneObjectId::ids_per_level + second.record()};
    }
    if (opcode == EventScripts::MoveDoor) {
        const auto limit = static_cast<float>(operand(3));
        sent.open = operand(5) == 0;
        // The game adds the speed once per frame until it reaches the limit, so the door moves a whole number of such
        // steps. A speed is the distance per 35 ms frame.
        sent.max_distance = sent.speed > 0.0F ? std::ceil(limit / sent.speed) * sent.speed : limit;
    }
    if (opcode == EventScripts::RotateDoor) {
        sent.open = operand(3) == 0;
        sent.loops = true;
    }
    return sent;
}

bool SceneEvents::send_door(Trigger& trigger, const EventScripts::Instruction& instruction, std::size_t at,
                            const Actor& actor) {
    const auto sent = order_of(trigger, instruction);
    std::erase_if(waiting_, [&](const Waiting& waiting) { return waiting.door == sent.door; });
    std::optional<std::int32_t> awaited_flag;
    if (sent.loops) {
        const auto* flag_operand = argument(trigger, instruction, 2);
        awaited_flag = flag_operand != nullptr ? *flag_operand : 0;
        if (flag(*awaited_flag) == 0) {
            outcome_.stopped.push_back(sent.door);
            return false;
        }
    }
    waiting_.push_back({static_cast<std::size_t>(&trigger - tables_.triggers.triggers.data()), at, actor, 0.0F,
                        sent.door, awaited_flag});
    outcome_.doors.push_back(sent);
    return true;
}

data::Character* SceneEvents::character_of(const Actor& actor) const {
    return actor && !actor->creature ? character_ : nullptr;
}

std::int8_t* SceneEvents::quest_of(const Actor& actor, std::int32_t number) const {
    auto* character = character_of(actor);
    return character != nullptr && data::Character::is_valid_quest(number)
               ? &character->quests[static_cast<std::size_t>(number)]
               : nullptr;
}

// Opcodes 30, 48, 49, 80 and 99 (1.5C `004575d0`, Steam `0046f3f0`).
bool SceneEvents::has_item(Trigger& trigger, const EventScripts::Instruction& instruction, const Actor& actor) const {
    const auto* character = character_of(actor);
    return character != nullptr && character->carries(operand_of(trigger, instruction, 0));
}

void SceneEvents::take_item(Trigger& trigger, const EventScripts::Instruction& instruction, const Actor& actor) {
    if (!has_item(trigger, instruction, actor)) {
        return;
    }
    // shortcut: the game takes a whole stack; do so once an event takes an item that stacks.
    character_->take(operand_of(trigger, instruction, 0));
    if (instruction.opcode == EventScripts::SwapItem) {
        const auto given = operand_of(trigger, instruction, 1);
        character_->give(given);
        notices_.push_back({.kind = Notice::Kind::Item, .item = {.item = given}});
    }
}

void SceneEvents::attach_item(Trigger& trigger, const EventScripts::Instruction& instruction) {
    const auto prop = operand_of(trigger, instruction, 1);
    if (prop > 0) {
        outcome_.attached.push_back({object_of(prop), operand_of(trigger, instruction, 0)});
    }
}

void SceneEvents::turn_prop(SceneObjectId prop, bool on) {
    prop_with(prop).now.on = on;
    outcome_.switched.push_back({prop, on});
}

// Opcode 65 (1.5C `00458be2`, Steam `00470c27`).
void SceneEvents::swap_props(SceneObjectId first, SceneObjectId second) {
    auto& one = prop_with(first).now;
    auto& other = prop_with(second).now;
    const auto takes = [](data::SegmentState::Prop& prop, const data::SegmentState::Prop& from) {
        const auto place = from.in_place_of == SceneObjectId{} ? from.prop : from.in_place_of;
        prop.in_place_of = place == prop.prop ? SceneObjectId{} : place;
        prop.offset = from.offset;
        prop.target_offset = from.target_offset;
        prop.speed = from.speed;
    };
    const auto was = one;
    takes(one, other);
    takes(other, was);
    has_moved(first);
    has_moved(second);
}

// Opcode 91 (1.5C `00454270` and `00453e30`, Steam `00468e40` and `00468a70`).
void SceneEvents::circle_prop(Trigger& trigger, const EventScripts::Instruction& instruction) {
    const auto number = [&](std::size_t i) { return static_cast<float>(operand_of(trigger, instruction, i)); };
    const auto under_way = std::ranges::count_if(props_, [](const auto& entry) {
        return entry.second.now.circle || entry.second.now.speed > 0.0F;
    });
    auto& prop = prop_with(object_of(operand_of(trigger, instruction, 0)));
    prop.now.circle = {{number(1), number(2), number(3)}, number(6), number(7), number(5),
                       static_cast<std::int32_t>(under_way)};
}

// Opcode 89 (1.5C `00457330`, Steam `0046b6c0`).
void SceneEvents::push_out(Trigger& trigger, const EventScripts::Instruction& instruction, const Actor& actor) {
    const auto operand = [&](std::size_t i) { return operand_of(trigger, instruction, i); };
    const SceneObjectId door{static_cast<std::uint32_t>(operand(0))};
    const auto* area = record_of(tables_.bounds.areas, operand(1));
    const bool moves = std::ranges::find(waiting_, std::optional(door), &Waiting::door) != waiting_.end();
    if (!actor || area == nullptr || !moves) {
        return;
    }
    const auto is_within = [&](float Vec3::* axis) {
        constexpr float edge = 1.0F;
        return area->min.*axis + edge < actor->position.*axis && actor->position.*axis < area->max.*axis - edge;
    };
    const auto axis = operand(3) == 0 ? &Vec3::z : &Vec3::x;
    const float half = (area->max.*axis - area->min.*axis) / 2.0F;
    const float middle_offset = actor->position.*axis - (area->min.*axis + half);
    const float away = std::abs(middle_offset);
    if (!is_within(&Vec3::x) || !is_within(&Vec3::z) || away <= 0.0F) {
        return;
    }
    const float step = static_cast<float>(operand(2)) * (half / away - 0.5F) * seconds_;
    Push push{actor->creature, {}};
    push.by.*axis = std::copysign(std::min(step, half - away), middle_offset);
    pushes_.push_back(push);
}

// Opcodes 38, 78 and 97 (1.5C `00457e7b`, `00459512` and `0045a06c`; Steam `0046fc8e`, `00471511` and `004720f1`).
void SceneEvents::launch(Trigger& trigger, const EventScripts::Instruction& instruction) {
    constexpr float reach = 2048.0F;
    const auto operand = [&](std::size_t i) { return operand_of(trigger, instruction, i); };
    const auto place = [&](std::size_t first) {
        return Vec3{static_cast<float>(operand(first)), static_cast<float>(operand(first + 1)),
                    static_cast<float>(operand(first + 2))};
    };
    if (operand(0) > std::numeric_limits<std::uint8_t>::max()) {
        return;
    }
    Launched launched;
    launched.kind = static_cast<std::uint8_t>(std::max(operand(0), 0));
    launched.sound = operand(1);
    launched.spell = static_cast<std::uint16_t>(std::clamp(operand(2), 0, 0xFFFF));
    if (instruction.opcode == EventScripts::LaunchFromPlace) {
        launched.level = operand(9);
        launched.from = place(3);
        launched.snaps_to_ground = launched.level == SceneBounds::terrain;
        launched.direction = launched.snaps_to_ground ? place(6) : place(6) - launched.from;
    } else if (operand(3) > 0) {
        launched.prop = object_of(operand(3));
        launched.level = static_cast<std::int32_t>(launched.prop->level());
        launched.is_from_bone = instruction.opcode == EventScripts::LaunchFromProp;
        const auto last = static_cast<float>(operand(4));
        const float angle = last * (2.0F * std::numbers::pi_v<float> / full_turn);
        launched.direction =
            launched.is_from_bone ? Vec3{std::sin(angle), 0.0F, std::cos(angle)} * reach : Vec3{0.0F, last, 0.0F};
    } else {
        return;
    }
    if (launched.kind != 0 || launched.sound > 0) {
        outcome_.launched.push_back(launched);
    }
}

// Opcode 90 (1.5C `00459c28`, Steam `00471c52`).
void SceneEvents::add_light(Trigger& trigger, const EventScripts::Instruction& instruction) {
    const auto operand = [&](std::size_t i) { return operand_of(trigger, instruction, i); };
    const auto channel = [&](std::size_t i) { return static_cast<std::uint8_t>(std::clamp(operand(i), 0, 255)); };
    if (operand(0) > 0 && operand(1) > 0) {
        prop_with(object_of(operand(0))).now.light = {static_cast<float>(operand(1)),
                                                      {channel(2), channel(3), channel(4)}};
    }
}

// Opcode 103 (1.5C `0045a438`, Steam `00472526`).
void SceneEvents::join_with_beam(Trigger& trigger, const EventScripts::Instruction& instruction) {
    constexpr std::size_t max_beams = 32;
    constexpr std::int32_t removes_beam = -1;
    const auto operand = [&](std::size_t i) { return operand_of(trigger, instruction, i); };
    if (operand(0) == removes_beam) {
        const auto found = std::ranges::find(beams_, operand(1), &data::SegmentState::Beam::number);
        if (found != beams_.end()) {
            beams_.erase(found);
        }
    } else if (operand(2) > 0 && operand(4) > 0 && beams_.size() < max_beams) {
        beams_.push_back({operand(0), operand(1), object_of(operand(2)), operand(3), object_of(operand(4)), operand(5),
                          static_cast<float>(operand(6))});
    }
}

// Opcode 23 (1.5C `00457816`, Steam `0046f660`).
// shortcut: a change of the maximum hit points, which no trigger asks for, is left out; add it once a player has some
// that do not come from its Vitality.
void SceneEvents::give(Trigger& trigger, const EventScripts::Instruction& instruction, const Actor& actor) {
    enum Gift : std::int32_t { Healing = 0, OfAttribute = 2, OfHeraldry = 3, OfSkill = 4 };
    constexpr std::int32_t first_heraldry = 100;
    auto* character = character_of(actor);
    if (character == nullptr || character->hit_points <= 0 || character->status_effects.stone) {
        return;
    }
    auto gift = operand_of(trigger, instruction, 0);
    auto which = operand_of(trigger, instruction, 1);
    const auto is_below = [&](std::size_t count) { return which >= 0 && static_cast<std::size_t>(which) < count; };
    auto* given = operand_of(trigger, instruction, 2) > 0 ? quest_of(actor, operand_of(trigger, instruction, 2)) : nullptr;
    if (given != nullptr && *given != 0) {
        gift = Healing;
    }
    if (gift == OfHeraldry) {
        which = which == first_heraldry ? 0 : which;
        if (rules::below(random_, 2) == 0) {
            gift = OfAttribute;
            which = data::Honor;
        } else if (is_below(data::Character::heraldry_count) && (character->heraldries >> which & 1U) != 0) {
            gift = Healing;
        }
    }
    if (gift == Healing) {
        heals_player_ = true;
    } else if (gift == OfAttribute) {
        which = is_below(data::attribute_count) ? which : rules::below(random_, data::attribute_count);
        ++character->attributes[static_cast<std::size_t>(which)];
    } else if (gift == OfHeraldry && is_below(data::Character::heraldry_count)) {
        character->add_heraldry(static_cast<std::size_t>(which));
    } else if (gift == OfSkill && is_below(data::CharacterRules::max_skills)) {
        ++character->skills[static_cast<std::uint8_t>(which)];
    }
    if (given != nullptr && *given == 0) {
        *given = 1;
    }
}

// Opcode 109 (1.5C `004a7c90`, Steam `004c1de0`).
void SceneEvents::set_game_status(Trigger& trigger, const EventScripts::Instruction& instruction) {
    enum Status : std::int32_t { StopsHealing = 1, Over = 2, OverWithoutFilm = 3 };
    switch (operand_of(trigger, instruction, 0)) {
    case StopsHealing: stops_healing_ = operand_of(trigger, instruction, 1) != 0; break;
    case Over: game_is_over_ = has_ending_films_ = true; break;
    case OverWithoutFilm: game_is_over_ = true; break;
    default: break;
    }
}

data::SegmentState::PlacedItem* SceneEvents::item_in(std::int32_t slot) {
    const auto found = std::ranges::find(placed_items_, slot, &data::SegmentState::PlacedItem::slot);
    return found != placed_items_.end() ? &*found : nullptr;
}

void SceneEvents::empty_slot(std::int32_t slot) {
    std::erase_if(placed_items_, [&](const data::SegmentState::PlacedItem& item) { return item.slot == slot; });
}

// Opcode 72 (1.5C `004590de`, Steam `004710bf`).
void SceneEvents::place_item(Trigger& trigger, const EventScripts::Instruction& instruction) {
    constexpr std::int32_t slots = 8;
    const auto operand = [&](std::size_t i) { return operand_of(trigger, instruction, i); };
    const auto slot = operand(5);
    if (operand(1) > 0 && slot >= 0 && slot < slots && item_in(slot) == nullptr) {
        placed_items_.push_back({slot,
                                 operand(0),
                                 object_of(operand(1)),
                                 {static_cast<float>(operand(2)), static_cast<float>(operand(3)),
                                  static_cast<float>(operand(4))},
                                 static_cast<float>(operand(6)),
                                 operand(7) == 0});
    }
}

// Opcode 98 (1.5C `0045e0d0` and `0045e060`, Steam `0046d310` and `0046d2a0`).
void SceneEvents::move_chessman(Trigger& trigger, const EventScripts::Instruction& instruction) {
    const auto man = operand_of(trigger, instruction, 1);
    if (segment_ != chess::segment || flag(chess::no_more_moves) != 0 || man < 0 || man >= chess::men) {
        return;
    }
    const auto is_taken = [&](std::int32_t row, std::int32_t square) {
        return row >= 0 && row < chess::men && flag(chess::is_taken + row * chess::squares + square) != 0;
    };
    constexpr std::int32_t last = chess::squares - 1;
    auto& now = chessmen_[static_cast<std::size_t>(man)];
    const auto next = std::clamp(now.square + now.direction, 0, last);
    ChessMove move{object_of(operand_of(trigger, instruction, 0)), man, std::nullopt, is_taken(man, next)};
    set_flag(chess::has_moved + man, 1);
    if (!move.set_free) {
        now.square = next;
        now.direction = next == 0 ? 1 : next == last ? -1 : now.direction;
        move.square = next;
        move.set_free = is_taken(man, next + now.direction) || is_taken(man - 1, next) || is_taken(man + 1, next);
    }
    if (move.set_free) {
        set_flag(chess::is_free + man, 1);
        set_flag(chess::no_more_moves, 1);
        set_flag(chess::has_free_man, 1);
        set_flag(chess::are_men_placed, 0);
    }
    outcome_.chess_moves.push_back(move);
}

// Opcode 100 (1.5C `0045df00`, Steam `0046d130`).
void SceneEvents::reset_chess(Trigger& trigger, const EventScripts::Instruction& instruction) {
    chessmen_ = {};
    if (segment_ != chess::segment) {
        return;
    }
    set_flag(chess::are_men_placed, 1);
    auto& men = outcome_.chess_reset.emplace();
    for (std::int32_t man = 0; man < chess::men; ++man) {
        set_flag(chess::has_moved + man, 0);
        set_flag(chess::is_free + man, 0);
        const auto index = static_cast<std::size_t>(man);
        men[index] = object_of(operand_of(trigger, instruction, index));
    }
}

// Opcodes 106 and 83 (1.5C `004575d0`, Steam `0046f3f0`).
bool SceneEvents::quest_holds(Trigger& trigger, const EventScripts::Instruction& instruction,
                              const Actor& actor) const {
    const auto* value = quest_of(actor, operand_of(trigger, instruction, 0));
    return value != nullptr && *value == operand_of(trigger, instruction, 1);
}

void SceneEvents::set_quest(Trigger& trigger, const EventScripts::Instruction& instruction, const Actor& actor) {
    if (quest_holds(trigger, instruction, actor)) {
        *quest_of(actor, operand_of(trigger, instruction, 0)) =
            static_cast<std::int8_t>(operand_of(trigger, instruction, 2));
    }
}

// Opcodes 58, 96, 101 and 93 (1.5C `004575d0`, Steam `0046f3f0`).
void SceneEvents::match_flags(Trigger& trigger, const EventScripts::Instruction& instruction) {
    std::int32_t number = 0;
    for (std::size_t digit = 0; digit < 4; ++digit) {
        number = number * 10 + flag(operand_of(trigger, instruction, digit));
    }
    if (number == operand_of(trigger, instruction, 4)) {
        set_flag(operand_of(trigger, instruction, 5), operand_of(trigger, instruction, 6));
    }
}

void SceneEvents::check_runes(Trigger& trigger, const EventScripts::Instruction& instruction) {
    const auto count = static_cast<std::size_t>(std::clamp(operand_of(trigger, instruction, 0), 1, 5));
    for (std::size_t rune = 1; rune <= count; ++rune) {
        if (flag(operand_of(trigger, instruction, rune)) != 1) {
            set_flag(operand_of(trigger, instruction, 6), operand_of(trigger, instruction, 7));
            return;
        }
    }
}

void SceneEvents::advance_place(Trigger& trigger, const EventScripts::Instruction& instruction) {
    // The number is in the game's code.
    constexpr std::int32_t puzzle_is_on = 98;
    constexpr std::size_t last = 4;
    const auto flag_of = [&](std::size_t place) { return operand_of(trigger, instruction, place + 1); };
    if (flag(puzzle_is_on) == 0 || flag(flag_of(last)) != 0) {
        return;
    }
    // The triggers of the wrong places give -1.
    const auto place = static_cast<std::size_t>(operand_of(trigger, instruction, 0));
    const bool is_next = place < last && flag(flag_of(place)) == 1;
    if (is_next) {
        set_flag(flag_of(place), 0);
        set_flag(flag_of(place + 1), 1);
        return;
    }
    for (std::size_t each = 0; each <= last; ++each) {
        set_flag(flag_of(each), each == 0 ? 1 : 0);
    }
}

void SceneEvents::set_can_be_hurt(Trigger& trigger, const EventScripts::Instruction& instruction) {
    if (const auto creature = operand_of(trigger, instruction, 0); creature > 0) {
        outcome_.vulnerabilities.push_back({object_of(creature), operand_of(trigger, instruction, 1) == 0});
    }
}

// Opcode 76.
void SceneEvents::spawn_creature(Trigger& trigger, const EventScripts::Instruction& instruction) {
    const auto operand = [&](std::size_t i) { return operand_of(trigger, instruction, i); };
    const auto level = operand(4);
    outcome_.new_creatures.push_back(
        {operand(0),
         level,
         {static_cast<float>(operand(1)), static_cast<float>(operand(2)), static_cast<float>(operand(3))},
         static_cast<float>(operand(5)),
         static_cast<float>(operand(6)),
         static_cast<std::uint32_t>(operand(7)),
         level == SceneBounds::terrain,
         operand(8)});
}

// Opcode 94 (1.5C `0045ca10`, Steam `0046bca0`).
void SceneEvents::start_spawner(Trigger& trigger, const EventScripts::Instruction& instruction) {
    constexpr std::int32_t max_living = 25;
    const auto operand = [&](std::size_t i) { return operand_of(trigger, instruction, i); };
    const auto number = [&](std::size_t i) { return static_cast<float>(operand(i)); };
    const auto seconds = [&](std::size_t i) { return number(i) / 1000.0F; };
    Spawner spawner;
    spawner.area = operand(0);
    spawner.next = {operand(1), operand(5), {number(2), number(3), number(4)}, number(6), number(7),
                    static_cast<std::uint32_t>(operand(8)), false, operand(9)};
    spawner.effect = operand(10);
    spawner.effect_sound = operand(11);
    if (operand(12) > 0) {
        spawner.prop = object_of(operand(12));
    }
    spawner.effect_height = number(13);
    spawner.delay = seconds(14);
    spawner.pause = seconds(15);
    spawner.flag = operand(16);
    spawner.limit = operand(17) < 0 || operand(17) > max_living ? max_living : operand(17);
    spawner.counts = operand(18) != 0;
    spawners_.push_back(std::move(spawner));
}

void SceneEvents::run(Trigger& trigger, const Actor& actor, std::size_t from) {
    struct Call {
        Trigger* trigger;
        std::size_t at;
    };
    // Not on the stack: a trigger that calls itself goes `max_steps` deep.
    std::vector<Call> calls{{&trigger, from}};
    while (true) {
        auto& last = calls.back();
        if (auto* called = run_until_call(*last.trigger, actor, last.at)) {
            calls.push_back({called, 0});
            continue;
        }
        auto& done = *last.trigger;
        calls.pop_back();
        if (calls.empty()) {
            return;
        }
        has_fired(done);
    }
}

SceneEvents::Trigger* SceneEvents::run_until_call(Trigger& trigger, const Actor& actor, std::size_t& at) {
    const auto* event = scripts_->find(trigger.event);
    if (event == nullptr) {
        return nullptr;
    }
    while (at < event->instructions.size() && steps_left_ > 0) {
        --steps_left_;
        const auto& instruction = event->instructions[at++];
        const auto operand = [&](std::size_t i) { return operand_of(trigger, instruction, i); };
        const auto place = [&](std::size_t first) {
            return Vec3{static_cast<float>(operand(first)), static_cast<float>(operand(first + 1)),
                        static_cast<float>(operand(first + 2))};
        };
        const auto jump_if = [&](bool holds) { at = holds ? instruction.jump.value_or(at) : at; };
        const auto enable = [&](auto& records, bool enabled) {
            if (auto* record = record_of(records, operand(0))) {
                if constexpr (requires { record->active; }) {
                    record->active = enabled;
                } else {
                    record->enabled = enabled;
                }
            }
        };
        switch (instruction.opcode) {
        case EventScripts::End:
        case EventScripts::Stop: return nullptr;
        case EventScripts::Jump: jump_if(true); break;
        case EventScripts::JumpIfState: jump_if(flag(operand(0)) != 0); break;
        case EventScripts::JumpIfPartyInArea: {
            const auto* area = record_of(tables_.bounds.areas, operand(0));
            jump_if(area != nullptr && player_ && area->level == level_ && contains(*area, player_->position));
            break;
        }
        case EventScripts::JumpIfSwitch: {
            const auto* one = record_of(tables_.switches.switches, operand(0));
            jump_if(one != nullptr && one->on);
            break;
        }
        case EventScripts::MatchFlags: match_flags(trigger, instruction); break;
        case EventScripts::CheckRunes: check_runes(trigger, instruction); break;
        case EventScripts::AdvancePlace: advance_place(trigger, instruction); break;
        case EventScripts::JumpIfQuest: jump_if(quest_holds(trigger, instruction, actor)); break;
        case EventScripts::SetQuest: set_quest(trigger, instruction, actor); break;
        case EventScripts::JumpIfHasItem: jump_if(has_item(trigger, instruction, actor)); break;
        case EventScripts::TakeItem:
        case EventScripts::TakeItemToo:
        case EventScripts::SwapItem: take_item(trigger, instruction, actor); break;
        case EventScripts::AttachItem: attach_item(trigger, instruction); break;
        case EventScripts::JumpIfSlotFree: jump_if(item_in(operand(0)) == nullptr); break;
        case EventScripts::JumpIfSlotHolds: {
            constexpr std::int32_t any = -1;
            const auto* item = item_in(operand(0));
            jump_if(item != nullptr && (operand(1) == any || operand(1) == item->item));
            break;
        }
        case EventScripts::RemovePlacedItem: empty_slot(operand(0)); break;
        case EventScripts::PlaceItem: place_item(trigger, instruction); break;
        case EventScripts::SetPlacedItemUsable:
            if (auto* item = item_in(operand(0))) {
                item->usable = operand(1) != 0;
            }
            break;
        case EventScripts::MoveChessman: move_chessman(trigger, instruction); break;
        case EventScripts::ResetChess: reset_chess(trigger, instruction); break;
        case EventScripts::Wait:
            waiting_.push_back({static_cast<std::size_t>(&trigger - tables_.triggers.triggers.data()), at - 1, actor,
                                static_cast<float>(operand(0)) / 1000.0F, std::nullopt});
            return nullptr;
        case EventScripts::OpenDoor:
        case EventScripts::ShutDoor:
        case EventScripts::OpenDoors:
        case EventScripts::ShutDoors:
        case EventScripts::MoveDoor:
        // No trigger of either release runs an event with this opcode.
        case EventScripts::RotateDoor:
            if (send_door(trigger, instruction, at - 1, actor)) {
                return nullptr;
            }
            break;
        case EventScripts::SetState: set_flag(operand(0), operand(1)); break;
        case EventScripts::ToggleState: set_flag(operand(0), flag(operand(0)) == 0 ? 1 : 0); break;
        case EventScripts::SetSwitch: turn_by_event(operand(0), operand(1) != 0); break;
        case EventScripts::ToggleSwitch:
            if (const auto* one = record_of(tables_.switches.switches, operand(0))) {
                turn_by_event(operand(0), !one->on);
            }
            break;
        case EventScripts::EnableTrigger: enable(tables_.triggers.triggers, true); break;
        case EventScripts::DisableTrigger: enable(tables_.triggers.triggers, false); break;
        case EventScripts::EnableArea: enable(tables_.bounds.areas, true); break;
        case EventScripts::DisableArea: enable(tables_.bounds.areas, false); break;
        case EventScripts::EnableSwitch: enable(tables_.switches.switches, true); break;
        case EventScripts::DisableSwitch: enable(tables_.switches.switches, false); break;
        case EventScripts::RunTrigger:
            if (auto* called = record_of(tables_.triggers.triggers, operand(0))) {
                return called;
            }
            break;
        case EventScripts::WakeCreatures:
            for (std::size_t i = 0; i < instruction.arguments.size(); ++i) {
                if (operand(i) > 0) {
                    outcome_.woken.push_back(object_of(operand(i)));
                }
            }
            break;
        case EventScripts::SetCanBeHurt: set_can_be_hurt(trigger, instruction); break;
        case EventScripts::SpawnCreature: spawn_creature(trigger, instruction); break;
        case EventScripts::StartSpawner: start_spawner(trigger, instruction); break;
        case EventScripts::SpawnCreatures: ask_for_creatures(outcome_.spawn_requests, trigger, instruction); break;
        case EventScripts::SetEncounters:
            change_encounters(encounters_on_, encounter_tables_, trigger, instruction);
            break;
        case EventScripts::ChangeProp:
            // Changes 3, 4, 5 and 9 are passed over: no trigger of either version asks an event for one
            // (docs/systems/effects/carried-emitters.md#an-event-changes-a-prop).
            if (operand(0) > 0) {
                change_prop(object_of(operand(0)), operand(1), operand(2));
            }
            break;
        case EventScripts::TurnProp:
            // No trigger asks for another action.
            if (operand(0) > 0 && (operand(1) == action_of(PropAction::TurnOn) ||
                                   operand(1) == action_of(PropAction::TurnOff))) {
                turn_prop(object_of(operand(0)), operand(1) == action_of(PropAction::TurnOn));
                outcome_.sounds.push_back({0, object_of(operand(0))});
            }
            break;
        case EventScripts::PlaySound:
            if (operand(0) > 0) {
                outcome_.sounds.push_back({operand(0)});
            }
            break;
        case EventScripts::PlaySoundAtProp:
            if (operand(0) > 0 && operand(1) > 0) {
                outcome_.sounds.push_back({operand(0), object_of(operand(1))});
            }
            break;
        case EventScripts::BreakProp:
            if (operand(0) > 0) {
                turn_prop(object_of(operand(0)), true);
            }
            break;
        case EventScripts::SetUsable:
            if (operand(0) > 0) {
                prop_with(object_of(operand(0))).now.usable = operand(1) != 0;
            }
            break;
        case EventScripts::LaunchAtProp:
        case EventScripts::LaunchFromPlace:
        case EventScripts::LaunchFromProp: launch(trigger, instruction); break;
        case EventScripts::AddLight: add_light(trigger, instruction); break;
        case EventScripts::JoinWithBeam: join_with_beam(trigger, instruction); break;
        case EventScripts::SwapProps:
            if (operand(0) > 0 && operand(1) > 0) {
                swap_props(object_of(operand(0)), object_of(operand(1)));
            }
            break;
        case EventScripts::CircleProp:
            if (operand(0) > 0) {
                circle_prop(trigger, instruction);
            }
            break;
        case EventScripts::PushOut: push_out(trigger, instruction, actor); break;
        case EventScripts::PushAway:
            outcome_.blasts.push_back({operand(3), place(0), static_cast<float>(operand(4)), operand(5),
                                       object_of(operand(6))});
            break;
        case EventScripts::ActAsPool:
        case EventScripts::ActAsFire:
            if (actor && !actor->creature) {
                exposures_.push_back({instruction.opcode == EventScripts::ActAsFire, operand(0),
                                      static_cast<float>(operand(2)), place(3)});
            }
            break;
        case EventScripts::GiveToPlayer: give(trigger, instruction, actor); break;
        case EventScripts::SetGameStatus: set_game_status(trigger, instruction); break;
        case EventScripts::EndGame: game_is_over_ = has_ending_films_ = true; break;
        case EventScripts::WalkProp:
            if (operand(0) > 0) {
                auto& prop = prop_with(object_of(operand(0)));
                if (operand(4) == relative_to_prop) {
                    prop.now.target_offset =
                        (prop.now.speed > 0.0F ? prop.now.target_offset : prop.now.offset) + place(1);
                } else if (const auto from = place_of(prop)) {
                    prop.now.target_offset = place(1) - *from;
                } else {
                    break;
                }
                prop.now.speed = static_cast<float>(operand(5));
            }
            break;
        case EventScripts::MoveAreaToProp: {
            auto* area = record_of(tables_.bounds.areas, operand(1));
            const auto prop = prop_position(object_of(operand(0)));
            if (area != nullptr && prop) {
                const float height = area->max.y - area->min.y;
                area->min.y = prop->y + static_cast<float>(operand(2));
                area->max.y = area->min.y + height;
            }
            break;
        }
        case EventScripts::MoveActor:
            if (actor && actor->creature) {
                outcome_.teleports.push_back({actor->creature, operand(3), place(0), operand(4) != 0});
            } else if (actor) {
                player_teleport_ = Teleport{std::nullopt, operand(3), place(0), operand(4) != 0};
            }
            break;
        case EventScripts::MoveParty:
            player_teleport_ = Teleport{std::nullopt, operand(3), place(0), operand(4) != 0};
            break;
        case EventScripts::ChangeSegment:
            segment_change_ =
                SegmentChange{operand(0), operand(1), place(5),
                              operand(2) >= 0 ? std::optional(operand(2)) : std::nullopt, operand(3) != 0};
            break;
        default: break;
        }
    }
    return nullptr;
}

} // namespace odl::simulation

#include "engine/simulation/scene_events.h"

#include <algorithm>
#include <string>
#include <utility>

namespace odl::simulation {

using formats::EventScripts;
using formats::SceneBounds;
using formats::SceneObjectId;
using formats::SceneRepeat;
using formats::SceneSpecials;
using formats::SceneTriggers;
using formats::Vec3;

namespace {

// Instructions that one update or one use of a prop runs at most: triggers can call each other in a circle.
constexpr int most_steps = 4096;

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
    case Watch::PartyMember:
    case Watch::PlayerSlot:
    case Watch::WholeParty: return !occupant.creature;
    case Watch::OtherCreature: return occupant.creature.has_value();
    case Watch::NamedCreature: return occupant.creature == area.creature;
    case Watch::Creature:
    case Watch::CreatureUnfiltered: return true;
    }
    return false;
}

} // namespace

SceneEvents::SceneEvents(std::int32_t segment, SceneTables tables, const EventScripts& scripts, WorldFlags& flags)
    : segment_(segment), tables_(std::move(tables)), scripts_(&scripts), flags_(&flags),
      last_seen_(tables_.triggers.triggers.size()), was_inside_(tables_.bounds.areas.size()) {
    for (const auto& candidate : tables_.switches.switches) {
        if (candidate.on && candidate.target >= 0) {
            set_flag(candidate.target, 1);
        }
    }
}

void SceneEvents::update(std::int32_t level, std::span<const Occupant> occupants,
                         const std::function<bool(SceneObjectId)>& gone) {
    level_ = level;
    const auto member = std::ranges::find_if(occupants, [](const Occupant& occupant) { return !occupant.creature; });
    member_ = member != occupants.end() ? std::optional(*member) : std::nullopt;
    steps_left_ = most_steps;
    test_areas(occupants);
    test_specials(gone);
    follow_flags();
}

bool SceneEvents::inside(const SceneBounds::Area& area, const Occupant& occupant) const {
    return area.level == level_ && watches(area, occupant) && contains(area, occupant.position);
}

void SceneEvents::test_areas(std::span<const Occupant> occupants) {
    for (std::size_t i = 0; i < tables_.bounds.areas.size(); ++i) {
        auto& area = tables_.bounds.areas[i];
        if (!area.active) {
            continue;
        }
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
            fire(*trigger);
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
            fire(*trigger);
        }
        special.active = !holds || !special.once;
    }
}

void SceneEvents::follow_flags() {
    using Condition = SceneTriggers::Condition;
    for (std::size_t i = 0; i < tables_.triggers.triggers.size(); ++i) {
        auto& trigger = tables_.triggers.triggers[i];
        const auto now = flag(trigger.state);
        if (!trigger.active || now == last_seen_[i]) {
            continue;
        }
        last_seen_[i] = now;
        if (trigger.condition == Condition::Always || (trigger.condition == Condition::Rising) == (now != 0)) {
            fire(trigger);
        }
    }
}

bool SceneEvents::operate(SceneObjectId prop) {
    steps_left_ = most_steps;
    const auto trap = std::ranges::find(tables_.traps.traps, prop, &formats::SceneTraps::Trap::object);
    const bool opens = trap != tables_.traps.traps.end() && std::exchange(trap->armed, false);
    if (opens) {
        if (trap->state > 0) {
            set_flag(trap->state, 1);
        }
        outcome_.opened.push_back(prop);
    }
    const auto found = std::ranges::find_if(tables_.switches.switches, [&](const auto& candidate) {
        return !candidate.level_part && candidate.object == prop;
    });
    if (found == tables_.switches.switches.end()) {
        return opens;
    }
    if (found->enabled) {
        turn(static_cast<std::int32_t>(found - tables_.switches.switches.begin()) + 1, !found->on);
        if (auto* trigger = record_of(tables_.triggers.triggers, -std::int32_t{found->target})) {
            run(*trigger);
        }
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

void SceneEvents::turn(std::int32_t number, bool on) {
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
            if (!one->level_part && (one->flags & formats::SceneSwitches::Switch::turns_prop) != 0) {
                outcome_.switched.push_back({one->object, on});
            }
        }
        next = static_cast<std::int32_t>(one->next);
        if (next == number) {
            return;
        }
    }
}

void SceneEvents::turn_by_event(std::int32_t number, bool on) {
    turn(number, on);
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

void SceneEvents::fire(Trigger& trigger) {
    run(trigger);
    trigger.active = trigger.active && trigger.repeat == SceneRepeat::Always;
}

void SceneEvents::run(const Trigger& trigger) {
    const auto* event = scripts_->find(trigger.event);
    if (event == nullptr) {
        return;
    }
    for (std::size_t at = 0; at < event->instructions.size() && steps_left_ > 0;) {
        --steps_left_;
        const auto& instruction = event->instructions[at++];
        const auto operand = [&](std::size_t i) {
            const auto which = i < instruction.arguments.size() ? instruction.arguments[i] : trigger.arguments.size();
            return which < trigger.arguments.size() ? trigger.arguments[which] : 0;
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
        case EventScripts::Stop: return;
        case EventScripts::Jump: jump_if(true); break;
        case EventScripts::JumpIfState: jump_if(flag(operand(0)) != 0); break;
        case EventScripts::JumpIfPartyInArea: {
            const auto* area = record_of(tables_.bounds.areas, operand(0));
            jump_if(area != nullptr && member_ && area->level == level_ && contains(*area, member_->position));
            break;
        }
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
                fire(*called);
            }
            break;
        case EventScripts::WakeCreatures:
            for (std::size_t i = 0; i < instruction.arguments.size(); ++i) {
                if (operand(i) > 0) {
                    outcome_.woken.push_back(SceneObjectId::in_segment(segment_, static_cast<std::uint32_t>(operand(i))));
                }
            }
            break;
        default: break;
        }
    }
}

} // namespace odl::simulation

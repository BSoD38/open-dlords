#pragma once

#include "engine/formats/event_scripts.h"
#include "engine/formats/scene_tables.h"
#include "engine/formats/vec3.h"
#include "engine/simulation/world_flags.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace odl::simulation {

// The scene logic of one segment.
struct SceneTables {
    formats::SceneBounds bounds;
    formats::SceneSpecials specials;
    formats::SceneSwitches switches;
    formats::SceneTraps traps;
    formats::SceneTriggers triggers;
};

// Runs the scene logic of a segment: docs/systems/scene-logic.md.
// shortcut: of what an event does, only what concerns flags, records of the scene tables and
// dormant creatures is done, and it does not wait for the rest; specials about the clock and about
// items never hold, and a switch needs no key. Add each with what it needs.
class SceneEvents {
public:
    struct Occupant {
        // Halfway up, in world units from the origin of the level.
        formats::Vec3 position;
        // None for the member of the party.
        std::optional<formats::SceneObjectId> creature;
    };
    struct SwitchedProp {
        formats::SceneObjectId prop;
        bool on = false;
    };
    // What the events have done to the objects of the segment.
    struct Outcome {
        std::vector<formats::SceneObjectId> woken;
        // The props that turn on or off with their switches.
        std::vector<SwitchedProp> switched;
        // The props whose traps have been dealt with, or have turned out harmless.
        std::vector<formats::SceneObjectId> opened;
    };

    // `scripts` and `flags` have to outlive it.
    SceneEvents(std::int32_t segment, SceneTables tables, const formats::EventScripts& scripts, WorldFlags& flags);

    // `level` is the number of a level of the segment, or `SceneBounds::terrain`. `gone` tells
    // whether a creature is dead or no longer there.
    void update(std::int32_t level, std::span<const Occupant> occupants,
                const std::function<bool(formats::SceneObjectId)>& gone);
    // The member of the party uses a prop, and with it the trap that it has the first time. False
    // when it is no switch either.
    bool operate(formats::SceneObjectId prop);
    // Whether that is a switch or has a trap that has not been dealt with.
    bool can_operate(formats::SceneObjectId prop) const;
    // What has happened since the last call.
    Outcome take_outcome() { return std::exchange(outcome_, {}); }

private:
    using Trigger = formats::SceneTriggers::Trigger;

    void test_areas(std::span<const Occupant> occupants);
    void test_specials(const std::function<bool(formats::SceneObjectId)>& gone);
    void follow_flags();
    bool inside(const formats::SceneBounds::Area& area, const Occupant& occupant) const;
    void run(const Trigger& trigger);
    // Runs a trigger as one that is not to run again, if its record says so.
    void fire(Trigger& trigger);
    // Has a switch and those of its ring take a position, and the flag of the first follow it.
    void turn(std::int32_t number, bool on);
    // As an event does it: triggers that follow the flag run even if it was so before.
    void turn_by_event(std::int32_t number, bool on);

    std::int32_t flag(std::int32_t number) const { return flags_->get(segment_, number); }
    void set_flag(std::int32_t number, std::int32_t value) { flags_->set(segment_, number, value); }

    std::int32_t segment_ = 0;
    SceneTables tables_;
    const formats::EventScripts* scripts_;
    WorldFlags* flags_;
    // Of every trigger the value that its flag had when last looked at.
    std::vector<std::int32_t> last_seen_;
    // Of every area, whether the member of the party was in it.
    std::vector<bool> was_inside_;
    std::int32_t level_ = formats::SceneBounds::terrain;
    std::optional<Occupant> member_;
    int steps_left_ = 0;
    Outcome outcome_;
};

} // namespace odl::simulation

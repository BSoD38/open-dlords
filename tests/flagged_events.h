#pragma once

#include "engine/formats/event_scripts.h"
#include "engine/simulation/scene_events.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Scene logic whose events each carry out one instruction, once the flag of their trigger changes or for as long as
// the player character is there.
struct FlaggedEvents {
    odl::formats::EventScripts scripts;
    odl::simulation::SceneTables tables;

    // Returns the number of the trigger.
    std::int16_t on_change(std::int16_t flag, odl::formats::EventScripts::Opcode opcode,
                           const std::vector<std::int32_t>& arguments) {
        odl::formats::EventScripts::Instruction instruction{opcode, false, {}, std::nullopt};
        odl::formats::SceneTriggers::Trigger trigger;
        for (std::size_t i = 0; i < arguments.size(); ++i) {
            instruction.arguments.push_back(static_cast<std::uint16_t>(i));
            trigger.arguments[i] = arguments[i];
        }
        trigger.event = std::to_string(scripts.events.size());
        trigger.active = true;
        trigger.state = flag;
        scripts.events.push_back({trigger.event, {}, {}, {std::move(instruction)}});
        tables.triggers.triggers.push_back(trigger);
        return static_cast<std::int16_t>(tables.triggers.triggers.size());
    }
    // In every frame, for each player within `reach` world units of `centre` along each axis.
    void advance_near(const odl::formats::Vec3& centre, float reach, odl::formats::EventScripts::Opcode opcode,
                      const std::vector<std::int32_t>& arguments) {
        using odl::formats::SceneBounds;
        const odl::formats::Vec3 corner{reach, reach, reach};
        SceneBounds::Area area;
        area.level = SceneBounds::terrain;
        area.trigger = on_change(0, opcode, arguments);
        area.active = true;
        area.repeat = odl::formats::SceneRepeat::Always;
        area.watch = SceneBounds::Watch::Player;
        area.min = centre - corner;
        area.max = centre + corner;
        tables.triggers.triggers.back().repeat = odl::formats::SceneRepeat::Always;
        tables.bounds.areas.push_back(area);
    }
};

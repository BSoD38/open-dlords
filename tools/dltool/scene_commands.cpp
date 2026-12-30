#include "scene_commands.h"

#include "arguments.h"

#include "engine/formats/event_scripts.h"
#include "engine/formats/io.h"
#include "engine/formats/scene_tables.h"

#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

namespace {

std::vector<std::byte> read_named(const fs::path& directory, const std::string& name) {
    const auto path = find_file_ignoring_case(directory, name);
    if (!path) {
        throw std::runtime_error("no " + name + " in " + text_of(directory));
    }
    return read_file(*path);
}

EventScripts load_events(const fs::path& directory) {
    return EventScripts::parse(read_named(directory, "EVENTS.DCL"), read_named(directory, "EVENTS.COD"));
}

std::vector<std::byte> read_scene_table(const fs::path& directory, const std::string& kind, std::size_t slot) {
    return read_named(directory, "D6" + kind + (slot < 10 ? "0" : "") + std::to_string(slot) + ".DAT");
}

std::string object_text(SceneObjectId id) {
    return std::to_string(id.level()) + ":" + std::to_string(id.record());
}

const char* repeat_text(SceneRepeat repeat) {
    switch (repeat) {
    case SceneRepeat::Always: return "always";
    case SceneRepeat::Once: return "once";
    case SceneRepeat::OncePerPartyMember: return "once per member";
    }
    return "?";
}

const char* watch_text(SceneBounds::Watch watch) {
    switch (watch) {
    case SceneBounds::Watch::PartyMember: return "party member";
    case SceneBounds::Watch::PlayerSlot: return "player slot";
    case SceneBounds::Watch::Creature: return "creature";
    case SceneBounds::Watch::OtherCreature: return "other creature";
    case SceneBounds::Watch::NamedCreature: return "named creature";
    case SceneBounds::Watch::CreatureUnfiltered: return "creature, unfiltered";
    case SceneBounds::Watch::WholeParty: return "whole party";
    }
    return "?";
}

const char* opcode_name(std::uint16_t opcode) {
    switch (opcode) {
    case EventScripts::End: return "end";
    case EventScripts::Stop: return "stop";
    case EventScripts::Jump: return "jump";
    case EventScripts::JumpIfState: return "jump-if-state";
    case EventScripts::OpenDoor: return "open-door";
    case EventScripts::ShutDoor: return "shut-door";
    // Every instruction that takes time is printed after "wait", so this one reads "wait for".
    case EventScripts::Wait: return "for";
    case EventScripts::SetState: return "set-state";
    case EventScripts::ToggleState: return "toggle-state";
    case EventScripts::SetSwitch: return "set-switch";
    case EventScripts::ToggleSwitch: return "toggle-switch";
    case EventScripts::EnableTrigger: return "enable-trigger";
    case EventScripts::DisableTrigger: return "disable-trigger";
    case EventScripts::EnableArea: return "enable-area";
    case EventScripts::DisableArea: return "disable-area";
    case EventScripts::EnableSwitch: return "enable-switch";
    case EventScripts::DisableSwitch: return "disable-switch";
    case EventScripts::OpenDoors: return "open-doors";
    case EventScripts::ShutDoors: return "shut-doors";
    case EventScripts::WakeCreatures: return "wake-creatures";
    case EventScripts::ChangeSegment: return "change-segment";
    case EventScripts::JumpIfPartyInArea: return "jump-if-party-in-area";
    case EventScripts::MoveDoor: return "move-door";
    case EventScripts::RunTrigger: return "run-trigger";
    case EventScripts::MoveActor: return "move-actor";
    case EventScripts::RotateDoor: return "rotate-door";
    case EventScripts::MoveParty: return "move-party";
    default: return nullptr;
    }
}

void print_event(const EventScripts::Event& event) {
    std::printf("%s\n  %s\n", event.name.c_str(), event.description.c_str());
    for (std::size_t i = 0; i < event.arguments.size(); ++i) {
        std::printf("  argument %zu: %s\n", i, event.arguments[i].c_str());
    }
    for (std::size_t i = 0; i < event.instructions.size(); ++i) {
        const auto& instruction = event.instructions[i];
        std::printf("  %3zu  %s", i, instruction.queued ? "wait " : "");
        if (const char* name = opcode_name(instruction.opcode)) {
            std::printf("%s", name);
        } else {
            std::printf("op%u", instruction.opcode);
        }
        for (const auto argument : instruction.arguments) {
            std::printf(" %s", event.arguments[argument].c_str());
        }
        if (instruction.jump) {
            std::printf(" -> %zu", *instruction.jump);
        }
        std::printf("\n");
    }
}

void print_bounds(const SceneBounds& bounds) {
    std::printf("areas: %zu\n", bounds.areas.size());
    for (std::size_t i = 0; i < bounds.areas.size(); ++i) {
        const auto& area = bounds.areas[i];
        std::printf("  %3zu %s level %d  (%g %g %g)..(%g %g %g)  %s, %s", i + 1, area.active ? "on " : "off", area.level,
                    area.min.x, area.min.y, area.min.z, area.max.x, area.max.y, area.max.z, watch_text(area.watch),
                    repeat_text(area.repeat));
        if (area.watch == SceneBounds::Watch::NamedCreature) {
            std::printf(" %s", object_text(area.creature).c_str());
        }
        if (area.trigger > 0) {
            std::printf("  -> trigger %d", area.trigger);
        } else if (area.state != 0) {
            std::printf("  -> state %d", area.state);
        }
        std::printf("\n");
    }
}

void print_specials(const SceneSpecials& specials) {
    std::printf("specials: %zu\n", specials.specials.size());
    for (std::size_t i = 0; i < specials.specials.size(); ++i) {
        const auto& special = specials.specials[i];
        std::printf("  %3zu %s kind %d%s  values", i + 1, special.active ? "on " : "off", static_cast<int>(special.kind),
                    special.once ? ", once" : "");
        for (const auto value : special.values) {
            std::printf(" %u", value);
        }
        if (special.trigger > 0) {
            std::printf("  -> trigger %d", special.trigger);
        } else {
            std::printf("  -> state %d", special.state);
        }
        std::printf("\n");
    }
}

void print_switches(const SceneSwitches& switches) {
    std::printf("switches: %zu\n", switches.switches.size());
    for (std::size_t i = 0; i < switches.switches.size(); ++i) {
        const auto& entry = switches.switches[i];
        std::printf("  %3zu %s %s %s  flags %02x", i + 1, entry.enabled ? "on " : "off", entry.level_part ? "part" : "prop",
                    object_text(entry.object).c_str(), entry.flags);
        if (entry.key != 0) {
            std::printf("  key item %d", entry.key);
        }
        if (entry.once) {
            std::printf("  once");
        }
        if (entry.on) {
            std::printf("  turned on");
        }
        if (entry.next != 0) {
            std::printf("  ring %u", entry.next);
        }
        if (entry.target < 0) {
            std::printf("  -> trigger %d", -entry.target);
        } else {
            std::printf("  -> state %d", entry.target);
        }
        std::printf("\n");
    }
}

void print_traps(const SceneTraps& traps) {
    std::printf("traps: %zu\n", traps.traps.size());
    for (std::size_t i = 0; i < traps.traps.size(); ++i) {
        const auto& trap = traps.traps[i];
        std::printf("  %3zu prop %s  effects %04x  level %d  treasure %d  harmless %d%%", i, object_text(trap.object).c_str(),
                    trap.effects, trap.level, trap.treasure, trap.harmless_chance);
        if (trap.ambush_chance != 0) {
            std::printf("  ambush %d%% monster %d", trap.ambush_chance, trap.ambush_monster);
        }
        if (trap.state > 0) {
            std::printf("  -> state %d", trap.state);
        }
        std::printf("\n");
    }
}

void print_triggers(const SceneTriggers& triggers, const EventScripts& scripts) {
    std::printf("triggers: %zu\n", triggers.triggers.size());
    for (std::size_t i = 0; i < triggers.triggers.size(); ++i) {
        const auto& trigger = triggers.triggers[i];
        std::printf("  %3zu %s %s  %s", i + 1, trigger.active ? "on " : "off", trigger.event.c_str(), repeat_text(trigger.repeat));
        if (trigger.state != 0) {
            const char* edges[] = {"changes", "is set", "is cleared"};
            std::printf(", when state %d %s", trigger.state, edges[static_cast<int>(trigger.condition)]);
        } else if (trigger.condition == SceneTriggers::Condition::Rising) {
            std::printf(", on entry");
        }
        std::printf("\n");
        const auto* event = scripts.find(trigger.event);
        const std::size_t count = event != nullptr ? event->arguments.size() : trigger.argument_count;
        for (std::size_t k = 0; k < count; ++k) {
            std::printf("        %s = %d\n", event != nullptr ? event->arguments[k].c_str() : "?", trigger.arguments[k]);
        }
    }
}

} // namespace

int cmd_events(std::span<const std::string> args) {
    const auto scripts = load_events(args[0]);
    if (args.size() > 1) {
        const auto* event = scripts.find(args[1]);
        if (event == nullptr) {
            throw std::runtime_error("no event named " + args[1]);
        }
        print_event(*event);
        return 0;
    }
    for (const auto& event : scripts.events) {
        std::printf("%-30s %2zu arguments, %2zu instructions  %s\n", event.name.c_str(), event.arguments.size(),
                    event.instructions.size(), event.description.c_str());
    }
    return 0;
}

int cmd_scene(std::span<const std::string> args) {
    if (args.size() != 2) {
        throw std::runtime_error("scene needs a folder and a segment number");
    }
    const fs::path directory = args[0];
    const auto slot = number_argument(args[1], "the segment");
    if (slot > 99) {
        throw std::runtime_error("segment numbers have two digits");
    }
    const auto scripts = load_events(directory);
    print_bounds(SceneBounds::parse(read_scene_table(directory, "BOUN", slot)));
    print_specials(SceneSpecials::parse(read_scene_table(directory, "SPEC", slot)));
    print_switches(SceneSwitches::parse(read_scene_table(directory, "SWIT", slot)));
    print_traps(SceneTraps::parse(read_scene_table(directory, "TRAP", slot)));
    print_triggers(SceneTriggers::parse(read_scene_table(directory, "TRIG", slot)), scripts);
    return 0;
}

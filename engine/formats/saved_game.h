#pragma once

#include "engine/formats/image.h"
#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace odl::formats {

// save/*.sav of the Collector's Edition and save/*.svg of the Steam release (docs/formats/saved-games.md). Parsing
// fails if the file has a byte that this reader cannot account for.
struct SavedGame {
    static constexpr std::size_t segments = 64;
    static constexpr std::size_t flags_per_segment = 256;
    static constexpr std::size_t characters = 160;

    enum class Release : std::uint8_t { Collectors, Steam };

    // A party member's summary, as shown in the list of saved games.
    struct Listed {
        std::string name;
        std::int32_t slot = 0;
        std::int32_t level = 0;
        std::int32_t race = 0;
        std::int32_t gender = 0;
        std::int32_t condition = 0;
    };

    struct Attribute {
        std::int16_t in_use = 0;
        std::int16_t without_gear = 0;
    };

    struct Item {
        static constexpr std::uint16_t worn = 1;
        static constexpr std::uint16_t identified = 4;
        static constexpr std::uint16_t duplicate = 0x100;

        std::size_t place = 0; // index in the pack
        std::int16_t number = 0;
        std::uint16_t flags = 0;
        std::int32_t condition = 0;
        std::int32_t count = 0;
        // The seconds towards the next charge.
        float clock = 0;
        // Steam release only: what is left of the cooldown.
        std::int32_t cooldown_ms = 0;
        // The Collector's Edition does not store the bonuses, the quality and the grade.
        struct Bonus {
            std::int16_t kind = 0;
            std::int16_t amount = 0;
        };
        std::int16_t quality = 0;
        std::int16_t grade = 0;
        std::array<Bonus, 5> bonuses{};
    };

    struct Skill {
        std::int32_t level = 0;
        // Gained towards the next level.
        std::int32_t skill_experience = 0;
    };

    struct Fatigue {
        std::int32_t points = 0;
        std::int32_t clock_ms = 0; // towards the next point that goes off
    };

    struct Member {
        std::int32_t slot = 0;
        std::string name;
        std::int16_t gender = 0;
        std::int16_t race = 0;
        std::uint8_t hand = 0; // 0 left, 1 right
        std::uint8_t skin = 0;
        std::uint8_t hair_style = 0;
        std::uint8_t hair_colour = 0;
        std::array<std::int8_t, 5> classes{}; // in the order taken; negative while the class's quest is not done
        std::int16_t condition = 0;
        std::array<Attribute, 6> attributes;
        std::int16_t hit_points = 0;
        std::int16_t max_hit_points = 0;
        std::int16_t mana = 0; // Steam release only
        std::int16_t max_mana = 0;
        std::int32_t gold = 0;
        std::int32_t experience = 0;
        std::int32_t banked_experience = 0; // Steam release only: not yet turned into skill points
        std::int32_t skill_points = 0; // Collector's Edition: these are also spent on attributes
        std::int32_t attribute_points = 0;
        std::int32_t relic_awards = 0; // the awards of segment 12 that it has had
        std::int16_t level = 0;
        std::array<Skill, 64> skills{}; // by skill number
        Fatigue repair_fatigue; // Collector's Edition only
        Fatigue identify_fatigue;
        std::vector<Item> items;
        std::array<std::int32_t, 24> quick_slots{}; // Steam release only: item numbers, 0 for an empty slot
        Vec3 position;
        float heading = 0; // 1024 units to a full turn; not wrapped, so it can exceed 1024
    };

    struct QuickKey {
        std::int16_t place = -1; // index in the pack, -1 for an empty key
        std::int16_t item = 0;
    };

    // Record counts from the state file of a segment that the party has visited.
    struct Segment {
        std::int32_t number = 0;
        std::size_t objects = 0;
        std::size_t creatures = 0;
        std::size_t scripts = 0;
        std::size_t doors = 0;
        std::size_t used_switches = 0;
        std::size_t used_traps = 0;
        std::size_t triggers = 0;
        std::size_t areas = 0;
        std::size_t specials = 0;
        std::size_t switches = 0;
        std::size_t traps = 0;
        std::size_t queued_events = 0;
    };

    struct FogMap {
        std::string name;
        std::size_t size = 0;
    };

    Release release = Release::Collectors;
    std::int32_t version = 0;
    std::string title; // in the game's code page, not UTF-8, like all text in the file
    std::string date;
    bool network_game = false;
    std::vector<Listed> listed;
    Image screenshot;

    std::vector<Segment> visited;
    std::vector<FogMap> fog_maps;

    std::int32_t segment = 0;
    Vec3 position;
    std::array<QuickKey, 8> quick_keys{}; // Collector's Edition only: those of the leader
    std::int32_t played = 0; // the slot of the leader
    std::int32_t clock = 0; // game time in seconds
    std::vector<std::byte> flags; // state flags, `flags_per_segment` for each segment in order
    std::array<std::int16_t, characters> character_conditions{};
    std::array<std::uint32_t, characters> character_bits{};
    std::array<std::int32_t, 32> timers_ms{};
    std::array<std::int32_t, 256> global_flags{};
    std::size_t fountains = 0;
    std::vector<Member> members;

    static SavedGame parse(std::span<const std::byte> file);
};

} // namespace odl::formats

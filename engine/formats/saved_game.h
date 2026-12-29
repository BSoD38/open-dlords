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

// save/*.sav of the Collector's Edition and save/*.svg of the Steam release
// (docs/formats/saved-games.md). A file that has a byte this reader cannot place is an error.
struct SavedGame {
    static constexpr std::size_t segments = 64;
    static constexpr std::size_t flags_per_segment = 256;
    static constexpr std::size_t characters = 160;

    enum class Release : std::uint8_t { Collectors, Steam };

    // What the list of the saved games shows of a member.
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

        std::size_t place = 0; // in the pack
        std::int16_t number = 0;
        std::uint16_t flags = 0;
        std::int32_t condition = 0;
        std::int32_t count = 0;
        // The Collector's Edition has none of these.
        struct Bonus {
            std::int16_t kind = 0;
            std::int16_t amount = 0;
        };
        std::int16_t quality = 0;
        std::int16_t grade = 0;
        std::array<Bonus, 5> bonuses{};
    };

    struct Member {
        std::int32_t slot = 0;
        std::string name;
        std::int16_t gender = 0;
        std::int16_t race = 0;
        std::array<std::int8_t, 5> classes{}; // in the order taken, negative until the quest for it is done
        std::int16_t condition = 0;
        std::array<Attribute, 6> attributes;
        std::int16_t hit_points = 0;
        std::int16_t most_hit_points = 0;
        std::int16_t mana = 0; // none in the Collector's Edition
        std::int16_t most_mana = 0;
        std::int32_t gold = 0;
        std::int32_t experience = 0;
        std::int32_t skill_points = 0; // in the Collector's Edition the points for everything
        std::int32_t attribute_points = 0;
        std::int16_t level = 0;
        std::vector<Item> items;
        Vec3 position;
        float heading = 0; // 1024 to a full turn, and not kept below one
    };

    // The state file of a segment that the party has been in.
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
    std::string title; // like every text of the file in the game's code page, not UTF-8
    std::string date;
    bool network_game = false;
    std::vector<Listed> listed;
    Image picture;

    std::vector<Segment> visited;
    std::vector<FogMap> fog_maps;

    std::int32_t segment = 0;
    Vec3 position;
    std::int32_t played = 0; // the slot of a member
    std::int32_t clock = 0; // in seconds of the game's time
    std::vector<std::byte> flags; // of each segment in turn
    std::array<std::int16_t, characters> character_conditions{};
    std::array<std::uint32_t, characters> character_bits{};
    std::array<std::int32_t, 32> timers_ms{};
    std::array<std::int32_t, 256> global_flags{};
    std::size_t fountains = 0;
    std::vector<Member> members;

    static SavedGame parse(std::span<const std::byte> file);
};

} // namespace odl::formats

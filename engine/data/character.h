#pragma once

#include "engine/data/character_rules.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace odl::data {

// A member of the party: who it is, what it has and what it has done
// (docs/systems/character-growth.md). Its texts are UTF-8.
struct Character {
    static constexpr std::size_t class_slots = 5;
    static constexpr std::size_t quest_count = 256;
    static constexpr std::size_t heraldry_count = 40;

    struct Carried {
        std::int32_t item = 0;
        std::int32_t amount = 1;
        bool worn = false;

        bool operator==(const Carried&) const = default;
    };

    // What a member has had to do with the characters of one script.
    struct Acquaintance {
        // The 32 bits that their script keeps of the member.
        std::uint32_t flags = 0;
        // What the member can ask them about, the newest first.
        std::vector<std::string> topics;

        bool operator==(const Acquaintance&) const = default;
    };

    std::string name;
    std::uint8_t race = 0;
    bool woman = false;
    // In the order taken, 0 for none, and below 0 while the quest for one is open.
    std::array<std::int8_t, class_slots> classes{};
    // A bit each.
    std::uint64_t heraldries = 0;
    std::array<std::int16_t, attribute_count> attributes{};
    // The levels of the skills that it has, by their numbers.
    std::map<std::uint8_t, std::int32_t> skills;
    std::int32_t level = 1;
    std::int32_t experience = 0;
    // To spend: on anything in the Collector's Edition, on skills in the Steam release.
    std::int32_t points = 0;
    // The Steam release alone has these and mana.
    std::int32_t attribute_points = 0;
    std::int32_t hit_points = 0;
    std::int32_t mana = 0;
    std::int32_t gold = 0;
    std::vector<Carried> carried;
    std::array<std::int8_t, quest_count> quests{};
    // By the number of a script.
    std::map<std::int32_t, Acquaintance> acquaintances;

    bool operator==(const Character&) const = default;
};

// The number in the table of bodies of a member of a race and sex (1.5C `004d7e90`).
constexpr std::size_t party_body(std::size_t race, bool woman) {
    switch (race) {
    case 1:
    case 7: return woman ? 66 : 65;
    case 2: return 49;
    case 3: return 64;
    case 4: return 33;
    case 5: return 76;
    case 6: return 75;
    default: return woman ? 32 : 30;
    }
}

} // namespace odl::data

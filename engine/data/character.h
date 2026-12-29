#pragma once

#include "engine/data/character_rules.h"
#include "engine/data/item_make.h"
#include "engine/formats/text.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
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
        // What is left of the durability of its record: nothing for all of it.
        std::optional<std::int32_t> condition{};
        // Nothing for one that is made as its record says.
        std::optional<ItemMake> make{};

        bool operator==(const Carried&) const = default;
    };

    struct Topic {
        std::string word;
        bool asked = false;

        bool operator==(const Topic&) const = default;
    };

    // What a member has had to do with the characters of one script.
    struct Acquaintance {
        // The 32 bits that their script keeps of the member.
        std::uint32_t flags = 0;
        // What the member can ask them about, in the order learned.
        std::vector<Topic> topics;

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
    // For how many seconds it has held its breath.
    float under_water_for = 0;
    std::vector<Carried> carried;
    std::array<std::int8_t, quest_count> quests{};
    // By the number of a script.
    std::map<std::int32_t, Acquaintance> acquaintances;

    bool carries(std::int32_t item) const {
        return std::ranges::find(carried, item, &Carried::item) != carried.end();
    }
    bool wears(std::int32_t item) const {
        return std::ranges::any_of(carried, [&](const Carried& each) { return each.item == item && each.worn; });
    }
    // More of an item, with those of it that are the same and not worn.
    void give(std::int32_t item, std::int32_t amount = 1, std::optional<ItemMake> make = std::nullopt) {
        const Carried given{item, amount, false, std::nullopt, std::move(make)};
        const auto same = std::ranges::find_if(carried, [&](const Carried& each) {
            return each.item == given.item && !each.worn && !each.condition && each.make == given.make;
        });
        if (same != carried.end()) {
            same->amount += amount;
        } else {
            carried.push_back(given);
        }
    }
    // One less, if it has any.
    void take(std::int32_t item) {
        const auto same = std::ranges::find(carried, item, &Carried::item);
        if (same != carried.end() && --same->amount <= 0) {
            carried.erase(same);
        }
    }
    // A topic for the characters of a script, which it knows once whatever its case.
    void learn(std::int32_t script, std::string_view topic) {
        auto& topics = acquaintances[script].topics;
        const auto known = [&](const Topic& each) { return formats::same_ignoring_case(each.word, topic); };
        if (std::ranges::none_of(topics, known)) {
            topics.push_back({std::string(topic)});
        }
    }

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

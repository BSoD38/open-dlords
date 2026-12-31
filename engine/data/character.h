#pragma once

#include "engine/data/status_effects.h"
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
    static constexpr bool is_a_quest(std::int32_t number) {
        return number >= 0 && number < std::int32_t{quest_count};
    }
    static constexpr std::size_t heraldry_count = 40;

    struct Carried {
        std::int32_t item = 0;
        std::int32_t amount = 1;
        bool worn = false;
        // The durability points that it has left. Empty when it has all of them.
        std::optional<std::int32_t> condition{};
        // Empty for an item that is made as its record says.
        std::optional<ItemMake> make{};
        // The seconds until it can be used again.
        float cooldown = 0;
        // The charges that are used and have not come back, out of `amount` times the quantity of the record.
        std::int32_t spent = 0;
        // How long the next charge has been coming back, in seconds, at the rate of a member without skills.
        float recharging = 0;
        // Steam release only: a spell or an ability in the member's book, which is not in the pack.
        bool learned = false;

        bool operator==(const Carried&) const = default;
    };

    struct Topic {
        std::string word;
        bool asked = false;

        bool operator==(const Topic&) const = default;
    };

    // A member's history with the characters that run one script.
    struct DialogueState {
        // The 32 bits that their script stores about the member.
        std::uint32_t flags = 0;
        // What the member can ask them about, in the order learned.
        std::vector<Topic> topics;

        bool operator==(const DialogueState&) const = default;
    };

    // A UUID, which the first save gives. Empty before.
    std::string id;
    std::string name;
    std::uint8_t race = 0;
    bool is_female = false;
    // In the order taken, 0 for none, and below 0 while the quest for one is open.
    std::array<std::int8_t, class_slots> classes{};
    // One bit for each.
    std::uint64_t heraldries = 0;
    std::array<std::int16_t, attribute_count> attributes{};
    // The level of each skill that the member has, by skill number.
    std::map<std::uint8_t, std::int32_t> skills;
    // The experience gained towards the next level of a skill, by skill number.
    std::map<std::uint8_t, std::int32_t> skill_experience;
    std::int32_t level = 1;
    std::int32_t experience = 0;
    // Steam release only: the experience that has not been turned into skill points yet.
    std::int32_t bank = 0;
    // To spend: on anything in the Collector's Edition, on skills in the Steam release.
    std::int32_t points = 0;
    // Only the Steam release has these and mana.
    std::int32_t attribute_points = 0;
    std::int32_t hit_points = 0;
    std::int32_t mana = 0;
    // How long the next point of mana has been coming back, in seconds.
    float mana_clock = 0;
    std::int32_t gold = 0;
    // How long the member has held its breath, in seconds.
    float under_water_for = 0;
    StatusEffects status_effects;
    std::vector<Carried> carried;
    // Whether the worn ranged weapon is in hand instead of the melee weapon.
    bool ranged_in_hand = false;
    std::array<std::int8_t, quest_count> quests{};
    // By script number.
    std::map<std::int32_t, DialogueState> dialogue_states;

    bool carries(std::int32_t item) const {
        return std::ranges::find(carried, item, &Carried::item) != carried.end();
    }
    bool wears(std::int32_t item) const {
        return std::ranges::any_of(carried, [&](const Carried& each) { return each.item == item && each.worn; });
    }
    // Adds `amount` of an item: to an unworn stack of the same make and in full condition, if there is one.
    void give(std::int32_t item, std::int32_t amount = 1, std::optional<ItemMake> make = std::nullopt) {
        const Carried given{item, amount, false, std::nullopt, std::move(make)};
        const auto same = std::ranges::find_if(carried, [&](const Carried& each) {
            return each.item == given.item && !each.worn && !each.learned && !each.condition &&
                   each.make == given.make;
        });
        if (same != carried.end()) {
            same->amount += amount;
        } else {
            carried.push_back(given);
        }
    }
    // Removes one of the item, if the member has it.
    void take(std::int32_t item) {
        const auto same = std::ranges::find(carried, item, &Carried::item);
        if (same != carried.end() && --same->amount <= 0) {
            carried.erase(same);
        }
    }
    // Adds a topic for the characters of a script, unless it is already known (case-insensitive).
    void learn(std::int32_t script, std::string_view topic) {
        auto& topics = dialogue_states[script].topics;
        const auto known = [&](const Topic& each) { return formats::same_ignoring_case(each.word, topic); };
        if (std::ranges::none_of(topics, known)) {
            topics.push_back({std::string(topic)});
        }
    }

    bool operator==(const Character&) const = default;
};

// The index in the body table of a party member of this race and sex (1.5C `004d7e90`).
constexpr std::size_t party_body_type(std::size_t race, bool is_female) {
    switch (race) {
    case 1:
    case 7: return is_female ? 66 : 65;
    case 2: return 49;
    case 3: return 64;
    case 4: return 33;
    case 5: return 76;
    case 6: return 75;
    default: return is_female ? 32 : 30;
    }
}

} // namespace odl::data

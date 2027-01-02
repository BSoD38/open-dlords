#pragma once

#include "engine/data/status_effects.h"
#include "engine/data/character_rules.h"
#include "engine/data/item_make.h"
#include "engine/data/look.h"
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

// The slots of Steam's pack (docs/systems/inventory.md#steams-inventory-slots).
struct PackSlot {
    enum : std::uint16_t {
        // The first slot of each bag of 20.
        Weapons = 0,
        Armour = 20,
        Jewellery = 40,
        Potions = 60,
        Keys = 80,
        Junk = 100,
        // What is worn.
        Helmet = 120,
        Necklace,
        Shoulders,
        Torso,
        Belt,
        Trousers,
        Boots,
        Gloves,
        Bracers,
        FirstRing,
        SecondRing,
        MainHand,
        SecondHand,
        Ranged,
        Hair = 135,
        // The spells that the player has learned and the abilities of its classes, 40 for each group.
        ArcaneSpells = 140,
        Crystals = 180,
        NetherSpells = 220,
        RuneSpells = 260,
        Abilities = 300,
        Reagents = 340,
        Runes = 390,
        Count = 405,
    };

    static constexpr bool is_worn(std::uint16_t slot) { return slot >= Helmet && slot < ArcaneSpells; }
    static constexpr bool is_learned(std::uint16_t slot) { return slot >= ArcaneSpells && slot < Reagents; }
};

// A player character: who it is, what it has and what it has done (docs/systems/character-growth.md). Its texts are
// UTF-8.
struct Character {
    static constexpr std::size_t class_slots = 5;
    static constexpr std::size_t quest_count = 256;
    static constexpr bool is_valid_quest(std::int32_t number) {
        return number >= 0 && number < std::int32_t{quest_count};
    }
    static constexpr std::size_t heraldry_count = 40;
    static constexpr std::size_t quick_slot_count = 24;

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
        // How long the next charge has been coming back, in seconds, at the rate of a player without skills.
        float recharging = 0;
        // Steam release only: a spell or an ability in the player's book, which is not in the pack.
        bool learned = false;
        // Steam version only: its `PackSlot`, which no other item has. Empty until `rules::Inventory` gives it one.
        std::optional<std::uint16_t> slot{};
        // False for a find while the player does not see what it does: see `ItemRecord::needs_identifying`.
        bool identified = true;
        // Collector's Edition only: a second one of what the player already carried, which is in the junk.
        bool duplicate = false;

        bool operator==(const Carried&) const = default;
    };

    struct Topic {
        std::string word;
        bool asked = false;

        bool operator==(const Topic&) const = default;
    };

    // A player's history with the NPCs that run one script.
    struct DialogueState {
        // The 32 bits that their script stores about the player.
        std::uint32_t flags = 0;
        // What the player can ask them about, in the order learned.
        std::vector<Topic> topics;

        bool operator==(const DialogueState&) const = default;
    };

    // Collector's Edition only: what a use of a skill has tired the player by.
    struct Fatigue {
        std::int32_t points = 0;
        // How long the next point has been going off, in seconds.
        float clock = 0;

        bool operator==(const Fatigue&) const = default;
    };

    // A UUID, which the first save gives. Empty before.
    std::string id;
    std::string name;
    std::uint8_t race = 0;
    bool is_female = false;
    Look look;
    // A right-handed player is drawn mirrored.
    bool is_right_handed = false;
    // By slot, 0 for none, and below 0 while the quest for one is open. The scripts put the first class in slot 0,
    // another of the first four in slot 1, those of the second tier in slots 2 and 3 and one of the third in slot 4.
    std::array<std::int8_t, class_slots> classes{};
    // One bit for each.
    std::uint64_t heraldries = 0;
    // The rank of the offer of heraldries that an NPC has made and the player has not chosen from yet, 0 for none.
    std::int32_t heraldry_offer = 0;
    std::array<std::int16_t, attribute_count> attributes{};
    // The level of each skill that the player has, by skill number.
    std::map<std::uint8_t, std::int32_t> skills;
    // The experience gained towards the next level of a skill, by skill number.
    std::map<std::uint8_t, std::int32_t> skill_experience;
    std::int32_t level = 1;
    std::int32_t experience = 0;
    // Steam release only: the experience that has not been turned into skill points yet.
    std::int32_t bank = 0;
    // To spend: on anything in the Collector's Edition, on skills in the Steam release.
    std::int32_t points = 0;
    // The awards for the relics of segment 12 that the player has had, with those that gave nothing.
    std::int32_t relic_awards = 0;
    // Only the Steam release has these and mana.
    std::int32_t attribute_points = 0;
    std::int32_t hit_points = 0;
    std::int32_t mana = 0;
    // How long the next point of mana has been coming back, in seconds.
    float mana_clock = 0;
    std::int32_t gold = 0;
    // How long the player has held its breath, in seconds.
    float under_water_for = 0;
    StatusEffects status_effects;
    std::vector<Carried> carried;
    // The number of the item on each quick slot, 0 for none. The player need not carry that item any more. The
    // Collector's Edition has only the first 8 slots.
    std::array<std::int32_t, quick_slot_count> quick_slots{};
    // Whether the worn ranged weapon is in hand instead of the melee weapon.
    bool ranged_in_hand = false;
    // Collector's Edition only: the number of the item whose spell is ready, or was ready last. 0 for none.
    std::int32_t ready_spell = 0;
    bool spell_is_ready = false;
    std::array<std::int8_t, quest_count> quests{};
    // By script number.
    std::map<std::int32_t, DialogueState> dialogue_states;
    Fatigue identify_fatigue;
    Fatigue repair_fatigue;

    void add_heraldry(std::size_t number) { heraldries |= std::uint64_t{1} << number; }
    bool carries(std::int32_t item) const {
        return std::ranges::find(carried, item, &Carried::item) != carried.end();
    }
    bool wears(std::int32_t item) const {
        return std::ranges::any_of(carried, [&](const Carried& each) { return each.item == item && each.worn; });
    }
    // The index in `carried` of the item in this slot of Steam's pack.
    std::optional<std::size_t> place_in(std::uint16_t slot) const {
        const auto found = std::ranges::find(carried, slot, &Carried::slot);
        return found != carried.end() ? std::optional(static_cast<std::size_t>(found - carried.begin())) : std::nullopt;
    }
    // Adds `amount` of an identified item in full condition.
    void give(std::int32_t item, std::int32_t amount = 1, std::optional<ItemMake> make = std::nullopt) {
        give(Carried{item, amount, false, std::nullopt, std::move(make)});
    }
    // Adds an item that is not worn: to an unworn stack of the same make and in full condition, if there is one that
    // has no slot. In the Steam version `rules::Inventory::put_in_slots` comes after it.
    void give(Carried given) {
        given.slot.reset();
        const auto same = std::ranges::find_if(carried, [&](const Carried& each) {
            return each.item == given.item && !each.worn && !each.learned && !each.condition && !given.condition &&
                   !each.slot && each.make == given.make && each.identified == given.identified &&
                   each.duplicate == given.duplicate;
        });
        if (same != carried.end()) {
            same->amount += given.amount;
            same->spent += given.spent;
        } else {
            carried.push_back(std::move(given));
        }
    }
    // Removes one of the item, if the player has it.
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

// The index in the body table of a player character of this race and sex (1.5C `004d7e90`).
constexpr std::size_t player_body_type(std::size_t race, bool is_female) {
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

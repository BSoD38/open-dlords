#pragma once

#include "engine/data/source_id.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace odl::data {

enum Attribute : std::uint8_t { Strength, Intellect, Dexterity, Agility, Vitality, Honor, attribute_count };

enum class SkillGroup : std::uint8_t { Hidden, Weapons, Defence, Magic, Thief, General, Special, count };

struct Race {
    std::array<std::uint8_t, attribute_count> attributes{};
    // A positive value makes the attribute cheaper to raise, a negative value more expensive.
    std::array<std::int8_t, attribute_count> affinities{};
    // Magic, fire, petrification, poison, ice, gas.
    std::array<std::uint8_t, 6> resistances{};

    bool operator==(const Race&) const = default;
};

struct Skill {
    float price_factor = 1;
    // The prerequisite skill and its required level: 0 for none.
    std::uint8_t required_skill = 0;
    std::uint8_t required_level = 0;
    SkillGroup group = SkillGroup::Hidden;
    // Only the classes that list the skill may start it.
    bool is_class_only = false;
    // The first of the strings that describe it, counted from `skill_descriptions`. -1 for none, as in all of Steam.
    std::int16_t description = -1;

    bool operator==(const Skill&) const = default;
};

struct KitItem {
    std::uint16_t item = 0;
    // The quantity, or the number of charges. 0 for a single item that is not counted.
    std::int32_t amount = 0;
    // Steam release only: where the item is put. An equipment slot for a wearable item, a quick slot for a usable
    // one. -1 for neither: the item is only carried.
    std::int16_t placement = 0;

    bool operator==(const KitItem&) const = default;
};

struct CharacterClass {
    struct MinSkill {
        std::uint8_t skill = 0;
        std::uint8_t level = 0;

        bool operator==(const MinSkill&) const = default;
    };
    // A skill that the class learns for a fraction of its price.
    struct FavouredSkill {
        std::uint8_t skill = 0;
        float price_factor = 1;

        bool operator==(const FavouredSkill&) const = default;
    };

    std::array<std::uint8_t, attribute_count> min_attributes{};
    std::vector<MinSkill> min_skills;
    std::vector<FavouredSkill> favoured_skills;
    std::vector<std::uint8_t> skills;
    // The class's starting items, added to the common `kit` after the items in `removed_items` are removed from it.
    std::vector<KitItem> kit;
    std::vector<std::uint16_t> removed_items;
    // As that of a skill, counted from `class_descriptions`.
    std::int16_t description = -1;

    bool operator==(const CharacterClass&) const = default;
};

// The rules for creating and levelling up a player, which the importer takes from the game executable. The Steam
// release has the affinities but does not read them, and it has no per-skill prices and no class requirements.
struct CharacterRules {
    static constexpr std::string_view file_name = "character_rules.odl";
    static constexpr std::size_t race_count = 8;
    static constexpr std::size_t max_skills = 64;
    static constexpr std::size_t max_classes = 64;
    // Numbers of strings of the game.
    static constexpr std::int32_t class_descriptions = 8300;
    static constexpr std::int32_t skill_descriptions = 8500;

    SourceId source;
    std::array<Race, race_count> races;
    // On top of those of the race.
    std::array<std::int8_t, attribute_count> female_affinities{};
    std::vector<Skill> skills;
    // Skill numbers in the order the game lists them.
    std::vector<std::uint8_t> skill_order;
    std::vector<CharacterClass> classes;
    // The items that every new character is given.
    std::vector<KitItem> kit;

    static CharacterRules parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
    // Throws a FormatError for an invalid table.
    void require_sense() const;

    bool operator==(const CharacterRules&) const = default;
};

} // namespace odl::data

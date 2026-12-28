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
    // Each point makes the attribute cheaper to raise, and each below 0 dearer.
    std::array<std::int8_t, attribute_count> affinities{};
    // Magic, fire, petrification, poison, ice, gas.
    std::array<std::uint8_t, 6> resistances{};

    bool operator==(const Race&) const = default;
};

struct Skill {
    float price_factor = 1;
    // The skill that this one builds on, and the level of it that is asked for: 0 for none.
    std::uint8_t required_skill = 0;
    std::uint8_t required_level = 0;
    SkillGroup group = SkillGroup::Hidden;
    // Only the classes that list the skill may start it.
    bool of_classes = false;

    bool operator==(const Skill&) const = default;
};

// An item that a new member is given.
struct KitItem {
    std::uint16_t item = 0;
    // How many of it, or its charges: 0 for one of an item that is not counted.
    std::int32_t amount = 0;
    // The Steam release: where it is put, a place among what is worn for what can be worn and a quick slot
    // for what can be used. -1 for nowhere, so that it is carried and no more.
    std::int16_t placement = 0;

    bool operator==(const KitItem&) const = default;
};

struct CharacterClass {
    struct LeastSkill {
        std::uint8_t skill = 0;
        std::uint8_t level = 0;

        bool operator==(const LeastSkill&) const = default;
    };
    // A skill that the class learns at a part of its price.
    struct FavouredSkill {
        std::uint8_t skill = 0;
        float price_factor = 1;

        bool operator==(const FavouredSkill&) const = default;
    };

    std::array<std::uint8_t, attribute_count> least_attributes{};
    std::vector<LeastSkill> least_skills;
    std::vector<FavouredSkill> favoured_skills;
    std::vector<std::uint8_t> skills;
    // What a new member of the class is given on top of the kit of everyone, once it has taken off these
    // items of that kit.
    std::vector<KitItem> kit;
    std::vector<std::uint16_t> takes_off;

    bool operator==(const CharacterClass&) const = default;
};

// What the making and the growth of a member go by, which the importer takes from the game
// executable. The Steam release has the affinities and does not read them, and has neither prices
// of its own for a skill nor what a class asks for.
struct CharacterRules {
    static constexpr std::string_view file_name = "character_rules.odl";
    static constexpr std::size_t race_count = 8;
    static constexpr std::size_t max_skills = 64;
    static constexpr std::size_t max_classes = 64;

    SourceId source;
    std::array<Race, race_count> races;
    // On top of those of the race.
    std::array<std::int8_t, attribute_count> woman_affinities{};
    std::vector<Skill> skills;
    // The numbers of the skills as the game lists them.
    std::vector<std::uint8_t> skill_order;
    std::vector<CharacterClass> classes;
    // What every new member is given.
    std::vector<KitItem> kit;

    static CharacterRules parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
    // Throws a FormatError for a table that makes no sense.
    void require_sense() const;

    bool operator==(const CharacterRules&) const = default;
};

} // namespace odl::data

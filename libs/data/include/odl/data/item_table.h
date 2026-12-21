#pragma once

#include "odl/data/source_id.h"
#include "odl/formats/data_tables.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace odl::data {

// The item table, imported from the game executable, which builds it in code.
// Items are numbered from 1. Names come from iname.dat, not from here.
struct ItemTable {
    static constexpr std::string_view file_name = "items.odl";
    static constexpr std::size_t dvd_record_size = 204;
    static constexpr std::size_t steam_record_size = 236;

    SourceId source;
    std::size_t record_size = 0;
    std::size_t count = 0;
    std::vector<std::byte> records;

    std::span<const std::byte> record(std::size_t number) const;

    static ItemTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

// One item, decoded from either record layout. Numbers that name something (skills,
// effects, kinds) are indices into the game's string table; see docs/formats/item-table.md.
struct ItemRecord {
    enum Category : std::uint16_t {
        Special = 0,
        Weapon = 1,
        Utility = 2,
        Ammunition = 3,
        Armour = 4,
        Shield = 5,
        Key = 6,
        ArcaneSpell = 7,
        Potion = 8,
        Scroll = 9,
        Reagent = 10,
        Rune = 11,
        Crystal = 12,
        Food = 13,
        Gold = 14,
        Letter = 15,
        Light = 16,
        Jewellery = 17,
        Cargo = 18,
        Energy = 19,
        Tool = 20,
        NetherSpell = 21,
        RuneSpell = 22,
        ClassAbility = 23,
    };

    enum Flag : std::uint32_t {
        QuestItem = 0x1,
        AlwaysIdentified = 0x2,
        Stackable = 0x10,
        TwoHanded = 0x40,
        ShownOnCharacter = 0x200,
        HiddenFromTrade = 0x800,
        HasStrikeEffect = 0x10000,
        MagicWeaponUsableInMelee = 0x20000,
        BoundToOwner = 0x40000,
        NeverWears = 0x400000,
        CannotBePickedUp = 0x1000000,
        EndlessShopStock = 0x4000000,
    };

    struct HitEffect {
        std::uint16_t effect = 0;
        std::uint16_t chance = 0;
        std::uint16_t strength = 0;
    };

    std::uint16_t category = 0;
    std::uint16_t kind = 0;
    std::uint32_t flags = 0;
    std::uint32_t value = 0;
    float weight = 0;

    std::uint16_t stance = 0;
    std::uint16_t small_icon = 0;
    std::uint16_t icon = 0;
    std::uint16_t worn_icon = 0;
    // Zero only for item numbers the game leaves undefined.
    std::uint16_t world_model = 0;
    std::uint16_t body_variant = 0;
    std::uint16_t sound_class = 0;
    std::uint16_t blade_shape = 0;

    std::uint16_t identify_level = 0;
    std::uint16_t durability = 0;
    // Stack size or charges of a new item; the largest amount of a gold pile, whose
    // smallest amount is `value`.
    std::uint32_t quantity = 0;
    std::uint32_t charges_per_use = 0;
    float recharge_interval = 0;
    std::uint32_t pickup_text = 0;
    std::uint16_t pickup_trigger = 0;

    std::uint16_t skill = 0;
    std::uint16_t required_skill_level = 0;
    std::uint16_t required_strength = 0;
    // Magic Weaponry level a weapon's strike effect needs; the level of a lockpick.
    std::uint16_t level = 0;

    std::uint16_t invoke = 0;
    std::uint32_t use_effect = 0;
    std::uint16_t use_parameter = 0;
    std::uint32_t use_time_ms = 0;

    std::uint32_t reach = 0;
    std::uint32_t range = 0;
    formats::Dice damage;
    std::array<HitEffect, 4> hit_effects{};
    std::uint16_t strike_effect = 0;
    std::uint16_t charge_type = 0;
    std::uint16_t ammunition_kind = 0;
    std::uint16_t projectile_item = 0;
    std::uint16_t effective_against = 0;

    std::int16_t armour = 0;
    std::int16_t armour_bonus = 0;
    std::int16_t strike_bonus = 0;
    std::int16_t parry_bonus = 0;
    std::int16_t damage_bonus_percent = 0;
    // Added to the wielder's attack delay, so a negative number is faster.
    std::int16_t attack_delay = 0;
    std::int16_t influence_bonus = 0;
    std::array<std::uint8_t, 6> resistances{};
    float regeneration = 0;

    // Zero in an item from the DVD release, which has none of these.
    std::uint32_t cooldown_ms = 0;
    std::uint16_t quality = 0;
    std::uint16_t lowest_rolled_quality = 0;
    std::uint16_t mana_cost = 0;
    std::int16_t critical_bonus = 0;
    std::int16_t power_bonus = 0;

    static constexpr std::uint16_t rolled_quality = 6;

    bool exists() const { return world_model != 0; }
    bool has(Flag flag) const { return (flags & flag) != 0; }

    static ItemRecord parse(std::span<const std::byte> record);
};

} // namespace odl::data

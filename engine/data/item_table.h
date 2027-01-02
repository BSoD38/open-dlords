#pragma once

#include "engine/data/source_id.h"
#include "engine/formats/data_tables.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace odl::data {

// One item record, with the same layout for every release. Numbers that name something (skills, spells, effects,
// kinds) index the lists of the install the item was imported from; see docs/formats/tables/item-table.md.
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
        OffHand = 0x20,
        TwoHanded = 0x40,
        ShownOnCharacter = 0x200,
        HiddenFromTrade = 0x800,
        HasStrikeEffect = 0x10000,
        MagicWeaponUsableInMelee = 0x20000,
        BoundToOwner = 0x40000,
        WornInPlaceOfHair = 0x80000,
        ConsumedWhenPickedUp = 0x100000,
        ExemptFromDuplicateCheck = 0x200000,
        NeverWears = 0x400000,
        ReflectsProjectiles = 0x800000,
        NotPickable = 0x1000000,
        FemaleOnly = 0x2000000,
        EndlessShopStock = 0x4000000,
    };

    enum AttackFlag : std::uint32_t {
        Bite = 0x4,
        Claw = 0x8,
        Axe = 0x100,
    };

    // The Steam Edition uses AttackSpell for every spell and has no 5, 6 or 8.
    enum UseEffect : std::uint32_t {
        RestoreHealth = 1,
        AttackSpell = 4,
        EnchantHeldWeapon = 5,
        OtherSpell = 6,
        Cure = 7,
        Revive = 8,
        // Collector's Edition: refills every other crystal carried. Steam Edition: all mana.
        RestoreMagic = 9,
        RestoreMana = 10,
    };

    struct HitEffect {
        std::uint16_t effect = 0;
        std::uint16_t chance = 0;
        std::uint16_t strength = 0;

        bool operator==(const HitEffect&) const = default;
    };

    std::uint16_t category = 0;
    std::uint16_t kind = 0;
    std::uint32_t flags = 0;
    std::uint32_t attack_flags = 0;

    std::uint32_t value = 0;
    float weight = 0;
    // Stack size or charges of a new item; the largest amount of a gold pile, whose
    // smallest amount is `value`.
    std::uint32_t quantity = 0;
    std::uint32_t charges_per_use = 0;
    float recharge_seconds = 0;
    std::uint16_t durability = 0;
    std::uint16_t identify_level = 0;

    std::uint16_t stance = 0;
    std::uint16_t small_icon = 0;
    std::uint16_t icon = 0;
    std::uint16_t worn_icon = 0;
    // Zero only for item numbers the game leaves undefined.
    std::uint16_t world_model = 0;
    std::uint16_t body_variant = 0;
    std::uint16_t sound_class = 0;
    std::uint16_t blade_shape = 0;

    std::uint32_t pickup_text = 0;
    std::uint16_t pickup_trigger = 0;

    std::uint16_t skill = 0;
    std::uint16_t required_skill_level = 0;
    std::uint16_t required_strength = 0;
    // Magic Weaponry level a weapon's strike effect needs; the level of a lockpick.
    std::uint16_t level = 0;

    static constexpr std::uint16_t as_horn = 1;
    static constexpr std::uint16_t by_charges = 2;
    // `as_horn` for Galdryn's Horn, which casts nothing (`simulation::Simulation::use_item`). `by_charges` for an item
    // that takes a charge at each use, whatever the skills of the user.
    std::uint16_t invoke = 0;
    std::uint32_t use_effect = 0;
    std::uint16_t use_parameter = 0;
    std::uint32_t use_time_ms = 0;
    std::uint32_t cooldown_ms = 0;
    std::uint16_t mana_cost = 0;

    std::uint32_t reach = 0;
    std::uint32_t medium_range = 0;
    std::uint32_t range = 0;
    formats::Dice damage{};
    std::array<HitEffect, 4> hit_effects{};
    std::uint16_t strike_effect = 0;
    std::uint16_t charge_type = 0;
    std::uint16_t ammunition_kind = 0;
    std::uint16_t projectile_item = 0;
    std::uint16_t accuracy = 0;
    std::uint16_t effective_against = 0;

    std::int16_t armour = 0;
    std::int16_t armour_bonus = 0;
    std::int16_t strike_bonus = 0;
    std::int16_t parry_bonus = 0;
    std::int16_t damage_bonus_percent = 0;
    // Added to the wielder's attack delay, so a negative number is faster.
    std::int16_t attack_delay = 0;
    std::int16_t influence_bonus = 0;
    std::int16_t critical_bonus = 0;
    std::int16_t power_bonus = 0;
    std::array<std::uint8_t, 6> resistances{};
    // Seconds per health point; zero for none.
    float regeneration_seconds = 0;

    std::uint16_t quality = 0;
    std::uint16_t min_rolled_quality = 0;

    static constexpr std::uint16_t rolled_quality = 6;

    // The natural attacks of creatures exist too, and have no model.
    bool exists() const { return *this != ItemRecord{}; }
    bool has(Flag flag) const { return (flags & flag) != 0; }
    bool has(AttackFlag flag) const { return (attack_flags & flag) != 0; }
    // Whether the player finds it without seeing what it does, until it is identified.
    bool needs_identifying() const {
        return (identify_level > 0 || quality == rolled_quality) && !has(AlwaysIdentified);
    }

    bool operator==(const ItemRecord&) const = default;
};

// The item table, which the importer takes from the game executable.
// Items are numbered from 1. Names come from iname.dat, not from here.
struct ItemTable {
    static constexpr std::string_view file_name = "items.odl";

    SourceId source;
    std::vector<ItemRecord> items;

    std::size_t count() const { return items.size(); }
    const ItemRecord& item(std::size_t number) const;
    // The number of a record of this table, and 0 for a record that is not in it.
    std::size_t number_of(const ItemRecord& item) const;

    static ItemTable parse(std::span<const std::byte> file);
    std::vector<std::byte> serialize() const;
};

} // namespace odl::data

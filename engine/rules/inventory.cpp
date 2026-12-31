#include "engine/rules/inventory.h"

#include "engine/rules/status_effects.h"
#include "engine/rules/combat.h"
#include "engine/rules/dice.h"

#include <algorithm>
#include <optional>
#include <type_traits>
#include <utility>

namespace odl::rules {

using data::Character;
using data::ItemRecord;
using Carried = Character::Carried;

namespace {

constexpr std::uint16_t melee_weapon = 0;
constexpr std::uint16_t thrown_weapon = 1;
constexpr std::uint16_t magic_weapon = 3;

const ItemRecord* record_of(const Carried& carried, const data::ItemTable& items) {
    const bool known = carried.item > 0 && static_cast<std::size_t>(carried.item) <= items.count();
    return known ? &items.item(static_cast<std::size_t>(carried.item)) : nullptr;
}

bool is_for_melee(const ItemRecord& weapon) {
    return weapon.kind == melee_weapon ||
           (weapon.kind == magic_weapon && weapon.has(ItemRecord::MagicWeaponUsableInMelee));
}

template <typename Item>
struct Hands {
    Item* main = nullptr;
    Item* second = nullptr;
    // Worn, but only in hand while `Character::ranged_in_hand` is set.
    Item* ranged = nullptr;
};

// The worn weapons. The melee weapon that comes first in `carried` is the one in the main hand.
template <typename Player>
auto hands_of(Player& player, const data::ItemTable& items) {
    Hands<std::remove_reference_t<decltype(player.carried.front())>> hands;
    for (auto& carried : player.carried) {
        const auto* item = carried.worn ? record_of(carried, items) : nullptr;
        if (item == nullptr || item->category != ItemRecord::Weapon) {
            continue;
        }
        auto*& hand = !is_for_melee(*item) ? hands.ranged : hands.main == nullptr ? hands.main : hands.second;
        hand = hand != nullptr ? hand : &carried;
    }
    return hands;
}

int charges_of_a_use(const ItemRecord& item) { return std::max(static_cast<int>(item.charges_per_use), 1); }

void remove(Carried*& worn) {
    if (worn != nullptr) {
        worn->worn = false;
        worn = nullptr;
    }
}

// Items with the same `number` share a place on the body, which has room for `room` of them.
struct PlaceOnBody {
    int number = 0;
    int room = 1;
};

std::optional<PlaceOnBody> place_on_body(const ItemRecord& item, bool steam_version) {
    constexpr int shields = 100;
    constexpr int jewellery = 200;
    constexpr std::uint16_t trinket = 0;
    constexpr std::uint16_t ring = 1;
    constexpr std::uint16_t torso = 0;
    constexpr std::uint16_t robes = 2;
    constexpr std::uint16_t shoulder_pair = 7;
    constexpr std::uint16_t right_shoulder = 9;
    switch (item.category) {
    case ItemRecord::Armour:
        if (steam_version && item.kind == robes) {
            return PlaceOnBody{torso};
        }
        if (steam_version && item.kind >= shoulder_pair && item.kind <= right_shoulder) {
            return PlaceOnBody{shoulder_pair};
        }
        return PlaceOnBody{item.kind};
    case ItemRecord::Shield: return PlaceOnBody{shields};
    case ItemRecord::Jewellery:
        if (item.kind == trinket) {
            return steam_version ? std::nullopt : std::optional(PlaceOnBody{jewellery + trinket, 2});
        }
        return PlaceOnBody{jewellery + item.kind, item.kind != ring ? 1 : steam_version ? 2 : 4};
    default: return std::nullopt;
    }
}

} // namespace

int skill_of(const Character& character, int skill) {
    const auto has = character.skills.find(static_cast<std::uint8_t>(skill));
    return has != character.skills.end() ? has->second : 0;
}

bool has_heraldry(const Character& character, int number) {
    return character.hit_points > 0 && (character.heraldries >> number & 1U) != 0;
}

const Carried* carried_in_hand(const Character& character, const data::ItemTable& items) {
    const auto hands = hands_of(character, items);
    return character.ranged_in_hand && hands.ranged != nullptr ? hands.ranged : hands.main;
}

const Carried* carried_in_second_hand(const Character& character, const data::ItemTable& items) {
    return hands_of(character, items).second;
}

const ItemRecord* weapon_in_hand(const Character& character, const data::ItemTable& items) {
    const auto* held = carried_in_hand(character, items);
    return held != nullptr ? record_of(*held, items) : nullptr;
}

const ItemRecord* melee_weapon_of(const Character& character, const data::ItemTable& items) {
    const auto* held = hands_of(character, items).main;
    return held != nullptr ? record_of(*held, items) : nullptr;
}

bool holds_ranged_weapon(const Character& character, const data::ItemTable& items) {
    const auto* weapon = weapon_in_hand(character, items);
    return weapon != nullptr && !is_for_melee(*weapon);
}

std::uint16_t missile_in_hand(const Character& character, const data::ItemTable& items) {
    constexpr std::uint16_t bow = 2;
    const auto* held = carried_in_hand(character, items);
    const auto* weapon = weapon_in_hand(character, items);
    if (weapon == nullptr || (weapon->kind != thrown_weapon && weapon->kind != bow)) {
        return 0;
    }
    const auto item =
        weapon->kind == thrown_weapon ? static_cast<std::uint16_t>(held->item) : weapon->projectile_item;
    return item <= items.count() ? item : std::uint16_t{0};
}

std::uint8_t weapon_stance(const Character& character, const data::ItemTable& items, int kung_fu) {
    constexpr std::uint8_t fists = 0;
    constexpr std::uint8_t two_daggers = 3;
    constexpr std::uint8_t fists_of_kung_fu = 6;
    constexpr std::uint16_t stance_count = 7;
    const auto hands = hands_of(character, items);
    if (hands.main == nullptr) {
        return skill_of(character, kung_fu) > 0 ? fists_of_kung_fu : fists;
    }
    if (hands.second != nullptr && record_of(*hands.second, items)->has(ItemRecord::ShownOnCharacter)) {
        return two_daggers;
    }
    const auto stance = record_of(*hands.main, items)->stance;
    return stance < stance_count ? static_cast<std::uint8_t>(stance) : fists;
}

int attribute_in_use(const Character& character, data::Attribute attribute) {
    // The kinds of the attribute bonuses begin at 1, in the order of the attributes.
    const int kind = attribute + 1;
    int value = character.attributes[attribute];
    for (const auto& carried : character.carried) {
        if (carried.worn && carried.make) {
            value += carried.make->bonus(kind);
        }
    }
    return value;
}

const ItemRecord* Inventory::item_at(const Character& character, std::size_t place) const {
    return place < character.carried.size() ? record_of(character.carried[place], *items_) : nullptr;
}

bool Inventory::can_put_on(const Character& character, std::size_t place, Hand hand) const {
    constexpr int two_hand = 7;
    constexpr int dual_weapon = 8;
    constexpr int throwing = 9;
    constexpr int bow = 10;
    constexpr int shield = 16;
    constexpr int dual_two_hand = 49;
    constexpr std::uint16_t belt = 2;
    constexpr std::uint16_t bracers = 4;
    const auto* item = item_at(character, place);
    if (item == nullptr || character.carried[place].worn ||
        (item->category != ItemRecord::Weapon && !place_on_body(*item, steam_version_))) {
        return false;
    }
    if (!steam_version_) {
        return hand == Hand::Main;
    }
    const auto has_skill = [&](int skill) { return skill_of(character, skill) > 0; };
    const bool has_its_skill = item->skill == 0 || has_skill(item->skill);
    const bool in_two_hands = item->has(ItemRecord::TwoHanded);
    if (item->has(ItemRecord::FemaleOnly) && !character.is_female) {
        return false;
    }
    if (hand == Hand::Second) {
        const auto* main = hands_of(character, *items_).main;
        if (item->category != ItemRecord::Weapon || item->kind != melee_weapon || main == nullptr ||
            (!in_two_hands && record_of(*main, *items_)->has(ItemRecord::TwoHanded))) {
            return false;
        }
        return has_skill(dual_two_hand) ||
               (item->has(ItemRecord::OffHand) && !in_two_hands && has_skill(dual_weapon));
    }
    switch (item->category) {
    case ItemRecord::Weapon:
        if (!is_for_melee(*item)) {
            return has_skill(item->kind == thrown_weapon ? throwing : bow);
        }
        return item->kind == magic_weapon || (has_its_skill && (!in_two_hands || has_skill(two_hand)));
    case ItemRecord::Shield: return has_skill(shield);
    case ItemRecord::Jewellery: return has_its_skill || (item->kind != belt && item->kind != bracers);
    default: return has_its_skill;
    }
}

void Inventory::put_on(Character& character, std::size_t place, Hand hand) const {
    if (!can_put_on(character, place, hand)) {
        return;
    }
    const auto& item = *item_at(character, place);
    // An item that comes in numbers, as thrown weapons do, is worn as a whole stack.
    if (auto& stack = character.carried[place]; stack.amount > 1 && item.quantity <= 1) {
        auto one = stack;
        one.amount = 1;
        one.spent = std::min(stack.spent, static_cast<int>(item.quantity));
        stack.spent -= one.spent;
        --stack.amount;
        ++place;
        character.carried.insert(character.carried.begin() + static_cast<std::ptrdiff_t>(place), std::move(one));
    }
    if (item.category == ItemRecord::Weapon) {
        put_on_weapon(character, place, hand);
        limit_health_and_mana(character);
        return;
    }
    if (steam_version_ && item.category == ItemRecord::Shield) {
        auto hands = hands_of(character, *items_);
        remove(hands.second);
        if (hands.main != nullptr && record_of(*hands.main, *items_)->has(ItemRecord::TwoHanded)) {
            remove(hands.main);
        }
    }
    const auto on_body = *place_on_body(item, steam_version_);
    int there = 0;
    for (auto& carried : character.carried) {
        const auto* worn = carried.worn ? record_of(carried, *items_) : nullptr;
        const auto its_place = worn != nullptr ? place_on_body(*worn, steam_version_) : std::nullopt;
        // The first ones worn stay, and the last one makes room.
        if (its_place && its_place->number == on_body.number && ++there >= on_body.room) {
            carried.worn = false;
        }
    }
    character.carried[place].worn = true;
    limit_health_and_mana(character);
}

void Inventory::put_on_weapon(Character& character, std::size_t place, Hand hand) const {
    // Skills and weapon classes of the Collector's Edition.
    constexpr int light_dual = 7;
    constexpr int medium_dual = 8;
    constexpr std::uint16_t light = 2;
    constexpr std::uint16_t medium = 3;
    auto& own = character.carried[place];
    const auto& weapon = *record_of(own, *items_);
    auto [main, second, ranged] = hands_of(character, *items_);
    const auto take_off_shield = [&] {
        for (auto& carried : character.carried) {
            const auto* item = record_of(carried, *items_);
            carried.worn = carried.worn && (item == nullptr || item->category != ItemRecord::Shield);
        }
    };
    if (!is_for_melee(weapon)) {
        remove(ranged);
        if (!steam_version_) {
            remove(second);
            character.ranged_in_hand = main == nullptr;
        }
        own.worn = true;
        return;
    }
    if (weapon.has(ItemRecord::TwoHanded) && hand == Hand::Main) {
        remove(main);
        remove(second);
        if (steam_version_) {
            take_off_shield();
        }
    }
    if (!steam_version_ && main != nullptr && weapon.kind == melee_weapon && skill_of(character, light_dual) > 0) {
        const auto& held = *record_of(*main, *items_);
        const bool can_pair_medium = skill_of(character, medium_dual) > 0;
        if (held.has(ItemRecord::TwoHanded)) {
            remove(main);
        } else if (weapon.skill == light || (weapon.skill == medium && can_pair_medium)) {
            hand = Hand::Second;
        } else if (!can_pair_medium && held.kind == melee_weapon && held.skill == light) {
            remove(second);
            remove(ranged);
            second = std::exchange(main, nullptr);
        }
    }
    if (hand == Hand::Second) {
        remove(second);
        if (steam_version_) {
            take_off_shield();
        } else {
            remove(ranged);
        }
        second = &own;
    } else {
        remove(main);
        main = &own;
    }
    own.worn = true;
    if (!steam_version_) {
        character.ranged_in_hand = false;
    }
    if (second != nullptr && second < main) {
        std::swap(*main, *second);
    }
}

void Inventory::take_off(Character& character, std::size_t place) const {
    const auto* item = item_at(character, place);
    if (item == nullptr) {
        return;
    }
    character.carried[place].worn = false;
    if (item->category == ItemRecord::Weapon) {
        const auto hands = hands_of(character, *items_);
        character.ranged_in_hand =
            hands.ranged != nullptr && (steam_version_ ? character.ranged_in_hand : hands.main == nullptr);
    }
    limit_health_and_mana(character);
}

void Inventory::swap_weapons(Character& character) const {
    const auto hands = hands_of(character, *items_);
    // The Steam release does not swap the ranged weapon for bare hands.
    if (hands.ranged != nullptr && (!steam_version_ || !character.ranged_in_hand || hands.main != nullptr)) {
        character.ranged_in_hand = !character.ranged_in_hand;
    }
}

void Inventory::limit_health_and_mana(Character& character) const {
    const CombatRules rules(steam_version_);
    character.hit_points = std::min(character.hit_points, rules.max_hit_points(character));
    character.mana = std::min(character.mana, rules.max_mana(character));
}

bool Inventory::can_use(const Character& character, std::size_t place) const {
    const auto* item = item_at(character, place);
    if (item == nullptr || character.carried[place].cooldown > 0.0F) {
        return false;
    }
    const bool fills_crystals = !steam_version_ && item->use_effect == ItemRecord::RestoreMagic;
    if (fills_crystals || takes_a_charge(*item)) {
        const auto& carried = character.carried[place];
        const int needed = fills_crystals ? charges_of_a_use(*item) : 1;
        if (carried.amount * static_cast<int>(item->quantity) - carried.spent < needed) {
            return false;
        }
    }
    const bool restores_mana =
        item->use_effect == ItemRecord::RestoreMagic || item->use_effect == ItemRecord::RestoreMana;
    return item->use_effect == ItemRecord::RestoreHealth || item->use_effect == ItemRecord::Cure || fills_crystals ||
           (steam_version_ && restores_mana);
}

// 1.5C `00422c30`.
bool Inventory::takes_a_charge(const ItemRecord& item) const {
    return !steam_version_ && item.invoke == ItemRecord::by_charges;
}

void Inventory::fill_other_crystals(Character& character, std::size_t place) const {
    const auto own = character.carried[place].item;
    for (auto& carried : character.carried) {
        const auto* item = record_of(carried, *items_);
        if (item != nullptr && item->category == ItemRecord::Crystal && carried.item != own) {
            carried.spent = 0;
        }
    }
    character.carried[place].spent += charges_of_a_use(*item_at(character, place));
}

float Inventory::use(Character& character, std::size_t place, std::minstd_rand& random) const {
    constexpr int alchemist = 10;
    constexpr float busy = 1.8F;
    constexpr float busy_with_a_crystal = 1.5F;
    constexpr float busy_with_the_crystals = 2.75F;
    const auto& item = *item_at(character, place);
    if (!steam_version_ && item.use_effect == ItemRecord::RestoreMagic) {
        fill_other_crystals(character, place);
        return busy_with_the_crystals;
    }
    const StatusRules status_rules(steam_version_);
    if (item.use_effect == ItemRecord::Cure) {
        status_rules.cure(character.status_effects, {.is_player = true, .hit_points = character.hit_points},
                          static_cast<Cure>(item.use_parameter));
    } else {
        const CombatRules rules(steam_version_);
        const bool heals = item.use_effect == ItemRecord::RestoreHealth;
        const int max_points = heals ? rules.max_hit_points(character) : rules.max_mana(character);
        int amount = item.use_parameter;
        if (amount == 0) {
            amount = max_points;
        } else if (steam_version_) {
            const int min_percent = !heals ? 35 : amount <= 50 ? 15 : amount <= 250 ? 35 : 50;
            amount = std::max(amount, max_points * min_percent / 100);
        }
        if ((character.heraldries >> alchemist & 1U) != 0) {
            amount += amount / 10 + below(random, 2);
        }
        amount = heals ? status_rules.healed(character.status_effects, amount, random) : amount;
        auto& restored = heals ? character.hit_points : character.mana;
        restored = std::min(restored + amount, std::max(max_points, restored));
    }
    auto& carried = character.carried[place];
    carried.cooldown = static_cast<float>(item.cooldown_ms) / 1000.0F;
    if (takes_a_charge(item)) {
        ++carried.spent;
    } else if (item.category != ItemRecord::Crystal && --carried.amount <= 0) {
        character.carried.erase(character.carried.begin() + static_cast<std::ptrdiff_t>(place));
    }
    return item.use_effect == ItemRecord::RestoreMagic ? busy_with_a_crystal : busy;
}

} // namespace odl::rules

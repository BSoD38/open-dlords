#include "engine/rules/inventory.h"

#include "engine/rules/status_effects.h"
#include "engine/rules/combat.h"
#include "engine/rules/dice.h"
#include "engine/rules/growth.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <type_traits>
#include <utility>

namespace odl::rules {

using data::Character;
using data::ItemRecord;
using data::PackSlot;
using Carried = Character::Carried;

namespace {

constexpr std::uint16_t melee_weapon = 0;
constexpr std::uint16_t thrown_weapon = 1;
constexpr std::uint16_t magic_weapon = 3;

// Kinds of jewellery.
constexpr std::uint16_t trinket = 0;
constexpr std::uint16_t ring = 1;
constexpr std::uint16_t belt = 2;

// A skill of the Steam version: the second hand can hold any melee weapon.
constexpr int dual_two_hand = 49;

// Skills of the Collector's Edition.
constexpr int repair = 21;
constexpr int identifying = 28;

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

// The worn weapons. Without a slot, the melee weapon that comes first in `carried` is the one in the main hand.
template <typename Player>
auto hands_of(Player& player, const data::ItemTable& items) {
    Hands<std::remove_reference_t<decltype(player.carried.front())>> hands;
    for (auto& carried : player.carried) {
        const auto* item = carried.worn ? record_of(carried, items) : nullptr;
        if (item == nullptr || item->category != ItemRecord::Weapon) {
            continue;
        }
        const bool is_second = hands.main != nullptr || carried.slot == PackSlot::SecondHand;
        auto*& hand = !is_for_melee(*item) ? hands.ranged : is_second ? hands.second : hands.main;
        hand = hand != nullptr ? hand : &carried;
    }
    return hands;
}

int charge_cost(const ItemRecord& item) { return std::max(static_cast<int>(item.charges_per_use), 1); }

void remove(Carried*& worn) {
    if (worn != nullptr) {
        worn->worn = false;
        worn = nullptr;
    }
}

// Collector's Edition: items with the same `number` share a place on the body, which has room for `room` of them.
struct PlaceOnBody {
    int number = 0;
    int room = 1;
};

std::optional<PlaceOnBody> place_on_body(const ItemRecord& item) {
    constexpr int shields = 100;
    constexpr int jewellery = 200;
    switch (item.category) {
    case ItemRecord::Armour: return PlaceOnBody{item.kind};
    case ItemRecord::Shield: return PlaceOnBody{shields};
    case ItemRecord::Jewellery:
        return PlaceOnBody{jewellery + item.kind, item.kind == trinket ? 2 : item.kind == ring ? 4 : 1};
    default: return std::nullopt;
    }
}

// The slot of Steam's pack that an item is worn in (`004f9ba0`). `wanted` chooses between the two rings, and between
// the hands for a weapon that can be in the second one. With `any_second_weapon` every melee weapon can.
std::optional<std::uint16_t> worn_slot(const ItemRecord& item, std::optional<std::uint16_t> wanted,
                                       bool any_second_weapon) {
    constexpr std::array<std::uint16_t, 10> armour_places{
        PackSlot::Torso,  PackSlot::Trousers, PackSlot::Torso,     PackSlot::Gloves,    PackSlot::Boots,
        PackSlot::Helmet, PackSlot::Hair,     PackSlot::Shoulders, PackSlot::Shoulders, PackSlot::Shoulders};
    constexpr std::uint16_t necklace = 3;
    constexpr std::uint16_t bracers = 4;
    switch (item.category) {
    case ItemRecord::Weapon:
        if (!is_for_melee(item)) {
            return PackSlot::Ranged;
        }
        return wanted == PackSlot::SecondHand && item.kind == melee_weapon &&
                       (any_second_weapon || item.has(ItemRecord::OffHand))
                   ? PackSlot::SecondHand
                   : PackSlot::MainHand;
    case ItemRecord::Shield: return PackSlot::SecondHand;
    case ItemRecord::Armour:
        return item.kind < armour_places.size() ? std::optional(armour_places[item.kind]) : std::nullopt;
    case ItemRecord::Jewellery:
        switch (item.kind) {
        case ring: return wanted == PackSlot::SecondRing ? PackSlot::SecondRing : PackSlot::FirstRing;
        case belt: return PackSlot::Belt;
        case necklace: return PackSlot::Necklace;
        case bracers: return PackSlot::Bracers;
        default: return std::nullopt;
        }
    default: return std::nullopt;
    }
}

struct SlotRange {
    std::uint16_t first = 0;
    std::uint16_t size = 20;
};

SlotRange bag_of(const ItemRecord& item) {
    switch (item.category) {
    case ItemRecord::Weapon:
    case ItemRecord::Utility:
    case ItemRecord::Ammunition: return {PackSlot::Weapons};
    case ItemRecord::Armour:
    case ItemRecord::Shield: return {PackSlot::Armour};
    case ItemRecord::Jewellery: return {item.kind == belt ? PackSlot::Armour : PackSlot::Jewellery};
    case ItemRecord::ArcaneSpell:
    case ItemRecord::Potion:
    case ItemRecord::Scroll:
    case ItemRecord::Crystal:
    case ItemRecord::Food:
    case ItemRecord::Light:
    case ItemRecord::Tool:
    case ItemRecord::NetherSpell:
    case ItemRecord::RuneSpell: return {PackSlot::Potions};
    case ItemRecord::Special:
    case ItemRecord::Key:
    case ItemRecord::Letter: return {PackSlot::Keys};
    case ItemRecord::Reagent: return {PackSlot::Reagents, PackSlot::Runes - PackSlot::Reagents};
    case ItemRecord::Rune: return {PackSlot::Runes, PackSlot::Count - PackSlot::Runes};
    default: return {PackSlot::Junk};
    }
}

SlotRange spellbook_group(const ItemRecord& item) {
    constexpr std::uint16_t size = 40;
    switch (item.category) {
    case ItemRecord::ArcaneSpell: return {PackSlot::ArcaneSpells, size};
    case ItemRecord::Crystal: return {PackSlot::Crystals, size};
    case ItemRecord::NetherSpell: return {PackSlot::NetherSpells, size};
    case ItemRecord::RuneSpell: return {PackSlot::RuneSpells, size};
    default: return {PackSlot::Abilities, size};
    }
}

std::optional<std::uint16_t> first_free(const Character& character, const SlotRange& range) {
    for (std::uint16_t slot = range.first; slot < range.first + range.size; ++slot) {
        if (!character.place_in(slot)) {
            return slot;
        }
    }
    return std::nullopt;
}

// A weapon to throw is one item, whatever its amount says.
bool is_stack(const Carried& carried, const ItemRecord& item) {
    const bool is_thrown = item.category == ItemRecord::Weapon && item.kind == thrown_weapon;
    return carried.amount > 1 && !item.has(ItemRecord::Stackable) && !is_thrown;
}

Carried split_from_stack(Carried& stack, const ItemRecord& item) {
    auto one = stack;
    one.amount = 1;
    one.spent = std::min(stack.spent, static_cast<int>(item.quantity));
    stack.spent -= one.spent;
    --stack.amount;
    return one;
}

} // namespace

bool recognises(const Character& character, const data::ItemTable& items, std::int32_t item) {
    const auto* record = record_of({item}, items);
    if (record == nullptr || !record->needs_identifying()) {
        return true;
    }
    return record->quality != ItemRecord::rolled_quality &&
           std::ranges::any_of(character.carried,
                               [&](const Carried& each) { return each.item == item && each.identified; });
}

void recover_from_fatigue(Character& character, float seconds) {
    constexpr float seconds_per_hour = 3600.0F;
    const auto rest = [&](Character::Fatigue& fatigue, int points_per_hour) {
        if (fatigue.points <= 0 || points_per_hour <= 0) {
            return;
        }
        fatigue.clock += seconds;
        const float seconds_per_point = seconds_per_hour / static_cast<float>(points_per_hour);
        const float gone = std::floor(fatigue.clock / seconds_per_point);
        fatigue.clock -= gone * seconds_per_point;
        fatigue.points -= static_cast<int>(gone);
        if (fatigue.points <= 0) {
            fatigue = {};
        }
    };
    rest(character.repair_fatigue, 10 * skill_of(character, repair));
    rest(character.identify_fatigue, 5 * (skill_of(character, identifying) + 1));
}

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

const Carried* second_hand_item(const Character& character, const data::ItemTable& items) {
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
    const auto* first = hands.main != nullptr ? hands.main : hands.second;
    if (first == nullptr) {
        return skill_of(character, kung_fu) > 0 ? fists_of_kung_fu : fists;
    }
    if (hands.second != nullptr && record_of(*hands.second, items)->has(ItemRecord::ShownOnCharacter)) {
        return two_daggers;
    }
    const auto stance = record_of(*first, items)->stance;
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

std::optional<std::uint16_t> Inventory::free_slot(const Character& character, const Carried& carried) const {
    const auto* item = record_of(carried, *items_);
    const auto range = item == nullptr ? SlotRange{PackSlot::Junk}
                       : carried.learned ? spellbook_group(*item)
                                         : bag_of(*item);
    auto slot = first_free(character, range);
    if (!slot && range.first < PackSlot::Helmet) {
        slot = first_free(character, {PackSlot::Junk});
        slot = slot ? slot : first_free(character, {PackSlot::Weapons, PackSlot::Helmet});
    }
    return slot;
}

std::vector<Carried> Inventory::put_in_slots(Character& character) const {
    std::vector<Carried> left_over;
    auto& all = character.carried;
    for (std::size_t place = 0; steam_version_ && place < all.size();) {
        auto& own = all[place];
        if (own.slot) {
            ++place;
            continue;
        }
        const auto* item = record_of(own, *items_);
        const auto at_own_place = all.begin() + static_cast<std::ptrdiff_t>(place);
        if (own.worn) {
            const bool any_second_weapon = skill_of(character, dual_two_hand) > 0;
            auto slot = item != nullptr ? worn_slot(*item, std::nullopt, any_second_weapon) : std::nullopt;
            if (slot && character.place_in(*slot)) {
                // The second ring and the second hand come after the first.
                slot = worn_slot(*item, static_cast<std::uint16_t>(*slot + 1), any_second_weapon);
            }
            own.slot = slot && !character.place_in(*slot) ? slot : std::nullopt;
            own.worn = own.slot.has_value();
        }
        const bool stacks = item == nullptr || item->has(ItemRecord::Stackable);
        if (!own.slot && stacks && !own.learned) {
            const auto same = std::ranges::find_if(
                all, [&](const Carried& each) { return each.slot && !each.learned && each.item == own.item; });
            if (same != all.end()) {
                same->amount += own.amount;
                same->spent += own.spent;
                all.erase(at_own_place);
                continue;
            }
        }
        if (!own.slot) {
            own.slot = free_slot(character, own);
        }
        if (!own.slot && !own.learned) {
            left_over.push_back(std::move(own));
            all.erase(at_own_place);
            continue;
        }
        if (item != nullptr && is_stack(own, *item)) {
            auto one = split_from_stack(own, *item);
            own.slot.reset();
            own.worn = false;
            all.insert(at_own_place, std::move(one));
        }
        ++place;
    }
    return left_over;
}

bool Inventory::set_duplicates_aside(Character& character) const {
    const auto is_single_copy_item = [](const ItemRecord& item) {
        const bool is_single_category = item.category == ItemRecord::Weapon || item.category == ItemRecord::Armour ||
                                        item.category == ItemRecord::Shield || item.category == ItemRecord::Jewellery ||
                                        item.category == ItemRecord::Key;
        return is_single_category && !item.has(ItemRecord::Stackable) &&
               !item.has(ItemRecord::ExemptFromDuplicateCheck);
    };
    bool any = false;
    auto& all = character.carried;
    for (std::size_t place = 0; !steam_version_ && place < all.size(); ++place) {
        const auto* item = record_of(all[place], *items_);
        if (item == nullptr || item->has(ItemRecord::Stackable)) {
            continue;
        }
        if (is_stack(all[place], *item)) {
            auto rest = all[place];
            all[place] = split_from_stack(rest, *item);
            rest.worn = false;
            all.insert(all.begin() + static_cast<std::ptrdiff_t>(place) + 1, std::move(rest));
        }
        auto& own = all[place];
        if (own.worn || own.duplicate || !is_single_copy_item(*item)) {
            continue;
        }
        for (std::size_t other = 0; other < all.size() && !own.duplicate; ++other) {
            const auto& each = all[other];
            own.duplicate = each.item == own.item && !each.duplicate && (each.worn || other < place);
        }
        any = any || own.duplicate;
    }
    return any;
}

bool Inventory::keep_duplicate(Character& character, std::size_t place) const {
    auto& own = character.carried.at(place);
    const bool has_another = std::ranges::any_of(
        character.carried, [&](const Carried& each) { return each.item == own.item && !each.duplicate; });
    if (!own.duplicate || has_another) {
        return false;
    }
    own.duplicate = false;
    return true;
}

std::optional<Carried> Inventory::discard_duplicate(Character& character) const {
    constexpr std::ptrdiff_t max_duplicates = 18;
    auto& all = character.carried;
    if (std::ranges::count(all, true, &Carried::duplicate) <= max_duplicates) {
        return std::nullopt;
    }
    const auto value_of = [&](const Carried& each) {
        const auto* item = each.duplicate ? record_of(each, *items_) : nullptr;
        return item != nullptr ? std::optional(item->value) : std::nullopt;
    };
    const auto cheapest = std::ranges::min_element(
        all, [](const auto& a, const auto& b) { return a && (!b || *a < *b); }, value_of);
    auto discarded = std::make_optional(std::move(*cheapest));
    all.erase(cheapest);
    return discarded;
}

bool Inventory::move(Character& character, std::uint16_t from, std::uint16_t to) const {
    const auto place = character.place_in(from);
    // Only the bags and what is worn show items that can be moved (`004fec20`, `00500640`).
    if (!steam_version_ || !place || from == to || std::max(from, to) >= PackSlot::ArcaneSpells) {
        return false;
    }
    if (PackSlot::is_worn(to)) {
        const auto slot = slot_to_wear(character, *place, to);
        return slot && slot != from && wear(character, *place, *slot);
    }
    const auto there = character.place_in(to);
    if (PackSlot::is_worn(from)) {
        if (there) {
            return slot_to_wear(character, *there, std::nullopt) == from && wear(character, *there, from);
        }
        come_off(character, *place, to);
        return true;
    }
    character.carried[*place].slot = to;
    if (there) {
        character.carried[*there].slot = from;
    }
    return true;
}

// Steam `004f9d50` and `004f9a00`.
std::optional<std::uint16_t> Inventory::slot_to_wear(const Character& character, std::size_t place,
                                                     std::optional<std::uint16_t> wanted) const {
    constexpr int two_hand = 7;
    constexpr int dual_weapon = 8;
    constexpr int throwing = 9;
    constexpr int bow = 10;
    constexpr int shield = 16;
    const auto* item = item_at(character, place);
    const auto has_skill = [&](int skill) { return skill_of(character, skill) > 0; };
    const auto slot = item != nullptr ? worn_slot(*item, wanted, has_skill(dual_two_hand)) : std::nullopt;
    if (!slot || (item->has(ItemRecord::FemaleOnly) && !character.is_female)) {
        return std::nullopt;
    }
    const bool has_required_skill = item->skill == 0 || has_skill(item->skill);
    const bool in_two_hands = item->has(ItemRecord::TwoHanded);
    bool can = has_required_skill;
    switch (*slot) {
    case PackSlot::MainHand:
        can = item->kind == magic_weapon || (has_required_skill && (!in_two_hands || has_skill(two_hand)));
        break;
    case PackSlot::SecondHand:
        can = item->category == ItemRecord::Shield
                  ? has_skill(shield)
                  : has_skill(dual_two_hand) || (!in_two_hands && has_skill(dual_weapon));
        break;
    case PackSlot::Ranged: can = has_skill(item->kind == thrown_weapon ? throwing : bow); break;
    case PackSlot::Necklace:
    case PackSlot::FirstRing:
    case PackSlot::SecondRing: can = true; break;
    default: break;
    }
    return can ? slot : std::nullopt;
}

bool Inventory::can_put_on(const Character& character, std::size_t place, Hand hand) const {
    const auto* item = item_at(character, place);
    if (item == nullptr || character.carried[place].worn || character.carried[place].duplicate) {
        return false;
    }
    const bool is_weapon = item->category == ItemRecord::Weapon;
    if (!steam_version_) {
        return hand == Hand::Main && (is_weapon || place_on_body(*item));
    }
    if (hand == Hand::Second) {
        return is_weapon && slot_to_wear(character, place, PackSlot::SecondHand) == PackSlot::SecondHand;
    }
    return slot_to_wear(character, place, std::nullopt).has_value();
}

bool Inventory::put_on(Character& character, std::size_t place, Hand hand) const {
    if (!can_put_on(character, place, hand)) {
        return false;
    }
    const auto& item = *item_at(character, place);
    if (steam_version_) {
        std::optional<std::uint16_t> wanted;
        if (hand == Hand::Second) {
            wanted = PackSlot::SecondHand;
        } else if (character.place_in(PackSlot::FirstRing)) {
            wanted = PackSlot::SecondRing;
        }
        return wear(character, place, *slot_to_wear(character, place, wanted));
    }
    // An item that comes in numbers, as thrown weapons do, is worn as a whole stack.
    if (auto& stack = character.carried[place]; stack.amount > 1 && item.quantity <= 1) {
        auto one = split_from_stack(stack, item);
        ++place;
        character.carried.insert(character.carried.begin() + static_cast<std::ptrdiff_t>(place), std::move(one));
    }
    if (item.category == ItemRecord::Weapon) {
        put_on_weapon(character, place);
        limit_health_and_mana(character);
        return true;
    }
    const auto item_place = *place_on_body(item);
    int there = 0;
    for (auto& carried : character.carried) {
        const auto* worn = carried.worn ? record_of(carried, *items_) : nullptr;
        const auto body_place = worn != nullptr ? place_on_body(*worn) : std::nullopt;
        // The first ones worn stay, and the last one makes room.
        if (body_place && body_place->number == item_place.number && ++there >= item_place.room) {
            carried.worn = false;
        }
    }
    character.carried[place].worn = true;
    limit_health_and_mana(character);
    return true;
}

// Steam `00509580` and `00509480`.
bool Inventory::wear(Character& character, std::size_t place, std::uint16_t slot) const {
    auto& own = character.carried[place];
    const auto& item = *item_at(character, place);
    const auto find_worn = [&](std::uint16_t number) {
        const auto found = character.place_in(number);
        return found && *found != place ? &character.carried[*found] : nullptr;
    };
    auto* there = find_worn(slot);
    if (own.worn && there != nullptr) {
        const auto* other = record_of(*there, *items_);
        if (other == nullptr || worn_slot(*other, own.slot, skill_of(character, dual_two_hand) > 0) != own.slot) {
            return false;
        }
    } else {
        auto* main = find_worn(PackSlot::MainHand);
        Carried* blocking_item = nullptr;
        if (item.category == ItemRecord::Weapon && item.has(ItemRecord::TwoHanded)) {
            blocking_item = find_worn(PackSlot::SecondHand);
        } else if (const auto* held = main != nullptr ? record_of(*main, *items_) : nullptr;
                   slot == PackSlot::SecondHand && held != nullptr && held->has(ItemRecord::TwoHanded)) {
            blocking_item = main;
        }
        if (blocking_item != nullptr) {
            const auto free = free_slot(character, *blocking_item);
            if (!free) {
                return false;
            }
            blocking_item->slot = free;
            blocking_item->worn = false;
            there = blocking_item != there ? there : nullptr;
        }
    }
    if (there != nullptr) {
        there->slot = own.slot;
        there->worn = own.worn;
    }
    own.slot = slot;
    own.worn = true;
    limit_health_and_mana(character);
    return true;
}

void Inventory::put_on_weapon(Character& character, std::size_t place) const {
    constexpr int light_dual = 7;
    constexpr int medium_dual = 8;
    constexpr std::uint16_t light = 2;
    constexpr std::uint16_t medium = 3;
    auto& own = character.carried[place];
    const auto& weapon = *record_of(own, *items_);
    auto [main, second, ranged] = hands_of(character, *items_);
    if (!is_for_melee(weapon)) {
        remove(ranged);
        remove(second);
        character.ranged_in_hand = main == nullptr;
        own.worn = true;
        return;
    }
    if (weapon.has(ItemRecord::TwoHanded)) {
        remove(main);
        remove(second);
    }
    auto hand = Hand::Main;
    if (main != nullptr && weapon.kind == melee_weapon && skill_of(character, light_dual) > 0) {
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
        remove(ranged);
        second = &own;
    } else {
        remove(main);
        main = &own;
    }
    own.worn = true;
    character.ranged_in_hand = false;
    if (second != nullptr && second < main) {
        std::swap(*main, *second);
    }
}

bool Inventory::take_off(Character& character, std::size_t place) const {
    if (item_at(character, place) == nullptr || !character.carried[place].worn) {
        return false;
    }
    const auto slot = steam_version_ ? free_slot(character, character.carried[place]) : std::nullopt;
    if (steam_version_ && !slot) {
        return false;
    }
    come_off(character, place, slot);
    return true;
}

void Inventory::come_off(Character& character, std::size_t place, std::optional<std::uint16_t> slot) const {
    character.carried[place].slot = slot;
    character.carried[place].worn = false;
    if (const auto* item = item_at(character, place); item != nullptr && item->category == ItemRecord::Weapon) {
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
    if (fills_crystals || uses_charge(*item)) {
        const auto& carried = character.carried[place];
        const int needed = fills_crystals ? charge_cost(*item) : 1;
        if (carried.amount * static_cast<int>(item->quantity) - carried.spent < needed) {
            return false;
        }
    }
    const bool restores_mana =
        item->use_effect == ItemRecord::RestoreMagic || item->use_effect == ItemRecord::RestoreMana;
    return item->use_effect == ItemRecord::RestoreHealth || item->use_effect == ItemRecord::Cure || fills_crystals ||
           (steam_version_ && restores_mana) || item->invoke == ItemRecord::as_horn;
}

// 1.5C `00422c30`.
bool Inventory::uses_charge(const ItemRecord& item) const {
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
    character.carried[place].spent += charge_cost(*item_at(character, place));
}

Inventory::Used Inventory::use(Character& character, std::size_t place, std::minstd_rand& random) const {
    constexpr int alchemist = 10;
    constexpr float busy = 1.8F;
    constexpr float busy_with_one_crystal = 1.5F;
    constexpr float busy_with_crystals = 2.75F;
    const auto& item = *item_at(character, place);
    if (!steam_version_ && item.use_effect == ItemRecord::RestoreMagic) {
        fill_other_crystals(character, place);
        return {busy_with_crystals};
    }
    const StatusRules status_rules(steam_version_);
    int healed = 0;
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
        if (heals) {
            amount = healed = status_rules.healed(character.status_effects, amount, random);
        }
        auto& restored = heals ? character.hit_points : character.mana;
        restored = std::min(restored + amount, std::max(max_points, restored));
    }
    auto& carried = character.carried[place];
    carried.cooldown = static_cast<float>(item.cooldown_ms) / 1000.0F;
    if (uses_charge(item)) {
        ++carried.spent;
    } else if (item.category != ItemRecord::Crystal && --carried.amount <= 0) {
        character.carried.erase(character.carried.begin() + static_cast<std::ptrdiff_t>(place));
    }
    return {item.use_effect == ItemRecord::RestoreMagic ? busy_with_one_crystal : busy, healed};
}

bool Inventory::can_part_with(const Character& character, std::size_t place) const {
    const auto* item = item_at(character, place);
    return item != nullptr && !item->has(ItemRecord::QuestItem) && !item->has(ItemRecord::BoundToOwner);
}

int Inventory::max_drop(const Character& character, std::size_t place) const {
    if (!can_part_with(character, place)) {
        return 0;
    }
    const auto* item = item_at(character, place);
    const auto& carried = character.carried[place];
    if (carried.worn || carried.learned) {
        return 0;
    }
    if (!item->has(ItemRecord::Stackable) || drops_whole_stack(*item)) {
        return 1;
    }
    // A spellbook has one charge, and only those with theirs are dropped.
    return item->category == ItemRecord::ArcaneSpell ? std::max(carried.amount - carried.spent, 0) : carried.amount;
}

bool Inventory::drops_whole_stack(const ItemRecord& item) const {
    return item.has(ItemRecord::Stackable) &&
           (steam_version_ || item.category == ItemRecord::Crystal || item.category == ItemRecord::Rune ||
            item.category == ItemRecord::RuneSpell);
}

std::optional<Carried> Inventory::drop(Character& character, std::size_t place, int amount) const {
    if (amount < 1 || amount > max_drop(character, place)) {
        return std::nullopt;
    }
    const auto& item = *item_at(character, place);
    auto& stack = character.carried[place];
    auto dropped = std::make_optional(stack);
    dropped->slot.reset();
    dropped->duplicate = false;
    if (!drops_whole_stack(item)) {
        dropped->amount = amount;
        dropped->spent = item.has(ItemRecord::Stackable) ? 0 : std::min(stack.spent, static_cast<int>(item.quantity));
    }
    stack.amount -= dropped->amount;
    stack.spent -= dropped->spent;
    if (stack.amount <= 0) {
        character.carried.erase(character.carried.begin() + static_cast<std::ptrdiff_t>(place));
    }
    return dropped;
}

int Inventory::price_of(const Character& character, std::size_t place, int amount) const {
    const auto* item = item_at(character, place);
    if (item == nullptr) {
        return 0;
    }
    const auto& carried = character.carried[place];
    std::int64_t price = item->value;
    const bool holds_charges = item->category == ItemRecord::Crystal || item->category == ItemRecord::Rune;
    if (holds_charges) {
        price *= carried.amount;
    } else if (item->has(ItemRecord::Stackable) && item->category != ItemRecord::RuneSpell) {
        price = price * amount / std::max(item->quantity, 1U);
    }
    if (!holds_charges && item->category != ItemRecord::ArcaneSpell && item->durability > 0) {
        price = price * carried.condition.value_or(item->durability) / item->durability;
    }
    return static_cast<int>(std::clamp<std::int64_t>(price, 0, std::numeric_limits<int>::max()));
}

int Inventory::identify_chance(const Character& character, std::size_t place) const {
    const auto* item = item_at(character, place);
    if (steam_version_ || item == nullptr) {
        return 0;
    }
    const int tired = character.identify_fatigue.points;
    const int lead = skill_of(character, identifying) - item->identify_level - tired;
    if (lead >= 0) {
        return 100;
    }
    return tired > 0 ? 0 : lead == -1 ? 50 : lead == -2 ? 25 : 0;
}

bool Inventory::identify(Character& character, std::size_t place, std::minstd_rand& random) const {
    const int chance = identify_chance(character, place);
    if (chance == 0 || character.carried[place].identified) {
        return false;
    }
    if (below(random, 100) >= chance) {
        character.identify_fatigue = {item_at(character, place)->identify_level};
        return false;
    }
    const auto item = character.carried[place].item;
    for (auto& each : character.carried) {
        each.identified = each.identified || each.item == item;
    }
    return true;
}

int Inventory::worn_off(const Character& character, std::size_t place) const {
    const auto* item = item_at(character, place);
    if (item == nullptr) {
        return 0;
    }
    return std::max(item->durability - character.carried[place].condition.value_or(item->durability), 0);
}

int Inventory::mendable(const Character& character, std::size_t place) const {
    const int points = 10 * skill_of(character, repair) - character.repair_fatigue.points;
    return steam_version_ ? 0 : std::clamp(points, 0, worn_off(character, place));
}

int Inventory::percent_once_mended(const Character& character, std::size_t place) const {
    const auto* item = item_at(character, place);
    if (item == nullptr || item->durability == 0) {
        return 100;
    }
    const int left = item->durability - worn_off(character, place) + mendable(character, place);
    return (200 * left + item->durability) / (2 * item->durability);
}

bool Inventory::can_be_mended(const Character& character, std::size_t place) const {
    return !steam_version_ && skill_of(character, repair) > 0 && worn_off(character, place) > 0;
}

void Inventory::mend_by(Character& character, std::size_t place, int points) const {
    auto& condition = character.carried[place].condition;
    condition = points < worn_off(character, place) ? std::optional(*condition + points) : std::nullopt;
}

bool Inventory::mend(Character& character, std::size_t place) const {
    const int points = mendable(character, place);
    if (points == 0) {
        return false;
    }
    mend_by(character, place, points);
    character.repair_fatigue = {character.repair_fatigue.points + points};
    return true;
}

Inventory::KitMend Inventory::mend_with_kit(Character& character, std::size_t kit, std::size_t place,
                                            const Growth& growth, std::minstd_rand& random) const {
    constexpr std::uint16_t repair_kit = 1;
    constexpr int repair_of_steam = 35;
    const auto* tool = item_at(character, kit);
    const auto* item = item_at(character, place);
    const int lost = worn_off(character, place);
    if (!steam_version_ || tool == nullptr || tool->category != ItemRecord::Tool || tool->kind != repair_kit ||
        lost == 0 ||
        (item->category != ItemRecord::Weapon && item->category != ItemRecord::Armour &&
         item->category != ItemRecord::Shield)) {
        return KitMend::Failed;
    }
    const int kit_gain = 5 * tool->level;
    const int most = 5 * (skill_of(character, repair_of_steam) + kit_gain);
    const int points = std::min(most, lost);
    if (points == 0) {
        return KitMend::Failed;
    }
    mend_by(character, place, points);
    growth.add_skill_experience(character, repair_of_steam, 5 + below(random, kit_gain), character.level + 1);
    if (below(random, most) >= points) {
        return KitMend::KitLeft;
    }
    if (--character.carried[kit].amount <= 0) {
        character.carried.erase(character.carried.begin() + static_cast<std::ptrdiff_t>(kit));
    }
    return KitMend::KitUsedUp;
}

} // namespace odl::rules

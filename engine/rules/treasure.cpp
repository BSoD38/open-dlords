#include "engine/rules/treasure.h"

#include "engine/rules/dice.h"

#include <algorithm>
#include <array>

namespace odl::rules {

namespace {

using data::ItemRecord;
using formats::TreasureRecord;

constexpr std::size_t room_of_a_pack = 10;
constexpr std::uint32_t max_value = 1'000'000;

bool has(std::span<const std::uint16_t> items, std::uint16_t item) {
    return std::ranges::find(items, item) != items.end();
}

const ItemRecord* found(const data::ItemTable& items, std::uint16_t number) {
    return number > 0 && number <= items.count() ? &items.item(number) : nullptr;
}

// 0 for none (1.5C `0053ca80`).
std::uint16_t from_a_list(const TreasureRecord::Entry& entry, const formats::RecordTable& lists,
                          std::minstd_rand& random) {
    const int drawn = below(random, 100);
    const auto& [first, second] = entry.list_weights;
    std::size_t which = drawn < first ? 0 : drawn < first + second ? 1 : 2;
    while (which > 0 && entry.lists[which] == 0) {
        --which;
    }
    const auto list = entry.lists[which];
    if (list == 0 || list > lists.count()) {
        return 0;
    }
    const auto ranges = formats::TreasureListRecord::parse(lists.record(list)).ranges();
    if (ranges.empty()) {
        return 0;
    }
    const auto& range = ranges[static_cast<std::size_t>(below(random, static_cast<int>(ranges.size())))];
    return static_cast<std::uint16_t>(range.first + below(random, range.last - range.first + 1));
}

// Some body types have their own treasure record, used when the creature's record names none (1.5C `00492930`).
std::size_t first_treasure(const LootSource& had, std::minstd_rand& random) {
    if (had.treasure != 0) {
        return static_cast<std::size_t>(std::max<std::int16_t>(had.treasure, 0));
    }
    if (had.body_type >= 87 && had.body_type <= 89) {
        return static_cast<std::size_t>(168 + below(random, 8));
    }
    return had.body_type == 90 ? static_cast<std::size_t>(202 + below(random, 9)) : 0;
}

bool triggers_something(const ItemRecord& item) { return (item.pickup_trigger & 0x8000U) != 0; }

// 1.5C `0053dd80`.
LootDrop collectors_loot(const LootSource& had, std::span<const std::uint16_t> pack, const data::ItemTable& items) {
    LootDrop loot;
    for (const auto number : had.attached) {
        const auto* item = found(items, number);
        if (item != nullptr && !item->has(ItemRecord::BoundToOwner)) {
            loot.dropped.push_back(number);
        }
    }
    loot.dropped.insert(loot.dropped.end(), pack.begin(), pack.end());
    return loot;
}

// Steam `00571230`.
LootDrop steam_loot(const LootSource& had, std::span<const std::uint16_t> pack, const data::ItemTable& items,
                    std::minstd_rand& random) {
    constexpr std::uint16_t thrown = 1;
    constexpr std::array<std::size_t, 5> body_types_that_hold_nothing{53, 56, 85, 156, 157};
    const bool holds =
        std::ranges::find(body_types_that_hold_nothing, had.body_type) == body_types_that_hold_nothing.end();
    LootDrop loot;
    const auto leave = [&](std::uint16_t number, const ItemRecord& item, std::vector<std::uint16_t>& beside) {
        const bool on_corpse =
            holds && item.pickup_text == 0 && !triggers_something(item) && loot.on_corpse.size() < room_of_a_pack;
        (on_corpse ? loot.on_corpse : beside).push_back(number);
    };
    std::vector<std::uint16_t> quest_items;
    for (const auto& all : {had.worn, pack}) {
        for (const auto number : all) {
            if (const auto* item = found(items, number); item != nullptr && item->has(ItemRecord::QuestItem)) {
                quest_items.push_back(number);
                leave(number, *item, loot.dropped);
            }
        }
    }
    for (const auto number : had.attached) {
        const auto* item = found(items, number);
        if (item == nullptr || has(quest_items, number) || item->has(ItemRecord::BoundToOwner) ||
            item->category == ItemRecord::Ammunition ||
            (item->category == ItemRecord::Weapon && item->kind == thrown)) {
            continue;
        }
        const bool kept = item->has(ItemRecord::CannotBePickedUp) ||
                          (item->has(ItemRecord::EndlessShopStock) && below(random, 3) != 0);
        if (!kept || triggers_something(*item) || item->pickup_text != 0) {
            leave(number, *item, loot.dropped);
        }
    }
    for (const auto number : pack) {
        const auto* item = found(items, number);
        if (item != nullptr && !item->has(ItemRecord::QuestItem) && !item->has(ItemRecord::CannotBePickedUp)) {
            leave(number, *item, loot.unidentified);
        }
    }
    return loot;
}

} // namespace

bool finds_better_treasure(const data::Character& character) {
    constexpr int fool_of_fortune = 4;
    return (character.heraldries >> fool_of_fortune & 1U) != 0;
}

Treasure rolled_treasure(std::size_t record, const TreasureTables& tables, bool lucky, std::minstd_rand& random) {
    Treasure treasure;
    if (record == 0 || record > tables.treasures.count()) {
        return treasure;
    }
    for (const auto& entry : TreasureRecord::parse(tables.treasures.record(record)).entries) {
        if (entry.kind == TreasureRecord::Empty || below(random, 100) >= entry.chance) {
            continue;
        }
        if (entry.kind == TreasureRecord::Experience) {
            treasure.experience += roll(entry.roll, random);
            continue;
        }
        const auto drawn = [&] {
            return entry.kind == TreasureRecord::List ? from_a_list(entry, tables.lists, random)
                                                      : static_cast<std::uint16_t>(roll(entry.roll, random));
        };
        auto number = drawn();
        if (lucky && below(random, 3) == 0) {
            const auto other = drawn();
            const auto* one = found(tables.items, number);
            const auto* another = found(tables.items, other);
            if (one != nullptr && another != nullptr && one->value < another->value) {
                number = other;
            }
        }
        if (found(tables.items, number) != nullptr) {
            treasure.items.push_back(number);
        }
    }
    return treasure;
}

std::size_t treasure_of_a_broken_prop(std::size_t kind, std::size_t segment, std::minstd_rand& random) {
    constexpr std::size_t larger_crate = 33;
    const int drawn = below(random, 100) + (kind == larger_crate ? 5 : 0);
    const std::size_t record = drawn < 60 ? 282 : drawn < 90 ? 283 : 284;
    const bool in_a_late_segment = (segment >= 45 && segment <= 48) || segment == 50;
    return in_a_late_segment && below(random, 3) != 0 ? record + 1 : record;
}

LootDrop roll_loot(const LootSource& had, const TreasureTables& tables, bool steam_version, std::minstd_rand& random) {
    auto pack = rolled_treasure(first_treasure(had, random), tables, false, random).items;
    pack.resize(std::min(pack.size(), room_of_a_pack - std::min(had.worn.size() + had.carried.size(), room_of_a_pack)));
    pack.insert(pack.end(), had.carried.begin(), had.carried.end());
    return steam_version ? steam_loot(had, pack, tables.items, random) : collectors_loot(had, pack, tables.items);
}

std::vector<std::uint16_t> loot_left_on_corpse(const LootSource& had, const data::ItemTable& items,
                                               bool steam_version) {
    std::vector<std::uint16_t> left;
    for (const auto number : had.worn) {
        const auto* item = found(items, number);
        const bool fell = has(had.attached, number) && item != nullptr && !item->has(ItemRecord::BoundToOwner);
        if (!steam_version && item != nullptr && item->has(ItemRecord::QuestItem) && !fell) {
            left.push_back(number);
        }
    }
    return left;
}

std::optional<float> seconds_to_lie(const data::ItemRecord& item) {
    constexpr std::uint16_t thrown = 1;
    if (item.has(ItemRecord::QuestItem)) {
        return std::nullopt;
    }
    if (item.category == ItemRecord::Ammunition) {
        return 0.0F;
    }
    if (item.category == ItemRecord::Weapon && item.kind == thrown) {
        return 5.0F;
    }
    return item.use_effect != 0 ? 120.0F : 60.0F;
}

std::optional<PickupFlag> flag_of_a_pickup(const data::ItemRecord& item, std::int32_t segment, std::uint32_t object) {
    if (!triggers_something(item)) {
        return std::nullopt;
    }
    switch (item.pickup_trigger & 0x7FFFU) {
    case 3:
        return segment == 45 && object == 100139 ? std::optional(PickupFlag{45, 130}) : std::nullopt;
    case 4:
        return PickupFlag{49, 65};
    case 6:
        return PickupFlag{48, 23};
    case 7:
        return PickupFlag{0, 37};
    case 8:
        return PickupFlag{45, 136};
    case 9:
        return PickupFlag{9, 23};
    default:
        return std::nullopt;
    }
}

bool turns_encounters_on(const data::ItemRecord& item) {
    return triggers_something(item) && (item.pickup_trigger & 0xFFU) == 2;
}

std::int32_t added_by_alchemy(const data::ItemRecord& item, const data::Character& character, bool steam_version,
                              std::minstd_rand& random) {
    constexpr std::uint8_t alchemy = 37;
    std::int32_t added = 0;
    const auto skill = character.skills.find(alchemy);
    if (!steam_version && item.category == ItemRecord::Reagent && skill != character.skills.end()) {
        const auto value = static_cast<int>(std::min(item.value, max_value));
        const int more = 5 * std::clamp(skill->second, 0, 1000);
        for (int limit = more; below(random, more + value) < limit; limit /= 2) {
            ++added;
        }
    }
    return added;
}

std::int32_t amount_picked_up(const data::ItemRecord& item, const data::Character& character, bool steam_version,
                              std::minstd_rand& random) {
    const auto value = static_cast<int>(std::min(item.value, max_value));
    const auto quantity = static_cast<int>(std::min(item.quantity, max_value));
    if (item.category == ItemRecord::Gold) {
        const int gold = value + below(random, quantity - value);
        return std::max(gold + (finds_better_treasure(character) ? below(random, gold / 4) : 0), 1);
    }
    // The quantity of a crystal and of a stone is what each can hold.
    if (!item.has(ItemRecord::Stackable) || item.category == ItemRecord::Crystal || item.category == ItemRecord::Rune) {
        return 1;
    }
    return std::max(quantity, 1) + added_by_alchemy(item, character, steam_version, random);
}

} // namespace odl::rules

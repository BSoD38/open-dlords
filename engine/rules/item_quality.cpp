#include "engine/rules/item_quality.h"

#include "engine/rules/dice.h"

#include <algorithm>
#include <array>

namespace odl::rules {

using data::ItemMake;
using data::ItemRecord;

namespace {

constexpr int different_attributes = 5;
constexpr int armour = 7;
constexpr int damage = 12;
constexpr int first_resistance = 15;
constexpr int resistances = 6;
// The kinds of the combat bonuses: parry, strike, critical hits, attack delay, influence and power.
constexpr std::array<int, 6> of_gear{8, 9, 10, 11, 14, 13};

// Can also lower `grade`. Returns 1 for the lowest result.
int rolled_quality(int& grade, float difficulty, std::minstd_rand& random) {
    const auto comes_up = [&](int percent) { return below(random, 100) >= 100 - percent; };
    // The chance of quality 4, and then of quality 5, in percent.
    const int chance_of_the_best = 5 + static_cast<int>(3.0F * difficulty);
    if (grade < 3) {
        if (!comes_up(5 * grade)) {
            return 1;
        }
        return grade > 1 && comes_up(10) ? 3 : 2;
    }
    const int drawn = below(random, 100);
    if (drawn < 90) {
        grade = std::max(grade - 1 - below(random, 3), 2);
    }
    if (drawn < 95 - 2 * grade) {
        return comes_up(10) ? 2 : 1;
    }
    if (!comes_up(chance_of_the_best)) {
        return 3;
    }
    return grade > 5 && comes_up(chance_of_the_best) ? 5 : 4;
}

} // namespace

std::optional<ItemMake> rolled_make(const ItemRecord& item, int level, float difficulty, std::minstd_rand& random) {
    if (item.quality != ItemRecord::rolled_quality) {
        return std::nullopt;
    }
    int grade = std::clamp(level, 1, 10);
    const int quality = rolled_quality(grade, difficulty, random);
    if (quality == 1) {
        return ItemMake{static_cast<std::int16_t>(std::max<int>(item.min_rolled_quality, 1)), 0, {}};
    }
    ItemMake make{static_cast<std::int16_t>(quality), static_cast<std::int16_t>(grade), {}};
    const auto add = [&](int kind, int amount) {
        make.bonuses.push_back({static_cast<std::int16_t>(kind), static_cast<std::int16_t>(amount)});
    };
    const bool weapon = item.category == ItemRecord::Weapon;
    const int times = std::max(quality - 2, 1);
    if (weapon) {
        add(damage, (grade + 1) * times);
    } else {
        add(armour, grade * (quality == 2 ? 3 : 5 * times));
    }
    if (quality == 2) {
        return make;
    }

    enum Mix { Attribute, AttributeAndGear, GearAndTwoAttributes, TwoAttributesAndResistance };
    int mix = Attribute;
    if (grade == 4) {
        mix = AttributeAndGear;
    } else if (grade == 5) {
        mix = weapon || below(random, 2) != 0 ? GearAndTwoAttributes : TwoAttributesAndResistance;
    } else if (grade > 5) {
        mix = below(random, weapon ? 3 : 4);
    }
    const int amount = grade * times;
    const int attribute = below(random, different_attributes);
    if (mix == Attribute || mix == AttributeAndGear) {
        add(1 + attribute, amount);
    }
    if (mix == AttributeAndGear || mix == GearAndTwoAttributes) {
        add(of_gear[static_cast<std::size_t>(below(random, static_cast<int>(of_gear.size())))], amount);
    }
    if (mix == GearAndTwoAttributes || mix == TwoAttributesAndResistance) {
        add(1 + attribute, amount);
        add(1 + (attribute + 1 + below(random, different_attributes - 1)) % different_attributes, amount);
    }
    if (mix == TwoAttributesAndResistance) {
        add(first_resistance + below(random, resistances), amount);
    }
    return make;
}

int level_of_remains(int level_of_the_creature, std::minstd_rand& random) {
    return std::max(level_of_the_creature / 5 + below(random, 3) - 1, 1);
}

std::optional<ItemMake> make_in_a_kit(const ItemRecord& item) {
    if (item.quality != ItemRecord::rolled_quality) {
        return std::nullopt;
    }
    const auto min_quality = static_cast<std::int16_t>(item.min_rolled_quality);
    return ItemMake{min_quality, static_cast<std::int16_t>(min_quality > 2 ? 2 : 1), {}};
}

int grade_of(const ItemRecord& item, const std::optional<ItemMake>& make) {
    return std::max<int>(make ? make->grade : item.min_rolled_quality, 1);
}

std::int32_t condition_of(const ItemRecord& item, const std::optional<std::int32_t>& condition) {
    const std::int32_t max_condition = item.durability;
    return std::clamp(condition.value_or(max_condition), 0, max_condition);
}

bool can_wear(const ItemRecord& item) { return item.durability > 0 && !item.has(ItemRecord::NeverWears); }

float percent_left(const ItemRecord& item, const std::optional<std::int32_t>& condition) {
    return can_wear(item) ? static_cast<float>(condition_of(item, condition)) * 100.0F /
                                static_cast<float>(item.durability)
                          : 100.0F;
}

int worn_rating(int rating, float percent_left) {
    return percent_left > 0.0F ? std::min(1 + static_cast<int>(double{percent_left} * rating / 100.0), rating) : 0;
}

} // namespace odl::rules

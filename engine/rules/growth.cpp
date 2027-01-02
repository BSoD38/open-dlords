#include "engine/rules/growth.h"

#include "engine/rules/collectors_rules.h"
#include "engine/rules/combat.h"
#include "engine/rules/dice.h"
#include "engine/rules/inventory.h"
#include "engine/rules/steam_rules.h"

#include <algorithm>
#include <numeric>
#include <vector>

namespace odl::rules {

namespace {

constexpr int experience_per_skill_point = 100;

bool is_dead(const data::Character& character) { return character.hit_points <= 0; }

std::vector<std::uint8_t> classes_of(const data::Character& character) {
    std::vector<std::uint8_t> classes;
    for (const auto taken : character.classes) {
        if (taken > 0) {
            classes.push_back(static_cast<std::uint8_t>(taken));
        }
    }
    return classes;
}

} // namespace

std::int32_t Growth::earn(data::Character& character, std::int32_t worth) const {
    if (is_dead(character)) {
        return 0;
    }
    if (!steam_version_) {
        character.experience += worth;
        character.points += worth;
        return worth;
    }
    const double for_honor = std::clamp(1.0 + (attribute_in_use(character, data::Honor) - 20) / 100.0, 1.0, 1.5);
    const auto paid = static_cast<std::int32_t>(worth * for_honor);
    character.experience += paid;
    character.bank += paid;
    return paid;
}

bool Growth::give_relic_award(data::Character& character) const {
    constexpr std::int32_t last_that_gives = 4;
    constexpr std::int32_t points_per_award = 25000;
    constexpr int attribute_gain = 3;
    const auto number = ++character.relic_awards;
    if (number > last_that_gives) {
        return false;
    }
    (steam_version_ ? character.bank : character.points) += number * points_per_award;
    for (auto& attribute : character.attributes) {
        attribute = static_cast<std::int16_t>(attribute + attribute_gain);
    }
    return true;
}

int Growth::level_up(data::Character& character) const {
    if (is_dead(character)) {
        return 0;
    }
    const int was = character.level;
    if (!steam_version_) {
        character.level = collectors::level_of(character.experience);
        for (int reached = was + 1; reached <= character.level; ++reached) {
            character.points += collectors::level_bonus_points(reached);
        }
        return std::max(character.level - was, 0);
    }
    character.level = steam::level_of(character.experience);
    const int point_price = 1000 * character.level;
    const int bought = character.bank / point_price;
    character.points += bought;
    character.bank -= bought * point_price;
    const int gained = character.level - was;
    if (gained <= 0) {
        return 0;
    }
    character.points += gained * steam::skill_points_per_level;
    character.attribute_points += gained * steam::attribute_points_per_level;
    const CombatRules combat_rules(true);
    character.hit_points = combat_rules.max_hit_points(character);
    character.mana = combat_rules.max_mana(character);
    return gained;
}

Growth::LevelExperience Growth::experience_of_level(int level) const {
    if (!steam_version_) {
        const auto total = collectors::experience_of_level(level);
        return {total, total};
    }
    return {steam::experience_of_level(level), steam::shown_experience_of_level(level)};
}

int Growth::price(const data::Character& character, data::Attribute attribute) const {
    return steam_version_ ? 1
                          : collectors::attribute_price(*rules_, {character.race, character.is_female}, attribute,
                                                        attribute_in_use(character, attribute));
}

bool Growth::raise(data::Character& character, data::Attribute attribute) const {
    auto& points = steam_version_ ? character.attribute_points : character.points;
    const int asked = price(character, attribute);
    if (is_dead(character) || asked > points) {
        return false;
    }
    points -= asked;
    ++character.attributes[attribute];
    return true;
}

bool Growth::may_have(const data::Character& character, std::size_t skill) const {
    const auto is_class_skill = [&](std::uint8_t class_number) {
        return class_number < rules_->classes.size() &&
               std::ranges::count(rules_->classes[class_number].skills, skill) != 0;
    };
    return !rules_->skills[skill].is_class_only || std::ranges::any_of(classes_of(character), is_class_skill);
}

bool Growth::can_take_class(const data::Character& character, std::size_t slot, std::size_t other_slot,
                            std::size_t class_number) const {
    const auto is_empty = [&](std::size_t each) {
        return each < character.classes.size() && character.classes[each] == 0;
    };
    if (!is_empty(slot) && !is_empty(other_slot)) {
        return false;
    }
    if (steam_version_) {
        return true;
    }
    if (class_number >= rules_->classes.size()) {
        return false;
    }
    const auto& asked = rules_->classes[class_number];
    for (std::size_t attribute = 0; attribute < asked.min_attributes.size(); ++attribute) {
        if (attribute_in_use(character, static_cast<data::Attribute>(attribute)) < asked.min_attributes[attribute]) {
            return false;
        }
    }
    return std::ranges::all_of(asked.min_skills, [&](const data::CharacterClass::MinSkill& min) {
        return skill_of(character, min.skill) >= min.level;
    });
}

std::int32_t Growth::ability_of_class(std::int32_t class_number) const {
    constexpr std::int32_t first_ability = 952;
    constexpr std::int32_t last_class_with_ability = 4;
    return steam_version_ && class_number >= 1 && class_number <= last_class_with_ability
               ? first_ability + class_number - 1
               : 0;
}

std::optional<int> Growth::price_of_skill(const data::Character& character, std::size_t skill) const {
    if (skill >= rules_->skills.size() || rules_->skills[skill].group == data::SkillGroup::Hidden) {
        return std::nullopt;
    }
    const auto& asked = rules_->skills[skill];
    const int level = skill_of(character, static_cast<int>(skill));
    const bool builds_on_another = asked.required_level > 0;
    const int other_skill = builds_on_another ? skill_of(character, asked.required_skill) : 0;
    if (level < 1 ? !may_have(character, skill) || other_skill < asked.required_level
                  : builds_on_another && other_skill <= level) {
        return std::nullopt;
    }
    if (steam_version_) {
        return level < character.level ? std::optional(1) : std::nullopt;
    }
    return points_for_next_level(character, skill);
}

int Growth::points_for_next_level(const data::Character& character, std::size_t skill) const {
    const auto gained_experience = character.skill_experience.find(static_cast<std::uint8_t>(skill));
    // The price can fall below what is gained already, by a point of Intellect or another class.
    return std::max(skill_experience_for_next_level(character, skill) -
                        (gained_experience != character.skill_experience.end() ? gained_experience->second : 0),
                    0);
}

int Growth::skill_experience_for_next_level(const data::Character& character, std::size_t skill) const {
    const int level = skill_of(character, static_cast<int>(skill));
    const int intellect = attribute_in_use(character, data::Intellect);
    const auto classes = classes_of(character);
    if (!steam_version_) {
        return collectors::skill_price(*rules_, classes, skill, level, intellect);
    }
    const steam::Classes first_two{classes.empty() ? std::uint8_t{0} : classes[0],
                                   classes.size() < 2 ? std::uint8_t{0} : classes[1]};
    return steam::skill_price(*rules_, first_two, skill, level, intellect);
}

bool Growth::raise_skill(data::Character& character, std::size_t skill) const {
    const auto asked = price_of_skill(character, skill);
    if (is_dead(character) || !asked || *asked > character.points) {
        return false;
    }
    const auto number = static_cast<std::uint8_t>(skill);
    if (!steam_version_ || skill_of(character, number) < 1) {
        character.points -= *asked;
        ++character.skills[number];
        character.skill_experience.erase(number);
        return true;
    }
    if (!add_skill_experience(character, skill, experience_per_skill_point, character.level + 1)) {
        return false;
    }
    character.points -= *asked;
    return true;
}

bool Growth::add_skill_experience(data::Character& character, std::size_t skill, int points, int limit) const {
    const auto number = static_cast<std::uint8_t>(skill);
    const auto has = character.skills.find(number);
    if (points < 1 || has == character.skills.end() || has->second < 1 || has->second >= limit) {
        return false;
    }
    auto& level = has->second;
    int experience = character.skill_experience[number] + points;
    if (!steam_version_) {
        if (const int asked = skill_experience_for_next_level(character, skill); experience >= asked) {
            ++level;
            experience -= asked;
        }
    } else {
        // A skill can rise more than one level at once, and experience beyond `limit` is lost.
        for (int asked = skill_experience_for_next_level(character, skill); experience >= asked;
             asked = skill_experience_for_next_level(character, skill)) {
            experience = level < limit ? experience - asked : 0;
            level += level < limit ? 1 : 0;
            if (level >= limit) {
                experience = 0;
            }
        }
    }
    if (experience > 0) {
        character.skill_experience[number] = experience;
    } else {
        character.skill_experience.erase(number);
    }
    return true;
}

void Growth::add_attack_experience(data::Character& character, std::size_t skill, int target_level,
                                   std::minstd_rand& random) const {
    constexpr int max_level_gap = 10;
    if (skill == 0) {
        return;
    }
    if (!steam_version_) {
        add_skill_experience(character, skill, 1 + below(random, 5), target_level + 2);
    } else if (character.level - target_level < max_level_gap) {
        add_skill_experience(character, skill, 1 + below(random, 4), character.level + 1);
    }
}

int BonusPoints::left(const data::Character& character) const {
    return character.attribute_points - std::accumulate(put_in_.begin(), put_in_.end(), 0);
}

void BonusPoints::put_in_one(const data::Character& character, data::Attribute attribute) {
    if (left(character) > 0) {
        ++put_in_[attribute];
    }
}

void BonusPoints::take_back_one(data::Attribute attribute) {
    if (put_in_[attribute] > 0) {
        --put_in_[attribute];
    }
}

void BonusPoints::spend(data::Character& character) const {
    for (std::size_t i = 0; i < put_in_.size(); ++i) {
        character.attributes[i] = static_cast<std::int16_t>(character.attributes[i] + put_in_[i]);
        character.attribute_points -= put_in_[i];
    }
}

} // namespace odl::rules

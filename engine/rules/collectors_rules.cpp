#include "engine/rules/collectors_rules.h"

#include <algorithm>
#include <cmath>

namespace odl::rules::collectors {

namespace {

constexpr int first_step = 2000;
constexpr int longest_step = 1'022'000;
constexpr int human_start = 10;

int step_after(int step) {
    return std::min(step * 2, longest_step);
}

} // namespace

int experience_of_level(int level) {
    int total = 0;
    int step = first_step;
    for (int reached = 1; reached < level; ++reached) {
        total += step;
        step = step_after(step);
    }
    return total;
}

int level_of(int experience) {
    int level = 1;
    int step = first_step;
    while (experience >= step) {
        experience -= step;
        step = step_after(step);
        ++level;
    }
    return level;
}

int bonus_points_for_reaching(int level) {
    return 2500 * (level - 1);
}

int attribute_price(const data::CharacterRules& rules, Origin origin, data::Attribute attribute, int value) {
    int affinity = rules.races.at(origin.race).affinities.at(attribute);
    if (origin.woman) {
        affinity += rules.woman_affinities.at(attribute);
    }
    return static_cast<int>(1000.0 * std::pow(2.0, 0.1 * (value - human_start - 4 * affinity)));
}

int skill_price(const data::CharacterRules& rules, std::span<const std::uint8_t> classes, std::size_t skill,
                int level, int intellect) {
    const auto& priced = rules.skills.at(skill);
    for (const auto* at = &priced; at->required_level != 0; at = &rules.skills.at(at->required_skill)) {
        level += at->required_level - 1;
    }
    float first_price = 1000.0F;
    double growth = 2.0;
    for (const auto of_class : classes) {
        for (const auto& favoured : rules.classes.at(of_class).favoured_skills) {
            if (favoured.skill == skill) {
                first_price *= favoured.price_factor;
                growth *= 0.9;
            }
        }
    }
    const int price = static_cast<int>(std::pow(growth, level) * first_price * priced.price_factor);
    return static_cast<int>(price - static_cast<double>(price) * (intellect - human_start) * 0.005F);
}

int most_hit_points(int vitality) {
    return 20 + 2 * vitality;
}

int parry(int dexterity, int agility) {
    return static_cast<int>((dexterity + agility) * 0.25 - 5.0);
}

int attack_interval_ms(int agility) {
    const int counted = std::clamp(agility, 12, 99);
    const int saved = static_cast<int>(5.0 * counted + (counted - 11) * (200.0 / counted));
    return std::max(800 - saved, 200);
}

int chance_to_hit(int attack, int defence) {
    const auto a = static_cast<double>(attack);
    const auto d = static_cast<double>(defence);
    double chance = a * 0.5 + 50.0 - d * 0.5;
    if (a > d) {
        chance += (1.0 - d / a) * (100.0 - chance) * a * 0.01F;
    }
    return static_cast<int>(std::clamp(chance + 0.5, 5.0, 95.0));
}

float grown(float base, float step, int surplus, float multiplier) {
    const auto over = static_cast<float>(surplus) * 0.1F;
    return multiplier * (surplus < 0 ? std::max(0.1F * base, base + over * base) : base + over * step);
}

} // namespace odl::rules::collectors

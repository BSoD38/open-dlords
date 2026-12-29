#include "engine/rules/steam_rules.h"

#include <algorithm>

namespace odl::rules::steam {

namespace {

enum FirstClass : std::uint8_t { Fighter = 1, Mage, Adept, Rogue };

constexpr int longest_step = 1'022'000;
constexpr int last_level_at_full_growth = 5;
constexpr int most_points = 0xFFFF;

class Steps {
public:
    explicit Steps(double growth) : growth_(growth), factor_(static_cast<float>(growth)) {}

    int length() const { return length_; }

    void advance() {
        ++level_;
        length_ = std::min(static_cast<int>(length_ * static_cast<double>(factor_)), longest_step);
        if (level_ > last_level_at_full_growth) {
            const double slower = growth_ - 0.02 * (level_ - last_level_at_full_growth);
            factor_ = std::max(static_cast<float>(slower), 1.0F);
        }
    }

private:
    double growth_;
    float factor_;
    int level_ = 1;
    int length_ = 1000;
};

int total_at(int level, double growth) {
    int total = 0;
    Steps steps(growth);
    for (int reached = 1; reached < level; ++reached) {
        total += steps.length();
        steps.advance();
    }
    return total;
}

constexpr double real_growth = 1.5;
constexpr double shown_growth = 1.6;

// From level 6 on, each level adds half of the attribute. From level 11 it adds that twice, from level 16 three
// times, and so on.
int late_growth(int level, int attribute) {
    int total = 0;
    for (int reached = last_level_at_full_growth + 1; reached <= level; ++reached) {
        total += (reached - 1) / 5 * (attribute / 2);
    }
    return total;
}

bool casts_by_intellect(std::uint8_t of_class) {
    return of_class == Mage || of_class == Adept;
}

} // namespace

int experience_of_level(int level) {
    return total_at(level, real_growth);
}

int shown_experience_of_level(int level) {
    return total_at(level, shown_growth);
}

int level_of(int experience) {
    int level = 1;
    for (Steps steps(real_growth); experience >= steps.length(); steps.advance()) {
        experience -= steps.length();
        ++level;
    }
    return level;
}

int most_hit_points(Classes classes, int level, int vitality) {
    const bool is_mage = classes.first == Mage;
    int per_level = is_mage ? 8 : classes.first == Adept || classes.first == Rogue ? 9 : 10;
    if (classes.second == Fighter) {
        per_level = is_mage ? 9 : 10;
    } else if (is_mage && (classes.second == Adept || classes.second == Rogue)) {
        per_level = 9;
    }
    return std::clamp(10 + 2 * vitality + per_level * level + late_growth(level, vitality), 0, most_points);
}

int most_mana(Classes classes, int level, int intellect) {
    const bool strong = !(classes.first == Fighter || classes.first == Rogue);
    int per_level = strong ? 10 : 5;
    int base = strong ? 40 : 30;
    int per_intellect = strong ? 2 : 1;
    if (casts_by_intellect(classes.second)) {
        per_level += 5;
        base += strong ? 20 : 15;
        per_intellect += 1;
    } else if (classes.second == Fighter || classes.second == Rogue) {
        base += strong ? 5 : 10;
    }
    return std::clamp(per_intellect * intellect - 2 + (per_level + 2) * level + base + late_growth(level, intellect), 0,
                      most_points);
}

int skill_price(const data::CharacterRules& rules, Classes classes, std::size_t skill, int level, int intellect) {
    int price = 100 * std::max(level, 1);
    const auto group = rules.skills.at(skill).group;
    const bool is_rogue = classes.first == Rogue || classes.second == Rogue;
    if (level >= 1 && (group == data::SkillGroup::General || (group == data::SkillGroup::Thief && !is_rogue))) {
        price = price * 3 / 2;
    }
    const float saved_percent = std::min(static_cast<float>(intellect / 5.0), 20.0F);
    return price - static_cast<int>(price * static_cast<double>(saved_percent) / 100.0);
}

int mana_cost(int cost, int caster_level, int spell_level) {
    if (cost < 1) {
        return 0;
    }
    const auto own = static_cast<float>(cost * 0.7 + 0.5);
    const auto over = static_cast<float>(std::max(caster_level - spell_level, 0) * static_cast<double>(own) * 0.1 + 0.5);
    return static_cast<int>(own + over);
}

} // namespace odl::rules::steam

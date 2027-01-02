#include "engine/rules/combat.h"

#include "engine/rules/status_effects.h"
#include "engine/rules/collectors_rules.h"
#include "engine/rules/dice.h"
#include "engine/rules/inventory.h"
#include "engine/rules/item_quality.h"
#include "engine/rules/steam_rules.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <utility>

namespace odl::rules {

namespace {

using formats::MonsterRecord;

// The first and the last of the five armour skills of the Steam release.
constexpr int cloth = 11;
constexpr int plate = 15;

// A delay that every creature adds to the attack delay of its record (1.5C `0042cbb0`, and `0042c1e0` and `0042c620`
// for a shot and a throw).
constexpr double attack_base_delay_ms = 500.0;
constexpr int min_attack_delay_ms = 200;
constexpr double shot_base_delay_ms = 1166.0;

double percent(std::minstd_rand& random) { return below(random, 10000) / 100.0; }

// The games round each step of this arithmetic to a float, which their Direct3D device sets the processor to, and
// cut the fraction off (1.5C `005af0cc`, Steam `0067ac70`). The steps below are in the games' order.
int truncated(float value) { return static_cast<int>(value); }

bool is_scaled(const MonsterRecord& kind) { return (kind.flags & MonsterRecord::Unscaled) == 0; }

template <typename Use>
void each_worn(const data::Character& character, const data::ItemTable& items, Use use) {
    for (const auto& carried : character.carried) {
        if (carried.worn && carried.item > 0 && static_cast<std::size_t>(carried.item) <= items.count()) {
            use(items.item(static_cast<std::size_t>(carried.item)), carried);
        }
    }
}

// The place in `carried` of the last worn item that `is_match` accepts.
template <typename Is>
std::optional<std::size_t> place_of_worn(const data::Character& character, const data::ItemTable& items, Is is_match) {
    std::optional<std::size_t> place;
    each_worn(character, items, [&](const data::ItemRecord& item, const data::Character::Carried& carried) {
        if (is_match(item)) {
            place = static_cast<std::size_t>(&carried - character.carried.data());
        }
    });
    return place;
}

// Steam `0041e5a0`: what an armour piece adds to the player's armour multiplier, based on the five armour skills. A
// skill near that of the piece counts less the further away it is.
double skill_with(const data::ItemRecord& piece, int quality, const data::Character& character) {
    const int asked = piece.skill;
    if (asked < cloth || asked > plate) {
        return 0.0;
    }
    int known = -quality;
    for (int skill = cloth; skill <= plate; ++skill) {
        known += skill_of(character, skill) / (std::abs(asked - skill) + 1);
    }
    return 0.02 * (asked - 10) * (known <= 0 ? known : std::min(known * 0.5, 5.0));
}

// What Kung Fu adds to the damage of a punch or a kick.
int kung_fu_damage(const Fighter& attacker, std::minstd_rand& random) {
    const auto level = static_cast<std::uint32_t>(attacker.kung_fu);
    return level > 0 ? roll({1, level + 1, level / 2}, random) : 0;
}

// 1.5C `00426d60`: one roll is used for both the parry and the armour check. The Parry skill counts `parries` times.
AttackResult resolve_collectors_attack(const Fighter& attacker, const Weapon& weapon, const Fighter& target,
                                       std::minstd_rand& random, int parries = 2) {
    const int drawn = below(random, 100);
    if (drawn > collectors::chance_to_hit(attacker.strike, target.parry + parries * target.parry_skill)) {
        return {AttackResult::Outcome::Parried};
    }
    int damage = roll(weapon.damage, random);
    if (const int share = damage * attacker.damage_bonus_percent; share != 0) {
        damage += share / 100;
        // The remainder of the share is the percent chance of one more point.
        if (below(random, 100) < std::abs(share) % 100) {
            damage += share < 0 ? -1 : 1;
        }
    }
    if (target.guards && target.shield > 0) {
        return {AttackResult::Outcome::Blocked, 0, damage, damage};
    }
    const int on_armour = damage;
    const int accuracy = weapon.accuracy + attacker.kung_fu / 2;
    if (drawn > collectors::chance_to_hit(attacker.strike + 2 * accuracy, target.armour - attacker.weapon_skill)) {
        return {AttackResult::Outcome::Absorbed, 0, damage, 0, on_armour};
    }
    damage += kung_fu_damage(attacker, random);
    if (weapon.doubles_damage) {
        damage *= 2;
    }
    if (!attacker.is_player && target.is_player && damage > 1) {
        damage -= below(random, 2);
    }
    // Monster 611 takes from a half of the damage up to all of it, from a missile too (`00428ba0`).
    constexpr std::size_t shaduroth = 611;
    if (!target.is_player && target.kind == shaduroth) {
        const int half = damage / 2;
        damage = half + below(random, half);
    }
    damage = std::max(damage, 0);
    return {AttackResult::Outcome::Hit, damage, damage, 0, on_armour};
}

// 1.5C `00428ba0`: an attack without the attacker's damage bonus. A creature brings 10 less against it.
AttackResult resolve_collectors_missile(Fighter attacker, const Weapon& missile, Fighter target, int farther,
                                        std::minstd_rand& random) {
    attacker.strike -= 2 * farther;
    attacker.damage_bonus_percent = 0;
    attacker.weapon_skill = 0;
    if (!target.is_player) {
        target.parry -= 10;
        target.armour -= 10;
    }
    return resolve_collectors_attack(attacker, missile, target, random, 1);
}

// Extra knockback from the body type of the attacker.
float added_push(std::size_t body_type) {
    switch (body_type) {
    case 41: return 1.0F;
    case 16:
    case 44:
    case 63:
    case 149:
    case 150: return 1024.0F;
    case 8:
    case 34:
    case 40:
    case 46:
    case 51:
    case 73:
    case 147:
    case 148:
    case 151: return 2048.0F;
    case 25:
    case 35:
    case 36:
    case 61:
    case 69:
    case 72:
    case 74:
    case 79:
    case 83:
    case 146:
    case 152: return 3072.0F;
    default: return 0.0F;
    }
}

// The share of knockback that a target's body type takes.
float push_share(std::size_t body_type) {
    switch (body_type) {
    case 8: return 0.5F;
    case 16: return 0.25F;
    case 25:
    case 40:
    case 44:
    case 73: return 0.125F;
    case 35:
    case 46:
    case 51:
    case 63:
    case 69:
    case 74:
    case 83:
    case 147:
    case 148:
    case 149:
    case 150:
    case 152: return 0.0625F;
    case 36:
    case 61:
    case 72:
    case 79:
    case 146: return 0.0F;
    default: return 1.0F;
    }
}

// Steam `0042b0d0`: how much of an attack's damage gets through a raised shield, in percent. A shield in full condition
// blocks all of it.
int share_let_through(const Fighter& target, std::minstd_rand& random) {
    if (below(random, 100) < 10 * (static_cast<int>(target.shield_left) / 10 + 1)) {
        return 0;
    }
    const int rating = worn_rating(target.shield, target.shield_left);
    if (rating <= 0) {
        return 100;
    }
    const int stopped = std::min(40 + 10 * rating, 100);
    return below(random, 100) < stopped ? 0 : 100 - stopped / 2 - below(random, stopped / 2);
}

int gap_between(int attacker_level, int target_level) {
    const int apart = attacker_level - target_level;
    return apart + 10 * (apart / 3);
}

// The chances of `target` to parry and to dodge, and the share of the damage that its armour takes off, all in percent.
// `gap` is that of `gap_between` its attacker and it.
double parry_chance(const Fighter& target, double gap) {
    return target.parry_skill > 0 ? std::max((target.parry_skill + 0.5 * target.weapon_skill) /
                                                     (1.0 + target.level / 10.0) -
                                                 gap / 5.0,
                                             0.0)
                                  : 0.0;
}

double dodge_chance(const Fighter& target, double gap) {
    const double quickness = (0.2 * target.agility / (1.0 + (target.level - 1) / 100.0) - gap / 5.0) *
                             (target.dodges == Fighter::Dodges::Half ? 0.5 : 1.0);
    return std::max(quickness + target.dodge, 0.0);
}

double share_of_armour(const Fighter& target, int quality, int more_armour, double gap) {
    const double armour = std::max(target.armour * (1.0 + more_armour / 100.0) * target.armour_skill, 0.0);
    return std::clamp(armour / (1.0 + target.level / 10.0) / (1.0 + quality / 10.0) - gap, 0.0, 75.0);
}

// Steam `00427eb0` and `00426150`: the damage that gets through the armour of `target`. `more_armour` is in percent.
int reduce_by_armour(const CombatRules& rules, int force, int attacker_level, const Fighter& target, int more_armour,
                     std::minstd_rand& random) {
    const double factor = rules.roll_creature_strength(random);
    const int keeps = factor > 1.0 ? static_cast<int>(factor + 0.5) : 0;
    const int quality = std::clamp(target.is_player ? target.armour_quality - keeps : target.level / 5 + keeps, 1, 10);
    const double share = share_of_armour(target, quality, more_armour, gap_between(attacker_level, target.level));
    const auto off = static_cast<int>(std::floor(force * share / 100.0));
    return std::max(force - (off > 0 ? off : below(random, 2)), 0);
}

// In hundredths of a percent (Steam `004fda70`).
int critical_chance(int dexterity) { return 300 + 100 * dexterity / 7; }

// Steam `0042b0d0`. A missile (`0042d9b0`) rolls its damage in its own way, and a raised shield that still has a rating
// stops all of it.
AttackResult resolve_steam_attack(const CombatRules& rules, const Fighter& attacker, const Weapon& weapon,
                                  const Fighter& target, std::minstd_rand& random, bool missile = false) {
    const double gap = gap_between(attacker.level, target.level);
    const double factor = rules.roll_creature_strength(random);
    double base = 90.0;
    if (attacker.is_player != target.is_player && factor > 1.0) {
        base += attacker.is_player ? -5.0 * factor : 5.0 * factor;
    } else if (attacker.is_player != target.is_player && factor < 1.0) {
        base = attacker.is_player ? 95.0 : 80.0;
    }
    // A creature with a negative parry in its record is easier to hit by that amount.
    const int easier = !target.is_player && target.agility < 0 ? -target.agility : 0;
    const double aim = 0.2 * (attacker.dexterity + attacker.skill + easier) / (1.0 + (attacker.level - 1) / 100.0);
    if (percent(random) < std::clamp(100.0 - (base + gap + aim), 0.0, 95.0) && !attacker.never_misses) {
        return {AttackResult::Outcome::Missed};
    }
    const bool is_open = target.dodges == Fighter::Dodges::None;
    const double parry = is_open ? 0.0 : parry_chance(target, gap);
    const double dodge = is_open ? 0.0 : dodge_chance(target, gap);
    const double drawn = percent(random);
    if (drawn < parry) {
        return {AttackResult::Outcome::Parried};
    }
    if (drawn < parry + dodge) {
        return {AttackResult::Outcome::Dodged};
    }
    const int quality = std::max(weapon.quality, 1);
    double damage = 0.0;
    if (missile) {
        // A creature that shoots at a player of a lower level counts as that level.
        const bool outranks = !attacker.is_player && target.is_player && target.level < attacker.level;
        const int rolled = roll(weapon.damage, random);
        damage = rolled + rolled * (outranks ? target.level : attacker.level) / 10.0;
    } else {
        damage = worn_rating(roll(weapon.damage, random), weapon.left) +
                 static_cast<int>(attacker.strength / 10.0 * quality) - quality;
    }
    damage += damage * attacker.damage_bonus_percent / 100.0;
    damage += kung_fu_damage(attacker, random);
    if (weapon.doubles_damage) {
        damage *= 2.0;
    }
    bool critical = false;
    if (attacker.weakened) {
        damage *= 0.75;
    } else if (attacker.is_player && below(random, 10000) < critical_chance(attacker.dexterity)) {
        damage *= 2.0;
        critical = true;
    }
    if (!attacker.is_player && target.is_player && factor > 1.0) {
        damage *= factor;
    } else if (!attacker.is_player && target.is_player && factor < 1.0 && target.level < 4 && damage > 1.0) {
        damage -= below(random, 2);
    }
    const int on_shield = target.guards && target.shield > 0 ? static_cast<int>(damage) : 0;
    if (target.guards && target.shield > 0) {
        const bool countered = !missile && !target.is_player && below(random, 2) == 0;
        const bool stopped = countered || (missile && worn_rating(target.shield, target.shield_left) > 0);
        const int share = stopped ? 0 : share_let_through(target, random);
        damage = damage * share / 100.0;
        if (damage < 1.0) {
            return {.outcome = AttackResult::Outcome::Blocked,
                    .force = on_shield,
                    .on_shield = on_shield,
                    .countered = countered,
                    .says_block = countered || share > 0};
        }
    }
    const auto force = std::max(static_cast<int>(damage), 0);

    const int more_armour = std::max(target.armour_percent - 5 * weapon.accuracy - attacker.kung_fu, -75);
    return {.outcome = AttackResult::Outcome::Hit,
            .damage = reduce_by_armour(rules, force, attacker.level, target, more_armour, random),
            .force = force,
            .on_shield = on_shield,
            .on_armour = force,
            .critical = critical};
}

steam::Classes classes_of(const data::Character& character) {
    const auto taken = [&](std::size_t slot) {
        return static_cast<std::uint8_t>(std::max<int>(character.classes[slot], 0));
    };
    return {taken(0), taken(1)};
}

// The damage that gets past an item which withstands `stands` points of it, and so wears the item. 0 for none.
int unblocked_damage(int damage, int stands, bool steam_version, std::minstd_rand& random) {
    if (damage <= 1 || damage <= (steam_version ? below(random, stands + 1) : stands)) {
        return 0;
    }
    for (int i = 1; i <= stands; ++i) {
        damage -= below(random, steam_version ? i / 2 + 2 : i + 1);
    }
    return std::max(damage, 1);
}

// The condition of an item after damage got past it. 0 when it breaks.
std::int32_t condition_after_wear(int damage, const data::ItemRecord& item, std::int32_t condition, bool steam_version,
                                  std::minstd_rand& random) {
    const int lost = below(random, std::max(damage, 2));
    const auto left = std::max(condition - lost, 0);
    if (steam_version || lost == 0) {
        return left;
    }
    // An item with less than half of its durability left can break whenever it wears.
    return below(random, item.durability) < item.durability / 2 + left ? left : 0;
}

// Calls `use` for each worn item that adds its bonuses. In the Collector's Edition the only weapon that does is the one
// in the main hand.
template <typename Use>
void for_each_bonus_item(const data::Character& character, const data::ItemTable& items, bool steam_version, Use use) {
    const auto* in_hand = carried_in_hand(character, items);
    each_worn(character, items, [&](const data::ItemRecord& item, const data::Character::Carried& carried) {
        if (steam_version || item.category != data::ItemRecord::Weapon || &carried == in_hand) {
            use(item, carried);
        }
    });
}

// 1.5C `004d8c20`, Steam `004f4d20`. The dead have them too.
CombatRules::Sheet added_by_heraldries(const data::Character& character) {
    struct OfHeraldry {
        int number;
        CombatRules::Sheet adds;
    };
    static constexpr std::array heraldry_bonuses{
        OfHeraldry{0, {.strike = 2}},
        OfHeraldry{3, {.speed_percent = 10}},
        OfHeraldry{6, {.damage_percent = 10}},
        OfHeraldry{9, {.strike = 2, .parry = 2}},
        OfHeraldry{11, {.influence = 15}},
        OfHeraldry{12, {.strike = 2, .speed_percent = 10, .parry = 4}},
        OfHeraldry{21, {.strike = 3}},
        OfHeraldry{22, {.damage_percent = 10, .speed_percent = 10}},
        OfHeraldry{24, {.parry = 4}},
        OfHeraldry{25, {.strike = 4, .damage_percent = 20, .speed_percent = 20}},
        OfHeraldry{28, {.strike = 4, .speed_percent = 20}},
        OfHeraldry{31, {.speed_percent = 20, .parry = 5}},
        OfHeraldry{32, {.speed_percent = 10}},
        OfHeraldry{33, {.strike = 2, .damage_percent = 10, .speed_percent = 10}},
        OfHeraldry{35, {.strike = 2, .damage_percent = 10, .parry = 2}},
        OfHeraldry{38, {.strike = 1, .damage_percent = 5, .parry = 1}},
    };
    CombatRules::Sheet sum;
    for (const auto& [number, adds] : heraldry_bonuses) {
        if ((character.heraldries >> number & 1U) != 0) {
            sum.strike += adds.strike;
            sum.damage_percent += adds.damage_percent;
            sum.speed_percent += adds.speed_percent;
            sum.parry += adds.parry;
            sum.influence += adds.influence;
        }
    }
    return sum;
}

// The Steam release spares the armour and the weapons of players below this level.
constexpr int min_wear_level = 5;

} // namespace

bool is_piece_of_armour(const data::ItemRecord& item, bool steam_version) {
    using data::ItemRecord;
    constexpr std::uint16_t belt = 2;
    constexpr std::uint16_t bracers = 4;
    return item.category == ItemRecord::Armour ||
           (item.category == ItemRecord::Jewellery && (item.kind == belt || (steam_version && item.kind == bracers)));
}

int shortfall(const data::ItemRecord& item, const data::Character& character) {
    using data::ItemRecord;
    constexpr std::uint16_t belt = 2;
    const int missing_strength = std::max(item.required_strength - attribute_in_use(character, data::Strength), 0);
    const bool uses_skill = item.category == ItemRecord::Weapon || item.category == ItemRecord::Armour ||
                            item.category == ItemRecord::Shield ||
                            (item.category == ItemRecord::Jewellery && item.kind == belt);
    if (!uses_skill || item.skill < 1 || item.required_skill_level < 1) {
        return missing_strength;
    }
    const auto without = [&](int skill, int more) { return skill_of(character, skill) < 1 ? more : 0; };
    int more = 0;
    switch (item.skill) {
    // Heavy weapons, armour and shields, whose medium skill is the number before.
    case 4:
    case 14:
    case 17: more = without(item.skill, 10) + without(item.skill - 1, 5); break;
    case 3:
    case 13:
    case 16: more = without(item.skill, 5); break;
    // Heavy pole weapons.
    case 6: more = without(item.skill, 10); break;
    default: break;
    }
    return missing_strength + std::max(item.required_skill_level - skill_of(character, item.skill) + more, 0);
}

CombatRules::CombatRules(bool steam_version, int difficulty)
    : steam_version_(steam_version), difficulty_(difficulty < 1    ? 0.65F
                                                 : difficulty == 1 ? 1.0F
                                                 : !steam_version  ? 1.75F
                                                 : difficulty == 2 ? 2.0F
                                                                   : 3.0F) {}

float CombatRules::roll_creature_strength(std::minstd_rand& random, int tenths) const {
    if (!steam_version_) {
        return static_cast<float>(tenths) * 0.1F + difficulty_;
    }
    float strength = difficulty_ == 1.0F ? 1.25F : difficulty_;
    if (difficulty_ >= 1.0F) {
        strength += below(random, 10) == 0 ? 0.25F : 0.0F;
        strength += below(random, 20) == 0 ? 0.25F : 0.0F;
    }
    return strength + static_cast<float>(tenths * 0.1);
}

Fighter CombatRules::creature(const MonsterRecord& kind, float strength, std::minstd_rand& random) const {
    // The Collector's Edition cuts the fraction off the sum, so a value below 0 rises by 1 even at a strength of 1.
    const auto scaled = [&](std::int16_t value) {
        if (!is_scaled(kind)) {
            return static_cast<int>(value);
        }
        return steam_version_ ? value + truncated(10.0F * (strength - 1.0F) + 0.5F)
                              : truncated((strength - 1.0F) * 10.0F + 0.5F + static_cast<float>(value));
    };
    Fighter fighter;
    fighter.level = static_cast<int>(kind.hit_points.count);
    fighter.strike = scaled(kind.attack);
    fighter.parry = scaled(kind.defences[0]);
    fighter.armour = scaled(kind.defences[1]);
    fighter.weight = kind.weight;
    fighter.pushes = (kind.flags & MonsterRecord::PushesNobody) == 0;
    if (steam_version_) {
        fighter.agility = fighter.parry;
        fighter.strength = fighter.level / 4 + 10 + below(random, 3);
        fighter.dexterity = fighter.level / 4 + 10 + below(random, 3);
        fighter.skill = fighter.level / 5 + 1;
    }
    return fighter;
}

Fighter CombatRules::player_fighter(const data::Character& character, const data::ItemTable& items) const {
    using data::ItemRecord;
    Fighter fighter;
    fighter.is_player = true;
    fighter.level = character.level;
    fighter.strength = attribute_in_use(character, data::Strength);
    fighter.dexterity = attribute_in_use(character, data::Dexterity);
    fighter.agility = attribute_in_use(character, data::Agility);
    fighter.strike = fighter.dexterity;
    fighter.parry = collectors::parry(fighter.dexterity, fighter.agility);
    fighter.damage_bonus_percent = steam_version_ ? 0 : fighter.strength - 25;
    fighter.magic_weaponry = skill_of(character, skills().magic_weaponry);
    fighter.parry_skill = skill_of(character, skills().parry);
    if (const auto* weapon = weapon_in_hand(character, items); weapon != nullptr && weapon->skill > 0) {
        fighter.weapon_skill = skill_of(character, weapon->skill);
    }

    int strike = 0;
    int pieces = 0;
    int qualities = 0;
    double skill = 0.9;
    for_each_bonus_item(character, items, steam_version_, [&](const ItemRecord& item, const auto& carried) {
        const bool piece = is_piece_of_armour(item, steam_version_);
        // Only the Steam release counts a lowered shield as armour.
        const float left = percent_left(item, carried.condition);
        if (steam_version_ && (piece || item.category == ItemRecord::Shield)) {
            fighter.armour += worn_rating(item.armour, left);
        } else if (piece) {
            fighter.armour += item.armour;
        }
        if (item.category == ItemRecord::Shield) {
            fighter.shield = item.armour;
            fighter.shield_left = left;
        }
        fighter.armour += item.armour_bonus + bonus_of(carried.make, armour_bonus);
        (steam_version_ ? fighter.dodge : fighter.worn_parry) += item.parry_bonus + bonus_of(carried.make, dodge_bonus);
        fighter.damage_bonus_percent += item.damage_bonus_percent;
        strike += item.strike_bonus + bonus_of(carried.make, strike_bonus);
        if (!steam_version_) {
            const int missing = shortfall(item, character);
            strike -= missing;
            fighter.worn_parry -= missing;
        }
        if (steam_version_ && piece) {
            const int grade = grade_of(item, carried.make);
            ++pieces;
            qualities += grade;
            skill += skill_with(item, grade, character);
        }
    });
    fighter.strike += 2 * strike;
    fighter.parry += fighter.worn_parry;
    if (steam_version_) {
        fighter.skill += strike;
        fighter.armour_skill = std::clamp(skill, 0.25, 1.5);
        fighter.armour_quality = pieces > 0 ? qualities / pieces : 0;
    }
    return fighter;
}

std::array<int, 6> CombatRules::resistances(const data::Character& character, const data::ItemTable& items,
                                            const data::Race& race) const {
    enum : std::size_t { magic, fire, petrification, poison, ice, gas };
    std::array<int, 6> percent{};
    std::ranges::copy(race.resistances, percent.begin());
    for_each_bonus_item(character, items, steam_version_, [&](const data::ItemRecord& item, const auto& carried) {
        for (std::size_t i = 0; i < percent.size(); ++i) {
            if (item.category != data::ItemRecord::Shield && item.resistances[i] != 0) {
                percent[i] = std::min(percent[i] + item.resistances[i], 100);
            }
            percent[i] += bonus_of(carried.make, resistance_bonuses[i]);
        }
    });
    const auto add = [&](int heraldry, std::initializer_list<std::size_t> types) {
        for (const auto type : types) {
            percent[type] += (character.heraldries >> heraldry & 1U) != 0 ? 10 : 0;
        }
    };
    add(5, {fire});
    add(10, {poison});
    add(20, {magic});
    add(23, {fire, ice});
    add(24, {petrification});
    add(27, {poison});
    add(31, {magic, fire, petrification, poison, ice, gas});
    add(32, {poison});
    add(33, {magic, fire, petrification, poison, ice, gas});
    std::ranges::transform(percent, percent.begin(), [](int each) { return std::min(each, 100); });
    return percent;
}

CombatRules::Sheet CombatRules::sheet(const data::Character& character, const data::ItemTable& items,
                                      bool with_gear) const {
    const auto fighter = player_fighter(character, items);
    const int over = fighter.strength - 25;
    const int least_agile_ms = collectors::attack_interval_ms(0);
    int interval_ms = collectors::attack_interval_ms(fighter.agility);
    Sheet sheet{.strike = fighter.dexterity,
                .damage_percent = std::max(over, 0),
                .parry = fighter.parry - fighter.worn_parry,
                .influence = attribute_in_use(character, data::Honor) / 2};
    if (with_gear) {
        sheet.strike += (fighter.strike - fighter.dexterity) / 2;
        sheet.damage_percent += fighter.damage_bonus_percent - over;
        sheet.parry += fighter.worn_parry;
        interval_ms = std::max(delay_ms(character, items), min_attack_delay_ms);
        for_each_bonus_item(character, items, steam_version_, [&](const data::ItemRecord& item, const auto& carried) {
            sheet.influence += item.influence_bonus + bonus_of(carried.make, influence_bonus);
        });
    }
    const auto added = added_by_heraldries(character);
    sheet.strike += added.strike;
    sheet.damage_percent += added.damage_percent;
    sheet.speed_percent += added.speed_percent;
    sheet.parry += added.parry;
    sheet.influence += added.influence;
    // The whole sum is cut to an integer, towards 0.
    sheet.speed_percent = (100 * least_agile_ms + (sheet.speed_percent - 100) * interval_ms) / interval_ms;
    return sheet;
}

CombatRules::FightNumbers CombatRules::fight_numbers(const data::Character& character,
                                                     const data::ItemTable& items) const {
    using data::PackSlot;
    auto fighter = player_fighter(character, items);
    const auto* in_main_hand = melee_weapon_of(character, items);
    fighter.weapon_skill =
        in_main_hand != nullptr && in_main_hand->skill > 0 ? skill_of(character, in_main_hand->skill) : 0;
    const auto added = added_by_heraldries(character);
    fighter.dodge += added.parry;

    int critical = critical_chance(fighter.dexterity);
    int main_bonus = 0;
    int second_bonus = 0;
    const data::ItemRecord* second_weapon = nullptr;
    each_worn(character, items, [&](const data::ItemRecord& item, const data::Character::Carried& carried) {
        critical += item.critical_bonus + bonus_of(carried.make, critical_bonus);
        const int bonus = bonus_of(carried.make, damage_bonus);
        if (item.category != data::ItemRecord::Weapon || carried.slot == PackSlot::MainHand) {
            main_bonus += bonus;
        } else if (carried.slot == PackSlot::SecondHand) {
            second_weapon = &item;
            second_bonus += bonus;
        }
    });
    // `004fe260`: the percent of each end is cut to an integer, towards 0.
    const auto damage_of = [&](const formats::Dice& dice, int bonus) {
        const auto with_bonus = [&](int points) {
            return points + points * (fighter.damage_bonus_percent + added.damage_percent) / 100;
        };
        const int base = static_cast<int>(dice.base) + bonus;
        const auto count = static_cast<int>(dice.count);
        return FightNumbers::Damage{with_bonus(base + count),
                                    with_bonus(base + count * static_cast<int>(dice.sides))};
    };
    if (in_main_hand == nullptr && items.count() >= empty_hand) {
        in_main_hand = &items.item(empty_hand);
    }
    const int interval_ms = std::max(delay_ms(character, items), min_attack_delay_ms);
    const int more_armour = StatusRules(steam_version_).armour_percent(character.status_effects);
    const double share = share_of_armour(fighter, std::clamp(fighter.armour_quality, 1, 10), more_armour, 0.0);
    return {.strike = std::clamp(80 + fighter.dexterity + fighter.skill + added.strike, 5, 100),
            .damage = in_main_hand != nullptr ? damage_of(in_main_hand->damage, main_bonus) : FightNumbers::Damage{},
            .second_damage = second_weapon != nullptr ? std::optional(damage_of(second_weapon->damage, second_bonus))
                                                      : std::nullopt,
            .critical = critical / 100.0,
            // An integer division, so 0, 100 or 200 before the heraldries.
            .speed = added.speed_percent + 100 * (collectors::attack_interval_ms(0) / interval_ms) - 100,
            .parry = parry_chance(fighter, 0.0),
            .dodge = dodge_chance(fighter, 0.0),
            .protection = std::floor(share * 10.0) / 10.0};
}

int CombatRules::damage_past_armour(int damage, std::optional<int> attacker_level, const Fighter& target,
                                    std::minstd_rand& random) const {
    return steam_version_ ? reduce_by_armour(*this, damage, attacker_level.value_or(target.level), target,
                                             target.armour_percent, random)
                          : damage;
}

Fighter CombatRules::attacker(const data::Character& character, const data::ItemTable& items,
                              const data::ItemRecord& weapon, std::uint8_t style, bool second) const {
    constexpr int two_hand = 7;
    constexpr int dual_weapon = 8;
    constexpr int dual_two_hand = 49;
    constexpr int light_weapons = 2;
    constexpr int medium_weapons = 3;
    constexpr int light_dual = 7;
    constexpr int medium_dual = 8;
    constexpr int second_hit_penalty = 10;
    const auto level = [&](int skill) { return skill_of(character, skill); };
    auto fighter = player_fighter(character, items);
    fighter.weapon_skill = 0;
    if (counts_kung_fu(style)) {
        fighter.kung_fu = level(skills().kung_fu);
        // The Steam release counts Kung Fu as the skill of the weapon and as a strike bonus.
        (steam_version_ ? fighter.skill : fighter.strike) += 2 * fighter.kung_fu;
        fighter.weapon_skill = steam_version_ ? 0 : fighter.kung_fu;
    } else if (steam_version_) {
        const bool two_handed = weapon.has(data::ItemRecord::TwoHanded);
        const auto lowered_to_average = [](int skill, int other) {
            return other < skill ? (skill + other) / 2 : skill;
        };
        int skill = character.level;
        if (weapon.skill > 0) {
            skill = level(weapon.skill);
            skill = two_handed ? lowered_to_average(skill, level(two_hand)) : skill;
            skill = second ? lowered_to_average(skill, level(two_handed ? dual_two_hand : dual_weapon))
                           : skill;
        }
        fighter.skill += skill;
    } else if (weapon.skill > 0) {
        fighter.weapon_skill = level(weapon.skill) / (second ? 2 : 1);
        fighter.strike += 2 * fighter.weapon_skill;
    }
    if (second && !steam_version_) {
        fighter.strike -= second_hit_penalty;
        fighter.strike += weapon.skill == medium_weapons  ? level(medium_dual)
                          : weapon.skill == light_weapons ? level(light_dual)
                                                          : 0;
    }
    return fighter;
}

int CombatRules::shortfall_of_gear(const data::Character& character, const data::ItemTable& items) const {
    int missing = 0;
    if (!steam_version_) {
        for_each_bonus_item(character, items, false, [&](const data::ItemRecord& item, const auto& /*carried*/) {
            missing += shortfall(item, character);
        });
    }
    return missing;
}

std::int32_t CombatRules::max_hit_points(const data::Character& character) const {
    const int vitality = attribute_in_use(character, data::Vitality);
    return steam_version_ ? steam::max_hit_points(classes_of(character), character.level, vitality)
                          : collectors::max_hit_points(vitality);
}

std::int32_t CombatRules::max_mana(const data::Character& character) const {
    const int intellect = attribute_in_use(character, data::Intellect);
    return steam_version_ ? steam::max_mana(classes_of(character), character.level, intellect) : 0;
}

std::int32_t CombatRules::natural_healing(const data::Character& character, const data::ItemTable& items, float seconds,
                                          bool interrupted, float& clock) const {
    const auto& on = character.status_effects;
    const int missing = max_hit_points(character) - character.hit_points;
    const int vitality = attribute_in_use(character, data::Vitality);
    const bool heals =
        missing > 0 && vitality > 0 && !on.has(data::Condition::Poisoned) && !on.has(data::Condition::Diseased);
    if (steam_healing_ && on.stone) {
        return 0;
    }
    if (steam_healing_ && (!heals || interrupted)) {
        clock = 0.0F;
        return 0;
    }
    // In the Collector's Edition the clock also runs while nothing is missing, so the first wound closes at once.
    clock += seconds;
    if (!heals || on.stone) {
        return 0;
    }
    constexpr int min_gear_ms = 50;
    int gear_ms = 0;
    int gear_percent = 0;
    for_each_bonus_item(character, items, steam_version_, [&](const data::ItemRecord& item, const auto&) {
        if (steam_version_) {
            gear_percent += truncated(item.regeneration_seconds * 100.0F);
        } else if (const int ms = truncated(item.regeneration_seconds * 1000.0F); ms > 0) {
            gear_ms = std::max(gear_ms == 0 ? ms : gear_ms * ms / (gear_ms + ms), min_gear_ms);
        }
    });
    const float gear_factor = gear_percent != 0 ? static_cast<float>(gear_percent) / 100.0F : 1.0F;
    const float gear_interval = static_cast<float>(gear_ms) * 0.001F;
    if (steam_healing_) {
        const float rate = static_cast<float>(character.level + vitality) / 10.0F * gear_factor +
                           (gear_ms > 0 ? 1.0F / gear_interval : 0.0F);
        const int points = truncated(clock * rate);
        // The original takes points × rate off the clock, not points / rate.
        clock = std::max(clock - static_cast<float>(points) * rate, 0.0F);
        return std::min(points, missing);
    }
    constexpr float min_interval = 0.05F;
    float interval = std::max(10.0F - static_cast<float>(vitality) * 0.05F, min_interval);
    if (gear_ms > 0) {
        interval = std::max(gear_interval * interval / (gear_interval + interval), min_interval);
    }
    interval = std::max(interval / gear_factor, min_interval);
    const int points = truncated(std::floor(clock) / interval);
    clock -= static_cast<float>(points) * interval;
    return std::min(points, missing);
}

std::int32_t CombatRules::max_breath(const data::Character& character) const {
    constexpr int max_skill_breath = 60;
    const int unskilled = attribute_in_use(character, data::Vitality) + 10;
    const int skill_breath = 10 * skill_of(character, skills().athletics);
    return unskilled + (steam_survival_ ? skill_breath + 10 : std::min(skill_breath, max_skill_breath));
}

std::int32_t CombatRules::drowning_damage(const data::Character& character, std::minstd_rand& random) const {
    const int tenth = max_hit_points(character) / 10;
    return std::max(tenth, 1) + 1 + below(random, std::max(tenth, 2));
}

float CombatRules::pace_in_gear(const data::Character& character, const data::ItemTable& items) const {
    if (!steam_version_) {
        return 1.0F;
    }
    int worn = 0;
    int pieces = 0;
    float weight = 0.0F;
    float mastery = 0.0F;
    each_worn(character, items, [&](const data::ItemRecord& item, const data::Character::Carried& carried) {
        if (!is_piece_of_armour(item, steam_version_)) {
            return;
        }
        ++worn;
        weight += 0.5F;
        if (item.skill < cloth || item.skill > plate) {
            return;
        }
        ++pieces;
        weight += static_cast<float>(item.skill - cloth);
        // The skill in a heavier kind of armour counts as well.
        int level = 0;
        for (int skill = item.skill; skill <= plate; ++skill) {
            level = std::max(level, skill_of(character, skill));
        }
        mastery += static_cast<float>(level - std::max(grade_of(item, carried.make), 1));
    });
    const float borne = static_cast<float>(attribute_in_use(character, data::Strength)) / 40.0F;
    const float burden = std::max((worn > 0 ? weight / static_cast<float>(worn) : 0.0F) - borne, 0.0F);
    const float ease = pieces > 0 ? mastery / static_cast<float>(pieces) : 0.0F;
    return std::clamp(1.0F - 0.1F * burden + 0.1F * ease, 0.75F, 1.35F);
}

std::int32_t CombatRules::fall_damage(const data::Character& character, float height,
                                      std::minstd_rand& random) const {
    constexpr float harmless = 4096.0F;
    if (height < harmless) {
        return 0;
    }
    const bool acrobat = has_heraldry(character, acrobat_heraldry);
    const int skill_height = 512 * skill_of(character, skills().athletics);
    if (steam_survival_) {
        const float safe = static_cast<float>((acrobat ? 4608 : 3072) + skill_height);
        const int over = truncated(height - safe);
        if (over < 1024) {
            return 0;
        }
        const int tenth = std::max(character.hit_points / 10, 1);
        const float share = static_cast<float>(over) / (3.0F * safe);
        const int half = truncated(share * static_cast<float>(character.hit_points - tenth)) / 2;
        return tenth + half + 1 + below(random, std::max(half, 2));
    }
    const int over = truncated(height) - 3072 - (acrobat ? 1024 : 0) - skill_height;
    if (over < 512) {
        return 0;
    }
    const auto dice = static_cast<std::uint32_t>(over / 1024);
    return roll({dice, dice + 1, static_cast<std::uint32_t>(over % 1024 / 512)}, random);
}

Weapon CombatRules::weapon(const data::ItemRecord& item, const std::optional<data::ItemMake>& make,
                           const std::optional<std::int32_t>& condition) const {
    auto damage = item.damage;
    damage.base += static_cast<std::uint32_t>(std::max(bonus_of(make, damage_bonus), 0));
    return {damage, item.accuracy, steam_version_ ? grade_of(item, make) : 1, percent_left(item, condition)};
}

std::int32_t CombatRules::hit_points(const MonsterRecord& kind, std::int32_t rolled, float strength) const {
    if (!is_scaled(kind) || strength <= 1.0F) {
        return rolled;
    }
    const auto points = static_cast<float>(rolled);
    return steam_version_ ? std::clamp(truncated(strength * points), 1, 65535)
                          : std::min(truncated((strength - 1.0F) * points * 0.5F + 0.5F + points), 32500);
}

std::int32_t CombatRules::experience(const MonsterRecord& kind, float strength) const {
    const auto worth = static_cast<std::int32_t>(kind.experience);
    if (!is_scaled(kind) || strength <= 1.0F) {
        return worth;
    }
    const auto as_float = static_cast<float>(worth);
    return steam_version_ ? worth + truncated(as_float * (strength - 1.0F) * 0.25F + 0.5F)
                          : truncated((strength - 1.0F) * as_float * 0.25F + 0.5F + as_float);
}

float CombatRules::speed(const MonsterRecord& kind, float strength) const {
    const auto speed = static_cast<float>(kind.speed);
    if (!is_scaled(kind) || speed <= 0.0F) {
        return speed;
    }
    if (strength > 1.0F) {
        return (strength - 1.0F) * speed * 0.25F + 0.5F + speed;
    }
    const bool slower = steam_version_ && strength < 1.0F;
    return slower ? std::max(static_cast<float>(truncated(static_cast<float>(speed * 0.8))), 1.0F) : speed;
}

float CombatRules::attack_delay(const MonsterRecord& kind, float strength) const {
    return delay_after(attack_base_delay_ms, kind, strength);
}

float CombatRules::shot_delay(const MonsterRecord& kind, float strength) const {
    return delay_after(shot_base_delay_ms, kind, strength);
}

float CombatRules::delay_after(double attack_ms, const MonsterRecord& kind, float strength) const {
    const auto delay = static_cast<float>(kind.delay);
    const auto scaled = [&] {
        if (steam_version_) {
            return truncated(delay / strength);
        }
        return strength > 1.0F   ? truncated(delay - ((strength - 1.0F) * delay * 0.5F + 0.5F))
               : strength < 1.0F ? truncated((1.0F - strength) * delay * 0.5F + 0.5F + delay)
                                 : static_cast<int>(kind.delay);
    };
    const int record_delay = is_scaled(kind) ? scaled() : static_cast<int>(kind.delay);
    return static_cast<float>((attack_ms + record_delay) / 1000.0);
}

int CombatRules::delay_ms(const data::Character& character, const data::ItemTable& items) const {
    int wait_ms = collectors::attack_interval_ms(attribute_in_use(character, data::Agility));
    for_each_bonus_item(character, items, steam_version_, [&](const data::ItemRecord& item, const auto& carried) {
        wait_ms += item.attack_delay + bonus_of(carried.make, delay_bonus);
        wait_ms += steam_version_ ? 0 : 25 * shortfall(item, character);
    });
    return wait_ms;
}

float CombatRules::attack_delay(const data::Character& character, const data::ItemTable& items) const {
    return static_cast<float>(std::max(delay_ms(character, items), min_attack_delay_ms)) / 1000.0F;
}

float CombatRules::shot_delay(const data::Character& character, const data::ItemTable& items, bool thrown) const {
    return static_cast<float>(std::max(delay_ms(character, items), 0) + (thrown ? 600 : 700)) / 1000.0F;
}

// Steam `004389d0`.
float CombatRules::attack_speed(const data::Character& character, std::uint8_t stance) const {
    constexpr std::uint8_t two_daggers = 3;
    const float level_factor = 1.0F + 0.02F * static_cast<float>(character.level);
    return !steam_version_ ? 1.0F : stance == two_daggers ? 0.8F * level_factor : level_factor;
}

AttackResult CombatRules::resolve_attack(const Fighter& attacker, const Weapon& weapon, const Fighter& target,
                                         std::minstd_rand& random) const {
    return steam_version_ ? resolve_steam_attack(*this, attacker, weapon, target, random)
                          : resolve_collectors_attack(attacker, weapon, target, random);
}

void CombatRules::empower(Fighter& attacker, Weapon& weapon) const {
    attacker = with_style(attacker, {.strike = steam_version_ ? 10 : 5});
    weapon.doubles_damage = true;
}

AttackResult CombatRules::resolve_missile(Fighter attacker, const Weapon& missile, const Fighter& target, float beyond,
                                          std::minstd_rand& random) const {
    constexpr float lost_every = 3072.0F;
    const int farther = static_cast<int>(std::max(beyond, 0.0F) / lost_every);
    if (!steam_version_) {
        return resolve_collectors_missile(attacker, missile, target, farther, random);
    }
    attacker.skill -= farther;
    return resolve_steam_attack(*this, attacker, missile, target, random, true);
}

std::int32_t CombatRules::condition_after(const AttackResult& result, const HeldShield& shield,
                                          std::minstd_rand& random) const {
    constexpr int max_skill = 1000;
    const auto& [item, condition, skill, grade] = shield;
    if (result.on_shield <= 1 || !can_wear(item)) {
        return condition;
    }
    int stands = item.armour;
    if (steam_version_) {
        stands = worn_rating(stands, percent_left(item, condition));
        if (skill) {
            const int known = std::clamp(*skill, 0, max_skill);
            stands = std::min(static_cast<int>(((known - grade) * 0.1 + 2.0) * stands), known);
        }
        stands = std::max(stands, 1);
    }
    const int damage = unblocked_damage(result.on_shield, stands, steam_version_, random);
    if (damage == 0 || (steam_version_ && damage < 2 && below(random, 2) == 0)) {
        return condition;
    }
    return condition_after_wear(damage, item, condition, steam_version_, random);
}

void CombatRules::set_condition(data::Character& character, std::size_t place, std::int32_t left) const {
    if (left == 0 && !steam_version_) {
        character.carried.erase(character.carried.begin() + static_cast<std::ptrdiff_t>(place));
    } else {
        character.carried[place].condition = left;
    }
}

void CombatRules::wear_shield(data::Character& character, const data::ItemTable& items, const AttackResult& result,
                              std::minstd_rand& random) const {
    constexpr int shields = 16;
    const auto place = place_of_worn(
        character, items, [](const data::ItemRecord& item) { return item.category == data::ItemRecord::Shield; });
    if (!place || !result.has_hit_shield()) {
        return;
    }
    const auto& carried = character.carried[*place];
    const auto& item = items.item(static_cast<std::size_t>(carried.item));
    const auto was = condition_of(item, carried.condition);
    const auto left =
        condition_after(result,
                        {item, was, item.skill == shields ? std::optional(skill_of(character, shields)) : std::nullopt,
                         grade_of(item, carried.make)},
                        random);
    if (left != was) {
        set_condition(character, *place, left);
    }
}

int CombatRules::wear_armour(data::Character& character, const data::ItemTable& items, const AttackResult& result,
                             std::minstd_rand& random) const {
    using data::ItemRecord;
    // The kinds of armour in the order that a hit looks for them. It takes the first one worn whose `below` is above a
    // random number from 0 to 99.
    struct Piece {
        ItemRecord::Category category;
        std::uint16_t kind;
        int below;
    };
    constexpr std::array<Piece, 7> pieces{{{ItemRecord::Armour, 0, 35},
                                           {ItemRecord::Armour, 1, 50},
                                           {ItemRecord::Armour, 7, 65},
                                           {ItemRecord::Armour, 5, 80},
                                           {ItemRecord::Armour, 3, 90},
                                           {ItemRecord::Armour, 4, 95},
                                           {ItemRecord::Jewellery, 2, 100}}};
    if (result.on_armour <= 1 || (steam_version_ ? character.level < min_wear_level : below(random, 100) >= 50)) {
        return 0;
    }
    const int drawn = below(random, 100);
    std::optional<std::size_t> place;
    for (const auto& piece : pieces) {
        if (!place && drawn < piece.below) {
            place = place_of_worn(character, items, [&](const ItemRecord& item) {
                return item.category == piece.category && item.kind == piece.kind;
            });
        }
    }
    if (!place) {
        return 0;
    }
    const auto& carried = character.carried[*place];
    const auto& item = items.item(static_cast<std::size_t>(carried.item));
    if (!can_wear(item)) {
        return item.armour;
    }
    const auto was = condition_of(item, carried.condition);
    int stands = item.armour;
    if (steam_version_) {
        stands = worn_rating(stands, percent_left(item, was));
        if (item.skill >= cloth && item.skill <= plate) {
            stands += skill_of(character, item.skill) - grade_of(item, carried.make);
        }
    }
    stands = std::max(stands + below(random, 3) - below(random, 3), 1);
    if (const int damage = unblocked_damage(result.on_armour, stands, steam_version_, random); damage > 0) {
        set_condition(character, *place, condition_after_wear(damage, item, was, steam_version_, random));
    }
    return stands;
}

std::int32_t CombatRules::weapon_after(const AttackResult& result, const data::ItemRecord& item, std::int32_t condition,
                                       const Fighter& target, int armour, std::minstd_rand& random) const {
    const bool on_shield = result.on_shield > 0;
    const int damage = on_shield ? result.on_shield : result.on_armour;
    if (!steam_version_ || damage <= 1 || !can_wear(item)) {
        return condition;
    }
    const int stands = on_shield ? worn_rating(target.shield, target.shield_left) : armour;
    const int lost = below(random, std::min(below(random, std::max(stands, 2)), damage / 2) + 1);
    return std::max(condition - lost, 0);
}

void CombatRules::wear_weapon(data::Character& character, const data::ItemTable& items, const AttackResult& result,
                              const Fighter& target, std::minstd_rand& random, bool second) const {
    const auto* held = second ? second_hand_item(character, items) : carried_in_hand(character, items);
    if (character.level < min_wear_level || held == nullptr) {
        return;
    }
    const auto& item = items.item(static_cast<std::size_t>(held->item));
    const auto was = condition_of(item, held->condition);
    if (const auto left = weapon_after(result, item, was, target, target.armour / 2, random); left != was) {
        set_condition(character, static_cast<std::size_t>(held - character.carried.data()), left);
    }
}

bool CombatRules::roll_instant_counter(const AttackResult& result, std::minstd_rand& random) const {
    switch (result.outcome) {
    case AttackResult::Outcome::Blocked: return steam_version_ ? result.countered : below(random, 2) == 0;
    case AttackResult::Outcome::Missed:
    case AttackResult::Outcome::Parried:
    case AttackResult::Outcome::Dodged: return below(random, steam_version_ ? 3 : 2) == 0;
    case AttackResult::Outcome::Absorbed:
    case AttackResult::Outcome::Hit: return false;
    }
    return false;
}

Sparks sparks_of(std::size_t body_type) {
    switch (body_type) {
    case 43:
    case 61: return {640.0F};
    case 25:
    case 40:
    case 87:
    case 88:
    case 89:
    case 90: return {1024.0F};
    case 63:
    case 149:
    case 150: return {1024.0F, 768.0F, 109, 118};
    case 152: return {1280.0F};
    default: return {};
    }
}

bool has_shield_wear(std::size_t body_type) {
    constexpr std::array<std::size_t, 12> others{25, 40, 43, 61, 63, 87, 88, 89, 90, 149, 150, 152};
    return std::ranges::find(others, body_type) == others.end();
}

bool is_felt_when_stopped(std::size_t body_type) {
    constexpr std::array<std::size_t, 20> big{8,  16, 25, 35, 36, 40, 44, 51,  61,  63,
                                              69, 72, 73, 74, 79, 83, 146, 149, 150, 152};
    return std::ranges::find(big, body_type) != big.end();
}

std::optional<std::uint8_t> hit_effect_of(const data::ItemRecord& item, const Fighter& attacker) {
    return effect_kind_of(strike_effect_of(item, attacker));
}

float push_of(const AttackResult& result, const Fighter& attacker, const Fighter& target, bool less) {
    constexpr std::array<std::size_t, 9> never_pushed{500, 501, 544, 552, 569, 605, 606, 740, 744};
    const bool felt = result.outcome == AttackResult::Outcome::Hit ||
                      (!less && result.has_sparks() && is_felt_when_stopped(attacker.body_type));
    if (!felt || result.force <= 0 || !attacker.pushes ||
        std::ranges::find(never_pushed, target.kind) != never_pushed.end()) {
        return 0.0F;
    }
    const float added = added_push(attacker.body_type);
    const float min_push = attacker.is_player || added > 0.0F ? 3072.0F : 1536.0F;
    const auto force = static_cast<float>(less ? result.force / 2 : result.force);
    const float push = std::min(128.0F * force + min_push, 5120.0F) + added;
    const auto weight = static_cast<float>(std::min(target.weight, 200));
    return push * push_share(target.body_type) * (1.0F - 0.0008F * weight);
}

HitReaction CombatRules::hit_reaction(const DamageTaken& damage, bool recently_hurt, std::size_t body_type,
                                      std::minstd_rand& random, int iron_will) const {
    using Severity = Stagger::Severity;
    if (is_felt_when_stopped(body_type) && damage.lost < 5 + below(random, 5)) {
        return {};
    }
    const bool slight = steam_version_ ? recently_hurt || std::int64_t{damage.lost} * 20 <= damage.max_hit_points
                                       : recently_hurt && damage.lost <= below(random, damage.left) + 2;
    if (slight) {
        return {.slight = true};
    }
    auto felt = std::int64_t{damage.lost};
    if (iron_will > 0) {
        felt -= (steam_version_ ? iron_will * felt / 20 : 0) + below(random, iron_will + 2);
        if (felt < 1) {
            return {};
        }
    }
    int hardness = 0;
    if (steam_version_) {
        hardness = static_cast<int>(felt * 20 / std::max(damage.max_hit_points, 1));
        if (hardness < 2) {
            return {};
        }
    } else {
        for (; felt > 0; felt /= 3) {
            ++hardness;
        }
    }
    hardness = std::min(hardness, 6);
    // Only the goblins and one beast can be knocked down.
    constexpr std::size_t goblin = 20;
    constexpr std::size_t goblin_mage = 31;
    constexpr std::size_t goblin_mage_of_flame = 155;
    constexpr std::size_t borloth = 73;
    if ((body_type == goblin || body_type == goblin_mage || body_type == goblin_mage_of_flame) && hardness > 1 &&
        below(random, 2) == 0) {
        return {Stagger{Severity::Knockdown, 1.75F}};
    }
    if (body_type == borloth && hardness >= 4 && below(random, 3) == 0) {
        return {Stagger{Severity::Knockdown, 4.0F}};
    }
    // At the boundary between two stagger levels, a coin flip decides.
    const bool coin = below(random, 2) != 0;
    const int medium = steam_version_ ? 3 : 2;
    auto severity = Severity::Heavy;
    if (hardness < medium || (!steam_version_ && hardness == medium && coin)) {
        severity = Severity::Light;
    } else if (hardness == medium || (hardness == medium + 1 && coin)) {
        severity = Severity::Medium;
    }
    constexpr std::array<int, 3> more_tenths{1, 3, 9};
    return {Stagger{severity, static_cast<float>(hardness + more_tenths[static_cast<std::size_t>(severity)]) / 10.0F}};
}

} // namespace odl::rules

#include "engine/rules/fight.h"

#include "engine/rules/afflictions.h"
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
constexpr double wait_of_a_blow_ms = 500.0;
constexpr double wait_of_a_shot_ms = 1166.0;

double percent(std::minstd_rand& random) { return below(random, 10000) / 100.0; }

// The games round each step of this arithmetic to a float, which their Direct3D device sets the processor to, and
// cut the fraction off (1.5C `005af0cc`, Steam `0067ac70`). The steps below are in the games' order.
int whole(float value) { return static_cast<int>(value); }

bool is_scaled(const MonsterRecord& kind) { return (kind.flags & MonsterRecord::Unscaled) == 0; }

template <typename Use>
void each_worn(const data::Character& member, const data::ItemTable& items, Use use) {
    for (const auto& carried : member.carried) {
        if (carried.worn && carried.item > 0 && static_cast<std::size_t>(carried.item) <= items.count()) {
            use(items.item(static_cast<std::size_t>(carried.item)), carried);
        }
    }
}

// The place in `carried` of the last worn item that `is_it` accepts.
template <typename Is>
std::optional<std::size_t> place_of_worn(const data::Character& member, const data::ItemTable& items, Is is_it) {
    std::optional<std::size_t> place;
    each_worn(member, items, [&](const data::ItemRecord& item, const data::Character::Carried& carried) {
        if (is_it(item)) {
            place = static_cast<std::size_t>(&carried - member.carried.data());
        }
    });
    return place;
}

// Steam `0041e5a0`: what an armour piece adds to the member's armour multiplier, based on the five armour skills. A
// skill near that of the piece counts less the further away it is.
double skill_with(const data::ItemRecord& piece, int quality, const data::Character& member) {
    const int asked = piece.skill;
    if (asked < cloth || asked > plate) {
        return 0.0;
    }
    int known = -quality;
    for (int skill = cloth; skill <= plate; ++skill) {
        known += skill_of(member, skill) / (std::abs(asked - skill) + 1);
    }
    return 0.02 * (asked - 10) * (known <= 0 ? known : std::min(known * 0.5, 5.0));
}

// What Kung Fu adds to the damage of a punch or a kick.
int harm_of_kung_fu(const Fighter& attacker, std::minstd_rand& random) {
    const auto level = static_cast<std::uint32_t>(attacker.kung_fu);
    return level > 0 ? roll({1, level + 1, level / 2}, random) : 0;
}

// 1.5C `00426d60`: one roll is used for both the parry and the armour check. The Parry skill counts `parries` times.
Blow collectors_blow(const Fighter& attacker, const Weapon& weapon, const Fighter& target, std::minstd_rand& random,
                     int parries = 2) {
    const int drawn = below(random, 100);
    if (drawn > collectors::chance_to_hit(attacker.strike, target.parry + parries * target.parry_skill)) {
        return {Blow::End::Parried};
    }
    int harm = roll(weapon.harm, random);
    if (const int share = harm * attacker.more_harm; share != 0) {
        harm += share / 100;
        // The remainder of the share is the percent chance of one more point.
        if (below(random, 100) < std::abs(share) % 100) {
            harm += share < 0 ? -1 : 1;
        }
    }
    if (target.guards && target.shield > 0) {
        return {Blow::End::Blocked, 0, harm, harm};
    }
    const int on_armour = harm;
    const int accuracy = weapon.accuracy + attacker.kung_fu / 2;
    if (drawn > collectors::chance_to_hit(attacker.strike + 2 * accuracy, target.armour - attacker.weapon_skill)) {
        return {Blow::End::Stopped, 0, harm, 0, on_armour};
    }
    harm += harm_of_kung_fu(attacker, random);
    if (!attacker.member && target.member && harm > 1) {
        harm -= below(random, 2);
    }
    harm = std::max(harm, 0);
    return {Blow::End::Hit, harm, harm, 0, on_armour};
}

// 1.5C `00428ba0`: a blow without the attacker's damage bonus. A creature brings 10 less against it.
Blow collectors_missile(Fighter attacker, const Weapon& missile, Fighter target, int farther,
                        std::minstd_rand& random) {
    attacker.strike -= 2 * farther;
    attacker.more_harm = 0;
    attacker.weapon_skill = 0;
    if (!target.member) {
        target.parry -= 10;
        target.armour -= 10;
    }
    return collectors_blow(attacker, missile, target, random, 1);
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
float share_of_a_push(std::size_t body_type) {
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

// Steam `0042b0d0`: how much of a blow's damage gets through a raised shield, in percent. A shield in full
// condition blocks all of it.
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

// Steam `00427eb0` and `00426150`: the damage that gets through the armour of `target`. `more_armour` is in percent.
int past_armour(const Fights& rules, int force, int attacker_level, const Fighter& target, int more_armour,
                std::minstd_rand& random) {
    const double factor = rules.strength_of_a_creature(random);
    const int keeps = factor > 1.0 ? static_cast<int>(factor + 0.5) : 0;
    const int quality = std::clamp(target.member ? target.armour_quality - keeps : target.level / 5 + keeps, 1, 10);
    const double armour = std::max(target.armour * (1.0 + more_armour / 100.0) * target.armour_skill, 0.0);
    const double share = std::clamp(armour / (1.0 + target.level / 10.0) / (1.0 + quality / 10.0) -
                                        gap_between(attacker_level, target.level),
                                    0.0, 75.0);
    const auto off = static_cast<int>(std::floor(force * share / 100.0));
    return std::max(force - (off > 0 ? off : below(random, 2)), 0);
}

// Steam `0042b0d0`. A missile (`0042d9b0`) rolls its damage in its own way, and a raised shield that still has a rating
// stops all of it.
Blow steam_blow(const Fights& rules, const Fighter& attacker, const Weapon& weapon, const Fighter& target,
                std::minstd_rand& random, bool missile = false) {
    const double gap = gap_between(attacker.level, target.level);
    const double factor = rules.strength_of_a_creature(random);
    double base = 90.0;
    if (attacker.member != target.member && factor > 1.0) {
        base += attacker.member ? -5.0 * factor : 5.0 * factor;
    } else if (attacker.member != target.member && factor < 1.0) {
        base = attacker.member ? 95.0 : 80.0;
    }
    // A creature with a negative parry in its record is easier to hit by that amount.
    const int easier = !target.member && target.agility < 0 ? -target.agility : 0;
    const double aim = 0.2 * (attacker.dexterity + attacker.skill + easier) / (1.0 + (attacker.level - 1) / 100.0);
    if (percent(random) < std::clamp(100.0 - (base + gap + aim), 0.0, 95.0) && !attacker.never_misses) {
        return {Blow::End::Missed};
    }
    const bool is_open = target.dodges == Fighter::Dodges::None;
    const double parry =
        target.parry_skill > 0 && !is_open
            ? std::max((target.parry_skill + 0.5 * target.weapon_skill) / (1.0 + target.level / 10.0) - gap / 5.0, 0.0)
            : 0.0;
    const double quickness = (0.2 * target.agility / (1.0 + (target.level - 1) / 100.0) - gap / 5.0) *
                             (target.dodges == Fighter::Dodges::Half ? 0.5 : 1.0);
    const double dodge = is_open ? 0.0 : std::max(quickness + target.dodge, 0.0);
    const double drawn = percent(random);
    if (drawn < parry) {
        return {Blow::End::Parried};
    }
    if (drawn < parry + dodge) {
        return {Blow::End::Dodged};
    }
    const int quality = std::max(weapon.quality, 1);
    double harm = 0.0;
    if (missile) {
        // A creature that shoots at a member of a lower level counts as that level.
        const bool outranks = !attacker.member && target.member && target.level < attacker.level;
        const int rolled = roll(weapon.harm, random);
        harm = rolled + rolled * (outranks ? target.level : attacker.level) / 10.0;
    } else {
        harm = worn_rating(roll(weapon.harm, random), weapon.left) +
               static_cast<int>(attacker.strength / 10.0 * quality) - quality;
    }
    harm += harm * attacker.more_harm / 100.0;
    harm += harm_of_kung_fu(attacker, random);
    if (attacker.weakened) {
        harm *= 0.75;
    } else if (attacker.member && below(random, 10000) < 300 + 100 * attacker.dexterity / 7) {
        harm *= 2.0;
    }
    if (!attacker.member && target.member && factor > 1.0) {
        harm *= factor;
    } else if (!attacker.member && target.member && factor < 1.0 && target.level < 4 && harm > 1.0) {
        harm -= below(random, 2);
    }
    const int on_shield = target.guards && target.shield > 0 ? static_cast<int>(harm) : 0;
    if (target.guards && target.shield > 0) {
        const bool answered = !missile && !target.member && below(random, 2) == 0;
        const bool stopped = answered || (missile && worn_rating(target.shield, target.shield_left) > 0);
        harm = stopped ? 0.0 : harm * share_let_through(target, random) / 100.0;
        if (harm < 1.0) {
            return {Blow::End::Blocked, 0, on_shield, on_shield, 0, answered};
        }
    }
    const auto force = std::max(static_cast<int>(harm), 0);

    const int more_armour = std::max(target.armour_percent - 5 * weapon.accuracy - attacker.kung_fu, -75);
    return {Blow::End::Hit, past_armour(rules, force, attacker.level, target, more_armour, random), force, on_shield,
            force};
}

steam::Classes classes_of(const data::Character& member) {
    const auto taken = [&](std::size_t slot) {
        return static_cast<std::uint8_t>(std::max<int>(member.classes[slot], 0));
    };
    return {taken(0), taken(1)};
}

// The damage that gets past an item which withstands `stands` points of it, and so wears the item. 0 for none.
int damage_past(int harm, int stands, bool steam_version, std::minstd_rand& random) {
    if (harm <= 1 || harm <= (steam_version ? below(random, stands + 1) : stands)) {
        return 0;
    }
    for (int i = 1; i <= stands; ++i) {
        harm -= below(random, steam_version ? i / 2 + 2 : i + 1);
    }
    return std::max(harm, 1);
}

// The condition of an item after damage got past it. 0 when it breaks.
std::int32_t condition_worn_by(int harm, const data::ItemRecord& item, std::int32_t condition, bool steam_version,
                               std::minstd_rand& random) {
    const int lost = below(random, std::max(harm, 2));
    const auto left = std::max(condition - lost, 0);
    if (steam_version || lost == 0) {
        return left;
    }
    // An item with less than half of its durability left can break whenever it wears.
    return below(random, item.durability) < item.durability / 2 + left ? left : 0;
}

// The kinds of the bonuses of a find that count in a fight.
enum Bonus : int { armour_bonus = 7, dodge_bonus = 8, strike_bonus = 9, delay_bonus = 11, harm_bonus = 12 };

int bonus_of(const data::Character::Carried& carried, Bonus kind) {
    return carried.make ? carried.make->bonus(kind) : 0;
}

// Calls `use` for each worn item that adds its bonuses. In the Collector's Edition the only weapon that does is the one
// in the main hand.
template <typename Use>
void each_item_that_adds(const data::Character& member, const data::ItemTable& items, bool steam_version, Use use) {
    const auto* in_hand = carried_in_hand(member, items);
    each_worn(member, items, [&](const data::ItemRecord& item, const data::Character::Carried& carried) {
        if (steam_version || item.category != data::ItemRecord::Weapon || &carried == in_hand) {
            use(item, carried);
        }
    });
}

// 1.5C `004def50`: how far a member falls short of the Strength and of the skill level that a worn item requires. A
// member that lacks a medium or heavy skill altogether falls short by 5 or 10 more.
int shortfall(const data::ItemRecord& item, const data::Character& member) {
    using data::ItemRecord;
    constexpr std::uint16_t belt = 2;
    const int of_strength = std::max(item.required_strength - attribute_in_use(member, data::Strength), 0);
    const bool has_a_skill = item.category == ItemRecord::Weapon || item.category == ItemRecord::Armour ||
                             item.category == ItemRecord::Shield ||
                             (item.category == ItemRecord::Jewellery && item.kind == belt);
    if (!has_a_skill || item.skill < 1 || item.required_skill_level < 1) {
        return of_strength;
    }
    const auto without = [&](int skill, int more) { return skill_of(member, skill) < 1 ? more : 0; };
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
    return of_strength + std::max(item.required_skill_level - skill_of(member, item.skill) + more, 0);
}

// The Steam release spares the armour and the weapons of members below this level.
constexpr int first_level_of_wear = 5;

} // namespace

Fights::Fights(bool steam_version, int difficulty)
    : steam_version_(steam_version),
      difficulty_(difficulty < 1    ? 0.65F
                  : difficulty == 1 ? 1.0F
                  : !steam_version  ? 1.75F
                  : difficulty == 2 ? 2.0F
                                    : 3.0F) {}

float Fights::strength_of_a_creature(std::minstd_rand& random, int tenths) const {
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

Fighter Fights::creature(const MonsterRecord& kind, float strength, std::minstd_rand& random) const {
    // The Collector's Edition cuts the fraction off the sum, so a value below 0 rises by 1 even at a strength of 1.
    const auto scaled = [&](std::int16_t value) {
        if (!is_scaled(kind)) {
            return static_cast<int>(value);
        }
        return steam_version_ ? value + whole(10.0F * (strength - 1.0F) + 0.5F)
                              : whole((strength - 1.0F) * 10.0F + 0.5F + static_cast<float>(value));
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

Fighter Fights::member(const data::Character& character, const data::ItemTable& items) const {
    using data::ItemRecord;
    constexpr std::uint16_t belt = 2;
    constexpr std::uint16_t bracers = 4;
    Fighter fighter;
    fighter.member = true;
    fighter.level = character.level;
    fighter.strength = attribute_in_use(character, data::Strength);
    fighter.dexterity = attribute_in_use(character, data::Dexterity);
    fighter.agility = attribute_in_use(character, data::Agility);
    fighter.strike = fighter.dexterity;
    fighter.parry = collectors::parry(fighter.dexterity, fighter.agility);
    fighter.more_harm = steam_version_ ? 0 : fighter.strength - 25;
    fighter.magic_weaponry = skill_of(character, skills().magic_weaponry);
    fighter.parry_skill = skill_of(character, skills().parry);
    if (const auto* weapon = weapon_in_hand(character, items); weapon != nullptr && weapon->skill > 0) {
        fighter.weapon_skill = skill_of(character, weapon->skill);
    }

    int strike = 0;
    int pieces = 0;
    int qualities = 0;
    double skill = 0.9;
    each_item_that_adds(character, items, steam_version_, [&](const ItemRecord& item, const auto& carried) {
        const bool piece = item.category == ItemRecord::Armour ||
                           (item.category == ItemRecord::Jewellery &&
                            (item.kind == belt || (steam_version_ && item.kind == bracers)));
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
        fighter.armour += item.armour_bonus + bonus_of(carried, armour_bonus);
        (steam_version_ ? fighter.dodge : fighter.worn_parry) += item.parry_bonus + bonus_of(carried, dodge_bonus);
        fighter.more_harm += item.damage_bonus_percent;
        strike += item.strike_bonus + bonus_of(carried, strike_bonus);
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

std::array<int, 6> Fights::resistances(const data::Character& member, const data::ItemTable& items,
                                       const data::Race& race) const {
    enum : std::size_t { magic, fire, petrification, poison, ice, gas };
    // The kinds of the bonuses of a find that add to a resistance.
    constexpr std::array<int, 6> bonuses{15, 16, 19, 18, 17, 20};
    std::array<int, 6> percent{};
    std::ranges::copy(race.resistances, percent.begin());
    each_item_that_adds(member, items, steam_version_, [&](const data::ItemRecord& item, const auto& carried) {
        for (std::size_t i = 0; i < percent.size(); ++i) {
            if (item.category != data::ItemRecord::Shield && item.resistances[i] != 0) {
                percent[i] = std::min(percent[i] + item.resistances[i], 100);
            }
            percent[i] += carried.make ? carried.make->bonus(bonuses[i]) : 0;
        }
    });
    const auto add = [&](int heraldry, std::initializer_list<std::size_t> types) {
        for (const auto type : types) {
            percent[type] += (member.heraldries >> heraldry & 1U) != 0 ? 10 : 0;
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

int Fights::harm_past_armour(int harm, std::optional<int> attacker_level, const Fighter& target,
                             std::minstd_rand& random) const {
    return steam_version_ ? past_armour(*this, harm, attacker_level.value_or(target.level), target, target.armour_percent,
                                       random) : harm;
}

Fighter Fights::striker(const data::Character& character, const data::ItemTable& items, const data::ItemRecord& weapon,
                        std::uint8_t style, bool second) const {
    constexpr int two_hand = 7;
    constexpr int dual_weapon = 8;
    constexpr int dual_two_hand = 49;
    constexpr int light_weapons = 2;
    constexpr int medium_weapons = 3;
    constexpr int light_dual = 7;
    constexpr int medium_dual = 8;
    constexpr int less_strike_of_a_second_hit = 10;
    const auto level = [&](int skill) { return skill_of(character, skill); };
    auto fighter = member(character, items);
    fighter.weapon_skill = 0;
    if (counts_kung_fu(style)) {
        fighter.kung_fu = level(skills().kung_fu);
        // The Steam release counts Kung Fu as the skill of the weapon and as a strike bonus.
        (steam_version_ ? fighter.skill : fighter.strike) += 2 * fighter.kung_fu;
        fighter.weapon_skill = steam_version_ ? 0 : fighter.kung_fu;
    } else if (steam_version_) {
        const bool two_handed = weapon.has(data::ItemRecord::TwoHanded);
        const auto no_higher_than_halfway_to = [](int skill, int other) {
            return other < skill ? (skill + other) / 2 : skill;
        };
        int skill = character.level;
        if (weapon.skill > 0) {
            skill = level(weapon.skill);
            skill = two_handed ? no_higher_than_halfway_to(skill, level(two_hand)) : skill;
            skill = second ? no_higher_than_halfway_to(skill, level(two_handed ? dual_two_hand : dual_weapon))
                           : skill;
        }
        fighter.skill += skill;
    } else if (weapon.skill > 0) {
        fighter.weapon_skill = level(weapon.skill) / (second ? 2 : 1);
        fighter.strike += 2 * fighter.weapon_skill;
    }
    if (second && !steam_version_) {
        fighter.strike -= less_strike_of_a_second_hit;
        fighter.strike += weapon.skill == medium_weapons  ? level(medium_dual)
                          : weapon.skill == light_weapons ? level(light_dual)
                                                          : 0;
    }
    return fighter;
}

int Fights::shortfall_of_gear(const data::Character& member, const data::ItemTable& items) const {
    int missing = 0;
    if (!steam_version_) {
        each_item_that_adds(member, items, false, [&](const data::ItemRecord& item, const auto& /*carried*/) {
            missing += shortfall(item, member);
        });
    }
    return missing;
}

std::int32_t Fights::most_hit_points(const data::Character& member) const {
    const int vitality = attribute_in_use(member, data::Vitality);
    return steam_version_ ? steam::most_hit_points(classes_of(member), member.level, vitality)
                          : collectors::most_hit_points(vitality);
}

std::int32_t Fights::most_mana(const data::Character& member) const {
    const int intellect = attribute_in_use(member, data::Intellect);
    return steam_version_ ? steam::most_mana(classes_of(member), member.level, intellect) : 0;
}

std::int32_t Fights::most_breath(const data::Character& member) const {
    constexpr int most_by_skill = 60;
    const int unskilled = attribute_in_use(member, data::Vitality) + 10;
    return unskilled + (steam_version_ ? 10 * (skill_of(member, 32) + 1)
                                       : std::min(10 * skill_of(member, 18), most_by_skill));
}

std::int32_t Fights::harm_of_drowning(const data::Character& member, std::minstd_rand& random) const {
    const int tenth = most_hit_points(member) / 10;
    return std::max(tenth, 1) + 1 + below(random, std::max(tenth, 2));
}

Weapon Fights::weapon(const data::ItemRecord& item, const std::optional<data::ItemMake>& make,
                      const std::optional<std::int32_t>& condition) const {
    auto harm = item.damage;
    harm.base += static_cast<std::uint32_t>(make ? std::max(make->bonus(harm_bonus), 0) : 0);
    return {harm, item.accuracy, steam_version_ ? grade_of(item, make) : 1, percent_left(item, condition)};
}

std::int32_t Fights::hit_points(const MonsterRecord& kind, std::int32_t rolled, float strength) const {
    if (!is_scaled(kind) || strength <= 1.0F) {
        return rolled;
    }
    const auto points = static_cast<float>(rolled);
    return steam_version_ ? std::clamp(whole(strength * points), 1, 65535)
                          : std::min(whole((strength - 1.0F) * points * 0.5F + 0.5F + points), 32500);
}

std::int32_t Fights::experience(const MonsterRecord& kind, float strength) const {
    const auto worth = static_cast<std::int32_t>(kind.experience);
    if (!is_scaled(kind) || strength <= 1.0F) {
        return worth;
    }
    const auto as_float = static_cast<float>(worth);
    return steam_version_ ? worth + whole(as_float * (strength - 1.0F) * 0.25F + 0.5F)
                          : whole((strength - 1.0F) * as_float * 0.25F + 0.5F + as_float);
}

float Fights::speed(const MonsterRecord& kind, float strength) const {
    const auto speed = static_cast<float>(kind.speed);
    if (!is_scaled(kind) || speed <= 0.0F) {
        return speed;
    }
    if (strength > 1.0F) {
        return (strength - 1.0F) * speed * 0.25F + 0.5F + speed;
    }
    const bool slower = steam_version_ && strength < 1.0F;
    return slower ? std::max(static_cast<float>(whole(static_cast<float>(speed * 0.8))), 1.0F) : speed;
}

float Fights::wait_after_a_blow(const MonsterRecord& kind, float strength) const {
    return wait_after(wait_of_a_blow_ms, kind, strength);
}

float Fights::wait_after_a_shot(const MonsterRecord& kind, float strength) const {
    return wait_after(wait_of_a_shot_ms, kind, strength);
}

float Fights::wait_after(double of_the_attack_ms, const MonsterRecord& kind, float strength) const {
    const auto delay = static_cast<float>(kind.delay);
    const auto scaled = [&] {
        if (steam_version_) {
            return whole(delay / strength);
        }
        return strength > 1.0F   ? whole(delay - ((strength - 1.0F) * delay * 0.5F + 0.5F))
               : strength < 1.0F ? whole((1.0F - strength) * delay * 0.5F + 0.5F + delay)
                                 : static_cast<int>(kind.delay);
    };
    const int of_its_record = is_scaled(kind) ? scaled() : static_cast<int>(kind.delay);
    return static_cast<float>((of_the_attack_ms + of_its_record) / 1000.0);
}

int Fights::delay_ms(const data::Character& member, const data::ItemTable& items) const {
    int wait_ms = collectors::blow_interval_ms(attribute_in_use(member, data::Agility));
    each_item_that_adds(member, items, steam_version_, [&](const data::ItemRecord& item, const auto& carried) {
        wait_ms += item.attack_delay + bonus_of(carried, delay_bonus);
        wait_ms += steam_version_ ? 0 : 25 * shortfall(item, member);
    });
    return wait_ms;
}

float Fights::wait_after_a_blow(const data::Character& member, const data::ItemTable& items) const {
    constexpr int least_ms = 200;
    return static_cast<float>(std::max(delay_ms(member, items), least_ms)) / 1000.0F;
}

float Fights::wait_after_a_shot(const data::Character& member, const data::ItemTable& items, bool thrown) const {
    return static_cast<float>(std::max(delay_ms(member, items), 0) + (thrown ? 600 : 700)) / 1000.0F;
}

// Steam `004389d0`.
float Fights::quickness_of_swings(const data::Character& member, std::uint8_t holding) const {
    constexpr std::uint8_t two_daggers = 3;
    const float of_the_level = 1.0F + 0.02F * static_cast<float>(member.level);
    return !steam_version_ ? 1.0F : holding == two_daggers ? 0.8F * of_the_level : of_the_level;
}

Blow Fights::blow(const Fighter& attacker, const Weapon& weapon, const Fighter& target,
                  std::minstd_rand& random) const {
    return steam_version_ ? steam_blow(*this, attacker, weapon, target, random)
                          : collectors_blow(attacker, weapon, target, random);
}

Blow Fights::missile(Fighter attacker, const Weapon& missile, const Fighter& target, float beyond,
                     std::minstd_rand& random) const {
    constexpr float lost_every = 3072.0F;
    const int farther = static_cast<int>(std::max(beyond, 0.0F) / lost_every);
    if (!steam_version_) {
        return collectors_missile(attacker, missile, target, farther, random);
    }
    attacker.skill -= farther;
    return steam_blow(*this, attacker, missile, target, random, true);
}

std::int32_t Fights::condition_after(const Blow& blow, const HeldShield& shield, std::minstd_rand& random) const {
    constexpr int most_skill = 1000;
    const auto& [item, condition, skill, grade] = shield;
    if (blow.on_shield <= 1 || !can_wear(item)) {
        return condition;
    }
    int stands = item.armour;
    if (steam_version_) {
        stands = worn_rating(stands, percent_left(item, condition));
        if (skill) {
            const int known = std::clamp(*skill, 0, most_skill);
            stands = std::min(static_cast<int>(((known - grade) * 0.1 + 2.0) * stands), known);
        }
        stands = std::max(stands, 1);
    }
    const int harm = damage_past(blow.on_shield, stands, steam_version_, random);
    if (harm == 0 || (steam_version_ && harm < 2 && below(random, 2) == 0)) {
        return condition;
    }
    return condition_worn_by(harm, item, condition, steam_version_, random);
}

void Fights::set_condition(data::Character& member, std::size_t place, std::int32_t left) const {
    if (left == 0 && !steam_version_) {
        member.carried.erase(member.carried.begin() + static_cast<std::ptrdiff_t>(place));
    } else {
        member.carried[place].condition = left;
    }
}

void Fights::wear_shield(data::Character& member, const data::ItemTable& items, const Blow& blow,
                         std::minstd_rand& random) const {
    constexpr int shields = 16;
    const auto place = place_of_worn(
        member, items, [](const data::ItemRecord& item) { return item.category == data::ItemRecord::Shield; });
    if (!place || !blow.meets_shield()) {
        return;
    }
    const auto& carried = member.carried[*place];
    const auto& item = items.item(static_cast<std::size_t>(carried.item));
    const auto was = condition_of(item, carried.condition);
    const auto left = condition_after(
        blow,
        {item, was, item.skill == shields ? std::optional(skill_of(member, shields)) : std::nullopt,
         grade_of(item, carried.make)},
        random);
    if (left != was) {
        set_condition(member, *place, left);
    }
}

int Fights::wear_armour(data::Character& member, const data::ItemTable& items, const Blow& blow,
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
    if (blow.on_armour <= 1 || (steam_version_ ? member.level < first_level_of_wear : below(random, 100) >= 50)) {
        return 0;
    }
    const int drawn = below(random, 100);
    std::optional<std::size_t> place;
    for (const auto& piece : pieces) {
        if (!place && drawn < piece.below) {
            place = place_of_worn(member, items, [&](const ItemRecord& item) {
                return item.category == piece.category && item.kind == piece.kind;
            });
        }
    }
    if (!place) {
        return 0;
    }
    const auto& carried = member.carried[*place];
    const auto& item = items.item(static_cast<std::size_t>(carried.item));
    if (!can_wear(item)) {
        return item.armour;
    }
    const auto was = condition_of(item, carried.condition);
    int stands = item.armour;
    if (steam_version_) {
        stands = worn_rating(stands, percent_left(item, was));
        if (item.skill >= cloth && item.skill <= plate) {
            stands += skill_of(member, item.skill) - grade_of(item, carried.make);
        }
    }
    stands = std::max(stands + below(random, 3) - below(random, 3), 1);
    if (const int harm = damage_past(blow.on_armour, stands, steam_version_, random); harm > 0) {
        set_condition(member, *place, condition_worn_by(harm, item, was, steam_version_, random));
    }
    return stands;
}

std::int32_t Fights::weapon_after(const Blow& blow, const data::ItemRecord& item, std::int32_t condition,
                                  const Fighter& target, int armour, std::minstd_rand& random) const {
    const bool on_shield = blow.on_shield > 0;
    const int harm = on_shield ? blow.on_shield : blow.on_armour;
    if (!steam_version_ || harm <= 1 || !can_wear(item)) {
        return condition;
    }
    const int stands = on_shield ? worn_rating(target.shield, target.shield_left) : armour;
    const int lost = below(random, std::min(below(random, std::max(stands, 2)), harm / 2) + 1);
    return std::max(condition - lost, 0);
}

void Fights::wear_weapon(data::Character& member, const data::ItemTable& items, const Blow& blow,
                         const Fighter& target, std::minstd_rand& random, bool second) const {
    const auto* held = second ? carried_in_second_hand(member, items) : carried_in_hand(member, items);
    if (member.level < first_level_of_wear || held == nullptr) {
        return;
    }
    const auto& item = items.item(static_cast<std::size_t>(held->item));
    const auto was = condition_of(item, held->condition);
    if (const auto left = weapon_after(blow, item, was, target, target.armour / 2, random); left != was) {
        set_condition(member, static_cast<std::size_t>(held - member.carried.data()), left);
    }
}

bool Fights::answers_at_once(const Blow& blow, std::minstd_rand& random) const {
    switch (blow.end) {
    case Blow::End::Blocked: return steam_version_ ? blow.answered : below(random, 2) == 0;
    case Blow::End::Missed:
    case Blow::End::Parried:
    case Blow::End::Dodged: return below(random, steam_version_ ? 3 : 2) == 0;
    case Blow::End::Stopped:
    case Blow::End::Hit: return false;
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

bool wears_out_its_shield(std::size_t body_type) {
    constexpr std::array<std::size_t, 12> others{25, 40, 43, 61, 63, 87, 88, 89, 90, 149, 150, 152};
    return std::ranges::find(others, body_type) == others.end();
}

bool is_felt_though_stopped(std::size_t body_type) {
    constexpr std::array<std::size_t, 20> big{8,  16, 25, 35, 36, 40, 44, 51,  61,  63,
                                              69, 72, 73, 74, 79, 83, 146, 149, 150, 152};
    return std::ranges::find(big, body_type) != big.end();
}

std::optional<std::uint8_t> hit_effect_of(const data::ItemRecord& item, const Fighter& striker) {
    return effect_kind_of(strike_effect_of(item, striker));
}

float push_of(const Blow& blow, const Fighter& striker, const Fighter& target, bool less) {
    constexpr std::array<std::size_t, 9> never_pushed{500, 501, 544, 552, 569, 605, 606, 740, 744};
    const bool felt = blow.end == Blow::End::Hit ||
                      (!less && blow.throws_sparks() && is_felt_though_stopped(striker.body_type));
    if (!felt || blow.force <= 0 || !striker.pushes ||
        std::ranges::find(never_pushed, target.kind) != never_pushed.end()) {
        return 0.0F;
    }
    const float added = added_push(striker.body_type);
    const float least = striker.member || added > 0.0F ? 3072.0F : 1536.0F;
    const auto force = static_cast<float>(less ? blow.force / 2 : blow.force);
    const float push = std::min(128.0F * force + least, 5120.0F) + added;
    const auto weight = static_cast<float>(std::min(target.weight, 200));
    return push * share_of_a_push(target.body_type) * (1.0F - 0.0008F * weight);
}

Shock Fights::shock(const Harm& harm, bool shaken, std::size_t body_type, std::minstd_rand& random,
                    int iron_will) const {
    using How = Reeling::How;
    if (is_felt_though_stopped(body_type) && harm.lost < 5 + below(random, 5)) {
        return {};
    }
    const bool slight = steam_version_ ? shaken || std::int64_t{harm.lost} * 20 <= harm.most
                                       : shaken && harm.lost <= below(random, harm.left) + 2;
    if (slight) {
        return {.slight = true};
    }
    auto felt = std::int64_t{harm.lost};
    if (iron_will > 0) {
        felt -= (steam_version_ ? iron_will * felt / 20 : 0) + below(random, iron_will + 2);
        if (felt < 1) {
            return {};
        }
    }
    int hardness = 0;
    if (steam_version_) {
        hardness = static_cast<int>(felt * 20 / std::max(harm.most, 1));
        if (hardness < 2) {
            return {};
        }
    } else {
        for (; felt > 0; felt /= 3) {
            ++hardness;
        }
    }
    hardness = std::min(hardness, 6);
    // Only the goblins and one beast can be thrown on their backs.
    constexpr std::size_t goblin = 20;
    constexpr std::size_t goblin_mage = 31;
    constexpr std::size_t goblin_mage_of_flame = 155;
    constexpr std::size_t borloth = 73;
    if ((body_type == goblin || body_type == goblin_mage || body_type == goblin_mage_of_flame) && hardness > 1 &&
        below(random, 2) == 0) {
        return {Reeling{How::ThrownDown, 1.75F}};
    }
    if (body_type == borloth && hardness >= 4 && below(random, 3) == 0) {
        return {Reeling{How::ThrownDown, 4.0F}};
    }
    // At the boundary between two stagger levels, a coin flip decides.
    const bool coin = below(random, 2) != 0;
    const int plain = steam_version_ ? 3 : 2;
    auto how = How::Hard;
    if (hardness < plain || (!steam_version_ && hardness == plain && coin)) {
        how = How::Lightly;
    } else if (hardness == plain || (hardness == plain + 1 && coin)) {
        how = How::Plainly;
    }
    constexpr std::array<int, 3> more_tenths{1, 3, 9};
    return {Reeling{how, static_cast<float>(hardness + more_tenths[static_cast<std::size_t>(how)]) / 10.0F}};
}

} // namespace odl::rules

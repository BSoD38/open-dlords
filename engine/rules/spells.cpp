#include "engine/rules/spells.h"

#include "engine/rules/collectors_rules.h"
#include "engine/rules/dice.h"
#include "engine/rules/item_quality.h"
#include "engine/rules/status_effects.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace odl::rules {

namespace {

using data::Condition;
using data::DamageType;
using data::Status;
using formats::Dice;
using Work = SpellEffect::Work;
using Centre = SpellEffect::Centre;
using Whom = SpellEffect::Whom;
using StreamDamageMode = SpellEffect::StreamDamageMode;
using Effects = std::array<SpellEffect, data::SpellTable::max_spells>;

constexpr DamageTraits magic{DamageType::Magic};
constexpr DamageTraits fire{DamageType::Fire};
constexpr DamageTraits petrification{DamageType::Petrification};
constexpr DamageTraits ice{DamageType::Ice};
constexpr DamageTraits gas{DamageType::Gas, false, false, false};
constexpr DamageTraits untyped{};
// The variants that the streams use.
constexpr DamageTraits still_magic{DamageType::Magic, true, false};
constexpr DamageTraits still_gas{DamageType::Gas, false, false};
constexpr DamageTraits bloodless{std::nullopt, true, true, false};

constexpr std::uint16_t types(std::initializer_list<int> numbers) {
    unsigned bits = 0;
    for (const int number : numbers) {
        bits |= 1U << number;
    }
    return static_cast<std::uint16_t>(bits);
}
constexpr std::uint16_t undead = types({2, 4, 7});
constexpr std::uint16_t evil = types({2, 3, 4, 6, 7});
constexpr std::uint16_t living = types({0, 1, 8, 9, 11});

constexpr std::uint8_t dispel_sparks = 102;
constexpr std::uint8_t healing_light = 62;
constexpr std::uint8_t possession_sign = 14;

constexpr std::uint32_t bits(std::initializer_list<Condition> conditions) {
    std::uint32_t all = 0;
    for (const auto condition : conditions) {
        all |= 1U << static_cast<unsigned>(condition);
    }
    return all;
}
constexpr std::uint32_t holds = bits({Condition::Asleep, Condition::Paralysed, Condition::Frozen, Condition::InVines});

SpellEffect blast(const Dice& dice, const DamageTraits& damage_traits, const ScalingValue& radius, float full_within) {
    return {.work = Work::Damage,
            .centre = Centre::Point,
            .whom = Whom::Foes,
            .one_target = false,
            .scales = true,
            .dice = dice,
            .radius = radius,
            .full_within = full_within,
            .damage_traits = damage_traits};
}

SpellEffect bolt(const Dice& dice, const DamageTraits& damage_traits) {
    return {.work = Work::Damage, .scales = true, .dice = dice, .damage_traits = damage_traits};
}

// Pain Sting works on one target, but less the farther that is from the point.
SpellEffect sting(const Dice& dice) {
    auto effect = bolt(dice, magic);
    effect.centre = Centre::Point;
    effect.radius = {1536};
    effect.full_within = 2.0F / 3.0F;
    return effect;
}

SpellEffect condition_round(Centre centre, std::optional<Condition> condition, const Dice& seconds,
                            const ScalingValue& radius, float full_within, bool scales) {
    return {.work = Work::Condition,
            .centre = centre,
            .whom = Whom::ByMind,
            .one_target = false,
            .scales = scales,
            .dice = seconds,
            .radius = radius,
            .full_within = full_within,
            .damage_traits = petrification,
            .condition = condition};
}

SpellEffect condition_on_one(Condition condition, const Dice& seconds, const DamageTraits& damage_traits, bool scales) {
    return {.work = Work::Condition,
            .scales = scales,
            .dice = seconds,
            .damage_traits = damage_traits,
            .condition = condition};
}

SpellEffect status(Status status, const ScalingValue& seconds) {
    return {.work = Work::Status, .scales = seconds.step > 0, .statuses = {status}, .seconds = seconds};
}

SpellEffect party_wide(SpellEffect effect, const ScalingValue& radius) {
    effect.centre = Centre::Caster;
    effect.whom = Whom::OwnSide;
    effect.one_target = false;
    effect.scales = effect.scales || radius.step > 0;
    effect.radius = radius;
    return effect;
}

SpellEffect stream(float damage, const DamageTraits& damage_traits, bool scales) {
    return {.work = Work::Stream,
            .whom = Whom::Foes,
            .scales = scales,
            .damage_traits = damage_traits,
            .stream_damage = damage};
}

void fill_both(Effects& at) {
    for (const std::size_t spell : {6, 17, 47, 50, 55, 58, 61, 64, 66, 69, 99, 103, 130, 131, 132, 133, 139, 141}) {
        at[spell] = {.work = Work::Summon, .scales = true};
    }
    at[5] = {.work = Work::AdvanceClock, .seconds = {60}};
    at[91] = {.work = Work::Revive};
    for (const std::size_t spell : {7, 96, 107}) {
        at[spell] = {.work = Work::EnchantWeapon, .scales = true};
    }
    at[85] = at[95] = at[97] = {.work = Work::Heal, .scales = true};
    at[140] = {.work = Work::Status,
               .scales = true,
               .skill = 44,
               .statuses = {Status::Levitates, Status::Faint},
               .seconds = {30, 60},
               .creature_seconds = 10};

    for (const std::size_t spell : {9, 18, 73, 129}) {
        at[spell] = stream(0, spell == 129 ? magic : fire, false);
        at[spell].burns = true;
    }
    at[9].stream_damage = 18;
    at[18].stream_damage = 36;
    at[73].stream_damage = 28;
    at[129].stream_damage = 12;
    at[129].paralyses_by_touch = true;
    at[8] = at[10] = stream(0, gas, false);
    at[8].ills = at[10].ills = true;
    at[20] = stream(6, gas, false);
    at[21] = stream(12, gas, false);
    at[38] = stream(2, gas, true);
    for (const std::size_t spell : {20, 21, 38}) {
        at[spell].ills = at[spell].poisons = true;
    }
    at[19] = stream(12, petrification, false);
    at[19].types = living;
    at[19].with_players = true;
    at[19].stream_damage_mode = StreamDamageMode::PerSecondByDistance;
    at[19].radius = {5120};
    at[19].full_within = 0.5F;
    for (const std::size_t spell : {18, 19, 20, 21}) {
        at[spell].scales_by_level = true;
    }
    at[35] = stream(12, {DamageType::Ice, true, false}, true);
    at[35].freezes = true;
    at[37] = stream(5, still_gas, true);
    at[43] = stream(7, untyped, true);
    at[43].pushes_by_touch = true;
    at[70] = stream(7, still_magic, true);
    at[72] = stream(7, bloodless, true);
    at[119] = stream(48, untyped, true);
    at[134] = stream(7, still_gas, false);
    at[1] = stream(4, still_magic, true);
    at[24] = stream(4, still_magic, false);
    at[36] = stream(15, still_magic, true);
    at[65] = stream(20, still_magic, true);
    at[71] = stream(10, still_magic, true);
    at[83] = stream(6, still_magic, true);
    at[136] = stream(8, still_magic, false);
    at[138] = stream(7, still_magic, false);
    for (const std::size_t spell : {24, 36, 65, 71, 83, 136, 138}) {
        at[spell].shield_faces_caster = true;
    }
    for (const std::size_t spell : {8, 9, 10, 18, 20, 21, 43, 129}) {
        at[spell].stream_damage_mode = StreamDamageMode::Total;
    }
}

void fill_collectors(Effects& at) {
    constexpr float falloff_start = 0.75F;
    constexpr ScalingValue small{1536, 512, 3072};
    constexpr ScalingValue middle{2048, 1024, 4096};
    constexpr ScalingValue nova{10240, 4096, 16384};
    at[2] = blast({2, 4, 4}, magic, small, falloff_start);
    at[16] = blast({2, 4, 2}, magic, small, falloff_start);
    at[3] = blast({2, 6, 6}, fire, middle, falloff_start);
    at[33] = blast({3, 6, 12}, ice, middle, falloff_start);
    at[15] = blast({3, 3, 3}, magic, {1780, 768, 3072}, falloff_start);
    at[88] = blast({5, 5, 5}, magic, {4096, 3072, 6048}, falloff_start);
    at[88].types = evil;
    at[32] = blast({4, 6, 20}, magic, nova, falloff_start);
    at[31] = blast({4, 8, 28}, ice, nova, falloff_start);
    at[30] = blast({4, 10, 36}, fire, nova, falloff_start);
    at[79] = blast({6, 8, 38}, untyped, nova, falloff_start);
    at[79].centre = Centre::TargetOrCaster;
    at[3].burns = at[15].burns = at[30].burns = true;
    at[33].freezes = at[31].freezes = true;
    at[14] = bolt({4, 4, 8}, magic);
    at[14].types = undead;
    at[13] = sting({1, 5, 3});
    for (const std::size_t spell : {14, 30, 32, 79, 88}) {
        at[spell].shown = dispel_sparks;
    }

    constexpr ScalingValue wide{4096, 4096};
    constexpr ScalingValue near{3072, 3072};
    at[11] = condition_round(Centre::Caster, Condition::Afraid, {3, 10, 30}, wide, falloff_start, true);
    at[51] = condition_round(Centre::Caster, Condition::Asleep, {2, 10, 10}, wide, falloff_start, true);
    at[84] = condition_round(Centre::Caster, Condition::Silenced, {3, 5, 15}, wide, 0.9F, true);
    at[12] = condition_round(Centre::Caster, {}, {3, 10, 30}, wide, falloff_start, true);
    at[12].statuses = {Status::Slowed};
    at[44] = condition_round(Centre::Caster, {}, {2, 10, 10}, near, falloff_start, true);
    at[44].statuses = {Status::Weakened};
    at[49] = condition_round(Centre::Caster, {}, {2, 10, 10}, near, falloff_start, true);
    at[49].statuses = {Status::Softened};
    at[80] = condition_on_one(Condition::Charmed, {1, 10, 10}, petrification, true);
    at[77] = condition_on_one(Condition::Frozen, {2, 10, 20}, ice, true);
    at[34] = condition_on_one(Condition::InVines, {4, 5, 20}, petrification, true);
    at[34].player_dice = {3, 5, 15};

    constexpr ScalingValue minute{60, 60};
    constexpr ScalingValue half{30, 30};
    at[39] = status(Status::FreezingTouch, {7, 7});
    at[40] = status(Status::BurningHands, {7, 7});
    at[27] = status(Status::RuneArmour, minute);
    at[106] = status(Status::RuneShield, minute);
    at[28] = status(Status::Sanctuary, minute);
    at[29] = status(Status::RuneStrike, minute);
    at[105] = status(Status::Quickened, minute);
    at[116] = status(Status::RuneWarrior, half);
    at[118] = status(Status::SpittingShield, half);
    at[120] = status(Status::AntiMagicShield, half);
    at[46] = status(Status::Bloodlust, minute);
    at[53] = status(Status::Berserk, half);
    at[67] = status(Status::Hated, minute);
    at[87] = status(Status::WardOfFire, minute);
    at[98] = status(Status::WardOfIce, minute);
    at[101] = status(Status::WardOfPetrification, minute);
    at[92] = status(Status::Levitates, minute);
    at[94] = status(Status::BreathOfAir, minute);
    at[81] = status(Status::MysticVision, {60, 300});

    constexpr ScalingValue players{8192, 16384};
    at[110] = party_wide(status(Status::RuneStrike, minute), players);
    at[111] = party_wide(status(Status::RuneArmour, minute), players);
    at[113] = party_wide(status(Status::Quickened, minute), players);
    at[114] = party_wide(status(Status::RuneShield, minute), players);
    at[117] = party_wide({.work = Work::EnchantWeapon}, players);
    at[4] = {.work = Work::Heal, .scales = true, .dice = {5, 5, 15}};
    at[90] = party_wide({.work = Work::Heal, .scales = true, .dice = {5, 5, 15}, .shown = healing_light}, players);
    at[86] = {.work = Work::Heal, .scales = true, .dice = {1, 1, 0}};

    at[1].stream_damage_mode = StreamDamageMode::PerSecondByDistance;
    at[1].radius = {1792, 1792, 3584};
    at[1].full_within = 0.8F;
}

void fill_steam(Effects& at) {
    constexpr float falloff_start = 0.75F;
    at[2] = blast({2, 4, 6}, magic, {1024}, falloff_start);
    at[16] = blast({2, 4, 10}, magic, {1024}, falloff_start);
    at[41] = blast({4, 3, 8}, ice, {1024}, falloff_start);
    at[3] = blast({4, 3, 20}, fire, {2560}, 1);
    at[33] = blast({3, 5, 33}, ice, {2048}, 1);
    at[15] = blast({2, 3, 18}, magic, {1536}, 1);
    at[30] = blast({4, 4, 20}, fire, {11520}, 1);
    at[31] = blast({4, 3, 12}, ice, {7680}, 1);
    at[32] = blast({4, 5, 44}, magic, {11520}, 1);
    at[79] = blast({4, 10, 60}, untyped, {11520}, 1);
    at[79].centre = Centre::TargetOrCaster;
    at[88] = blast({7, 6, 30}, magic, {7680}, 1);
    at[88].types = evil;
    at[112] = blast({4, 3, 6}, petrification, {3840}, falloff_start);
    at[109] = blast({1, 4, 2}, petrification, {3840}, falloff_start);
    at[109].skill = 21;
    at[3].burns = at[15].burns = at[30].burns = true;
    at[33].freezes = at[31].freezes = true;
    at[41].slows = at[112].slows = true;
    at[32].paralyses = at[109].paralyses = true;
    at[14] = bolt({4, 4, 8}, magic);
    at[14].types = undead;
    at[14].weaker_on_others = at[88].weaker_on_others = true;
    at[13] = sting({2, 5, 8});
    at[42] = bolt({4, 3, 12}, ice);
    at[77] = bolt({6, 6, 74}, ice);
    at[77].freezes = true;
    at[42].shield_faces_caster = at[77].shield_faces_caster = true;
    at[115] = bolt({4, 5, 34}, magic);
    at[115].has_life_leech = true;
    for (const std::size_t spell : {14, 30, 32, 79, 88}) {
        at[spell].shown = dispel_sparks;
    }

    constexpr ScalingValue near{3840};
    at[11] = condition_on_one(Condition::Afraid, {0, 0, 10}, petrification, false);
    at[12] = {
        .work = Work::Condition, .dice = {0, 0, 15}, .damage_traits = petrification, .statuses = {Status::Slowed}};
    at[34] = condition_on_one(Condition::InVines, {0, 0, 10}, petrification, false);
    at[122] = condition_on_one(Condition::Paralysed, {0, 0, 10}, petrification, false);
    at[34].holds = at[122].holds = true;
    at[80] = condition_on_one(Condition::Charmed, {0, 0, 20}, petrification, false);
    at[51] = condition_round(Centre::Caster, Condition::Asleep, {1, 3, 12}, near, 1, false);
    at[84] = condition_round(Centre::Target, Condition::Silenced, {2, 2, 8}, {2560}, 1, false);
    at[44] = condition_round(Centre::Caster, {}, {1, 1, 60}, near, 1, false);
    at[44].statuses = {Status::Weakened};
    at[49] = at[44];
    at[49].statuses = {Status::Softened};
    at[44].whom = at[49].whom = Whom::ByMindOfBoth;
    at[45] = {.work = Work::Poison, .scales = true, .dice = {0, 0, 4}, .damage_traits = {DamageType::Poison}};
    at[63] = {.work = Work::Possession,
              .damage_traits = petrification,
              .condition = Condition::Possessed,
              .seconds = {30},
              .shown = possession_sign};

    at[29] = status(Status::RuneStrike, {0.9F});
    at[39] = status(Status::FreezingTouch, {0.9F});
    at[40] = status(Status::BurningHands, {0.9F});
    at[46] = status(Status::Bloodlust, {0.9F});
    at[82] = status(Status::OfCrystal, {0.9F});
    for (const std::size_t spell : {29, 39, 40, 46, 82}) {
        at[spell].strikes = true;
    }
    at[27] = status(Status::RuneArmour, {60});
    at[106] = status(Status::RuneShield, {60});
    at[28] = status(Status::Sanctuary, {20});
    at[105] = status(Status::Quickened, {15});
    at[116] = status(Status::RuneWarrior, {30});
    at[118] = status(Status::SpittingShield, {20});
    at[120] = status(Status::AntiMagicShield, {20});
    at[125] = status(Status::Vengeance, {15});
    at[53] = status(Status::Berserk, {60});
    at[67] = status(Status::Hated, {60});
    at[87] = status(Status::WardOfFire, {20});
    at[98] = status(Status::WardOfIce, {20});
    at[101] = status(Status::WardOfPetrification, {20});
    at[92] = status(Status::Levitates, {60});
    at[94] = status(Status::BreathOfAir, {120});
    at[81] = status(Status::MysticVision, {300});
    at[143] = status(Status::Flash, {10});
    at[144] = status(Status::DivineAura, {20});
    at[144].scales = true;
    at[144].skill = 19;
    at[144].aura = {15, 150};
    at[145] = status(Status::Sneaking, {0});
    at[140].skill = 45;
    at[142] = {.work = Work::Charge};

    constexpr ScalingValue players{15360};
    at[111] = party_wide(status(Status::RuneArmour, {60}), players);
    at[113] = party_wide(status(Status::Quickened, {15}), players);
    at[114] = party_wide(status(Status::RuneShield, {60}), players);
    at[117] = party_wide({.work = Work::EnchantWeapon}, players);
    at[4] = {.work = Work::Heal, .scales = true, .dice = {4, 3, 22}};
    at[86] = {.work = Work::Heal, .scales = true, .dice = {4, 5, 60}};
    at[90] = party_wide({.work = Work::Heal, .scales = true, .dice = {4, 4, 32}, .shown = healing_light}, {16384});
    at[100] = {.work = Work::Heal};
    at[102] = {.work = Work::Summon, .scales = true};

    at[1].stream_damage_mode = at[37].stream_damage_mode = at[72].stream_damage_mode = at[134].stream_damage_mode =
        StreamDamageMode::PerSecondByDistance;
    at[1].radius = at[37].radius = {2304};
    at[72].radius = {2048};
    at[1].full_within = at[37].full_within = at[72].full_within = 0.8F;
    at[35].stream_damage = 28;
    at[36].stream_damage = 24;
    at[37].stream_damage = 6;
    at[38].stream_damage = 4;
    at[43].stream_damage = 8;
    at[65].stream_damage = 36;
    at[70].stream_damage = 20;
    at[71].stream_damage = 12;
    at[72].stream_damage = 24;
    at[73].stream_damage = 38;
    at[73].scales = true;
    at[83].stream_damage = 10;
    at[83].damage_traits = {DamageType::Fire, true, false};
}

int truncated(float value) { return static_cast<int>(value); }

int share(int amount, int percent) { return amount * percent / 100; }

// 1.5C `0041e5f0`, Steam `00421cc0`: a tenth more for each five levels above the fifth.
int scaled_by_level(int amount, const SpellCaster& caster) {
    const int steps = caster.nobody ? 0 : std::clamp(caster.power.level / 5 - 1, 0, 20);
    return amount + steps * amount / 10;
}

// 1.5C `0041c980` for a caster whose skill is below the level of the spell. The dice shrink once nothing is left of
// what is added to them.
Dice shrunk(int count, int sides, int base, int surplus) {
    const auto max_roll = static_cast<float>(count * sides + base);
    float less = max_roll * static_cast<float>(surplus) * 0.1F - 0.5F;
    if (-truncated(less) < base) {
        base += truncated(less);
    } else {
        less += static_cast<float>(base);
        base = 0;
        for (; count > 1 && less < 0; --count) {
            less += static_cast<float>(sides);
        }
        if (less < 0 && sides > 1) {
            sides = std::max(sides + truncated(less), 2);
        }
    }
    return {static_cast<std::uint32_t>(count), static_cast<std::uint32_t>(sides), static_cast<std::uint32_t>(base)};
}

// 1.5C `0041ce50`, Steam `004214e0`: Drain Life, and what Blood Rune gives back.
int points_drained(const SpellEffect& effect, const SpellPower& power, int damage, bool steam_version,
                   std::minstd_rand& random) {
    if (!power.is_player) {
        return 0;
    }
    int points = 0;
    if (const int skill = power.drain_life; skill > 0 && below(random, 100) < skill * damage + 10) {
        points = below(random, skill) + (steam_version ? below(random, skill) : 0) + 1;
        points = std::min(points, damage / 3 + 1);
    }
    if (effect.has_life_leech) {
        points += 1 + damage / 5 + below(random, damage / 5 + 1);
    }
    return points;
}

// Steam `0041ff80` and `00429870`: a hold on a player is half as long after each recent one, and fails after three.
int held(int ms, bool is_player, int& recent) {
    constexpr int max_ms = 8000;
    if (!is_player) {
        return ms;
    }
    if (recent > 2) {
        return 0;
    }
    return std::min(ms, max_ms) >> recent++;
}

bool has_magic_ward(const SpellTarget& target) {
    return target.has(Status::RuneShield) || target.has(Status::SpittingShield) || target.has(Status::AntiMagicShield);
}

// Steam `004296c0`: the damage that gets past a raised shield.
int reduce_by_shield(int damage, const SpellTarget& target, std::minstd_rand& random) {
    const bool by_magic = has_magic_ward(target);
    const auto& fighter = target.fighter;
    const int rating = by_magic ? 5 : worn_rating(fighter.shield, fighter.shield_left);
    const float left = by_magic ? 100.0F : fighter.shield_left;
    if (below(random, 100) < 10 * (truncated(left) / 10 + 1) || below(random, damage) < rating) {
        return 0;
    }
    for (int i = 0; i < rating; ++i) {
        damage -= below(random, rating + 1);
    }
    return std::max(damage, 0);
}

bool is_healer(const SpellCaster& caster) { return !caster.nobody && caster.power.healer; }

bool affects_target_type(const SpellEffect& effect, const SpellTarget& target) {
    return effect.types == 0 ||
           (target.fighter.is_player ? effect.with_players
                                     : target.type && (effect.types >> static_cast<unsigned>(*target.type) & 1U) != 0);
}

} // namespace

void StreamDamageTicker::add(float damage) {
    left_ += damage;
    does_damage_ = does_damage_ || damage > 0;
    touched_ = true;
    ms_since_hit_ = 0;
}

StreamDamageTicker::Tick StreamDamageTicker::advance(int ms) {
    ms_ += ms;
    ms_since_hit_ += ms;
    Tick tick{.over = ms_since_hit_ > (steam_version_ ? 500 : 200)};
    const bool periodic = ms_ > (steam_version_ ? 1000 : 400);
    if (periodic) {
        ms_ = 0;
    }
    if ((!periodic && !tick.over) || (does_damage_ && left_ <= 0)) {
        return tick;
    }
    if (does_damage_) {
        tick.points = truncated(left_ + 0.5F);
        left_ = std::max(left_ - static_cast<float>(*tick.points), 0.0F);
    }
    tick.applies_statuses = touched_;
    touched_ = false;
    return tick;
}

Spells::Spells(const CombatRules& combat_rules, const data::SpellTable& spells)
    : combat_rules_(combat_rules), steam_version_(combat_rules.is_steam_version()) {
    fill_both(effects_);
    if (steam_version_) {
        fill_steam(effects_);
    } else {
        fill_collectors(effects_);
    }
    for (const auto& spell : spells.spells) {
        if (spell.number < effects_.size()) {
            effects_[spell.number].level = spell.level;
        }
    }
    for (std::size_t i = 0; i < effects_.size(); ++i) {
        effects_[i].spell = static_cast<std::uint16_t>(i);
    }
}

const SpellEffect& Spells::effect(std::size_t spell) const {
    static const SpellEffect nothing;
    return spell < effects_.size() ? effects_[spell] : nothing;
}

std::optional<SpellEffect> Spells::also(const SpellEffect& effect) const {
    if (!steam_version_ || effect.spell != 14) {
        return std::nullopt;
    }
    auto burst = blast({2, 4, 2}, magic, {1536}, 1);
    burst.spell = effect.spell;
    burst.level = effect.level;
    burst.centre = Centre::Target;
    burst.types = undead;
    burst.weaker_on_others = true;
    burst.shown = dispel_sparks;
    return burst;
}

float Spells::multiplier(const SpellCaster& caster) {
    const auto& power = caster.power;
    if (caster.nobody || !power.is_player) {
        return 1;
    }
    const float spellfire_bonus =
        power.spellfire > 0 ? std::min(0.1F + 0.05F * static_cast<float>(power.spellfire), 1.0F) : 0.0F;
    return 1 + power.heraldries + spellfire_bonus;
}

// Only a player of the Collector's Edition can be below the level of the spell.
int Spells::surplus(const SpellEffect& effect, const SpellCaster& caster) const {
    const auto& power = caster.power;
    int above = caster.nobody ? 0 : power.skill - effect.level;
    if (steam_version_ || !power.is_player) {
        return std::max(above, 0);
    }
    if (power.shortfall > 0) {
        above = (above > 0 ? above / 2 : above) - (power.shortfall + 1) / 2;
    }
    return above;
}

// 1.5C `0041c680`, Steam `00420ab0`.
float Spells::scaled(const ScalingValue& value, const SpellEffect& effect, const SpellCaster& caster) const {
    const float now = effect.scales && value.step > 0
                          ? collectors::scaled(value.base, value.step, surplus(effect, caster), multiplier(caster))
                          : value.base;
    return value.max > 0 ? std::min(now, value.max) : now;
}

// 1.5C `0041c980`, Steam `00421110`.
Dice Spells::scaled(const Dice& dice, const SpellEffect& effect, const SpellCaster& caster) const {
    if (!effect.scales) {
        return dice;
    }
    const int over = surplus(effect, caster);
    const int rolled = static_cast<int>(dice.count * dice.sides);
    int base = static_cast<int>(dice.base);
    if (over < 0) {
        return shrunk(static_cast<int>(dice.count), static_cast<int>(dice.sides), base, over);
    }
    const auto tenths = [&](int amount) {
        return static_cast<float>(amount) * static_cast<float>(over) * 0.1F + 0.5F;
    };
    if (steam_version_) {
        base += truncated(static_cast<float>(rolled + base) * (multiplier(caster) - 1));
        base += truncated(tenths(rolled + base));
    } else {
        base += truncated(tenths(rolled + base) * multiplier(caster));
    }
    return {dice.count, dice.sides, static_cast<std::uint32_t>(base)};
}

int Spells::grown(int value, const SpellEffect& effect, const SpellCaster& caster) const {
    if (!effect.scales) {
        return value;
    }
    const float multiplied = static_cast<float>(value) * multiplier(caster);
    const float more = multiplied * static_cast<float>(surplus(effect, caster)) * 0.1F + 0.5F;
    return truncated(multiplied + more);
}

float Spells::radius(const SpellEffect& effect, const SpellCaster& caster) const {
    return scaled(effect.radius, effect, caster);
}

Spells::Range Spells::range(const SpellEffect& effect, const SpellCaster& caster) const {
    const auto dice = scaled(effect.dice, effect, caster);
    const auto least = static_cast<int>(dice.base + dice.count);
    const auto most = static_cast<int>(dice.base + dice.count * dice.sides);
    if (effect.work != Work::Heal || !is_healer(caster)) {
        return {least, most};
    }
    return {least + least / 5, most + most / 5 + 1};
}

bool Spells::reaches(const SpellEffect& effect, const SpellCaster& caster, const SpellTarget& target,
                     float apart) const {
    // Of an effect round a point everybody this much farther is on the list of who may be met.
    const float beyond = effect.one_target ? 0 : 2048;
    const float within = radius(effect, caster);
    return within <= 0 || std::trunc(apart) - target.radius + 512 < within + beyond;
}

int Spells::amount_at_distance(const SpellEffect& effect, const SpellCaster& caster, const SpellTarget& target,
                               float apart, int amount) const {
    if (!reaches(effect, caster, target, apart)) {
        return 0;
    }
    const float edge = radius(effect, caster);
    const float inner = edge * effect.full_within;
    // Of an effect round a point the radius of the target counts twice.
    const float gap = std::max(std::max(std::trunc(apart) - target.radius + 512, 0.0F) -
                                   (effect.one_target ? 0 : target.radius),
                               0.0F);
    if (inner >= edge || gap <= inner) {
        return amount;
    }
    return std::clamp(truncated((edge - gap) * static_cast<float>(amount) / (edge - inner)), 0, amount);
}

bool Spells::meets(const SpellEffect& effect, const SpellCaster& caster, const SpellTarget& target,
                   bool is_caster) const {
    if (!affects_target_type(effect, target) &&
        (!effect.weaker_on_others || (effect.one_target && target.fighter.is_player))) {
        return false;
    }
    const bool is_on_player = target.fighter.is_player;
    const bool is_by_player = !caster.nobody && caster.power.is_player;
    switch (effect.whom) {
    case Whom::Anybody: return true;
    case Whom::OwnSide: return is_by_player == is_on_player;
    case Whom::Foes:
        return !is_caster && !(is_on_player && (is_by_player || (steam_version_ && caster.is_player_servant)));
    case Whom::ByMind:
        if (is_caster || caster.nobody) {
            return caster.nobody;
        }
        return is_by_player == is_on_player ? caster.possessed || caster.insane : !caster.possessed;
    case Whom::ByMindOfBoth:
        if (is_caster || caster.nobody) {
            return caster.nobody;
        }
        if (is_by_player) {
            return !is_on_player && !target.has(Condition::Possessed);
        }
        return is_on_player ? !caster.possessed
                            : caster.possessed || target.has(Condition::Possessed) || target.has(Condition::Insane);
    }
    return false;
}

int Spells::left_after_resistance(int amount, std::optional<DamageType> type, const SpellCaster& caster,
                                  SpellTarget& target, bool by_level, std::minstd_rand& random) const {
    constexpr std::size_t unharmed_by_players = 659;
    constexpr std::size_t piercing_body = 83;
    constexpr std::array<std::size_t, 2> piercing_kinds{733, 735};
    const bool is_from_player = !caster.nobody && caster.power.is_player;
    const bool is_from_creature = !caster.nobody && !caster.power.is_player;
    if ((!target.fighter.is_player && target.fighter.kind == unharmed_by_players && is_from_player) ||
        target.invulnerable || target.has(Status::Untouchable)) {
        return 0;
    }
    if (steam_version_ && target.has(Status::DivineAura)) {
        const int absorbed = std::min(amount, target.divine_aura);
        target.divine_aura -= absorbed;
        amount -= absorbed;
        if (amount <= 0) {
            return 0;
        }
    }
    if (!type) {
        return amount;
    }
    int percent = target.resistances[static_cast<std::size_t>(*type)];
    if (target.has(Status::RuneWarrior)) {
        percent += rune_warrior_resistance;
    }
    const auto ward = [&](Status status) {
        if (target.has(status)) {
            const int pierced = is_from_player ? below(random, 10 * caster.power.spellfire) : 0;
            percent = std::max(percent, 90 + below(random, 20) - pierced);
        }
    };
    if (*type != DamageType::Poison && *type != DamageType::Gas) {
        ward(Status::Sanctuary);
    }
    if (*type == DamageType::Fire) {
        ward(Status::WardOfFire);
        percent = target.has(Status::FireProof) ? 100 : percent;
    } else if (*type == DamageType::Ice) {
        ward(Status::WardOfIce);
    } else if (*type == DamageType::Petrification) {
        ward(Status::WardOfPetrification);
    }
    if (target.fighter.is_player && is_from_creature &&
        (caster.body_type == piercing_body || std::ranges::find(piercing_kinds, caster.kind) != piercing_kinds.end())) {
        percent = std::min(percent, 95) - below(random, 20);
        if (percent < 1) {
            return amount;
        }
    }
    if (percent > 99) {
        return 0;
    }
    if (by_level && !caster.nobody) {
        const int attacker = caster.power.level;
        const int defender = target.fighter.level;
        percent += steam_version_ ? percent * (defender - attacker) / 10
                                  : below(random, defender) - below(random, attacker);
    }
    if (percent < 1) {
        return amount;
    }
    const int half = std::min(percent, 95) / 2;
    const int left = amount - share(amount, half + below(random, half));
    return left < 1 ? below(random, 2) : left;
}

// 1.5C `0041a580`, Steam `00427480`.
std::optional<Burning> Spells::burning(int damage, SpellTarget& target, std::minstd_rand& random) const {
    const int strength = std::max(damage / 2, 1);
    const int ms = left_after_resistance(std::min(250 * (strength + 10), static_cast<int>(1000 * max_seconds_burning)),
                                         DamageType::Fire, {.nobody = true}, target, false, random);
    if (ms <= 0 || target.has(Status::RuneWarrior) || (steam_version_ && target.has(Status::Vengeance))) {
        return std::nullopt;
    }
    return Burning{std::max(strength, 2), static_cast<float>(ms) / 1000.0F};
}

// 1.5C `0041a230`, Steam `00429870`.
float Spells::seconds_frozen(int damage, bool one_target, SpellTarget& target, std::minstd_rand& random) const {
    const SpellCaster nobody{.nobody = true};
    const int full = steam_version_ ? static_cast<int>(1000 * steam_seconds_frozen)
                                    : std::min(250 * ((one_target ? damage / 2 : damage) + 10), 5000);
    const int ms = left_after_resistance(full, DamageType::Ice, nobody, target, false, random);
    const int chance = left_after_resistance(150, DamageType::Ice, nobody, target, false, random);
    if (chance < below(random, 100) || target.has(Status::RuneWarrior) ||
        (steam_version_ && target.has(Status::Vengeance))) {
        return 0;
    }
    return static_cast<float>(steam_version_ ? held(ms, target.fighter.is_player, target.recent_frosts) : ms) / 1000.0F;
}

// The difficulty of the Steam release, for what a creature does to a player.
int Spells::scale_by_difficulty(int damage, const SpellCaster& caster, const SpellTarget& target,
                                std::minstd_rand& random) const {
    if (!steam_version_ || caster.nobody || caster.power.is_player || !target.fighter.is_player) {
        return damage;
    }
    if (caster.power.strength > 1) {
        return truncated(static_cast<float>(damage) * caster.power.strength);
    }
    return caster.power.strength < 1 && damage > 3 ? damage - below(random, damage / 4 + 2) : damage;
}

SpellDamage Spells::strike(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target, int damage,
                           std::minstd_rand& random) const {
    SpellDamage result;
    if (damage <= 0) {
        return result;
    }
    if (effect.damage_traits.stopped_by_shields && target.fighter.guards &&
        (target.fighter.shield > 0 || has_magic_ward(target))) {
        const int past = steam_version_ ? reduce_by_shield(damage, target, random) : 0;
        if (past <= 0) {
            result.attack = {AttackResult::Outcome::Blocked, 0, damage, damage};
            return result;
        }
        result.attack.on_shield = damage;
        damage = past;
    }
    damage = left_after_resistance(damage, effect.damage_traits.type, caster, target, false, random);
    if (damage <= 0) {
        result.resisted = true;
        return result;
    }
    const auto level = caster.nobody ? std::nullopt : std::optional{caster.power.level};
    const int lost = combat_rules_.damage_past_armour(damage, level, target.fighter, random);
    result.attack = {AttackResult::Outcome::Hit, lost, damage, result.attack.on_shield, damage};
    if (lost <= 0) {
        return result;
    }
    result.pushes = effect.damage_traits.pushes;
    const int drained = effect.one_target ? damage : damage / 2 + below(random, damage / 2) + below(random, 2);
    result.leeched_hit_points =
        caster.nobody ? 0 : points_drained(effect, caster.power, drained, steam_version_, random);
    if (effect.burns) {
        result.burning = burning(damage, target, random);
    } else if (effect.freezes) {
        result.seconds_frozen = seconds_frozen(damage, effect.one_target, target, random);
    }
    result.seconds_slowed = effect.slows ? seconds_slowed : 0.0F;
    result.seconds_paralysed = effect.paralyses ? seconds_paralysed : 0.0F;
    return result;
}

SpellDamage Spells::damage(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target, float apart,
                           std::minstd_rand& random) const {
    int damage = scale_by_difficulty(roll(scaled(effect.dice, effect, caster), random), caster, target, random);
    if (!affects_target_type(effect, target)) {
        damage = effect.weaker_on_others ? damage / 4 + 1 + below(random, damage / 2 + 1) : 0;
    }
    return strike(effect, caster, target, amount_at_distance(effect, caster, target, apart, damage), random);
}

float Spells::pain_sting_seconds(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target, int lost,
                                 std::minstd_rand& random) const {
    if (lost <= 0 || effect.spell != 13) {
        return 0;
    }
    const auto sides = static_cast<std::uint32_t>(lost);
    const int ms = steam_version_ ? static_cast<int>(1000 * seconds_paralysed)
                                  : 100 * roll(scaled(Dice{1, sides, sides + 10}, effect, caster), random);
    return static_cast<float>(left_after_resistance(ms, DamageType::Petrification, caster, target, true, random)) /
           1000.0F;
}

float Spells::seconds_of_condition(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target,
                                   float apart, std::minstd_rand& random) const {
    if (effect.condition == Condition::InVines && target.has(Condition::InVines)) {
        return 0;
    }
    const bool has_player_dice = target.fighter.is_player && effect.player_dice.count > 0;
    int ms = 1000 * roll(scaled(has_player_dice ? effect.player_dice : effect.dice, effect, caster), random);
    if (effect.holds) {
        ms = held(ms, target.fighter.is_player, target.recent_holds);
    }
    ms = amount_at_distance(effect, caster, target, apart, ms);
    if (ms <= 0) {
        return 0;
    }
    return static_cast<float>(left_after_resistance(ms, effect.damage_traits.type, caster, target, true, random)) /
           1000.0F;
}

std::optional<float> Spells::seconds_of_status(const SpellEffect& effect, const SpellCaster& caster,
                                               const SpellTarget& target) const {
    if (effect.work != Work::Status) {
        return std::nullopt;
    }
    if (!target.fighter.is_player && effect.creature_seconds > 0) {
        return target.has(Status::Faint) ? std::nullopt : std::optional{effect.creature_seconds};
    }
    const float seconds = scaled(effect.seconds, effect, caster);
    if (effect.seconds.step <= 0) {
        return seconds;
    }
    return seconds < 1 ? std::nullopt : std::optional{std::trunc(seconds)};
}

int Spells::aura(const SpellEffect& effect, const SpellCaster& caster) const {
    return truncated(scaled(effect.aura, effect, caster));
}

SpellCure Spells::cure(const SpellEffect& effect, const SpellCaster& caster, int max_hit_points,
                       std::minstd_rand& random) const {
    constexpr auto poison_conditions = bits({Condition::Poisoned, Condition::Ill});
    const auto rolled = [&](const Dice& dice) {
        const int amount = roll(scaled(dice, effect, caster), random);
        return amount + (is_healer(caster) ? amount / 5 + below(random, 2) : 0);
    };
    if (effect.work != Work::Heal) {
        return {};
    }
    switch (effect.spell) {
    case 85: return steam_version_ ? SpellCure{.ends = holds}
                                   : SpellCure{.hold_seconds_reduction = static_cast<float>(rolled({3, 10, 30}))};
    case 86:
        if (!steam_version_) {
            return {.points = rolled({1, 1, static_cast<std::uint32_t>(max_hit_points)})};
        }
        break;
    case 95:
        if (steam_version_) {
            return {.ends = poison_conditions | bits({Condition::Blind})};
        }
        return {.poison_level_reduction = rolled({1, 6, 4}),
                .illness_seconds_reduction = static_cast<float>(rolled({3, 5, 15})) / 1000.0F};
    case 97:
        // It fails for a player below its level. The bonus of a Healer makes up for one level, and at times for two.
        if (!steam_version_ && rolled({1, 1, 9}) < 10) {
            return {};
        }
        return {.points = max_hit_points,
                .ends = holds | poison_conditions | bits({Condition::Afraid, Condition::Charmed, Condition::Silenced}) |
                        (steam_version_ ? bits({Condition::Blind}) : 0U),
                .ends_statuses = true};
    case 100: return {.points = max_hit_points / 2};
    default: break;
    }
    return {.points = rolled(effect.dice)};
}

// 1.5C `00425170`, Steam `004252b0`.
int Spells::poison_of_level(int level, DamageType type, const SpellCaster& caster, SpellTarget& target,
                            std::minstd_rand& random) const {
    const auto left = [&](DamageType asked) {
        return left_after_resistance(100 * level, asked, caster, target, false, random);
    };
    int min_left = left(DamageType::Poison);
    if (min_left > 0 && type != DamageType::Poison) {
        min_left = std::min(min_left, left(type));
    }
    return min_left < 1 ? 0 : std::min(min_left / 100 + 1, level);
}

int Spells::poison(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target,
                   std::minstd_rand& random) const {
    if (effect.work != Work::Poison) {
        return 0;
    }
    return poison_of_level(grown(static_cast<int>(effect.dice.base), effect, caster), DamageType::Poison, caster,
                           target, random);
}

// 1.5C `004a7160`, Steam `004c09e0`.
WeaponEnchantment Spells::enchantment(const SpellEffect& effect, const SpellCaster& caster) const {
    const float seconds = std::trunc(scaled(ScalingValue{60, 60}, effect, caster));
    switch (effect.spell) {
    case 7: return {steam_version_ ? 60.0F : std::max(seconds, 60.0F), 10, 50, 1, 95};
    case 96: return {steam_version_ ? 30.0F : seconds, 20, 35, 10, 115};
    case 107: return steam_version_ ? WeaponEnchantment{30, 10, 25, 9, 30} : WeaponEnchantment{seconds, 5, 20, 9, 30};
    case 117: return steam_version_ ? WeaponEnchantment{20, 10, 25, 9, 30} : WeaponEnchantment{60, 5, 20, 9, 30};
    default: return {};
    }
}

std::optional<float> Spells::stream_damage_in_frame(const SpellEffect& effect, const SpellCaster& caster, float seconds,
                                                    float measure, float parts) const {
    if (effect.work != Work::Stream) {
        return std::nullopt;
    }
    switch (effect.stream_damage_mode) {
    case StreamDamageMode::PerSecond: return effect.stream_damage * seconds;
    case StreamDamageMode::Total:
        return parts > 0 && measure > 0 ? std::optional{effect.stream_damage * measure / parts} : std::nullopt;
    case StreamDamageMode::PerSecondByDistance: {
        const float edge = radius(effect, caster);
        if (measure >= edge || parts <= 0) {
            return std::nullopt;
        }
        const float inner = edge * effect.full_within;
        const float part = std::min((edge - measure) / (edge - inner), 1.0F);
        return effect.stream_damage * part * seconds / parts;
    }
    }
    return std::nullopt;
}

Dice Spells::stream_tick_dice(int points) const {
    const auto n = static_cast<std::uint32_t>(points);
    return steam_version_ ? Dice{n / 2, 2, n % 2 + 1}
           : n <= 6       ? Dice{1, n - n / 2, n / 2}
                          : Dice{n / 6, 6, n % 6 + n / 6};
}

SpellDamage Spells::stream_tick_damage(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target,
                                       int points, StreamFlags& flags, std::minstd_rand& random) const {
    auto now = effect;
    now.burns = flags.burns = flags.burns || effect.burns;
    now.freezes = flags.freezes = flags.freezes || effect.freezes;
    // Ice Shards push nobody, nor does Solar Ray in the Steam release.
    flags.has_no_push = flags.has_no_push || effect.spell == 35 || (steam_version_ && effect.spell == 83);
    now.damage_traits.pushes = effect.damage_traits.pushes && !flags.has_no_push;

    int damage = roll(scaled(stream_tick_dice(points), effect, caster), random);
    damage = effect.scales_by_level ? scaled_by_level(damage, caster) : damage;
    return strike(now, caster, target, scale_by_difficulty(damage, caster, target, random), random);
}

StreamStatuses Spells::stream_statuses(const SpellEffect& effect, const SpellCaster& caster, SpellTarget& target,
                                       std::minstd_rand& random) const {
    const auto seconds_left = [&](int ms, DamageType type) {
        const int left = left_after_resistance(scaled_by_level(ms, caster), type, caster, target, true, random);
        return static_cast<float>(left) / 1000.0F;
    };
    StreamStatuses statuses;
    if (effect.paralyses_by_touch) {
        statuses.seconds_paralysed = seconds_left(500 * roll({1, 5, 1}, random), DamageType::Petrification);
    }
    if (effect.poisons) {
        const int level = scaled_by_level(2, caster) - 1;
        statuses.poison = poison_of_level(level, DamageType::Gas, caster, target, random);
    }
    if (effect.ills) {
        statuses.seconds_ill = seconds_left(1000 * roll({1, 3, 3}, random), DamageType::Gas);
    }
    if (effect.pushes_by_touch) {
        statuses.push = scaled_by_level(roll({1, 3, 0}, random), caster);
    }
    return statuses;
}

int Spells::given_back(const SpellEffect& effect, int lost, std::minstd_rand& random) {
    switch (effect.spell) {
    case 65: return lost;
    case 136: return below(random, lost);
    default: return 0;
    }
}

} // namespace odl::rules

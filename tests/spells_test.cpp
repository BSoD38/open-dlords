#include <doctest/doctest.h>

#include "engine/rules/spells.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <random>
#include <utility>

namespace {

using namespace odl;
using data::Condition;
using data::DamageType;
using data::Status;
using rules::AttackResult;
using rules::SpellCaster;
using rules::SpellTarget;
using Work = rules::SpellEffect::Work;
using Range = std::pair<int, int>;

constexpr int level_of_all = 3;

rules::Spells spells_of(bool steam_version) {
    data::SpellTable table;
    for (std::uint16_t number = 1; number < 146; ++number) {
        table.spells.push_back({.number = number, .level = level_of_all});
    }
    return {rules::CombatRules(steam_version), table};
}

SpellCaster player(int above_spell = 0, float heraldries = 0) {
    SpellCaster caster;
    caster.power = {.is_player = true, .level = 1, .skill = level_of_all + above_spell, .heraldries = heraldries};
    return caster;
}

SpellCaster creature(int level = 1) {
    SpellCaster caster;
    caster.power = {.level = level, .skill = level / 3};
    return caster;
}

const SpellCaster nobody{.nobody = true};

SpellTarget target(bool is_player = false) {
    SpellTarget target;
    target.fighter.is_player = is_player;
    target.radius = 256;
    return target;
}

template <typename Enum>
std::uint32_t bits(std::initializer_list<Enum> numbers) {
    std::uint32_t all = 0;
    for (const auto number : numbers) {
        all |= 1U << static_cast<unsigned>(number);
    }
    return all;
}

// The least and the most of many tries.
template <typename Try>
Range range_of(Try next) {
    Range range{next(), 0};
    range.second = range.first;
    for (int i = 0; i < 20'000; ++i) {
        const int value = next();
        range = {std::min(range.first, value), std::max(range.second, value)};
    }
    return range;
}

Range force_of(const rules::Spells& spells, std::size_t number, const SpellCaster& caster, const SpellTarget& at,
               float apart = 0) {
    std::minstd_rand random;
    return range_of([&] {
        auto met = at;
        return spells.damage(spells.effect(number), caster, met, apart, random).attack.force;
    });
}

} // namespace

TEST_CASE("spells: what does nothing in the Collector's Edition") {
    const auto spells = spells_of(false);
    for (const std::size_t number : {41,  42,  45,  48,  52,  54,  56,  57,  59,  60,  62,  63,  68,  74,  75,  76,  78,
                                     82,  89,  93,  100, 102, 104, 108, 109, 112, 115, 121, 122, 123, 124, 126, 127}) {
        CAPTURE(number);
        CHECK(spells.effect(number).work == Work::Nothing);
    }
    CHECK(spells.effect(0).work == Work::Nothing);
    CHECK(spells.effect(9999).work == Work::Nothing);
    CHECK(spells.effect(6).work == Work::Summon);
    CHECK(spells.effect(102).work == Work::Nothing);
    CHECK(spells_of(true).effect(102).work == Work::Summon);
}

TEST_CASE("spells: damage grows with the skill above the level of the spell") {
    const auto collectors = spells_of(false);
    CHECK(force_of(collectors, 2, nobody, target()) == Range{6, 12});
    CHECK(force_of(collectors, 2, player(), target()) == Range{6, 12});
    CHECK(force_of(collectors, 2, player(5), target()) == Range{12, 18});
    CHECK(force_of(collectors, 2, player(5, 0.2F), target()) == Range{13, 19});
    // Below the level the sum shrinks first and then the dice.
    CHECK(force_of(collectors, 2, player(-2), target()) == Range{4, 10});
    CHECK(force_of(collectors, 2, player(-3), target()) == Range{1, 4});

    auto lacks_strength = player(6);
    lacks_strength.power.shortfall = 3;
    CHECK(force_of(collectors, 2, lacks_strength, target()) == Range{7, 13});

    auto with_spellfire = player(5);
    with_spellfire.power.spellfire = 2;
    CHECK(force_of(collectors, 2, with_spellfire, target()) == Range{13, 19});

    const auto steam = spells_of(true);
    CHECK(force_of(steam, 2, player(), target()) == Range{8, 14});
    CHECK(force_of(steam, 2, player(-2), target()) == Range{8, 14});
    CHECK(force_of(steam, 2, player(5, 0.2F), target()) == Range{18, 24});
}

TEST_CASE("spells: the difficulty of the Steam release scales what a creature does to a player") {
    auto strong = creature();
    strong.power.strength = 2;
    auto weak = creature();
    weak.power.strength = 0.75F;
    const auto steam = spells_of(true);
    CHECK(force_of(steam, 2, strong, target(true)) == Range{16, 28});
    CHECK(force_of(steam, 2, strong, target()) == Range{8, 14});
    CHECK(force_of(steam, 2, weak, target(true)) == Range{5, 14});
    CHECK(force_of(spells_of(false), 2, strong, target(true)) == Range{6, 12});
}

TEST_CASE("spells: damage falls off towards the edge of the radius") {
    const auto collectors = spells_of(false);
    const auto& blast = collectors.effect(2);
    CHECK(collectors.radius(blast, nobody) == 1536.0F);
    CHECK(collectors.radius(blast, player(5)) == 1792.0F);
    CHECK(collectors.radius(blast, player(50)) == 3072.0F);
    CHECK(force_of(collectors, 2, nobody, target(), 1152) == Range{6, 12});
    CHECK(force_of(collectors, 2, nobody, target(), 1344) == Range{3, 6});
    CHECK(force_of(collectors, 2, nobody, target(), 1600) == Range{0, 0});

    // Without a falloff everybody up to 2048 beyond the radius gets the whole.
    const auto steam = spells_of(true);
    CHECK(steam.reaches(steam.effect(3), nobody, target(), 4351));
    CHECK_FALSE(steam.reaches(steam.effect(3), nobody, target(), 4352));
    CHECK(force_of(steam, 3, nobody, target(), 4351) == Range{24, 32});
    CHECK(force_of(steam, 3, nobody, target(), 4352) == Range{0, 0});

    // Pain Sting works on one target, but not far from its point.
    CHECK(force_of(steam, 13, nobody, target(), 768) == Range{10, 18});
    CHECK(force_of(steam, 13, nobody, target(), 1024) == Range{5, 9});
    CHECK_FALSE(steam.reaches(steam.effect(13), nobody, target(), 1280));
}

TEST_CASE("spells: resistance") {
    std::minstd_rand random;
    const auto collectors = spells_of(false);
    const auto steam = spells_of(true);
    const auto left = [&](const rules::Spells& spells, const SpellTarget& at, const SpellCaster& caster,
                          std::optional<DamageType> type, bool by_level = false) {
        return range_of([&] {
            auto met = at;
            return spells.left_after_resistance(1000, type, caster, met, by_level, random);
        });
    };
    auto some = target();
    some.resistances = {40, 100, 0, 1, 0, 0};
    CHECK(left(collectors, some, nobody, DamageType::Magic) == Range{610, 800});
    CHECK(left(collectors, some, nobody, DamageType::Fire) == Range{0, 0});
    CHECK(left(collectors, some, nobody, DamageType::Petrification) == Range{1000, 1000});
    CHECK(left(collectors, some, nobody, {}) == Range{1000, 1000});

    auto warded = target();
    warded.statuses = bits({Status::WardOfFire});
    CHECK(left(collectors, warded, nobody, DamageType::Fire) == Range{0, 550});
    CHECK(left(collectors, warded, nobody, DamageType::Ice) == Range{1000, 1000});
    auto piercing = player();
    piercing.power.spellfire = 9;
    CHECK(left(collectors, warded, piercing, DamageType::Fire).second > 550);
    warded.statuses = bits({Status::Sanctuary});
    CHECK(left(collectors, warded, nobody, DamageType::Ice) == Range{0, 550});
    CHECK(left(collectors, warded, nobody, DamageType::Gas) == Range{1000, 1000});
    warded.statuses = bits({Status::RuneWarrior});
    CHECK(left(collectors, warded, nobody, DamageType::Gas) == Range{710, 850});
    warded.statuses = bits({Status::Untouchable});
    CHECK(left(collectors, warded, nobody, {}) == Range{0, 0});

    auto level_5_target = target();
    level_5_target.fighter.level = 5;
    level_5_target.resistances[0] = 50;
    CHECK(left(steam, level_5_target, creature(10), DamageType::Magic, true) == Range{770, 880});
    CHECK(left(steam, level_5_target, creature(10), DamageType::Magic) == Range{510, 750});
    CHECK(left(collectors, level_5_target, creature(10), DamageType::Magic, true).second == 800);

    auto player_target = target(true);
    player_target.resistances[0] = 100;
    auto piercer = creature();
    piercer.body_type = 83;
    CHECK(left(collectors, player_target, creature(), DamageType::Magic) == Range{0, 0});
    CHECK(left(collectors, player_target, piercer, DamageType::Magic) == Range{70, 620});

    auto with_aura = target();
    with_aura.statuses = bits({Status::DivineAura});
    with_aura.divine_aura = 25;
    CHECK(steam.left_after_resistance(10, {}, nobody, with_aura, false, random) == 0);
    CHECK(with_aura.divine_aura == 15);
    CHECK(steam.left_after_resistance(40, {}, nobody, with_aura, false, random) == 25);
    CHECK(with_aura.divine_aura == 0);
}

TEST_CASE("spells: a raised shield") {
    std::minstd_rand random;
    const auto collectors = spells_of(false);
    const auto steam = spells_of(true);
    auto guarding = target();
    guarding.fighter.guards = true;
    CHECK(collectors.damage(collectors.effect(2), nobody, guarding, 0, random).attack.outcome ==
          AttackResult::Outcome::Hit);
    guarding.fighter.shield = 5;
    const auto blocked = collectors.damage(collectors.effect(2), nobody, guarding, 0, random);
    CHECK(blocked.attack.outcome == AttackResult::Outcome::Blocked);
    CHECK(blocked.attack.damage == 0);
    CHECK(blocked.attack.on_shield >= 6);
    CHECK_FALSE(blocked.pushes);

    // A shield in full condition stops all in the Steam release, and a worn one lets most through.
    CHECK(steam.damage(steam.effect(2), nobody, guarding, 0, random).attack.outcome == AttackResult::Outcome::Blocked);
    guarding.fighter.shield_left = 5;
    int hits = 0;
    for (int i = 0; i < 1000; ++i) {
        const auto result = steam.damage(steam.effect(2), nobody, guarding, 0, random).attack;
        CHECK(result.has_hit_shield());
        hits += result.outcome == AttackResult::Outcome::Hit ? 1 : 0;
        CHECK((result.outcome == AttackResult::Outcome::Blocked || result.force + 1 >= result.on_shield));
    }
    CHECK(hits > 700);

    guarding.fighter.shield = 0;
    guarding.statuses = bits({Status::AntiMagicShield});
    CHECK(collectors.damage(collectors.effect(2), nobody, guarding, 0, random).attack.outcome ==
          AttackResult::Outcome::Blocked);
    guarding.fighter.guards = false;
    CHECK(collectors.damage(collectors.effect(2), nobody, guarding, 0, random).attack.outcome ==
          AttackResult::Outcome::Hit);
}

TEST_CASE("spells: fire, frost and what else comes with damage") {
    std::minstd_rand random;
    const auto collectors = spells_of(false);
    const auto steam = spells_of(true);
    auto one = target();
    for (int i = 0; i < 100; ++i) {
        const auto fire = collectors.damage(collectors.effect(3), nobody, one, 0, random);
        REQUIRE(fire.burning);
        CHECK(fire.pushes);
        CHECK(fire.burning->strength == fire.attack.force / 2);
        CHECK(fire.burning->seconds ==
              doctest::Approx(std::min(0.25 * (fire.burning->strength + 10), 5.0)));
    }
    CHECK(collectors.damage(collectors.effect(33), nobody, one, 0, random).seconds_frozen == 5.0F);
    CHECK(steam.damage(steam.effect(41), nobody, one, 0, random).seconds_slowed == 6.0F);
    CHECK(steam.damage(steam.effect(32), nobody, one, 0, random).seconds_paralysed == 2.0F);

    auto hot = target();
    hot.resistances[1] = 100;
    CHECK_FALSE(collectors.damage(collectors.effect(15), nobody, hot, 0, random).burning);
    auto rune_warrior = target();
    rune_warrior.statuses = bits({Status::RuneWarrior});
    CHECK(collectors.damage(collectors.effect(33), nobody, rune_warrior, 0, random).seconds_frozen == 0.0F);

    CHECK(steam.damage(steam.effect(77), creature(), one, 0, random).seconds_frozen == 8.0F);
    CHECK(steam.damage(steam.effect(77), creature(), one, 0, random).seconds_frozen == 8.0F);
    auto often_frozen = target(true);
    for (const float seconds : {8.0F, 4.0F, 2.0F, 0.0F, 0.0F}) {
        CHECK(steam.damage(steam.effect(77), creature(), often_frozen, 0, random).seconds_frozen == seconds);
    }
}

TEST_CASE("spells: hit points that damage gives back") {
    std::minstd_rand random;
    const auto collectors = spells_of(false);
    const auto steam = spells_of(true);
    auto drains = player();
    drains.power.drain_life = 9;
    const auto back = [&](const rules::Spells& spells, std::size_t number, const SpellCaster& caster) {
        return range_of([&] {
            auto met = target();
            met.type = 4;
            return spells.damage(spells.effect(number), caster, met, 0, random).leeched_hit_points;
        });
    };
    // At 9 x 12 or more every hit drains, up to a third of the damage and 1.
    CHECK(back(collectors, 14, drains) == Range{1, 9});
    CHECK(back(collectors, 14, player()) == Range{0, 0});
    CHECK(back(steam, 115, player()) == Range{8, 21});
    CHECK(back(steam, 115, creature()) == Range{0, 0});
    CHECK(rules::Spells::given_back(collectors.effect(65), 7, random) == 7);
    CHECK(rules::Spells::given_back(collectors.effect(24), 7, random) == 0);
    CHECK(range_of([&] { return rules::Spells::given_back(collectors.effect(136), 7, random); }) == Range{0, 6});
}

TEST_CASE("spells: whom a spell can meet") {
    const auto collectors = spells_of(false);
    const auto steam = spells_of(true);
    const auto player_target = target(true);
    const auto monster = target();
    const auto meets = [](const rules::Spells& spells, std::size_t number, const SpellCaster& caster,
                          const SpellTarget& at) { return spells.meets(spells.effect(number), caster, at, false); };

    CHECK(meets(collectors, 2, player(), monster));
    CHECK_FALSE(meets(collectors, 2, player(), player_target));
    CHECK(meets(collectors, 2, creature(), player_target));
    CHECK(meets(collectors, 2, creature(), monster));
    CHECK(meets(collectors, 2, nobody, player_target));
    CHECK_FALSE(collectors.meets(collectors.effect(2), creature(), monster, true));

    auto summoned = creature();
    summoned.possessed = summoned.is_player_servant = true;
    CHECK_FALSE(meets(steam, 2, summoned, player_target));
    CHECK(meets(collectors, 2, summoned, player_target));

    // Fear.
    auto insane = player();
    insane.insane = true;
    auto possessed = player();
    possessed.possessed = true;
    CHECK(meets(collectors, 11, player(), monster));
    CHECK_FALSE(meets(collectors, 11, player(), player_target));
    CHECK(meets(collectors, 11, insane, monster));
    CHECK(meets(collectors, 11, insane, player_target));
    CHECK_FALSE(meets(collectors, 11, possessed, monster));
    CHECK(meets(collectors, 11, possessed, player_target));
    CHECK(meets(collectors, 11, creature(), player_target));
    CHECK_FALSE(meets(collectors, 11, creature(), monster));
    CHECK(meets(collectors, 11, summoned, monster));
    CHECK_FALSE(meets(collectors, 11, summoned, player_target));
    CHECK_FALSE(collectors.meets(collectors.effect(11), insane, player_target, true));

    // Weaken.
    auto turned = target();
    turned.conditions = bits({Condition::Possessed});
    CHECK(meets(steam, 44, player(), monster));
    CHECK_FALSE(meets(steam, 44, player(), turned));
    CHECK(meets(steam, 44, creature(), turned));
    CHECK_FALSE(meets(steam, 44, creature(), monster));

    // Radiant Heal.
    CHECK(collectors.meets(collectors.effect(90), player(), player_target, true));
    CHECK(meets(collectors, 90, creature(), monster));
    CHECK_FALSE(meets(collectors, 90, player(), monster));

    // Dispel Evil.
    auto evil = target();
    evil.type = 3;
    auto other = target();
    other.type = 5;
    CHECK(meets(collectors, 88, player(), evil));
    CHECK_FALSE(meets(collectors, 88, player(), other));
    CHECK_FALSE(meets(collectors, 88, creature(), player_target));
    CHECK(meets(steam, 88, player(), other));
    CHECK(meets(steam, 88, creature(), player_target));
    const auto weak = force_of(steam, 88, player(), other);
    CHECK(weak.first >= 10);
    CHECK(weak.second <= 55);
    CHECK(force_of(steam, 88, player(), evil).first >= 37);
    CHECK_FALSE(meets(steam, 14, creature(), player_target));

    // Lightbeam meets the living and players.
    other.type = 8;
    CHECK(meets(collectors, 19, creature(), other));
    CHECK(meets(collectors, 19, creature(), player_target));
    CHECK_FALSE(meets(collectors, 19, creature(), evil));
}

TEST_CASE("spells: Dispel Undead of the Steam release bursts too") {
    const auto steam = spells_of(true);
    const auto burst = steam.also(steam.effect(14));
    REQUIRE(burst);
    CHECK_FALSE(burst->one_target);
    CHECK(burst->level == level_of_all);
    CHECK(steam.radius(*burst, nobody) == 1536.0F);
    CHECK_FALSE(steam.also(steam.effect(2)));
    CHECK_FALSE(spells_of(false).also(spells_of(false).effect(14)));
}

TEST_CASE("spells: how long a condition lasts") {
    std::minstd_rand random;
    const auto collectors = spells_of(false);
    const auto steam = spells_of(true);
    const auto seconds = [&](const rules::Spells& spells, std::size_t number, const SpellTarget& at, float apart = 0) {
        return range_of([&] {
            auto met = at;
            return static_cast<int>(
                spells.seconds_of_condition(spells.effect(number), creature(), met, apart, random));
        });
    };
    CHECK(collectors.effect(51).condition == Condition::Asleep);
    CHECK_FALSE(collectors.effect(44).condition);
    CHECK(collectors.effect(44).statuses[0] == Status::Weakened);
    CHECK(seconds(collectors, 51, target()) == Range{12, 30});
    // Half way between the inner radius of 3072 and the radius of 4096.
    CHECK(seconds(collectors, 51, target(), 3584) == Range{6, 15});
    CHECK(seconds(collectors, 34, target()) == Range{24, 40});
    CHECK(seconds(collectors, 34, target(true)) == Range{18, 30});
    CHECK(seconds(steam, 51, target()) == Range{13, 15});

    auto in_vines = target();
    in_vines.conditions = bits({Condition::InVines});
    CHECK(seconds(collectors, 34, in_vines) == Range{0, 0});

    CHECK(seconds(steam, 122, target()) == Range{10, 10});
    auto often_held = target(true);
    for (const float left : {8.0F, 4.0F, 2.0F, 0.0F, 0.0F}) {
        CHECK(steam.seconds_of_condition(steam.effect(122), creature(), often_held, 0, random) == left);
    }

    auto stung = target();
    CHECK(collectors.pain_sting_seconds(collectors.effect(13), creature(), stung, 0, random) == 0.0F);
    CHECK(range_of([&] {
              return static_cast<int>(
                  10 * collectors.pain_sting_seconds(collectors.effect(13), creature(), stung, 5, random) + 0.5F);
          }) == Range{16, 20});
    CHECK(steam.pain_sting_seconds(steam.effect(13), creature(), stung, 5, random) == 2.0F);
}

TEST_CASE("spells: how long a status lasts") {
    const auto collectors = spells_of(false);
    const auto steam = spells_of(true);
    const auto seconds = [](const rules::Spells& spells, std::size_t number, const SpellCaster& caster,
                            const SpellTarget& at) {
        return spells.seconds_of_status(spells.effect(number), caster, at);
    };
    CHECK(seconds(collectors, 27, player(), target(true)) == 60.0F);
    CHECK(seconds(collectors, 27, player(5), target(true)) == 90.0F);
    CHECK(seconds(collectors, 27, player(5, 0.5F), target(true)) == 135.0F);
    CHECK(seconds(collectors, 27, player(-5), target(true)) == 30.0F);
    CHECK(seconds(collectors, 81, player(10), target(true)) == 360.0F);
    CHECK(seconds(steam, 27, player(5), target(true)) == 60.0F);
    CHECK(seconds(steam, 145, player(), target(true)) == 0.0F);
    CHECK_FALSE(seconds(collectors, 2, player(), target(true)));
    CHECK(steam.effect(29).strikes);
    CHECK_FALSE(collectors.effect(29).strikes);

    CHECK(collectors.effect(140).skill == 44);
    CHECK(steam.effect(140).skill == 45);
    CHECK(seconds(collectors, 140, player(5), target(true)) == 60.0F);
    auto shadow = target();
    CHECK(seconds(collectors, 140, creature(), shadow) == 10.0F);
    shadow.statuses = bits({Status::Faint});
    CHECK_FALSE(seconds(collectors, 140, creature(), shadow));

    CHECK(steam.aura(steam.effect(144), player()) == 15);
    CHECK(steam.aura(steam.effect(144), player(4)) == 75);
}

TEST_CASE("spells: healing") {
    std::minstd_rand random;
    const auto collectors = spells_of(false);
    const auto steam = spells_of(true);
    const auto points = [&](const rules::Spells& spells, std::size_t number, const SpellCaster& caster) {
        return range_of([&] { return spells.cure(spells.effect(number), caster, 77, random).points; });
    };
    auto healer = player();
    healer.power.healer = true;
    CHECK(points(collectors, 4, player()) == Range{20, 40});
    CHECK(points(collectors, 4, healer) == Range{24, 49});
    CHECK(points(steam, 4, player()) == Range{26, 34});
    CHECK(points(collectors, 86, player()) == Range{78, 78});
    CHECK(points(collectors, 86, player(-2)) == Range{62, 62});
    CHECK(points(steam, 86, player()) == Range{64, 80});
    CHECK(points(steam, 100, healer) == Range{38, 38});

    const auto all = collectors.cure(collectors.effect(97), player(), 77, random);
    CHECK(all.points == 77);
    CHECK(all.ends_statuses);
    const auto poison_and_frost = bits({Condition::Poisoned, Condition::Frozen});
    CHECK((all.ends & poison_and_frost) == poison_and_frost);
    CHECK((all.ends & bits({Condition::Blind, Condition::Cursed})) == 0);
    CHECK((steam.cure(steam.effect(97), player(-1), 77, random).ends & bits({Condition::Blind})) != 0);
    CHECK(collectors.cure(collectors.effect(97), player(-1), 77, random) == rules::SpellCure{});
    healer.power.skill = level_of_all - 1;
    CHECK(points(collectors, 97, healer) == Range{77, 77});
    healer.power.skill = level_of_all - 2;
    CHECK(points(collectors, 97, healer) == Range{0, 77});
    healer.power.skill = level_of_all - 3;
    CHECK(points(collectors, 97, healer) == Range{0, 0});

    CHECK(range_of([&] {
              return collectors.cure(collectors.effect(95), player(), 77, random).poison_level_reduction;
          }) == Range{5, 10});
    CHECK(collectors.cure(collectors.effect(85), player(), 77, random).hold_seconds_reduction >= 33.0F);
    CHECK(steam.cure(steam.effect(85), player(), 77, random).ends ==
          bits({Condition::Asleep, Condition::Paralysed, Condition::Frozen, Condition::InVines}));
}

TEST_CASE("spells: Poison of the Steam release") {
    std::minstd_rand random;
    const auto steam = spells_of(true);
    const auto poison = [&](const SpellCaster& caster, int resistance) {
        return range_of([&] {
            auto met = target();
            met.resistances[3] = resistance;
            return steam.poison(steam.effect(45), caster, met, random);
        });
    };
    CHECK(poison(player(), 0) == Range{4, 4});
    CHECK(poison(player(10), 0) == Range{8, 8});
    CHECK(poison(player(), 40) == Range{3, 4});
    CHECK(poison(player(), 100) == Range{0, 0});
}

TEST_CASE("spells: enchanting a weapon") {
    const auto collectors = spells_of(false);
    const auto steam = spells_of(true);
    CHECK(collectors.enchantment(collectors.effect(96), player(5)) == rules::WeaponEnchantment{90, 20, 35, 10, 115});
    CHECK(collectors.enchantment(collectors.effect(96), player(-5)).seconds == 30.0F);
    CHECK(collectors.enchantment(collectors.effect(7), player(-5)).seconds == 60.0F);
    CHECK(collectors.enchantment(collectors.effect(117), player(5)) == rules::WeaponEnchantment{60, 5, 20, 9, 30});
    CHECK(steam.enchantment(steam.effect(107), player(5)) == rules::WeaponEnchantment{30, 10, 25, 9, 30});
}

TEST_CASE("spells: the damage ticks of a stream") {
    const auto collectors = spells_of(false);
    const auto steam = spells_of(true);
    CHECK(collectors.stream_damage_in_frame(collectors.effect(24), player(), 0.5F) == 2.0F);
    CHECK(collectors.stream_damage_in_frame(collectors.effect(9), player(), 0.5F, 0.5F, 3) == 3.0F);
    CHECK_FALSE(collectors.stream_damage_in_frame(collectors.effect(9), player(), 0.5F, 0, 3));
    CHECK(collectors.stream_damage_in_frame(collectors.effect(8), player(), 0.5F, 1, 3) == 0.0F);
    CHECK(collectors.stream_damage_in_frame(collectors.effect(19), player(), 0.5F, 2560) == 6.0F);
    CHECK(collectors.stream_damage_in_frame(collectors.effect(19), player(), 0.5F, 3840, 2) == 1.5F);
    CHECK_FALSE(collectors.stream_damage_in_frame(collectors.effect(19), player(), 0.5F, 5120));
    CHECK_FALSE(collectors.stream_damage_in_frame(collectors.effect(2), player(), 0.5F));
    CHECK_FALSE(steam.stream_damage_in_frame(steam.effect(134), player(), 0.5F));
    // Every stream does damage but the two that only sicken.
    for (const auto* spells : {&collectors, &steam}) {
        for (std::size_t number = 1; number < 146; ++number) {
            const auto& effect = spells->effect(number);
            if (effect.work == Work::Stream) {
                CAPTURE(number);
                CHECK((effect.stream_damage > 0) == (number != 8 && number != 10));
            }
        }
    }

    using Tick = rules::StreamDamageTicker::Tick;
    rules::StreamDamageTicker ticker(false);
    ticker.add(3.4F);
    CHECK(ticker.advance(20) == Tick{3, true, false});
    CHECK(ticker.advance(20) == Tick{});
    ticker.add(1);
    CHECK(ticker.advance(200) == Tick{});
    CHECK(ticker.advance(20) == Tick{1, true, true});

    rules::StreamDamageTicker later(true);
    later.add(3.4F);
    CHECK(later.advance(500) == Tick{});
    later.add(0.2F);
    CHECK(later.advance(1) == Tick{4, true, false});
    CHECK(later.advance(500) == Tick{.over = true});

    rules::StreamDamageTicker harmless(false);
    harmless.add(0);
    CHECK(harmless.advance(20) == Tick{{}, true, false});
}

TEST_CASE("spells: the damage and the status effects of a stream") {
    std::minstd_rand random;
    const auto collectors = spells_of(false);
    const auto steam = spells_of(true);
    const auto force = [&](const rules::Spells& spells, std::size_t number, int points, const SpellCaster& caster) {
        return range_of([&] {
            auto met = target();
            rules::StreamFlags flags;
            return spells.stream_tick_damage(spells.effect(number), caster, met, points, flags, random).attack.force;
        });
    };
    CHECK(force(collectors, 24, 5, player(5)) == Range{3, 5});
    CHECK(force(collectors, 24, 13, player(5)) == Range{5, 15});
    CHECK(force(steam, 24, 13, player(5)) == Range{8, 14});
    // Grows by the skill: 1d3+2 and half of 5.
    CHECK(force(collectors, 36, 5, player(5)) == Range{6, 8});
    // Grows by the level: three tenths at level 20.
    CHECK(force(collectors, 18, 5, creature(20)) == Range{3, 6});

    auto one = target();
    rules::StreamFlags flags;
    CHECK(collectors.stream_tick_damage(collectors.effect(119), nobody, one, 9, flags, random).pushes);
    CHECK(collectors.stream_tick_damage(collectors.effect(35), nobody, one, 9, flags, random).seconds_frozen > 0.0F);
    const auto after_ice = collectors.stream_tick_damage(collectors.effect(119), nobody, one, 9, flags, random);
    CHECK_FALSE(after_ice.pushes);
    CHECK(after_ice.seconds_frozen > 0.0F);

    const auto statuses = [&](std::size_t number, const SpellCaster& caster) {
        return collectors.stream_statuses(collectors.effect(number), caster, one, random);
    };
    CHECK(statuses(20, creature(1)).poison == 1);
    CHECK(statuses(20, creature(30)).poison == 2);
    CHECK(range_of([&] { return static_cast<int>(statuses(8, nobody).seconds_ill); }) == Range{4, 6});
    CHECK(range_of([&] { return static_cast<int>(2 * statuses(129, nobody).seconds_paralysed); }) == Range{2, 6});
    CHECK(range_of([&] { return statuses(43, nobody).push; }) == Range{1, 3});
    CHECK(statuses(138, nobody).seconds_paralysed == 0.0F);
}

TEST_CASE("fights: what a player resists") {
    using data::ItemRecord;
    data::ItemTable items;
    items.items.resize(3);
    items.items[0].category = ItemRecord::Jewellery;
    items.items[0].resistances = {95, 0, 20, 0, 0, 0};
    items.items[1].category = ItemRecord::Shield;
    items.items[1].resistances = {0, 50, 0, 0, 0, 0};
    items.items[2].category = ItemRecord::Jewellery;
    items.items[2].resistances = {0, 0, 0, 30, 0, 0};
    data::Race race;
    race.resistances = {10, 5, 0, 0, 0, 7};
    data::Character character;
    character.heraldries = std::uint64_t{1} << 23;
    data::ItemMake find;
    find.bonuses = {{17, 6}};
    character.carried = {{.item = 1, .worn = true, .make = find}, {.item = 2, .worn = true}, {.item = 3}};
    const std::array<int, 6> all{100, 15, 20, 0, 16, 7};
    CHECK(rules::CombatRules(true).resistances(character, items, race) == all);

    // A tenth of a hundred armour is lost to the quality of 1, and half to the level of 10.
    rules::Fighter armoured{.is_player = true, .level = 10, .armour = 100};
    std::minstd_rand random;
    CHECK(rules::CombatRules(true).damage_past_armour(100, 10, armoured, random) == 55);
    CHECK(rules::CombatRules(true).damage_past_armour(100, 13, armoured, random) == 68);
    CHECK(rules::CombatRules(true).damage_past_armour(100, {}, armoured, random) == 55);
    CHECK(rules::CombatRules(false).damage_past_armour(100, 13, armoured, random) == 100);
}

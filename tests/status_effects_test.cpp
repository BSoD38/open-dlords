#include <doctest/doctest.h>

#include "engine/rules/status_effects.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <tuple>
#include <utility>
#include <vector>

using odl::data::Condition;
using odl::data::DamageType;
using odl::data::ItemRecord;
using odl::data::Status;
using odl::data::StatusEffects;
using odl::rules::Being;
using odl::rules::Cure;
using odl::rules::Fighter;
using odl::rules::ShownEffect;
using odl::rules::StatusRules;
using odl::rules::StrikeEffect;
namespace rules = odl::rules;

namespace {

const StatusRules collectors(false);
const StatusRules steam(true);

Being creature() {
    Being being;
    being.level = 5;
    being.hit_points = 100;
    being.radius = 200;
    being.height = 800;
    return being;
}

Being player() {
    Being being = creature();
    being.is_player = true;
    return being;
}

Being resisting(DamageType type, int percent) {
    Being being = creature();
    being.resistances[static_cast<std::size_t>(type)] = percent;
    return being;
}

float left_of(const StatusEffects& on, Condition condition) {
    return on.conditions[static_cast<std::size_t>(condition)];
}

StatusEffects::Burn fire(float seconds, int strength) {
    StatusEffects::Burn burn;
    burn.left = seconds;
    burn.strength = strength;
    burn.sprite = 110;
    burn.size = 512;
    burn.growth = 128;
    return burn;
}

struct Course {
    int damage = 0;
    int times = 0;
    int poisoned = 0;
};

Course run(const StatusRules& in, StatusEffects& on, const Being& victim, float seconds, std::minstd_rand& random) {
    constexpr float frame = 0.0625F;
    Course course;
    for (float passed = 0; passed < seconds; passed += frame) {
        const auto now = in.update(on, victim, frame, random);
        course.damage += now.damage;
        course.times += now.damage > 0 ? 1 : 0;
        course.poisoned += now.poisoned ? 1 : 0;
    }
    return course;
}

ItemRecord weapon_with(std::uint16_t effect, std::uint16_t strength) {
    ItemRecord item;
    item.hit_effects[1] = {effect, 100, strength};
    return item;
}

} // namespace

TEST_CASE("status effects: sixteen statuses at most, and the one with the least time left makes room") {
    StatusEffects on;
    for (int i = 1; i <= 16; ++i) {
        CHECK(collectors.apply_status(on, creature(), static_cast<Status>(i),
                                      i == 7 ? 3.0F : 10.0F + static_cast<float>(i)));
    }
    CHECK(!collectors.apply_status(on, creature(), Status::Slowed, 4));
    CHECK(collectors.apply_status(on, creature(), Status::Hated, 20));
    CHECK(on.statuses.size() == 16);
    CHECK(!on.has(Status::Quickened));
    CHECK(on.has(Status::Hated));

    std::minstd_rand random(1);
    CHECK(collectors.update(on, creature(), 3.5F, random).ended.empty());
    CHECK(collectors.update(on, creature(), 0.5F, random).ended == std::vector{Status::Slowed});
    CHECK(on.statuses.size() == 15);

    Being dead = creature();
    dead.hit_points = 0;
    CHECK(!collectors.apply_status(on, dead, Status::Slowed, 4));
}

TEST_CASE("status effects: in the Steam version sneaking has no end, and the Divine Aura ends with its points") {
    std::minstd_rand random(1);
    for (const auto* in : {&collectors, &steam}) {
        const bool is_steam = in == &steam;
        CAPTURE(is_steam);
        StatusEffects on;
        in->apply_status(on, player(), Status::Sneaking, 1);
        in->apply_status(on, player(), Status::DivineAura, 20);
        on.aura = 15;
        in->update(on, player(), 2, random);
        CHECK(on.has(Status::Sneaking) == is_steam);
        CHECK(on.has(Status::DivineAura));
        CHECK(in->absorb_with_aura(on, 10) == (is_steam ? 0 : 10));
        CHECK(in->absorb_with_aura(on, 10) == (is_steam ? 5 : 10));
        in->update(on, player(), 1, random);
        CHECK(on.has(Status::DivineAura) == !is_steam);
    }
}

TEST_CASE("status effects: a condition adds up, its hold does not, and all holds end together") {
    std::minstd_rand random(1);
    StatusEffects on;
    CHECK(collectors.apply_condition(on, creature(), Condition::Asleep, 4, nullptr, random));
    CHECK(collectors.apply_condition(on, creature(), Condition::Asleep, 3, nullptr, random));
    CHECK(collectors.apply_condition(on, creature(), Condition::Silenced, 6, nullptr, random));
    CHECK(left_of(on, Condition::Asleep) == 7.0F);
    CHECK(on.held == 4.0F);
    CHECK(on.hold_action == rules::action::asleep);
    CHECK(!rules::can_act(on));
    CHECK(!rules::can_walk(on));
    CHECK(rules::is_helpless(on));

    CHECK(!collectors.update(on, creature(), 3, random).freed);
    CHECK(collectors.update(on, creature(), 1, random).freed);
    CHECK(!on.has(Condition::Asleep));
    CHECK(on.hold_action == 0);
    CHECK(rules::can_act(on));
    CHECK(!rules::can_cast(on));
    collectors.update(on, creature(), 2, random);
    CHECK(rules::can_cast(on));
}

TEST_CASE("status effects: who is slow can walk before it can act again") {
    std::minstd_rand random(1);
    StatusEffects on;
    collectors.apply_status(on, creature(), Status::Slowed, 60);
    collectors.apply_condition(on, creature(), Condition::Paralysed, 4, nullptr, random);
    collectors.update(on, creature(), 4, random);
    CHECK(rules::can_walk(on));
    CHECK(!rules::can_act(on));
    CHECK(on.has(Condition::Paralysed));
    CHECK(collectors.update(on, creature(), 4, random).freed);
}

TEST_CASE("status effects: a new illness adds a quarter of the old one, and the ill can walk") {
    std::minstd_rand random(1);
    StatusEffects on;
    collectors.apply_condition(on, player(), Condition::Ill, 8, nullptr, random);
    collectors.apply_condition(on, player(), Condition::Ill, 4, nullptr, random);
    CHECK(left_of(on, Condition::Ill) == 8.0F);
    collectors.apply_condition(on, player(), Condition::Ill, 10, nullptr, random);
    CHECK(left_of(on, Condition::Ill) == 12.0F);
    CHECK(!rules::can_act(on));
    CHECK(rules::can_walk(on));
    CHECK(!rules::is_helpless(on));
    collectors.update(on, player(), 12, random);
    CHECK(rules::can_act(on));
    CHECK(!on.has(Condition::Ill));
}

TEST_CASE("status effects: blindness ends by itself in the Steam version alone, and insanity in neither") {
    std::minstd_rand random(1);
    for (const auto* in : {&collectors, &steam}) {
        StatusEffects on;
        in->apply_condition(on, creature(), Condition::Blind, 5, nullptr, random);
        in->apply_condition(on, creature(), Condition::Insane, 5, nullptr, random);
        in->update(on, creature(), 6, random);
        CHECK(on.has(Condition::Blind) == (in == &collectors));
        CHECK(on.has(Condition::Insane));
        CHECK(in->cure(on, creature(), Cure::Insanity));
        CHECK(!in->cure(on, creature(), Cure::Insanity));
    }
}

TEST_CASE("status effects: a frightened creature of the Steam version runs away, though it was held") {
    std::minstd_rand random(1);
    for (const auto* in : {&collectors, &steam}) {
        const bool is_steam = in == &steam;
        CAPTURE(is_steam);
        StatusEffects on;
        in->apply_condition(on, creature(), Condition::Paralysed, 5, nullptr, random);
        in->apply_condition(on, creature(), Condition::Afraid, 5, nullptr, random);
        CHECK(rules::fights(on) == !is_steam);
        CHECK(rules::can_walk(on) == is_steam);
        in->update(on, creature(), 5, random);
        CHECK(rules::fights(on));
    }
}

TEST_CASE("status effects: damage ends sleep and charm within half a second, unless something else holds") {
    std::minstd_rand random(1);
    StatusEffects on;
    collectors.apply_condition(on, creature(), Condition::Asleep, 20, nullptr, random);
    collectors.apply_condition(on, creature(), Condition::Charmed, 20, nullptr, random);
    StatusEffects frozen = on;
    collectors.wake(on);
    CHECK(!rules::is_helpless(on));
    CHECK(on.held == 0.5F);
    CHECK(on.rooted == 0.5F);

    collectors.freeze(frozen, creature(), 3, false, random);
    collectors.wake(frozen);
    CHECK(frozen.has(Condition::Asleep));
    CHECK(frozen.has(Condition::Charmed));
    CHECK(frozen.held == 20.0F);
}

TEST_CASE("status effects: frost puts out a fire, and a fire thaws frost within a second") {
    std::minstd_rand random(1);
    StatusEffects on;
    CHECK(collectors.burn(on, creature(), fire(8, 10), DamageType::Fire, random));
    CHECK(collectors.freeze(on, creature(), 6, false, random));
    CHECK(on.burn == StatusEffects::Burn{});
    CHECK(on.hold_action == rules::action::frozen);

    StatusEffects wounded = on;
    auto wound = fire(8, 10);
    wound.sprite = 0;
    CHECK(collectors.burn(wounded, creature(), wound, std::nullopt, random));
    CHECK(wounded.has(Condition::Frozen));

    CHECK(collectors.burn(on, creature(), fire(8, 10), DamageType::Fire, random));
    CHECK(!on.has(Condition::Frozen));
    CHECK(on.held == 1.0F);
    CHECK(on.rooted == 1.0F);
}

TEST_CASE("status effects: Rune Warrior keeps frost and fire off, and so does Vengeance") {
    std::minstd_rand random(1);
    for (const auto status : {Status::RuneWarrior, Status::Vengeance}) {
        for (const auto* in : {&collectors, &steam}) {
            const bool shows = status == Status::RuneWarrior || in == &steam;
            CAPTURE(shows);
            StatusEffects on;
            in->apply_status(on, creature(), status, 15);
            CHECK(on.burn.left == (shows ? 15.0F : 0.0F));
            CHECK(on.burn.size == doctest::Approx(shows ? 130.0F : 0.0F));
            CHECK(run(*in, on, creature(), 5, random).damage == 0);
            CHECK(in->burn(on, creature(), fire(8, 10), DamageType::Fire, random) == !shows);
            if (shows) {
                CHECK(!in->freeze(on, creature(), 6, true, random));
            }
            CHECK(in->freeze(on, creature(), 6, false, random));
        }
    }
}

TEST_CASE("status effects: a fire burns every one to one and a half seconds, and a wound twice as often") {
    std::minstd_rand random(5);
    for (int tried = 0; tried < 50; ++tried) {
        StatusEffects on;
        collectors.burn(on, creature(), fire(12, 10), DamageType::Fire, random);
        CHECK(on.burn.next >= 0.5F);
        CHECK(on.burn.next < 0.75F);
        const auto burnt = run(collectors, on, creature(), 12, random);
        // The size is gone before the time is: after 4 seconds of the last third it is a thousandth.
        CHECK(burnt.times >= 7);
        CHECK(burnt.times <= 12);
        // The strength goes 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 1, 1.
        CHECK(burnt.damage >= burnt.times);
        CHECK(burnt.damage <= 57);

        auto wound = fire(6, 1);
        wound.sprite = 0;
        collectors.burn(on, creature(), wound, std::nullopt, random);
        const auto bled = run(collectors, on, creature(), 6, random);
        CHECK(bled.times >= 7);
        CHECK(bled.times <= 12);
    }
    StatusEffects on;
    CHECK(!collectors.burn(on, resisting(DamageType::Fire, 100), fire(12, 10), DamageType::Fire, random));
    CHECK(collectors.burn(on, resisting(DamageType::Fire, 100), fire(12, 10), std::nullopt, random));
    CHECK(run(collectors, on, resisting(DamageType::Fire, 100), 12, random).damage == 0);
}

TEST_CASE("status effects: a second fire keeps the larger of each") {
    std::minstd_rand random(1);
    StatusEffects on;
    collectors.burn(on, creature(), fire(8, 10), std::nullopt, random);
    auto second = fire(5, 20);
    second.sprite = 95;
    second.size = 100;
    second.place = {0, 1, 0};
    collectors.burn(on, creature(), second, std::nullopt, random);
    CHECK(on.burn.left == 8.0F);
    CHECK(on.burn.strength == 20);
    CHECK(on.burn.size == 512.0F);
    CHECK(on.burn.sprite == 95);
    CHECK(on.burn.place == odl::formats::Vec3{});
}

TEST_CASE("status effects: poison takes a point at once and then by its level") {
    std::minstd_rand random(1);
    StatusEffects on;
    CHECK(collectors.poison(on, creature(), 3, nullptr, false, random));
    CHECK(on.poison == 3);
    // 60 seconds × 3/5 × 3/5.
    CHECK(run(collectors, on, creature(), 21, random).poisoned == 1);
    CHECK(run(collectors, on, creature(), 1, random).poisoned == 1);
    CHECK(!collectors.poison(on, creature(), 2, nullptr, false, random));
    CHECK(on.poison == 3);
    CHECK(run(collectors, on, creature(), 0.0625F, random).poisoned == 1);
    // Nobody without a resistance gets over it.
    run(collectors, on, creature(), 1000, random);
    CHECK(on.poison == 3);
    CHECK(collectors.cure(on, creature(), Cure::Poison));
    CHECK(run(collectors, on, creature(), 60, random).poisoned == 0);

    CHECK(!collectors.poison(on, resisting(DamageType::Poison, 100), 16, nullptr, true, random));
    // 100 of 100 leaves a level of 2 at most, and a resistance of 50 a quarter to a half less.
    const auto half = resisting(DamageType::Poison, 50);
    CHECK(collectors.poison(on, half, 8, nullptr, true, random));
    CHECK(on.poison >= 5);
    CHECK(on.poison <= 7);
    on.poison = 1;
    on.next_poison = 0;
    // 60 seconds and as much again.
    CHECK(run(collectors, on, half, 119, random).poisoned == 1);
    // It loses a level one time in four or better in each 150 seconds.
    run(collectors, on, half, 6000, random);
    CHECK(!on.has(Condition::Poisoned));
}

TEST_CASE("status effects: stone holds for good, and only the living turn to it") {
    std::minstd_rand random(3);
    int turned = 0;
    for (int i = 0; i < 1000; ++i) {
        StatusEffects on;
        turned += collectors.turn_to_stone(on, creature(), nullptr, random) ? 1 : 0;
        CHECK(!collectors.turn_to_stone(on, resisting(DamageType::Petrification, 100), nullptr, random));
    }
    // 100 of 125.
    CHECK(turned > 750);
    CHECK(turned < 850);

    StatusEffects on;
    while (!collectors.turn_to_stone(on, creature(), nullptr, random)) {
    }
    CHECK(on.hold_action == rules::action::asleep);
    collectors.update(on, creature(), 1000, random);
    CHECK(!rules::can_act(on));
    CHECK(!rules::can_walk(on));
    CHECK(!collectors.apply_status(on, creature(), Status::Quickened, 5));
    CHECK(!collectors.apply_condition(on, creature(), Condition::Asleep, 5, nullptr, random));
    CHECK(!collectors.cure(on, creature(), Cure::Holds));
}

TEST_CASE("status effects: a cure takes its group") {
    std::minstd_rand random(1);
    StatusEffects on;
    for (const auto each : {Condition::Afraid, Condition::Charmed, Condition::Ill, Condition::Diseased,
                            Condition::Silenced, Condition::InVines}) {
        CHECK(collectors.apply_condition(on, player(), each, 9, nullptr, random));
    }
    CHECK(collectors.cure(on, player(), Cure::Fear));
    CHECK(!on.has(Condition::Afraid));
    CHECK(!on.has(Condition::Charmed));
    CHECK(collectors.cure(on, player(), Cure::Disease));
    CHECK(!on.has(Condition::Ill));
    CHECK(!on.has(Condition::Diseased));
    collectors.apply_condition(on, player(), Condition::Ill, 9, nullptr, random);
    CHECK(!collectors.cure(on, player(), Cure::Disease));
    CHECK(on.has(Condition::Ill));
    CHECK(on.has(Condition::Silenced));

    collectors.loosen(on, player(), 5);
    CHECK(on.held == 4.0F);
    CHECK(on.has(Condition::InVines));
    collectors.loosen(on, player(), 5);
    CHECK(!on.has(Condition::InVines));
    CHECK(rules::can_act(on));
    collectors.apply_condition(on, player(), Condition::Paralysed, 9, nullptr, random);
    collectors.release(on, player());
    CHECK(rules::can_act(on));
    CHECK(!on.has(Condition::Paralysed));
}

TEST_CASE("status effects: the diseased heal by a quarter to three quarters") {
    std::minstd_rand random(1);
    StatusEffects on;
    CHECK(collectors.healed(on, 20, random) == 20);
    on.diseased = true;
    for (int i = 0; i < 100; ++i) {
        const int healed = collectors.healed(on, 20, random);
        CHECK(healed >= 5);
        CHECK(healed < 15);
    }
}

TEST_CASE("status effects: death ends the statuses and the holds but frost, and coming back ends the rest") {
    std::minstd_rand random(1);
    StatusEffects on;
    collectors.apply_status(on, player(), Status::Berserk, 60);
    collectors.apply_condition(on, player(), Condition::Asleep, 5, nullptr, random);
    collectors.apply_condition(on, player(), Condition::Blind, 5, nullptr, random);
    collectors.freeze(on, player(), 5, false, random);
    on.enchantment = {7, 60};
    collectors.die(on);
    CHECK(on.statuses.empty());
    CHECK(on.enchantment.spell == 0);
    CHECK(!on.has(Condition::Asleep));
    CHECK(on.has(Condition::Frozen));
    CHECK(on.has(Condition::Blind));
    Being dead = player();
    dead.hit_points = 0;
    collectors.update(on, dead, 60, random);
    CHECK(on.has(Condition::Frozen));

    on.stone = true;
    collectors.come_back(on);
    CHECK(!on.stone);
    CHECK(!rules::is_helpless(on));
    CHECK(!on.has(Condition::Blind));
    CHECK(on.held == 1.0F);
    CHECK(collectors.is_untouchable(on, player(), nullptr));
    collectors.update(on, player(), 3, random);
    CHECK(!collectors.is_untouchable(on, player(), nullptr));
}

TEST_CASE("status effects: resistance takes half to all of its percentage off") {
    std::minstd_rand random(1);
    for (const auto* in : {&collectors, &steam}) {
        for (int i = 0; i < 200; ++i) {
            StatusEffects on;
            const int left =
                in->resisted(1000, DamageType::Ice, on, resisting(DamageType::Ice, 60), nullptr, false, random);
            CHECK(left <= 700);
            CHECK(left > 400);
            CHECK(in->resisted(1000, DamageType::Fire, on, resisting(DamageType::Ice, 60), nullptr, false, random) ==
                  1000);
            CHECK(in->resisted(1000, DamageType::Ice, on, resisting(DamageType::Ice, 100), nullptr, false, random) ==
                  0);
            in->apply_status(on, creature(), Status::WardOfIce, 5);
            CHECK(in->resisted(1000, DamageType::Ice, on, creature(), nullptr, false, random) <= 550);
            CHECK(in->resisted(1000, DamageType::Fire, on, creature(), nullptr, false, random) == 1000);
            in->apply_status(on, creature(), Status::FireProof, 5);
            CHECK(in->resisted(1000, DamageType::Fire, on, creature(), nullptr, false, random) == 0);
            in->apply_status(on, creature(), Status::Untouchable, 5);
            CHECK(in->resisted(1000, DamageType::Gas, on, creature(), nullptr, false, random) == 0);
        }
    }
    Being spared = creature();
    spared.kind = 659;
    StatusEffects on;
    const Being by = player();
    CHECK(collectors.resisted(10, DamageType::Magic, on, spared, &by, false, random) == 0);
    CHECK(collectors.resisted(10, DamageType::Magic, on, spared, nullptr, false, random) == 10);
    CHECK(!collectors.apply_condition(on, spared, Condition::Blind, 5, &by, random));
}

TEST_CASE("status effects: in the Steam version each level apart is a tenth of the resistance") {
    std::minstd_rand random(1);
    Being target = resisting(DamageType::Magic, 40);
    Being by = player();
    target.level = 5;
    by.level = 15;
    for (int i = 0; i < 100; ++i) {
        StatusEffects on;
        CHECK(steam.resisted(1000, DamageType::Magic, on, target, &by, true, random) == 1000);
        // 80 percent: 400 to 790 come off.
        by.level = 1;
        target.level = 11;
        const int left = steam.resisted(1000, DamageType::Magic, on, target, &by, true, random);
        CHECK(left >= 210);
        CHECK(left <= 600);
        by.level = 15;
        target.level = 5;
    }
}

TEST_CASE("status effects: in the Steam version a player is held half as long each time, and three times at most") {
    std::minstd_rand random(1);
    const auto weapon = weapon_with(2, 20);
    const Being attacker = creature();
    for (const bool is_player : {false, true}) {
        CAPTURE(is_player);
        Being target = is_player ? player() : creature();
        StatusEffects on;
        StatusEffects attacker_statuses;
        for (const float times : {1.0F, 0.5F, 0.25F, 0.0F}) {
            on.held = 0;
            on.rooted = 0;
            steam.hit(on, target, attacker_statuses, attacker, {weapon, {}, 1}, random);
            CHECK(on.held == (is_player ? 8.0F * times : 20.0F));
        }
        steam.update(on, target, 20, random);
        on.held = 0;
        steam.hit(on, target, attacker_statuses, attacker, {weapon, {}, 1}, random);
        CHECK(on.held == (is_player ? 8.0F : 20.0F));
    }
}

TEST_CASE("status effects: the effects of a weapon take hold on who is hit") {
    std::minstd_rand random(1);
    const Being attacker = player();
    const auto after = [&](std::uint16_t effect, std::uint16_t strength, const Being& target) {
        StatusEffects on;
        StatusEffects attacker_statuses;
        collectors.hit(on, target, attacker_statuses, attacker, {weapon_with(effect, strength), {}, 20}, random);
        return on;
    };
    CHECK(left_of(after(1, 6, creature()), Condition::Asleep) == 6.0F);
    CHECK(after(1, 6, creature()).hold_action == rules::action::asleep);
    CHECK(after(2, 6, creature()).hold_action == rules::action::paralysed);
    CHECK(after(3, 6, creature()).hold_action == rules::action::stunned);
    CHECK(left_of(after(4, 6, creature()), Condition::Paralysed) == 6.0F);
    CHECK(left_of(after(5, 6, creature()), Condition::Afraid) == 6.0F);
    CHECK(after(5, 6, creature()).flees == 0.0F);
    CHECK(left_of(after(6, 6, creature()), Condition::Blind) == 6.0F);
    CHECK(after(7, 6, creature()).poison == 6);
    CHECK(left_of(after(9, 6, creature()), Condition::Frozen) == 6.0F);
    CHECK(left_of(after(11, 6, creature()), Condition::InVines) == 6.0F);
    CHECK(after(10, 6, creature()) == StatusEffects{});
    CHECK(after(14, 6, creature()) == StatusEffects{});
    for (const std::uint16_t effect : std::array<std::uint16_t, 8>{1, 2, 3, 4, 5, 6, 11, 12}) {
        CHECK(after(effect, 6, resisting(DamageType::Petrification, 100)) == StatusEffects{});
    }

    // Half of 20 as the strength, for 250 × (10 + 6) ms, whatever the resistance.
    const auto bled = after(15, 1, resisting(DamageType::Petrification, 100));
    CHECK(bled.burn.sprite == 0);
    CHECK(bled.burn.strength == 10);
    CHECK(bled.burn.left == 4.0F);
    CHECK(bled.burn.place.y == 400.0F);
    Being bloodless = creature();
    bloodless.bleeds = false;
    CHECK(after(15, 1, bloodless) == StatusEffects{});
}

TEST_CASE("status effects: a killing blow needs a weak target") {
    std::minstd_rand random(2);
    const auto weapon = weapon_with(13, 0);
    const auto killed = [&](int hit_points, int level) {
        Being target = creature();
        target.hit_points = hit_points;
        target.level = level;
        int times = 0;
        for (int i = 0; i < 1000; ++i) {
            StatusEffects on;
            StatusEffects attacker_statuses;
            times += collectors.hit(on, target, attacker_statuses, player(), {weapon, {}, 5}, random).kills ? 1 : 0;
        }
        return times;
    };
    CHECK(killed(125, 1) == 0);
    CHECK(killed(25, 50) == 0);
    // 125 − 40 − 2 × 5 of 150.
    CHECK(killed(40, 5) > 450);
    CHECK(killed(40, 5) < 550);
}

TEST_CASE("status effects: the strike effect of a weapon burns or chills") {
    std::minstd_rand random(1);
    Fighter attacker;
    ItemRecord blade;
    blade.flags = ItemRecord::HasStrikeEffect;
    blade.strike_effect = 85;
    CHECK(rules::strike_effect_of(blade, attacker) == StrikeEffect{8, 126});
    CHECK(rules::effect_kind_of({8, 126}) == 125);
    CHECK(!rules::effect_kind_of({}));
    blade.strike_effect = 74;
    blade.level = 10;
    // A creature strikes with it as with one of level 4.
    CHECK(rules::strike_effect_of(blade, attacker) == StrikeEffect{6, 0, 1.5F});
    attacker.is_player = true;
    const StrikeEffect enchantment{1, 95};
    CHECK(rules::strike_effect_of(blade, attacker, enchantment) == enchantment);
    attacker.magic_weaponry = 10;
    CHECK(rules::strike_effect_of(blade, attacker, enchantment) == StrikeEffect{6, 0, 3.0F});

    ItemRecord claw;
    claw.attack_flags = ItemRecord::Claw;
    Fighter beast;
    beast.body_type = 85;
    CHECK(rules::strike_effect_of(claw, beast) == StrikeEffect{0, 0, 3.0F});

    StatusEffects on;
    StatusEffects attacker_statuses;
    CHECK(!collectors.hit(on, creature(), attacker_statuses, player(), {blade, {8, 126}, 7}, random).kills);
    // Half of 7 as the strength, for 250 × (3 + 6) ms.
    CHECK(on.burn.sprite == 126);
    CHECK(on.burn.strength == 3);
    CHECK(on.burn.left == 2.25F);
}

TEST_CASE("status effects: the touches add to a hit and are spent on it") {
    std::minstd_rand random(1);
    for (const auto* in : {&collectors, &steam}) {
        const bool is_steam = in == &steam;
        CAPTURE(is_steam);
        StatusEffects attacker_statuses;
        in->apply_status(attacker_statuses, player(), Status::BurningHands, 60);
        StatusEffects on;
        auto taken = in->hit(on, creature(), attacker_statuses, player(), {{}, {}, 40}, random);
        CHECK(taken.shown.number == 5);
        CHECK(on.burn.sprite == 110);
        // 250 × (20 + 6) ms, 5 or 6 seconds at the most, and 100 × 10 ms.
        CHECK(on.burn.left == (is_steam ? 7.0F : 6.0F));
        CHECK(on.burn.strength == 22);
        CHECK(attacker_statuses.statuses[0].left == (is_steam ? 57.0F : 57.5F));

        attacker_statuses = {};
        in->apply_status(attacker_statuses, player(), Status::FreezingTouch, 60);
        on = {};
        in->hit(on, creature(), attacker_statuses, player(), {{}, {}, 40, true}, random);
        CHECK(on == StatusEffects{});
        CHECK(attacker_statuses.statuses[0].left == 60.0F);
        in->hit(on, creature(), attacker_statuses, player(), {{}, {}, 40, false, {7.9F}}, random);
        CHECK(left_of(on, Condition::Frozen) == 7.0F);
        CHECK(attacker_statuses.statuses[0].left == 57.5F);
    }
}

TEST_CASE("status effects: a creature that fights for a player does so for a time") {
    std::minstd_rand random(1);
    StatusEffects on;
    Being by = player();
    by.level = 20;
    CHECK(!collectors.possess(on, creature(), 2, 15, by, random));
    CHECK(!steam.possess(on, player(), 2, 15, by, random));
    // 5 × (17 + 20 − 5) percent.
    CHECK(steam.possess(on, creature(), 2, 15, by, random));
    CHECK(on.owner == 2);
    CHECK(rules::roll_betrayal(on, random));
    CHECK(!steam.possess(on, creature(), 1, 15, by, random));
    steam.update(on, creature(), 15, random);
    CHECK(!on.owner);

    on.owner = 1;
    steam.update(on, creature(), 1000, random);
    CHECK(on.owner == 1);

    by.level = 1;
    const auto taken = [&](int level) {
        auto victim = creature();
        victim.level = level;
        int often = 0;
        for (int i = 0; i < 10'000; ++i) {
            StatusEffects fresh;
            often += steam.possess(fresh, victim, 2, 15, by, random) ? 1 : 0;
        }
        return often;
    };
    CHECK(taken(1) == doctest::Approx(8500).epsilon(0.02));
    CHECK(taken(18) == 0);
}

TEST_CASE("status effects: what a hit of the Collector's Edition does to them") {
    std::minstd_rand random(1);
    StatusEffects attacker_statuses;
    StatusEffects on;
    const auto weighed = [&](bool missile) {
        Fighter attacker;
        attacker.strike = 40;
        attacker.damage_bonus_percent = 10;
        Fighter target;
        target.parry = 30;
        target.worn_parry = 4;
        target.parry_skill = 3;
        target.armour = 20;
        collectors.weigh(attacker, attacker_statuses, target, on, missile, random);
        return std::pair(attacker, target);
    };
    auto [attacker, target] = weighed(false);
    CHECK(attacker.strike == 40);
    CHECK(target.parry == 30);

    attacker_statuses.statuses = {{Status::RuneStrike, 5}, {Status::RuneWarrior, 5}, {Status::Unseen, 5}};
    on.statuses = {{Status::RuneArmour, 5}, {Status::RuneWarrior, 5}, {Status::Faint, 5}, {Status::RuneShield, 5}};
    std::tie(attacker, target) = weighed(false);
    // 2 × (2 + 5 + 4 − 15).
    CHECK(attacker.strike == 32);
    CHECK(attacker.damage_bonus_percent == 45);
    CHECK(target.parry == 35);
    CHECK(target.armour == 30);
    CHECK(target.shield > 0);
    std::tie(attacker, target) = weighed(true);
    CHECK(attacker.strike == 10);
    CHECK(attacker.damage_bonus_percent == 10);
    CHECK(target.armour == 20);

    attacker_statuses = {};
    attacker_statuses.statuses = {{Status::Weakened, 5}, {Status::Bloodlust, 5}};
    attacker_statuses.enchantment = {96, 30};
    on = {};
    on.statuses = {{Status::Softened, 5}};
    on.stone = true;
    std::tie(attacker, target) = weighed(false);
    // (40 + 2 × (20 + 10)) / 2 − 20.
    CHECK(attacker.strike == 30);
    // (10 + 35) / 2 − 50 + 50.
    CHECK(attacker.damage_bonus_percent == 22);
    CHECK(target.parry == 4);
    CHECK(target.parry_skill == 0);

    attacker_statuses = {};
    on = {};
    collectors.apply_condition(attacker_statuses, creature(), Condition::Blind, 5, nullptr, random);
    collectors.apply_condition(on, creature(), Condition::InVines, 1, nullptr, random);
    std::tie(attacker, target) = weighed(false);
    // 2 × (−10 + 10 + 4 quarters of a second + 4).
    CHECK(attacker.strike == 56);
    CHECK(target.armour == 30);
    std::tie(attacker, target) = weighed(true);
    CHECK(attacker.strike == 46);
}

TEST_CASE("status effects: what a hit of the Steam version does to them") {
    std::minstd_rand random(1);
    const rules::CombatRules combat_rules(true);
    Fighter attacker;
    attacker.is_player = true;
    attacker.dexterity = 0;
    attacker.level = 1;
    Fighter target;
    target.level = 60;
    target.agility = 100;
    const rules::Weapon weapon{{0, 0, 40}};
    const auto hits = [&](const StatusEffects& attacker_statuses, const StatusEffects& on) {
        Fighter by = attacker;
        Fighter whom = target;
        steam.weigh(by, attacker_statuses, whom, on, false, random);
        int times = 0;
        int max_force = 0;
        for (int i = 0; i < 500; ++i) {
            const auto result = combat_rules.resolve_attack(by, weapon, whom, random);
            times += result.outcome == rules::AttackResult::Outcome::Hit ? 1 : 0;
            max_force = std::max(max_force, result.force);
        }
        return std::pair(times, max_force);
    };
    // The levels leave a chance of 5 percent, and the dodge most of the rest.
    CHECK(hits({}, {}).first < 30);
    StatusEffects attacker_statuses;
    attacker_statuses.statuses = {{Status::RuneStrike, 5}};
    StatusEffects on;
    on.stone = true;
    CHECK(hits(attacker_statuses, on).first == 500);
    CHECK(hits(attacker_statuses, on).second == 78);
    attacker_statuses.statuses.push_back({Status::Weakened, 5});
    CHECK(hits(attacker_statuses, on).second == 29);

    Fighter by;
    Fighter whom;
    whom.dodge = 9;
    attacker_statuses = {};
    attacker_statuses.enchantment = {107, 5};
    on = {};
    on.statuses = {{Status::RuneArmour, 5}, {Status::Softened, 5}, {Status::RuneWarrior, 5}, {Status::Berserk, 5}};
    on.conditions[static_cast<std::size_t>(Condition::Afraid)] = 3;
    steam.weigh(by, attacker_statuses, whom, on, false, random);
    CHECK(by.skill == 12);
    CHECK(by.damage_bonus_percent == 125);
    CHECK(!by.never_misses);
    CHECK(whom.dodges == Fighter::Dodges::Half);
    CHECK(whom.dodge == 9);
    CHECK(whom.armour_percent == -5);
}

TEST_CASE("status effects: a status of the Steam version strikes in place of the weapon") {
    StatusEffects on;
    on.statuses = {{Status::Bloodlust, 5}, {Status::FreezingTouch, 5}};
    CHECK(!collectors.touch_weapon(on));
    CHECK(steam.touch_weapon(on)->spell == 39);
    CHECK(!steam.touch_weapon({}));
    std::minstd_rand random(1);
    // A third of 30 and 1, and below 5.
    const int back = steam.vengeance_damage(30, random);
    CHECK(back >= 11);
    CHECK(back <= 15);
    // Twice a fifth of 20 and 1, and below 5.
    const int healed = steam.healing_of_bloodlust(20, random);
    CHECK(healed >= 9);
    CHECK(healed <= 13);
}

TEST_CASE("status effects: waits, casts and walks") {
    StatusEffects on;
    on.statuses = {{Status::RuneWarrior, 5}, {Status::Quickened, 5}, {Status::Flash, 5}, {Status::Slowed, 5}};
    CHECK(collectors.wait_after_attack(on, 4, true) == 1.5F);
    CHECK(collectors.wait_after_attack(on, 4, false) == 2.0F);
    CHECK(steam.wait_after_attack(on, 4, true) == doctest::Approx(1.95F));
    CHECK(collectors.effective_cast_time(on, 4) == 2.0F);
    CHECK(steam.effective_cast_time(on, 4) == 0.5F);
    CHECK(collectors.pace(on, false) == 1.0F);
    CHECK(steam.pace(on, false) == 0.5F);
    CHECK(steam.pace(on, true) == 1.35F);
    CHECK(collectors.wait_after_attack({}, 4, true) == 4.0F);

    std::minstd_rand random(1);
    int broken = 0;
    for (int i = 0; i < 1000; ++i) {
        broken += rules::roll_combo_break(on, random) ? 1 : 0;
    }
    CHECK(broken > 700);
    CHECK(broken < 800);
}

TEST_CASE("status effects: what shows of them") {
    CHECK(collectors.effects_of(Status::SpittingShield, 3) == std::vector<ShownEffect>{{40, 3}, {38, 3}});
    CHECK(steam.effects_of(Status::SpittingShield, 3) == std::vector<ShownEffect>{{40, 3}});
    CHECK(steam.effects_of(Status::SpittingShield, std::nullopt).empty());
    CHECK(collectors.effects_of(Status::Berserk, 3) == std::vector<ShownEffect>{{77, 0}, {77, 1}});
    CHECK(collectors.effects_of(Status::DivineAura, 3).empty());
    CHECK(collectors.effect_of(Condition::Asleep) == ShownEffect{12, 10});
    CHECK(!collectors.effect_of(Condition::Poisoned));
    CHECK(steam.effect_of(Condition::Poisoned) == ShownEffect{13, 10});
    CHECK(!collectors.emitter_of(Status::RuneStrike));
    CHECK(steam.emitter_of(Status::RuneStrike) == 50);
    CHECK(collectors.emitter_of(Status::BurningHands) == 58);
    StatusEffects on;
    on.statuses = {{Status::Faint, 5}, {Status::Sneaking, 5}};
    CHECK(collectors.transparency(on) == 124);
    CHECK(steam.transparency(on) == 160);
}

#include "scene_rules_data.h"

#include "game/ui_sounds.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <random>
#include <set>
#include <vector>

namespace {

using odl::rules::LockAttempt;
using odl::rules::Refusal;
using KitMend = odl::rules::Inventory::KitMend;
using Numbers = std::vector<std::int32_t>;

LockAttempt attempt_of(bool steam_version, bool jammed, std::minstd_rand& random) {
    constexpr int lock = 0;
    constexpr int level = 1;
    odl::data::Character character;
    character.hit_points = 10;
    return {steam_version, LockAttempt::skills(steam_version), character, lock, level, jammed, test_scene_rules(),
            random};
}

} // namespace

TEST_CASE("the interface answers an action by a bell or an error, and gives each sound once and in order") {
    for (const bool steam_version : {false, true}) {
        UiSounds sounds(steam_version);
        CHECK(sounds.take().empty());
        sounds.tried(true);
        sounds.tried(false);
        sounds.play(500);
        CHECK(sounds.take() == Numbers{25, 22, 500});
        CHECK(sounds.take().empty());
        sounds.told();
        sounds.answered();
        CHECK(sounds.take() == Numbers{25, 24});
    }
}

TEST_CASE("each version of the interface is silent where its game is") {
    for (const bool steam_version : {false, true}) {
        CAPTURE(steam_version);
        const auto in_steam = [&](Numbers numbers) { return steam_version ? numbers : Numbers{}; };
        const auto in_collectors = [&](Numbers numbers) { return steam_version ? Numbers{} : numbers; };
        UiSounds sounds(steam_version);
        sounds.moved(false);
        CHECK(sounds.take() == in_steam({22}));
        sounds.raised(true);
        CHECK(sounds.take() == in_collectors({27}));
        sounds.chose(true);
        CHECK(sounds.take() == in_collectors({27}));
        sounds.mixed(true);
        CHECK(sounds.take() == in_collectors({53}));
        sounds.chose_a_save();
        CHECK(sounds.take() == in_collectors({26}));

        sounds.moved(true);
        sounds.raised(false);
        sounds.chose(false);
        sounds.mixed(false);
        CHECK(sounds.take().empty());
    }
}

TEST_CASE("a repair kit that is used up sounds other than one that is left") {
    UiSounds sounds(true);
    sounds.mended(KitMend::Failed);
    sounds.mended(KitMend::KitLeft);
    sounds.mended(KitMend::KitUsedUp);
    CHECK(sounds.take() == Numbers{22, 431, 421});
}

TEST_CASE("a cast that lacks something is heard, and one of a caster who cannot act now is not") {
    UiSounds sounds(true);
    for (const auto silent : {Refusal::None, Refusal::Dead, Refusal::Held, Refusal::Busy, Refusal::Silenced,
                              Refusal::Ill, Refusal::InCombat}) {
        CAPTURE(static_cast<int>(silent));
        sounds.cast(silent);
        CHECK(sounds.take().empty());
    }
    for (const auto heard : {Refusal::NotWorn, Refusal::NoCharge, Refusal::NoMana, Refusal::NoReagent,
                             Refusal::NoWeapon, Refusal::NoTarget, Refusal::OutOfReach, Refusal::OnCooldown}) {
        CAPTURE(static_cast<int>(heard));
        sounds.cast(heard);
        CHECK(sounds.take() == Numbers{22});
    }
}

TEST_CASE("each press of Steam's BASH that the lock takes is two sounds at once") {
    std::minstd_rand random(1);
    UiSounds sounds(true);
    const auto steam = attempt_of(true, false, random);
    std::set<std::int32_t> first;
    std::set<std::int32_t> second;
    for (int press = 0; press < 200; ++press) {
        sounds.bash(steam, random);
        const auto numbers = sounds.take();
        REQUIRE(numbers.size() == 2);
        first.insert(numbers[0]);
        second.insert(numbers[1]);
    }
    CHECK(first == std::set<std::int32_t>{419, 420, 421, 422});
    CHECK(second == std::set<std::int32_t>{460, 485, 486, 487});

    sounds.bash(attempt_of(true, true, random), random);
    sounds.bash(attempt_of(false, false, random), random);
    auto started = steam;
    started.start();
    sounds.bash(started, random);
    CHECK(sounds.take().empty());
}

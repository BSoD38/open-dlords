#include "scene_rules_data.h"

#include "engine/rules/lock_attempt.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <set>
#include <vector>

namespace {

using odl::data::Character;
using odl::data::ItemRecord;
using odl::rules::LockAttempt;
using Outcome = LockAttempt::Outcome;

constexpr int lock = 0;
// The symbols 1, 2, 4, 5 and 6 in `test_scene_rules`.
constexpr int trap = 3;

struct Skills {
    std::uint8_t pick_locks;
    std::uint8_t inspect;
    std::uint8_t disarm_trap;
};
constexpr Skills skills_of(bool steam) { return steam ? Skills{29, 28, 30} : Skills{23, 24, 25}; }
constexpr std::uint8_t bash = 36;

Character alive() {
    Character character;
    character.hit_points = 10;
    return character;
}

// A player whose chance at a lock or a trap of level 1 is the most that the rules allow.
Character expert(bool steam) {
    Character character = alive();
    character.skills = {{skills_of(steam).pick_locks, 9}, {skills_of(steam).disarm_trap, 9}};
    return character;
}

ItemRecord lockpick_of(std::uint16_t level) {
    ItemRecord item;
    item.category = ItemRecord::Tool;
    item.level = level;
    return item;
}

LockAttempt attempt_of(bool steam, const Character& character, int effect, int level, std::minstd_rand& random) {
    return {steam, LockAttempt::skills(steam), character, effect, level, false, test_scene_rules(), random};
}

void run_pointer(LockAttempt& attempt, std::minstd_rand& random) {
    attempt.start();
    REQUIRE_FALSE(attempt.advance(LockAttempt::countdown_seconds, random));
    REQUIRE(attempt.running());
}

std::size_t place_of(const LockAttempt& attempt, std::uint8_t symbol) {
    return static_cast<std::size_t>(std::ranges::find(attempt.ring(), symbol) - attempt.ring().begin());
}

// Clicks each symbol to find while the pointer is on it.
std::optional<Outcome> find_all(LockAttempt& attempt, std::minstd_rand& random) {
    std::optional<Outcome> outcome;
    while (!outcome) {
        const auto place = static_cast<std::size_t>(attempt.position());
        for (std::size_t i = 0; i < attempt.wanted_symbols().size() && !outcome; ++i) {
            if (place_of(attempt, attempt.wanted_symbols()[i].symbol) == place) {
                outcome = attempt.pick(i, random);
            }
        }
        if (!outcome) {
            outcome = attempt.advance(0.02F, random);
        }
    }
    return outcome;
}

} // namespace

TEST_CASE("a lock or a trap asks for more symbols the higher its level") {
    std::minstd_rand random(7);
    const auto count = [&](int level) {
        return attempt_of(false, alive(), lock, level, random).wanted_symbols().size();
    };
    CHECK(count(0) == 1);
    CHECK(count(1) == 1);
    CHECK(count(2) == 2);
    CHECK(count(3) == 2);
    CHECK(count(4) == 3);
    CHECK(count(6) == 3);
    CHECK(count(7) == 4);
    CHECK(count(10) == 4);
    CHECK(count(11) == 5);
    CHECK(count(60) == 5);
}

TEST_CASE("the ring of a lock or a trap has seven symbols, all different, with those to find among them") {
    std::set<std::vector<std::uint8_t>> lock_symbols;
    std::set<std::size_t> first_segment_places;
    for (unsigned seed = 1; seed <= 40; ++seed) {
        for (const bool steam : {false, true}) {
            std::minstd_rand random(seed);
            const auto trap_attempt = attempt_of(steam, alive(), trap, 5, random);
            const auto lock_attempt = attempt_of(steam, alive(), lock, 11, random);

            REQUIRE(trap_attempt.wanted_symbols().size() == 3);
            CHECK(trap_attempt.wanted_symbols()[0].symbol == 1);
            CHECK(trap_attempt.wanted_symbols()[1].symbol == 2);
            CHECK(trap_attempt.wanted_symbols()[2].symbol == 4);
            first_segment_places.insert(place_of(trap_attempt, 1));

            std::vector<std::uint8_t> asked;
            for (const auto* attempt : {&trap_attempt, &lock_attempt}) {
                const std::set<std::uint8_t> ring(attempt->ring().begin(), attempt->ring().end());
                CHECK(ring.size() == LockAttempt::places);
                CHECK(*ring.rbegin() < odl::data::SceneRules::symbols);
                for (const auto& each : attempt->wanted_symbols()) {
                    CHECK_FALSE(each.found);
                    CHECK(ring.contains(each.symbol));
                }
            }
            for (const auto& each : lock_attempt.wanted_symbols()) {
                asked.push_back(each.symbol);
            }
            CHECK(std::set<std::uint8_t>(asked.begin(), asked.end()).size() == 5);
            lock_symbols.insert(asked);
        }
    }
    CHECK(lock_symbols.size() > 20);
    CHECK(first_segment_places.size() == LockAttempt::places);
}

TEST_CASE("the chance at a lock or a trap goes by the skill, the level and three heraldries") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        std::minstd_rand random(3);
        const auto skills = skills_of(steam);
        Character character = alive();
        character.skills = {{skills.pick_locks, 3}, {skills.disarm_trap, 5}, {skills.inspect, 4}};

        CHECK(attempt_of(steam, character, lock, 4, random).chance() == 25);
        CHECK(attempt_of(steam, character, trap, 4, random).chance() == 75);
        CHECK(attempt_of(steam, character, lock, 4, random).inspect_chance() == 50);

        character.heraldries = (1ULL << 17) | (1ULL << 39);
        CHECK(attempt_of(steam, character, lock, 4, random).chance() == 40);
        CHECK(attempt_of(steam, character, lock, 4, random).inspect_chance() == 65);
        character.heraldries |= 1ULL << 27;
        CHECK(attempt_of(steam, character, lock, 4, random).chance() == 50);
        character.hit_points = 0;
        CHECK(attempt_of(steam, character, lock, 4, random).chance() == 25);

        CHECK(attempt_of(steam, character, lock, 9, random).chance() == (steam ? 1 : 0));
        CHECK(attempt_of(steam, character, trap, 2, random).chance() == (steam ? 99 : 100));
        CHECK(attempt_of(steam, character, lock, 9, random).inspect_chance() == 0);
        CHECK(attempt_of(steam, character, lock, 1, random).inspect_chance() == 100);
    }
}

TEST_CASE("the chance of the button BASH goes by the attributes in the Collector's Edition and by Bash in Steam") {
    std::minstd_rand random(3);
    Character character = alive();
    character.attributes[odl::data::Intellect] = 20;
    character.attributes[odl::data::Strength] = 30;
    character.skills = {{bash, 5}};

    CHECK(attempt_of(false, character, lock, 4, random).bash_chance() == 45);
    CHECK(attempt_of(false, character, lock, 9, random).bash_chance() == 1);
    CHECK(attempt_of(false, character, lock, 1, random).bash_chance() == 75);
    character.attributes[odl::data::Strength] = 60;
    CHECK(attempt_of(false, character, lock, 1, random).bash_chance() == 90);

    CHECK(attempt_of(true, character, lock, 4, random).bash_chance() == 40);
    CHECK(attempt_of(true, character, lock, 9, random).bash_chance() == 5);
    CHECK(attempt_of(true, character, lock, 0, random).bash_chance() == 95);
}

TEST_CASE("a lockpick adds to the chance until the pointer runs") {
    std::minstd_rand random(3);
    const auto lockpick = lockpick_of(2);
    ItemRecord sword;
    sword.category = ItemRecord::Weapon;
    sword.level = 3;

    SUBCASE("by the rules of the Collector's Edition") {
        Character character = alive();
        character.skills = {{skills_of(false).pick_locks, 3}};
        auto attempt = attempt_of(false, character, lock, 4, random);
        attempt.choose(&lockpick);
        CHECK(attempt.chance() == 75);
        attempt.choose(&sword);
        CHECK(attempt.chance() == 75);
        attempt.choose(nullptr);
        CHECK(attempt.chance() == 25);
        attempt.choose(&sword);
        CHECK(attempt.chance() == 25);
        const auto master = lockpick_of(4);
        attempt.choose(&master);
        CHECK(attempt.chance() == 100);

        attempt.choose(nullptr);
        run_pointer(attempt, random);
        attempt.choose(&lockpick);
        CHECK(attempt.chance() == 25);
    }
    SUBCASE("by the rules of Steam") {
        Character character = alive();
        character.skills = {{skills_of(true).pick_locks, 3}};
        auto attempt = attempt_of(true, character, lock, 4, random);
        attempt.choose(&lockpick);
        CHECK(attempt.chance() == 75);
        attempt.choose(&sword);
        CHECK(attempt.chance() == 25);
        const auto master = lockpick_of(4);
        attempt.choose(&master);
        CHECK(attempt.chance() == 99);
        attempt.choose(nullptr);
        CHECK(attempt.chance() == 25);

        auto hopeless = attempt_of(true, alive(), lock, 12, random);
        CHECK(hopeless.chance() == 1);
        hopeless.choose(&lockpick);
        CHECK(hopeless.chance() == 10);
    }
}

TEST_CASE("the pointer runs after three seconds, the faster the lower the chance") {
    std::minstd_rand random(3);
    struct Run {
        bool steam;
        bool good;
        float seconds;
    };
    for (const auto& run : {Run{false, false, 195.0F / 120.0F}, Run{false, true, 195.0F / 16.0F},
                            Run{true, false, 272.0F / 118.88F}, Run{true, true, 272.0F / 16.0F}}) {
        const auto [steam, good, seconds] = run;
        CAPTURE(run.steam);
        CAPTURE(run.good);
        auto attempt = attempt_of(steam, good ? expert(steam) : alive(), trap, good ? 1 : 12, random);
        CHECK_FALSE(attempt.advance(60.0F, random));
        CHECK_FALSE(attempt.running());

        attempt.start();
        CHECK(attempt.countdown() == LockAttempt::countdown_seconds);
        CHECK_FALSE(attempt.can_start());
        CHECK_FALSE(attempt.advance(2.5F, random));
        CHECK_FALSE(attempt.running());
        CHECK(attempt.countdown() == doctest::Approx(0.5F));
        CHECK_FALSE(attempt.advance(0.5F + seconds / 2, random));
        CHECK(attempt.running());
        CHECK(attempt.position() == doctest::Approx((steam ? 272.0F / 39.0F : 195.0F / 28.0F) / 2));

        CHECK_FALSE(attempt.advance(seconds / 2 - 0.05F, random));
        CHECK(attempt.advance(0.1F, random) == Outcome::Failed);
        CHECK(attempt.ended());
        CHECK_FALSE(attempt.advance(1.0F, random));
    }
}

TEST_CASE("a lock that the player fails jams, unless its chance spares it") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        std::set<Outcome> expert_outcomes;
        for (unsigned seed = 1; seed <= 60; ++seed) {
            std::minstd_rand random(seed);
            auto hopeless = attempt_of(steam, alive(), lock, 12, random);
            run_pointer(hopeless, random);
            CHECK(hopeless.advance(60.0F, random) == Outcome::Failed);

            auto attempt = attempt_of(steam, expert(steam), lock, 1, random);
            run_pointer(attempt, random);
            expert_outcomes.insert(*attempt.advance(60.0F, random));
        }
        CHECK(expert_outcomes == std::set{Outcome::Missed, Outcome::Failed});
    }
}

TEST_CASE("a click on a symbol to find counts while the pointer is on its place in the ring") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        for (unsigned seed = 1; seed <= 20; ++seed) {
            std::minstd_rand random(seed);
            auto attempt = attempt_of(steam, expert(steam), trap, 5, random);
            CHECK_FALSE(attempt.pick(0, random));
            run_pointer(attempt, random);
            CHECK_FALSE(attempt.pick(3, random));
            CHECK(find_all(attempt, random) == Outcome::Solved);
            CHECK(std::ranges::all_of(attempt.wanted_symbols(), &LockAttempt::WantedSymbol::found));
            CHECK(attempt.ended());
        }

        std::minstd_rand random(5);
        auto attempt = attempt_of(steam, expert(steam), trap, 5, random);
        run_pointer(attempt, random);
        const auto elsewhere = place_of(attempt, 1) != 0 ? 0U : 1U;
        CHECK(attempt.pick(elsewhere, random) == Outcome::Failed);
        CHECK(attempt.ended());
        CHECK_FALSE(attempt.pick(elsewhere, random));
    }
}

TEST_CASE("by the rules of the Collector's Edition the button BASH has the player try by itself") {
    Character character = alive();
    character.attributes[odl::data::Intellect] = 95;
    std::vector<int> at_trap(5);
    std::set<Outcome> at_lock;
    for (unsigned seed = 1; seed <= 200; ++seed) {
        std::minstd_rand random(seed);
        auto attempt = attempt_of(false, character, trap, 1, random);
        CHECK_FALSE(attempt.bash(random));
        CHECK(attempt.automatic());
        CHECK(attempt.running());
        CHECK(attempt.chance() == 90);
        CHECK_FALSE(attempt.pick(0, random));

        const auto outcome = seed % 2 == 0 ? attempt.advance(60.0F, random) : find_all(attempt, random);
        REQUIRE(outcome);
        CHECK(attempt.wanted_symbols()[0].found == (outcome == Outcome::Bashed));
        ++at_trap[static_cast<std::size_t>(*outcome)];

        auto lock_attempt = attempt_of(false, character, lock, 4, random);
        lock_attempt.bash(random);
        at_lock.insert(*lock_attempt.advance(60.0F, random));
    }
    CHECK(at_trap[static_cast<std::size_t>(Outcome::Bashed)] > 160);
    CHECK(at_trap[static_cast<std::size_t>(Outcome::BashFailed)] > 5);
    CHECK(at_trap[static_cast<std::size_t>(Outcome::Bashed)] +
              at_trap[static_cast<std::size_t>(Outcome::BashFailed)] ==
          200);
    CHECK(at_lock == std::set{Outcome::Failed, Outcome::BashFailed, Outcome::Bashed});
}

TEST_CASE("by the rules of Steam each press of the button BASH adds to a progress") {
    Character character = alive();
    character.skills = {{bash, 6}};
    std::set<Outcome> at_trap;
    std::set<Outcome> at_lock;
    for (unsigned seed = 1; seed <= 200; ++seed) {
        std::minstd_rand random(seed);
        auto attempt = attempt_of(true, character, trap, 4, random);
        REQUIRE(attempt.bash_chance() == 55);
        std::optional<Outcome> outcome;
        for (int progress = 0; !outcome; progress = attempt.bash_progress()) {
            outcome = attempt.bash(random);
            CHECK(attempt.bash_progress() >= progress + 9);
            CHECK(attempt.bash_progress() <= progress + 17);
            CHECK_FALSE(attempt.running());
            CHECK_FALSE(attempt.automatic());
        }
        at_trap.insert(*outcome);
        CHECK(attempt.ended() == (outcome == Outcome::Bashed));
        CHECK(attempt.can_start() == (outcome == Outcome::BashFailed));
        if (outcome == Outcome::Bashed) {
            CHECK(attempt.bash_progress() > 75);
        }

        auto lock_attempt = attempt_of(true, character, lock, 4, random);
        outcome.reset();
        while (!outcome) {
            outcome = lock_attempt.bash(random);
        }
        at_lock.insert(*outcome);
        CHECK(lock_attempt.jammed() == (outcome == Outcome::Failed));
        if (lock_attempt.jammed()) {
            CHECK_FALSE(lock_attempt.ended());
            CHECK_FALSE(lock_attempt.can_start());
            CHECK_FALSE(lock_attempt.bash(random));
        }
    }
    CHECK(at_trap == std::set{Outcome::BashFailed, Outcome::Bashed});
    CHECK(at_lock == std::set{Outcome::Failed, Outcome::BashFailed, Outcome::Bashed});
}

TEST_CASE("a jammed lock offers nothing, and a trap is never jammed") {
    for (const bool steam : {false, true}) {
        std::minstd_rand random(3);
        LockAttempt jammed(steam, LockAttempt::skills(steam), alive(), lock, 2, true, test_scene_rules(), random);
        CHECK_FALSE(jammed.can_start());
        jammed.start();
        CHECK(jammed.countdown() == 0.0F);
        CHECK_FALSE(jammed.bash(random));
        CHECK_FALSE(jammed.automatic());
        CHECK(jammed.bash_progress() == 0);

        LockAttempt trap_attempt(steam, LockAttempt::skills(steam), alive(), trap, 2, true, test_scene_rules(), random);
        CHECK(trap_attempt.can_start());
    }
}

TEST_CASE("a character tries by the rules of either version with the skills of its own") {
    std::minstd_rand random(3);
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        auto character = expert(!steam);
        character.skills[skills_of(!steam).pick_locks] = 1;
        const LockAttempt attempt(steam, LockAttempt::skills(!steam), character, lock, 9, false, test_scene_rules(),
                                  random);
        CHECK(attempt.is_steam_version() == steam);
        CHECK(attempt.chance() == (steam ? 1 : 0));
        const LockAttempt easy(steam, LockAttempt::skills(!steam), character, lock, 1, false, test_scene_rules(),
                               random);
        CHECK(easy.chance() == 50);
    }
    // The Collector's Edition has no Bash: its character counts as one that has none of the skill.
    const LockAttempt attempt(true, LockAttempt::skills(false), alive(), lock, 1, false, test_scene_rules(), random);
    CHECK(attempt.bash_chance() == 10);
}

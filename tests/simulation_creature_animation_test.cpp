#include "engine/data/action_table.h"
#include "engine/level/creatures.h"
#include "engine/model/playback.h"
#include "engine/simulation/creature_animation.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <utility>

using namespace odl;
using data::ActionTable;
using simulation::Performer;
using model::Playback;
using Layer = Playback::Layer;
using Role = Playback::Role;
using PlaybackMode = ActionTable::PlaybackMode;

namespace {

model::AnimationSet set_of(std::initializer_list<int> numbers) {
    model::AnimationSet set;
    for (const auto number : numbers) {
        set.animations[static_cast<std::uint8_t>(number)].duration = 2.0F;
    }
    return set;
}

constexpr std::size_t strike = 2;
constexpr std::size_t die = 3;
constexpr std::size_t block = 4;
constexpr std::size_t dodge = 5;
constexpr std::size_t nothing = 6;

ActionTable table_of_actions() {
    ActionTable table;
    table.actions = {
        {{{PlaybackMode::Loop, std::nullopt, std::nullopt, std::nullopt, 0.0F, 0.0F}}, {}},
        {{{PlaybackMode::Loop, 1, 1, std::nullopt, 0.0F, 0.0F}}, {}},
        {{{PlaybackMode::Overlay, 10, 10, std::nullopt, 0.0F, 0.0F}},
         {{{7}, {{PlaybackMode::Once, 10, 10, std::nullopt, 0.0F, 0.0F}}}}},
        {{{PlaybackMode::Once, 50, 50, 55, 0.0F, 0.0F}, {PlaybackMode::Once, 51, 51, 56, 0.0F, 0.5F}}, {}},
        {{{PlaybackMode::OverlayLoop, 60, 60, std::nullopt, 0.0F, 0.0F}}, {}},
        {{{PlaybackMode::Loop, 27, 28, std::nullopt, 0.25F, 0.0F}}, {}},
        {},
    };
    return table;
}

Layer sounding(Layer layer, std::uint8_t track) {
    layer.sound_track = track;
    return layer;
}

} // namespace

TEST_CASE("act has a creature play the animations of an action") {
    const auto table = table_of_actions();
    const auto set = set_of({0, 1, 9, 10, 27, 28, 45, 50, 51, 55, 56, 60, 72, 74, 152});
    Playback playback;
    const Performer creature;
    REQUIRE(simulation::act(playback, set, table, level::creature_action::stand, creature, 0.0));
    REQUIRE(playback == Playback{{Layer{Role::Base, 0, 0.0}}});

    SUBCASE("with the whole body, looping or once before what follows") {
        REQUIRE(simulation::act(playback, set, table, level::creature_action::walk, creature, 1.0));
        CHECK(playback == Playback{{sounding({Role::Base, 1, 1.0}, 0)}});
        REQUIRE(simulation::act(playback, set, table, die, creature, 2.0));
        CHECK(playback == Playback{{sounding({Role::Base, 50, 2.0, 4.0, 1}, 3), Layer{Role::Next, 55, 4.0}}});
    }
    SUBCASE("in one of its ways, by chance") {
        for (const auto& [chance, number] : {std::pair{0.0F, 50}, {0.49F, 50}, {0.5F, 51}, {1.0F, 51}}) {
            CAPTURE(chance);
            REQUIRE(simulation::act(playback, set, table, die, creature, 2.0, chance));
            CHECK(int{playback.find(Role::Base)->number} == number);
        }
        CHECK(playback.find(Role::Next)->started == 3.5);
    }
    SUBCASE("mirrored, with the animation for the other side, eased in") {
        REQUIRE(simulation::act(playback, set, table, dodge, {0, true}, 2.0));
        CHECK(playback.find(Role::Base)->number == 28);
        CHECK(playback.find(Role::Base)->in->to == 2.25);
        REQUIRE(simulation::act(playback, set, table, dodge, creature, 3.0));
        CHECK(playback.find(Role::Base)->number == 27);
    }
    SUBCASE("over the body or, for some body types, with all of it") {
        REQUIRE(simulation::act(playback, set, table, strike, creature, 1.0));
        CHECK(playback.find(Role::Base)->number == 0);
        CHECK(playback.find(Role::Overlay)->number == 10);
        playback.stop();
        REQUIRE(simulation::act(playback, set, table, strike, {7, false, 9}, 1.0));
        CHECK(playback == Playback{{sounding({Role::Base, 10, 1.0, 3.0, 1}, 1), Layer{Role::Next, 9, 3.0}}});
    }
    SUBCASE("nothing for a number that is no action, or without the animation") {
        const auto before = playback;
        CHECK_FALSE(simulation::act(playback, set, table, nothing, creature, 1.0));
        CHECK_FALSE(simulation::act(playback, set, table, 1000, creature, 1.0));
        CHECK_FALSE(simulation::act(playback, set_of({0}), table, level::creature_action::walk, creature, 1.0));
        CHECK(playback == before);
    }
}

TEST_CASE("A creature leaves its stance in a fight for what it does over its body, and goes back into it") {
    const auto table = table_of_actions();
    const auto set = set_of({0, 1, 9, 10, 45, 60, 62, 72, 74, 152});
    const Performer fighter{0, false, simulation::creature_stance::fighting};
    Playback playback;
    const auto base_under = [&](std::uint8_t number, std::size_t action, const Performer& creature) {
        playback.stop();
        REQUIRE(playback.play(set, number, 0.0));
        REQUIRE(simulation::act(playback, set, table, action, creature, 1.0));
        return int{playback.find(Role::Base)->number};
    };

    for (const auto action : {strike, block}) {
        CAPTURE(action);
        CHECK(base_under(9, action, fighter) == 0);
        CHECK(base_under(62, action, {0, false, 62}) == 0);
        CHECK(base_under(74, action, fighter) == 0);
        CHECK(base_under(74, action, {0, false, 152}) == 152);
        // Animation 72, one of those in which it looks around, is not replaced.
        CHECK(base_under(72, action, fighter) == 72);
        CHECK(base_under(45, action, fighter) == 1);
        CHECK(base_under(1, action, fighter) == 1);
        CHECK(base_under(152, action, fighter) == 152);
    }
    SUBCASE("also while the stance is what is to follow") {
        playback.stop();
        REQUIRE(playback.play(set, 10, 0.0, 1));
        REQUIRE(playback.queue(set, 9, 0.0));
        REQUIRE(simulation::act(playback, set, table, strike, fighter, 1.0));
        CHECK(playback.find(Role::Base)->number == 0);
        CHECK_FALSE(playback.find(Role::Next));
    }
    SUBCASE("back once what it did has ended") {
        CHECK(base_under(9, strike, fighter) == 0);
        simulation::update(playback, set, table, fighter, 2.9);
        CHECK(playback.find(Role::Base)->number == 0);
        simulation::update(playback, set, table, fighter, 3.0);
        CHECK(playback == Playback{{Layer{Role::Base, 9, 3.0}}});
    }
    SUBCASE("while one at ease stands on as before") {
        CHECK(base_under(0, strike, {}) == 0);
        simulation::update(playback, set, table, {}, 4.0);
        CHECK(playback == Playback{{Layer{Role::Base, 0, 0.0}}});
    }
    SUBCASE("but one that walks goes on walking, and one that holds something stays as it is") {
        CHECK(base_under(1, strike, fighter) == 1);
        simulation::update(playback, set, table, fighter, 4.0);
        CHECK(playback == Playback{{Layer{Role::Base, 1, 0.0}}});
        CHECK(base_under(9, block, fighter) == 0);
        simulation::update(playback, set, table, fighter, 50.0);
        CHECK(playback.find(Role::Base)->number == 0);
    }
}

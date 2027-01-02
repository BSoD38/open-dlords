#include "scene_rules_data.h"

#include "engine/rules/moon_bridge.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using odl::rules::MoonBridgeChoice;
using Event = MoonBridgeChoice::Event;
using Outcome = MoonBridgeChoice::Outcome;

// At bridge 1 of `test_scene_rules`. The player has learned bridge 2 and carries the item of bridge 5.
struct Traveller {
    std::vector<odl::data::MoonBridge> bridges = test_scene_rules().moon_bridges;
    odl::data::Character character;

    Traveller() {
        character.quests[MoonBridgeChoice::known_bridges_quest] = 0b100;
        character.carried.push_back({.item = 450});
    }
    MoonBridgeChoice at_bridge() { return {bridges, 1, character}; }
    // What a departure with these runes comes to.
    Outcome outcome_of(std::array<std::uint8_t, 3> runes, bool is_blocked = false) {
        auto choice = at_bridge();
        for (const auto rune : runes) {
            REQUIRE(choice.pick(rune));
        }
        choice.activate();
        REQUIRE(choice.advance(MoonBridgeChoice::departure_seconds) == Event::Departed);
        return choice.outcome(is_blocked);
    }
};

} // namespace

TEST_CASE("a Moon Bridge teaches itself and the bridge whose item the player carries, and offers their runes") {
    Traveller traveller;
    auto choice = traveller.at_bridge();
    CHECK(traveller.character.quests[MoonBridgeChoice::known_bridges_quest] == 0b100110);
    CHECK(choice.knows(5));
    CHECK(!choice.knows(0));

    CHECK(choice.shown() == 1);
    choice.show_next(1);
    CHECK(choice.shown() == 2);
    choice.show_next(1);
    CHECK(choice.shown() == 5);
    choice.show_next(1);
    CHECK(choice.shown() == 1);
    choice.show_next(-1);
    CHECK(choice.shown() == 5);

    // Rune 3 is only of bridges that the player does not know.
    CHECK(!choice.is_rune_known(3));
    CHECK(!choice.pick(3));
    CHECK(choice.pick(8));
    CHECK(choice.is_rune_picked(8));
    CHECK(!choice.pick(8));
    CHECK(std::vector(choice.picked().begin(), choice.picked().end()) == std::vector<std::uint8_t>{8});
}

TEST_CASE("three runes can be activated, and a departure from a Moon Bridge sounds again a second before its end") {
    Traveller traveller;
    auto choice = traveller.at_bridge();
    CHECK(choice.pick(2));
    CHECK(choice.pick(4));
    choice.activate();
    CHECK(!choice.is_departing());
    choice.clear();
    CHECK(choice.picked().empty());
    for (const auto rune : std::array<std::uint8_t, 3>{2, 4, 1}) {
        CHECK(choice.pick(rune));
    }
    CHECK(!choice.pick(0));
    CHECK(!choice.is_departing());
    CHECK(choice.can_activate());
    choice.activate();
    CHECK(choice.is_departing());

    // Nothing counts during a departure.
    choice.clear();
    choice.show_next(1);
    CHECK(choice.picked().size() == 3);
    CHECK(choice.shown() == 1);
    CHECK(!choice.advance(1.9F));
    CHECK(choice.advance(0.2F) == Event::SecondSound);
    CHECK(!choice.advance(0.2F));
    CHECK(choice.advance(0.8F) == Event::Departed);
    CHECK(!choice.is_departing());
    CHECK(choice.chosen() == std::size_t{2});
}

TEST_CASE("a departure from a Moon Bridge takes the player to the bridge of the three runes, if it knows that one") {
    Traveller traveller;
    CHECK(traveller.outcome_of({2, 4, 1}) == Outcome::Travels);
    // The runes of a bridge in another order are those of no bridge.
    CHECK(traveller.outcome_of({4, 2, 1}) == Outcome::Nothing);
    CHECK(traveller.outcome_of({4, 2, 1}, true) == Outcome::Nothing);
    // The bridge that the player is at.
    CHECK(traveller.outcome_of({4, 0, 8}) == Outcome::Nothing);
    // Bridge 3, whose runes are all of bridges that the player knows.
    CHECK(traveller.outcome_of({8, 7, 6}) == Outcome::Unknown);
    // A set flag counts before anything else.
    CHECK(traveller.outcome_of({2, 4, 1}, true) == Outcome::Blocked);
    CHECK(traveller.outcome_of({4, 0, 8}, true) == Outcome::Blocked);
    CHECK(traveller.outcome_of({8, 7, 6}, true) == Outcome::Blocked);
}

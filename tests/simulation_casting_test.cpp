#include "engine/simulation/casting.h"

#include <doctest/doctest.h>

using namespace odl;
using simulation::Casting;

namespace {

rules::Launch launch(std::uint16_t spell, float after, bool held = false) {
    return {.effect = 1, .spell = spell, .after = after, .held = held};
}

} // namespace

TEST_CASE("the spells of a cast leave when their time comes") {
    Casting casting;
    casting.begin({.launches = {launch(1, 0.5F), launch(2, 1.0F)}, .emitters = {{.kind = 7, .until = 0.75F}}});
    casting.update(0.4F);
    CHECK(casting.take_launches().empty());
    CHECK(casting.emitters().size() == 1);
    casting.update(0.4F);
    const auto first = casting.take_launches();
    REQUIRE(first.size() == 1);
    CHECK(first.front().spell == 1);
    CHECK(casting.emitters().empty());
    CHECK(casting.under_way());
    casting.update(0.4F);
    CHECK(casting.take_launches().size() == 1);
    CHECK_FALSE(casting.under_way());
}

TEST_CASE("what stops a cast leaves nothing of it to come") {
    Casting casting;
    casting.begin({.launches = {launch(1, 0.0F), launch(2, 1.0F)}});
    casting.update(0.1F);
    casting.stop();
    casting.update(2.0F);
    CHECK(casting.take_launches().size() == 1);
}

TEST_CASE("damage delays what waits for the cast") {
    Casting casting;
    CHECK_FALSE(casting.bears(10, 100));
    casting.begin({.launches = {launch(1, 1.0F, true), launch(2, 1.0F)}, .held_for = 1.0F, .steady_seconds = 1.0F});
    CHECK(casting.bears(100, 100));
    casting.update(1.1F);
    const auto free = casting.take_launches();
    REQUIRE(free.size() == 1);
    CHECK(free.front().spell == 2);
    CHECK(casting.is_held());
    // A magic weapon shoots in between.
    casting.begin({.launches = {launch(3, 0.0F)}});
    CHECK(casting.is_held());
    casting.update(0.1F);
    CHECK(casting.take_launches().size() == 1);
    CHECK(casting.take_launches().empty());
    casting.update(0.15F);
    CHECK(casting.take_launches().size() == 1);
    CHECK_FALSE(casting.is_held());
    CHECK_FALSE(casting.bears(10, 100));
}

TEST_CASE("a cast that damage can delay says how far it is, and of which spell") {
    Casting casting;
    CHECK_FALSE(casting.progress());
    casting.begin({.launches = {launch(7, 2.0F, true)}, .held_for = 2.0F, .steady_seconds = 1.0F});
    CHECK(casting.progress() == Casting::Progress{7, 0.0F});
    casting.update(0.5F);
    CHECK(casting.progress() == Casting::Progress{7, 0.25F});
    // The shot of a magic weapon is no cast of its own.
    casting.begin({.launches = {launch(3, 0.0F)}});
    CHECK(casting.progress() == Casting::Progress{7, 0.25F});
    casting.update(1.25F);
    CHECK(casting.progress() == Casting::Progress{7, 0.875F});
    casting.update(0.25F);
    CHECK_FALSE(casting.progress());

    casting.begin({.launches = {launch(8, 1.0F)}, .steady_seconds = 1.0F});
    CHECK_FALSE(casting.progress());
}

TEST_CASE("damage sets the progress of a cast back, and what stops the cast ends it") {
    Casting casting;
    casting.begin({.launches = {launch(7, 2.0F, true)}, .held_for = 2.0F});
    // 30 % of the time of the cast, then 20 %.
    CHECK(casting.bears(100, 100));
    CHECK(casting.progress() == Casting::Progress{7, 0.0F});
    casting.update(1.6F);
    CHECK(casting.progress()->done == doctest::Approx(0.5F));
    CHECK(casting.bears(100, 100));
    CHECK(casting.progress()->done == doctest::Approx(0.3F));
    casting.stop();
    CHECK_FALSE(casting.progress());
}

#include "field.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstdint>
#include <optional>

using namespace odl;
using formats::Vec3;

namespace {

constexpr float backwards = 512.0F;

struct Duel : Field {
    explicit Duel(bool steam = true) : Field(steam) {
        for (const auto weapon : {club, bow}) {
            items.items[weapon - 1U].category = data::ItemRecord::Weapon;
        }
        items.items[club - 1U].reach = 1536;
        character.carried = {{.item = club, .worn = true}};
        character.attributes[data::Dexterity] = 100;
    }
    void hold_a_bow() {
        character.carried = {{.item = bow, .worn = true}};
        character.ranged_in_hand = true;
    }
    std::uint32_t stand(const Vec3& at, std::uint32_t number) {
        return add(start + at, number, monster, {.hit_points = 30000, .speed = 0, .strike = 0});
    }
    simulation::PlayerCharacter& player() { return *simulation->player(); }
    std::optional<std::uint32_t> target() const {
        const auto* actor = simulation->target();
        return actor != nullptr ? std::optional(actor->creature.number) : std::nullopt;
    }
    void strike(float seconds) {
        for (float left = seconds; left > frame / 2; left -= frame) {
            simulation->set_steering({.strikes = true});
            live(frame);
        }
    }
};

} // namespace

TEST_CASE("the player of the Steam version has a target from its first hit on, whatever way it looks then") {
    Duel duel;
    const auto foe = duel.stand({0.0F, 0.0F, 1200.0F}, first);
    duel.live(0.5F);
    CHECK(duel.player().foe() == foe);
    CHECK(!duel.target());
    duel.strike(3.0F);
    CHECK(duel.target() == foe);
    CHECK(duel.simulation->target()->life.behaviour().provoked);
    duel.player().movement.face(backwards);
    duel.live(1.0F);
    CHECK(duel.target() == foe);
    CHECK(duel.simulation->clear_target());
    CHECK(!duel.simulation->clear_target());
    duel.live(0.5F);
    CHECK(!duel.target());
}

TEST_CASE("the target of the Collector's Edition is the foe ahead, and nothing else clears it") {
    Duel duel(false);
    const auto foe = duel.stand({0.0F, 0.0F, 1200.0F}, first);
    duel.live(0.5F);
    CHECK(duel.target() == foe);
    CHECK(!duel.simulation->clear_target());
    CHECK(duel.target() == foe);
    duel.player().movement.face(backwards);
    duel.live(frame);
    CHECK(!duel.target());
}

TEST_CASE("a target that is too far away, hidden from it or dead is lost, and so is that of a player who is helpless") {
    Duel duel;
    const auto foe = duel.stand({0.0F, 0.0F, 30000.0F}, first);
    const auto is_kept = [&] {
        duel.player().target = foe;
        duel.live(frame);
        return duel.target() == foe;
    };
    CHECK(is_kept());
    duel.actor(foe).life.set_position(start + Vec3{0.0F, 0.0F, 33000.0F});
    CHECK(!is_kept());
    duel.actor(foe).life.set_position(start + Vec3{0.0F, 0.0F, 3000.0F});
    // It does not come back by itself.
    duel.live(frame);
    CHECK(!duel.target());
    CHECK(is_kept());

    duel.character.status_effects.stone = true;
    CHECK(!is_kept());
    duel.character.status_effects.stone = false;
    CHECK(is_kept());
    duel.character.hit_points = 0;
    CHECK(!is_kept());
}

TEST_CASE("an ally that is the player's target stays so, though it is no foe") {
    Duel duel;
    const auto ally = duel.summon_one(beast, {.speed = 0, .strike = 0});
    duel.actor(ally).life.set_position(start + Vec3{0.0F, 0.0F, 1200.0F});
    duel.live(0.5F);
    CHECK(!duel.player().foe());
    duel.player().target = ally;
    duel.live(0.5F);
    CHECK(duel.target() == ally);
}

TEST_CASE("an attack of the Steam version goes at the target before one who is nearer") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        Duel duel(steam);
        const auto nearer = duel.stand({0.0F, 0.0F, 1100.0F}, first);
        const auto farther = duel.stand({500.0F, 0.0F, 1300.0F}, second);
        const auto unhurt = duel.hit_points_of(nearer);
        const auto hurt = [&](std::uint32_t number) { return duel.hit_points_of(number) < unhurt; };
        duel.player().target = farther;
        // The first hit pushes whom it meets out of reach.
        while (!hurt(nearer) && !hurt(farther)) {
            duel.strike(frame);
            REQUIRE(duel.now < 30.0);
        }
        CHECK(hurt(farther) == steam);
        CHECK(hurt(nearer) == !steam);
        CHECK(duel.target() == (steam ? farther : nearer));
    }
}

TEST_CASE("a shot makes the foe ahead the target if it is in range of the weapon, and else goes at the target") {
    Duel duel;
    duel.hold_a_bow();
    const auto near_by = duel.stand({300.0F, 0.0F, 8000.0F}, first);
    const auto far_away = duel.stand({20000.0F, 0.0F, 0.0F}, second);
    const auto shoot = [&] {
        duel.strike(frame);
        for (int i = 0; i < 60 && duel.simulation->missiles().empty(); ++i) {
            duel.live(frame);
        }
        REQUIRE(duel.simulation->missiles().size() == 1);
        const auto direction = duel.simulation->missiles().front().direction;
        while (!duel.simulation->missiles().empty()) {
            duel.live(1.0F);
        }
        return direction;
    };
    duel.live(frame);
    REQUIRE(!duel.target());
    shoot();
    CHECK(duel.target() == near_by);

    duel.player().target = far_away;
    shoot();
    CHECK(duel.target() == near_by);

    duel.actor(near_by).life.set_position(start + Vec3{0.0F, 0.0F, -8000.0F});
    duel.player().target = far_away;
    CHECK(shoot().x > 0.9F);
    CHECK(duel.target() == far_away);

    duel.simulation->clear_target();
    CHECK(shoot().z > 0.99F);
    CHECK(!duel.target());
}

TEST_CASE("the key goes from one foe ahead to the next by their distance, and then to the first again") {
    Duel duel;
    const auto cycle = [&] {
        duel.simulation->cycle_target(0.0F);
        return duel.target();
    };
    CHECK(!cycle());
    const auto far_away = duel.stand({0.0F, 0.0F, 9000.0F}, first);
    // The foe ahead is the one with the lowest sum of distance and angle, and this is another order.
    const auto aside = duel.stand({5500.0F, 0.0F, 6500.0F}, first + 1);
    const auto ahead = duel.stand({0.0F, 0.0F, 8600.0F}, first + 2);
    duel.stand({0.0F, 0.0F, -3000.0F}, first + 3);
    duel.stand({0.0F, 0.0F, 33000.0F}, first + 4);
    const auto ally = duel.summon_one(beast, {.speed = 0, .strike = 0});
    duel.actor(ally).life.set_position(start + Vec3{0.0F, 0.0F, 2000.0F});
    duel.live(frame);
    CHECK(duel.player().foe() == ahead);
    for (int round = 0; round < 2; ++round) {
        CHECK(cycle() == aside);
        CHECK(cycle() == ahead);
        duel.live(frame);
        CHECK(cycle() == far_away);
    }
    duel.simulation->cycle_target(backwards);
    CHECK(duel.target() == first + 3);
    // Nobody is there, so the target stays.
    duel.simulation->cycle_target(768.0F);
    CHECK(duel.target() == first + 3);
    duel.character.status_effects.stone = true;
    duel.simulation->cycle_target(0.0F);
    CHECK(duel.target() == first + 3);
}

TEST_CASE("the key goes round among the twelve nearest foes") {
    Duel duel;
    for (std::uint32_t i = 0; i < 14; ++i) {
        duel.stand({0.0F, 0.0F, 2000.0F + 1000.0F * static_cast<float>(i)}, first + i);
    }
    for (std::uint32_t i = 0; i < 13; ++i) {
        duel.simulation->cycle_target(0.0F);
        CHECK(duel.target() == first + i % 12);
    }
}

TEST_CASE("the key does nothing in the Collector's Edition") {
    Duel duel(false);
    const auto nearer = duel.stand({0.0F, 0.0F, 3000.0F}, first);
    duel.stand({0.0F, 0.0F, 6000.0F}, second);
    duel.live(frame);
    duel.simulation->cycle_target(0.0F);
    CHECK(duel.target() == nearer);
}

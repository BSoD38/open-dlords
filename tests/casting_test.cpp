#include <doctest/doctest.h>

#include "engine/rules/casting.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <set>
#include <utility>
#include <vector>

using namespace odl::rules;
using odl::data::Spell;
using odl::data::SpellSchool;
using odl::data::SpellTable;
using odl::formats::MonsterRecord;
using At = Launch::At;

namespace {

constexpr std::size_t man = 0x3B;
constexpr std::int16_t stands_and_casts = 0x3B;
constexpr std::int16_t with_both_arms = 0x2F;

Spell spell_of(std::uint16_t number, SpellSchool school = SpellSchool::Celestial) {
    return {.number = number, .school = school, .level = 2, .caster_action = stands_and_casts};
}

Cast cast(const Spell& spell, const Caster& caster) {
    std::minstd_rand random(5);
    return cast_of(spell, caster, random);
}

std::vector<float> times_of(const Cast& cast) {
    std::vector<float> times;
    for (const auto& launch : cast.launches) {
        times.push_back(launch.after);
    }
    return times;
}

} // namespace

TEST_CASE("a cast launches the missile of the spell from the hand, lit by an emitter until just after") {
    SUBCASE("Collector's Edition: when the action comes to it") {
        const auto fire = cast(spell_of(2), {.is_player = true, .body_type = man, .time_ms = 2000});
        CHECK(fire.launches ==
              std::vector<Launch>{{.effect = 115, .spell = 2, .after = 0.6F, .socket = 0, .sound = 16}});
        CHECK(fire.emitters == std::vector<HandEmitter>{{60, {115, -1}, 0, 0.7F}});
        CHECK(fire.action == 0x3B);
        CHECK(fire.rate == 1.0F);
        CHECK(fire.ready_after == 2.0F);
        CHECK(fire.held_for == 0.0F);
    }
    SUBCASE("Steam: at the end of the cast, which the action is slowed down to") {
        const auto fire =
            cast(spell_of(2), {.steam_version = true, .is_player = true, .body_type = man, .time_ms = 2000});
        CHECK(fire.launches ==
              std::vector<Launch>{
                  {.effect = 115, .spell = 2, .after = 2.0F, .socket = 0, .held = true, .sound = 16}});
        CHECK(fire.rate == doctest::Approx(0.3F));
        CHECK(fire.emitters.front().until == doctest::Approx(0.7F / 0.3F));
        CHECK(fire.ready_after == doctest::Approx(2.1F));
        CHECK(fire.held_for == 2.0F);
        CHECK(fire.steady_for == 1.0F);
        const auto of_a_creature = cast(spell_of(2), {.steam_version = true, .body_type = man, .time_ms = 2000});
        CHECK(of_a_creature.held_for == 2.0F);
        CHECK_MESSAGE(!of_a_creature.launches.front().held, "damage does not delay the missile of a creature");
    }
}

TEST_CASE("a spell without a missile works when the cast starts, in the Steam version mostly when it ends") {
    auto summons = spell_of(6);
    summons.caster_action = with_both_arms;
    const auto of_the_cast = [&](const Spell& spell, bool steam) {
        const auto launches =
            cast(spell, {.steam_version = steam, .is_player = true, .body_type = man, .time_ms = 3000}).launches;
        REQUIRE(!launches.empty());
        CHECK(launches.front().effect == 0);
        CHECK(launches.front().spell == spell.number);
        return std::pair(launches.front().after, launches.front().at);
    };
    CHECK(of_the_cast(summons, false) == std::pair(0.0F, At::Caster));
    CHECK(of_the_cast(summons, true) == std::pair(3.0F, At::Target));
    CHECK(of_the_cast(spell_of(53), true) == std::pair(0.0F, At::Caster));
    CHECK(of_the_cast(spell_of(14), false) == std::pair(0.0F, At::Target));
    CHECK(of_the_cast(spell_of(14), true) == std::pair(3.0F, At::Enemy));
    CHECK(of_the_cast(spell_of(92), true) == std::pair(0.0F, At::Friend));
    CHECK(cast(spell_of(22), {.is_player = true, .body_type = man, .time_ms = 3000}).launches.empty());
}

TEST_CASE("a volley follows a breath with missiles of another spell to either side") {
    std::minstd_rand random(3);
    const Caster dragon{.body_type = 0x53, .time_ms = 3000};
    for (int i = 0; i < 100; ++i) {
        const auto launches = cast_of(spell_of(26), dragon, random).launches;
        REQUIRE(launches.size() == 4);
        CHECK(launches[0] == Launch{.effect = 124, .spell = 18, .after = 0.6F, .socket = 13, .sound = 19});
        CHECK(launches[3].effect == 111);
        CHECK(launches[3].spell == 3);
        CHECK(launches[3].after == doctest::Approx(1.35F));
        CHECK((launches[1].turn >= -7.0F && launches[1].turn <= -1.0F));
        CHECK(launches[2].turn == 0.0F);
        CHECK((launches[3].turn >= 2.0F && launches[3].turn <= 8.0F));
    }
    const auto two = cast(spell_of(135), {.body_type = 0x28, .time_ms = 3000}).launches;
    REQUIRE(two.size() == 2);
    CHECK(two[0] == Launch{.effect = 134, .spell = 21, .after = 0.33F, .socket = 13, .sound = 62});
    CHECK(two[1].effect == 32);
    CHECK(two[1].spell == 37);
    CHECK(cast(spell_of(79), {.body_type = man, .time_ms = 3000}).launches.size() == 5);
    const auto of_two_hands = cast(spell_of(16), {.is_player = true, .body_type = man, .time_ms = 3000}).launches;
    REQUIRE(of_two_hands.size() == 2);
    CHECK(of_two_hands[0].socket == 0);
    CHECK(of_two_hands[1].socket == 1);
}

TEST_CASE("a creature breathes as its body type does, on the ground and in the air") {
    const auto on_the_ground = cast(spell_of(18), {.body_type = 0x24, .time_ms = 1000});
    CHECK(on_the_ground.action == 0x44);
    CHECK(times_of(on_the_ground) == std::vector<float>{1.2F});
    CHECK(on_the_ground.busy == 2.8F);
    CHECK_MESSAGE(on_the_ground.ready_after == 3.0F, "a breath has a time of its own");
    CHECK(cast(spell_of(18), {.body_type = 0x24, .flies = true, .time_ms = 1000}).action == 0x5E);
    const auto of_steam = cast(spell_of(18), {.steam_version = true, .body_type = 0x24, .time_ms = 1000});
    CHECK_MESSAGE(times_of(of_steam) == std::vector<float>{1.2F}, "the breath of a creature is not slowed down");
}

TEST_CASE("how long a cast takes") {
    const auto ready_after = [](Caster caster, SpellSchool school = SpellSchool::Arcane) {
        return cast(spell_of(2, school), caster).ready_after;
    };
    SUBCASE("Collector's Edition: skill and Quickened shorten it, to a quarter at the least") {
        CHECK(ready_after({.is_player = true, .time_ms = 4000}) == 4.0F);
        CHECK(ready_after({.is_player = true, .time_ms = 4000, .levels_above = 5}) == 3.5F);
        CHECK(ready_after({.is_player = true, .time_ms = 4000, .levels_above = 5, .quick = true}) == 1.75F);
        CHECK(ready_after({.is_player = true, .time_ms = 4000, .levels_above = 50}) == 1.0F);
        CHECK(ready_after({.is_player = true, .time_ms = 4000, .levels_above = 5}, SpellSchool::Creatures) == 4.0F);
        CHECK_MESSAGE(ready_after({.is_player = true, .body_type = man, .time_ms = 100}) == doctest::Approx(0.7F),
                      "not before the missile has left");
    }
    SUBCASE("Steam: Flash leaves half a second") {
        CHECK(ready_after({.steam_version = true, .is_player = true, .time_ms = 4000}) == doctest::Approx(4.1F));
        CHECK(ready_after({.steam_version = true, .is_player = true, .time_ms = 4000, .quick = true}) ==
              doctest::Approx(0.6F));
        CHECK(ready_after({.steam_version = true, .is_player = true, .drinks_a_potion = true, .time_ms = 4000}) ==
              0.0F);
    }
    SUBCASE("a few body types are quicker or slower") {
        CHECK(ready_after({.body_type = 0x53, .time_ms = 4000}) == 2.0F);
        CHECK(ready_after({.body_type = 0x74, .time_ms = 4000}) == 5.0F);
    }
    SUBCASE("the stream from both hands plays to its end") {
        auto stream = spell_of(36);
        stream.caster_action = 0x32;
        CHECK(cast(stream, {.is_player = true, .time_ms = 1000}).ready_after == 3.3F);
    }
}

TEST_CASE("a silenced caster goes through the motions and launches nothing but a breath") {
    const Caster silenced{.body_type = man, .silenced = true, .time_ms = 2000};
    const auto fire = cast(spell_of(2), silenced);
    CHECK(fire.launches.empty());
    CHECK(fire.emitters.empty());
    CHECK(fire.action);
    CHECK(fire.ready_after == 2.0F);
    CHECK(cast(spell_of(8), silenced).launches.size() == 1);
}

TEST_CASE("a player of the Collector's Edition invokes a spell from an item") {
    const Caster player{.is_player = true, .body_type = man, .time_ms = 1000};
    const auto heals = invoked_cast_of(spell_of(4), player);
    REQUIRE(heals);
    CHECK(heals->launches == std::vector<Launch>{{.effect = 62, .spell = 4, .at = At::Caster, .sound = 52}});
    CHECK(heals->action == 0x36);
    CHECK(heals->ready_after == 2.75F);
    const auto streams = invoked_cast_of(spell_of(71), player);
    REQUIRE(streams);
    CHECK(times_of(*streams) == std::vector<float>{0.53F, 0.53F});
    REQUIRE(streams->emitters.size() == 2);
    CHECK(!streams->emitters[0].silent);
    CHECK(streams->emitters[1].silent);
    const auto summons = invoked_cast_of(spell_of(6), player);
    REQUIRE(summons);
    CHECK(summons->busy == 1.6F);
    CHECK(summons->ready_after == 1.0F);
    CHECK_MESSAGE(!invoked_cast_of(spell_of(2), player), "only a wand casts it");
}

TEST_CASE("a weapon that shoots magic sends the missiles of its number") {
    const Caster player{.steam_version = true, .is_player = true, .body_type = man, .time_ms = 1500};
    const auto five = cast_of_a_weapon(10, player);
    REQUIRE(five);
    CHECK(times_of(*five) == std::vector<float>{0.5F, 0.625F, 0.75F, 0.875F, 1.0F});
    CHECK(five->launches.front() == Launch{.effect = 126, .spell = 15, .after = 0.5F, .turn = -18.0F, .sound = 16});
    CHECK(five->launches.back().turn == 54.0F);
    CHECK(five->action == 0x33);
    CHECK(five->ready_after == 1.5F);
    CHECK(five->steady_for == 1.0F);
    CHECK(!cast_of_a_weapon(5, player)->action);
    CHECK(!cast_of_a_weapon(4, {.body_type = man})->action);
    CHECK(cast_of_a_weapon(4, {.body_type = 7})->action == 0x33);
    CHECK(!cast_of_a_weapon(3, player));
    CHECK(!cast_of_a_weapon(13, player));
}

TEST_CASE("a cast is heard at each launch, and a spell without a missile as the version has it") {
    const auto of = [](std::uint16_t number, bool steam, bool silenced = false) {
        return cast(spell_of(number), {.steam_version = steam,
                                       .is_player = true,
                                       .body_type = man,
                                       .silenced = silenced,
                                       .time_ms = 3000});
    };
    const auto heard = [](const Cast& cast) {
        std::vector<int> sounds;
        for (const auto& launch : cast.launches) {
            sounds.push_back(launch.sound);
        }
        return sounds;
    };
    using Sounds = std::vector<int>;
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        CHECK(heard(of(8, steam)) == Sounds{0});
        CHECK_MESSAGE((heard(of(16, steam)) == Sounds{16, 0}), "the second hand is silent");
        CHECK(heard(of(26, steam)) == Sounds{19, 11, 11, 11});
        CHECK(heard(of(128, steam)) == Sounds{62, 46, 46, 46});
        CHECK(heard(of(79, steam)) == Sounds{29, 29, 29, 29, 29});
    }

    CHECK(of(34, false).sound == 38);
    CHECK(of(34, false, true).sound == 0);
    CHECK(heard(of(34, false)) == Sounds{0});
    CHECK(of(34, true).sound == 0);
    CHECK(heard(of(34, true)) == Sounds{38});
    CHECK(of(6, false).sound == 0);
    CHECK(heard(of(6, false)) == Sounds{0});
    const auto summons = of(6, true);
    CHECK(heard(summons) == Sounds{34, 33});
    CHECK(summons.launches.front().held);
    CHECK(summons.launches.back() == Launch{.after = 0.1F, .sound = 33});
    const auto chosen = heard(of(115, true)).front();
    CHECK((chosen == 478 || chosen == 479));

    const Caster player{.is_player = true, .body_type = man, .time_ms = 1000};
    CHECK(invoked_cast_of(spell_of(4), player)->sound == 0);
    CHECK(invoked_cast_of(spell_of(90), player)->sound == 52);
    CHECK(invoked_cast_of(spell_of(6), player)->sound == 36);
    CHECK(heard(*invoked_cast_of(spell_of(6), player)) == Sounds{0});
    CHECK(heard(*invoked_cast_of(spell_of(71), player)) == Sounds{60, 0});
    CHECK(heard(*cast_of_a_weapon(5, player)) == Sounds{1});
    CHECK(heard(*cast_of_a_weapon(11, player)) == Sounds{16, 16, 16});
}

TEST_CASE("damage delays a cast, less each time") {
    CHECK(put_off(3.0F, 5, 200, 0) == doctest::Approx(0.375F));
    CHECK(put_off(3.0F, 50, 200, 0) == doctest::Approx(0.9F));
    CHECK(put_off(3.0F, 50, 200, 1) == doctest::Approx(0.6F));
    CHECK(put_off(3.0F, 50, 200, 2) == doctest::Approx(0.3F));
    CHECK(put_off(3.0F, 50, 200, 3) == 0.0F);
    CHECK(put_off(3.0F, 50, 200, 9) == 0.0F);
}

TEST_CASE("a creature strays from a target that is far, by up to a sixteenth of the way beyond") {
    std::minstd_rand random(11);
    CHECK(stray_of_a_spell(2048.0F, random) == std::array{0.0F, 0.0F});
    float farthest = 0;
    for (int i = 0; i < 1000; ++i) {
        for (const float aside : stray_of_a_spell(2048.0F + 1600.0F, random)) {
            CHECK((aside >= -100.0F && aside < 100.0F));
            farthest = std::max(farthest, aside);
        }
    }
    CHECK(farthest > 90.0F);
    CHECK(aim_of_a_spell(false, false).strays);
    CHECK(aim_of_a_spell(true, false).without_a_target == 49152.0F);
    CHECK(aim_of_a_spell(true, true).without_a_target == 65536.0F);
}

TEST_CASE("a creature pays for its spells from the pool of the school, which comes back point by point") {
    MonsterRecord kind;
    kind.magic = {0, 3, 0, 0, 1};
    SpellPool pool = kind.magic;
    const auto spell = spell_of(2);
    CHECK(can_pay(pool, spell));
    pay(pool, spell);
    CHECK(pool == SpellPool{0, 1, 0, 0, 1});
    CHECK(!can_pay(pool, spell));
    give_back(pool, kind);
    CHECK(pool == SpellPool{0, 2, 0, 0, 1});
    CHECK(can_pay(pool, spell));
    give_back(pool, kind);
    give_back(pool, kind);
    CHECK(pool == kind.magic);
}

TEST_CASE("a creature chooses its spell by its distance, its pool and who needs help") {
    SpellTable spells;
    const auto add = [&](std::uint16_t number, Spell::Purpose purpose, bool clear_line = false) {
        spells.spells.push_back({.number = number,
                                 .school = SpellSchool::Celestial,
                                 .level = 2,
                                 .purpose = purpose,
                                 .needs_clear_line = clear_line});
    };
    add(1, Spell::Attacks, true);
    add(2, Spell::Attacks);
    add(4, Spell::Heals);
    add(6, Spell::Summons);
    add(31, Spell::Attacks);
    MonsterRecord kind;
    kind.body_type = man;
    kind.magic = {0, 9, 0, 0, 0};
    kind.chances.cast = 100;
    SpellSituation situation{.distance = 4000.0F, .clear_line = true};
    std::minstd_rand random(2);
    using Chosen = std::set<std::pair<int, bool>>;
    const auto chosen = [&] {
        Chosen all;
        for (int i = 0; i < 300; ++i) {
            const auto spell = next_spell(kind, spells, kind.magic, situation, random);
            all.emplace(spell ? spell->spell : 0, spell && spell->on_who_is_hurt);
        }
        return all;
    };

    SUBCASE("any that it can pay for") {
        kind.spells = {1, 2};
        CHECK(chosen() == Chosen{{1, false}, {2, false}});
        kind.magic = {9, 1, 9, 9, 9};
        CHECK(chosen() == Chosen{{0, false}});
        kind.magic = {0, 9, 0, 0, 0};
        kind.spells.clear();
        CHECK(chosen() == Chosen{{0, false}});
        kind.spells = {1};
        kind.chances.cast = 0;
        CHECK(chosen() == Chosen{{0, false}});
    }
    SUBCASE("none when it is silenced, or something stands in the way of the only one") {
        kind.spells = {1};
        situation.clear_line = false;
        CHECK(chosen() == Chosen{{0, false}});
        situation.clear_line = true;
        situation.silenced = true;
        CHECK(chosen() == Chosen{{0, false}});
    }
    SUBCASE("none from too near or too far, by its body type") {
        kind.spells = {2};
        const auto casts_from = [&](float distance) {
            situation.distance = distance;
            return chosen().contains({2, false});
        };
        CHECK(!casts_from(3000.0F));
        CHECK(casts_from(3072.0F));
        CHECK(!casts_from(32768.0F));
        kind.body_type = 0x53;
        CHECK(casts_from(2048.0F));
        kind.body_type = 0x43;
        CHECK(casts_from(1536.0F));
        CHECK(!casts_from(5200.0F));
        situation.kind = 744;
        situation.distance = 100.0F;
        CHECK_MESSAGE(chosen().size() == 2, "it casts one time in two");
    }
    SUBCASE("healing only for someone who needs it") {
        kind.spells = {4};
        CHECK(chosen() == Chosen{{0, false}});
        situation.someone_is_hurt = true;
        CHECK(chosen() == Chosen{{4, true}});
        situation.kind = 736;
        kind.spells = {2};
        situation.distance = 0;
        CHECK_MESSAGE((chosen() == Chosen{{4, true}}), "this creature heals the player");
    }
    SUBCASE("summoning while it has not enough summoned creatures") {
        kind.spells = {6};
        kind.hit_points.count = 12;
        CHECK(chosen() == Chosen{{6, false}});
        situation.summoned = 1;
        CHECK(chosen() == Chosen{{0, false}});
        kind.hit_points.count = 13;
        CHECK(chosen() == Chosen{{6, false}});
        situation.summoned = 2;
        CHECK(chosen() == Chosen{{0, false}});
    }
    SUBCASE("a few spells only now and then in the Steam version") {
        kind.spells = {31};
        situation.on_shared_cooldown = true;
        CHECK(chosen() == Chosen{{31, false}});
        situation.steam_version = true;
        CHECK(chosen() == Chosen{{0, false}});
    }
    SUBCASE("a spell for close quarters before the others") {
        kind.spells = {2};
        kind.near_spells[0] = {.spell = 1, .range = 1000, .chance = 100};
        CHECK(chosen() == Chosen{{2, false}});
        situation.distance = 999.0F;
        CHECK(chosen() == Chosen{{1, false}});
        kind.near_spells[0].range = 0;
        situation.distance = 20000.0F;
        CHECK(chosen() == Chosen{{1, false}});
    }
}

TEST_CASE("the more one has lost, the more it needs healing") {
    CHECK(need_of_healing(0, 100) == 0.0F);
    CHECK(need_of_healing(100, 100) == 0.0F);
    CHECK(need_of_healing(50, 100) == 4.0F);
    CHECK(need_of_healing(3, 100) > need_of_healing(50, 100));
}

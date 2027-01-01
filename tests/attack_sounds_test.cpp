#include "field.h"

#include "engine/rules/attack_sounds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>
#include <set>
#include <vector>

using namespace odl;

namespace {

using Numbers = std::set<std::int32_t>;
using Outcome = rules::AttackResult::Outcome;
using rules::AttackSound;

// All that such a hit can sound like, with 0 for silence.
Numbers heard_of(const rules::AttackResult& result, const rules::Impact& impact, bool steam_version = false) {
    std::minstd_rand random;
    Numbers heard;
    for (int i = 0; i < 300; ++i) {
        const auto sounds = rules::sounds_of(result, impact, steam_version, random);
        heard.insert(sounds.begin(), sounds.end());
        if (sounds.empty()) {
            heard.insert(0);
        }
    }
    return heard;
}

struct Heard {
    Numbers on_the_creature;
    Numbers on_the_player;
};
Heard heard_in(Field& field) {
    Heard heard;
    for (const auto& sound : field.simulation->take_sounds()) {
        (sound.creature == me ? heard.on_the_player : heard.on_the_creature).insert(sound.number);
    }
    return heard;
}

bool has_any(const Numbers& numbers, std::int32_t from, std::int32_t to) {
    return std::ranges::any_of(numbers, [=](std::int32_t number) { return number >= from && number <= to; });
}

} // namespace

TEST_CASE("a swing is heard a tenth of a second before its hit, by the class of the weapon") {
    rules::Move move;
    move.hits = {{.after = 0.5F}, {.after = 0.5F}};
    std::minstd_rand random;
    rules::ComingSounds sounds;
    constexpr std::uint16_t small = 2;
    for (int i = 0; i < 50; ++i) {
        sounds.start(rules::sounds_of(move, 0, false), 2.0F);
        sounds.pass_time(0.19F);
        CHECK_FALSE(sounds.is_due());
        sounds.pass_time(0.02F);
        const auto one = sounds.take_due(small, random);
        const auto other = sounds.take_due(small, random);
        REQUIRE((one && other));
        CHECK(has_any({*one}, 474, 477));
        CHECK(has_any({*other}, 474, 477));
        CHECK(one != other);
        CHECK_FALSE(sounds.take_due(small, random));
    }
    sounds.start(rules::sounds_of(move, 0, true));
    sounds.pass_time(1.0F);
    CHECK(has_any({sounds.take_due(small, random).value()}, 493, 494));

    constexpr std::size_t ogre = 25;
    move.style = 0xF;
    const auto on_the_ground = [](const AttackSound& sound) { return sound.of == AttackSound::Of::Ground; };
    CHECK(std::ranges::count_if(rules::sounds_of(move, ogre, false), on_the_ground) == 2);
    CHECK(std::ranges::count_if(rules::sounds_of(move, 0, false), on_the_ground) == 0);
}

TEST_CASE("a bow is heard as the arrow shows and as it leaves, and a throw shortly before it leaves") {
    using Of = AttackSound::Of;
    const auto bow = rules::sounds_of(rules::shot_of(20, false));
    CHECK(bow == std::vector<AttackSound>{{Of::BowDrawn, 0.5F}, {Of::BowShot, 0.933F}});
    const auto thrown = rules::sounds_of(rules::shot_of(20, true));
    REQUIRE(thrown.size() == 1);
    CHECK(thrown[0].of == Of::Throw);
    CHECK(thrown[0].after == doctest::Approx(0.5F));
    CHECK(rules::sounds_of(rules::shot_of(40, true)).at(0).of == Of::Swing);
}

TEST_CASE("a hit sounds by its damage, its weapon, what it meets and what it is made of") {
    const auto hit = [](int damage) { return rules::AttackResult{.outcome = Outcome::Hit, .damage = damage}; };
    const rules::AttackResult blocked{.outcome = Outcome::Blocked};
    const rules::AttackResult parried{.outcome = Outcome::Parried};
    CHECK(heard_of(hit(1), {}) == Numbers{435, 436});
    CHECK(heard_of(hit(5), {}) == Numbers{425, 426, 435, 436});
    CHECK(heard_of(hit(20), {.sound_class = 2}) == Numbers{415, 416});
    CHECK(heard_of(hit(0), {}) == Numbers{0});
    CHECK(heard_of(hit(1), {.by_magic = true}) == Numbers{478, 479});
    CHECK(heard_of(hit(1), {.type_of_the_target = 9}) == Numbers{423, 424});
    CHECK(heard_of(hit(20), {.sound_class = 5, .missile = true}) == Numbers{434, 445});

    CHECK(heard_of({.outcome = Outcome::Absorbed}, {.sound_class = 1}) == Numbers{427, 428, 429, 430, 431, 432});
    CHECK(heard_of(blocked, {.sound_class = 1, .shield = 0}) == Numbers{487, 488});
    CHECK(heard_of(blocked, {.sound_class = 1, .shield = 0, .behind_magic = true}) == Numbers{478, 479});
    CHECK(heard_of({.damage = 1, .on_shield = 9}, {.sound_class = 1, .shield = 1}) == Numbers{431, 432, 435, 436});

    CHECK(heard_of({.outcome = Outcome::Missed}, {.by_a_player = true}) == Numbers{460, 461});
    CHECK(heard_of({.outcome = Outcome::Missed}, {}) == Numbers{0, 460, 461});
    CHECK(heard_of({.outcome = Outcome::Missed}, {.missile = true}) == Numbers{0});
    CHECK(heard_of(parried, {.by_a_player = true}) == Numbers{460, 461});
    CHECK(heard_of(parried, {.by_a_player = true}, true) == Numbers{417, 418, 419, 420, 421, 422});
}

TEST_CASE("the swings of a fight are heard from who strikes, and the hits from who is struck") {
    for (const bool with_sounds : {false, true}) {
        Field field;
        field.items.items[Field::club - 1U].sound_class = 2;
        field.items.items[Field::club - 1U].reach = 1536;
        if (with_sounds) {
            field.simulation->set_voices(rules::CreatureVoices({}));
        }
        field.add(start + formats::Vec3{0.0F, 0.0F, 1200.0F}, first);
        field.actor(first).life.notice();
        field.live(10.0F);
        auto heard = heard_in(field);
        CHECK(has_any(heard.on_the_creature, 474, 477) == with_sounds);
        CHECK(has_any(heard.on_the_player, 415, 465) == with_sounds);
        CHECK_FALSE(has_any(heard.on_the_player, 474, 477));

        heard = {};
        for (int i = 0; i < 10; ++i) {
            field.simulation->set_steering({.strikes = true});
            field.live(1.0F);
            heard.on_the_player.merge(heard_in(field).on_the_player);
        }
        CHECK(has_any(heard.on_the_player, 474, 477) == with_sounds);
    }
}

TEST_CASE("an arrow is heard from the bow and from whom it meets") {
    Field field;
    field.items.items[Field::arrow - 1U].sound_class = 5;
    field.simulation->set_voices(rules::CreatureVoices({}));
    field.add(start + formats::Vec3{0.0F, 0.0F, 6000.0F}, first, monster, {.bow = Field::bow});
    field.actor(first).life.notice();
    field.live(20.0F);
    const auto heard = heard_in(field);
    CHECK(heard.on_the_creature.contains(480));
    CHECK(has_any(heard.on_the_creature, 481, 482));
    CHECK((heard.on_the_player.contains(434) || heard.on_the_player.contains(445)));
}

TEST_CASE("a giant that dies shakes the ground once it lies there") {
    constexpr std::size_t giant = 8;
    Field field;
    field.simulation->set_voices(rules::CreatureVoices({}));
    field.send_the_player_away();
    field.add(start, first, monster, {.body_type = giant});
    field.actor(first).be_hurt(100000, false);
    field.live(0.6F);
    CHECK_FALSE(heard_in(field).on_the_creature.contains(rules::giant_on_the_ground));
    bool shows_dust = false;
    for (int i = 0; i < 10; ++i) {
        field.live(frame);
        shows_dust = shows_dust || std::ranges::any_of(field.simulation->effect_launches(),
                                                       [](const auto& launch) { return launch.kind == 113; });
    }
    CHECK(shows_dust);
    CHECK(heard_in(field).on_the_creature.contains(rules::giant_on_the_ground));
}

#include "field.h"

#include "engine/rules/creature_moves.h"
#include "engine/rules/voices.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <set>
#include <vector>

using namespace odl;
using rules::CreatureVoices;

namespace {

// Sounds 100 to 104 for the groups 0 to 4. Only the group of pain has a cooldown, of 2 seconds.
std::array<formats::MonsterSoundRecord, 1> one_set() {
    std::array<formats::MonsterSoundRecord, 1> sets;
    for (std::size_t group = 0; group <= CreatureVoices::Attacks; ++group) {
        sets[0].groups[group].sounds = {static_cast<std::uint16_t>(100 + group)};
    }
    sets[0].groups[CreatureVoices::Hurt].cooldown = 2;
    return sets;
}

std::set<std::int32_t> heard_from(Field& field, std::uint32_t number) {
    std::set<std::int32_t> heard;
    for (const auto& sound : field.simulation->take_sounds()) {
        if (sound.creature == number) {
            heard.insert(sound.number);
        }
    }
    return heard;
}

} // namespace

TEST_CASE("the creatures of one monster kind share the cooldown of a group of sounds") {
    std::minstd_rand random;
    auto sets = one_set();
    sets[0].groups[CreatureVoices::Dies].sounds = {7, 8, 9};
    CreatureVoices voices(sets);

    std::set<std::int32_t> deaths;
    for (int i = 0; i < 200; ++i) {
        deaths.insert(voices.any_of(1, CreatureVoices::Dies, random));
    }
    CHECK(deaths == std::set<std::int32_t>{7, 8, 9});
    CHECK(voices.any_of(0, CreatureVoices::Dies, random) == 0);
    CHECK(voices.any_of(2, CreatureVoices::Dies, random) == 0);
    CHECK(voices.any_of(1, CreatureVoices::Casts, random) == 0);

    constexpr std::size_t goblin = 3;
    constexpr std::size_t troll = 4;
    voices.start_cooldown(goblin, 1, CreatureVoices::Hurt, random);
    CHECK_FALSE(voices.is_ready(goblin, CreatureVoices::Hurt));
    CHECK(voices.is_ready(goblin, CreatureVoices::Calls));
    CHECK(voices.is_ready(troll, CreatureVoices::Hurt));
    voices.pass_time(goblin, 1.9F);
    CHECK_FALSE(voices.is_ready(goblin, CreatureVoices::Hurt));
    voices.pass_time(goblin, 2.1F);
    CHECK(voices.is_ready(goblin, CreatureVoices::Hurt));
}

TEST_CASE("the voice of the player goes by sex and race, and the eighth race has no cries of its own") {
    std::minstd_rand random;
    const auto cries = [&random](const data::Character& character) {
        std::set<std::int32_t> numbers;
        for (int i = 0; i < 400; ++i) {
            numbers.insert(rules::cry_of_pain(character, random));
        }
        return numbers;
    };
    data::Character human;
    CHECK(cries(human) == std::set<std::int32_t>{660, 661, 662, 700, 701, 702});
    CHECK(rules::cry_of_death(human) == 630);

    data::Character elf;
    elf.race = 1;
    elf.is_female = true;
    CHECK(cries(elf) == std::set<std::int32_t>{663, 664, 665, 709, 710, 711});
    CHECK(rules::cry_of_death(elf) == 636);
    CHECK(rules::sound_of_drowning(elf) == 679);

    data::Character eighth;
    eighth.race = 7;
    CHECK(cries(eighth) == std::set<std::int32_t>{0, 660, 661, 662});
}

TEST_CASE("a creature speaks as it casts, and a silenced one only as it breathes") {
    CHECK(CreatureVoices::cast_group(0x28, false) == CreatureVoices::Casts);
    CHECK(CreatureVoices::cast_group({}, false) == CreatureVoices::Casts);
    CHECK_FALSE(CreatureVoices::cast_group(0x28, true));
    CHECK(CreatureVoices::cast_group(0x5E, true) == CreatureVoices::Breathes);
    CHECK(CreatureVoices::cast_group(0xA1, true) == CreatureVoices::BreathesOtherwise);
}

TEST_CASE("some body types shout with every attack") {
    CHECK(rules::is_shout_certain(0x10, 2));
    CHECK(rules::is_shout_certain(0x3E, 0x15));
    CHECK_FALSE(rules::is_shout_certain(0, 0));
    CHECK(rules::is_shout_certain(0x53, 0xB));
    CHECK_FALSE(rules::is_shout_certain(0x53, 0xF));
}

TEST_CASE("a creature is heard when it is hurt and dies, and only with the sounds of the monsters") {
    for (const bool with_voices : {false, true}) {
        const auto sets = one_set();
        Field field;
        if (with_voices) {
            field.simulation->set_voices(CreatureVoices(sets));
        }
        field.send_player_away();
        field.add(start, first, monster, {.sounds = 1});
        auto& actor = field.actor(first);
        const auto after_damage = [&](std::int32_t damage) {
            actor.be_hurt(damage, false);
            field.live(frame);
            return heard_from(field, first);
        };
        using Heard = std::set<std::int32_t>;
        CHECK(after_damage(1) == (with_voices ? Heard{102} : Heard{}));
        CHECK(after_damage(1).empty());
        CHECK(after_damage(100000) == (with_voices ? Heard{103} : Heard{}));
    }
}

TEST_CASE("a creature calls out and shouts in a fight, and the player cries out") {
    const auto sets = one_set();
    Field field;
    field.simulation->set_voices(CreatureVoices(sets));
    field.add(start + formats::Vec3{0.0F, 0.0F, 1200.0F}, first, monster, {.body_type = 0x10, .sounds = 1});
    field.actor(first).life.notice();
    std::set<std::int32_t> creature_case;
    std::set<std::int32_t> player_case;
    for (int i = 0; i < 20; ++i) {
        field.live(1.0F);
        for (const auto& sound : field.simulation->take_sounds()) {
            (sound.creature == first ? creature_case : player_case).insert(sound.number);
        }
    }
    CHECK(creature_case.contains(100 + CreatureVoices::Calls));
    CHECK(creature_case.contains(100 + CreatureVoices::Attacks));
    CHECK_FALSE(creature_case.contains(100 + CreatureVoices::Dies));
    CHECK_FALSE(player_case.empty());
}

TEST_CASE("a player coughs when it is ill, and is heard drowning") {
    const auto sets = one_set();
    Field field(false, [](const formats::Vec3&) { return true; });
    field.simulation->set_voices(CreatureVoices(sets));
    field.character.status_effects.conditions.at(static_cast<std::size_t>(data::Condition::Ill)) = 1000.0F;
    field.live(frame);
    const auto coughs = heard_from(field, me);
    REQUIRE(coughs.size() == 1);
    CHECK((coughs.contains(662) || coughs.contains(667)));

    field.character.status_effects = {};
    field.character.under_water_for = 1000.0F;
    field.live(5.0F);
    CHECK(heard_from(field, me).contains(681));
}

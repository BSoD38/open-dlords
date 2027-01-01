#include "field.h"

#include "engine/level/creatures.h"
#include "engine/simulation/animation_sounds.h"
#include "engine/simulation/creature_animation.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <set>
#include <vector>

using namespace odl;
using data::AnimationSoundTable;
using simulation::AnimationSounds;
using simulation::Performer;

namespace {

constexpr std::size_t giant = 1;
constexpr double step = 1.0 / 60.0;

// A giant whose steps, at half a second and at a second of an animation of two seconds, sound and raise dust.
struct March {
    AnimationSoundTable table;
    model::AnimationSet animations;
    model::Playback playback;
    std::minstd_rand random{1};

    March() {
        table.body_types.resize(2);
        table.body_types[giant].without_terrain[0] = {{100, 15, 1}, {101, 30, 2}, {102, 999, 0}};
        animations.animations[1].duration = 2.0F;
    }

    struct Heard {
        int sound = 0;
        double at = 0;
    };
    std::vector<Heard> heard(double until) {
        AnimationSounds sounds(table, false);
        std::vector<Heard> heard;
        for (double now = step; now < until; now += step) {
            playback.update(now);
            for (const auto& cue :
                 sounds.due({7, giant, playback, animations}, now, static_cast<float>(step), random)) {
                heard.push_back({cue.sound, now});
            }
        }
        return heard;
    }
    void play(std::uint32_t loops = 0, float speed = 1.0F) {
        REQUIRE(playback.play(animations, 1, 0.0, loops, 0.0F, speed));
        playback.layers.back().sound_track = 0;
    }
};

void check_heard(const std::vector<March::Heard>& heard, const std::vector<March::Heard>& expected) {
    REQUIRE(heard.size() == expected.size());
    for (std::size_t i = 0; i < heard.size(); ++i) {
        CAPTURE(i);
        CHECK(heard[i].sound == expected[i].sound);
        CHECK(heard[i].at >= expected[i].at - 1e-6);
        CHECK(heard[i].at < expected[i].at + 2.0 * step);
    }
}

} // namespace

TEST_CASE("a cue of an animation plays when its frame is reached, on every turn of a loop and at the playback rate") {
    March march;
    SUBCASE("looping") {
        march.play();
        check_heard(march.heard(4.2), {{100, 0.5}, {101, 1.0}, {100, 2.5}, {101, 3.0}});
    }
    SUBCASE("twice as fast") {
        march.play(0, 2.0F);
        check_heard(march.heard(2.1), {{100, 0.25}, {101, 0.5}, {100, 1.25}, {101, 1.5}});
    }
    SUBCASE("once, also while it is eased out after its end") {
        march.play(1);
        march.playback.layers.back().ends = 10.0;
        check_heard(march.heard(5.0), {{100, 0.5}, {101, 1.0}});
    }
    SUBCASE("not for an animation without a track") {
        march.play();
        march.playback.layers.back().sound_track.reset();
        CHECK(march.heard(4.2).empty());
    }
}

TEST_CASE("a creature leaves out a cue that it played in the last 0.2 seconds") {
    March march;
    auto& track = march.table.body_types[giant].without_terrain[0];
    track = {{100, 15, 1}, {100, 18, 1}, {100, 25, 1}};
    march.play();
    check_heard(march.heard(2.1), {{100, 0.5}, {100, 25.0 / 30.0}});

    AnimationSounds sounds(march.table, false);
    const auto due = [&](std::uint32_t number, double now) {
        return sounds.due({number, giant, march.playback, march.animations}, now, 0.05F, march.random).size();
    };
    CHECK(due(7, 0.51) == 1);
    CHECK(due(7, 0.61) == 0);
    CHECK(due(8, 0.61) == 1);
}

TEST_CASE("the footsteps of the player character's kind have two takes") {
    March march;
    const auto sounds_for = [&](std::uint16_t sound) {
        march.table.body_types[giant].without_terrain[0] = {{sound, 15, 1}};
        march.playback.stop();
        march.play();
        std::set<int> heard;
        for (const auto& each : march.heard(60.0)) {
            heard.insert(each.sound);
        }
        return heard;
    };
    for (const auto sound : std::to_array<std::uint16_t>({370, 391, 608, 613})) {
        CAPTURE(sound);
        CHECK(sounds_for(sound) == std::set<int>{sound, sound + 2});
    }
    for (const auto sound : std::to_array<std::uint16_t>({369, 392, 607, 614})) {
        CAPTURE(sound);
        CHECK(sounds_for(sound) == std::set<int>{sound});
    }
}

TEST_CASE("which track an action plays is for some only the player's or an ogre's") {
    using simulation::sound_track_of;
    const Performer wolf{41};
    const Performer player{30, false, simulation::creature_stance::at_ease, true};
    const Performer ogre{152};
    const Performer cacodemon{72};
    CHECK(sound_track_of(level::creature_action::walk, wolf) == 0);
    CHECK(sound_track_of(level::creature_action::land_hard, player) == 5);
    CHECK_FALSE(sound_track_of(level::creature_action::stand, player));
    CHECK(sound_track_of(level::creature_action::stand, ogre) == 6);
    CHECK(sound_track_of(level::creature_action::guard_back, player) == 10);
    CHECK_FALSE(sound_track_of(level::creature_action::guard_back, ogre));
    CHECK(sound_track_of(level::creature_action::get_up, cacodemon) == 10);
    CHECK_FALSE(sound_track_of(level::creature_action::get_up, wolf));
    CHECK_FALSE(sound_track_of(level::creature_action::strike, player));
}

TEST_CASE("the steps of the player and of a creature sound at their feet and raise dust, but for those held rigid") {
    Field field;
    for (const std::size_t action : {level::creature_action::walk, level::creature_action::run}) {
        field.actions.actions[action].plays = {{data::ActionTable::PlaybackMode::Loop, 1, 1, std::nullopt, 0, 0}};
    }
    AnimationSoundTable table;
    table.body_types.resize(31);
    for (const std::size_t body_type : {std::size_t{1}, std::size_t{30}}) {
        for (const std::size_t track : {0U, 1U}) {
            table.body_types[body_type].on_terrain[track] = {{static_cast<std::uint16_t>(100 + body_type), 9, 1}};
        }
    }
    model::AnimationSet animations;
    for (const auto number : std::to_array<std::uint8_t>({0, 1})) {
        animations.animations[number].duration = 0.5F;
    }
    field.add(start + formats::Vec3{0.0F, 0.0F, 12000.0F}, first);
    field.actor(first).start(animations, 0.0F, field.now);
    field.simulation->player()->start(animations, field.now);
    simulation::Steering steering;
    steering.forward = true;
    field.simulation->set_steering(steering);

    struct Steps {
        int of_the_player = 0;
        int of_the_creature = 0;
        int puffs = 0;
    };
    const auto steps_in = [&](float seconds) {
        Steps steps;
        for (float left = seconds; left > 0.0F; left -= frame) {
            field.live(frame);
            for (const auto& sound : field.simulation->take_sounds()) {
                REQUIRE(sound.creature);
                const bool is_player = *sound.creature == me;
                ++(is_player ? steps.of_the_player : steps.of_the_creature);
                CHECK(sound.number == (is_player ? 130 : 101));
                CHECK(sound.from == (is_player ? field.simulation->player()->movement.feet()
                                               : field.actor(first).creature.position));
            }
            steps.puffs += static_cast<int>(field.simulation->dust().size());
        }
        return steps;
    };
    const auto silent = steps_in(2.0F);
    CHECK(silent.of_the_player + silent.of_the_creature + silent.puffs == 0);

    field.simulation->set_animation_sounds(table, true);
    const auto steps = steps_in(1.0F);
    CHECK(steps.of_the_player >= 1);
    CHECK(steps.of_the_creature >= 1);
    CHECK(steps.puffs == steps.of_the_player + steps.of_the_creature);

    field.character.status_effects.conditions[static_cast<std::size_t>(data::Condition::Frozen)] = 100.0F;
    CHECK(steps_in(1.0F).of_the_player == 0);
}

TEST_CASE("the goblin mage walks in silence, and with the steps of a goblin once the fix is on") {
    constexpr std::size_t goblin_mage = 155;
    constexpr std::size_t goblin = 20;
    constexpr std::uint16_t step = 84;
    Field field;
    for (const std::size_t action : {level::creature_action::walk, level::creature_action::run}) {
        field.actions.actions[action].plays = {{data::ActionTable::PlaybackMode::Loop, 1, 1, std::nullopt, 0, 0}};
    }
    AnimationSoundTable table;
    table.body_types.resize(goblin_mage + 1);
    for (const std::size_t track : {0U, 1U}) {
        table.body_types[goblin].without_terrain[track] = {{step, 9, 0}};
    }
    field.simulation->set_animation_sounds(table, false);
    model::AnimationSet animations;
    for (const auto number : std::to_array<std::uint8_t>({0, 1})) {
        animations.animations[number].duration = 0.5F;
    }
    field.add(start + formats::Vec3{0.0F, 0.0F, 12000.0F}, first, monster, {.body_type = goblin_mage});
    field.actor(first).start(animations, 0.0F, field.now);

    field.live(2.0F);
    CHECK(field.simulation->take_sounds().empty());

    field.simulation->set_goblin_mage_footsteps(true);
    field.live(1.0F);
    const auto heard = field.simulation->take_sounds();
    REQUIRE(!heard.empty());
    CHECK(heard.front().number == step);
    CHECK(heard.front().creature == first);
}

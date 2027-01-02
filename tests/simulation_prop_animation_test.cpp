#include "engine/model/animation.h"
#include "engine/model/playback.h"
#include "engine/simulation/prop_animation.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <initializer_list>
#include <optional>

using namespace odl;
using simulation::PropAction;
using simulation::PropPlay;
using model::Playback;

namespace {

// A set with an animation of `seconds` for each of the numbers.
model::AnimationSet set_of(std::initializer_list<std::uint8_t> numbers, float seconds = 2.0F) {
    model::AnimationSet set;
    for (const auto number : numbers) {
        set.animations[number].duration = seconds;
    }
    return set;
}

constexpr std::uint16_t chest = 32;

} // namespace

TEST_CASE("play_of gives the animation of each action of a prop and the one that loops after it") {
    CHECK(simulation::play_of(PropAction::StayOff, chest) == PropPlay{100, std::nullopt, 0.0F, true});
    CHECK(simulation::play_of(PropAction::TurnOn, chest) == PropPlay{101, 102, 0.0F, true});
    CHECK(simulation::play_of(PropAction::StayOn, chest) == PropPlay{102, std::nullopt, 0.0F, true});
    CHECK(simulation::play_of(PropAction::TurnOff, chest) == PropPlay{103, 100, 0.0F, true});
    CHECK(simulation::play_of(PropAction::TalkShort, chest) == PropPlay{90, 102, 0.25F, true});
    CHECK(simulation::play_of(PropAction::TalkLong, chest) == PropPlay{91, 102, 0.25F, true});
    CHECK(simulation::play_of(PropAction::TalkVeryLong, chest) == PropPlay{92, 102, 0.25F, true});
    CHECK(simulation::play_of(PropAction::Twitch, chest) == PropPlay{93, 102, 0.25F, true});

    SUBCASE("the actions are the numbers that the game asks for them with") {
        CHECK(static_cast<int>(PropAction::StayOff) == 18);
        CHECK(static_cast<int>(PropAction::TurnOn) == 19);
        CHECK(static_cast<int>(PropAction::StayOn) == 20);
        CHECK(static_cast<int>(PropAction::TurnOff) == 21);
        CHECK(static_cast<int>(PropAction::TalkShort) == 22);
        CHECK(static_cast<int>(PropAction::Twitch) == 25);
    }
    SUBCASE("four kinds of talking heads are eased from what they play, which is not stopped") {
        for (const auto kind : std::initializer_list<std::uint16_t>{502, 503}) {
            CAPTURE(kind);
            CHECK(simulation::play_of(PropAction::StayOn, kind) == PropPlay{102, std::nullopt, 1.0F, false});
            CHECK(simulation::play_of(PropAction::TalkLong, kind) == PropPlay{91, 102, 1.0F, false});
        }
        for (const auto kind : std::initializer_list<std::uint16_t>{122, 460}) {
            CAPTURE(kind);
            CHECK(simulation::play_of(PropAction::StayOff, kind) == PropPlay{100, std::nullopt, 0.5F, false});
            CHECK(simulation::play_of(PropAction::TalkShort, kind) == PropPlay{90, 102, 0.5F, false});
        }
        for (const auto kind : std::initializer_list<std::uint16_t>{121, 123, 459, 461, 501, 504}) {
            CAPTURE(kind);
            CHECK(simulation::play_of(PropAction::StayOn, kind) == PropPlay{102, std::nullopt, 0.0F, true});
        }
    }
}

TEST_CASE("act has a prop play the animation of an action") {
    using Layer = Playback::Layer;
    using Role = Playback::Role;
    const auto set = set_of({100, 101, 102, 103});
    Playback playback;

    SUBCASE("once, with the one that loops after it queued for its end") {
        simulation::act(playback, set, PropAction::TurnOn, chest, 5.0);
        CHECK(playback == Playback{{Layer{Role::Base, 101, 5.0, 7.0, 1}, Layer{Role::Next, 102, 7.0}}});

        simulation::act(playback, set, PropAction::TurnOff, chest, 9.0);
        CHECK(playback == Playback{{Layer{Role::Base, 103, 9.0, 11.0, 1}, Layer{Role::Next, 100, 11.0}}});
    }
    SUBCASE("or looping") {
        simulation::act(playback, set, PropAction::StayOn, chest, 3.0);
        CHECK(playback == Playback{{Layer{Role::Base, 102, 3.0}}});
        simulation::act(playback, set, PropAction::StayOff, chest, 4.0);
        CHECK(playback == Playback{{Layer{Role::Base, 100, 4.0}}});
    }
    SUBCASE("in place of what it played and of what was queued") {
        simulation::act(playback, set, PropAction::TurnOn, chest, 5.0);
        simulation::act(playback, set, PropAction::StayOff, chest, 5.5);
        CHECK(playback == Playback{{Layer{Role::Base, 100, 5.5}}});
    }
    SUBCASE("a model without the animation of the action plays nothing afterwards") {
        const auto without_way_there = set_of({100, 102});
        REQUIRE(playback.play(without_way_there, 100, 0.0));
        simulation::act(playback, without_way_there, PropAction::TurnOn, chest, 5.0);
        CHECK(playback == Playback{});

        const auto without_followers = set_of({100, 101});
        simulation::act(playback, without_followers, PropAction::TurnOn, chest, 5.0);
        CHECK(playback == Playback{{Layer{Role::Base, 101, 5.0, 7.0, 1}}});
    }
    SUBCASE("but a talking head goes on with what it played") {
        constexpr std::uint16_t head = 460;
        const auto head_animations = set_of({90, 100, 102});
        REQUIRE(playback.play(head_animations, 100, 0.0));

        // What is queued after an animation that loops without end never starts.
        simulation::act(playback, head_animations, PropAction::TurnOn, head, 5.0);
        CHECK(playback == Playback{{Layer{Role::Base, 100, 0.0}, Layer{Role::Next, 102, Playback::never}}});

        // Eased from one to the next over half a second, as from every animation to that of an action.
        simulation::act(playback, head_animations, PropAction::StayOn, head, 6.0);
        REQUIRE(playback.layers.size() == 2);
        CHECK(playback.find(Role::Leaving)->number == 100);
        CHECK(playback.find(Role::Leaving)->ends == 6.5);
        CHECK(playback.find(Role::Base)->number == 102);
        CHECK(playback.find(Role::Base)->weight_at(6.25) == doctest::Approx(0.5F));

        simulation::act(playback, head_animations, PropAction::TalkShort, head, 8.0);
        CHECK(playback.find(Role::Base)->number == 90);
        CHECK(playback.find(Role::Base)->ends == 10.0);
        // The `Next` layer does not blend in.
        CHECK(*playback.find(Role::Next) == Layer{Role::Next, 102, 10.0});
        const auto before = playback;
        simulation::act(playback, head_animations, PropAction::TalkLong, head, 8.25);
        CHECK(playback == before);
    }
}

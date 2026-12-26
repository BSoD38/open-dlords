#include "engine/level/prop_animation.h"
#include "engine/model/animation.h"
#include "engine/model/playback.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <initializer_list>
#include <optional>

using namespace odl;
using level::PropAction;
using level::PropPlay;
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
    CHECK(level::play_of(PropAction::StayOff, chest) == PropPlay{100, std::nullopt, 0.0F, true});
    CHECK(level::play_of(PropAction::TurnOn, chest) == PropPlay{101, 102, 0.0F, true});
    CHECK(level::play_of(PropAction::StayOn, chest) == PropPlay{102, std::nullopt, 0.0F, true});
    CHECK(level::play_of(PropAction::TurnOff, chest) == PropPlay{103, 100, 0.0F, true});
    CHECK(level::play_of(PropAction::TalkShort, chest) == PropPlay{90, 102, 0.25F, true});
    CHECK(level::play_of(PropAction::TalkLong, chest) == PropPlay{91, 102, 0.25F, true});
    CHECK(level::play_of(PropAction::TalkVeryLong, chest) == PropPlay{92, 102, 0.25F, true});
    CHECK(level::play_of(PropAction::Twitch, chest) == PropPlay{93, 102, 0.25F, true});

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
            CHECK(level::play_of(PropAction::StayOn, kind) == PropPlay{102, std::nullopt, 1.0F, false});
            CHECK(level::play_of(PropAction::TalkLong, kind) == PropPlay{91, 102, 1.0F, false});
        }
        for (const auto kind : std::initializer_list<std::uint16_t>{122, 460}) {
            CAPTURE(kind);
            CHECK(level::play_of(PropAction::StayOff, kind) == PropPlay{100, std::nullopt, 0.5F, false});
            CHECK(level::play_of(PropAction::TalkShort, kind) == PropPlay{90, 102, 0.5F, false});
        }
        for (const auto kind : std::initializer_list<std::uint16_t>{121, 123, 459, 461, 501, 504}) {
            CAPTURE(kind);
            CHECK(level::play_of(PropAction::StayOn, kind) == PropPlay{102, std::nullopt, 0.0F, true});
        }
    }
}

TEST_CASE("act has a prop play the animation of an action") {
    const auto set = set_of({100, 101, 102, 103});
    Playback playback;

    SUBCASE("once, with the one that loops after it queued for its end") {
        level::act(playback, set, PropAction::TurnOn, chest, 5.0);
        CHECK(playback == Playback{Playback::Playing{101, 5.0, 1}, Playback::Queued{102, 7.0}});
        CHECK(playback.at(7.0) == Playback{Playback::Playing{102, 7.0, 0}, std::nullopt});

        level::act(playback, set, PropAction::TurnOff, chest, 9.0);
        CHECK(playback == Playback{Playback::Playing{103, 9.0, 1}, Playback::Queued{100, 11.0}});
    }
    SUBCASE("or looping") {
        level::act(playback, set, PropAction::StayOn, chest, 3.0);
        CHECK(playback == Playback{Playback::Playing{102, 3.0, 0}, std::nullopt});
        level::act(playback, set, PropAction::StayOff, chest, 4.0);
        CHECK(playback == Playback{Playback::Playing{100, 4.0, 0}, std::nullopt});
    }
    SUBCASE("in place of what it played and of what was queued") {
        level::act(playback, set, PropAction::TurnOn, chest, 5.0);
        level::act(playback, set, PropAction::StayOff, chest, 5.5);
        CHECK(playback == Playback{Playback::Playing{100, 5.5, 0}, std::nullopt});
    }
    SUBCASE("a model without the animation of the action plays nothing afterwards") {
        const auto without_a_way_there = set_of({100, 102});
        REQUIRE(playback.play(without_a_way_there, 100, 0.0));
        level::act(playback, without_a_way_there, PropAction::TurnOn, chest, 5.0);
        CHECK(playback == Playback{});

        const auto without_what_follows = set_of({100, 101});
        level::act(playback, without_what_follows, PropAction::TurnOn, chest, 5.0);
        CHECK(playback == Playback{Playback::Playing{101, 5.0, 1}, std::nullopt});
    }
    SUBCASE("but a talking head goes on with what it played") {
        constexpr std::uint16_t head = 460;
        const auto of_a_head = set_of({90, 100, 102});
        REQUIRE(playback.play(of_a_head, 100, 0.0));

        // What is queued after an animation that loops without end never starts.
        level::act(playback, of_a_head, PropAction::TurnOn, head, 5.0);
        REQUIRE(playback.playing == Playback::Playing{100, 0.0, 0});
        REQUIRE(playback.queued);
        CHECK(playback.queued->number == 102);
        CHECK(playback.at(1e9).playing == Playback::Playing{100, 0.0, 0});

        level::act(playback, of_a_head, PropAction::StayOn, head, 6.0);
        CHECK(playback == Playback{Playback::Playing{102, 6.0, 0}, std::nullopt});
        level::act(playback, of_a_head, PropAction::TalkShort, head, 8.0);
        CHECK(playback == Playback{Playback::Playing{90, 8.0, 1}, Playback::Queued{102, 10.0}});
        level::act(playback, of_a_head, PropAction::TalkLong, head, 8.5);
        CHECK(playback == Playback{Playback::Playing{90, 8.0, 1}, Playback::Queued{102, 10.0}});
    }
}

#include <doctest/doctest.h>

#include "engine/rules/quest_log.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using odl::data::Character;
using Quests = std::vector<std::uint8_t>;

Character with_all_at(std::int8_t value) {
    Character character;
    character.quests.fill(value);
    return character;
}

} // namespace

TEST_CASE("the quest log lists the quests under way below 120 but for ten, and a few that are done") {
    for (const bool steam : {false, true}) {
        CAPTURE(steam);
        const auto listed = [&](const Character& character, bool hides_quest_68 = false) {
            return odl::rules::listed_quests(character, hides_quest_68, steam);
        };
        CHECK(listed({}).empty());

        Quests under_way;
        for (std::uint8_t quest = 1; quest < 120; ++quest) {
            under_way.push_back(quest);
        }
        for (const std::uint8_t left_out : Quests{2, 6, 9, 11, 12, 13, 22, 39, 57, 60, 68}) {
            std::erase(under_way, left_out);
        }
        CHECK(listed(with_all_at(1)) == under_way);

        CHECK(listed(with_all_at(2)) == (steam ? Quests{16, 68, 77, 78, 80, 81} : Quests{16, 68, 77, 78, 80}));
        CHECK(listed(with_all_at(2), true) == (steam ? Quests{16, 77, 78, 80, 81} : Quests{16, 77, 78, 80}));
        CHECK(listed(with_all_at(3)) == (steam ? Quests{81} : Quests{}));
        CHECK(listed(with_all_at(4)).empty());
        CHECK(listed(with_all_at(-1)).empty());
    }
}

TEST_CASE("opening the quest log ends quests 4, 71 and 73 when they are under way and their goal is reached") {
    struct Case {
        std::size_t quest;
        void (*reach_the_goal)(Character&);
        void (*fall_short)(Character&);
    };
    const std::array cases{
        Case{4, [](Character& c) { c.quests[66] = 1; }, [](Character& c) { c.quests[66] = -1; }},
        Case{71, [](Character& c) { c.quests[67] = 2; }, [](Character& c) { c.quests[67] = 1; }},
        Case{73, [](Character& c) { c.dialogue_states[43].flags = 0b100; },
             [](Character& c) {
                 c.dialogue_states[43].flags = 0b011;
                 c.dialogue_states[42].flags = 0b100;
             }},
    };
    const auto settled = [](Character character) {
        odl::rules::settle_quests_of_the_log(character);
        return character.quests;
    };
    for (const auto& [quest, reach_the_goal, fall_short] : cases) {
        CAPTURE(quest);
        Character character;
        reach_the_goal(character);
        // Not begun, done, and lost.
        for (const std::int8_t value : std::array<std::int8_t, 3>{0, 2, 3}) {
            character.quests[quest] = value;
            CHECK(settled(character) == character.quests);
        }
        character.quests[quest] = 1;
        auto expected = character.quests;
        expected[quest] = 2;
        CHECK(settled(character) == expected);

        character.quests[quest] = 1;
        fall_short(character);
        CHECK(settled(character) == character.quests);
    }
}

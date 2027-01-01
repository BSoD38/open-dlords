#include "engine/rules/quest_log.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace odl::rules {

namespace {

constexpr std::uint8_t first_unlisted = 120;
constexpr std::array<std::uint8_t, 10> never_listed{2, 6, 9, 11, 12, 13, 22, 39, 57, 60};

constexpr std::int8_t under_way = 1;
constexpr std::int8_t done = 2;

bool is_listed(std::uint8_t quest, std::int8_t value, bool hides_quest_68, bool steam_version) {
    switch (quest) {
    case 16:
    case 77:
    case 78:
    case 80: return value == under_way || value == done;
    case 68: return value == done && !hides_quest_68;
    case 81: return value == under_way || (steam_version && (value == done || value == 3));
    default: return value == under_way && std::ranges::find(never_listed, quest) == never_listed.end();
    }
}

} // namespace

std::vector<std::uint8_t> listed_quests(const data::Character& character, bool hides_quest_68, bool steam_version) {
    std::vector<std::uint8_t> listed;
    for (std::uint8_t quest = 1; quest < first_unlisted; ++quest) {
        if (is_listed(quest, character.quests[quest], hides_quest_68, steam_version)) {
            listed.push_back(quest);
        }
    }
    return listed;
}

void settle_quests_of_the_log(data::Character& character) {
    constexpr std::int32_t npc_of_quest_73 = 43;
    constexpr std::uint32_t goal_of_quest_73 = 1U << 2U;
    auto& quests = character.quests;
    const auto settle = [&](std::size_t quest, bool goal_is_reached) {
        if (quests[quest] == under_way && goal_is_reached) {
            quests[quest] = done;
        }
    };
    const auto history = character.dialogue_states.find(npc_of_quest_73);
    settle(4, quests[66] >= under_way);
    settle(71, quests[67] >= done);
    settle(73, history != character.dialogue_states.end() && (history->second.flags & goal_of_quest_73) != 0);
}

} // namespace odl::rules

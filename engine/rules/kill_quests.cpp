#include "engine/rules/kill_quests.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace odl::rules {

namespace {

// Up to three quests, the rest 0.
using Quests = std::array<std::uint8_t, 3>;

struct Row {
    std::uint16_t monster = 0;
    // 0 for none.
    std::uint8_t flag = 0;
    Quests quests{};
    // Empty where they are the same in both versions.
    Quests in_steam{};
};

constexpr std::array rows{
    Row{647, 70, {24}},
    Row{648, 71, {25}, {32, 85}},
    Row{649, 72, {26}},
    Row{650, 73, {27}},
    Row{651, 74, {29}},
    Row{652, 75, {30}},
    Row{653, 76, {31}},
    Row{654, 77, {32}, {88}},
    Row{655, 79, {35}},
    Row{656, 80, {36}, {36, 89}},
    Row{657, 81, {37}},
    Row{658, 82, {41}},
    Row{659, 4, {42}},
    Row{660, 84, {43}},
    Row{661, 85, {44}},
    Row{662, 86, {47}},
    Row{663, 87, {48}, {48, 84}},
    Row{664, 88, {49}},
    Row{665, 89, {50}},
    Row{666, 90, {51}},
    Row{667, 91, {52}},
    Row{668, 92, {53}, {53, 90}},
    Row{669, 93, {54}},
    Row{670, 94, {55}},
    Row{671, 95, {56}},
    Row{672, 96, {62}},
    Row{673, 97, {63}, {63, 86, 87}},
    Row{674, 98, {64}, {64, 91}},
    Row{746, 0, {77}},
    Row{752, 194, {78}},
    Row{797, 0, {80}},
    Row{807, 0, {81}},
};

} // namespace

KillQuests kill_quests_of(std::uint16_t monster, bool steam_version) {
    const auto row = std::ranges::find(rows, monster, &Row::monster);
    if (row == rows.end()) {
        return {};
    }
    const auto& quests = steam_version && row->in_steam.front() != 0 ? row->in_steam : row->quests;
    const auto count = static_cast<std::size_t>(std::ranges::find(quests, 0) - quests.begin());
    return {std::span(quests).first(count), row->flag != 0 ? std::optional<std::int32_t>(row->flag) : std::nullopt};
}

} // namespace odl::rules

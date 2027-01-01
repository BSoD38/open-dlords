#pragma once

#include "engine/data/character.h"

#include <cstdint>
#include <vector>

// What the quest log lists and what opening it does (docs/systems/ui-quests.md).
namespace odl::rules {

// The numbers of the quests in the log, in its order (1.5C `004e7ed0`, Steam `00502620`). `hides_quest_68` is state
// flag 3 of segment 0.
std::vector<std::uint8_t> listed_quests(const data::Character& character, bool hides_quest_68, bool steam_version);

// Call it when the player opens the log: it ends three quests whose goal is reached, which nothing else in the game
// does (1.5C `004e8100`, Steam `00502770`). Steam makes its list before, and the Collector's Edition after.
void settle_quests_of_the_log(data::Character& character);

} // namespace odl::rules

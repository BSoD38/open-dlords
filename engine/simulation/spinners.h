#pragma once

#include "engine/data/scene_rules.h"
#include "engine/data/segment_state.h"

#include <random>

namespace odl::simulation {

// A spinner as it is when its prop is made: shut, at the heading of the prop (1.5C `0045f490`, Steam `0046e6b0`).
data::LevelState::Spinner new_spinner(const data::Spinner& row, float heading, std::minstd_rand& random);
// Advances a spinner whose flag is set by `seconds` (1.5C `0045f560`, Steam `0046e790`). True when it opens, which is
// when it launches its effects.
bool spin(data::LevelState::Spinner& spinner, const data::Spinner& row, float seconds, std::minstd_rand& random);

} // namespace odl::simulation

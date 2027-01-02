#pragma once

#include "engine/data/character.h"
#include "engine/data/scene_rules.h"
#include "engine/formats/scene_tables.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>

// Which name the Collector's Edition shows for a prop that the use key would take (1.5C `00439b60`):
// docs/systems/ui/hud.md#the-name-of-what-is-ahead.
namespace odl::rules {

// The string of D6STRING.DAT for a passage of `segment`, by the flags of that segment (1.5C `00439980`). 0 for a prop
// that has the name of its kind, and nothing for a passage that has no name now.
std::optional<std::uint16_t> string_of_a_prop(const data::SceneRules& rules, std::size_t segment,
                                              formats::SceneObjectId prop,
                                              const std::function<std::int32_t(std::int32_t flag)>& flag_of);

// Whether the player sees what the prop is from `distance` away along the ground. A loose book or brick takes the
// skill Scout.
bool makes_out_a_prop(const data::Character& character, bool steam_version, std::size_t kind, float distance,
                      std::size_t segment);
// The same for the tooltip of Steam (steam `00446520`), which names one near the player without the skill too.
bool makes_out_a_prop_in_the_tooltip(const data::Character& character, std::size_t kind, float distance);

} // namespace odl::rules

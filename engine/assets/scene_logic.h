#pragma once

#include "engine/assets/install.h"
#include "engine/assets/tables.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/event_scripts.h"
#include "engine/level/character_script.h"
#include "engine/level/creatures.h"
#include "engine/level/scene_events.h"

#include <cstddef>
#include <optional>

namespace odl::assets {

// The scene logic of a segment, and the scripts that its events run.
struct SceneLogic {
    level::SceneTables tables;
    formats::EventScripts scripts;
};
// Nothing when a file of it cannot be read.
std::optional<SceneLogic> scene_logic(const Install& install, std::size_t segment);

// The script of a creature that acts. Nothing when it has none, or none that can be read.
std::optional<level::CharacterScript> character_script(const Install& install, const Tables& tables,
                                                       const level::Creature& creature,
                                                       const formats::MonsterRecord& kind);

} // namespace odl::assets

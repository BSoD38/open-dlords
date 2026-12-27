#pragma once

#include "engine/assets/install.h"
#include "engine/assets/tables.h"
#include "engine/data/segment_table.h"
#include "engine/formats/image.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_navigation.h"
#include "engine/level/creatures.h"
#include "engine/level/doors.h"
#include "engine/level/items.h"
#include "engine/level/level_mesh.h"
#include "engine/level/lighting.h"
#include "engine/level/props.h"
#include "engine/level/water.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace odl::assets {

// Which level it is of which segment. The levels of a segment count from 1.
struct LevelPlace {
    std::size_t segment = 0;
    std::size_t number = 0;

    bool operator==(const LevelPlace&) const = default;
};

struct Level {
    std::string name;
    formats::LevelBsp bsp;
    level::LevelMesh mesh;
    bool has_lightmaps = false;
    // The mip levels of each texture of the mesh.
    std::vector<std::vector<formats::Image>> textures;
    formats::LevelNavigation navigation;
    std::vector<level::PointLight> lights;
    std::vector<level::Door> doors;
    // Of a level with water, when the game has the textures.
    std::optional<level::WaterTextures> water;
    // None of these in a library without tables.
    level::PlacedProps props;
    level::PlacedCreatures creatures;
    level::PlacedItems items;

    // Nothing for a level that no segment has.
    std::optional<LevelPlace> place;
    // Where its origin is in the world, in world units.
    double x = 0;
    double z = 0;
    // What the segment sets while the party is on the level.
    std::optional<data::SegmentSettings> settings;
};

// The levels of a game.
class LevelLibrary {
public:
    // Both have to outlive it. Without tables a level has its walls and doors and nothing else.
    explicit LevelLibrary(const Install& install, const Tables* tables = nullptr);

    // Of all the levels that the game has files for.
    const std::vector<std::string>& names() const { return names_; }
    // The index of the level of that name, written with or without .bsp and in any case.
    std::size_t find(std::string_view name) const;

    // A level as the segment has it: one level can be in several, with other objects in each.
    Level load(const LevelPlace& place) const;
    // By its name alone: as the segment has it that goes by the objects of the same name, or else
    // the first that has it, or none.
    Level load(std::size_t index) const;

private:
    std::optional<LevelPlace> place_of(const std::string& name) const;
    Level read(const std::string& name, const std::string& objects, std::optional<LevelPlace> place) const;

    const Install* install_;
    const Tables* tables_;
    std::vector<std::string> names_;
};

} // namespace odl::assets

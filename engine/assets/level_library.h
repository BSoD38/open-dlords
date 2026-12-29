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

// Identifies a level within a segment. The levels of a segment count from 1.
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
    // Set for a level with water, when the game has the textures.
    std::optional<level::WaterTextures> water;
    // Empty in a library without tables.
    level::PlacedProps props;
    level::PlacedCreatures creatures;
    level::PlacedItems items;

    // Empty for a level that belongs to no segment.
    std::optional<LevelPlace> place;
    // The level's origin in world units.
    double x = 0;
    double z = 0;
    // The segment's settings while the party is on the level.
    std::optional<data::SegmentSettings> settings;
};

// The levels of a game.
class LevelLibrary {
public:
    // `install` and `tables` must outlive the library. Without tables, levels have no props,
    // creatures or items.
    explicit LevelLibrary(const Install& install, const Tables* tables = nullptr);

    // The names of all levels that the game has files for.
    const std::vector<std::string>& names() const { return names_; }
    // The index of the level of that name, given with or without .bsp and in any case.
    std::size_t find(std::string_view name) const;

    // Loads a level as it is in that segment. A level can be in several segments, with different
    // objects in each.
    Level load(const LevelPlace& place) const;
    // Loads a level without a given segment: as in the segment whose object file has the level's
    // name, or else as in the first segment that has the level, or else with no segment.
    Level load(std::size_t index) const;

private:
    std::optional<LevelPlace> place_of(const std::string& name) const;
    Level read(const std::string& name, const std::string& objects, std::optional<LevelPlace> place) const;

    const Install* install_;
    const Tables* tables_;
    std::vector<std::string> names_;
};

} // namespace odl::assets

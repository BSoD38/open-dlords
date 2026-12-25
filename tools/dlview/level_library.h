#pragma once

#include "engine/data/body_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/segment_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/picture.h"
#include "engine/level/creatures.h"
#include "engine/level/doors.h"
#include "engine/level/items.h"
#include "engine/level/level_mesh.h"
#include "engine/level/lighting.h"
#include "engine/level/props.h"
#include "engine/level/water.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// One level of an install, ready to draw.
struct Level {
    struct Waypoint {
        glm::vec3 position;
        std::vector<std::size_t> links;
    };

    std::string name;
    odl::level::LevelMesh mesh;
    bool has_lightmaps = false;
    std::vector<std::vector<odl::formats::Picture>> textures;
    std::vector<Waypoint> waypoints;
    // Those of the level's object file; none in a library made without the game's models.
    odl::level::PlacedProps props;
    // Likewise its monsters and its items, none in a library made without the tables of both.
    odl::level::PlacedCreatures creatures;
    odl::level::PlacedItems items;
    std::vector<odl::level::PointLight> lights;
    // What hides a light from a prop.
    odl::formats::LevelBsp solids;
    std::vector<odl::level::Door> doors;
    // Of a level with water, when the install has the pictures.
    std::optional<odl::level::WaterPictures> water;
    // Where the first segment with the level has it.
    struct Home {
        std::size_t segment = 0;
        // Among the segment's levels, counted from 1.
        std::size_t number = 0;
        // Where the level's origin stands in the world, in world units.
        double x = 0;
        double z = 0;
    };
    // None in a library made without the segments.
    std::optional<Home> home;
    // What that segment sets while the party is on the level.
    std::optional<odl::data::SegmentSettings> settings;
    glm::vec3 centre{0.0F};
};

// The tables of the game that what stands in a level is made by.
struct LevelTables {
    // Its props. Without it the levels have none.
    const odl::data::ModelTable* models = nullptr;
    // Its monsters and its items. Without all three the levels have neither.
    const odl::data::BodyTable* bodies = nullptr;
    const odl::data::ItemTable* items = nullptr;
    const odl::data::ItemModelTable* item_models = nullptr;
    // What its monsters wear, and which of them are mirrored. Without it they are bare and as
    // their bodies are.
    const odl::data::AttachmentTable* attachments = nullptr;
    // The textures their bodies show by what they wear. Without it, or without what they wear,
    // they are bare.
    const odl::data::BodyTextureTable* body_textures = nullptr;
};

// The levels of an install, by the names of its .bsp files.
class LevelLibrary {
public:
    // `segments` tells which picture the water of a level mirrors and how its fog lies; without
    // it, and on a level of no segment that names one, the water mirrors the picture the game
    // starts with.
    explicit LevelLibrary(std::filesystem::path game_dir, LevelTables tables = {},
                          const odl::data::SegmentTable* segments = nullptr);

    const std::vector<std::string>& names() const { return names_; }
    // The index of the level of that name, written with or without .bsp and in any case.
    std::size_t find(std::string_view name) const;
    Level load(std::size_t index) const;
    // The game's table of prop kinds, if the library was made with the game's models.
    const std::optional<odl::formats::RecordTable>& prop_kinds() const { return prop_kinds_; }
    const odl::data::SegmentTable* segments() const { return segments_; }
    // Which release the install is of, by the name of its executable.
    bool steam_release() const { return steam_release_; }

private:
    std::optional<odl::level::WaterPictures> water_of(const std::string& level) const;

    std::filesystem::path game_dir_;
    LevelTables tables_;
    const odl::data::SegmentTable* segments_ = nullptr;
    std::optional<odl::formats::RecordTable> prop_kinds_;
    std::optional<odl::formats::RecordTable> monsters_;
    std::vector<std::string> names_;
    bool steam_release_ = false;
};

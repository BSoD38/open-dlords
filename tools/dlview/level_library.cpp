#include "level_library.h"

#include "game_files.h"

#include "engine/formats/io.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/level_navigation.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/level_textures.h"
#include "engine/formats/text.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace odl;

namespace {

using formats::same_ignoring_case;

// The environment map that the first segment with the level has its water reflect; empty where
// none names one.
std::string reflection_of(const data::SegmentTable* segments, const std::string& level) {
    if (segments != nullptr) {
        for (const auto& segment : segments->segments) {
            const bool holds_it = std::ranges::any_of(
                segment.levels,
                [&](const data::SegmentLevel& candidate) { return same_ignoring_case(candidate.name, level); });
            if (holds_it && segment.settings && !segment.settings->water_texture.empty()) {
                return segment.settings->water_texture;
            }
        }
    }
    return {};
}

// The first segment with the level that sets something while the party is on it.
std::optional<Level::Home> home_of(const data::SegmentTable* segments, const std::string& level) {
    if (segments != nullptr) {
        for (std::size_t number = 0; number < segments->segments.size(); ++number) {
            const auto& segment = segments->segments[number];
            for (std::size_t i = 0; i < segment.levels.size(); ++i) {
                const auto& candidate = segment.levels[i];
                if (same_ignoring_case(candidate.name, level) && (candidate.settings || segment.settings)) {
                    return Level::Home{number, i + 1, double{data::SegmentLevel::cell_size} * candidate.x,
                                       double{data::SegmentLevel::cell_size} * candidate.z};
                }
            }
        }
    }
    return std::nullopt;
}

} // namespace

LevelLibrary::LevelLibrary(fs::path game_dir, LevelTables tables, const data::SegmentTable* segments)
    : game_dir_(std::move(game_dir)), tables_(tables), segments_(segments),
      steam_release_(is_steam_release(game_dir_)) {
    if (const auto kinds = formats::find_file_ignoring_case(game_dir_, "D6PROP.DAT");
        tables_.models != nullptr && kinds) {
        prop_kinds_ = formats::RecordTable::parse(formats::read_file(*kinds), formats::PropRecord::size);
    }
    if (const auto monsters = formats::find_file_ignoring_case(game_dir_, "D6MONS.DAT");
        tables_.bodies != nullptr && monsters) {
        monsters_ = formats::RecordTable::parse(formats::read_file(*monsters), formats::MonsterRecord::size);
        if (const auto scripts = formats::find_file_ignoring_case(game_dir_, "NPCDATA.PAK")) {
            scripts_ = formats::NpcPak::parse(formats::read_file(*scripts));
        }
    }
    for (const auto& entry : fs::directory_iterator(game_dir_)) {
        if (entry.is_regular_file() && same_ignoring_case(formats::text_of(entry.path().extension()), ".bsp")) {
            names_.push_back(formats::text_of(entry.path().stem()));
        }
    }
    std::sort(names_.begin(), names_.end(),
              [](const std::string& a, const std::string& b) { return formats::lower(a) < formats::lower(b); });
}

std::size_t LevelLibrary::find(std::string_view name) const {
    auto wanted = formats::lower(name);
    if (wanted.ends_with(".bsp")) {
        wanted.resize(wanted.size() - 4);
    }
    const auto found = std::find_if(names_.begin(), names_.end(), [&wanted](const std::string& candidate) {
        return same_ignoring_case(candidate, wanted);
    });
    if (found == names_.end()) {
        throw std::runtime_error("no level named " + std::string(name) + " in " + formats::text_of(game_dir_));
    }
    return static_cast<std::size_t>(found - names_.begin());
}

Level LevelLibrary::load(std::size_t index) const {
    const auto& name = names_.at(index);
    const auto file = [&](const char* extension) { return formats::find_file_ignoring_case(game_dir_, name + extension); };
    const auto needed = [&](const char* extension) {
        const auto path = file(extension);
        if (!path) {
            throw std::runtime_error("no " + name + extension + " in " + formats::text_of(game_dir_));
        }
        return formats::read_file(*path);
    };

    Level level;
    level.name = name;
    auto bsp = formats::LevelBsp::parse(needed(".bsp"));
    const auto textures = formats::LevelTextures::parse(needed(".twd")).textures;
    std::vector<std::uint32_t> sizes;
    for (const auto& texture : textures) {
        sizes.push_back(texture.size);
    }
    // The game loads a level without lightmaps when either of their files is missing.
    if (const auto faces = file(".lf"), samples = file(".ls"); faces && samples) {
        const auto lightmaps = formats::LevelLightmaps::parse(formats::read_file(*faces), formats::read_file(*samples));
        level.mesh = level::LevelMesh::build(bsp, sizes, &lightmaps);
        level.has_lightmaps = true;
    } else {
        level.mesh = level::LevelMesh::build(bsp, sizes);
    }
    for (const auto& texture : textures) {
        level.textures.push_back(level::images(texture));
    }

    if (const auto nodes = file(".nvs"), leaves = file(".l2n"); nodes && leaves) {
        level.navigation = formats::LevelNavigation::parse(formats::read_file(*nodes), formats::read_file(*leaves));
        for (const auto& node : level.navigation.nodes) {
            Level::Waypoint waypoint{{node.position.x, node.position.y, node.position.z}, {}};
            for (const auto link : node.links) {
                if (link != formats::LevelNavigation::none) {
                    waypoint.links.push_back(static_cast<std::size_t>(link));
                }
            }
            level.waypoints.push_back(std::move(waypoint));
        }
    }
    if (const auto lights = file(".lgt")) {
        const auto optional = [&](const char* extension) {
            const auto path = file(extension);
            return path ? formats::read_file(*path) : std::vector<std::byte>{};
        };
        level.lights = level::point_lights(
            formats::LevelLights::parse(formats::read_file(*lights), optional(".rgb"), optional(".int")));
    }
    level.home = home_of(segments_, name);
    if (const auto file_of_objects = file(".bol")) {
        const auto objects = formats::LevelObjects::parse(formats::read_file(*file_of_objects));
        if (prop_kinds_) {
            level.props = level::placed_props(objects, *prop_kinds_, *tables_.models, bsp);
        }
        if (monsters_) {
            const auto* settings =
                level.home ? &segments_->segments[level.home->segment].settings : nullptr;
            const bool with_terrain = settings != nullptr && *settings && (*settings)->terrain;
            const auto gear = tables_.items != nullptr && tables_.item_models != nullptr &&
                                      tables_.attachments != nullptr && tables_.body_textures != nullptr
                                  ? std::optional(level::GearTables{*tables_.items, *tables_.item_models,
                                                                    *tables_.attachments, *tables_.body_textures})
                                  : std::nullopt;
            level.creatures = level::placed_creatures(objects, *monsters_, *tables_.bodies, bsp, with_terrain,
                                                      gear ? &*gear : nullptr);
        }
        if (tables_.items != nullptr && tables_.item_models != nullptr) {
            level.items = level::placed_items(objects, *tables_.items, *tables_.item_models, bsp);
        }
    }
    if (!bsp.models.empty()) {
        const auto& world = bsp.models.front();
        level.centre = (glm::vec3(world.mins.x, world.mins.y, world.mins.z) +
                        glm::vec3(world.maxs.x, world.maxs.y, world.maxs.z)) * 0.5F;
    }
    level.doors = level::doors_of(bsp);
    if (level.mesh.water_faces != 0) {
        level.water = water_textures(game_dir_, reflection_of(segments_, name));
    }
    if (level.home) {
        level.settings = segments_->segments[level.home->segment].settings_on(level.home->number);
    }
    level.solids = std::move(bsp);
    return level;
}

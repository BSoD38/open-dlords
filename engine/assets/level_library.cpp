#include "engine/assets/level_library.h"

#include "engine/assets/textures.h"
#include "engine/formats/io.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/level_textures.h"
#include "engine/formats/text.h"

#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace odl::assets {

using formats::same_ignoring_case;

LevelLibrary::LevelLibrary(const Install& install, const Tables* tables) : install_(&install), tables_(tables) {
    for (const auto& file : install.files_in("", ".bsp")) {
        names_.push_back(formats::text_of(file.stem()));
    }
}

std::size_t LevelLibrary::find(std::string_view name) const {
    auto wanted = formats::lower(name);
    if (wanted.ends_with(".bsp")) {
        wanted.resize(wanted.size() - 4);
    }
    const auto found = std::ranges::find_if(
        names_, [&](const std::string& candidate) { return same_ignoring_case(candidate, wanted); });
    if (found == names_.end()) {
        throw std::runtime_error("no level named " + std::string(name) + " in " +
                                 formats::text_of(install_->directory()));
    }
    return static_cast<std::size_t>(found - names_.begin());
}

std::optional<LevelPlace> LevelLibrary::place_of(const std::string& name) const {
    std::optional<LevelPlace> first;
    if (tables_ == nullptr) {
        return first;
    }
    const auto& segments = tables_->segments.segments;
    for (std::size_t segment = 0; segment < segments.size(); ++segment) {
        const auto& levels = segments[segment].levels;
        for (std::size_t i = 0; i < levels.size(); ++i) {
            if (!same_ignoring_case(levels[i].name, name)) {
                continue;
            }
            const LevelPlace place{segment, i + 1};
            if (same_ignoring_case(levels[i].objects, name)) {
                return place;
            }
            first = first.value_or(place);
        }
    }
    return first;
}

Level LevelLibrary::load(std::size_t index) const {
    const auto& name = names_.at(index);
    const auto place = place_of(name);
    return place ? load(*place) : read(name, name, std::nullopt);
}

Level LevelLibrary::load(const LevelPlace& place) const {
    if (tables_ == nullptr || place.segment >= tables_->segments.segments.size() || place.number == 0 ||
        place.number > tables_->segments.segments[place.segment].levels.size()) {
        throw std::runtime_error("no level " + std::to_string(place.number) + " in segment " +
                                 std::to_string(place.segment));
    }
    const auto& segment = tables_->segments.segments[place.segment];
    const auto& placed = segment.levels[place.number - 1];
    auto level = read(names_[find(placed.name)], placed.objects, place);
    level.x = double{data::SegmentLevel::cell_size} * placed.x;
    level.z = double{data::SegmentLevel::cell_size} * placed.z;
    if (segment.settings) {
        level.settings = segment.settings_on(place.number);
    }
    return level;
}

Level LevelLibrary::read(const std::string& name, const std::string& objects_name,
                         std::optional<LevelPlace> place) const {
    const auto file = [&](const char* extension) { return install_->find(name + extension); };
    const data::SegmentSettings* settings = nullptr;
    if (place && tables_->segments.segments[place->segment].settings) {
        settings = &*tables_->segments.segments[place->segment].settings;
    }

    Level level;
    level.name = name;
    level.place = place;
    level.bsp = formats::LevelBsp::parse(install_->read(name + ".bsp"));
    const auto textures = formats::LevelTextures::parse(install_->read(name + ".twd")).textures;
    std::vector<std::uint32_t> sizes;
    for (const auto& texture : textures) {
        sizes.push_back(texture.size);
        level.textures.push_back(level::images(texture));
    }
    // The game loads a level without lightmaps when either of their files is missing.
    if (const auto faces = file(".lf"), samples = file(".ls"); faces && samples) {
        const auto lightmaps = formats::LevelLightmaps::parse(formats::read_file(*faces), formats::read_file(*samples));
        level.mesh = level::LevelMesh::build(level.bsp, sizes, &lightmaps);
        level.has_lightmaps = true;
    } else {
        level.mesh = level::LevelMesh::build(level.bsp, sizes);
    }
    if (const auto nodes = file(".nvs"), leaves = file(".l2n"); nodes && leaves) {
        level.navigation = formats::LevelNavigation::parse(formats::read_file(*nodes), formats::read_file(*leaves));
    }
    if (const auto lights = file(".lgt")) {
        const auto optional = [&](const char* extension) {
            const auto path = file(extension);
            return path ? formats::read_file(*path) : std::vector<std::byte>{};
        };
        level.lights = level::point_lights(
            formats::LevelLights::parse(formats::read_file(*lights), optional(".rgb"), optional(".int")));
    }
    level.doors = level::doors_of(level.bsp);
    if (level.mesh.water_faces != 0) {
        level.water = water_textures(*install_, settings != nullptr ? settings->water_texture : std::string());
    }
    if (const auto objects_file = install_->find(objects_name + ".bol"); objects_file && tables_ != nullptr) {
        const auto objects = formats::LevelObjects::parse(formats::read_file(*objects_file));
        if (tables_->prop_kinds) {
            level.props = level::placed_props(objects, *tables_->prop_kinds, tables_->models, level.bsp);
        }
        if (tables_->monsters) {
            const auto gear = tables_->gear();
            level.creatures = level::placed_creatures(objects, *tables_->monsters, tables_->bodies, level.bsp,
                                                      settings != nullptr && settings->terrain, &gear);
        }
        level.items = level::placed_items(objects, tables_->items, tables_->item_models, level.bsp);
    }
    return level;
}

} // namespace odl::assets

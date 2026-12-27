#include "drawing.h"
#include "installs.h"

#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/tables.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/terrain.h"
#include "engine/level/creatures.h"
#include "engine/level/lighting.h"
#include "engine/level/props.h"
#include "engine/scene/level_scene.h"
#include "engine/scene/overworld_scene.h"
#include "engine/scene/view.h"
#include "engine/simulation/acting_creature.h"
#include "engine/simulation/active_prop.h"
#include "engine/simulation/actor.h"
#include "engine/terrain/land.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace odl;

namespace {

constexpr VkExtent2D picture_size{512, 512};

struct Game {
    explicit Game(const std::filesystem::path& root)
        : install(root, [](const std::string&) {}), tables(assets::Tables::read(install, imported_from(root))) {}

    assets::Install install;
    assets::Tables tables;
    assets::ModelLibrary models{install, tables};
    assets::LevelLibrary levels{install, &tables};
};

// Looks straight down from `position` on a square, `side` wide and as deep.
scene::Camera from_above(const glm::dvec3& position, float side) {
    return {orthographic(side / 2.0F, 0.0F, side) * glm::lookAtLH(glm::vec3(0.0F), {0.0F, -1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}), position};
}

bool is_awake_in_gear(const level::Creature& creature) {
    return !creature.unseen && !creature.hides && !creature.dormant && !creature.dead && !creature.gear.empty();
}

// The first of a game that has a door, water, an item, a prop with an emitter and a monster in
// its gear that is awake.
assets::Level level_with_everything(const Game& game) {
    const auto emits = [&](const level::PlacedProp& prop) {
        const auto kind = formats::PropRecord::parse(game.tables.prop_kinds->record(prop.kind));
        return !prop.hidden && level::carried_emitter(game.tables.prop_lights, prop, kind,
                                                      [](std::string_view) { return std::nullopt; });
    };
    for (std::size_t index = 0; index < game.levels.names().size(); ++index) {
        auto level = game.levels.load(index);
        if (!level.doors.empty() && level.water && !level.items.items.empty() &&
            std::ranges::any_of(level.props.props, emits) &&
            std::ranges::any_of(level.creatures.creatures, is_awake_in_gear)) {
            return level;
        }
    }
    throw std::runtime_error("no such level");
}

using Pixels = std::vector<std::byte>;

} // namespace

RELEASE_TEST_CASE("game data: a level scene shows the objects of its level, as they are now") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        const auto level = level_with_everything(game);
        const auto& bounds = level.bsp.models.front();
        const auto whole = from_above({(bounds.mins.x + bounds.maxs.x) / 2.0F, bounds.maxs.y + 1.0F,
                                       (bounds.mins.z + bounds.maxs.z) / 2.0F},
                                      std::max({bounds.maxs.x - bounds.mins.x, bounds.maxs.y - bounds.mins.y,
                                                bounds.maxs.z - bounds.mins.z}) + 2.0F);
        const auto close_to = [](const formats::Vec3& position) {
            constexpr double level_unit = level::world_units_per_level_unit;
            return from_above({position.x / level_unit, position.y / level_unit + 100.0, position.z / level_unit},
                              200.0F);
        };
        render::OffscreenTarget target(*graphics, picture_size);
        const auto make = [&] {
            return std::make_unique<scene::LevelScene>(*graphics, target.render_pass(), game.install, &game.tables,
                                                       &game.models);
        };
        const auto drawn = [&](scene::LevelScene& scene, const scene::Camera& camera) -> Pixels {
            return target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) {
                    scene.draw(commands, extent, camera, std::nullopt);
                },
                blue).rgba;
        };

        const auto scene = make();
        scene->load(level);
        const auto shown = [](const level::PlacedProp& prop) { return !prop.hidden; };
        const auto seen = [](const level::Creature& creature) { return !creature.unseen; };
        const auto& creatures = level.creatures.creatures;
        CHECK(scene->placed_props().size() == level.props.props.size());
        CHECK(scene->prop_count() == static_cast<std::size_t>(std::ranges::count_if(level.props.props, shown)));
        CHECK(scene->monster_count() == static_cast<std::size_t>(std::ranges::count_if(creatures, seen)));
        CHECK(scene->item_count() == level.items.items.size());
        CHECK(scene->has_gear());
        CHECK(scene->has_water());
        CHECK(!scene->simulation().actors().empty());
        CHECK(scene->effects()->particles() != 0);
        scene->advance(0.0F, whole.position, std::nullopt);

        const auto wearer = close_to(std::ranges::find_if(creatures, is_awake_in_gear)->position);
        const auto item = close_to(level.items.items.front().position);
        const auto check_hides = [&](const std::string& what, bool scene::LevelScene::*part,
                                     const scene::Camera& camera) {
            CAPTURE(what);
            const auto usual = drawn(*scene, camera);
            (*scene).*part = false;
            CHECK(drawn(*scene, camera) != usual);
            (*scene).*part = true;
            CHECK(drawn(*scene, camera) == usual);
        };
        check_hides("props", &scene::LevelScene::props_shown, whole);
        check_hides("monsters", &scene::LevelScene::monsters_shown, wearer);
        check_hides("gear", &scene::LevelScene::gear_shown, wearer);
        check_hides("items", &scene::LevelScene::items_shown, item);
        check_hides("water", &scene::LevelScene::water_shown, whole);
        const auto first = drawn(*scene, whole);
        scene->load(level);
        scene->advance(0.0F, whole.position, std::nullopt);
        CHECK(drawn(*scene, whole) == first);

        scene->props_shown = scene->monsters_shown = scene->items_shown = false;
        check_hides("fog", &scene::LevelScene::fog_shown, whole);
        check_hides("light", &scene::LevelScene::lit, whole);

        const auto after = [&](const std::function<void(scene::LevelScene&)>& change,
                               const std::optional<simulation::Member>& member = std::nullopt) {
            const auto changed = make();
            changed->load(level);
            change(*changed);
            for (int step = 0; step < 45; ++step) {
                changed->advance(1.0F / 30.0F, whole.position, member);
            }
            return drawn(*changed, member ? wearer : whole);
        };
        const auto unchanged = after([](const scene::LevelScene&) {});
        CHECK(after([](const scene::LevelScene&) {}) == unchanged);
        CHECK(after([](scene::LevelScene& opened) { opened.simulation().open_doors(true); }) != unchanged);
        CHECK(after([](scene::LevelScene& used) {
                  for (auto& prop : used.simulation().props()) {
                      if (prop.can_turn()) {
                          prop.turn(true, used.seconds());
                      }
                  }
              }) != unchanged);

        // The monsters alone, with somebody beside one of them and with somebody far away.
        const auto monsters_alone = [](scene::LevelScene& watched) {
            watched.props_shown = watched.items_shown = watched.water_shown = false;
            watched.effects()->clear();
        };
        auto beside = std::ranges::find_if(creatures, is_awake_in_gear)->position;
        beside.x += 64.0F;
        auto far_away = beside;
        far_away.y += 1.0e6F;
        CHECK(after(monsters_alone, simulation::member_at(beside)) !=
              after(monsters_alone, simulation::member_at(far_away)));
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: a level scene stops the emitters of nine gates of the shadow ruins as its events say, "
                  "and starts one again") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        constexpr std::size_t segment = 45;
        render::OffscreenTarget target(*graphics, picture_size);
        scene::LevelScene scene(*graphics, target.render_pass(), game.install, &game.tables, &game.models);
        scene::SegmentLogic logic(game.install, segment);
        scene.load(game.levels.load(assets::LevelPlace{segment, 1}), 0.0F, &logic);
        const auto emitting_after_a_frame = [&](const std::optional<simulation::Member>& member) {
            scene.advance(1.0F / 30.0F, {}, member);
            return scene.effects()->emitting();
        };
        const auto at_first = emitting_after_a_frame(std::nullopt);
        const auto drawn = scene.prop_count();
        // An area about where the party arrives sets the state that stops them. The gates are
        // emitters without a model: none is drawn before or after.
        const auto arrived = simulation::member_at({5120.0F, 0.0F, 0.0F});
        CHECK(emitting_after_a_frame(arrived) == at_first - 9);
        logic.flags().set(segment, 6, 1);
        CHECK(emitting_after_a_frame(arrived) == at_first - 8);
        CHECK(scene.prop_count() == drawn);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the overworld scene has the blocks around the camera, with what is on them") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        render::OffscreenTarget target(*graphics, picture_size);
        scene::OverworldScene scene(*graphics, target.render_pass(), game.install, game.tables, &game.models);
        scene.view_distance = 16.0 * formats::Terrain::cell_size;
        const auto& arrivals = game.tables.segments.segment(scene::OverworldScene::segment).entries;
        REQUIRE(!arrivals.empty());
        const auto over = [&](double x, double z) { return glm::dvec3{x, scene.land().height_at(x, z) + 4096.0, z}; };
        const auto here = over(arrivals.front().arrival.x, arrivals.front().arrival.z);
        const auto drawn = [&] {
            return target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) {
                    scene.draw(commands, extent, from_above(here, 16384.0F), std::nullopt);
                }, blue).rgba;
        };

        scene.load_whole_view(here);
        const auto blocks = scene.ground().block_count();
        const auto props = scene.scenery().prop_count();
        CHECK(blocks != 0);
        CHECK(props != 0);
        REQUIRE(scene.simulation() != nullptr);
        CHECK(!scene.simulation()->actors().empty());
        scene.advance(0.0F, here, std::nullopt);
        CHECK(scene.effects().particles() != 0);
        // Upright, and so not to be seen from above.
        CHECK(scene.scenery().sprite_count() != 0);
        const auto usual = drawn();
        const auto check_hides = [&](const std::string& what, bool scene::OverworldScene::*part) {
            CAPTURE(what);
            scene.*part = false;
            CHECK(drawn() != usual);
            scene.*part = true;
            CHECK(drawn() == usual);
        };
        check_hides("props", &scene::OverworldScene::props_shown);
        check_hides("placed props", &scene::OverworldScene::placed_shown);
        check_hides("roads", &scene::OverworldScene::roads);
        check_hides("light", &scene::OverworldScene::lit);

        // The ground alone darkens at night.
        scene.props_shown = scene.placed_shown = scene.fog_shown = false;
        const auto by_day = drawn();
        scene.hour = 0.0F;
        CHECK(drawn() != by_day);
        scene.hour = 12.0F;
        scene.props_shown = scene.placed_shown = scene.fog_shown = true;
        CHECK(drawn() == usual);

        // Blocks come and go with the camera, those of the monster that is farthest off too.
        const auto away = [&](const simulation::Actor& actor) {
            return std::hypot(actor.creature.position.x - here.x, actor.creature.position.z - here.z);
        };
        const auto monster = std::ranges::max_element(scene.simulation()->actors(), {}, away)->creature.position;
        const auto there = over(monster.x, monster.z);
        const auto block_here = terrain::Land::block_at(here.x, here.z);
        CHECK(scene.ground().has_block(block_here));
        scene.load_whole_view(there);
        CHECK(!scene.ground().has_block(block_here));
        CHECK(scene.scenery().monster_count() != 0);
        scene.load_whole_view(here);
        CHECK(scene.ground().block_count() == blocks);
        CHECK(scene.scenery().prop_count() == props);
        const auto& left_out = scene.left_out();
        CHECK(left_out.monsters + left_out.items == 0);
        CHECK(graphics->validation_messages() == 0);
    }
}

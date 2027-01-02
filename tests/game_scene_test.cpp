#include "drawing.h"
#include "installs.h"

#include "engine/assets/install.h"
#include "engine/assets/level_library.h"
#include "engine/assets/model_library.h"
#include "engine/assets/scene_logic.h"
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
#include "engine/simulation/collision.h"
#include "engine/terrain/land.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using namespace odl;

namespace {

constexpr VkExtent2D target_size{512, 512};

struct Game {
    explicit Game(const std::filesystem::path& root)
        : install(root, [](const std::string&) {}), tables(assets::Tables::read(install, imported_from(root))) {
        models.keep_all_files();
    }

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

// The first level of the game that has a door, water, an item, a prop with an emitter, and an awake monster that
// wears gear.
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

// A player of 100,000 hit points on a level of the game.
struct Visit {
    static constexpr std::int32_t overview = 100000;

    scene::LevelScene scene;
    scene::SegmentLogic logic;
    data::Character character;

    Visit(const render::Device& graphics, VkRenderPass pass, const Game& game, std::size_t segment,
          std::size_t level)
        : scene(graphics, pass, game.install, &game.tables, &game.models), logic(game.install, segment) {
        scene.load(game.levels.load(assets::LevelPlace{segment, level}), 0.0F, &logic);
        character.hit_points = overview;
        simulation::PlayerCharacter player(30, {}, 0.0F, game.tables.actions);
        player.character = &character;
        scene.simulation().set_player(std::move(player));
    }
    void pass_time(float seconds) {
        for (float left = seconds; left > 0.0F; left -= 1.0F / 30.0F) {
            scene.advance(1.0F / 30.0F, {}, std::nullopt);
        }
    }
    simulation::PlayerMovement& movement() { return scene.simulation().player()->movement; }
};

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
        const auto overview = from_above(
            {(bounds.mins.x + bounds.maxs.x) / 2.0F, bounds.maxs.y + 1.0F, (bounds.mins.z + bounds.maxs.z) / 2.0F},
            std::max({bounds.maxs.x - bounds.mins.x, bounds.maxs.y - bounds.mins.y, bounds.maxs.z - bounds.mins.z}) +
                2.0F);
        const auto close_to = [](const formats::Vec3& position) {
            constexpr double level_unit = level::world_units_per_level_unit;
            return from_above({position.x / level_unit, position.y / level_unit + 100.0, position.z / level_unit},
                              200.0F);
        };
        render::OffscreenTarget target(*graphics, target_size);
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
        scene->advance(0.0F, overview.position, std::nullopt);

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
        check_hides("props", &scene::LevelScene::props_shown, overview);
        check_hides("monsters", &scene::LevelScene::monsters_shown, wearer);
        check_hides("gear", &scene::LevelScene::gear_shown, wearer);
        check_hides("items", &scene::LevelScene::items_shown, item);
        check_hides("water", &scene::LevelScene::water_shown, overview);
        const auto first = drawn(*scene, overview);
        scene->load(level);
        scene->advance(0.0F, overview.position, std::nullopt);
        CHECK(drawn(*scene, overview) == first);

        scene->props_shown = scene->monsters_shown = scene->items_shown = false;
        check_hides("fog", &scene::LevelScene::fog_shown, overview);
        check_hides("light", &scene::LevelScene::lit, overview);

        const auto after = [&](const std::function<void(scene::LevelScene&)>& change,
                               const std::optional<simulation::Target>& player = std::nullopt) {
            const auto changed = make();
            changed->load(level);
            change(*changed);
            for (int step = 0; step < 45; ++step) {
                changed->advance(1.0F / 30.0F, overview.position, player);
            }
            return drawn(*changed, player ? wearer : overview);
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

        // Only monsters are shown, once with a player beside one of them and once with the player far away.
        const auto monsters_alone = [](scene::LevelScene& watched) {
            watched.props_shown = watched.items_shown = watched.water_shown = false;
            watched.effects()->clear();
        };
        auto beside = std::ranges::find_if(creatures, is_awake_in_gear)->position;
        beside.x += 64.0F;
        auto far_away = beside;
        far_away.y += 1.0e6F;
        CHECK(after(monsters_alone, simulation::target_at(beside)) !=
              after(monsters_alone, simulation::target_at(far_away)));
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
        render::OffscreenTarget target(*graphics, target_size);
        scene::LevelScene scene(*graphics, target.render_pass(), game.install, &game.tables, &game.models);
        scene::SegmentLogic logic(game.install, segment);
        scene.load(game.levels.load(assets::LevelPlace{segment, 1}), 0.0F, &logic);
        const auto emitting_after_frame = [&](const std::optional<simulation::Target>& player) {
            scene.advance(1.0F / 30.0F, {}, player);
            return scene.effects()->emitting();
        };
        const auto at_first = emitting_after_frame(std::nullopt);
        const auto drawn = scene.prop_count();
        const auto items_at_first = scene.simulation().items().all().size();
        // An area about where the player arrives sets the state that stops them. The gates are emitters without a
        // model: none is drawn before or after. The same state has three stones appear at the bones of props, two of
        // them with an emitter.
        const auto arrived = simulation::target_at({5120.0F, 0.0F, 0.0F});
        CHECK(emitting_after_frame(arrived) == at_first - 9 + 2);
        std::set<std::uint16_t> stones;
        for (const auto& item : scene.simulation().items().all() | std::views::drop(items_at_first)) {
            stones.insert(item.ground_item.item);
        }
        CHECK(stones == std::set<std::uint16_t>{205, 212, 213});
        logic.flags().set(segment, 6, 1);
        CHECK(emitting_after_frame(arrived) == at_first - 8 + 2);
        CHECK(scene.prop_count() == drawn);
        // The plume of protection is not drawn either, and stands in the way: a cylinder of 0.7 of its 2,048.
        const formats::Vec3 plume{143360.0F, 1000.0F, -1855.0F};
        const auto met = scene.simulation().obstacles().find_prop_hit({plume.x - 4096.0F, plume.y, plume.z}, plume);
        REQUIRE(met);
        CHECK(plume.x - met->x == doctest::Approx(0.7F * 2048.0F).epsilon(0.01));
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the three props of the maze that spin open to be used and launch their effect") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        constexpr std::size_t segment = 46;
        const auto& spinners = game.tables.scene_rules.spinners;
        REQUIRE(spinners.size() == 3);
        render::OffscreenTarget target(*graphics, target_size);
        scene::LevelScene scene(*graphics, target.render_pass(), game.install, &game.tables, &game.models);
        scene::SegmentLogic logic(game.install, segment);
        scene.load(game.levels.load(assets::LevelPlace{segment, 1}), 0.0F, &logic);
        std::set<std::uint32_t> opened;
        std::ptrdiff_t launched = 0;
        // A spinner speeds up for at most 5 s, and then takes at most 6 s to slow down and to stop.
        for (int frame = 0; frame < 30 * 12; ++frame) {
            scene.advance(1.0F / 30.0F, {}, std::nullopt);
            if (frame == 0) {
                for (const auto& spinner : spinners) {
                    CHECK(!scene.simulation().is_usable(spinner.prop.record()));
                    logic.flags().set(segment, spinner.flag, 1);
                }
            }
            for (const auto& spinner : spinners) {
                if (scene.simulation().is_usable(spinner.prop.record())) {
                    opened.insert(spinner.prop.record());
                }
            }
            launched += std::ranges::count(scene.simulation().effect_launches(), spinners[0].effect,
                                           &simulation::Simulation::EffectLaunch::kind);
        }
        CHECK(opened.size() == 3);
        // From each of three sockets.
        CHECK(launched >= 9);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE(
    "game data: two isles and a crystal of the shadow ruins go round as an event says, and an isle carries "
    "the player") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        constexpr std::size_t segment = 45;
        constexpr std::uint32_t isle = 73, crystal = 139;
        constexpr formats::Vec3 centre{38912.0F, -1024.0F, 53760.0F};
        render::OffscreenTarget target(*graphics, target_size);
        scene::LevelScene scene(*graphics, target.render_pass(), game.install, &game.tables, &game.models);
        scene::SegmentLogic logic(game.install, segment);
        scene.load(game.levels.load(assets::LevelPlace{segment, 1}), 0.0F, &logic);
        auto& simulation = scene.simulation();
        const auto place_of = [&](std::uint32_t object) {
            for (const auto& prop : simulation.props()) {
                if (prop.prop().object == object) {
                    return prop.prop().position;
                }
            }
            const auto items = simulation.items().all();
            const auto item = std::ranges::find(items, object, [](const auto& one) { return one.ground_item.object; });
            REQUIRE(item != items.end());
            return item->ground_item.position;
        };
        const auto pass = [&](int frames) {
            for (int i = 0; i < frames; ++i) {
                scene.advance(1.0F / 30.0F, {}, simulation::target_at({5120.0F, 0.0F, 0.0F}));
            }
        };
        const auto crystal_was = place_of(crystal);
        pass(2);
        const auto from_middle = place_of(isle) - centre;
        CHECK(std::hypot(from_middle.x, from_middle.z) == doctest::Approx(6400.0F).epsilon(0.001));
        CHECK(place_of(crystal) != crystal_was);

        const auto top = simulation.obstacles().surface_at(place_of(isle).x, place_of(isle).z, 4096.0F);
        REQUIRE(top);
        const formats::Vec3 on_isle{place_of(isle).x, *top, place_of(isle).z};
        simulation.set_player({30, on_isle, 0.0F, game.tables.actions});
        const auto isle_was = place_of(isle);
        pass(60);
        CHECK(length(place_of(isle) - isle_was) > 4000.0F);
        const auto stands = simulation.player()->movement.feet() - place_of(isle);
        CHECK(std::hypot(stands.x, stands.z) < 16.0F);
        CHECK(stands.y == doctest::Approx(on_isle.y - isle_was.y).epsilon(0.05));

        const auto above_crystal = place_of(crystal) * (1.0F / level::world_units_per_level_unit);
        const auto camera = from_above({above_crystal.x, above_crystal.y + 100.0F, above_crystal.z}, 200.0F);
        target.render([&](VkCommandBuffer commands, VkExtent2D extent) {
            scene.draw(commands, extent, camera, std::nullopt);
        }, blue);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the shaft at the entry of the sewer carries a player down to the water without a fall") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        render::OffscreenTarget target(*graphics, target_size);
        scene::LevelScene scene(*graphics, target.render_pass(), game.install, &game.tables, &game.models);
        scene::SegmentLogic logic(game.install, 44);
        scene.load(game.levels.load(assets::LevelPlace{44, 1}), 0.0F, &logic);
        auto& simulation = scene.simulation();
        // Where the player arrives from the town, facing the shaft.
        simulation.set_player({30, {-65536.0F, 16896.0F, 36864.0F}, 256.0F, game.tables.actions});
        const auto& movement = simulation.player()->movement;
        simulation::Steering steering;
        steering.forward = true;
        simulation.set_steering(steering);
        float longest_fall = 0.0F;
        for (int frame = 0; frame < 30 * 15 && movement.feet().y > -1000.0F; ++frame) {
            scene.advance(1.0F / 30.0F, {}, std::nullopt);
            longest_fall = std::max(longest_fall, movement.landed_fall().value_or(0.0F));
        }
        // The bottom of the shaft is 13,400 under the ledge. A fall costs hit points from 4,096 on.
        CHECK(movement.feet().x > -55500.0F);
        CHECK(movement.feet().y < -1000.0F);
        CHECK(longest_fall < 4096.0F);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the fire of three devices reaches a player who stands before them in the areas that set "
                  "them off") {
    struct Device {
        std::size_t segment;
        std::uint32_t prop;
        // Which way it breathes.
        formats::Vec3 way;
    };
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        render::OffscreenTarget target(*graphics, target_size);
        for (const auto& [segment, prop, way] :
             {Device{45, 84, {1.0F, 0.0F, 0.0F}}, Device{46, 52, {-1.0F, 0.0F, 0.0F}},
              Device{47, 115, {-1.0F, 0.0F, 0.0F}}}) {
            CAPTURE(segment);
            scene::LevelScene scene(*graphics, target.render_pass(), game.install, &game.tables, &game.models);
            scene::SegmentLogic logic(game.install, segment);
            const auto level = game.levels.load(assets::LevelPlace{segment, 1});
            const auto placed = std::ranges::find(level.props.props, prop, &level::PlacedProp::object);
            REQUIRE(placed != level.props.props.end());
            const auto point_in_front = placed->position + way * 1200.0F;
            scene.load(level, 0.0F, &logic);
            data::Character character;
            character.hit_points = 100000;
            simulation::PlayerCharacter player(30, point_in_front, 0.0F, game.tables.actions);
            player.character = &character;
            scene.simulation().set_player(std::move(player));
            for (int i = 0; i < 180 && character.hit_points == 100000; ++i) {
                scene.advance(1.0F / 30.0F, {}, simulation::target_at(point_in_front));
            }
            CHECK(character.hit_points < 100000);
        }
    }
}

RELEASE_TEST_CASE(
    "game data: a pool and the fires of three dungeons damage a player, a blast pushes it, a prop heals it and "
    "an event ends the game") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        render::OffscreenTarget target(*graphics, target_size);
        const auto area_of = [&](std::size_t segment, std::int32_t level, std::int16_t trigger) {
            const auto tables = assets::scene_logic(game.install, segment)->tables;
            const auto found = std::ranges::find_if(tables.bounds.areas, [&](const auto& area) {
                return area.level == level && area.trigger == trigger;
            });
            REQUIRE(found != tables.bounds.areas.end());
            return *found;
        };
        struct Hazard {
            std::int32_t segment;
            std::int16_t trigger;
            // Has to be set, 0 for none.
            std::int32_t flag;
        };
        for (const auto& [segment, trigger, flag] :
             {Hazard{9, 75, 0}, Hazard{45, 320, 0}, Hazard{47, 227, 0}, Hazard{47, 228, 41}}) {
            CAPTURE(segment);
            CAPTURE(trigger);
            const auto number = static_cast<std::size_t>(segment);
            Visit visit(*graphics, target.render_pass(), game, number, 1);
            const auto area = area_of(number, 1, trigger);
            const auto middle = (area.min + area.max) * 0.5F;
            const auto ground = simulation::floor_near(visit.scene.simulation().paths(), middle, 0.0F, 8192.0F);
            visit.movement().set_position({middle.x, ground ? ground->height : middle.y, middle.z});
            if (flag != 0) {
                visit.pass_time(0.5F);
                CHECK(visit.character.hit_points == Visit::overview);
                visit.logic.flags().set(segment, flag, 1);
            }
            visit.pass_time(3.0F);
            CHECK(visit.character.hit_points < Visit::overview);
        }
        {
            Visit visit(*graphics, target.render_pass(), game, 45, 2);
            visit.character.hit_points = 40;
            visit.movement().set_position({0.0F, area_of(45, 2, 497).max.y - 4096.0F, 0.0F});
            visit.pass_time(0.1F);
            CHECK(visit.character.hit_points == 8);
            CHECK(visit.character.status_effects.burn.left > 7.0F);
            visit.pass_time(0.4F);
            CHECK(visit.scene.simulation().player()->dead());
            const auto moved = visit.logic.events()->take_player_teleport();
            REQUIRE(moved);
            CHECK(moved->level == 1);
        }
        {
            constexpr std::int32_t blast_begins = 9;
            Visit visit(*graphics, target.render_pass(), game, 48, 1);
            const auto tables = assets::scene_logic(game.install, 48)->tables;
            const auto& blast = tables.triggers.triggers.at(45);
            const formats::Vec3 centre{static_cast<float>(blast.arguments[0]), static_cast<float>(blast.arguments[1]),
                                       static_cast<float>(blast.arguments[2])};
            const auto away = [&] { return length(visit.movement().feet() - centre); };
            for (const auto& side : {formats::Vec3{1500.0F, 1500.0F, 0.0F}, formats::Vec3{-1500.0F, 1500.0F, 0.0F},
                                     formats::Vec3{0.0F, 1500.0F, 1500.0F}, formats::Vec3{0.0F, 1500.0F, -1500.0F}}) {
                const auto place = centre + side;
                const auto ground = simulation::floor_near(visit.scene.simulation().paths(), place, 0.0F, 4096.0F);
                if (ground && std::abs(ground->height - centre.y) < 2000.0F) {
                    visit.movement().set_position({place.x, ground->height, place.z});
                    break;
                }
            }
            REQUIRE(away() < 3072.0F);
            visit.pass_time(0.5F);
            const float was = away();
            visit.logic.flags().set(48, blast_begins, 1);
            visit.pass_time(2.0F);
            MESSAGE("from " << was << " to " << away());
            CHECK(away() > was + 500.0F);
        }
        {
            Visit visit(*graphics, target.render_pass(), game, 7, 1);
            visit.character.hit_points = 1;
            visit.scene.simulation().use(3, 0.0);
            visit.pass_time(0.1F);
            CHECK(visit.character.hit_points > 1);
        }
        {
            constexpr std::int32_t farewell = 6;
            scene::SegmentLogic logic(game.install, 14);
            logic.flags().set(14, farewell, 1);
            logic.events()->update(0.5F, 1, {}, [](formats::SceneObjectId) { return false; });
            CHECK(!logic.events()->game_is_over());
            logic.events()->update(1.1F, 1, {}, [](formats::SceneObjectId) { return false; });
            CHECK(logic.events()->game_is_over());
        }
    }
}

RELEASE_TEST_CASE("game data: the chessmen of the shadow ruins come to the board, walk over it, fight and begin again") {
    constexpr std::int32_t segment = 45;
    constexpr std::int32_t reset = 66;
    constexpr std::uint32_t first_man = 106;
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        render::OffscreenTarget target(*graphics, target_size);
        Visit visit(*graphics, target.render_pass(), game, segment, 1);
        const auto& chess = game.tables.scene_rules.chess;
        const auto man = [&](std::uint32_t number) -> simulation::Actor& {
            const auto actors = visit.scene.simulation().actors();
            const auto found = std::ranges::find(actors, first_man + number,
                                                 [](const auto& actor) { return actor.creature.object; });
            REQUIRE(found != actors.end());
            return *found;
        };
        const auto away = [&](std::uint32_t number, std::size_t square) {
            const auto way = man(number).creature.position - chess.squares[number][square];
            return std::hypot(way.x, way.z);
        };
        const auto stand_on = [&](std::size_t row, std::size_t square) {
            const auto place = chess.squares[row][square];
            const auto ground = simulation::floor_near(visit.scene.simulation().paths(), place, 0.0F, 4096.0F);
            REQUIRE(ground);
            visit.movement().set_position({place.x, ground->height, place.z});
        };
        const auto step_aside = [&] {
            const auto moved = visit.logic.events()->take_player_teleport();
            visit.movement().set_position(moved ? moved->position : chess.party_start.front());
            visit.pass_time(0.2F);
        };
        const auto are_on_board = [&] {
            for (std::uint32_t number = 0; number < 4; ++number) {
                CAPTURE(number);
                CHECK(away(number, 0) < 3000.0F);
                CHECK(!man(number).life.dead());
                CHECK(!man(number).life.can_be_hurt());
                CHECK(!man(number).life.target());
            }
        };
        visit.pass_time(1.0F);
        CHECK(away(0, 0) > 30000.0F);
        visit.logic.flags().set(segment, reset, 1);
        visit.pass_time(1.5F);
        are_on_board();
        step_aside();

        // This square is that of man 2.
        stand_on(1, 1);
        visit.pass_time(6.0F);
        MESSAGE("man 2 is " << away(2, 0) << " from his square");
        CHECK(away(2, 0) < 300.0F);
        CHECK(away(1, 0) > 1000.0F);
        CHECK(!man(2).life.target());
        step_aside();
        stand_on(1, 1);
        visit.pass_time(1.5F);
        CHECK(man(2).life.target() == level::player_number);
        CHECK(man(2).life.can_be_hurt());
        CHECK(!man(1).life.target());
        CHECK(visit.logic.flags().get(segment, reset) == 0);

        CHECK(man(2).be_hurt(1000000, true) > 0);
        visit.pass_time(1.0F);
        CHECK(man(2).life.dead());
        visit.logic.flags().set(segment, reset, 1);
        visit.pass_time(2.0F);
        are_on_board();
        step_aside();
        stand_on(1, 1);
        visit.pass_time(6.0F);
        CHECK(away(2, 0) < 300.0F);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: an event puts the totem over its pylon on the overworld, where another lets it be taken") {
    constexpr std::uint32_t pylon = 345;
    constexpr std::uint16_t totem = 323;
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        render::OffscreenTarget target(*graphics, target_size);
        simulation::WorldFlags flags;
        scene::OverworldScene outside(*graphics, target.render_pass(), game.install, game.tables, &game.models, true,
                                      &flags);
        outside.view_distance = 8.0 * formats::Terrain::cell_size;
        // Sets off the first event once a player comes into it.
        const auto around = assets::scene_logic(game.install, 0)->tables.bounds.areas.at(20);
        const auto middle = (around.min + around.max) * 0.5F;
        const glm::dvec3 over{middle.x, outside.land().height_at(middle.x, middle.z) + 4096.0, middle.z};
        outside.load_whole_view(over);
        const auto placed = [&] {
            const auto items = outside.simulation()->items().all();
            const auto found = std::ranges::find(items, totem, [](const auto& item) { return item.ground_item.item; });
            return found != items.end() ? &*found : nullptr;
        };
        outside.advance(1.0F / 30.0F, over, std::nullopt);
        CHECK(placed() == nullptr);
        outside.set_player(30, {middle.x, static_cast<float>(over.y) - 4096.0F, middle.z}, 0.0F, 0);
        outside.advance(1.0F / 30.0F, over, std::nullopt);
        const auto prop = outside.events()->prop_position({pylon});
        REQUIRE(prop);
        REQUIRE(placed() != nullptr);
        CHECK(length(placed()->ground_item.position - *prop - formats::Vec3{0.0F, 1280.0F, 0.0F}) < 1.0F);
        CHECK(!outside.simulation()->can_be_picked_up(*placed()));
        flags.set(0, 17, 1);
        outside.advance(1.0F / 30.0F, over, std::nullopt);
        REQUIRE(placed() != nullptr);
        CHECK(outside.simulation()->can_be_picked_up(*placed()));
        flags.set(0, 16, 1);
        outside.advance(1.0F / 30.0F, over, std::nullopt);
        CHECK(placed() == nullptr);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: events join two props of the shadow ruins with a beam and give a torch its light, which "
                  "a level scene draws") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        render::OffscreenTarget target(*graphics, target_size);
        const auto brightness = [&](scene::LevelScene& scene, const scene::Camera& camera) {
            const auto image = target.render(
                [&](VkCommandBuffer commands, VkExtent2D extent) {
                    scene.draw(commands, extent, camera, std::nullopt);
                },
                blue);
            std::int64_t sum = 0;
            for (const auto channel : image.rgba) {
                sum += std::to_integer<int>(channel);
            }
            return sum;
        };
        const auto over = [](const formats::Vec3& place, float side) {
            const auto at = place * (1.0F / level::world_units_per_level_unit);
            return from_above({at.x, at.y + 20.0F, at.z}, side);
        };
        {
            constexpr std::size_t segment = 45;
            constexpr std::int32_t beams_are_lit = 109;
            scene::LevelScene scene(*graphics, target.render_pass(), game.install, &game.tables, &game.models);
            scene::SegmentLogic logic(game.install, segment);
            scene.load(game.levels.load(assets::LevelPlace{segment, 1}), 0.0F, &logic);
            scene.advance(0.01F, {}, std::nullopt);
            CHECK(scene.simulation().beams().empty());
            logic.flags().set(segment, beams_are_lit, 1);
            scene.advance(0.01F, {}, std::nullopt);
            const auto beams = scene.simulation().beams();
            REQUIRE(beams.size() == 2);
            for (const auto& [kind, from, to] : beams) {
                CHECK(kind == 0);
                CHECK(length(to - from) > 5000.0F);
                CHECK(length(to - from) < 12000.0F);
            }
            const auto camera = over((beams[0].from + beams[0].to) * 0.5F, 300.0F);
            const auto with = brightness(scene, camera);
            scene.effects()->beams.clear();
            CHECK(with > brightness(scene, camera));
        }
        {
            constexpr std::size_t segment = 40;
            constexpr std::uint32_t level = 7;
            constexpr std::uint32_t lever = 24;
            constexpr std::uint32_t torch = 28;
            constexpr std::int32_t key = 128;
            scene::LevelScene scene(*graphics, target.render_pass(), game.install, &game.tables, &game.models);
            scene::SegmentLogic logic(game.install, segment);
            scene.load(game.levels.load(assets::LevelPlace{segment, level}), 0.0F, &logic);
            scene.advance(0.01F, {}, std::nullopt);
            const auto& lit = scene.simulation();
            CHECK(lit.added_light(torch) == nullptr);
            data::Character character;
            character.give(key);
            constexpr auto first = level * formats::SceneObjectId::ids_per_level;
            const auto place = logic.events()->prop_position({first + lever});
            REQUIRE(place);
            const auto camera = over(*place, 400.0F);
            const auto before = brightness(scene, camera);
            REQUIRE(logic.events()->operate({first + lever}, &character));
            scene.advance(0.01F, {}, std::nullopt);
            REQUIRE(lit.added_light(torch) != nullptr);
            CHECK(lit.added_light(torch)->radius == 160.0F);
            CHECK(brightness(scene, camera) > before);
        }
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in a level and in the overworld scene the effects on a creature go with it, and fade "
                  "out once it is dead") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        render::OffscreenTarget target(*graphics, target_size);
        const auto alive_and_seen = [](const simulation::Actor& actor) {
            return actor.is_seen() && !actor.life.dead();
        };
        // Effects on a creature: rings around its feet, a status over its head, vines, and a shield on the shield
        // socket of its body.
        const auto check_goes_with = [&](scene::Effects& effects, simulation::Actor& actor,
                                         const std::function<void(float seconds)>& advance,
                                         const std::function<void()>& draw) {
            const auto number = actor.creature.number;
            const auto shield =
                game.tables.attachments.rules(static_cast<std::int32_t>(actor.creature.body_type)).shield;
            effects.launch(effects::EffectKind{50}, {}, {}, {number, number});
            effects.launch(effects::EffectKind{14}, {}, {}, {number, number, effects::helm_socket});
            effects.launch(effects::EffectKind{30}, {}, {}, {number, number});
            effects.launch(effects::EffectKind{37}, {}, {}, {number, number, shield});
            for (int step = 0; step < 30; ++step) {
                advance(1.0F / 30.0F);
            }
            const auto feet = actor.creature.position;
            REQUIRE(effects.launched().size() == 4);
            CHECK(effects.launched()[0].position == feet);
            const auto over_head = effects.launched()[1].position;
            CHECK(over_head.y > feet.y + 256.0F);
            CHECK(over_head.y < feet.y + 2.0F * actor.life.body_height() + 256.0F);
            CHECK(std::hypot(over_head.x - feet.x, over_head.z - feet.z) < actor.life.body_height());
            CHECK(effects.launched()[2].position.y == feet.y);
            draw();
            actor.life.die();
            advance(1.0F);
            CHECK(effects.launched().size() == 4);
            CHECK(effects.launched()[0].ending);
            draw();
            advance(1.1F);
            CHECK(effects.launched().empty());
        };

        scene::LevelScene level_scene(*graphics, target.render_pass(), game.install, &game.tables, &game.models);
        level_scene.load(level_with_everything(game));
        const auto actors = level_scene.simulation().actors();
        const auto walker = std::ranges::find_if(actors, alive_and_seen);
        REQUIRE(walker != actors.end());
        const auto close_to = [](const formats::Vec3& position, double unit) {
            return from_above({position.x / unit, position.y / unit + 100.0, position.z / unit}, 200.0F);
        };
        check_goes_with(
            *level_scene.effects(), *walker, [&](float seconds) { level_scene.advance(seconds, {}, std::nullopt); },
            [&] {
                target.render(
                    [&](VkCommandBuffer commands, VkExtent2D extent) {
                        level_scene.draw(commands, extent,
                                         close_to(walker->creature.position, level::world_units_per_level_unit),
                                         std::nullopt);
                    },
                    blue);
            });

        scene::OverworldScene outside(*graphics, target.render_pass(), game.install, game.tables, &game.models);
        outside.view_distance = 16.0 * formats::Terrain::cell_size;
        REQUIRE(outside.simulation() != nullptr);
        const auto inhabitants = outside.simulation()->actors();
        const auto inhabitant = std::ranges::find_if(inhabitants, alive_and_seen);
        REQUIRE(inhabitant != inhabitants.end());
        const auto over = [&] {
            const auto& at = inhabitant->creature.position;
            return glm::dvec3{at.x, at.y + 4096.0, at.z};
        };
        outside.load_whole_view(over());
        check_goes_with(
            outside.effects(), *inhabitant, [&](float seconds) { outside.advance(seconds, over(), std::nullopt); },
            [&] {
                target.render(
                    [&](VkCommandBuffer commands, VkExtent2D extent) {
                        outside.draw(commands, extent, from_above(over(), 16384.0F), std::nullopt);
                    },
                    blue);
            });
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: in a level and in the overworld scene what a creature had in its hands can be taken once "
                  "it is dead") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        render::OffscreenTarget target(*graphics, target_size);
        // Not the guardians that sleep at the entrance: an event keeps them from damage once the player is there.
        const auto can_leave_gear = [&](const simulation::Actor& actor) {
            return actor.is_seen() && !actor.life.dead() && !actor.creature.dormant &&
                   std::ranges::any_of(actor.creature.gear, [&](const level::Attachment& gear) {
                       return gear.socket && gear.item != 0 &&
                              !game.tables.items.item(gear.item).has(data::ItemRecord::BoundToOwner);
                   });
        };
        data::Character character;
        character.hit_points = 30000;
        // Returns the number of things the player got.
        const auto takes_all = [&](simulation::Simulation& simulation, std::size_t index,
                                   const std::function<void(float seconds)>& advance,
                                   const std::function<void()>& draw) {
            auto& actor = simulation.actors()[index];
            simulation.player()->character = &character;
            const auto items_before = simulation.items().all().size();
            for (int attacks = 0; !actor.life.dead(); ++attacks) {
                REQUIRE(attacks < 200);
                actor.crush(true);
                advance(0.6F);
            }
            draw();
            const auto fallen = simulation.items().all().size() - items_before;
            CHECK((fallen == 0) == game.install.is_steam_version());
            CHECK(actor.holds.empty() == !game.install.is_steam_version());
            CHECK(!actor.can_be_searched());
            for (int step = 0; step < 21; ++step) {
                advance(0.1F);
            }
            std::size_t got = 0;
            for (std::size_t place = 0; place < actor.holds.size(); ++place) {
                got += simulation.take_from(actor, place) ? 1 : 0;
            }
            CHECK(actor.holds.empty());
            while (simulation.items().all().size() > items_before &&
                   simulation.pick_up(simulation.items().all().back().id)) {
                ++got;
            }
            CHECK(simulation.items().all().size() == items_before);
            advance(0.1F);
            draw();
            return got;
        };

        scene::LevelScene level_scene(*graphics, target.render_pass(), game.install, &game.tables, &game.models);
        level_scene.load(level_with_everything(game));
        const auto actors = level_scene.simulation().actors();
        const auto walker = std::ranges::find_if(actors, can_leave_gear);
        REQUIRE(walker != actors.end());
        const auto there = walker->creature.position;
        level_scene.set_player(30, there, 0.0F, 0, {});
        const auto items = level_scene.item_count();
        std::size_t max_items = 0;
        CHECK(takes_all(
                  level_scene.simulation(), static_cast<std::size_t>(walker - actors.begin()),
                  [&](float seconds) { level_scene.advance(seconds, {}, std::nullopt); },
                  [&] {
                      constexpr double unit = level::world_units_per_level_unit;
                      max_items = std::max(max_items, level_scene.item_count());
                      target.render(
                          [&](VkCommandBuffer commands, VkExtent2D extent) {
                              level_scene.draw(
                                  commands, extent,
                                  from_above({there.x / unit, there.y / unit + 100.0, there.z / unit}, 200.0F),
                                  std::nullopt);
                          },
                          blue);
                  }) != 0);
        CHECK((max_items == items) == game.install.is_steam_version());
        CHECK(level_scene.item_count() == items);

        scene::OverworldScene outside(*graphics, target.render_pass(), game.install, game.tables, &game.models);
        outside.view_distance = 16.0 * formats::Terrain::cell_size;
        const auto inhabitants = outside.simulation()->actors();
        const auto inhabitant = std::ranges::find_if(inhabitants, can_leave_gear);
        REQUIRE(inhabitant != inhabitants.end());
        const auto at = inhabitant->creature.position;
        const glm::dvec3 over{at.x, at.y + 4096.0, at.z};
        outside.load_whole_view(over);
        outside.set_player(30, at, 0.0F, 0, {});
        CHECK(takes_all(
                  *outside.simulation(), static_cast<std::size_t>(inhabitant - inhabitants.begin()),
                  [&](float seconds) { outside.advance(seconds, over, std::nullopt); },
                  [&] {
                      target.render(
                          [&](VkCommandBuffer commands, VkExtent2D extent) {
                              outside.draw(commands, extent, from_above(over, 4096.0F), std::nullopt);
                          },
                          blue);
                  }) != 0);
        CHECK(graphics->validation_messages() == 0);
    }
}

RELEASE_TEST_CASE("game data: the player is dressed again in a level and on the overworld as what it wears changes") {
    for (const auto& root : install_dirs<Release>()) {
        const auto* graphics = device();
        if (graphics == nullptr) {
            return;
        }
        const Game game(root);
        render::OffscreenTarget target(*graphics, target_size);
        const auto first = [&](const auto& is_wanted) {
            std::uint16_t number = 1;
            while (!is_wanted(game.tables.items.item(number))) {
                ++number;
            }
            return number;
        };
        const auto shown = [](const data::ItemRecord& item) { return item.has(data::ItemRecord::ShownOnCharacter); };
        const auto shield =
            first([&](const auto& item) { return item.category == data::ItemRecord::Shield && shown(item); });
        const auto sword = first([&](const auto& item) {
            return item.category == data::ItemRecord::Weapon && item.kind == 0 && item.stance == 1 && shown(item);
        });
        const auto jacket = first([&](const auto& item) {
            return item.category == data::ItemRecord::Armour && item.kind == 0 && item.body_variant > 1;
        });
        const auto wearing = [](std::vector<std::uint16_t> worn) {
            level::PlayerOutfit dress;
            dress.worn = std::move(worn);
            return dress;
        };
        const auto check = [&](auto& scene, const auto& advance, const auto& draw) {
            const auto is_shown = [&](const level::PlayerOutfit& dress) { return *scene.player_outfit() == dress; };
            const auto drawn = [&](std::uint8_t style, const level::PlayerOutfit& dress) {
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
                for (scene.dress_player(style, dress); !is_shown(dress); scene.dress_player(style, dress)) {
                    REQUIRE(std::chrono::steady_clock::now() < deadline);
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                advance();
                return target.render(draw, blue).rgba;
            };
            // Another thread loads what it wears for the first time, and it keeps its look and its stance until then.
            const auto drawn_first_time = [&](std::uint8_t style, const level::PlayerOutfit& dress) {
                const auto before = *scene.player_outfit();
                scene.dress_player(style, dress);
                CHECK(is_shown(before));
                return drawn(style, dress);
            };
            const auto bare = drawn(0, {});
            CHECK(drawn(0, {}) == bare);
            const auto with_shield = drawn_first_time(0, wearing({shield}));
            CHECK(with_shield != bare);
            const auto with_jacket = drawn_first_time(0, wearing({jacket}));
            CHECK(with_jacket != bare);
            CHECK(with_jacket != with_shield);
            const auto with_sword = drawn_first_time(1, wearing({sword}));
            CHECK(with_sword != bare);
            auto other = wearing({shield});
            other.is_right_handed = true;
            CHECK(drawn(0, other) != with_shield);
            other = {};
            other.look = {1, 3, 2};
            CHECK(drawn_first_time(0, other) != bare);
            CHECK(drawn(0, wearing({shield})) == with_shield);
            CHECK(drawn(0, wearing({jacket})) == with_jacket);
            CHECK(drawn(1, wearing({sword})) == with_sword);
            CHECK(drawn(0, {}) == bare);
        };

        scene::LevelScene level_scene(*graphics, target.render_pass(), game.install, &game.tables, &game.models);
        level_scene.load(level_with_everything(game));
        const auto actors = level_scene.simulation().actors();
        REQUIRE(!actors.empty());
        // Beside the first creature, which hides whoever stands in it.
        constexpr double unit = level::world_units_per_level_unit;
        auto there = actors.front().creature.position;
        there.x += static_cast<float>(40.0 * unit);
        level_scene.set_player(30, there, 0.0F, 0);
        const auto items = level_scene.item_count();
        check(
            level_scene, [&] { level_scene.advance(0.0F, {}, std::nullopt); },
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                level_scene.draw(commands, extent,
                                 from_above({there.x / unit, there.y / unit + 90.0, there.z / unit}, 120.0F),
                                 std::nullopt);
            });
        CHECK(level_scene.item_count() == items);

        scene::OverworldScene outside(*graphics, target.render_pass(), game.install, game.tables, &game.models);
        outside.view_distance = 8.0 * formats::Terrain::cell_size;
        const auto& arrival = game.tables.segments.segment(scene::OverworldScene::segment).entries.front().arrival;
        const auto x = static_cast<float>(arrival.x);
        const auto z = static_cast<float>(arrival.z);
        const auto height = static_cast<float>(outside.land().height_at(x, z));
        const glm::dvec3 over{x, height + 2400.0, z};
        outside.load_whole_view(over);
        outside.set_player(30, {x, height, z}, 0.0F, 0);
        check(
            outside, [&] { outside.advance(0.0F, over, std::nullopt); },
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                outside.draw(commands, extent, from_above(over, 3200.0F), std::nullopt);
            });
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
        render::OffscreenTarget target(*graphics, target_size);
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
        // Sprites stand upright, so a camera that looks straight down does not see them.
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

        // Blocks load and unload as the camera moves, including the block of the farthest monster.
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

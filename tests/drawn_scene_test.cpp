#include "drawing.h"
#include "temporary_directory.h"
#include "walled_level.h"

#include "engine/assets/install.h"
#include "engine/data/effect_table.h"
#include "engine/effects/light.h"
#include "engine/level/level_mesh.h"
#include "engine/scene/effects.h"
#include "engine/scene/level_scene.h"
#include "engine/scene/segment_logic.h"
#include "engine/scene/view.h"

#include <glm/gtc/matrix_transform.hpp>

#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace odl;

namespace {

// Looks along +z, x to the right and y up, one unit from the centre of the frame to each edge.
scene::Camera flat_camera(const glm::dvec3& position) {
    return {orthographic(1.0F, 0.1F, 20.0F) * glm::lookAtLH(glm::vec3(0.0F), {0.0F, 0.0F, 1.0F}, {0.0F, 1.0F, 0.0F}), position};
}

// Behind the wall of the walled level.
constexpr glm::dvec3 eye{0.0, 50.0, 300.0};
constexpr float ahead_of_eye = 305.0F;

// A red wall in the left half of what is seen from `eye`, and in the lower right quarter a green
// door that slides up by its height.
assets::Level level_with_a_door() {
    assets::Level level;
    level.name = "made up";
    level.bsp = walled_level();
    level.bsp.models.push_back(level.bsp.models.front());
    add_wall(level.mesh, -1.0F, 49.0F, 0.0F, 51.0F, ahead_of_eye, 0);
    add_wall(level.mesh, 0.0F, 49.0F, 1.0F, 50.0F, ahead_of_eye, 1);
    level.mesh.batches.back().model = 1;
    for (auto& vertex : level.mesh.vertices) {
        vertex.normal = {0.0F, 0.0F, -1.0F};
        vertex.lightmap_axes = {0, 1};
    }
    level.textures = {{plain(1, 255, 0, 0)}, {plain(1, 0, 255, 0)}};
    level::Door door;
    door.model = 1;
    door.axis = 1;
    door.open_at = 1.0F;
    level.doors.push_back(door);
    return level;
}

struct Drawing {
    explicit Drawing(const render::Device& device) : graphics(device), target(device, frame_size) {}
    ~Drawing() { CHECK(graphics.validation_messages() == 0); }

    formats::Image draw(scene::LevelScene& scene, const std::optional<scene::LightBearer>& bearer = std::nullopt) {
        return target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) {
                scene.draw(commands, extent, flat_camera(eye), bearer);
            },
            blue);
    }

    const render::Device& graphics;
    render::OffscreenTarget target;
    TemporaryDirectory folder;
    assets::Install install{folder.path, [](const std::string&) {}};
};

} // namespace

TEST_CASE("a level scene draws its walls, and its doors where they have moved") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Drawing drawing(*graphics);
    scene::LevelScene scene(*graphics, drawing.target.render_pass(), drawing.install, nullptr, nullptr);
    scene.load(level_with_a_door());
    const auto shut = drawing.draw(scene);
    check_colour(shut, -0.5F, -0.5F, red);
    check_colour(shut, 0.5F, -0.5F, green);
    check_colour(shut, 0.5F, 0.5F, background);

    scene.simulation().open_doors(true);
    for (int i = 0; i < 60; ++i) {
        scene.advance(1.0F / 60.0F, eye, std::nullopt);
    }
    CHECK(scene.seconds() == doctest::Approx(1.0));
    const auto open = drawing.draw(scene);
    check_colour(open, -0.5F, -0.5F, red);
    check_colour(open, 0.5F, -0.5F, background);
    check_colour(open, 0.5F, 0.5F, green);

    // A second level replaces the first, with its doors opened as requested.
    auto other = level_with_a_door();
    other.textures = {{plain(1, 0, 255, 0)}, {plain(1, 255, 0, 0)}};
    scene.load(std::move(other), 1.0F);
    const auto replaced = drawing.draw(scene);
    check_colour(replaced, -0.5F, -0.5F, green);
    check_colour(replaced, 0.5F, -0.5F, background);
    check_colour(replaced, 0.5F, 0.5F, red);
}

TEST_CASE("a member of the party lights a level scene's dark walls, unless the scene is unlit") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Drawing drawing(*graphics);
    scene::LevelScene scene(*graphics, drawing.target.render_pass(), drawing.install, nullptr, nullptr);
    auto level = level_with_a_door();
    level.mesh.lightmap = plain(2, 0, 0, 0);
    scene.load(std::move(level));
    check_colour(drawing.draw(scene), -0.5F, 0.0F, black);
    const scene::LightBearer bearer{{0.0F, 10.0F, 300.0F}, 0.0F};
    CHECK(colour_at(drawing.draw(scene, bearer), -0.5F, 0.0F)[0] > 128);
    // The bearer's light does not carry over to the next frame.
    check_colour(drawing.draw(scene), -0.5F, 0.0F, black);
    scene.lit = false;
    check_colour(drawing.draw(scene), -0.5F, 0.0F, red);
}

TEST_CASE("a level scene without the game's tables has no objects, effects, fog or sky") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Drawing drawing(*graphics);
    scene::LevelScene scene(*graphics, drawing.target.render_pass(), drawing.install, nullptr, nullptr);
    scene.load(level_with_a_door());
    CHECK(scene.prop_count() == 0);
    CHECK(scene.monster_count() == 0);
    CHECK(scene.item_count() == 0);
    CHECK(scene.placed_props().empty());
    CHECK(scene.effects() == nullptr);
    CHECK(!scene.fog());
    CHECK(!scene.under_the_sky());
    CHECK(!scene.has_water());
}

TEST_CASE("an effect of a scene brings a light that goes with it, until the effects are cleared") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Drawing drawing(*graphics);
    const data::EffectTable table;
    scene::Effects effects(*graphics, drawing.target.render_pass(), drawing.install, table, nullptr);
    effects.launch(effects::LitKind::FireMissile, {0.0F, 100.0F, 0.0F}, {0.0F, 100.0F, 1.0F});
    CHECK(effects.alive() == 1);
    REQUIRE(effects.lights().size() == 1);
    CHECK(effects.lights()[0].position == formats::Vec3{0.0F, 100.0F, 0.0F});
    const auto nothing_in_the_way = [](const formats::Vec3&, const formats::Vec3&) {
        return std::optional<formats::Vec3>();
    };
    effects.advance(0.25F, nothing_in_the_way, {});
    REQUIRE(effects.lights().size() == 1);
    CHECK(effects.lights()[0].position.z == doctest::Approx(0.25F * 8192.0F));
    effects.clear();
    CHECK(effects.alive() == 0);
    CHECK(effects.lights().empty());
}

TEST_CASE("the emitter of a prop has its particles once it has warmed up, and keeps none after it is removed") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Drawing drawing(*graphics);
    data::EffectTable table;
    table.textures = {""};
    data::EmitterKind flame;
    flame.max_particles = 10;
    flame.direction = {0.0F, 1.0F, 0.0F};
    flame.interval = 0.1F;
    flame.phase_seconds = {0.1F, 0.2F, 0.2F};
    flame.textures = {0};
    table.emitters = {flame};
    scene::Effects effects(*graphics, drawing.target.render_pass(), drawing.install, table, nullptr);
    level::CarriedEmitter carried;
    const auto id = effects.add_emitter(carried);
    REQUIRE(id);
    CHECK(effects.particles() == 0);
    effects.warm_up(*id, {});
    CHECK(effects.particles() >= 4);
    effects.remove_emitter(*id);
    effects.advance(1.0F, {}, {});
    CHECK(effects.particles() == 0);

    CHECK(!effects.add_emitter(1, {}, {}));
}

TEST_CASE("an emitter on a hand and the effect of a status stay with their creature for as long as they are listed") {
    const auto* graphics = device();
    if (graphics == nullptr) {
        return;
    }
    Drawing drawing(*graphics);
    data::EffectTable table;
    table.textures = {""};
    data::EmitterKind flame;
    flame.max_particles = 10;
    flame.interval = 0.1F;
    flame.phase_seconds = {0.1F, 0.1F, 0.1F};
    flame.textures = {0};
    table.emitters = {flame};
    scene::Effects effects(*graphics, drawing.target.render_pass(), drawing.install, table, nullptr);
    std::optional<effects::Body> body{effects::Body{{100.0F, 0.0F, 0.0F}, 0.0F, 1600.0F, 512.0F}};
    effects::Surroundings around;
    around.body_of = [&](std::uint32_t) { return body; };
    scene::EmittersOfCreatures emitters;
    scene::EffectsOfStatuses statuses;
    std::vector<simulation::HandEmitter> hands{{.creature = 9, .socket = 0, .emitter = 0}};
    // Kind 12 is the model of a hold.
    std::vector<simulation::StatusVisual> held{{.creature = 9, .socket = 0, .kind = 12}};
    const auto pass = [&](float seconds) {
        emitters.follow(effects, hands, around);
        statuses.follow(effects, held, around);
        effects.advance(seconds, {}, {}, around);
    };
    pass(1.0F);
    pass(1.0F);
    CHECK(effects.emitting() == 1);
    CHECK(effects.particles() >= 2);
    REQUIRE(effects.launched().size() == 1);
    body->position.x = 700.0F;
    pass(0.01F);
    CHECK(effects.launched()[0].position == body->position);

    SUBCASE("until the lists are empty") {
        hands.clear();
        held.clear();
    }
    SUBCASE("until the creature is gone") { body.reset(); }
    pass(1.0F);
    CHECK(effects.emitting() == 0);
    REQUIRE(effects.launched().size() == 1);
    CHECK(effects.launched()[0].ending);
    pass(1.5F);
    CHECK(effects.launched().empty());
    CHECK(effects.particles() == 0);
}

TEST_CASE("nothing happens in a level that no segment has") {
    const TemporaryDirectory folder;
    const assets::Install install(folder.path, [](const std::string&) {});
    scene::SegmentLogic logic(install, std::nullopt);
    CHECK(logic.events() == nullptr);
}

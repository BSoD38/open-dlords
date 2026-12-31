#include "game_data.h"
#include "installs.h"

#include "engine/data/effect_table.h"
#include "engine/data/model_table.h"
#include "engine/data/prop_light_table.h"
#include "engine/effects/effect_system.h"
#include "engine/formats/al_texture.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/io.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/level_textures.h"
#include "engine/level/items.h"
#include "engine/level/level_mesh.h"
#include "engine/level/lighting.h"
#include "engine/level/props.h"
#include "engine/model/drawable.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl::formats;

RELEASE_TEST_CASE("game data: the lights of a level and of its props reach most of the props placed in it, and its "
                  "walls") {
    using odl::data::ModelTable;
    using odl::data::PropLightTable;
    using odl::model::Drawable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto prop_lights = PropLightTable::parse(read_file(imported_from(root) / PropLightTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        // Each model in its initial pose, without its textures.
        struct Shape {
            Drawable drawable;
            odl::model::Pose pose;
        };
        std::map<std::size_t, std::optional<Shape>> shapes;
        const auto shape_of = [&](std::size_t model) -> const std::optional<Shape>& {
            auto found = shapes.find(model);
            if (found == shapes.end()) {
                std::optional<Shape> shape;
                const auto name = ModelTable::opened_file(table.models[model].file);
                if (find_file_ignoring_case(*folder, name)) {
                    auto drawable = prop_drawable(*folder, table, model);
                    auto pose = drawable.initial_pose();
                    shape = Shape{std::move(drawable), std::move(pose)};
                }
                found = shapes.emplace(model, std::move(shape)).first;
            }
            return found->second;
        };

        std::size_t levels = 0;
        std::size_t in_no_light = 0;
        std::size_t in_more_than_two_lights = 0;
        std::size_t max_lights = 0;
        std::size_t lit_at_their_edge_alone = 0;
        std::size_t lit_fire_logs = 0;
        std::size_t carried = 0;
        std::size_t emitters = 0;
        std::size_t emitters_left_out = 0;
        std::size_t left_out = 0;
        std::size_t lights_at_a_bone = 0;
        std::size_t bones_outside_their_prop = 0;
        std::size_t lit_by_a_prop = 0;
        std::size_t painted = 0;
        std::size_t painted_to_no_effect = 0;
        std::size_t samples_raised = 0;
        std::size_t samples_of_water_changed = 0;
        std::size_t levels_painted = 0;
        std::size_t lit_by_their_models = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto objects = find_file_ignoring_case(root, path.stem().string() + ".bol");
            if (!objects) {
                continue;
            }
            ++levels;
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto companion = [&](const char* extension) {
                const auto file = find_file_ignoring_case(root, path.stem().string() + extension);
                return file ? read_file(*file) : std::vector<std::byte>{};
            };
            auto lights =
                odl::level::point_lights(LevelLights::parse(companion(".lgt"), companion(".rgb"), companion(".int")));
            const auto lights_of_the_level = lights.size();
            const auto placed =
                odl::level::placed_props(LevelObjects::parse(read_file(*objects)), kinds, table, bsp);
            std::vector<odl::level::WallLight> on_walls;
            for (const auto& prop : placed.props) {
                const auto& shape = shape_of(prop.model);
                const auto kind = PropRecord::parse(kinds.record(prop.kind));
                const auto bone_position = [&](std::string_view bone) {
                    return shape ? odl::level::bone_world_position(shape->drawable, shape->pose, prop.transform, bone)
                                 : std::nullopt;
                };
                const auto its_lights = odl::level::carried_lights(prop_lights, prop, kind, bone_position);
                const auto its_emitter = odl::level::carried_emitter(prop_lights, prop, kind, bone_position);
                emitters += its_emitter.has_value();
                emitters_left_out += kind.emitter > 0 && !its_emitter;
                const auto its_wall_lights = odl::level::wall_lights(prop_lights, prop, kind, bone_position);
                on_walls.insert(on_walls.end(), its_wall_lights.begin(), its_wall_lights.end());
                const auto of_its_kind = prop_lights.of(prop.kind, kind.emitter > 0);
                left_out += static_cast<std::size_t>(std::ranges::count_if(
                                of_its_kind, [](const auto& light) { return !light.on_walls; })) -
                            its_lights.size();
                lights.insert(lights.end(), its_lights.begin(), its_lights.end());
                for (const auto& light : of_its_kind) {
                    if (!shape || light.on_walls || light.of_bone != 1.0F || light.offset != odl::formats::Vec3{}) {
                        continue;
                    }
                    const auto bone =
                        odl::level::bone_world_position(shape->drawable, shape->pose, prop.transform, light.bone);
                    const auto sphere = odl::level::bounding_sphere_of(shape->drawable, shape->pose, prop.transform);
                    REQUIRE(bone);
                    REQUIRE(sphere);
                    ++lights_at_a_bone;
                    const auto away = std::hypot(bone->x / 16.0F - sphere->centre.x, bone->y / 16.0F - sphere->centre.y,
                                                 bone->z / 16.0F - sphere->centre.z);
                    bones_outside_their_prop += away > sphere->radius;
                }
            }
            carried += lights.size() - lights_of_the_level;

            std::vector<std::uint32_t> sizes;
            for (const auto& texture : LevelTextures::parse(read_companion(path, "twd")).textures) {
                sizes.push_back(texture.size);
            }
            const auto lightmaps = LevelLightmaps::parse(read_companion(path, "lf"), read_companion(path, "ls"));
            auto mesh = odl::level::LevelMesh::build(bsp, sizes, &lightmaps);
            const auto unpainted = mesh.lightmap.rgba;
            // The BSP tree that the game paints by, from node 0, is that of the level's first model.
            REQUIRE(!bsp.models.empty());
            CHECK(bsp.models.front().head_nodes[0] == 0);
            std::size_t raised_here = 0;
            for (const auto& light : on_walls) {
                const auto raised = odl::level::paint(mesh, bsp, light);
                painted_to_no_effect += raised == 0;
                raised_here += raised;
            }
            painted += on_walls.size();
            samples_raised += raised_here;
            levels_painted += raised_here != 0;
            for (const auto& patch : mesh.patches) {
                const auto& info = bsp.texture_infos[bsp.faces[patch.face].texture_info];
                if ((info.texture_flags() & odl::level::water_flag) == 0) {
                    continue;
                }
                for (std::uint32_t y = 0; y < patch.height; ++y) {
                    for (std::uint32_t x = 0; x < patch.width; ++x) {
                        const auto at = (std::size_t{patch.y + y} * mesh.lightmap.width + patch.x + x) * 4;
                        samples_of_water_changed +=
                            !std::equal(unpainted.begin() + static_cast<std::ptrdiff_t>(at),
                                        unpainted.begin() + static_cast<std::ptrdiff_t>(at + 4),
                                        mesh.lightmap.rgba.begin() + static_cast<std::ptrdiff_t>(at));
                    }
                }
            }
            // Painting never darkens a sample, and samples change only where a light raised them.
            CHECK((raised_here != 0) == (mesh.lightmap.rgba != unpainted));
            CHECK(std::ranges::equal(unpainted, mesh.lightmap.rgba,
                                     [](std::byte before, std::byte after) { return before <= after; }));
            for (const auto& prop : placed.props) {
                const auto& shape = shape_of(prop.model);
                if (prop.hidden || !shape) {
                    continue;
                }
                const auto sphere = odl::level::bounding_sphere_of(shape->drawable, shape->pose, prop.transform);
                REQUIRE(sphere);
                const auto factors = prop_lights.factors_of(prop.kind, table.models[prop.model]);
                lit_by_their_models += std::ranges::binary_search(prop_lights.lit_by_their_models, prop.kind);
                const auto lighting = odl::level::lighting_of(lights, bsp, sphere->centre, sphere->radius, factors);
                in_no_light += lighting.lights.empty();
                in_more_than_two_lights += lighting.lights.size() > 2;
                max_lights = std::max(max_lights, lighting.lights.size());
                bool by_a_prop = false;
                for (const auto& light : lighting.lights) {
                    REQUIRE(light.source < lights.size());
                    if (light.source < lights_of_the_level) {
                        CHECK(odl::level::has_line_of_sight(bsp, lights[light.source].position, sphere->centre));
                    } else {
                        by_a_prop = true;
                    }
                }
                lit_by_a_prop += by_a_prop;
                const bool has_ambient = lighting.ambient != odl::level::Colour{};
                lit_at_their_edge_alone += !lighting.lights.empty() && !has_ambient;
                CHECK((!has_ambient || !lighting.lights.empty()));
                // The logs in the two fireplaces of the inn, in the light of their own fire.
                if (path.stem() == "Inn21" && table.models[prop.model].file == "firelogsA.grn") {
                    lit_fire_logs += lighting.lights.size() >= 2 && has_ambient;
                }
            }
        }
        std::size_t models_measured_in_part = 0;
        for (const auto& [number, shape] : shapes) {
            if (!shape) {
                continue;
            }
            const auto& drawable = shape->drawable;
            models_measured_in_part += std::ranges::any_of(drawable.meshes, [&](const auto& mesh) {
                return mesh.name.starts_with("NOCOLL_") || drawable.models.at(mesh.model).name.starts_with("NOCOLL_");
            });
        }
        CHECK(models_measured_in_part == 0);
        CHECK(levels == (steam ? 42 : 40));
        CHECK(lit_fire_logs == 2);
        CHECK(carried == (steam ? 581 : 567));
        CHECK(emitters == (steam ? 428 : 417));
        CHECK(emitters_left_out == 0);
        CHECK(left_out == 0);
        CHECK(lights_at_a_bone == (steam ? 278 : 268));
        CHECK(bones_outside_their_prop == 0);
        CHECK(lit_by_a_prop == (steam ? 1107 : 1072));
        CHECK(in_no_light == (steam ? 299 : 298));
        CHECK(in_more_than_two_lights == (steam ? 1567 : 1504));
        CHECK(max_lights == 30);
        CHECK(lit_at_their_edge_alone == 235);
        CHECK(painted == (steam ? 325 : 314));
        CHECK(painted_to_no_effect == (steam ? 21 : 16));
        CHECK(samples_raised == (steam ? 187825 : 187522));
        CHECK(samples_of_water_changed == 13);
        CHECK(levels_painted == (steam ? 34 : 33));
        CHECK(lit_by_their_models == 493);
    }
}

RELEASE_TEST_CASE("game data: the imported prop lights are of kinds the game has, at bones their models have") {
    using odl::data::ModelTable;
    using odl::data::PropLightTable;
    using odl::model::Drawable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto models = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto table = PropLightTable::parse(read_file(imported_from(root) / PropLightTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        CHECK(table.lights.size() == (steam ? 106 : 104));
        std::set<std::uint16_t> kinds_with_lights;
        std::set<std::uint16_t> kinds_that_paint;
        std::set<std::string> bones;
        std::size_t with_emitter = 0;
        std::size_t at_a_bone = 0;
        std::size_t without_their_bone = 0;
        std::size_t painted = 0;
        std::size_t painted_with_emitter = 0;
        std::size_t painted_at_a_bone = 0;
        std::size_t painted_in_the_colour_carried = 0;
        for (std::size_t i = 0; i < table.lights.size(); ++i) {
            const auto& light = table.lights[i];
            CAPTURE(light.kind);
            if (light.on_walls) {
                // A light is painted where the kind has just been given one to carry, with that one's range.
                REQUIRE(i > 0);
                auto carried = table.lights[i - 1];
                painted_in_the_colour_carried += carried.colour == light.colour;
                carried.colour = light.colour;
                carried.on_walls = true;
                CHECK(carried == light);
                ++painted;
                painted_with_emitter += light.with_emitter;
                painted_at_a_bone += !light.bone.empty();
                kinds_that_paint.insert(light.kind);
                continue;
            }
            kinds_with_lights.insert(light.kind);
            with_emitter += light.with_emitter;
            REQUIRE(light.kind < kinds.count());
            const auto kind = PropRecord::parse(kinds.record(light.kind));
            REQUIRE(kind.model > 0);
            REQUIRE(static_cast<std::size_t>(kind.model) < models.models.size());
            CHECK((!light.with_emitter || kind.emitter > 0));
            CHECK(light.range >= 512.0F);
            CHECK(light.range <= 32768.0F);
            if (light.bone.empty()) {
                continue;
            }
            ++at_a_bone;
            bones.insert(light.bone);
            const auto name = ModelTable::opened_file(models.models[static_cast<std::size_t>(kind.model)].file);
            const auto file = find_file_ignoring_case(*folder, name);
            REQUIRE(file);
            const auto drawable = Drawable::build(Gr2Scene::parse(read_file(*file)), {}, nullptr);
            without_their_bone += !drawable.bone_position(drawable.initial_pose(), light.bone);
        }
        CHECK(kinds_with_lights.size() == (steam ? 65 : 64));
        CHECK(with_emitter == (steam ? 34 : 33));
        CHECK(at_a_bone == (steam ? 32 : 31));
        CHECK(without_their_bone == 0);
        CHECK(painted == (steam ? 37 : 36));
        CHECK(kinds_that_paint.size() == painted);
        CHECK(painted_with_emitter == (steam ? 31 : 30));
        CHECK(painted_at_a_bone == (steam ? 28 : 27));
        CHECK(painted_in_the_colour_carried == 10);
        CHECK(bones == (steam ? std::set<std::string>{"EmitBase", "EmitBase00", "EmitBaseA"}
                              : std::set<std::string>{"EmitBase", "EmitBaseA"}));
        // A camp fire, which the Steam release alone makes with a light, carried and painted.
        CHECK(table.of(0xFD, true).size() == (steam ? 2 : 0));

        // The Steam release has everything take more of the ambient light.
        CHECK(table.usual == odl::data::LightFactors{1.33F, 0.5F, steam ? 0.65F : 0.5F});
        CHECK(table.lit_by_their_models.size() == 46);
        CHECK(table.without_specular.size() == 11);
        std::size_t kinds_of_bush = 0;
        for (const auto listed : table.lit_by_their_models) {
            CAPTURE(listed);
            REQUIRE(listed <= kinds.count());
            const auto kind = PropRecord::parse(kinds.record(listed));
            REQUIRE(kind.model > 0);
            const auto& light = models.model(static_cast<std::size_t>(kind.model)).light;
            // None of these models has the usual light factors.
            CHECK(light.diffuse >= 0.6F);
            kinds_of_bush += light == odl::data::LightFactors{0.6F, 0.0F, 1.9F};
        }
        CHECK(kinds_of_bush == 15);

        // Where there is terrain, the pieces of one town's wall and gates are lit by their models.
        CHECK(table.outdoors_lit_by_their_models.size() == 9);
        for (const auto listed : table.outdoors_lit_by_their_models) {
            CAPTURE(listed);
            REQUIRE(listed <= kinds.count());
            const auto kind = PropRecord::parse(kinds.record(listed));
            REQUIRE(kind.model > 0);
            CHECK(models.model(static_cast<std::size_t>(kind.model)).light ==
                  odl::data::LightFactors{1.33F, 0.0F, 0.5F});
        }
        // The Steam release adds the fifteen kinds before those of the Collector's Edition.
        CHECK(table.outdoors_without_highlight.size() == (steam ? 36 : 21));

        std::size_t props_with_lights = 0;
        std::size_t lights = 0;
        std::size_t hidden_with_lights = 0;
        std::size_t props_that_paint = 0;
        std::size_t props_lit_by_their_models = 0;
        std::size_t bushes = 0;
        for (const auto& path : files_matching(root, R"(.*\.bol)")) {
            CAPTURE(path.string());
            const auto placed =
                odl::level::placed_props(LevelObjects::parse(read_file(path)), kinds, models, LevelBsp{});
            for (const auto& prop : placed.props) {
                const auto its_lights = table.of(prop.kind, PropRecord::parse(kinds.record(prop.kind)).emitter > 0);
                const auto its_painted = static_cast<std::size_t>(
                    std::ranges::count_if(its_lights, [](const auto& light) { return light.on_walls; }));
                props_with_lights += !its_lights.empty();
                hidden_with_lights += prop.hidden && !its_lights.empty();
                lights += its_lights.size() - its_painted;
                REQUIRE(its_painted <= 1);
                props_that_paint += its_painted;
                if (std::ranges::binary_search(table.lit_by_their_models, prop.kind)) {
                    ++props_lit_by_their_models;
                    bushes += models.model(prop.model).light == odl::data::LightFactors{0.6F, 0.0F, 1.9F};
                }
            }
        }
        CHECK(props_lit_by_their_models == 665);
        CHECK(bushes == 429);
        CHECK(props_with_lights == (steam ? 637 : 623));
        CHECK(lights == (steam ? 770 : 756));
        CHECK(hidden_with_lights == 0);
        CHECK(props_that_paint == (steam ? 338 : 327));
    }
}

RELEASE_TEST_CASE("game data: every kind of prop that names an emitter has one of the imported table, at a bone its "
                  "model has") {
    using odl::data::EffectTable;
    using odl::data::ModelTable;
    using odl::data::PropLightTable;
    using odl::model::Drawable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto models = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto table = PropLightTable::parse(read_file(imported_from(root) / PropLightTable::file_name));
        const auto effects = EffectTable::parse(read_file(imported_from(root) / EffectTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        CHECK(table.emitter_setups.size() == 16);
        // The Steam release has its camp fire burn at a bone.
        CHECK(table.emitter_anchors.size() == (steam ? 38 : 37));
        std::size_t circling = 0;
        for (const auto& setup : table.emitter_setups) {
            REQUIRE(setup.kind < effects.emitters.size());
            CHECK(setup.scale >= 0.75F);
            CHECK(setup.scale <= 4.0F);
            for (const auto& texture : setup.textures) {
                CHECK((!texture || (*texture < effects.textures.size() && !effects.textures[*texture].empty())));
            }
            namespace emitter_flag = odl::effects::emitter_flag;
            circling += (effects.emitters[setup.kind].flags & (emitter_flag::ring | emitter_flag::sphere)) != 0;
        }
        // One emitter kind has circling particles. One prop of the overworld uses it, and no level prop.
        CHECK(circling == 1);

        std::set<std::int16_t> named;
        std::size_t kinds_with_one = 0;
        std::size_t at_a_bone = 0;
        std::size_t without_their_bone = 0;
        for (std::uint16_t number = 1; number < kinds.count(); ++number) {
            CAPTURE(number);
            const auto kind = PropRecord::parse(kinds.record(number));
            if (kind.emitter <= 0) {
                continue;
            }
            ++kinds_with_one;
            named.insert(kind.emitter);
            CHECK(table.emitter_setup(kind.emitter));
            const auto anchor = table.emitter_anchor(number);
            if (anchor.bone.empty()) {
                continue;
            }
            ++at_a_bone;
            REQUIRE(kind.model > 0);
            REQUIRE(static_cast<std::size_t>(kind.model) < models.models.size());
            const auto name = ModelTable::opened_file(models.models[static_cast<std::size_t>(kind.model)].file);
            const auto file = find_file_ignoring_case(*folder, name);
            REQUIRE(file);
            const auto drawable = Drawable::build(Gr2Scene::parse(read_file(*file)), {}, nullptr);
            without_their_bone += !drawable.bone_position(drawable.initial_pose(), anchor.bone);
        }
        CHECK(kinds_with_one == 49);
        CHECK(named.size() == 14);
        CHECK(at_a_bone == (steam ? 33 : 32));
        CHECK(without_their_bone == 0);
    }
}

RELEASE_TEST_CASE("game data: the imported effects name texture files of the game, and what is launched is drawn "
                  "with them") {
    using odl::data::EffectTable;
    using odl::effects::EffectSystem;
    using odl::effects::LitKind;
    namespace emitter_flag = odl::effects::emitter_flag;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = EffectTable::parse(read_file(imported_from(root) / EffectTable::file_name));

        CHECK(table.textures.size() == (steam ? 142 : 141));
        CHECK(table.textures[0].empty());
        std::vector<std::uint16_t> frames_of_texture(table.textures.size(), 0);
        std::size_t named = 0;
        std::size_t with_one_frame = 0;
        std::set<std::string> folders;
        for (std::size_t number = 0; number < table.textures.size(); ++number) {
            const auto& path = table.textures[number];
            if (path.empty()) {
                continue;
            }
            CAPTURE(number);
            ++named;
            const auto slash = path.find('/');
            folders.insert(path.substr(0, slash));
            const auto folder = find_file_ignoring_case(root, path.substr(0, slash));
            REQUIRE(folder);
            const auto file = find_file_ignoring_case(*folder, path.substr(slash + 1));
            REQUIRE(file);
            const auto texture = AlTexture::parse(read_file(*file));
            REQUIRE(!texture.frames.empty());
            CHECK(AlTexture::frame_count(read_file_part(*file, 0, AlTexture::header_size)) == texture.frames.size());
            CHECK(texture.width <= 512);
            CHECK(texture.height <= 512);
            const auto image = texture.frame_as_image(texture.frames.size() - 1);
            CHECK(image.rgba.size() == std::size_t{texture.width} * texture.height * 4);
            frames_of_texture[number] = static_cast<std::uint16_t>(texture.frames.size());
            with_one_frame += texture.frames.size() == 1 ? 1 : 0;
        }
        CHECK(named == (steam ? 77 : 76));
        CHECK(folders.size() == (steam ? 2 : 1));
        CHECK(with_one_frame > 0);
        CHECK(with_one_frame < named);

        REQUIRE(table.models.size() == 30);
        const auto model_folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(model_folder);
        std::size_t animated_by_others = 0;
        for (const auto& model : table.models) {
            CAPTURE(model.file);
            CHECK(find_file_ignoring_case(*model_folder, odl::data::ModelTable::opened_file(model.file)));
            CHECK(model.scale >= 5.0F);
            CHECK(model.scale <= 15.0F);
            animated_by_others += model.animations.empty() ? 0 : 1;
            for (const auto& animation : model.animations) {
                CHECK(find_file_ignoring_case(*model_folder, odl::data::ModelTable::opened_file(animation.file)));
            }
        }
        CHECK(animated_by_others == 7);
        CHECK(table.models[22].animations.size() == 5);

        CHECK(table.emitters.size() == 90);
        odl::effects::Emitters emitters(table.emitters, frames_of_texture);
        const auto having = [&](std::uint32_t flags) {
            return std::count_if(table.emitters.begin(), table.emitters.end(),
                                 [&](const auto& emitter) { return (emitter.flags & flags) != 0; });
        };
        CHECK(having(emitter_flag::ring | emitter_flag::sphere) == 6);
        CHECK(having(emitter_flag::funnel) == 2);
        CHECK(having(emitter_flag::rings) == 1);
        CHECK(having(emitter_flag::by_depth) == 2);
        CHECK(having(emitter_flag::lit) == (is_steam_edition(root) ? 7 : 5));
        std::size_t followed = 0;
        for (std::size_t kind = 0; kind < table.emitters.size(); ++kind) {
            CAPTURE(kind);
            const auto& emitter = table.emitters[kind];
            followed += emitter.next ? 1 : 0;
            for (const auto texture : emitter.textures) {
                CHECK(frames_of_texture[texture] > 0);
            }
            if (emitter.next) {
                CHECK(*emitter.next != kind);
            }
            REQUIRE(emitters.make(kind, {0.0F, 500.0F, 0.0F}));
            CHECK(emitter.max_particles <= 4096);
            CHECK(emitter.interval >= 0.0F);
            CHECK(emitter.phase_seconds[0] + emitter.phase_seconds[1] + emitter.phase_seconds[2] > 0.0F);
            CHECK(emitter.size > 0);
            // One of the three ways to leave the emitter at most.
            CHECK(std::popcount(emitter.flags & (emitter_flag::cone | emitter_flag::ring | emitter_flag::sphere)) <=
                  1);
        }
        CHECK(followed == 4);

        // An emitter of every kind, run for two seconds and drawn.
        std::vector<odl::effects::Billboard> of_every_kind;
        for (int step = 0; step < 120; ++step) {
            emitters.step({});
        }
        emitters.billboards(of_every_kind, {0.0F, 500.0F, -4000.0F});
        CHECK(of_every_kind.size() > 1000);
        for (const auto& billboard : of_every_kind) {
            REQUIRE(billboard.texture < frames_of_texture.size());
            REQUIRE(billboard.frame < frames_of_texture[billboard.texture]);
            REQUIRE(std::isfinite(billboard.centre.x + billboard.centre.y + billboard.centre.z));
            REQUIRE(billboard.half_width > 0.0F);
        }

        // Launches every effect that can be launched into a wall and runs it until it ends.
        EffectSystem effects(table, frames_of_texture);
        const auto wall = [](const Vec3& from, const Vec3& to) -> std::optional<Vec3> {
            if (from.z > 6000.0F || to.z <= 6000.0F) {
                return std::nullopt;
            }
            const float share = (6000.0F - from.z) / (to.z - from.z);
            return Vec3{std::lerp(from.x, to.x, share), std::lerp(from.y, to.y, share), 6000.0F};
        };
        std::set<std::uint16_t> textures_drawn;
        std::set<std::uint16_t> kinds_made;
        std::size_t max_particle_count = 0;
        std::vector<odl::effects::Billboard> billboards;
        for (const auto kind :
             {LitKind::FireMissile, LitKind::Bolt, LitKind::ShadowMissile, LitKind::Orb, LitKind::Swirl}) {
            effects.launch(kind, {0.0F, 500.0F, 0.0F}, {0.0F, 500.0F, 3000.0F});
        }
        const auto anything_left = [&]() { return !effects.alive().empty() || !effects.emitters().alive().empty(); };
        for (int frame = 0; frame < 60 * 12 && anything_left(); ++frame) {
            effects.advance(1.0F / 60.0F, wall, {0.0F, 500.0F, 0.0F});
            billboards.clear();
            effects.billboards(billboards, {0.0F, 500.0F, 0.0F});
            for (const auto& billboard : billboards) {
                REQUIRE(billboard.texture < frames_of_texture.size());
                REQUIRE(billboard.frame < frames_of_texture[billboard.texture]);
                CHECK(billboard.opacity >= 0.0F);
                CHECK(billboard.opacity <= 1.0F);
                CHECK(billboard.half_width > 0.0F);
                textures_drawn.insert(billboard.texture);
            }
            for (const auto& emitter : effects.emitters().alive()) {
                kinds_made.insert(emitter.kind);
            }
            max_particle_count = std::max(max_particle_count, effects.emitters().particle_count());
        }
        CHECK(effects.alive().empty());
        CHECK(effects.emitters().alive().empty());
        CHECK(kinds_made.size() == 12);
        CHECK(textures_drawn.size() >= 12);
        CHECK(max_particle_count > 200);
        CHECK(max_particle_count < 4096);

        // Every kind of effect that the code runs, flown into the wall and drawn for five seconds: at a
        // creature under water that stands before the wall, and on the socket of its shield.
        EffectSystem every(table, frames_of_texture);
        constexpr std::uint32_t creature = 9;
        constexpr std::uint8_t shield_socket = 3;
        constexpr std::array<float, 16> on_the_shield{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 100, -2900, 1300, 1};
        odl::effects::Surroundings around;
        around.body_of = [](std::uint32_t number) {
            return number == creature
                       ? std::optional(odl::effects::Body{{0.0F, 400.0F, 3000.0F}, 512.0F, 1648.0F, 512.0F})
                       : std::nullopt;
        };
        around.socket_of = [&](std::uint32_t, std::uint8_t socket) {
            return socket == shield_socket ? std::optional(on_the_shield) : std::nullopt;
        };
        around.water_over = [](const Vec3&) { return std::optional(9000.0F); };
        std::size_t launched = 0;
        for (unsigned number = 0; number < 256; ++number) {
            const odl::effects::EffectKind kind{static_cast<std::uint8_t>(number)};
            launched += every.launch(kind, {0.0F, 500.0F, 0.0F}, {0.0F, 500.0F, 3000.0F},
                                     {creature, creature, shield_socket})
                            ? 1
                            : 0;
        }
        CHECK(launched == 120);
        std::set<std::uint16_t> models_drawn;
        std::vector<odl::effects::EffectModel> models;
        textures_drawn.clear();
        kinds_made.clear();
        // Beside the line they are launched along: a beam is not drawn for a camera on it.
        const Vec3 beside{300.0F, 800.0F, 0.0F};
        std::vector<odl::effects::Lightning> lightning;
        for (int frame = 0; frame < 60 * 5; ++frame) {
            every.advance(1.0F / 60.0F, wall, beside, around);
            billboards.clear();
            every.billboards(billboards, beside);
            every.lightning(lightning);
            every.models(models, beside);
            for (const auto& billboard : billboards) {
                REQUIRE(billboard.texture < frames_of_texture.size());
                // Texture 0 is no texture: a plain colour.
                REQUIRE((billboard.texture == 0 || billboard.frame < frames_of_texture[billboard.texture]));
                REQUIRE(billboard.opacity >= 0.0F);
                REQUIRE(billboard.opacity <= 1.0F);
                REQUIRE(billboard.half_width > 0.0F);
                textures_drawn.insert(billboard.texture);
            }
            for (const auto& emitter : every.emitters().alive()) {
                kinds_made.insert(emitter.kind);
            }
        }
        for (const auto& model : models) {
            REQUIRE(model.opacity >= 0.0F);
            REQUIRE(model.opacity <= 1.0F);
            models_drawn.insert(model.number);
        }
        // All models except the pointer and the two that no kind of effect shows.
        CHECK(models_drawn.size() == 27);
        // The four shields by their socket, and the vines turned on.
        CHECK(std::ranges::any_of(models, [&](const auto& model) { return model.transform == on_the_shield; }));
        CHECK(std::ranges::any_of(models, [](const auto& model) { return model.turned && model.turned->on; }));
        // None of the textures and of the kinds of emitter that the code names is missing.
        CHECK(kinds_made.size() == 32);
        CHECK(textures_drawn.size() == 62);
        // Three bolts for 2.4 seconds.
        CHECK(lightning.size() >= 3 * 143);
        CHECK(lightning.size() <= 3 * 144);
        CHECK(frames_of_texture[odl::effects::lightning_texture] == 1);
    }
}

TEST_CASE("game data: the two releases have the same kinds of particle emitter, but for two that the Steam release "
          "lights") {
    using odl::data::EffectTable;
    const auto installs = install_dirs();
    if (installs.size() != 2) {
        return;
    }
    const bool steam_first = is_steam_edition(installs[0]);
    const auto collectors =
        EffectTable::parse(read_file(imported_from(installs[steam_first ? 1 : 0]) / EffectTable::file_name));
    auto steam = EffectTable::parse(read_file(imported_from(installs[steam_first ? 0 : 1]) / EffectTable::file_name));
    REQUIRE(steam.emitters.size() == collectors.emitters.size());
    std::size_t lit_only_there = 0;
    for (std::size_t kind = 0; kind < steam.emitters.size(); ++kind) {
        constexpr std::uint32_t lit = 0x200000;
        if (steam.emitters[kind].flags == (collectors.emitters[kind].flags | lit) &&
            (collectors.emitters[kind].flags & lit) == 0) {
            ++lit_only_there;
            steam.emitters[kind].flags &= ~lit;
        }
    }
    CHECK(lit_only_there == 2);
    CHECK(steam.emitters == collectors.emitters);
    // The Steam release has one more texture, after all those of the Collector's Edition.
    REQUIRE(steam.textures.size() == collectors.textures.size() + 1);
    CHECK(!steam.textures.back().empty());
    steam.textures.pop_back();
    CHECK(steam.textures == collectors.textures);
}

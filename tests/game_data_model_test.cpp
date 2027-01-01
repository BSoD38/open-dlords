#include "game_data.h"
#include "installs.h"

#include "engine/data/action_table.h"
#include "engine/data/animation_sound_table.h"
#include "engine/data/body_table.h"
#include "engine/data/model_table.h"
#include "engine/data/sprite_kind_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/al_texture.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/gr2.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/io.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/mip_levels.h"
#include "engine/formats/image.h"
#include "engine/formats/terrain_files.h"
#include "engine/simulation/creature_animation.h"
#include "engine/level/creatures.h"
#include "engine/simulation/prop_animation.h"
#include "engine/level/props.h"
#include "engine/model/animation.h"
#include "engine/model/drawable.h"
#include "engine/model/playback.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace odl::formats;

RELEASE_TEST_CASE("game data: the imported models name files of the game and give the overworld's trees their leaves") {
    using odl::data::Model;
    using odl::data::ModelTable;
    using odl::data::SpriteKindTable;
    constexpr std::size_t prop_record_size = 64;
    constexpr std::size_t prop_model_offset = 0x16;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto table = ModelTable::parse(read_file(imported / ModelTable::file_name));
        const auto sprites = SpriteKindTable::parse(read_file(imported / SpriteKindTable::file_name));
        REQUIRE(table.models.size() == (steam ? 575 : 564));
        CHECK(table.model(0) == Model{"", 8.0F, {}, {}, {}, {0.0F, 1.0F, 0.5F}});
        CHECK(table.model(18) == Model{"treeT2PineA.grn", 12.34F, {}, 21, 22, {0.0F, 1.0F, 0.33F}});
        const Model chest{"chest.grn",
                          7.34F,
                          {{100, "ChestReadyClosed.grn"}, {101, "ChestOpening.grn"}, {102, "ChestReadyOpen.grn"}},
                          {},
                          {},
                          {0.0F, 1.0F, 0.5F}};
        CHECK(table.model(32) == chest);
        CHECK(table.model(548) == Model{"TreePot.GR2", 5.5F, {}, 29, {}, {0.0F, 1.0F, 0.33F}});
        CHECK(table.model(133).light == odl::data::LightFactors{0.6F, 0.0F, 1.9F});
        // Most models have a diffuse light factor of 0.
        CHECK(std::ranges::count_if(table.models, [](const Model& model) { return model.light.diffuse != 0.0F; }) ==
              (steam ? 61 : 60));

        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        std::set<std::string> files;
        for (const auto& entry : fs::directory_iterator(*folder)) {
            auto name = entry.path().filename().string();
            std::transform(name.begin(), name.end(), name.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            files.insert(name);
        }
        const auto shipped = [&files](std::string_view name) {
            auto opened = ModelTable::opened_file(name);
            std::transform(opened.begin(), opened.end(), opened.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return files.contains(opened);
        };
        std::vector<std::size_t> models_without_file;
        std::size_t animations_without_file = 0;
        std::size_t with_leaves = 0;
        std::size_t with_second_leaves = 0;
        std::size_t leaves_without_texture = 0;
        for (std::size_t number = 1; number < table.models.size(); ++number) {
            const auto& model = table.models[number];
            CAPTURE(number);
            REQUIRE(!model.file.empty());
            if (!shipped(model.file)) {
                models_without_file.push_back(number);
            }
            for (const auto& animation : model.animations) {
                animations_without_file += !shipped(animation.file);
            }
            with_leaves += model.leaves.has_value();
            with_second_leaves += model.second_leaves.has_value();
            for (const auto kind : {model.leaves, model.second_leaves}) {
                leaves_without_texture += kind && !sprites.kind(*kind).file.ends_with(".AL8");
            }
        }
        // The game cannot open model 388, whose name lacks an extension, and the Steam
        // release names eleven models it has no files for.
        std::vector<std::size_t> expected_without_file{388};
        for (std::size_t number = 564; number < table.models.size(); ++number) {
            expected_without_file.push_back(number);
        }
        CHECK(models_without_file == expected_without_file);
        CHECK(animations_without_file == 0);
        CHECK(with_leaves == (steam ? 27 : 15));
        CHECK(with_second_leaves == 1);
        CHECK(leaves_without_texture == 0);

        const auto props = load_table(root, R"(d6prop\.dat)", prop_record_size);
        const auto model_of_prop = [&](std::size_t prop) {
            ByteReader reader(props.record(prop));
            reader.seek(prop_model_offset);
            return reader.read<std::int16_t>();
        };
        for (std::size_t prop = 1; prop <= props.count(); ++prop) {
            CAPTURE(prop);
            const auto model = model_of_prop(prop);
            REQUIRE(model >= 0);
            REQUIRE(static_cast<std::size_t>(model) < table.models.size());
        }

        const auto terrain_directory = TerrainFiles::find(root);
        REQUIRE(terrain_directory);
        const TerrainFiles terrain(*terrain_directory);
        std::size_t placed = 0;
        std::size_t placed_with_leaves = 0;
        std::size_t placed_without_file = 0;
        for (std::size_t block = 0; block < Terrain::block_count; ++block) {
            for (const auto& object : terrain.objects(block)) {
                if (object.kind != TerrainObject::Kind::Prop) {
                    continue;
                }
                const auto prop = static_cast<std::size_t>(object.number);
                const auto& model = table.model(static_cast<std::size_t>(model_of_prop(prop)));
                ++placed;
                placed_with_leaves += model.leaves.has_value();
                placed_without_file += !shipped(model.file);
            }
        }
        CHECK(placed == (steam ? 32040 : 37973));
        CHECK(placed_with_leaves == (steam ? 10681 : 15766));
        CHECK(placed_without_file == 0);
    }
}

RELEASE_TEST_CASE("game data: the imported body types name files of the game and cover the body types of its "
                  "monsters") {
    using odl::data::BodyType;
    using odl::data::BodyTable;
    using odl::data::ModelTable;
    // Earlier records do not belong to this game, and their body types index another table.
    constexpr std::size_t first_monster_of_the_game = 385;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = BodyTable::parse(read_file(imported / BodyTable::file_name));
        REQUIRE(table.body_types.size() == 162);
        REQUIRE(table.style_sets.size() == 7);
        CHECK(table.body_type(2) == BodyType{});
        CHECK(table.body_type(41).model.file == "WOLF_basemodel.grn");
        CHECK(table.body_type(41).model.scale == 7.6F);
        CHECK(table.body_type(79).model.leaves == 29);
        CHECK(table.body_type(162) == table.body_type(0));

        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        std::set<std::string> files;
        for (const auto& entry : fs::directory_iterator(*folder)) {
            auto name = entry.path().filename().string();
            std::transform(name.begin(), name.end(), name.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            files.insert(name);
        }
        const auto shipped = [&files](std::string_view name) {
            auto opened = ModelTable::opened_file(name);
            std::transform(opened.begin(), opened.end(), opened.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return files.contains(opened);
        };
        std::vector<std::size_t> without_model;
        std::vector<std::size_t> without_file;
        std::vector<std::size_t> without_an_animation;
        std::size_t set_up_in_a_style = 0;
        for (std::size_t number = 0; number < table.body_types.size(); ++number) {
            const auto& body_type = table.body_types[number];
            CAPTURE(number);
            if (body_type.model.file.empty()) {
                without_model.push_back(number);
                continue;
            }
            if (!shipped(body_type.model.file)) {
                without_file.push_back(number);
            }
            const auto& animations = body_type.model.animations;
            // A new creature plays the animation with the number 0.
            REQUIRE(!animations.empty());
            CHECK(animations.front().number == 0);
            if (!std::all_of(animations.begin(), animations.end(),
                             [&](const auto& animation) { return shipped(animation.file); })) {
                without_an_animation.push_back(number);
            }
            set_up_in_a_style += body_type.style.has_value();
        }
        // No monster of the game has one of these body types.
        CHECK(without_model == std::vector<std::size_t>{2, 12, 13, 127});
        CHECK(without_file == std::vector<std::size_t>{3, 4, 5});
        CHECK(without_an_animation == std::vector<std::size_t>{3, 4, 5, 6});
        CHECK(set_up_in_a_style == 42);

        for (const auto& set : table.style_sets) {
            for (const auto& style : set) {
                // Every style has its own stance with the weapon in hand.
                REQUIRE(!style.empty());
                CHECK(style.front().number == 9);
                CHECK(std::all_of(style.begin(), style.end(), [&](const auto& animation) { return shipped(animation.file); }));
            }
        }

        const auto monsters = load_table(root, R"(d6mons\.dat)", MonsterRecord::size);
        std::set<std::int16_t> body_types_of_monsters;
        for (std::size_t number = first_monster_of_the_game; number <= monsters.count(); ++number) {
            CAPTURE(number);
            const auto body_type = MonsterRecord::parse(monsters.record(number)).body_type;
            REQUIRE(body_type > 0);
            REQUIRE(static_cast<std::size_t>(body_type) < table.body_types.size());
            CHECK(shipped(table.body_type(static_cast<std::size_t>(body_type)).model.file));
            body_types_of_monsters.insert(body_type);
        }
        CHECK(body_types_of_monsters.size() == 139);
    }
}

RELEASE_TEST_CASE("game data: the body types' animations bind to the models they are played on") {
    using odl::data::BodyTable;
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        std::size_t played = 0;
        std::size_t without_tracks = 0;
        // Every sixteenth body type, with the animations of the style it is set up in.
        for (std::size_t number = 9; number < table.body_types.size(); number += 16) {
            const auto& body_type = table.body_types[number];
            const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(body_type.model.file));
            if (!file) {
                continue;
            }
            CAPTURE(number);
            const auto scene = Gr2Scene::parse(read_file(*file));
            REQUIRE(!scene.models.empty());
            const auto model = odl::model::Drawable::build(scene, {}, [](std::string_view) { return std::nullopt; }).models.at(0);
            for (const auto& animation : table.animations(body_type, body_type.style)) {
                const auto animation_file = find_file_ignoring_case(*folder, ModelTable::opened_file(animation.file));
                REQUIRE(animation_file);
                CAPTURE(animation.file);
                const auto bound = odl::model::Animation::bind(Gr2Scene::parse(read_file(*animation_file)), 0, model);
                ++played;
                without_tracks += !bound.has_value();
                if (bound) {
                    CHECK(bound->duration > 0.0F);
                    CHECK(bound->local_pose(model, bound->duration / 2).size() == model.bones.size());
                }
            }
        }
        CHECK(played == 264);
        CHECK(without_tracks == 0);
    }
}

RELEASE_TEST_CASE("game data: the imported actions play animations that body types have, but for a few") {
    using odl::data::ActionTable;
    using odl::data::BodyTable;
    using PlaybackMode = ActionTable::PlaybackMode;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = ActionTable::parse(read_file(imported / ActionTable::file_name));
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        std::set<std::uint8_t> known;
        for (const auto& body_type : bodies.body_types) {
            for (std::uint8_t style = 0; style < BodyTable::style_count; ++style) {
                for (const auto& animation : bodies.animations(body_type, style)) {
                    known.insert(animation.number);
                }
            }
        }

        CHECK(table.actions.size() == (is_steam_edition(root) ? 169 : 167));
        std::map<PlaybackMode, std::size_t> modes;
        std::size_t mirrored = 0;
        std::size_t with_exceptions = 0;
        std::set<std::uint8_t> missing;
        std::vector<std::size_t> by_chance;
        for (std::size_t number = 0; number < table.actions.size(); ++number) {
            const auto& action = table.actions[number];
            if (action.plays.empty()) {
                continue;
            }
            ++modes[action.plays.front().mode];
            mirrored += action.plays.front().mirrored != action.plays.front().animation;
            with_exceptions += !action.exceptions.empty();
            if (action.plays.size() > 1) {
                by_chance.push_back(number);
            }
            for (const auto& play : action.plays) {
                for (const auto& animation : {play.animation, play.mirrored, play.next}) {
                    if (animation && !known.contains(*animation)) {
                        missing.insert(*animation);
                    }
                }
            }
        }
        CHECK(modes == std::map<PlaybackMode, std::size_t>{{PlaybackMode::Loop, is_steam_edition(root) ? 38 : 36},
                                                           {PlaybackMode::Once, 74},
                                                           {PlaybackMode::Overlay, 39},
                                                           {PlaybackMode::OverlayLoop, 3}});
        CHECK(mirrored == 8);
        CHECK(with_exceptions == 19);
        CHECK(by_chance == std::vector<std::size_t>{12});
        // The game asks for a few animations that no body type has a file for.
        CHECK(missing.size() == 14);
        // Every body type stands by using its stance.
        CHECK(table.plays(odl::level::creature_action::stand, 0).at(0).mode == PlaybackMode::Loop);
        CHECK_FALSE(table.plays(odl::level::creature_action::stand, 0).at(0).animation);
        CHECK(table.plays(odl::level::creature_action::walk, 0).at(0).animation == 1);
    }
}

RELEASE_TEST_CASE("game data: the characters have other footsteps on terrain, and every one raises dust") {
    using odl::data::AnimationSoundTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = AnimationSoundTable::parse(read_file(imported / AnimationSoundTable::file_name));
        const auto bodies = odl::data::BodyTable::parse(read_file(imported / odl::data::BodyTable::file_name));
        CHECK(table.body_types.size() == bodies.body_types.size());
        CHECK(std::ranges::count_if(table.body_types, [](const AnimationSoundTable::BodyType& body_type) {
                  return body_type != AnimationSoundTable::BodyType{};
              }) == 46);

        constexpr std::size_t character = 30;
        constexpr std::size_t run = 1;
        const auto& in_a_dungeon = table.track(character, run, false);
        const auto& on_terrain = table.track(character, run, true);
        REQUIRE(in_a_dungeon.size() == AnimationSoundTable::max_cues);
        REQUIRE(on_terrain.size() == AnimationSoundTable::max_cues);
        for (std::size_t i = 0; i < in_a_dungeon.size(); ++i) {
            CHECK(in_a_dungeon[i].sound == (i % 2 == 0 ? 608 : 609));
            CHECK(on_terrain[i].sound == (i % 2 == 0 ? 370 : 371));
            CHECK(int{on_terrain[i].dust} == 1);
        }
        constexpr std::size_t ogre = 25;
        CHECK(table.track(ogre, 6, false) == AnimationSoundTable::Track{{116, 142, 0}});
    }
}

RELEASE_TEST_CASE("game data: a creature goes from one action into the next without a jump, and lies dead in the end") {
    using odl::data::ActionTable;
    using odl::data::BodyTable;
    using odl::data::ModelTable;
    using odl::model::Playback;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = ActionTable::parse(read_file(imported / ActionTable::file_name));
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        constexpr std::size_t wolf = 41;
        const auto& body_type = bodies.body_type(wolf);
        const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(body_type.model.file));
        REQUIRE(file);
        const auto drawable = odl::model::Drawable::build(Gr2Scene::parse(read_file(*file)), {}, nullptr);
        const auto set = odl::model::AnimationSet::of(body_type.model, drawable.models.at(0), scenes_of(*folder));

        // The maximum distance that a vertex moves within a sixtieth of a second.
        const auto farthest_step = [&](const ActionTable& actions, Playback& playback) {
            constexpr double frame = 1.0 / 60.0;
            const odl::simulation::Performer creature{wolf, false, odl::simulation::creature_stance::at_ease};
            float farthest = 0.0F;
            std::vector<odl::model::Vertex> before;
            double now = 0.0;
            // Standing, walking, a leap at someone, being hit and dying.
            for (const std::size_t action : {0, 1, 41, 11, 12}) {
                REQUIRE(odl::simulation::act(playback, set, actions, action, creature, now));
                for (int i = 0; i < 40; ++i, now += frame) {
                    odl::simulation::update(playback, set, actions, creature, now);
                    auto vertices = drawable.skinned_vertices(odl::model::pose_at(drawable, set, playback, now), 0);
                    for (std::size_t v = 0; v < before.size(); ++v) {
                        const auto& from = before[v].position;
                        const auto& to = vertices[v].position;
                        farthest = std::max(farthest, std::hypot(to.x - from.x, to.y - from.y, to.z - from.z));
                    }
                    before = std::move(vertices);
                }
            }
            odl::simulation::update(playback, set, actions, creature, now + 60.0);
            return farthest;
        };
        Playback playback;
        const float eased = farthest_step(table, playback);
        auto cut = table;
        for (auto& action : cut.actions) {
            for (auto& play : action.plays) {
                play.ease = play.next_ease = 0.0F;
            }
        }
        Playback without_easing;
        const float jump = farthest_step(cut, without_easing);
        CHECK(eased < jump / 3.0F);
        REQUIRE(playback.layers.size() == 1);
        CHECK(int{playback.layers[0].number} == 55);
        CHECK(playback.holds_still(set));
    }
}

RELEASE_TEST_CASE("game data: the Granny files decompress to meshes, skeletons and curves that make sense") {
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        auto files = files_matching(root, R"(.*\.gr2)");
        std::sort(files.begin(), files.end());
        CHECK(files.size() == (is_steam_edition(root) ? 4974 : 4965));

        std::map<Gr2File::Compression, std::size_t> sections;
        std::size_t meshes = 0;
        std::size_t curves = 0;
        float largest_coordinate = 0;
        float longest_normal = 0;
        bool numbers_are_finite = true;
        bool curves_fit_their_knots = true;
        const auto measure = [&](float value) {
            numbers_are_finite &= std::isfinite(value);
            return std::abs(value);
        };
        const auto check_curve = [&](const Gr2Scene::Curve& curve, std::size_t dimensions) {
            ++curves;
            curves_fit_their_knots &= curve.control_points.size() == curve.knots.size() * dimensions &&
                                      std::is_sorted(curve.knots.begin(), curve.knots.end()) &&
                                      curve.degree >= 0 && curve.degree <= 3;
            for (const float number : curve.control_points) {
                measure(number);
            }
        };

        constexpr std::size_t every = 16;
        for (std::size_t i = 0; i < files.size(); i += every) {
            CAPTURE(files[i].string());
            const auto bytes = read_file(files[i]);
            REQUIRE(Gr2File::checksum(bytes) == Gr2File::stored_checksum(bytes));
            const auto file = Gr2File::parse(bytes);
            for (const auto& section : file.sections) {
                sections[section.compression] += !section.data.empty();
            }
            const auto scene = Gr2Scene::read(file);
            meshes += scene.meshes.size();
            for (const auto& mesh : scene.meshes) {
                REQUIRE((mesh.normals.empty() || mesh.normals.size() == mesh.positions.size()));
                REQUIRE((mesh.texture_coordinates.empty() || mesh.texture_coordinates.size() == mesh.positions.size()));
                REQUIRE(mesh.bone_weights.size() == mesh.positions.size() * mesh.weights_per_vertex);
                for (const auto& position : mesh.positions) {
                    largest_coordinate = std::max({largest_coordinate, measure(position.x), measure(position.y),
                                                   measure(position.z)});
                }
                for (const auto& normal : mesh.normals) {
                    longest_normal = std::max(longest_normal, measure(std::hypot(normal.x, normal.y, normal.z)));
                }
                for (const auto& coordinates : mesh.texture_coordinates) {
                    measure(coordinates[0]);
                    measure(coordinates[1]);
                }
            }
            for (const auto& skeleton : scene.skeletons) {
                for (const auto& bone : skeleton.bones) {
                    for (const float number : bone.inverse_world) {
                        measure(number);
                    }
                }
            }
            for (const auto& group : scene.track_groups) {
                for (const auto& track : group.transform_tracks) {
                    check_curve(track.position, 3);
                    check_curve(track.orientation, 4);
                    check_curve(track.scale_shear, 9);
                }
            }
        }
        CHECK(sections[Gr2File::Compression::None] > 100);
        CHECK(sections[Gr2File::Compression::Oodle0] > 500);
        CHECK(sections[Gr2File::Compression::Oodle1] > 200);
        CHECK(meshes > 500);
        CHECK(curves > 40000);
        CHECK(numbers_are_finite);
        CHECK(curves_fit_their_knots);
        CHECK(largest_coordinate < 5000.0F);
        CHECK(longest_normal < 1.001F);
    }
}

RELEASE_TEST_CASE("game data: the textures of the Granny files decompress to images") {
    // Granny's own library decompresses these to the same pixels.
    struct Known {
        const char* file;
        std::size_t texture;
        std::uint32_t width;
        std::uint32_t height;
        bool alpha;
        std::uint64_t pixels;
    };
    const std::array<Known, 8> known{{
        {"4HeadSpinnerA_Basemodel.GR2", 1, 64, 256, true, 0xEF6C5242D22E3DF2},
        {"4HeadSpinnerA_Basemodel.GR2", 4, 256, 128, false, 0xB7D580686807D492},
        {"AD_Bridge_WholeB.GR2", 0, 512, 128, true, 0x9CAA6314F1297655},
        {"Activator_ElvenArin_On.GR2", 1, 128, 32, false, 0x71B7D8E9929BE00E},
        {"BushT2LargeA.GR2", 0, 8, 8, false, 0xC6ECA08EBDFAB925},
        {"Candle_celesA.GR2", 1, 16, 64, true, 0x9CE27A630CC812D3},
        {"Scorab_basemodel.GR2", 0, 64, 64, true, 0xC1111A50936B2D0F},
        {"ring_talendor.GR2", 0, 128, 32, false, 0x880DC8941CD8DFFD},
    }};
    const auto fnv1a = [](std::span<const std::byte> bytes) {
        std::uint64_t hash = 0xCBF29CE484222325;
        for (const std::byte byte : bytes) {
            hash = (hash ^ std::to_integer<std::uint64_t>(byte)) * 0x100000001B3;
        }
        return hash;
    };

    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        for (const auto& image : known) {
            CAPTURE(image.file);
            CAPTURE(image.texture);
            const auto path = find_file_ignoring_case(root / "grn_model", image.file);
            REQUIRE(path);
            const auto scene = Gr2Scene::parse(read_file(*path));
            REQUIRE(image.texture < scene.textures.size());
            const auto& texture = scene.textures[image.texture];
            CHECK(texture.width == image.width);
            CHECK(texture.height == image.height);
            CHECK(texture.has_alpha() == image.alpha);
            CHECK(fnv1a(texture.rgba()) == image.pixels);
        }

        auto files = files_matching(root / "grn_model", R"(.*\.gr2)");
        std::sort(files.begin(), files.end());
        std::map<std::int32_t, std::size_t> images;
        std::size_t named_only = 0;
        bool opaque_where_without_alpha = true;
        constexpr std::size_t every = 16;
        for (std::size_t i = 0; i < files.size(); i += every) {
            CAPTURE(files[i].string());
            const auto scene = Gr2Scene::parse(read_file(files[i]));
            for (const auto& texture : scene.textures) {
                if (!texture.has_pixels()) {
                    ++named_only;
                    continue;
                }
                const auto pixels = texture.rgba();
                REQUIRE(pixels.size() == std::size_t{texture.width} * texture.height * 4);
                ++images[texture.encoding];
                if (!texture.has_alpha()) {
                    for (std::size_t at = 3; at < pixels.size(); at += 4) {
                        opaque_where_without_alpha &= pixels[at] == std::byte{0xFF};
                    }
                }
            }
        }
        CHECK(images[Gr2Scene::Texture::bink_encoding] > 250);
        CHECK(named_only > 50);
        CHECK(opaque_where_without_alpha);

        // The only textures that are not compressed.
        const auto shack = find_file_ignoring_case(root / "grn_model", "ShackA.GR2");
        REQUIRE(shack);
        std::size_t plain = 0;
        for (const auto& texture : Gr2Scene::parse(read_file(*shack)).textures) {
            if (texture.encoding == Gr2Scene::Texture::raw_encoding && texture.has_pixels()) {
                ++plain;
                CHECK(texture.rgba().size() == std::size_t{texture.width} * texture.height * 4);
            }
        }
        CHECK(plain == 8);
    }
}

RELEASE_TEST_CASE("game data: the imported texture rules read the names of the textures in the Granny files") {
    using odl::data::TextureRules;
    using odl::data::TextureTraits;
    constexpr std::uint8_t masked = TextureTraits::AlphaTested;
    constexpr std::uint8_t blended = TextureTraits::AlphaBlended;
    constexpr std::uint8_t double_sided = TextureTraits::DoubleSided;
    constexpr std::uint8_t unlit = TextureTraits::Unlit;
    struct Known {
        const char* file;
        std::size_t texture;
        TextureTraits traits;
    };
    const std::array<Known, 8> known{{
        {"SR_skysphere.GR2", 0, {blended, 3, 0}},
        {"SR_skysphere.GR2", 1, {0, 1, 0}},
        {"SR_skysphere.GR2", 2, {blended, 2, 0}},
        {"Fountain_SnakeA.GR2", 7, {blended | unlit, 0, -5}},
        {"Ghost_basemodel.GR2", 2, {unlit, 0, 0}},
        {"Activator_ElvenArin_basemodel.GR2", 3, {blended | unlit | TextureTraits::Sorted, 0, 0}},
        {"cobwebA.gr2", 0, {blended, 0, 0}},
        {"PineC.gr2", 0, {masked | double_sided, 0, 0}},
    }};

    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto rules = TextureRules::parse(read_file(imported / TextureRules::file_name));
        const auto listed_as = [&rules](std::uint8_t flags) {
            return std::count_if(rules.names.begin(), rules.names.end(),
                                 [flags](const TextureRules::Named& named) { return named.flags == flags; });
        };
        REQUIRE(rules.names.size() == 82);
        CHECK(listed_as(masked) == 32);
        CHECK(listed_as(masked | double_sided) == 27);
        CHECK(listed_as(double_sided) == 13);
        CHECK(listed_as(blended) == 6);
        CHECK(listed_as(masked | TextureTraits::Foliage) == 4);

        for (const auto& texture : known) {
            CAPTURE(texture.file);
            CAPTURE(texture.texture);
            const auto path = find_file_ignoring_case(root / "grn_model", texture.file);
            REQUIRE(path);
            const auto scene = Gr2Scene::parse(read_file(*path));
            REQUIRE(texture.texture < scene.textures.size());
            CHECK(rules.traits_of(scene.textures[texture.texture].name()) == texture.traits);
        }

        auto files = files_matching(root / "grn_model", R"(.*\.gr2)");
        std::sort(files.begin(), files.end());
        std::size_t special = 0;
        constexpr std::size_t every = 16;
        for (std::size_t i = 0; i < files.size(); i += every) {
            CAPTURE(files[i].string());
            for (const auto& texture : Gr2Scene::parse(read_file(files[i])).textures) {
                CAPTURE(texture.name());
                const auto traits = rules.traits_of(texture.name());
                special += traits != TextureTraits{};
                CHECK(std::abs(traits.scroll_u) <= 9);
                CHECK(std::abs(traits.scroll_v) <= 9);
                CHECK((traits.has(TextureTraits::AlphaBlended) || !traits.has(TextureTraits::Sorted)));
                CHECK(!traits.has(TextureTraits::Foliage));
            }
        }
        CHECK(special > 60);
    }
}

RELEASE_TEST_CASE("game data: the animations that the model table lists play on their models, and a prop that can "
                  "be turned on has those of it") {
    using odl::data::ModelTable;
    using odl::model::AnimationSet;
    namespace numbers = odl::simulation::prop_animation;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        const auto scenes = scenes_of(*folder);

        struct Met {
            AnimationSet animations;
            bool moves = false;
        };
        std::map<std::size_t, std::optional<Met>> met;
        const auto meet = [&](std::size_t number) -> const std::optional<Met>& {
            auto found = met.find(number);
            if (found == met.end()) {
                const auto& entry = table.models[number];
                std::optional<Met> model;
                if (!entry.file.empty() && find_file_ignoring_case(*folder, ModelTable::opened_file(entry.file))) {
                    const auto drawable = prop_drawable(*folder, table, number);
                    model = Met{AnimationSet::of(entry, drawable.models.front(), scenes),
                                drawable.animation && !drawable.animation->still()};
                }
                found = met.emplace(number, std::move(model)).first;
            }
            return found->second;
        };

        std::size_t with_animations = 0;
        std::size_t without_a_file = 0;
        std::size_t listed = 0;
        std::size_t played = 0;
        std::size_t moving_at_first = 0;
        std::size_t moving_while_off = 0;
        std::set<std::uint8_t> numbers_listed;
        for (std::size_t number = 0; number < table.models.size(); ++number) {
            CAPTURE(number);
            const auto& entry = table.models[number];
            if (entry.animations.empty()) {
                continue;
            }
            const auto& model = meet(number);
            if (!model) {
                ++without_a_file;
                continue;
            }
            ++with_animations;
            listed += entry.animations.size();
            played += model->animations.animations.size();
            // A new prop is off.
            CHECK(entry.animations.front().number == numbers::off);
            CHECK(model->animations.first == numbers::off);
            moving_while_off += model->moves;
            for (const auto& animation : entry.animations) {
                numbers_listed.insert(animation.number);
            }
            // What turns a prop on or off leads to an animation that it stays in.
            const auto has = [&](std::uint8_t wanted) { return model->animations.find(wanted) != nullptr; };
            CHECK((!has(numbers::turning_on) || has(numbers::on)));
            CHECK((!has(numbers::turning_off) || has(numbers::off)));
        }
        for (std::size_t number = 0; number < table.models.size(); ++number) {
            const auto& entry = table.models[number];
            if (entry.animations.empty() && !entry.file.empty() && meet(number)) {
                moving_at_first += meet(number)->moves;
            }
        }
        CHECK(with_animations == 68);
        CHECK(without_a_file == 0);
        CHECK(listed == 252);
        CHECK(played == listed);
        CHECK(numbers_listed == std::set<std::uint8_t>{90, 91, 92, 93, 100, 101, 102, 103});
        CHECK(moving_while_off == 22);
        // Models with no animations in the table that their own file animates: traps, wheels, wards.
        CHECK(moving_at_first == (steam ? 26 : 24));

        std::size_t kinds_with_a_second = 0;
        std::size_t falling_apart = 0;
        std::size_t breakable = 0;
        std::size_t kinds_turned_on = 0;
        std::vector<bool> can_be_turned_on(kinds.count() + 1, false);
        std::vector<bool> moves(kinds.count() + 1, false);
        for (std::size_t number = 1; number <= kinds.count(); ++number) {
            CAPTURE(number);
            const auto kind = PropRecord::parse(kinds.record(number));
            const auto first = static_cast<std::size_t>(std::max<std::int16_t>(kind.model, 0));
            const auto second = static_cast<std::size_t>(std::max<std::int16_t>(kind.second_model, 0));
            if (first == 0 || first >= table.models.size() || !meet(first)) {
                continue;
            }
            moves[number] = meet(first)->moves;
            const auto* shown_on = &meet(first)->animations;
            if (second != 0 && second < table.models.size() && meet(second)) {
                ++kinds_with_a_second;
                CHECK(table.models[second].scale == table.models[first].scale);
                shown_on = &meet(second)->animations;
                CHECK(meet(first)->animations.animations.empty());
                // A second model either falls apart, as that of everything that breaks when it is
                // struck does, or is in one pose.
                const bool falls_apart = !shown_on->animations.empty();
                falling_apart += falls_apart;
                for (const auto wanted : {numbers::off, numbers::turning_on, numbers::on}) {
                    CHECK((shown_on->find(wanted) != nullptr) == falls_apart);
                }
                CHECK(shown_on->animations.size() == (falls_apart ? 3 : 0));
                if ((kind.flags & PropRecord::Breakable) != 0) {
                    ++breakable;
                    CHECK(falls_apart);
                }
                can_be_turned_on[number] = true;
            } else {
                can_be_turned_on[number] = shown_on->find(numbers::on) != nullptr;
            }
            kinds_turned_on += can_be_turned_on[number];
        }
        CHECK(kinds_with_a_second == (steam ? 7 : 9));
        CHECK(falling_apart == 5);
        CHECK(breakable == 4);
        CHECK(kinds_turned_on == (steam ? 69 : 71));

        std::size_t props_turned_on = 0;
        std::size_t props_with_a_second = 0;
        std::size_t props_moving = 0;
        for (const auto& path : files_matching(root, R"(.*\.bol)")) {
            if (path.stem() == "BSP_BLANK") {
                continue;
            }
            const auto objects = LevelObjects::parse(read_file(path));
            const auto placed = odl::level::placed_props(objects, kinds, table, LevelBsp{});
            for (const auto& prop : placed.props) {
                props_turned_on += can_be_turned_on[prop.kind];
                props_with_a_second += prop.second_model.has_value();
                props_moving += moves[prop.kind];
            }
        }
        CHECK(props_turned_on == (steam ? 1180 : 1178));
        // Crates and barrels, all of which break.
        CHECK(props_with_a_second == 655);
        CHECK(props_moving == (steam ? 241 : 240));
    }
}

RELEASE_TEST_CASE("game data: the models that the table gives leaves have bones for them") {
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = ModelTable::parse(read_file(imported / ModelTable::file_name));
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        std::size_t checked = 0;
        std::size_t with_second_leaf_bones = 0;
        for (std::size_t number = 1; number < table.models.size(); ++number) {
            const auto& model = table.models[number];
            if (!model.leaves) {
                continue;
            }
            const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(model.file));
            if (!file) {
                continue;
            }
            CAPTURE(number);
            // A tree in a pot is two models, each with a skeleton.
            const auto scene = Gr2Scene::parse(read_file(*file));
            std::size_t leaf_bones = 0;
            std::size_t second_leaf_bones = 0;
            for (const auto& skeleton : scene.skeletons) {
                for (const auto& bone : skeleton.bones) {
                    leaf_bones += bone.name.starts_with("LeafBase");
                    second_leaf_bones += bone.name.starts_with("BLeafBase");
                }
            }
            CHECK(leaf_bones > 0);
            // The snow-covered pine of the Steam release has the bones without the second leaves.
            CHECK((second_leaf_bones > 0 || !model.second_leaves));
            with_second_leaf_bones += second_leaf_bones > 0;
            ++checked;
        }
        const bool steam = is_steam_edition(root);
        CHECK(checked == (steam ? 27 : 15));
        CHECK(with_second_leaf_bones == (steam ? 2 : 1));
    }
}

RELEASE_TEST_CASE("game data: the leaves of the table's models are at their bones, textured with the sprites' images") {
    using odl::data::ModelTable;
    using odl::data::SpriteKindTable;
    using odl::data::TextureRules;
    using odl::model::Drawable;
    constexpr std::uint8_t drawn_from = 40;
    const auto cover_of = [](const Image& image) {
        std::size_t drawn = 0;
        for (std::size_t i = 3; i < image.rgba.size(); i += 4) {
            drawn += std::to_integer<unsigned>(image.rgba[i]) >= drawn_from;
        }
        return static_cast<double>(drawn) / static_cast<double>(image.rgba.size() / 4);
    };
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = ModelTable::parse(read_file(imported / ModelTable::file_name));
        const auto kinds = SpriteKindTable::parse(read_file(imported / SpriteKindTable::file_name));
        const auto rules = TextureRules::parse(read_file(imported / TextureRules::file_name));
        const auto folder = find_file_ignoring_case(root, "grn_model");
        const auto sprite_folder = find_file_ignoring_case(root, "sprites");
        REQUIRE(folder);
        REQUIRE(sprite_folder);
        std::map<std::string, Image, std::less<>> images;
        const Drawable::ImageSource sprites = [&](std::string_view name) -> std::optional<Image> {
            const auto path = find_file_ignoring_case(*sprite_folder, name);
            if (!path) {
                return std::nullopt;
            }
            auto image = AlTexture::parse(read_file(*path)).frame_as_image(0);
            images.insert_or_assign(std::string(name), image);
            return image;
        };

        std::size_t models = 0;
        std::size_t leaves = 0;
        for (std::size_t number = 1; number < table.models.size(); ++number) {
            const auto& model = table.models[number];
            const auto file = model.leaves ? find_file_ignoring_case(*folder, ModelTable::opened_file(model.file))
                                           : std::nullopt;
            if (!file) {
                continue;
            }
            CAPTURE(number);
            auto drawable = Drawable::build(Gr2Scene::parse(read_file(*file)), rules, nullptr);
            const std::size_t own_textures = drawable.textures.size();
            drawable.add_leaves_of(model, kinds, sprites);

            std::size_t leaf_bones = 0;
            for (const auto& part : drawable.models) {
                for (const auto& bone : part.bones) {
                    leaf_bones += bone.name.starts_with("LeafBase") ||
                                  (model.second_leaves && bone.name.starts_with("BLeafBase"));
                }
            }
            CHECK(drawable.leaves.size() == leaf_bones);
            REQUIRE(drawable.textures.size() == own_textures + (model.second_leaves ? 2 : 1));
            CHECK(drawable.textures[own_textures].name == kinds.kind(*model.leaves).file);

            // The game puts a leaf at its bone's position in the pose; a pose's skinning matrix
            // maps the bone's bind position there.
            const auto pose = drawable.initial_pose();
            const auto places = drawable.leaf_positions(pose);
            REQUIRE(places.size() == drawable.leaves.size());
            float farthest = 0.0F;
            for (std::size_t i = 0; i < places.size(); ++i) {
                const auto& leaf = drawable.leaves[i];
                CHECK(leaf.size == doctest::Approx(kinds.kind(leaf.texture == own_textures ? *model.leaves
                                                                                           : *model.second_leaves)
                                                   .size /
                                               model.scale));
                if (leaf.model != 0) {
                    continue;
                }
                const auto& bone = pose.bones.at(leaf.bone);
                const float size = 1.0F + std::abs(bone[12]) + std::abs(bone[13]) + std::abs(bone[14]);
                farthest = std::max({farthest, std::abs(places[i].x - bone[12]) / size,
                                     std::abs(places[i].y - bone[13]) / size, std::abs(places[i].z - bone[14]) / size});
            }
            CHECK(farthest < 1e-4F);
            ++models;
            leaves += drawable.leaves.size();
        }
        const bool steam = is_steam_edition(root);
        CHECK(models == (steam ? 27 : 15));
        CHECK(leaves == (steam ? 1605 : 914));

        // A leaf texture is square, and its mip levels keep its alpha-test coverage.
        CHECK(images.size() == (steam ? 16 : 9));
        for (const auto& [name, image] : images) {
            CAPTURE(name);
            CHECK(image.width == image.height);
            const double cover = cover_of(image);
            CHECK(cover > 0.2);
            CHECK(cover < 0.9);
            for (const auto& level : alpha_tested_mip_levels(image, drawn_from)) {
                if (level.width >= 16) {
                    CAPTURE(level.width);
                    CHECK(std::abs(cover_of(level) - cover) < 0.01);
                }
            }
        }
    }
}

RELEASE_TEST_CASE("game data: sections that two Granny files compress differently decompress to the same bytes") {
    using Compression = Gr2File::Compression;
    struct Twin {
        std::string_view file;
        Compression compression;
        std::string_view other_file;
        Compression other_compression;
        std::size_t section;
        std::size_t size;
    };
    const Twin twins[] = {
        {"Souldevourer_talk_UTP_talk_1.GR2", Compression::None, "Souldevourer_talk_UTP_talk_2.GR2", Compression::Oodle0,
         1, 1024},
        {"Souldevourer_Attack_Thrash.GR2", Compression::None, "Souldevourer_attack_combo1_A.GR2", Compression::Oodle0,
         1, 256},
        {"armor_helm_draedothG_PCZM.GR2", Compression::Oodle0, "armor_helm_draedothG_PCWM.GR2", Compression::Oodle1, 2,
         6528},
        {"armor_helm_hornedB_attach_PCZM.GR2", Compression::Oodle0, "armor_helm_hornedB_attach_PCWM.GR2",
         Compression::Oodle1, 2, 5688},
        {"armor_SA_R_SpikeA_PCDM.GR2", Compression::Oodle0, "armor_SA_R_SpikeA_PCDT.GR2", Compression::Oodle1, 2, 3936},
    };
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        for (const auto& twin : twins) {
            CAPTURE(twin.file);
            const auto path = find_file_ignoring_case(*folder, twin.file);
            const auto other_path = find_file_ignoring_case(*folder, twin.other_file);
            REQUIRE(path);
            REQUIRE(other_path);
            const auto section = Gr2File::parse(read_file(*path)).sections.at(twin.section);
            const auto other_section = Gr2File::parse(read_file(*other_path)).sections.at(twin.section);
            CHECK(section.compression == twin.compression);
            CHECK(other_section.compression == twin.other_compression);
            CHECK(section.data.size() == twin.size);
            CHECK(section.data == other_section.data);
        }
    }
}

RELEASE_TEST_CASE("game data: the models build into drawables") {
    using odl::data::TextureRules;
    using odl::model::Drawable;
    using Source = odl::model::Texture::Source;

    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto rules = TextureRules::parse(read_file(imported / TextureRules::file_name));
        const auto cache_dir = find_file_ignoring_case(root, "CacheTex");
        REQUIRE(cache_dir);
        std::map<std::string, std::optional<Image>, std::less<>> loose;
        const auto cache = [&](std::string_view name) -> std::optional<Image> {
            auto known = loose.find(name);
            if (known == loose.end()) {
                std::optional<Image> image;
                if (const auto path = find_file_ignoring_case(*cache_dir, name)) {
                    try {
                        image = read_image(read_file(*path));
                    } catch (const FormatError&) {
                    }
                }
                known = loose.emplace(std::string(name), std::move(image)).first;
            }
            return known->second;
        };
        const auto model_file = [&](const char* name) {
            const auto path = find_file_ignoring_case(root / "grn_model", name);
            REQUIRE(path);
            return Gr2Scene::parse(read_file(*path));
        };
        // The largest distance between a vertex's skinned positions in two poses, as a fraction of
        // its mesh's extent; with one pose, between its skinned and its bind-pose position.
        const auto apart = [](const Drawable& drawable, const odl::model::Pose& pose,
                              const odl::model::Pose* other = nullptr) {
            float max_error = 0;
            for (std::size_t mesh = 0; mesh < drawable.meshes.size(); ++mesh) {
                const auto& stored = drawable.meshes[mesh].vertices;
                const auto there = drawable.skinned_vertices(pose, mesh);
                const auto here = other != nullptr ? drawable.skinned_vertices(*other, mesh) : stored;
                float size = 1e-6F;
                for (const auto& vertex : stored) {
                    size = std::max({size, std::abs(vertex.position.x), std::abs(vertex.position.y),
                                     std::abs(vertex.position.z)});
                }
                for (std::size_t i = 0; i < stored.size(); ++i) {
                    const auto& a = here[i].position;
                    const auto& b = there[i].position;
                    max_error = std::max({max_error, std::abs(a.x - b.x) / size, std::abs(a.y - b.y) / size,
                                          std::abs(a.z - b.z) / size});
                }
            }
            return max_error;
        };

        SUBCASE("a building whose rest pose differs from its bind pose is in bind pose as its animation starts") {
            const auto drawable = Drawable::build(model_file("AD_building_Inn.GR2"), rules, cache);
            REQUIRE(drawable.animation);
            CHECK(apart(drawable, drawable.initial_pose()) < 1e-3F);
            CHECK(apart(drawable, drawable.pose(nullptr, 0.0F)) > 0.05F);
        }
        SUBCASE("a skull is oriented as its animation poses it, not as in its bind pose") {
            const auto drawable = Drawable::build(model_file("Bone_SkullD.GR2"), rules, cache);
            CHECK(apart(drawable, drawable.initial_pose()) > 0.5F);
        }
        SUBCASE("a chest opens with the animation of another file, and a ghost strikes with one") {
            for (const auto& [model, animation] : {std::pair{"chest.gr2", "ChestOpening.gr2"},
                                                   std::pair{"Ghost_basemodel.GR2", "Ghost_attack_chain1_a.GR2"}}) {
                CAPTURE(model);
                const auto drawable = Drawable::build(model_file(model), rules, cache);
                REQUIRE(!drawable.models.empty());
                const auto playing = odl::model::Animation::bind(model_file(animation), 0, drawable.models.front());
                REQUIRE(playing);
                CHECK(playing->duration > 0.3F);
                const auto start = drawable.pose(&*playing, 0.0F);
                const auto centre = drawable.pose(&*playing, playing->duration * 0.5F);
                const auto end = drawable.pose(&*playing, playing->duration);
                CHECK(apart(drawable, centre, &start) > 0.05F);
                CHECK(apart(drawable, centre, &start) < 3.0F);
                // Looping, an animation ends in the pose it started in.
                CHECK(apart(drawable, end, &start) < 1e-3F);
            }
        }
        SUBCASE("played once, the opening of a chest starts shut and stays open") {
            const auto drawable = Drawable::build(model_file("chest.gr2"), rules, cache);
            const auto opening = odl::model::Animation::bind(model_file("ChestOpening.gr2"), 0, drawable.models.at(0));
            const auto shut = odl::model::Animation::bind(model_file("ChestReadyClosed.gr2"), 0, drawable.models.at(0));
            const auto open = odl::model::Animation::bind(model_file("ChestReadyOpen.gr2"), 0, drawable.models.at(0));
            REQUIRE(opening);
            REQUIRE(shut);
            REQUIRE(open);
            const auto start = drawable.pose(&*opening, 0.0F, 1);
            const auto end = drawable.pose(&*opening, opening->duration, 1);
            const auto later = drawable.pose(&*opening, opening->duration + 5.0F, 1);
            CHECK(apart(drawable, end, &start) > 0.2F);
            CHECK(apart(drawable, later, &end) == 0.0F);
            const auto resting_shut = drawable.pose(&*shut, 0.0F);
            const auto resting_open = drawable.pose(&*open, 0.0F);
            CHECK(apart(drawable, start, &resting_shut) < 0.01F);
            CHECK(apart(drawable, end, &resting_open) < 0.01F);
            // Looping, the opening starts a little open already.
            const auto round = drawable.pose(&*opening, 0.0F);
            CHECK(apart(drawable, round, &resting_shut) > 0.01F);
        }
        SUBCASE("a file that is only an animation holds nothing to draw") {
            const auto drawable = Drawable::build(model_file("Ghost_attack_chain1_a.GR2"), rules, cache);
            CHECK(drawable.meshes.empty());
            CHECK(drawable.models.empty());
            CHECK(!drawable.animation);
        }
        SUBCASE("a character's textures come from its file, the cape double-sided by the executable's list") {
            const auto drawable = Drawable::build(model_file("ELFArindale_basemodel.GR2"), rules, cache);
            REQUIRE(drawable.textures.size() == 8);
            CHECK(drawable.textures[0].source == Source::File);
            CHECK(drawable.textures[0].traits == odl::data::TextureTraits{odl::data::TextureTraits::DoubleSided, 0, 0});
        }
        SUBCASE("a tree takes its textures from the cache's image files") {
            const auto drawable = Drawable::build(model_file("TreeT2D.GR2"), rules, cache);
            REQUIRE(drawable.textures.size() == 5);
            for (const auto& texture : drawable.textures) {
                CAPTURE(texture.name);
                CHECK(texture.source == Source::Cache);
            }
            CHECK(drawable.textures[1].traits.has(odl::data::TextureTraits::AlphaTested));
            CHECK(drawable.textures[1].image.has_alpha);
        }
        SUBCASE("one model file in sixteen") {
            auto files = files_matching(root / "grn_model", R"(.*\.gr2)");
            std::sort(files.begin(), files.end());
            std::map<Source, std::size_t> sources;
            std::size_t meshes = 0;
            std::size_t untextured = 0;
            std::size_t batches = 0;
            std::size_t in_place = 0;
            std::size_t built = 0;
            std::size_t animated = 0;
            std::size_t moving = 0;
            std::size_t undefined_alpha = 0;
            constexpr std::size_t every = 16;
            for (std::size_t i = 0; i < files.size(); i += every) {
                CAPTURE(files[i].string());
                const auto scene = Gr2Scene::parse(read_file(files[i]));
                const auto drawable = Drawable::build(scene, rules, cache);
                ++built;
                const auto start = drawable.initial_pose();
                in_place += apart(drawable, start) < 0.01F;
                if (drawable.animation && !drawable.meshes.empty()) {
                    ++animated;
                    const float duration = drawable.animation->duration;
                    const auto end = drawable.pose(&*drawable.animation, duration);
                    CHECK(apart(drawable, end, &start) < 1e-3F);
                    bool moves = false;
                    for (const float part : {0.21F, 0.5F, 0.83F}) {
                        const auto pose = drawable.pose(&*drawable.animation, duration * part);
                        const float far = apart(drawable, pose, &start);
                        CHECK(std::isfinite(far));
                        CHECK(far < 100.0F);
                        moves = moves || far > 0.01F;
                    }
                    moving += moves;
                }
                for (const auto& texture : drawable.textures) {
                    ++sources[texture.source];
                    undefined_alpha += texture.alpha_is_undefined();
                    if (texture.source == Source::Missing) {
                        CHECK(texture.image.rgba.empty());
                        CHECK(texture.traits == odl::data::TextureTraits{});
                    } else {
                        CHECK(texture.image.rgba.size() == std::size_t{texture.image.width} * texture.image.height * 4);
                    }
                }
                const std::size_t first_mesh = meshes;
                for (const auto& mesh : drawable.meshes) {
                    ++meshes;
                    CAPTURE(mesh.name);
                    CHECK(mesh.model < scene.models.size());
                    bool sound = true;
                    for (const auto& vertex : drawable.skinned_vertices(start, meshes - 1 - first_mesh)) {
                        for (const float number : {vertex.position.x, vertex.position.y, vertex.position.z, vertex.normal.x,
                                                   vertex.normal.y, vertex.normal.z, vertex.texture_coordinates[0],
                                                   vertex.texture_coordinates[1]}) {
                            sound = sound && std::isfinite(number);
                        }
                        sound = sound && std::abs(vertex.position.x) < 1e5F && std::abs(vertex.position.y) < 1e5F &&
                                std::abs(vertex.position.z) < 1e5F;
                    }
                    CHECK(sound);
                    for (const auto& batch : mesh.batches) {
                        ++batches;
                        untextured += !batch.texture;
                        CHECK(batch.index_count % 3 == 0);
                        CHECK(std::size_t{batch.first_index} + batch.index_count <= mesh.indices.size());
                        CHECK((!batch.texture || *batch.texture < drawable.textures.size()));
                    }
                }
            }
            MESSAGE(built << " files: " << meshes << " meshes, " << batches << " batches, " << untextured
                          << " without a texture; textures: " << sources[Source::File] << " in files, "
                          << sources[Source::Cache] << " loose, " << sources[Source::Missing] << " missing, "
                          << undefined_alpha << " of undefined alpha; " << in_place << " files in bind pose; "
                          << animated << " models with an animation of their own, " << moving << " that it moves");
            CHECK(built > 300);
            CHECK(meshes > 400);
            CHECK(sources[Source::File] > 200);
            CHECK(sources[Source::Cache] > 20);
            CHECK(sources[Source::Missing] * 10 < sources[Source::File]);
            CHECK(untextured * 4 < batches);
            // Most models start their animation in their bind pose.
            CHECK(in_place * 10 > built * 8);
            CHECK(animated > 100);
            CHECK(moving > 10);
        }
    }
}

#include "game_data.h"
#include "installs.h"

#include "engine/data/body_table.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/segment_table.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/io.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_lighting.h"
#include "engine/formats/level_navigation.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/level_textures.h"
#include "engine/formats/image.h"
#include "engine/formats/rgb565.h"
#include "engine/formats/string_table.h"
#include "engine/level/creatures.h"
#include "engine/level/doors.h"
#include "engine/level/floor.h"
#include "engine/level/fog.h"
#include "engine/level/items.h"
#include "engine/level/level_mesh.h"
#include "engine/level/lighting.h"
#include "engine/level/moving_light.h"
#include "engine/level/props.h"
#include "engine/simulation/walking.h"
#include "engine/level/water.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <numbers>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace odl::formats;

namespace {

bool faces_use_existing_textures(const LevelBsp& bsp, const LevelTextures& textures) {
    constexpr std::uint32_t flags_in_use = 0x1000 | 0x8000 | 0x20000;
    bool valid = true;
    for (const auto& info : bsp.texture_infos) {
        valid &= info.flags == 0;
        if (info.has_texture()) {
            valid &= info.texture_index() < textures.textures.size() && (info.texture_flags() & ~flags_in_use) == 0;
        } else {
            valid &= info.texture == -1;
        }
    }
    return valid;
}

// The lightmap rectangle the level compiler lays over a face: a grid of 64 units on two
// coordinate axes, one sample wider than the face on every side.
LevelLightmaps::FaceLightmap compiled_lightmap(const LevelBsp& bsp, const LevelBsp::Face& face) {
    const auto axes = lightmap_axes(bsp.planes[face.plane]);
    const auto corners = bsp.face_vertices(face);
    const auto span_along = [&](int axis) {
        float low = INFINITY;
        float high = -INFINITY;
        for (const auto& corner : corners) {
            const float value = axis == 0 ? corner.x : axis == 1 ? corner.y : corner.z;
            low = std::min(low, value);
            high = std::max(high, value);
        }
        const auto first = static_cast<std::int32_t>(std::floor(low / 64)) * 64 - 64;
        const auto last = static_cast<std::int32_t>(std::ceil(high / 64)) * 64 + 64;
        return std::pair{first, (last - first) / 64 + 1};
    };
    LevelLightmaps::FaceLightmap lightmap;
    std::tie(lightmap.s_min, lightmap.width) = span_along(axes.s);
    std::tie(lightmap.t_min, lightmap.height) = span_along(axes.t);
    return lightmap;
}

struct LightmapTally {
    std::size_t lit = 0;
    std::size_t as_compiled = 0;
};

LightmapTally tally_lightmaps(const LevelBsp& bsp, const LevelLightmaps& lightmaps) {
    LightmapTally tally;
    for (std::size_t i = 0; i < bsp.faces.size(); ++i) {
        const auto& stored = lightmaps.faces[i];
        if (!stored.lit()) {
            continue;
        }
        ++tally.lit;
        const auto expected = compiled_lightmap(bsp, bsp.faces[i]);
        tally.as_compiled += stored.s_min == expected.s_min && stored.t_min == expected.t_min && stored.width == expected.width &&
                             stored.height == expected.height;
    }
    return tally;
}

struct LightTally {
    std::size_t lit = 0;
    std::size_t found_in_the_lightmap = 0;
    std::size_t with_a_sample_to_spare = 0;
};

// Looks for the samples of every wall in the mesh's lightmap, at the lightmap coordinates of its
// vertices. The mesh has the walls of each model by texture, in the order of the level's faces.
LightTally tally_light(const LevelBsp& bsp, const LevelLightmaps& lightmaps, const odl::level::LevelMesh& mesh) {
    constexpr float close = 0.01F;
    LightTally tally;
    std::size_t vertex = 0;
    for (const auto& model : bsp.models) {
        std::map<std::uint32_t, std::vector<std::size_t>> by_texture;
        for (std::size_t i = 0; i < model.face_count; ++i) {
            const auto& info = bsp.texture_infos[bsp.faces[model.first_face + i].texture_info];
            if (info.has_texture() && (info.texture_flags() & odl::level::liquid_flags) == 0) {
                by_texture[static_cast<std::uint32_t>(info.texture_index())].push_back(model.first_face + i);
            }
        }
        for (const auto& [texture, faces] : by_texture) {
            for (const auto index : faces) {
                const auto& face = bsp.faces[index];
                const auto& stored = lightmaps.faces[index];
                const auto first = vertex;
                vertex += face.edge_count;
                if (!stored.lit()) {
                    continue;
                }
                ++tally.lit;
                const auto axes = lightmap_axes(bsp.planes[face.plane]);
                const std::array<float, 2> size{static_cast<float>(stored.width), static_cast<float>(stored.height)};
                const auto among_its_samples = [&](const Vec3& corner) {
                    const auto along = [&](int axis) {
                        return axis == 0 ? corner.x : axis == 1 ? corner.y : corner.z;
                    };
                    return std::array{(along(axes.s) - static_cast<float>(stored.s_min)) / 64,
                                      (along(axes.t) - static_cast<float>(stored.t_min)) / 64};
                };
                const auto start = among_its_samples(mesh.vertices[first].position);
                const auto& first_laid = mesh.vertices[first].lightmap_coordinates;
                const std::array<float, 2> patch{std::round(first_laid[0] - start[0]),
                                                 std::round(first_laid[1] - start[1])};
                bool found = patch[0] >= 0 && patch[1] >= 0 &&
                             patch[0] + size[0] <= static_cast<float>(mesh.lightmap.width) &&
                             patch[1] + size[1] <= static_cast<float>(mesh.lightmap.height);
                bool spare = true;
                for (std::size_t corner = first; corner < vertex; ++corner) {
                    const auto at = among_its_samples(mesh.vertices[corner].position);
                    const auto& laid = mesh.vertices[corner].lightmap_coordinates;
                    for (std::size_t axis = 0; axis < 2; ++axis) {
                        found &= std::abs(laid[axis] - patch[axis] - at[axis]) < close;
                        spare &= at[axis] >= 1 - close && at[axis] <= size[axis] - 2 + close;
                    }
                }
                const auto samples = lightmaps.samples_of(stored);
                const auto width = static_cast<std::size_t>(stored.width);
                for (std::size_t sample = 0; found && sample < samples.size(); ++sample) {
                    const auto x = static_cast<std::size_t>(patch[0]) + sample % width;
                    const auto y = static_cast<std::size_t>(patch[1]) + sample / width;
                    const auto colour = rgb565_to_rgb888(odl::level::brightened(samples[sample]));
                    const auto* texel = &mesh.lightmap.rgba[(y * mesh.lightmap.width + x) * 4];
                    found = std::to_integer<std::uint8_t>(texel[0]) == colour[0] &&
                            std::to_integer<std::uint8_t>(texel[1]) == colour[1] &&
                            std::to_integer<std::uint8_t>(texel[2]) == colour[2];
                }
                tally.found_in_the_lightmap += found;
                tally.with_a_sample_to_spare += spare;
            }
        }
    }
    return tally;
}

bool doors_own_the_models_after_the_first(const LevelBsp& bsp) {
    std::size_t doors = 0;
    bool valid = !bsp.models.empty() && bsp.models.front().kind == LevelBsp::Model::World && !bsp.entities.empty() &&
                 bsp.entities.front().find("classname") == "worldspawn";
    for (const auto& entity : bsp.entities) {
        if (entity.find("classname") != "func_door") {
            continue;
        }
        ++doors;
        const auto model = entity.find("model");
        const auto kind = entity.find("d6type");
        if (!model || !kind || model->size() < 2 || model->front() != '*') {
            return false;
        }
        const auto index = static_cast<std::size_t>(std::stoul(std::string(model->substr(1))));
        valid &= index >= 1 && index < bsp.models.size() && bsp.models[index].kind == std::stoul(std::string(*kind)) &&
                 (bsp.models[index].kind == LevelBsp::Model::SlidingDoor || bsp.models[index].kind == LevelBsp::Model::RotatingDoor);
    }
    return valid && doors + 1 == bsp.models.size();
}

bool inside_world_model(const LevelBsp& bsp, const Vec3& point) {
    const auto& world = bsp.models.front();
    return point.x >= world.mins.x && point.x <= world.maxs.x && point.y >= world.mins.y && point.y <= world.maxs.y &&
           point.z >= world.mins.z && point.z <= world.maxs.z;
}

bool leaves_see_themselves(const LevelBsp& bsp) {
    bool valid = true;
    // Leaf 0 is the solid leaf and has no bit of its own.
    for (std::size_t leaf = 1; leaf < bsp.leaves.size(); ++leaf) {
        if (bsp.leaves[leaf].visibility_offset != LevelBsp::Leaf::no_visibility) {
            valid &= bsp.visible_leaves(leaf)[leaf];
        }
    }
    return valid;
}

} // namespace

RELEASE_TEST_CASE("game data: the files of every level parse and agree with each other") {
    for (const auto& root : install_dirs<Release>()) {
        const auto prop_count = load_table(root, R"(d6prop\.dat)", 64).count();
        const auto monster_count = load_table(root, R"(d6mons\.dat)", MonsterRecord::size).count();
        const auto item_count = StringTable::parse(read_file(game_file(root, R"(iname\.dat)"))).entries.size();

        const auto levels = files_matching(root, R"(.*\.bsp)");
        CHECK(levels.size() >= 40);
        std::size_t objects_placed = 0;
        std::map<std::int32_t, std::size_t> leaves_by_contents;
        std::size_t marked_as_kept_to = 0;
        std::size_t kept_to = 0;
        for (const auto& path : levels) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto textures = LevelTextures::parse(read_companion(path, "twd"));
            const auto lightmaps = LevelLightmaps::parse(read_companion(path, "lf"), read_companion(path, "ls"));
            const auto lights = LevelLights::parse(read_companion(path, "lgt"), read_companion(path, "rgb"), read_companion(path, "int"));
            const auto navigation = LevelNavigation::parse(read_companion(path, "nvs"), read_companion(path, "l2n"));
            const auto objects = LevelObjects::parse(read_companion(path, "bol"));

            CHECK(faces_use_existing_textures(bsp, textures));
            CHECK(doors_own_the_models_after_the_first(bsp));
            CHECK(leaves_see_themselves(bsp));
            CHECK(static_cast<std::size_t>(bsp.models.front().visible_leaf_count) < bsp.leaves.size());
            CHECK(bsp.surface_edge_tags.size() == bsp.surface_edges.size());
            CHECK(std::all_of(bsp.faces.begin(), bsp.faces.end(), [](const auto& face) {
                return face.light_offset == -1 && face.styles == std::array<std::uint8_t, 4>{255, 255, 255, 255} && face.side <= 1;
            }));
            CHECK(std::all_of(textures.textures.begin(), textures.textures.end(), [](const auto& texture) { return texture.mips.size() == 4; }));

            REQUIRE(lightmaps.faces.size() == bsp.faces.size());
            const auto tally = tally_lightmaps(bsp, lightmaps);
            CHECK(tally.as_compiled == tally.lit);

            std::set<std::uint32_t> light_ids;
            for (const auto& light : lights.lights) {
                light_ids.insert(light.entity_id);
            }
            CHECK(light_ids.size() == lights.lights.size());
            CHECK(std::all_of(lights.lights.begin(), lights.lights.end(), [&](const auto& light) { return inside_world_model(bsp, light.position); }));

            CHECK(navigation.leaf_nodes.size() == bsp.leaves.size());
            CHECK(navigation.next_id >= navigation.nodes.size());
            CHECK(std::all_of(navigation.nodes.begin(), navigation.nodes.end(), [&](const auto& node) { return inside_world_model(bsp, node.position); }));
            for (const auto& leaf : bsp.leaves) {
                ++leaves_by_contents[leaf.contents];
            }
            const odl::simulation::Paths paths(bsp, navigation);
            for (std::size_t i = 0; i < navigation.nodes.size(); ++i) {
                if ((navigation.nodes[i].flags & 0x08) != 0) {
                    ++marked_as_kept_to;
                    kept_to += paths.kept_to(i);
                }
            }

            objects_placed += objects.objects.size();
            bool objects_fit = true;
            for (const auto& object : objects.objects) {
                const auto& position = object.position;
                objects_fit &= inside_world_model(bsp, {position.x / world_units_per_level_unit, position.y / world_units_per_level_unit,
                                                          position.z / world_units_per_level_unit});
                switch (object.kind) {
                case LevelObjects::Kind::Prop:
                    objects_fit &= object.number >= 1 && object.number <= prop_count;
                    break;
                case LevelObjects::Kind::Monster:
                    objects_fit &= object.number >= 1 && object.number <= monster_count;
                    break;
                case LevelObjects::Kind::Item:
                    objects_fit &= object.number >= 1 && object.number <= item_count;
                    break;
                default:
                    objects_fit &= static_cast<char>(object.kind) == 'B' && object.number == 0;
                }
            }
            CHECK(objects_fit);
        }
        CHECK(objects_placed > 3000);
        // No leaf is lava, and the game asks for no other liquid than water and lava.
        CHECK(leaves_by_contents[-3] == 2877);
        CHECK(leaves_by_contents[-4] == 11);
        CHECK(leaves_by_contents[-5] == 0);
        // All but one of these waypoints are in the water of one level, where the flag does not apply.
        CHECK(marked_as_kept_to == 50);
        CHECK(kept_to == 1);
    }
}

RELEASE_TEST_CASE("game data: lines around every door stop where a trace through the whole level stops them") {
    for (const auto& root : install_dirs<Release>()) {
        std::size_t lines = 0;
        std::size_t stopped = 0;
        std::size_t stopped_by_a_door = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto doors = odl::level::doors_of(bsp);
            std::vector<float> positions;
            for (const auto& door : doors) {
                positions.push_back(door.open_at * 0.4F);
            }
            const auto placements = odl::level::placements(bsp, doors, positions);
            auto walls = bsp;
            walls.models.resize(1);
            odl::level::NearbyTrace nearby(bsp, placements);
            std::minstd_rand random;
            const auto within = [&](float reach) {
                return std::uniform_real_distribution<float>(-reach, reach)(random);
            };
            for (const auto& door : doors) {
                const auto& model = bsp.models[door.model];
                const auto at = placements[door.model].to_world((model.mins + model.maxs) * 0.5F);
                for (int line = 0; line < 200; ++line) {
                    const Vec3 from = at + Vec3{within(90.0F), within(90.0F), within(90.0F)};
                    const Vec3 to = from + Vec3{within(40.0F), within(40.0F), within(40.0F)};
                    const auto end = nearby(from, to);
                    REQUIRE(end == odl::level::trace(bsp, from, to, placements));
                    ++lines;
                    stopped += end == to ? 0 : 1;
                    stopped_by_a_door += end == odl::level::trace(walls, from, to) ? 0 : 1;
                }
            }
        }
        CHECK(lines > 90'000);
        CHECK(stopped > lines / 10);
        CHECK(stopped_by_a_door > lines / 100);
    }
}

RELEASE_TEST_CASE("game data: the doors of every level are those of its models, and rotate so that they stay out of "
                  "rock") {
    for (const auto& root : install_dirs<Release>()) {
        std::size_t sliding = 0;
        std::size_t turning = 0;
        std::size_t without_end = 0;
        std::size_t into_rock = 0;
        std::size_t into_rock_the_other_way = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto doors = odl::level::doors_of(bsp);
            CHECK(doors.size() + 1 == bsp.models.size());
            auto walls = bsp;
            walls.models.resize(1);
            std::set<std::uint32_t> ids;
            for (const auto& door : doors) {
                const auto& model = bsp.models[door.model];
                CHECK(ids.insert(door.id).second);
                CHECK(static_cast<std::uint32_t>(door.kind) == model.kind);
                CHECK(model.origin == Vec3{});
                CHECK(door.open_at == std::round(door.open_at));
                sliding += door.kind == odl::level::Door::Kind::Sliding;
                turning += door.kind == odl::level::Door::Kind::Rotating;
                without_end += door.rotates_endlessly();
                if (door.kind != odl::level::Door::Kind::Rotating || door.rotates_endlessly()) {
                    continue;
                }
                const Vec3 centre{(model.mins.x + model.maxs.x) / 2, (model.mins.y + model.maxs.y) / 2,
                                  (model.mins.z + model.maxs.z) / 2};
                const auto in_rock = [&](float place) {
                    const auto placement = door.placement(place);
                    for (const float x : {model.mins.x, model.maxs.x}) {
                        for (const float y : {model.mins.y, model.maxs.y}) {
                            for (const float z : {model.mins.z, model.maxs.z}) {
                                const Vec3 inside{(x + centre.x) / 2, (y + centre.y) / 2, (z + centre.z) / 2};
                                const auto there = placement.to_world(inside);
                                if (!odl::level::has_line_of_sight(walls, there, there)) {
                                    return true;
                                }
                            }
                        }
                    }
                    return false;
                };
                into_rock += in_rock(door.open_at);
                into_rock_the_other_way += in_rock(-door.open_at);
            }
        }
        CHECK(sliding == 322);
        CHECK(turning == 171);
        CHECK(without_end == 2);
        // A door rotated the other way about its hinge would open into the rock beside it far
        // more often.
        CHECK(into_rock < 10);
        CHECK(into_rock_the_other_way > 90);
    }
}

RELEASE_TEST_CASE("game data: the walls of every level make a mesh, textured and lit as the game draws them") {
    constexpr float close = 0.02F;
    const auto is_integer = [](float number) { return std::abs(number - std::round(number)) < close; };
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        std::size_t drawn = 0;
        std::size_t liquid = 0;
        std::size_t untextured = 0;
        std::size_t door_faces = 0;
        std::size_t door_faces_fitted = 0;
        std::size_t windows = 0;
        std::size_t windows_fitted = 0;
        std::size_t lit = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto textures = LevelTextures::parse(read_companion(path, "twd")).textures;
            const auto lightmaps = LevelLightmaps::parse(read_companion(path, "lf"), read_companion(path, "ls"));
            std::vector<std::uint32_t> sizes;
            for (const auto& texture : textures) {
                sizes.push_back(texture.size);
                const auto images = odl::level::images(texture);
                CHECK(images.size() == 4);
                CHECK(images.back().width == texture.size / 8);
            }

            const auto mesh = odl::level::LevelMesh::build(bsp, sizes, &lightmaps);
            REQUIRE(mesh.drawn_faces + mesh.liquid_faces + mesh.faces_without_texture == bsp.faces.size());
            CHECK(mesh.faces_with_too_large_a_lightmap == 0);
            drawn += mesh.drawn_faces;

            // Every wall has samples and lies at least one sample inside its lightmap rectangle on every side, so
            // that bilinear filtering reads nothing of the neighbouring lightmaps.
            const auto light = tally_light(bsp, lightmaps, mesh);
            CHECK(light.lit == mesh.drawn_faces);
            CHECK(light.found_in_the_lightmap == light.lit);
            CHECK(light.with_a_sample_to_spare == light.lit);
            lit += light.lit;
            // The largest texture dimension every Vulkan device supports.
            CHECK(mesh.lightmap.width <= 4096);
            CHECK(mesh.lightmap.height <= 4096);
            CHECK(mesh.lightmap.rgba.size() == std::size_t{mesh.lightmap.width} * mesh.lightmap.height * 4);
            liquid += mesh.liquid_faces;
            untextured += mesh.faces_without_texture;

            std::size_t corners = 0;
            std::size_t batched = 0;
            for (const auto& batch : mesh.batches) {
                CHECK(batch.first_index == batched);
                CHECK(batch.index_count % 3 == 0);
                CHECK(batch.model < bsp.models.size());
                CHECK(batch.texture < textures.size());
                batched += batch.index_count;
            }
            CHECK(batched == mesh.first_water_index);
            CHECK(batched + mesh.water_index_count == mesh.indices.size());
            CHECK(mesh.indices.size() == 3 * (mesh.vertices.size() - 2 * (mesh.drawn_faces + mesh.water_faces)));
            CHECK(std::all_of(mesh.indices.begin(), mesh.indices.end(),
                              [&](std::uint32_t index) { return index < mesh.vertices.size(); }));
            CHECK(std::all_of(mesh.vertices.begin(), mesh.vertices.end(), [](const odl::level::Vertex& vertex) {
                return std::isfinite(vertex.texture_coordinates[0]) && std::isfinite(vertex.texture_coordinates[1]);
            }));

            // A door leaf as high as its texture shows the texture from its top to its bottom,
            // and a window with a stretched texture shows it once.
            for (std::size_t number = 0; number < bsp.models.size(); ++number) {
                const auto& model = bsp.models[number];
                for (std::size_t i = 0; i < model.face_count; ++i) {
                    const auto& face = bsp.faces[model.first_face + i];
                    const auto& info = bsp.texture_infos[face.texture_info];
                    if (!info.has_texture()) {
                        continue;
                    }
                    std::array<float, 2> lowest{1e30F, 1e30F};
                    std::array<float, 2> highest{-1e30F, -1e30F};
                    for (const auto& corner : bsp.face_vertices(face)) {
                        const auto at = odl::level::texture_coordinates(info, corner, sizes[info.texture_index()]);
                        for (std::size_t axis = 0; axis < 2; ++axis) {
                            lowest[axis] = std::min(lowest[axis], at[axis]);
                            highest[axis] = std::max(highest[axis], at[axis]);
                        }
                    }
                    const std::array<float, 2> extent{highest[0] - lowest[0], highest[1] - lowest[1]};
                    corners += face.edge_count;
                    if ((info.texture_flags() & odl::level::stretched_flag) != 0 && extent[0] > 0.5F && extent[1] > 0.5F) {
                        ++windows;
                        windows_fitted += std::abs(extent[0] - 1.0F) < close && std::abs(extent[1] - 1.0F) < close &&
                                          is_integer(lowest[0]) && is_integer(lowest[1]);
                    }
                    if (number != 0 && std::abs(extent[1] - 1.0F) < close && extent[0] >= 0.2F) {
                        ++door_faces;
                        door_faces_fitted += is_integer(lowest[1]);
                    }
                }
            }
            CHECK(corners >= mesh.vertices.size());
        }
        CHECK(drawn > 490000);
        CHECK(lit == drawn);
        CHECK(liquid == 7530);
        CHECK(untextured > 3000);
        CHECK(door_faces > 300);
        CHECK(door_faces_fitted * 5 > door_faces * 4);
        CHECK(windows == 10);
        CHECK(windows_fitted == windows);
    }
}

RELEASE_TEST_CASE("game data: every level lies in a fog that its segments set, and the player's light finds room in "
                  "it") {
    using odl::data::SegmentTable;
    using odl::formats::Vec3;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = SegmentTable::parse(read_file(imported_from(root) / SegmentTable::file_name));
        const auto wall_end = steam ? odl::level::WallFogEnd::AsSet : odl::level::WallFogEnd::ByViewDistance;
        const auto& players = steam ? odl::level::steam_player_light : odl::level::collectors_player_light;

        std::size_t levels_in_fog = 0;
        using Ranges = std::array<long, 4>;
        std::set<Ranges> fogs_of_closed_levels;
        std::set<Ranges> fogs_under_the_sky;
        std::size_t lights = 0;
        std::size_t stopped_short = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto name = lower(path.stem().string());

            bool in_fog = false;
            for (const auto& segment : table.segments) {
                for (std::size_t i = 0; i < segment.levels.size(); ++i) {
                    if (lower(segment.levels[i].name) != name) {
                        continue;
                    }
                    in_fog = true;
                    const auto& settings = segment.settings_on(i + 1);
                    const auto fog = odl::level::fog_of(settings, {}, wall_end);
                    CHECK(fog.wall_end > fog.wall_start);
                    CHECK(fog.end > fog.start);
                    // Black for the closed levels; the others take the colour of the sky.
                    REQUIRE(settings.fog_colour < table.fog_colours.size());
                    const auto& colour = table.fog_colours[settings.fog_colour];
                    const bool closed = settings.fog_colour == 2;
                    CHECK((colour.at(1.0F) == odl::data::FogColour::Rgb{0, 0, 0}) == closed);
                    (closed ? fogs_of_closed_levels : fogs_under_the_sky)
                        .insert({std::lround(fog.wall_start), std::lround(fog.wall_end), std::lround(fog.start),
                                 std::lround(fog.end)});
                }
            }
            levels_in_fog += in_fog ? 1 : 0;

            // A player at each waypoint, which is where the light starts from, facing each of four headings.
            const auto navigation = LevelNavigation::parse(read_companion(path, "nvs"), read_companion(path, "l2n"));
            for (const auto& node : navigation.nodes) {
                const Vec3 feet{node.position.x, node.position.y - 64.0F, node.position.z};
                for (int quarter = 0; quarter < 4; ++quarter) {
                    const float heading = static_cast<float>(quarter) * std::numbers::pi_v<float> / 2.0F;
                    const auto light = players.on_walls(bsp, feet, heading, 0);
                    const float gone =
                        std::hypot(light.position.x - node.position.x, light.position.z - node.position.z);
                    CHECK(light.position.y == node.position.y);
                    CHECK(gone <= 80.001F);
                    ++lights;
                    stopped_short += gone < 79.999F ? 1 : 0;
                }
                const auto over_the_head = players.on_objects(bsp, feet, node.position);
                CHECK(over_the_head.special);
                CHECK(over_the_head.position.y <= feet.y + 1766.0F / 16.0F + 0.001F);
                CHECK(over_the_head.position.y >= feet.y + 32.0F);
            }
        }
        // Start and end in level units, of the walls and then of everything else. The Collector's
        // Edition ends the walls' fog by the view distance, which is short in some segments.
        if (steam) {
            CHECK(fogs_of_closed_levels == std::set<Ranges>{{640, 2000, 640, 2048}, {2560, 4095, 2560, 5136}});
            CHECK(fogs_under_the_sky == std::set<Ranges>{{960, 4000, 896, 4096}, {1920, 8000, 1920, 8192}});
        } else {
            CHECK(fogs_of_closed_levels == std::set<Ranges>{{640, 2106, 774, 2074},
                                                            {2560, 2808, 2560, 5136},
                                                            {2560, 3042, 2560, 5136},
                                                            {2560, 3744, 2560, 5136}});
            CHECK(fogs_under_the_sky ==
                  std::set<Ranges>{{960, 3082, 896, 3142}, {960, 4110, 896, 3142}, {2560, 7488, 2560, 8298}});
        }
        CHECK(levels_in_fog == (steam ? 40 : 39));
        CHECK(lights == (steam ? 31300 : 31172));
        CHECK(stopped_short == 2302);
    }
}

RELEASE_TEST_CASE("game data: every level's water is half its liquid faces, lit, with a reflection texture its segment "
                  "names") {
    using odl::data::SegmentTable;
    using odl::level::WaveBumpMap;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto table = SegmentTable::parse(read_file(imported_from(root) / SegmentTable::file_name));
        const auto water_directory = find_file_ignoring_case(root, "waterart");
        REQUIRE(water_directory.has_value());
        const auto image_file = [&](const std::string& name) {
            const auto path = find_file_ignoring_case(*water_directory, name);
            REQUIRE(path.has_value());
            return read_file(*path);
        };

        const auto waves = WaveBumpMap::from_heights(read_indexed_bmp(image_file("WaterbumpB01.bmp")));
        CHECK(waves.width == 512);
        CHECK(waves.height == 512);
        // The heights fall gently enough that no difference wraps around.
        const auto steepest = std::ranges::max(waves.slopes, {}, [](std::int8_t slope) { return std::abs(slope); });
        CHECK(std::abs(steepest) == 89);

        std::size_t water = 0;
        std::size_t upright = 0;
        std::size_t sloping = 0;
        std::map<std::string, std::size_t> by_image;
        std::set<std::string> levels_with_water;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto lightmaps = LevelLightmaps::parse(read_companion(path, "lf"), read_companion(path, "ls"));
            std::vector<std::uint32_t> sizes;
            for (const auto& texture : LevelTextures::parse(read_companion(path, "twd")).textures) {
                sizes.push_back(texture.size);
            }
            const auto mesh = odl::level::LevelMesh::build(bsp, sizes, &lightmaps);
            CHECK(mesh.water_faces * 2 == mesh.liquid_faces);
            if (mesh.water_faces == 0) {
                CHECK(mesh.water_index_count == 0);
                continue;
            }

            // All the water is in the level's first model, which no door moves.
            REQUIRE(!bsp.models.empty());
            std::size_t triangles = 0;
            std::size_t faces = 0;
            for (std::size_t i = 0; i < bsp.models.front().face_count; ++i) {
                const auto index = bsp.models.front().first_face + i;
                const auto& face = bsp.faces[index];
                const auto& info = bsp.texture_infos[face.texture_info];
                if (!info.has_texture() || (info.texture_flags() & odl::level::liquid_flags) == 0) {
                    continue;
                }
                CHECK((info.texture_flags() & odl::level::liquid_flags) == odl::level::water_flag);
                CHECK(lightmaps.faces[index].lit());
                if (face.side != 0) {
                    continue;
                }
                ++faces;
                triangles += face.edge_count - 2;
                const auto& normal = bsp.planes[face.plane].normal;
                upright += normal.y == 0.0F ? 1 : 0;
                sloping += normal.y != 0.0F && normal.y != 1.0F ? 1 : 0;
            }
            CHECK(faces == mesh.water_faces);
            CHECK(mesh.water_index_count == triangles * 3);
            for (std::size_t i = 0; i < mesh.water_index_count; ++i) {
                const auto& corner = mesh.vertices[mesh.indices[mesh.first_water_index + i]];
                CHECK(corner.texture_coordinates[0] == corner.position.x / 1024);
                CHECK(corner.texture_coordinates[1] == corner.position.z / 1024);
                CHECK(corner.lightmap_coordinates[0] >= 0.0F);
                CHECK(corner.lightmap_coordinates[1] >= 0.0F);
                CHECK(corner.lightmap_coordinates[0] <= static_cast<float>(mesh.lightmap.width));
                CHECK(corner.lightmap_coordinates[1] <= static_cast<float>(mesh.lightmap.height));
            }
            water += mesh.water_faces;

            const auto name = lower(path.stem().string());
            levels_with_water.insert(name);
            std::set<std::string> mirrored;
            for (const auto& segment : table.segments) {
                const bool holds_it = std::ranges::any_of(
                    segment.levels, [&](const odl::data::SegmentLevel& level) { return lower(level.name) == name; });
                if (holds_it) {
                    REQUIRE(segment.settings.has_value());
                    mirrored.insert(segment.settings->water_texture);
                }
            }
            // Whichever of its segments the player is in, the level's water reflects the same texture.
            REQUIRE(mirrored.size() == 1);
            CHECK(!mirrored.begin()->empty());
            by_image[*mirrored.begin()] += mesh.water_faces;
        }
        CHECK(water == 3765);
        CHECK(upright == 15);
        CHECK(sloping == 6);
        CHECK(levels_with_water.size() == 13);
        CHECK(by_image == std::map<std::string, std::size_t>{
                                {"lavawater00.bmp", 1054}, {"poolwater00.bmp", 265}, {"sewerceilingB01.bmp", 2446}});

        // Each reflection texture has an alpha channel of its own.
        for (const auto& name : {"lavawater00.bmp", "poolwater00.bmp", "sewerceilingB01.bmp", "skywrapE.bmp"}) {
            CAPTURE(name);
            const auto image = read_bmp_with_alpha(image_file(name));
            CHECK(image.has_alpha);
            CHECK(image.height == 512);
            CHECK(image.width == (std::string_view(name) == "skywrapE.bmp" ? 1024 : 512));
        }
    }
}

RELEASE_TEST_CASE("game data: the props of every level are made of models the game has") {
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        std::size_t props = 0;
        std::size_t hidden = 0;
        std::size_t switched_off = 0;
        std::size_t tilted = 0;
        std::set<std::size_t> models;
        std::set<std::size_t> models_of_the_blank_level;
        for (const auto& path : files_matching(root, R"(.*\.bol)")) {
            CAPTURE(path.string());
            const auto objects = LevelObjects::parse(read_file(path));
            const auto placed = odl::level::placed_props(objects, kinds, table, LevelBsp{});
            CHECK(placed.refused == 0);
            CHECK(placed.without_model == 0);
            // A level of the Steam release alone, most of whose props are of models it has no files for.
            auto& its_models = path.stem() == "BSP_BLANK" ? models_of_the_blank_level : models;
            for (const auto& prop : placed.props) {
                its_models.insert(prop.model);
                hidden += prop.hidden;
                switched_off += (PropRecord::parse(kinds.record(prop.kind)).flags & PropRecord::StartsOff) != 0;
            }
            for (const auto& object : objects.objects) {
                if (object.kind == LevelObjects::Kind::Prop) {
                    const auto& angles = object.angles;
                    tilted += angles.x != 0.0F || angles.z != 0.0F;
                    CHECK((angles.x == std::trunc(angles.x) && angles.y == std::trunc(angles.y) && angles.z == std::trunc(angles.z)));
                }
            }
            props += placed.props.size();
        }
        const auto has_file = [&](std::size_t number) {
            return find_file_ignoring_case(*folder, ModelTable::opened_file(table.models[number].file)).has_value();
        };
        CHECK(std::all_of(models.begin(), models.end(), has_file));
        CHECK(std::count_if(models_of_the_blank_level.begin(), models_of_the_blank_level.end(), has_file) ==
              (steam ? 1 : 0));
        CHECK(models_of_the_blank_level.size() == (steam ? 12 : 0));
        CHECK(props == (steam ? 3740 : 3650));
        // 79 are hidden by their records, and the others because their kinds start switched off.
        CHECK(hidden == 362);
        CHECK(switched_off == 283);
        CHECK(tilted == 120);
    }
}

RELEASE_TEST_CASE("game data: the props of a level that the game sets down come to rest on its floors") {
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto table = ModelTable::parse(read_file(imported_from(root) / ModelTable::file_name));
        const auto kinds = RecordTable::parse(read_file(root / "D6PROP.DAT"), PropRecord::size);
        constexpr std::uint32_t raised_once_it_is_set_down = 0x2000000;
        std::size_t raised_once_set_down = 0;
        std::size_t of_such_a_kind = 0;
        std::size_t kept_in_place = 0;
        std::size_t in_the_solid = 0;
        std::size_t set_down = 0;
        std::size_t at_rest_as_stored = 0;
        std::size_t lowered_by_a_unit = 0;
        std::size_t raised = 0;
        std::size_t moved_aside = 0;
        float farthest_fall = 0.0F;
        float farthest_rise = 0.0F;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto objects_path = find_file_ignoring_case(path.parent_path(), path.stem().string() + ".bol");
            if (!objects_path) {
                continue;
            }
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto objects = LevelObjects::parse(read_file(*objects_path));
            const auto stored = odl::level::placed_props(objects, kinds, table, LevelBsp{});
            const auto placed = odl::level::placed_props(objects, kinds, table, bsp);
            REQUIRE(placed.props.size() == stored.props.size());
            CHECK(stored.set_down == 0);
            set_down += placed.set_down;
            auto prop = placed.props.begin();
            for (const auto& object : objects.objects) {
                if (object.kind != LevelObjects::Kind::Prop) {
                    continue;
                }
                REQUIRE(prop != placed.props.end());
                const auto& at = prop++->position;
                const auto kind = PropRecord::parse(kinds.record(object.number));
                raised_once_set_down += (kind.flags & raised_once_it_is_set_down) != 0;
                if ((kind.flags & PropRecord::Grounded) == 0) {
                    CHECK(at == object.position);
                    continue;
                }
                ++of_such_a_kind;
                constexpr float units = odl::level::world_units_per_level_unit;
                const bool open = odl::level::in_open_space(
                    bsp, {object.position.x / units, object.position.y / units, object.position.z / units});
                if ((object.options[3] & odl::level::prop_keeps_its_place) != 0) {
                    ++kept_in_place;
                    CHECK(at == object.position);
                } else if (!open) {
                    ++in_the_solid;
                    CHECK(at == object.position);
                } else if (at == object.position) {
                    ++at_rest_as_stored;
                } else {
                    moved_aside += at.x != object.position.x || at.z != object.position.z;
                    lowered_by_a_unit += object.position.y - at.y > units;
                    raised += at.y > object.position.y;
                    farthest_fall = std::max(farthest_fall, object.position.y - at.y);
                    farthest_rise = std::max(farthest_rise, at.y - object.position.y);
                }
            }
        }
        // No level has a prop with the flag that makes the game raise it after setting it down.
        CHECK(raised_once_set_down == 0);
        CHECK(of_such_a_kind == (steam ? 1948 : 1875));
        CHECK(kept_in_place == 15);
        CHECK(in_the_solid == (steam ? 530 : 502));
        // Every other one has a floor under it.
        CHECK(set_down == of_such_a_kind - kept_in_place - in_the_solid);
        // Most are stored exactly where the game leaves them.
        CHECK(at_rest_as_stored == (steam ? 1100 : 1082));
        CHECK(raised == 76);
        CHECK(farthest_rise < 0.001F);
        CHECK(moved_aside == 0);
        // More than a level unit over the floor: crates, chests and furniture for the most part.
        CHECK(lowered_by_a_unit == (steam ? 151 : 130));
        CHECK(farthest_fall == doctest::Approx(steam ? 1927.0F : 512.0F).epsilon(0.001));
    }
}

RELEASE_TEST_CASE("game data: every level's monsters are placed where the game sets them down, and its items lie as "
                  "stored") {
    using odl::data::BodyTable;
    using odl::data::ItemModelTable;
    using odl::data::ItemTable;
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto item_models = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        std::size_t made = 0;
        std::size_t unseen = 0;
        std::size_t hiding = 0;
        std::size_t keep_their_place = 0;
        std::size_t moved_aside = 0;
        std::size_t raised = 0;
        std::size_t lowered = 0;
        std::size_t turned = 0;
        float farthest_aside = 0.0F;
        float farthest_rise = 0.0F;
        float farthest_fall = 0.0F;
        std::set<std::size_t> body_types_made;
        std::size_t ground_count = 0;
        std::set<std::size_t> models_lain_as;
        std::map<std::uint16_t, std::size_t> emitters_of_items;
        std::size_t smoking_by_their_records = 0;
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto objects_path = find_file_ignoring_case(path.parent_path(), path.stem().string() + ".bol");
            if (!objects_path) {
                continue;
            }
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto objects = LevelObjects::parse(read_file(*objects_path));
            const auto placed = odl::level::placed_creatures(objects, monsters, bodies, bsp, false);
            CHECK(placed.refused == 0);
            const auto resting = odl::level::resting_position_in(bsp);
            auto creature = placed.creatures.begin();
            for (const auto& object : objects.objects) {
                if (object.kind != LevelObjects::Kind::Monster) {
                    continue;
                }
                REQUIRE(creature != placed.creatures.end());
                ++made;
                unseen += creature->unseen;
                hiding += creature->hides;
                CHECK(!creature->dead);
                body_types_made.insert(creature->body_type);
                turned += creature->heading != 0.0F;
                if ((object.options[0] & odl::level::KeepsPosition) != 0) {
                    ++keep_their_place;
                    CHECK(creature->position == object.position);
                } else {
                    // Every other one has a resting position, and once there it stays there.
                    const auto rest = resting(object.position);
                    REQUIRE(rest);
                    CHECK(creature->position == *rest);
                    const float aside = std::max(std::abs(rest->x - object.position.x),
                                                 std::abs(rest->z - object.position.z));
                    moved_aside += aside != 0.0F;
                    farthest_aside = std::max(farthest_aside, aside);
                    raised += rest->y > object.position.y;
                    lowered += rest->y < object.position.y;
                    farthest_rise = std::max(farthest_rise, rest->y - object.position.y);
                    farthest_fall = std::max(farthest_fall, object.position.y - rest->y);
                    const auto again = resting(*rest);
                    REQUIRE(again);
                    CHECK(again->x == rest->x);
                    CHECK(again->z == rest->z);
                    CHECK(again->y == doctest::Approx(rest->y).epsilon(0.0001));
                }
                ++creature;
            }
            CHECK(creature == placed.creatures.end());

            const auto its_items = odl::level::placed_items(objects, items, item_models);
            CHECK(its_items.refused == 0);
            CHECK(its_items.without_model == 0);
            auto item = its_items.items.begin();
            for (const auto& object : objects.objects) {
                if (object.kind != LevelObjects::Kind::Item) {
                    continue;
                }
                REQUIRE(item != its_items.items.end());
                ++ground_count;
                models_lain_as.insert(item->model);
                if (item->emitter) {
                    ++emitters_of_items[item->emitter->textures[0].value_or(0)];
                }
                smoking_by_their_records += (object.options[0] & odl::level::item_smokes) != 0;
                CHECK(item->position == object.position);
                CHECK(item->angles == object.angles);
                ++item;
            }
        }
        CHECK(made == (steam ? 256 : 254));
        CHECK(unseen == 0);
        CHECK(hiding == 8);
        CHECK(keep_their_place == 14);
        // Most are stored slightly above the floor. Those stored in solid geometry are moved out: a few sideways out
        // of a wall, the others upwards, six of them from deep under a church's floor.
        CHECK(moved_aside == 3);
        CHECK(raised == 21);
        CHECK(lowered == 207);
        CHECK(turned == (steam ? 139 : 138));
        CHECK(farthest_aside == doctest::Approx(204.8F));
        CHECK(farthest_rise == doctest::Approx(1585.0F).epsilon(0.001));
        CHECK(farthest_fall == doctest::Approx(7358.76F).epsilon(0.001));
        CHECK(body_types_made.size() == 74);
        CHECK(ground_count == (steam ? 40 : 33));
        // By their texture: blue stars over keys, gems and the like, and the smoke of the one
        // crystal whose record asks for it.
        CHECK(emitters_of_items == std::map<std::uint16_t, std::size_t>{{107, 14}, {128, 1}});
        CHECK(smoking_by_their_records == 1);
        CHECK(models_lain_as.size() == (steam ? 30 : 23));
        const auto body_type_has_a_file = [&](std::size_t body_type) {
            const auto& file = bodies.body_type(body_type).model.file;
            return !file.empty() && find_file_ignoring_case(*folder, ModelTable::opened_file(file)).has_value();
        };
        CHECK(std::all_of(body_types_made.begin(), body_types_made.end(), body_type_has_a_file));
        const auto item_model_has_a_file = [&](std::size_t model) {
            return find_file_ignoring_case(*folder, ModelTable::opened_file(item_models.find(model)->file))
                .has_value();
        };
        CHECK(std::all_of(models_lain_as.begin(), models_lain_as.end(), item_model_has_a_file));
    }
}

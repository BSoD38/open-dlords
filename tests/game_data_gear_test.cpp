#include "game_data.h"
#include "installs.h"

#include "engine/data/action_table.h"
#include "engine/data/attachment_table.h"
#include "engine/data/body_table.h"
#include "engine/data/character.h"
#include "engine/data/item_model_table.h"
#include "engine/data/item_table.h"
#include "engine/data/model_table.h"
#include "engine/data/texture_rules.h"
#include "engine/formats/data_tables.h"
#include "engine/formats/gr2_scene.h"
#include "engine/formats/io.h"
#include "engine/formats/level_bsp.h"
#include "engine/formats/level_objects.h"
#include "engine/formats/image.h"
#include "engine/formats/terrain_files.h"
#include "engine/simulation/creature_animation.h"
#include "engine/level/creatures.h"
#include "engine/level/gear.h"
#include "engine/level/props.h"
#include "engine/model/animation.h"
#include "engine/model/drawable.h"
#include "engine/model/world_transform.h"
#include "engine/terrain/scenery.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace odl::formats;

RELEASE_TEST_CASE("game data: the imported item models name files of the game and cover the models of its items") {
    using odl::data::ItemModelTable;
    using odl::data::ItemTable;
    using odl::data::ModelTable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto table = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        REQUIRE(table.models.size() == 1216);
        CHECK(table.find(0) == nullptr);
        CHECK(table.models[0].file.empty());
        CHECK(table.find(1216) == nullptr);

        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);
        std::size_t without_a_model = 0;
        std::size_t without_a_file = 0;
        float smallest = std::numeric_limits<float>::max();
        float largest = 0.0F;
        for (std::size_t number = 1; number < table.models.size(); ++number) {
            const auto* model = table.find(number);
            if (model == nullptr) {
                ++without_a_model;
                continue;
            }
            without_a_file += !find_file_ignoring_case(*folder, ModelTable::opened_file(model->file));
            smallest = std::min(smallest, model->scale);
            largest = std::max(largest, model->scale);
        }
        CHECK(without_a_model == 0);
        CHECK(without_a_file == 0);
        CHECK(smallest == 2.0F);
        CHECK(largest == 65.5F);

        std::set<std::size_t> lain_as;
        std::size_t without_a_place = 0;
        for (const auto& item : items.items) {
            if (item.world_model != 0) {
                CHECK(table.find(item.world_model) != nullptr);
                lain_as.insert(item.world_model);
            } else {
                ++without_a_place;
            }
        }
        const bool steam = is_steam_edition(root);
        CHECK(lain_as.size() == (steam ? 619 : 618));
        CHECK(without_a_place == (steam ? 90 : 103));
    }
}

namespace {

// The image that a texture swap puts in place of a texture, where the game has it.
std::optional<Image> substitute_in(const std::filesystem::path& root, const odl::data::TextureSwap& swap) {
    auto directory = std::optional(root);
    for (std::size_t start = 0; directory && start < swap.folder.size();) {
        const auto end = swap.folder.find('/', start);
        directory = find_file_ignoring_case(*directory, swap.folder.substr(start, end - start));
        start = end + 1;
    }
    const auto path = directory ? find_file_ignoring_case(*directory, swap.substitute + ".bmp") : std::nullopt;
    return path ? std::optional(read_bmp(read_file(*path))) : std::nullopt;
}

} // namespace

RELEASE_TEST_CASE("game data: what the monsters of the levels and of the overworld wear has a bone of their bodies and "
                  "a model, and each of their texture swaps a texture") {
    using odl::data::AttachmentTable;
    using odl::data::BodyTable;
    using odl::data::BodyTextureTable;
    using odl::data::ItemModelTable;
    using odl::data::ItemTable;
    using odl::data::ModelTable;
    using odl::data::TextureSwap;
    using odl::formats::TerrainPlacement;
    using odl::model::Drawable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const bool steam = is_steam_edition(root);
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto item_models = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto attachments = AttachmentTable::parse(read_file(imported / AttachmentTable::file_name));
        const auto monsters = RecordTable::parse(read_file(root / "D6MONS.DAT"), MonsterRecord::size);
        const auto folder = find_file_ignoring_case(root, "grn_model");
        REQUIRE(folder);

        CHECK(attachments.sockets.size() == 28);
        CHECK(attachments.body_types.size() == bodies.body_types.size());
        CHECK(attachments.replacements.size() == 15);
        CHECK(attachments.shoulder_pairs.size() == 7);
        CHECK(attachments.other_body_types.mirrored_when_odd);
        CHECK(std::count_if(attachments.body_types.begin(), attachments.body_types.end(),
                            [](const auto& rules) { return !rules.mirrored_when_odd; }) == 51);
        const auto has_hair = [](const AttachmentTable::BodyTypeRules& rules) {
            return rules.hair != decltype(rules.hair){};
        };
        CHECK(std::count_if(attachments.body_types.begin(), attachments.body_types.end(), has_hair) == 7);
        CHECK(!has_hair(attachments.other_body_types));
        for (const auto& rules : attachments.body_types) {
            for (const auto item : rules.hair) {
                CHECK((item == 0 || (items.item(item).category == odl::data::ItemRecord::Armour &&
                                     items.item(item).kind == 6)));
            }
        }

        const auto built = [&](const std::string& name) -> std::optional<Drawable> {
            const auto file = name.empty() ? std::nullopt
                                           : find_file_ignoring_case(*folder, ModelTable::opened_file(name));
            return file ? std::optional(Drawable::build(Gr2Scene::parse(read_file(*file)), {}, nullptr)) : std::nullopt;
        };
        std::map<std::size_t, Drawable> bodies_built;
        const auto body_of = [&](std::size_t body_type) -> const Drawable& {
            auto found = bodies_built.find(body_type);
            if (found == bodies_built.end()) {
                auto drawable = built(bodies.body_type(body_type).model.file);
                REQUIRE(drawable);
                found = bodies_built.emplace(body_type, std::move(*drawable)).first;
            }
            return found->second;
        };
        // For each people that the player can pick, the helm and shoulder models that a player shows exist, and its
        // body has the bones for all that it can show.
        constexpr std::size_t peoples_to_pick = 7;
        CHECK(attachments.player_helms.size() == 24);
        CHECK(attachments.player_right_shoulders.size() == 16);
        CHECK(attachments.player_left_shoulders.size() == 16);
        for (const auto* models :
             {&attachments.player_helms, &attachments.player_right_shoulders, &attachments.player_left_shoulders}) {
            for (const auto& of_a_model : *models) {
                for (std::size_t people = 0; people < peoples_to_pick; ++people) {
                    for (const auto model : of_a_model.shown_as[people]) {
                        CHECK(item_models.find(static_cast<std::size_t>(model)) != nullptr);
                    }
                }
            }
        }
        for (std::size_t people = 0; people < peoples_to_pick; ++people) {
            for (const bool is_female : {false, true}) {
                const auto& body = body_of(odl::data::player_body_type(people, is_female));
                for (const auto socket : {odl::level::RightHand, odl::level::LeftHand, odl::level::Helm,
                                          odl::level::PlayerShield, odl::level::RightShoulder, odl::level::LeftShoulder,
                                          odl::level::RightUpperArm, odl::level::LeftUpperArm}) {
                    CAPTURE(people);
                    CAPTURE(socket);
                    CHECK(body.bone_of(attachments.sockets[socket]));
                }
            }
        }
        // Whether the model of an item can be had, attached to a socket or worn on its own
        // skeleton: the latter has to bind to the body's animation number 0.
        std::map<std::pair<std::size_t, std::optional<std::size_t>>, bool> pieces_had;
        const auto can_be_had = [&](std::size_t model, std::optional<std::size_t> worn_by) {
            const auto [found, is_new] = pieces_had.try_emplace({model, worn_by}, false);
            if (!is_new) {
                return found->second;
            }
            const auto* entry = item_models.find(model);
            const auto drawable = entry != nullptr ? built(entry->file) : std::nullopt;
            if (!drawable || (worn_by && drawable->models.empty())) {
                return false;
            }
            found->second = true;
            if (worn_by) {
                const auto& body_type = bodies.body_type(*worn_by);
                found->second = false;
                for (const auto& animation : bodies.animations(body_type, body_type.style)) {
                    const auto file = animation.number == 0
                                          ? find_file_ignoring_case(*folder, ModelTable::opened_file(animation.file))
                                          : std::nullopt;
                    if (file) {
                        found->second = odl::model::Animation::bind(Gr2Scene::parse(read_file(*file)), 0,
                                                                    drawable->models.front())
                                            .has_value();
                        break;
                    }
                }
            }
            return found->second;
        };
        const auto textures = BodyTextureTable::parse(read_file(imported / BodyTextureTable::file_name));
        CHECK(textures.armour_sets.size() == 9);
        CHECK(textures.armour_set_of.size() == bodies.body_types.size());
        REQUIRE(textures.variants.size() == 2);
        CHECK(textures.variants[0].body_type == 24);
        CHECK(textures.variants[1].body_type == 25);
        const odl::level::GearTables gear{items, item_models, attachments, textures};

        // Whether each texture swap of a monster replaces a texture of its body: the game applies
        // none whose dimensions differ from the texture's.
        const auto rules =
            odl::data::TextureRules::parse(read_file(imported / odl::data::TextureRules::file_name));
        const auto cache_dir = find_file_ignoring_case(root, "CacheTex");
        REQUIRE(cache_dir);
        const auto cached = [&](std::string_view name) -> std::optional<Image> {
            const auto path = find_file_ignoring_case(*cache_dir, name);
            return path ? std::optional(read_image(read_file(*path))) : std::nullopt;
        };
        const auto substitute_of = [&](const TextureSwap& swap) { return substitute_in(root, swap); };
        std::map<std::pair<std::size_t, std::vector<TextureSwap>>, bool> looks;
        const auto can_be_dressed = [&](std::size_t body_type, const std::vector<TextureSwap>& swaps) {
            const auto [found, is_new] = looks.try_emplace({body_type, swaps}, false);
            if (is_new) {
                const auto file =
                    find_file_ignoring_case(*folder, ModelTable::opened_file(bodies.body_type(body_type).model.file));
                REQUIRE(file);
                auto drawable = Drawable::build(Gr2Scene::parse(read_file(*file)), rules, cached);
                const auto before = drawable.textures;
                found->second = drawable.swap_textures(swaps, substitute_of) == swaps.size();
                for (std::size_t i = 0; i < before.size(); ++i) {
                    CHECK(drawable.textures[i].traits == before[i].traits);
                    CHECK(drawable.textures[i].image.width == before[i].image.width);
                    CHECK(drawable.textures[i].image.height == before[i].image.height);
                    // No swap is of an alpha-tested texture: the colour key shows nowhere.
                    const bool swapped = drawable.textures[i].image != before[i].image;
                    CHECK_FALSE((swapped && before[i].traits.has(odl::data::TextureTraits::AlphaTested)));
                }
            }
            return found->second;
        };

        struct Dressed {
            std::size_t creatures = 0;
            std::size_t mirrored = 0;
            std::size_t dressed = 0;
            std::size_t pieces = 0;
            std::size_t put_away = 0;
            std::size_t on_their_own_skeleton = 0;
            std::size_t with_other_textures = 0;
            std::set<std::string> bones;
        };
        Dressed in_the_levels;
        std::size_t without_a_bone = 0;
        std::size_t without_a_model = 0;
        std::size_t without_a_texture = 0;
        std::size_t with_a_shield = 0;
        std::size_t without_a_guard = 0;
        const auto actions =
            odl::data::ActionTable::parse(read_file(imported / odl::data::ActionTable::file_name));
        for (const auto& path : files_matching(root, R"(.*\.bsp)")) {
            CAPTURE(path.string());
            const auto objects_path = find_file_ignoring_case(path.parent_path(), path.stem().string() + ".bol");
            if (!objects_path) {
                continue;
            }
            const auto bsp = LevelBsp::parse(read_file(path));
            const auto objects = LevelObjects::parse(read_file(*objects_path));
            const auto bare = odl::level::placed_creatures(objects, monsters, bodies, bsp, false);
            const auto placed = odl::level::placed_creatures(objects, monsters, bodies, bsp, false, &gear);
            REQUIRE(placed.creatures.size() == bare.creatures.size());
            for (std::size_t i = 0; i < placed.creatures.size(); ++i) {
                const auto& creature = placed.creatures[i];
                CHECK(creature.number >= odl::level::first_placed_creature);
                CHECK(creature.position == bare.creatures[i].position);
                CHECK(creature.transform == (creature.mirrored ? odl::model::mirrored(bare.creatures[i].transform)
                                                               : bare.creatures[i].transform));
                CHECK(bare.creatures[i].gear.empty());
                CHECK(bare.creatures[i].swaps.empty());
                if (creature.unseen) {
                    continue;
                }
                if (!creature.swaps.empty()) {
                    ++in_the_levels.with_other_textures;
                    without_a_texture += !can_be_dressed(creature.body_type, creature.swaps);
                }
                if (creature.shield > 0) {
                    ++with_a_shield;
                    const auto& body_type = bodies.body_type(creature.body_type);
                    const auto had = bodies.animations(body_type, body_type.style);
                    const auto wanted = odl::simulation::animations_of({odl::level::creature_action::guard},
                                                                       creature.body_type, actions);
                    without_a_guard += !std::ranges::all_of(wanted, [&](std::uint8_t number) {
                        return std::ranges::any_of(
                            had, [&](const auto& animation) { return animation.number == number; });
                    });
                }
                ++in_the_levels.creatures;
                in_the_levels.mirrored += creature.mirrored;
                in_the_levels.dressed += !creature.gear.empty();
                for (const auto& piece : creature.gear) {
                    ++in_the_levels.pieces;
                    if (piece.socket) {
                        const auto& bone = attachments.sockets.at(*piece.socket);
                        in_the_levels.bones.insert(bone);
                        without_a_bone += !body_of(creature.body_type).bone_of(bone);
                        without_a_model += !can_be_had(piece.model, std::nullopt);
                    } else {
                        ++in_the_levels.on_their_own_skeleton;
                        without_a_model += !can_be_had(piece.model, creature.body_type);
                    }
                }
            }
        }
        CHECK(without_a_bone == 0);
        CHECK(without_a_model == 0);
        CHECK(with_a_shield == 97);
        CHECK(without_a_guard == 0);
        CHECK(in_the_levels.creatures == (steam ? 256 : 254));
        CHECK(in_the_levels.mirrored == (steam ? 99 : 98));
        CHECK(in_the_levels.dressed == (steam ? 130 : 129));
        CHECK(without_a_texture == 0);
        // Four more than the items of the records: the hair of the thralls of one level.
        CHECK(in_the_levels.pieces == (steam ? 268 : 265));
        CHECK(in_the_levels.on_their_own_skeleton == 3);
        CHECK(in_the_levels.bones.size() == 10);
        CHECK(in_the_levels.bones.contains(attachments.sockets.at(odl::level::Hair)));
        // Two trolls with hair on their heads, and a man with a scar.
        CHECK(in_the_levels.with_other_textures == 3);

        const auto directory = TerrainFiles::find(root);
        REQUIRE(directory);
        const TerrainFiles terrain(*directory);
        const auto placements = terrain.placements();
        std::map<std::size_t, std::vector<Vec3>> bounds_vertices;
        const odl::terrain::MonsterTables tables{
            monsters,
            bodies,
            [&](std::size_t body_type) -> const std::vector<Vec3>* {
                auto found = bounds_vertices.find(body_type);
                if (found == bounds_vertices.end()) {
                    const auto& drawable = body_of(body_type);
                    found = bounds_vertices.emplace(body_type,
                                                    odl::level::bounds_vertices(drawable, drawable.initial_pose()))
                                .first;
                }
                return &found->second;
            },
            &gear,
            [&](std::size_t body_type, std::string_view bone) { return body_of(body_type).bone_of(bone); },
            can_be_had,
            can_be_dressed};
        std::set<std::size_t> blocks;
        for (const auto& placement : placements) {
            if (placement.kind == TerrainPlacement::Kind::Monster) {
                const auto along = [](float distance) {
                    return static_cast<std::size_t>(std::clamp(distance / Terrain::block_size, 0.0F,
                                                               static_cast<float>(Terrain::blocks_per_side - 1)));
                };
                blocks.insert(along(placement.position.z) * Terrain::blocks_per_side + along(placement.position.x));
            }
        }
        Dressed on_the_overworld;
        std::size_t left_out = 0;
        for (const auto block : blocks) {
            CAPTURE(block);
            const auto there = odl::terrain::placed_monsters_of(
                placements, block, terrain.grid(block), tables,
                [](std::int32_t, std::int32_t) { return std::optional<std::uint8_t>(255); });
            left_out += there.pieces_skipped;
            on_the_overworld.creatures += there.monsters.size();
            const auto handedness = [](const odl::model::Matrix& axes) {
                return axes[0] * (axes[5] * axes[10] - axes[6] * axes[9]) -
                       axes[1] * (axes[4] * axes[10] - axes[6] * axes[8]) +
                       axes[2] * (axes[4] * axes[9] - axes[5] * axes[8]);
            };
            const bool as_stored = handedness(odl::model::world_transform({}, {}, 1.0F)) < 0.0F;
            for (const auto& monster : there.monsters) {
                on_the_overworld.mirrored += (handedness(monster.transform) < 0.0F) != as_stored;
            }
            std::set<std::size_t> wearing;
            for (const auto& piece : there.pieces) {
                REQUIRE(piece.monster < there.monsters.size());
                if (piece.scale_relative_to_body == 0.0F) {
                    ++on_the_overworld.put_away;
                    continue;
                }
                wearing.insert(piece.monster);
                ++on_the_overworld.pieces;
                on_the_overworld.on_their_own_skeleton += !piece.bone;
                CHECK(piece.scale_relative_to_body > 0.0F);
            }
            on_the_overworld.dressed += wearing.size();
            for (const auto& look : there.dressed) {
                REQUIRE(look.monster < there.monsters.size());
                CHECK(!look.swaps.empty());
                ++on_the_overworld.with_other_textures;
            }
        }
        CHECK(left_out == 0);
        CHECK(on_the_overworld.creatures == 92);
        CHECK(on_the_overworld.mirrored == 25);
        // Eight of them have the hair of their bodies, and four of those nothing else.
        CHECK(on_the_overworld.dressed == 48);
        CHECK(on_the_overworld.pieces == 92);
        // Bows, their arrows and weapons to throw, not drawn until a creature takes them in its hand.
        CHECK(on_the_overworld.put_away == 68);
        CHECK(on_the_overworld.on_their_own_skeleton == 0);
        // Those in armour among the ones that the game dresses as the player.
        CHECK(on_the_overworld.with_other_textures == 6);
        CHECK(std::all_of(looks.begin(), looks.end(), [](const auto& look) { return look.second; }));
        CHECK(looks.size() == 8);
    }
}

RELEASE_TEST_CASE("game data: every look that a player character picks has its textures on the body, and its hair "
                  "a model") {
    using odl::data::AttachmentTable;
    using odl::data::BodyTable;
    using odl::data::BodyTextureTable;
    using odl::data::ItemModelTable;
    using odl::data::ItemTable;
    using odl::data::Look;
    using odl::data::ModelTable;
    using odl::data::TextureSwap;
    using odl::model::Drawable;
    for (const auto& root : install_dirs<Release>()) {
        CAPTURE(root.string());
        const auto& imported = imported_from(root);
        const auto bodies = BodyTable::parse(read_file(imported / BodyTable::file_name));
        const auto items = ItemTable::parse(read_file(imported / ItemTable::file_name));
        const auto item_models = ItemModelTable::parse(read_file(imported / ItemModelTable::file_name));
        const auto attachments = AttachmentTable::parse(read_file(imported / AttachmentTable::file_name));
        const auto textures = BodyTextureTable::parse(read_file(imported / BodyTextureTable::file_name));
        const auto rules = odl::data::TextureRules::parse(read_file(imported / odl::data::TextureRules::file_name));
        const odl::level::GearTables gear{items, item_models, attachments, textures};
        const auto folder = find_file_ignoring_case(root, "grn_model");
        const auto cache_dir = find_file_ignoring_case(root, "CacheTex");
        REQUIRE(folder);
        REQUIRE(cache_dir);
        const auto cached = [&](std::string_view name) -> std::optional<Image> {
            const auto path = find_file_ignoring_case(*cache_dir, name);
            return path ? std::optional(read_image(read_file(*path))) : std::nullopt;
        };
        const auto scene_of = [&](const std::string& name) {
            const auto file = find_file_ignoring_case(*folder, ModelTable::opened_file(name));
            REQUIRE(file);
            return Gr2Scene::parse(read_file(*file));
        };

        // The nine body types that the player picks from, and the four of the monsters that the game
        // dresses as the player.
        std::vector<std::int32_t> with_looks;
        for (const auto& player_body : textures.player_bodies) {
            with_looks.push_back(player_body.body_type);
        }
        CHECK(with_looks == std::vector<std::int32_t>{30, 32, 33, 49, 64, 65, 66, 75, 76, 78, 80, 81, 82});

        std::map<std::string, std::optional<Image>> substitutes;
        const auto substitute_of = [&](const TextureSwap& swap) {
            const auto [found, is_new] = substitutes.try_emplace(swap.folder + swap.substitute);
            if (is_new) {
                found->second = substitute_in(root, swap);
            }
            return found->second;
        };
        // The thrall guard is named like a thrall of the player, but of those textures its model has only the boots and
        // the belt.
        constexpr std::int32_t thrall_guard = 78;
        // The (armour kind, part) pairs that items texture, according to what a monster shows of them if its body type
        // is one that the game dresses as the player.
        std::set<std::pair<std::size_t, std::size_t>> worn_as;
        const auto* dressed_as_a_player = textures.player_body(80);
        REQUIRE(dressed_as_a_player != nullptr);
        MonsterRecord wearer;
        wearer.body_type = 80;
        for (std::size_t item = 1; item <= items.count(); ++item) {
            const std::array<std::uint16_t, 1> worn{static_cast<std::uint16_t>(item)};
            for (const auto& swap : odl::level::texture_swaps_of(wearer, 0, worn, gear)) {
                for (std::size_t kind = 1; kind <= BodyTextureTable::armour_kinds; ++kind) {
                    for (std::size_t part = 0; part < BodyTextureTable::armour_parts; ++part) {
                        if (dressed_as_a_player->armour[0][kind][part] == swap) {
                            worn_as.insert({kind, part});
                        }
                    }
                }
            }
        }
        std::size_t looks = 0;
        std::set<int> kinds_without_a_file;
        std::set<std::pair<std::size_t, std::size_t>> worn_without_a_file;
        for (const auto& player_body : textures.player_bodies) {
            CAPTURE(player_body.body_type);
            auto drawable = Drawable::build(
                scene_of(bodies.body_type(static_cast<std::size_t>(player_body.body_type)).model.file), rules, cached);
            const auto before = drawable.textures;
            // The game puts the colours alone of a substitute in two masks, and in nothing else
            // that is not opaque all over.
            std::vector<bool> opaque;
            for (const auto& texture : before) {
                bool all_over = !texture.traits.has(odl::data::TextureTraits::AlphaTested);
                for (std::size_t at = 3; all_over && at < texture.image.rgba.size(); at += 4) {
                    all_over = texture.image.rgba[at] == std::byte{255};
                }
                opaque.push_back(all_over);
            }
            const auto dressed_with = [&](std::span<const TextureSwap> swaps) {
                const auto swapped = drawable.swap_textures(swaps, substitute_of, Drawable::SubstituteGives::Colours);
                for (std::size_t i = 0; i < before.size(); ++i) {
                    if (drawable.textures[i].image != before[i].image) {
                        CHECK((opaque[i] || before[i].name.starts_with("MASK_")));
                        drawable.textures[i].image = before[i].image;
                    }
                }
                ++looks;
                return swapped;
            };
            const auto has_a_file = [&](const TextureSwap& swap) { return substitute_of(swap).has_value(); };
            const auto to_replace = [&](std::span<const TextureSwap> swaps) {
                return static_cast<std::size_t>(std::count_if(swaps.begin(), swaps.end(), [&](const TextureSwap& swap) {
                    return has_a_file(swap) && (player_body.body_type != thrall_guard ||
                                                swap.original.ends_with("_BOOTS") || swap.original.ends_with("_BELT"));
                }));
            };
            for (std::uint8_t skin = 0; skin < Look::skins; ++skin) {
                CAPTURE(int{skin});
                for (std::uint8_t colour = 0; colour < Look::hair_colours; ++colour) {
                    CAPTURE(int{colour});
                    const auto bare =
                        odl::level::texture_swaps_of_player(player_body.body_type, {skin, 0, colour}, {}, textures);
                    CHECK(std::all_of(bare.begin(), bare.end(), has_a_file));
                    CHECK(dressed_with(bare) == to_replace(bare));
                }
                for (std::uint8_t kind = 1; kind <= BodyTextureTable::armour_kinds; ++kind) {
                    CAPTURE(int{kind});
                    const auto swaps = odl::level::texture_swaps_of_player(player_body.body_type, {skin, 0, 0},
                                                                           {kind, kind, kind, kind, kind}, textures);
                    const auto armour = std::span(swaps).last(BodyTextureTable::armour_parts);
                    for (std::size_t i = 0; i < armour.size(); ++i) {
                        // The parts are in reverse order.
                        const std::pair<std::size_t, std::size_t> worn{kind, armour.size() - 1 - i};
                        if (!has_a_file(armour[i])) {
                            kinds_without_a_file.insert(kind);
                            if (worn_as.contains(worn)) {
                                worn_without_a_file.insert(worn);
                            }
                        }
                    }
                    CHECK(dressed_with(armour) == to_replace(armour));
                }
            }
        }
        CHECK(looks == 13 * 3 * 22);
        // The game has the torso alone of four kinds of armour, or less.
        CHECK(kinds_without_a_file == std::set<int>{2, 9, 11, 12, 16});
        // Of what an item puts on a body, the gloves of kind 2 have no file for five of the
        // peoples, and the torso of kind 12 has one for the female body types alone.
        CHECK(worn_as.size() == 74);
        CHECK(worn_without_a_file == std::set<std::pair<std::size_t, std::size_t>>{{2, BodyTextureTable::Hands},
                                                                                   {12, BodyTextureTable::Torso}});

        std::vector<std::int32_t> with_hair_to_pick;
        std::map<std::pair<std::int32_t, std::uint16_t>, bool> hair_had;
        std::size_t without_a_model = 0;
        for (const auto& picked : attachments.picked_hair) {
            CAPTURE(picked.body_type);
            with_hair_to_pick.push_back(picked.body_type);
            const auto& body_type = bodies.body_type(static_cast<std::size_t>(picked.body_type));
            for (std::size_t number = 0; number < picked.of_a_look.size(); ++number) {
                for (std::size_t helm = 0; helm < AttachmentTable::helm_kinds; ++helm) {
                    const auto item = picked.of_a_look[number][helm];
                    if (item == 0) {
                        continue;
                    }
                    const auto [found, is_new] = hair_had.try_emplace({picked.body_type, item}, false);
                    if (is_new) {
                        const auto hair = odl::level::hair_of(picked.body_type, Look::numbered(number), helm, gear);
                        if (hair) {
                            const auto worn =
                                Drawable::build(scene_of(item_models.find(hair->model)->file), {}, nullptr);
                            found->second = !worn.meshes.empty();
                            // Hair in place of the body's own is skinned to the body's skeleton.
                            for (const auto& animation : bodies.animations(body_type, body_type.style)) {
                                if (!hair->socket && animation.number == 0) {
                                    found->second = !worn.models.empty() &&
                                                    odl::model::Animation::bind(scene_of(animation.file), 0,
                                                                                worn.models.front())
                                                        .has_value();
                                    break;
                                }
                            }
                        }
                    }
                    without_a_model += !found->second;
                }
            }
        }
        CHECK(with_hair_to_pick == std::vector<std::int32_t>{30, 32, 49, 64, 65, 66, 81});
        CHECK(without_a_model == 0);
        CHECK(hair_had.size() == 196);
    }
}

TEST_CASE("game data: the two releases dress their creatures alike") {
    using odl::data::AttachmentTable;
    using odl::data::BodyTextureTable;
    const auto installs = install_dirs();
    if (installs.size() != 2) {
        return;
    }
    const auto& imported = imported_from(installs[0]);
    const auto& other = imported_from(installs[1]);

    const auto attachments = AttachmentTable::parse(read_file(imported / AttachmentTable::file_name));
    const auto other_attachments = AttachmentTable::parse(read_file(other / AttachmentTable::file_name));
    CHECK(attachments.sockets == other_attachments.sockets);
    CHECK(attachments.body_types == other_attachments.body_types);
    CHECK(attachments.other_body_types == other_attachments.other_body_types);
    CHECK(attachments.replacements == other_attachments.replacements);
    CHECK(attachments.shoulder_pairs == other_attachments.shoulder_pairs);
    CHECK(attachments.picked_hair == other_attachments.picked_hair);
    CHECK(attachments.player_helms == other_attachments.player_helms);
    CHECK(attachments.player_right_shoulders == other_attachments.player_right_shoulders);
    CHECK(attachments.player_left_shoulders == other_attachments.player_left_shoulders);

    const auto textures = BodyTextureTable::parse(read_file(imported / BodyTextureTable::file_name));
    const auto other_textures = BodyTextureTable::parse(read_file(other / BodyTextureTable::file_name));
    CHECK(textures.armour_sets == other_textures.armour_sets);
    CHECK(textures.armour_set_of == other_textures.armour_set_of);
    CHECK(textures.armour_set_of_other_body_types == other_textures.armour_set_of_other_body_types);
    CHECK(textures.variant_folder == other_textures.variant_folder);
    CHECK(textures.variants == other_textures.variants);
    CHECK(textures.player_bodies == other_textures.player_bodies);
}

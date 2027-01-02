#include "engine/scene/overworld_scene.h"

#include "engine/assets/overworld.h"
#include "engine/assets/textures.h"
#include "engine/formats/data_tables.h"
#include "engine/level/creatures.h"
#include "engine/level/props.h"
#include "engine/level/water.h"
#include "engine/model/world_transform.h"
#include "engine/render/model_renderer.h"
#include "engine/simulation/obstacles.h"
#include "engine/sky/sky.h"
#include "engine/terrain/day.h"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>

namespace odl::scene {

namespace {

using formats::Terrain;

constexpr double block_size = Terrain::block_size;
// The scenery draws the player as the monster of a block past the last one, with a body type of its own that no block
// uses.
constexpr std::uint32_t player_block = Terrain::block_count;
// Likewise, the creatures spawned in mid-play are drawn as the monsters of the block after that one.
constexpr std::uint32_t spawned_block = player_block + 1;
constexpr std::size_t player_scenery_body = std::numeric_limits<std::size_t>::max();
// Likewise, dropped items are drawn as items of that block. Their models, and those of what the player holds and wears,
// are numbered from here.
constexpr std::size_t first_item_model = std::size_t{1} << 20U;
// A block is unloaded only this far beyond the distance within which blocks are loaded.
constexpr double unload_margin = block_size / 4.0;
// Marks the obstacle keys of the props placed by hand on a block, to keep them apart from those of its scenery.
constexpr std::uint32_t placed_solids = 0x80000000;

data::SegmentSettings overworld_settings(const data::SegmentTable& segments) {
    const auto& settings = segments.segment(OverworldScene::segment).settings;
    if (!settings || !settings->terrain) {
        throw std::runtime_error("the imported segments have no overworld");
    }
    return *settings;
}

glm::dvec2 corner_of(std::uint32_t block) {
    return {static_cast<double>(block % Terrain::blocks_per_side) * block_size,
            static_cast<double>(block / Terrain::blocks_per_side) * block_size};
}

// The horizontal distance to the nearest point of a block.
double distance_to(std::uint32_t block, const glm::dvec3& from) {
    const auto corner = corner_of(block);
    const double x = std::clamp(from.x, corner.x, corner.x + block_size);
    const double z = std::clamp(from.z, corner.y, corner.y + block_size);
    return std::hypot(from.x - x, from.z - z);
}

double distance_to(const formats::Vec3& position, const glm::dvec3& from) {
    return std::hypot(from.x - double{position.x}, from.z - double{position.z});
}

formats::Vec3 vec3(const glm::dvec3& position) {
    return {static_cast<float>(position.x), static_cast<float>(position.y), static_cast<float>(position.z)};
}

glm::mat4 to_world(const model::Matrix& transform) {
    return render::ModelRenderer::axis_conversion() * glm::make_mat4(transform.data());
}

} // namespace

OverworldScene::OverworldScene(const render::Device& device, VkRenderPass render_pass, const assets::Install& install,
                               const assets::Tables& tables, const assets::ModelLibrary* models, bool with_scenery,
                               simulation::WorldFlags* flags, const data::SegmentState* state, int difficulty)
    : install_(install), tables_(tables), models_(models), steam_version_(install.is_steam_version()),
      difficulty_(difficulty), rules_(steam_version_ ? terrain::steam_rules : terrain::collectors_rules),
      player_light_(steam_version_ ? terrain::steam_player_light : terrain::collectors_player_light),
      settings_(overworld_settings(tables.segments)), files_(assets::overworld_files(install)),
      renderer_(device, render_pass), scenery_(device, render_pass), sky_(device, render_pass, install),
      has_scenery_(with_scenery && models != nullptr && tables.prop_kinds), flags_(flags),
      item_models_(install, [models](std::size_t number) { return models->load_item_model(number); },
                   [this](std::size_t number, model::Drawable drawable) {
                       scenery_.set_item_model(first_item_model + number, std::move(drawable));
                       return first_item_model + number;
                   }),
      loader_(terrain::BlockSource::reading(files_), assets::ground_noise(install), scenery_source(models, state)),
      effects_(device, render_pass, install, tables.effects, models) {
    view_distance = game_view_distance();
    scenery_.rules = rules_;
    scenery_.factors = tables_.prop_lights.usual;
    if (models != nullptr) {
        sky_.load_models(tables_, *models);
    }
    const auto ground_roads = assets::road_textures(install_);
    const auto water = assets::water_textures(install_, settings_.water_texture);
    has_water_ = water.has_value();
    renderer_.load({static_cast<std::uint32_t>(files_.textures().textures.size()),
                    static_cast<std::uint32_t>(formats::TerrainTextureIndex::texture_size), ground_roads,
                    water ? &*water : nullptr});
    renderer_.texture_inset = rules_.texture_inset;
}

std::optional<terrain::ScenerySource> OverworldScene::scenery_source(const assets::ModelLibrary* models,
                                                                     const data::SegmentState* state) {
    auto source = has_scenery_ ? assets::scenery_source(install_, tables_, *models, rules_) : std::nullopt;
    if (source && source->inhabitants) {
        source->inhabitants->animations = [cast = populate(*models, state)](std::size_t body_type,
                                                                           const model::Model& model) {
            return cast.animations(body_type, model);
        };
    }
    return source;
}

Cast OverworldScene::populate(const assets::ModelLibrary& models, const data::SegmentState* state) {
    logic_.emplace(install_, segment, flags_, state);
    simulation_.emplace(
        [this](const formats::Vec3& feet, const simulation::Obstacles& obstacles) {
            return land_.floor_under(feet, simulation::Walk::max_step_height,
                                     obstacles.has_props(terrain::Land::block_at(feet.x, feet.z)));
        },
        [this](const formats::Vec3& feet) { return land_.under_water(feet); }, logic_->flags(), logic_->events());
    simulation_->set_combat_rules(rules::CombatRules(steam_version_, difficulty_), tables_.items);
    simulation_->set_spell_rules(tables_.spells, tables_.character_rules);
    simulation_->set_scene_rules(tables_.scene_rules, segment, tables_.attachments.sockets);
    simulation_->set_animation_sounds(tables_.animation_sounds, true);
    simulation_->set_growth_rules(rules::Growth(install_.is_steam_version(), tables_.character_rules));
    if (tables_.treasures && tables_.treasure_lists) {
        simulation_->set_loot_rules({*tables_.treasures, *tables_.treasure_lists, tables_.items}, tables_.item_models);
    }
    if (tables_.monster_sounds) {
        simulation_->set_voices(rules::CreatureVoices(*tables_.monster_sounds));
    }
    if (tables_.monsters) {
        simulation_->set_spawning({&tables_.encounters, &*tables_.monsters, rules::Encounters(steam_version_),
                                   static_cast<std::uint8_t>(segment), true,
                                   tables_.segments.segment(segment).encounters});
    }
    if (state != nullptr && !state->levels.empty()) {
        simulation_->resume(state->levels.front());
    }
    Cast cast(install_, tables_, models);
    const auto gear = tables_.gear();
    const auto ground = [this](float x, float z) { return static_cast<float>(land_.height_at(x, z)); };
    for (const auto& [block, creature] :
         terrain::placed_creatures_of(files_.placements(), *tables_.monsters, tables_.bodies, &gear, ground)) {
        if (const auto actor = cast.add(*simulation_, creature)) {
            inhabitants_.push_back({*actor, static_cast<std::uint32_t>(block)});
        }
    }
    simulation_->add_items(terrain::placed_items_of(files_.placements(), tables_.items, tables_.item_models, ground));
    for (const auto& item : simulation_->items().all()) {
        if (item.ground_item.object == 0) {
            item_models_.load(item.ground_item.model);
        }
    }
    cast_ = cast;
    return cast;
}

void OverworldScene::stream(const glm::dvec3& camera, std::size_t max_count) {
    // The distance of a block is the shorter one, to the block or to a monster that has left it.
    std::array<double, Terrain::block_count> distances{};
    for (std::uint32_t block = 0; block < Terrain::block_count; ++block) {
        distances[block] = distance_to(block, camera);
    }
    for (const auto& inhabitant : inhabitants_) {
        if (inhabitant.block < Terrain::block_count) {
            auto& distance = distances[inhabitant.block];
            distance = std::min(distance, distance_to(actor_of(inhabitant).creature.position, camera));
        }
    }
    std::vector<std::pair<double, std::uint32_t>> missing;
    for (std::uint32_t block = 0; block < Terrain::block_count; ++block) {
        const double away = distances[block];
        if (renderer_.has_block(block)) {
            if (away > view_distance + unload_margin) {
                drop(block);
            }
        } else if (away <= view_distance) {
            missing.emplace_back(away, block);
        }
    }
    std::ranges::sort(missing);
    std::vector<std::uint32_t> wanted;
    for (const auto& nearest_first : missing) {
        wanted.push_back(nearest_first.second);
    }
    loader_.request(wanted);
    for (auto& block : loader_.take(max_count)) {
        const bool in_range = distances[block.number] <= view_distance + unload_margin;
        take(std::move(block), in_range);
    }
}

void OverworldScene::load_whole_view(const glm::dvec3& camera) {
    do {
        stream(camera, std::numeric_limits<std::size_t>::max());
    } while (loader_.wait());
}

void OverworldScene::drop(std::uint32_t block) {
    renderer_.drop_block(block);
    scenery_.drop_block(block);
    inhabited_.erase(block);
    if (simulation_) {
        simulation_->obstacles().drop_props(block);
        simulation_->obstacles().drop_props(block | placed_solids);
    }
    blocks_.erase(block);
    if (const auto dropped = block_emitters_.extract(block)) {
        for (const auto& emitter : dropped.mapped()) {
            effects_.remove_emitter(emitter.id);
        }
    }
}

namespace {

void add_to(model::AnimationSet& set, model::AnimationSet& more) {
    set.animations.merge(more.animations);
    set.first = set.first ? set.first : more.first;
}

} // namespace

void OverworldScene::take(terrain::LoadedBlock block, bool in_range) {
    if (block.failure) {
        install_.report("block " + std::to_string(block.number) + " of the overworld is left out: " + *block.failure);
        return;
    }
    for (const auto& texture : block.textures) {
        renderer_.set_texture(texture.number, texture.levels);
    }
    for (auto& model : block.models) {
        prop_animations_[model.number] = std::move(model.animations);
        scenery_.set_model(model.number, std::move(model.drawable));
    }
    // A creature spawned in mid-play may have brought any of these before the block that has them.
    for (auto& body : block.bodies) {
        add_to(body_animations_[body.number], body.animations);
        if (!scenery_.has_body(body.number)) {
            scenery_.set_body(body.number, std::move(body.drawable));
        }
    }
    for (auto& model : block.item_models) {
        if (!scenery_.has_item_model(model.number)) {
            scenery_.set_item_model(model.number, std::move(model.drawable));
        }
    }
    for (auto& worn : block.worn) {
        add_to(worn_animations_[{worn.item_model, worn.body_type}], worn.animations);
        if (!scenery_.has_worn_model(worn.item_model, worn.body_type)) {
            scenery_.set_worn_model(worn.item_model, worn.body_type, std::move(worn.drawable));
        }
    }
    for (auto& dressed : block.dressed) {
        if (!scenery_.has_dressed_body(dressed.body_type, dressed.swaps)) {
            scenery_.set_dressed_body(dressed.body_type, std::move(dressed.swaps), std::move(dressed.drawable));
        }
    }
    for (const auto& image : block.images) {
        scenery_.set_sprite_kind(image.kind, image.image, tables_.sprite_kinds.kind(image.kind).sway);
    }
    left_out_.props += block.scenery.refused + block.scenery.without_model;
    left_out_.props += block.placed.refused + block.placed.without_model;
    left_out_.monsters += block.monsters.refused + block.monsters.without_model;
    left_out_.pieces += block.monsters.skipped_pieces;
    left_out_.items += block.items.refused + block.items.without_model;
    left_out_.sprites += block.cover.refused + block.cover.without_texture;
    if (!in_range) {
        return;
    }
    const auto corner = corner_of(block.number);
    renderer_.set_block(block.number, {corner.x, 0.0, corner.y}, block.mesh);
    scenery_.set_block(block.number, block.scenery.props, block.scenery.lights);
    scenery_.set_cover(block.number, block.cover.sprites);
    block.mesh = {};
    block.textures.clear();
    block.models.clear();
    block.bodies.clear();
    block.item_models.clear();
    block.worn.clear();
    block.dressed.clear();
    block.cover = {};
    block.images.clear();
    const auto number = block.number;
    settle(blocks_[number] = std::move(block));
}

void OverworldScene::settle(const terrain::LoadedBlock& block) {
    if (simulation_) {
        for (const auto& prop : block.placed.props) {
            simulation_->place_prop(prop.object, prop.position);
        }
        for (const auto& prop : block.placed.props) {
            if (!turning_.contains(prop.object) && simulation_->add_prop(modelled(prop), seconds_)) {
                turning_.emplace(prop.object, simulation_->props().size() - 1);
                shown_props_.add(prop.model, prop.second_model, glm::make_mat4(prop.transform.data()));
            }
        }
        show_changed_props();
    }
    show_placed(block.number);
    scenery_.set_monsters(block.number, block.monsters.monsters, block.monsters.pieces, block.monsters.dressed);
    show_items_of(block.number);
    add_emitters(block);
    if (simulation_) {
        add_solids(block);
        settle_monsters(block.number, block.monsters);
    }
}

void OverworldScene::restart(const data::SegmentState* state) {
    effects_.clear();
    emitters_of_items_ = {};
    emitters_of_creatures_ = {};
    effects_of_statuses_ = {};
    block_emitters_.clear();
    drawn_player_.reset();
    // The next player may have another body type.
    fitting_.clear();
    inhabited_.clear();
    inhabitants_.clear();
    arriving_.clear();
    turning_.clear();
    shown_props_.clear();
    if (brought_.valid()) {
        take(brought_.get());
    }
    scenery_.drop_block(spawned_block);
    simulation_.reset();
    populate(*models_, state);
    for (const auto& [number, block] : blocks_) {
        settle(block);
    }
    item_changes_ = simulation_->items().changes();
    show_dropped_items();
}

void OverworldScene::show_placed(std::uint32_t block) {
    const auto& placed = blocks_.at(block).placed;
    if (!simulation_) {
        scenery_.set_placed(block, placed.props, placed.lights);
        return;
    }
    auto props = placed.props;
    std::vector<const model::Pose*> poses(props.size());
    std::vector<simulation::SolidProp> solids;
    const auto shown = shown_props_.instances();
    for (std::size_t i = 0; i < props.size(); ++i) {
        auto& prop = props[i];
        const auto by = simulation_->prop_offset(prop.object);
        prop.position = prop.position + by;
        prop.centre = prop.centre + by;
        prop.transform = model::put_at(prop.transform, prop.position);
        if (const auto turning = turning_.find(prop.object); turning != turning_.end()) {
            // The simulation has the collision shape of a prop that turns.
            prop.model = shown[turning->second].model;
            poses[i] = shown[turning->second].pose;
        } else if (auto solid = simulation_->is_prop_passable(prop.object) ? std::nullopt : solid_of(prop)) {
            solids.push_back(std::move(*solid));
        }
    }
    // shortcut: a prop that fades is drawn as it is until it is not drawn at all; hand the transparency to the
    // renderer once the fade of the Great Tower's door or of Galdryn's crystal is to be seen.
    for (std::size_t i = props.size(); i-- > 0;) {
        if (simulation_->prop_transparency(props[i].object) >= simulation::SceneEvents::not_drawn) {
            props.erase(props.begin() + static_cast<std::ptrdiff_t>(i));
            poses.erase(poses.begin() + static_cast<std::ptrdiff_t>(i));
        }
    }
    // The game leaves the light of a prop that an event moves where it was (1.5C `00458be2`).
    // shortcut: an item that an event moves stays where it was placed; move it as the props once an event does so.
    scenery_.set_placed(block, props, placed.lights, poses);
    simulation_->obstacles().set_props(block | placed_solids, std::move(solids));
    if (const auto emitters = block_emitters_.find(block); emitters != block_emitters_.end()) {
        for (const auto& [id, made] : emitters->second) {
            if (made.object != 0) {
                effects_.move_emitter(id, made.position + simulation_->prop_offset(made.object));
            }
        }
    }
}

void OverworldScene::show_changed_props() {
    const auto walked = simulation_->walked_props();
    std::vector<std::uint32_t> changed(walked.begin(), walked.end());
    std::ranges::copy(simulation_->take_changed_props(), std::back_inserter(changed));
    for (const auto prop : shown_props_.update(simulation_->props(), seconds_)) {
        changed.push_back(simulation_->props()[prop].prop().object);
    }
    for (const auto& [number, block] : blocks_) {
        const auto& props = block.placed.props;
        if (std::ranges::find_first_of(props, changed, {}, &terrain::SceneryProp::object) != props.end()) {
            show_placed(number);
        }
    }
}

void OverworldScene::show_items_of(std::uint32_t block) {
    auto items = blocks_.at(block).items.items;
    if (simulation_) {
        std::erase_if(items, [&](const terrain::SceneryProp& item) {
            return std::ranges::none_of(simulation_->items().all(), [&](const simulation::GroundItems::Item& one) {
                return one.ground_item.object == item.object;
            });
        });
    }
    scenery_.set_items(block, items);
}

void OverworldScene::show_dropped_items() {
    std::vector<terrain::SceneryProp> dropped;
    const auto show = [&](const level::GroundItem& item) {
        const auto model = item.object == 0 ? item_models_.find_or_request(item.model) : std::nullopt;
        if (!model) {
            return;
        }
        const auto& drawable = scenery_.item_model(*model);
        terrain::SceneryProp shown;
        shown.kind = item.item;
        shown.model = *model;
        shown.position = shown.centre = item.position;
        shown.transform = item.transform;
        if (const auto sphere = level::bounding_sphere_of(drawable, drawable.initial_pose(), item.transform)) {
            shown.centre = sphere->centre * level::world_units_per_level_unit;
            shown.radius = sphere->radius * level::world_units_per_level_unit;
        }
        shade(shown);
        dropped.push_back(shown);
    };
    for (const auto& item : simulation_->items().all()) {
        show(item.ground_item);
    }
    for (const auto& missile : simulation_->missiles()) {
        show(missile.ground_item);
    }
    scenery_.set_items(player_block, dropped);
    missiles_shown_ = !simulation_->missiles().empty();
}

void OverworldScene::use(std::uint32_t object) {
    if (simulation_) {
        simulation_->use(object, seconds_);
    }
}

std::vector<level::PropSound> OverworldScene::prop_sounds() const {
    std::vector<level::PropSound> sounds;
    for (const auto& [number, block] : blocks_) {
        sounds.insert(sounds.end(), block.scenery.sounds.begin(), block.scenery.sounds.end());
        for (auto sound : block.placed.sounds) {
            sound.position = sound.position + (simulation_ ? simulation_->prop_offset(sound.object) : formats::Vec3{});
            sounds.push_back(sound);
        }
    }
    return sounds;
}

void OverworldScene::add_emitters(const terrain::LoadedBlock& block) {
    for (const auto* emitters : {&block.scenery.emitters, &block.placed.emitters}) {
        for (const auto& made : *emitters) {
            auto emitter = made;
            if (simulation_ && made.object != 0) {
                emitter.position = made.position + simulation_->prop_offset(made.object);
            }
            if (const auto id = effects_.add_emitter(emitter)) {
                effects_.warm_up(*id, obstacle());
                block_emitters_[block.number].push_back({*id, made});
            }
        }
    }
}

simulation::ModelledProp OverworldScene::modelled(const terrain::SceneryProp& prop) const {
    const auto prop_model = [&](std::size_t model) {
        return simulation::PropModel{&scenery_.model(model), &prop_animations_.at(model), std::nullopt};
    };
    level::PlacedProp placed{prop.kind, prop.model, prop.position, {0.0F, prop.heading, 0.0F}, prop.transform};
    // 1.5C `00530c70`, Steam `005628d0`.
    constexpr std::uint16_t used_unseen = 504;
    placed.object = prop.object;
    placed.used_unseen = prop.kind == used_unseen;
    simulation::ModelledProp made{placed, formats::PropRecord::parse(tables_.prop_kinds->record(prop.kind)),
                                  prop_model(prop.model)};
    if (prop.second_model && scenery_.has_model(*prop.second_model)) {
        made.prop.second_model = prop.second_model;
        made.second_model = prop_model(*prop.second_model);
    }
    return made;
}

std::optional<simulation::SolidProp> OverworldScene::solid_of(const terrain::SceneryProp& prop) const {
    // shortcut: a prop with a moving model collides in its initial pose; have the collision follow it as in a level
    // once one stands in somebody's way.
    const auto kind = formats::PropRecord::parse(tables_.prop_kinds->record(prop.kind));
    const auto& model = scenery_.model(prop.model);
    return simulation::solid_prop(kind, prop.position, model, model.initial_pose(), prop.transform, prop.widening);
}

void OverworldScene::add_solids(const terrain::LoadedBlock& block) {
    std::vector<simulation::SolidProp> solids;
    for (const auto& prop : block.scenery.props) {
        if (auto solid = solid_of(prop)) {
            solids.push_back(std::move(*solid));
        }
    }
    simulation_->obstacles().set_props(block.number, std::move(solids));
}

void OverworldScene::settle_monsters(std::uint32_t block, terrain::Monsters monsters) {
    bool inhabited = false;
    for (auto& inhabitant : inhabitants_) {
        if (inhabitant.block != block) {
            continue;
        }
        auto& actor = simulation_->actors()[inhabitant.actor];
        inhabitant.monster.reset();
        inhabitant.pieces.clear();
        const auto found = std::ranges::find(monsters.numbers, actor.creature.number);
        if (found == monsters.numbers.end()) {
            continue;
        }
        inhabited = true;
        const auto index = static_cast<std::size_t>(found - monsters.numbers.begin());
        const auto& monster = monsters.monsters[index];
        inhabitant.monster = index;
        inhabitant.centre = glm::inverse(to_world(monster.transform)) *
                            glm::vec4(monster.centre.x, monster.centre.y, monster.centre.z, 1.0F);
        const auto body_type = actor.creature.body_type;
        for (std::size_t i = 0; i < monsters.pieces.size(); ++i) {
            const auto& piece = monsters.pieces[i];
            if (piece.monster == index && !piece.bone) {
                inhabitant.pieces.push_back({i, &worn_animations_.at({piece.model, body_type})});
            }
        }
        if (inhabitant.animations == nullptr) {
            inhabitant.animations = &body_animations_.at(body_type);
            actor.start(*inhabitant.animations, 0.0F, seconds_);
        }
    }
    if (inhabited) {
        inhabited_[block] = std::move(monsters);
    }
}

void OverworldScene::add_spawned(const level::Spawn& spawn) {
    const auto gear = tables_.gear();
    // The simulation has put it where it stands.
    const auto stays = [](const formats::Vec3&) { return std::optional<formats::Vec3>(); };
    const auto creature = level::spawned(spawn, *tables_.monsters, tables_.bodies, true, stays, &gear);
    if (const auto actor = creature ? cast_->add(*simulation_, *creature) : std::nullopt) {
        arriving_.push_back({*creature, *actor});
    }
}

SpawnedCreatureModels OverworldScene::lacking(const level::Creature& creature) {
    const auto body_type = creature.body_type;
    SpawnedCreatureModels wanted;
    wanted.body_type = body_type;
    const auto request_model = [&](SpawnedCreatureModels::Animated& part, const model::Drawable* loaded,
                                   const model::AnimationSet& animations) {
        part.wanted = loaded == nullptr;
        part.numbers = cast_->missing_from(animations, body_type);
        if (loaded != nullptr && !part.numbers.empty()) {
            part.model = loaded->models.front();
        }
    };
    request_model(wanted.body, scenery_.has_body(body_type) ? &scenery_.body(body_type) : nullptr,
                  body_animations_[body_type]);
    const auto ask_for_piece = [&](const level::Attachment& attachment) {
        const auto item_model = attachment.model;
        if (attachment.socket) {
            if (!scenery_.has_item_model(item_model)) {
                wanted.held[item_model];
            }
            return;
        }
        SpawnedCreatureModels::Animated part;
        const bool is_loaded = scenery_.has_worn_model(item_model, body_type);
        request_model(part, is_loaded ? &scenery_.worn_model(item_model, body_type) : nullptr,
                      worn_animations_[{item_model, body_type}]);
        if (part.wanted || !part.numbers.empty()) {
            wanted.worn[item_model] = std::move(part);
        }
    };
    std::ranges::for_each(creature.gear, ask_for_piece);
    std::ranges::for_each(creature.put_away, ask_for_piece);
    if (!creature.swaps.empty() && !scenery_.has_dressed_body(body_type, creature.swaps)) {
        wanted.swaps = creature.swaps;
    }
    return wanted;
}

void OverworldScene::take(SpawnedCreatureModels brought) {
    const auto body_type = brought.body_type;
    const auto loaded = [](const std::optional<model::Drawable>& drawable) {
        return drawable && !drawable->models.empty();
    };
    if (loaded(brought.body.drawable) && !scenery_.has_body(body_type)) {
        scenery_.set_body(body_type, std::move(*brought.body.drawable));
    }
    add_to(body_animations_[body_type], brought.body.animations);
    for (auto& [item_model, part] : brought.worn) {
        if (loaded(part.drawable) && !scenery_.has_worn_model(item_model, body_type)) {
            scenery_.set_worn_model(item_model, body_type, std::move(*part.drawable));
        }
        add_to(worn_animations_[{item_model, body_type}], part.animations);
    }
    for (auto& [item_model, drawable] : brought.held) {
        if (loaded(drawable) && !scenery_.has_item_model(item_model)) {
            scenery_.set_item_model(item_model, std::move(*drawable));
        }
    }
    if (brought.swaps && loaded(brought.dressed) && !scenery_.has_dressed_body(body_type, *brought.swaps)) {
        scenery_.set_dressed_body(body_type, std::move(*brought.swaps), std::move(*brought.dressed));
    }
}

void OverworldScene::show_arrived() {
    while (!arriving_.empty()) {
        const auto& oldest = arriving_.front();
        if (!brought_.valid()) {
            if (auto wanted = lacking(oldest.creature); !wanted.empty()) {
                brought_ = load_async(*cast_, std::move(wanted));
            }
        }
        if (brought_.valid()) {
            if (brought_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
                return;
            }
            take(brought_.get());
        }
        show_spawned(oldest.creature, oldest.actor);
        arriving_.pop_front();
    }
}

// shortcut: a creature that has gone keeps its place among the actors, and among those drawn until none of the spawned
// is left; free both once a long play is seen to slow down.
void OverworldScene::show_spawned(const level::Creature& creature, std::size_t actor) {
    const auto is_made = [](const Inhabitant& inhabitant) { return inhabitant.block == spawned_block; };
    if (std::ranges::none_of(inhabitants_, [&](const Inhabitant& inhabitant) {
            return is_made(inhabitant) && !actor_of(inhabitant).life.gone();
        })) {
        std::erase_if(inhabitants_, is_made);
        inhabited_.erase(spawned_block);
    }
    const auto gear = tables_.gear();
    const terrain::MonsterTables tables{
        *tables_.monsters,
        tables_.bodies,
        [&](std::size_t body) -> const std::vector<formats::Vec3>* {
            if (!scenery_.has_body(body)) {
                return nullptr;
            }
            const auto [bounds, is_new] = bounds_of_bodies_.try_emplace(body);
            if (is_new) {
                const auto& drawable = scenery_.body(body);
                bounds->second = level::bounds_vertices(drawable, drawable.initial_pose());
            }
            return &bounds->second;
        },
        &gear,
        [&](std::size_t body, std::string_view bone) { return scenery_.body(body).bone_of(bone); },
        [&](std::size_t item_model, std::optional<std::size_t> worn_by) {
            return worn_by ? scenery_.has_worn_model(item_model, *worn_by) : scenery_.has_item_model(item_model);
        },
        [&](std::size_t body, const std::vector<data::TextureSwap>& swaps) {
            return scenery_.has_dressed_body(body, swaps);
        }};
    auto monsters = inhabited_[spawned_block];
    bool drawn = false;
    try {
        drawn = terrain::add_monster(monsters, creature, tables);
    } catch (const std::exception& error) {
        install_.report("monster " + std::to_string(creature.kind) + ": " + error.what());
    }
    if (!drawn) {
        // Nobody fights what cannot be seen.
        auto& unseen = simulation_->actors()[actor];
        unseen.life.leave();
        unseen.moved = true;
        ++left_out_.monsters;
        return;
    }
    inhabitants_.push_back({actor, spawned_block});
    settle_monsters(spawned_block, std::move(monsters));
}

void OverworldScene::advance(float seconds, const glm::dvec3& camera, const std::optional<simulation::Target>& player) {
    seconds_ += std::max(seconds, 0.0F);
    if (simulation_) {
        simulation_->set_effect_surroundings(surroundings());
        simulation_->update(seconds, seconds_, player);
        for (const auto& spawn : simulation_->take_spawns()) {
            add_spawned(spawn);
        }
        show_arrived();
        launch_effects(effects_, *simulation_, surroundings());
        show_beams(effects_, *simulation_, tables_.scene_rules.beams);
        emitters_of_items_.follow(effects_, *simulation_);
        const bool has_new_model = item_models_.add_one_read();
        if (const auto changes = simulation_->items().changes(); std::exchange(item_changes_, changes) != changes) {
            for (const auto& [number, block] : blocks_) {
                show_items_of(number);
            }
            show_dropped_items();
        } else if (has_new_model || missiles_shown_ || !simulation_->missiles().empty()) {
            show_dropped_items();
        }
        show_changed_props();
        show_inhabitants(camera);
        show_player();
    }
    const auto around = surroundings();
    if (simulation_) {
        emitters_of_creatures_.follow(effects_, simulation_->hand_emitters(), around);
        effects_of_statuses_.follow(effects_, simulation_->status_visuals(), around);
    }
    effects_.advance(seconds, obstacle(), vec3(camera), around);
    scenery_.advance(seconds);
    sky_.advance(seconds);
}

void OverworldScene::show_inhabitants(const glm::dvec3& camera) {
    for (auto& [block, monsters] : inhabited_) {
        render::SceneryRenderer::Poses poses;
        poses.monsters.resize(monsters.monsters.size());
        poses.pieces.resize(monsters.pieces.size());
        for (auto& inhabitant : inhabitants_) {
            if (inhabitant.block != block || !inhabitant.monster) {
                continue;
            }
            const auto& actor = actor_of(inhabitant);
            const auto* playing = actor.playing();
            auto& monster = monsters.monsters[*inhabitant.monster];
            place(monster, actor.creature, inhabitant.centre);
            if (!actor.is_seen()) {
                std::fill_n(monster.transform.begin(), 12, 0.0F);
            }
            for (auto& piece : monsters.pieces) {
                if (piece.monster == *inhabitant.monster && piece.bone) {
                    piece.scale_relative_to_body =
                        simulation_->has_lost(actor, piece.model)
                            ? 0.0F
                            : model::size_against_body(
                                  tables_.item_models.find(piece.model)->scale,
                                  tables_.bodies.body_type(actor.creature.body_type).model.scale);
                }
            }
            if (playing == nullptr || distance_to(actor.creature.position, camera) > view_distance) {
                continue;
            }
            const auto body_type = actor.creature.body_type;
            inhabitant.pose = model::pose_at(scenery_.body(body_type), *inhabitant.animations, *playing, seconds_);
            poses.monsters[*inhabitant.monster] = &inhabitant.pose;
            for (auto& piece : inhabitant.pieces) {
                piece.pose = model::pose_at(scenery_.worn_model(monsters.pieces[piece.index].model, body_type),
                                            *piece.animations, *playing, seconds_);
                poses.pieces[piece.index] = &piece.pose;
            }
        }
        scenery_.set_monsters(block, monsters.monsters, monsters.pieces, monsters.dressed, poses);
    }
}

void OverworldScene::set_player(std::size_t body_type, const formats::Vec3& feet, float heading, std::uint8_t style,
                                const level::PlayerOutfit& dress) {
    simulation_->set_player({body_type, feet, heading, tables_.actions, style});
    dress_player(style, dress);
}

SpawnedCreatureModels OverworldScene::lacking_for_player(std::uint8_t style, const level::PlayerOutfit& dress) const {
    const auto body_type = simulation_->player()->body_type();
    const auto number = static_cast<std::int32_t>(body_type);
    const auto gear = tables_.gear();
    SpawnedCreatureModels wanted;
    wanted.body_type = body_type;
    if (!player_animations_.contains(style)) {
        wanted.body.numbers = simulation_->player()->animations(style);
        wanted.body.model = scenery_.body(player_scenery_body).models.front();
    }
    auto swaps = level::player_texture_swaps(number, dress.look, level::armour_of_player(dress.worn, gear),
                                             tables_.body_textures);
    if (!swaps.empty() && !scenery_.has_dressed_body(player_scenery_body, swaps)) {
        wanted.swaps = std::move(swaps);
    }
    for (const auto& attachment : level::attachments_of_player(number, dress, gear)) {
        if (attachment.socket) {
            if (!item_models_.contains(attachment.model)) {
                wanted.held[attachment.model];
            }
        } else if (!player_worn_animations_.contains({style, attachment.model})) {
            auto& part = wanted.worn[attachment.model];
            part.wanted = !scenery_.has_worn_model(attachment.model, player_scenery_body);
            part.numbers = simulation_->player()->animations(style);
            if (!part.wanted) {
                part.model = scenery_.worn_model(attachment.model, player_scenery_body).models.front();
            }
        }
    }
    return wanted;
}

void OverworldScene::take_for_player(std::uint8_t style, SpawnedCreatureModels brought) {
    player_animations_.try_emplace(style, std::move(brought.body.animations));
    if (brought.swaps && brought.dressed && !brought.dressed->models.empty() &&
        !scenery_.has_dressed_body(player_scenery_body, *brought.swaps)) {
        scenery_.set_dressed_body(player_scenery_body, std::move(*brought.swaps), std::move(*brought.dressed));
    }
    for (auto& [item_model, drawable] : brought.held) {
        item_models_.add(item_model, [&held = drawable] { return std::move(held); });
    }
    for (auto& [item_model, part] : brought.worn) {
        if (part.drawable && !part.drawable->models.empty() &&
            !scenery_.has_worn_model(item_model, player_scenery_body)) {
            scenery_.set_worn_model(item_model, player_scenery_body, std::move(*part.drawable));
        }
        if (scenery_.has_worn_model(item_model, player_scenery_body)) {
            player_worn_animations_.try_emplace({style, item_model}, std::move(part.animations));
        }
    }
}

void OverworldScene::dress_player(std::uint8_t style, const level::PlayerOutfit& dress) {
    auto& player = *simulation_->player();
    if (drawn_player_ && drawn_player_->dress == dress && player.style() == style) {
        return;
    }
    const auto body_type = player.body_type();
    const auto number = static_cast<std::int32_t>(body_type);
    const auto gear = tables_.gear();
    if (!scenery_.has_body(player_scenery_body)) {
        auto bare = models_->load_body(body_type);
        if (!bare || bare->models.empty()) {
            throw std::runtime_error("the game has no body type " + std::to_string(body_type));
        }
        scenery_.set_body(player_scenery_body, std::move(*bare));
    }
    Cast cast(install_, tables_, *models_);
    cast.add(player, style);
    if (!drawn_player_) {
        take_for_player(style, cast.bring(lacking_for_player(style, dress)));
    } else if (!fitting_.is_done(
                   style, dress, cast, [&] { return lacking_for_player(style, dress); },
                   [&](std::uint8_t player_style, SpawnedCreatureModels brought) {
                       take_for_player(player_style, std::move(brought));
                   })) {
        return;
    }
    player.redress(style, dress.is_right_handed);
    auto& drawn = drawn_player_.emplace();
    drawn.dress = dress;
    if (auto swaps = level::player_texture_swaps(number, dress.look, level::armour_of_player(dress.worn, gear),
                                                 tables_.body_textures);
        scenery_.has_dressed_body(player_scenery_body, swaps)) {
        drawn.dressed.push_back({0, std::move(swaps)});
    }
    for (const auto& attachment : level::attachments_of_player(number, dress, gear)) {
        if (const auto worn = player_worn_animations_.find({style, attachment.model});
            !attachment.socket && worn != player_worn_animations_.end()) {
            drawn.posed.push_back({drawn.pieces.size(), &worn->second});
            drawn.pieces.push_back({0, attachment.model, std::nullopt, 1.0F});
            continue;
        }
        const auto bone =
            attachment.socket
                ? scenery_.body(player_scenery_body).bone_of(tables_.attachments.sockets[*attachment.socket])
                : std::nullopt;
        const auto model = bone ? item_models_.load(attachment.model) : std::nullopt;
        if (!model) {
            ++left_out_.pieces;
            continue;
        }
        drawn.pieces.push_back({0, *model, bone,
                                model::size_against_body(tables_.item_models.find(attachment.model)->scale,
                                                         tables_.bodies.body_type(body_type).model.scale)});
    }
    const auto& drawable = scenery_.body(player_scenery_body);
    drawn.animations = &player_animations_.at(style);
    const auto transform = level::transform_of(player.drawn(), tables_.bodies);
    if (const auto sphere = level::bounding_sphere_of(drawable, drawable.initial_pose(), transform)) {
        const auto centre = sphere->centre * level::world_units_per_level_unit;
        drawn.centre = glm::inverse(to_world(transform)) * glm::vec4(centre.x, centre.y, centre.z, 1.0F);
        drawn.shown.radius = sphere->radius * level::world_units_per_level_unit;
    }
    drawn.shown.model = player_scenery_body;
    drawn.shown.is_player = true;
    player.start(*drawn.animations, seconds_);
    show_player();
}

void OverworldScene::show_player() {
    if (!drawn_player_) {
        return;
    }
    const auto& player = *simulation_->player();
    place(drawn_player_->shown, player.drawn(), drawn_player_->centre);
    drawn_player_->pose =
        model::pose_at(scenery_.body(player_scenery_body), *drawn_player_->animations, player.playing(), seconds_);
    render::SceneryRenderer::Poses poses{{&drawn_player_->pose}, {}};
    poses.pieces.resize(drawn_player_->pieces.size());
    for (auto& piece : drawn_player_->posed) {
        const auto& model = scenery_.worn_model(drawn_player_->pieces[piece.index].model, player_scenery_body);
        piece.pose = model::pose_at(model, *piece.animations, player.playing(), seconds_);
        poses.pieces[piece.index] = &piece.pose;
    }
    scenery_.set_monsters(player_block, {drawn_player_->shown}, drawn_player_->pieces, drawn_player_->dressed, poses);
}

void OverworldScene::place(terrain::SceneryProp& monster, const level::Creature& creature,
                           const glm::vec4& centre_in_model) const {
    monster.position = creature.position;
    monster.transform = level::transform_of(creature, tables_.bodies);
    const auto centre = to_world(monster.transform) * centre_in_model;
    monster.centre = {centre.x, centre.y, centre.z};
    shade(monster);
}

void OverworldScene::shade(terrain::SceneryProp& thing) const {
    thing.shade = terrain::smooth_shade_under(
        [&](std::int32_t x, std::int32_t z) { return land_.shade_at(x, z); }, thing.centre.x, thing.centre.z);
    thing.ground = static_cast<float>(land_.height_at(thing.centre.x, thing.centre.z));
}

const OverworldScene::Inhabitant* OverworldScene::drawn_inhabitant(std::uint32_t creature) const {
    const auto found = std::ranges::find_if(inhabitants_, [&](const Inhabitant& inhabitant) {
        return inhabitant.monster && inhabited_.contains(inhabitant.block) &&
               actor_of(inhabitant).creature.number == creature;
    });
    return found != inhabitants_.end() ? &*found : nullptr;
}

bool OverworldScene::draws(std::uint32_t creature) const {
    return drawn_player_ && (creature == level::player_number || drawn_inhabitant(creature) != nullptr);
}

void OverworldScene::draw_portrait(VkCommandBuffer commands, VkExtent2D extent, const TakePortrait& take,
                                   std::uint32_t of) {
    if (!draws(of)) {
        return;
    }
    const auto& player = *simulation_->player();
    const auto* inhabitant = of != level::player_number ? drawn_inhabitant(of) : nullptr;
    const auto* actor = inhabitant != nullptr ? &actor_of(*inhabitant) : nullptr;
    const auto creature = actor != nullptr ? actor->creature : player.drawn();
    const auto& centre = inhabitant != nullptr ? inhabitant->centre : drawn_player_->centre;
    auto turned = drawn_player_->shown;
    auto pieces = drawn_player_->pieces;
    auto dressed = drawn_player_->dressed;
    // Of the pieces with their own skeleton.
    std::vector<model::Pose> poses_of_pieces;
    render::SceneryRenderer::Poses poses;
    if (inhabitant != nullptr) {
        const auto number = *inhabitant->monster;
        const auto& monsters = inhabited_.at(inhabitant->block);
        turned = monsters.monsters[number];
        pieces.clear();
        dressed.clear();
        for (const auto& look : monsters.dressed) {
            if (look.monster == number) {
                dressed.push_back({0, look.swaps});
            }
        }
        poses_of_pieces.reserve(monsters.pieces.size());
        for (auto piece : monsters.pieces) {
            if (piece.monster != number) {
                continue;
            }
            piece.monster = 0;
            pieces.push_back(piece);
            poses.pieces.push_back(nullptr);
            if (!piece.bone) {
                poses.pieces.back() = &poses_of_pieces.emplace_back(
                    portrait_pose(scenery_.worn_model(piece.model, creature.body_type),
                                  worn_animations_.at({piece.model, creature.body_type})));
            }
        }
    } else {
        poses.pieces.resize(pieces.size());
        poses_of_pieces.reserve(drawn_player_->posed.size());
        for (const auto& piece : drawn_player_->posed) {
            poses.pieces[piece.index] = &poses_of_pieces.emplace_back(portrait_pose(
                scenery_.worn_model(pieces[piece.index].model, player_scenery_body), *piece.animations));
        }
    }
    const auto& body = scenery_.body(turned.model);
    const auto pose = portrait_pose(body, inhabitant != nullptr ? *inhabitant->animations : *drawn_player_->animations);
    poses.monsters.push_back(&pose);
    const auto portrait = take({creature, &body, &pose, centre, turned.radius, scenery_.factors, actor == nullptr},
                               tables_.bodies, 1.0F);
    place(turned, portrait.turned, centre);
    scenery_.set_monsters(player_block, {turned}, pieces, dressed, poses);
    auto light = portrait.light;
    light.position -= glm::vec3(portrait.camera.position);
    scenery_.draw_monsters_alone(commands, extent, player_block, portrait.camera.view_projection,
                                 portrait.camera.position, {{&light, 1}, portrait.ambient, portrait.specular});
    show_player();
}

void OverworldScene::draw(VkCommandBuffer commands, VkExtent2D extent, const Camera& camera,
                          const std::optional<LightBearer>& bearer) {
    const auto& [view_projection, position] = camera;
    const float daylight = tables_.segments.daylight_at(hour);
    if (sky_shown) {
        sky_.draw(commands, extent, view_projection,
                  {segment, position.x, position.z, hour, daylight, weather, fog_colour(position), under_water});
    }
    renderer_.textured = textured;
    renderer_.lit = lit;
    renderer_.roads = roads;
    renderer_.fog = fog_shown ? std::optional(fog(position)) : std::nullopt;
    renderer_.day = terrain::day_colours(rules_, daylight, terrain::under_red_sky(position.x, position.z));
    renderer_.lights = {rules_, {}, hour};
    scenery_.object_lights.clear();
    if (bearer) {
        renderer_.lights.sources.push_back(player_light_.on_ground(bearer->feet, bearer->heading, hour));
        scenery_.object_lights.push_back(player_light_.on_objects(bearer->feet, vec3(position), hour));
    }
    for (const auto& effect : effects_.lights()) {
        renderer_.lights.sources.push_back(effect.light.on_ground(effect.position));
        scenery_.object_lights.push_back(effect.light.on_overworld_objects(effect.position));
    }
    for (const auto& [block, emitters] : block_emitters_) {
        for (const auto& [id, made] : emitters) {
            const auto* light = made.object != 0 && simulation_ ? simulation_->added_light(made.object) : nullptr;
            if (light != nullptr) {
                const auto at = made.position + simulation_->prop_offset(made.object);
                scenery_.object_lights.push_back(light_of(*light).on_overworld_objects(at));
                scenery_.object_lights.back().special = false;
            }
        }
    }
    renderer_.draw(commands, extent, view_projection, position);
    if (has_scenery_) {
        scenery_.ground_lights = renderer_.lights.sources;
        scenery_.props_shown = props_shown;
        scenery_.placed_shown = placed_shown;
        scenery_.monsters_shown = monsters_shown;
        scenery_.gear_shown = gear_shown;
        scenery_.items_shown = items_shown;
        scenery_.cover_shown = cover_shown;
        scenery_.lit = lit;
        scenery_.day = renderer_.day;
        scenery_.hour = hour;
        scenery_.fog = renderer_.fog;
        scenery_.view_distance =
            static_cast<float>(double{settings_.view_distance} * view_distance / game_view_distance());
        scenery_.draw(commands, extent, view_projection, position);
    }
    if (water_shown) {
        renderer_.draw_water(commands, extent, view_projection, position, level::WaterMotion::at(seconds_));
    }
    // Where there is terrain the game lights a lit particle with the daylight.
    const effects::ParticleLighting by_day{renderer_.day.ground, {}};
    effects_.draw(commands, extent, {view_projection, position, 1.0F}, renderer_.fog,
                  [&](const formats::Vec3& centre, float radius) { return effect_lighting(centre, radius); },
                  [&](const formats::Vec3&) { return by_day; });
}

// The game applies no sunlight to the model of an effect.
std::optional<Effects::ModelLighting> OverworldScene::effect_lighting(const formats::Vec3& centre,
                                                                      float radius) const {
    if (!lit) {
        return std::nullopt;
    }
    // shortcut: the lights that props carry are left out; have the scenery renderer provide those in reach once an
    // effect with a lit model flies here.
    std::vector<level::PointLight> lights;
    for (const auto& light : scenery_.object_lights) {
        lights.push_back({light.position, light.range, light.colour, false, light.special});
    }
    return Effects::ModelLighting::of(level::lighting_of(lights, {}, centre, radius, tables_.prop_lights.usual),
                                      lights);
}

effects::Surroundings OverworldScene::surroundings() const {
    effects::Surroundings around = simulation_ ? simulation_->surroundings() : effects::Surroundings{};
    around.water_over = [this](const formats::Vec3& place) {
        return effects::surface_over(place, [this](const formats::Vec3& at) { return land_.under_water(at); });
    };
    around.ground_at = [this](const formats::Vec3& place) {
        return std::optional(static_cast<float>(land_.height_at(place.x, place.z)));
    };
    if (!simulation_) {
        return around;
    }
    const auto is_player = [this](std::uint32_t creature) {
        return creature < level::first_placed_creature && simulation_->player() != nullptr && drawn_player_;
    };
    const auto inhabitant_of = [this](std::uint32_t creature) {
        const auto found = std::ranges::find_if(inhabitants_, [&](const Inhabitant& inhabitant) {
            return actor_of(inhabitant).creature.number == creature;
        });
        return found != inhabitants_.end() ? &*found : nullptr;
    };
    around.socket_of = [=, this](std::uint32_t creature, std::uint8_t socket) -> std::optional<std::array<float, 16>> {
        const auto& sockets = tables_.attachments.sockets;
        const auto placed = [&](const level::Creature& drawn) {
            return glm::make_mat4(level::transform_of(drawn, tables_.bodies).data());
        };
        if (is_player(creature)) {
            return socket_transform(scenery_.body(player_scenery_body), drawn_player_->pose.bones,
                                    placed(simulation_->player()->drawn()), sockets, socket);
        }
        // A creature that plays no animation, or is too far away to be posed, has no pose here.
        const auto* inhabitant = inhabitant_of(creature);
        if (inhabitant == nullptr || !inhabitant->monster) {
            return std::nullopt;
        }
        const auto& drawn = actor_of(*inhabitant).creature;
        return socket_transform(scenery_.body(drawn.body_type), inhabitant->pose.bones, placed(drawn), sockets, socket);
    };
    return around;
}

effects::Obstacle OverworldScene::obstacle() const {
    return [this](const formats::Vec3& from, const formats::Vec3& to) -> std::optional<formats::Vec3> {
        const auto at = [&](float share) {
            return formats::Vec3{std::lerp(from.x, to.x, share), std::lerp(from.y, to.y, share),
                                 std::lerp(from.z, to.z, share)};
        };
        const auto is_underground = [&](const formats::Vec3& point) {
            return double{point.y} < land_.height_at(point.x, point.z);
        };
        const double length = std::hypot(to.x - from.x, to.y - from.y, to.z - from.z);
        const auto steps = static_cast<int>(std::ceil(length / (Terrain::cell_size * 0.5))) + 1;
        float over = 0.0F;
        for (int step = 1; step <= steps; ++step) {
            float under = static_cast<float>(step) / static_cast<float>(steps);
            if (!is_underground(at(under))) {
                over = under;
                continue;
            }
            constexpr int halvings = 12;
            for (int halving = 0; halving < halvings; ++halving) {
                const float middle = (over + under) * 0.5F;
                (is_underground(at(middle)) ? under : over) = middle;
            }
            return at(over);
        }
        return std::nullopt;
    };
}

camera::Barriers OverworldScene::barriers() const {
    camera::Barriers barriers;
    barriers.obstacle = simulation_ ? nearest_of(obstacle(), simulation_->obstacles()) : obstacle();
    barriers.ground = [this](const formats::Vec3& place) {
        return static_cast<float>(land_.height_at(place.x, place.z));
    };
    barriers.under_water = [this](const formats::Vec3& place) { return land_.under_water(place); };
    return barriers;
}

data::SegmentSettings OverworldScene::settings_at(const glm::dvec3& camera) const {
    if (under_water) {
        return terrain::under_water(rules_, settings_);
    }
    return terrain::under_red_sky(camera.x, camera.z) ? terrain::under_red_sky(settings_) : settings_;
}

data::FogColour::Rgb OverworldScene::fog_colour(const glm::dvec3& camera) const {
    return sky::fog_colour(tables_.segments.fog_colours, settings_at(camera).fog_colour,
                           tables_.segments.daylight_at(hour), weather);
}

level::Fog OverworldScene::fog(const glm::dvec3& camera) const {
    const auto fog = terrain::fog_of(settings_at(camera), as_colour(fog_colour(camera)));
    // A longer view distance does not push back the fog under water.
    return under_water ? fog : terrain::stretched(fog, static_cast<float>(view_distance / game_view_distance()));
}

double OverworldScene::game_view_distance() const {
    return std::max(double{settings_.view_distance}, double{terrain::fog_of(settings_, {}).wall_end});
}

} // namespace odl::scene

#include "terrain_view.h"

#include "actor.h"
#include "fly.h"
#include "game_files.h"
#include "launched_effects.h"
#include "model_library.h"
#include "sky_view.h"
#include "timing.h"
#include "window.h"

#include "engine/data/segment_table.h"
#include "engine/formats/io.h"
#include "engine/formats/image.h"
#include "engine/formats/terrain_files.h"
#include "engine/importer/import.h"
#include "engine/level/gear.h"
#include "engine/level/obstacles.h"
#include "engine/level/props.h"
#include "engine/level/scene_events.h"
#include "engine/level/walking.h"
#include "engine/level/water.h"
#include "engine/level/world_flags.h"
#include "engine/render/model_renderer.h"
#include "engine/render/scenery_renderer.h"
#include "engine/render/targets.h"
#include "engine/render/terrain_renderer.h"
#include "engine/sky/sky_models.h"
#include "engine/terrain/block_loader.h"
#include "engine/terrain/day.h"
#include "engine/terrain/ground.h"
#include "engine/terrain/party_light.h"
#include "engine/terrain/scenery.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <map>
#include <mutex>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace odl;
using formats::Terrain;

namespace {

constexpr std::string_view noise_folder = "terrmap";
constexpr std::string_view noise_file = "RGBBUMPMAP.BMP";
constexpr std::string_view road_folder = "roadway";
constexpr std::string_view road_textures = "roadway.al8";
constexpr std::string_view prop_kinds = "D6PROP.DAT";
constexpr std::string_view monster_kinds = "D6MONS.DAT";
constexpr std::string_view character_scripts = "NPCDATA.PAK";

// The overworld is the game's segment 0.
constexpr std::size_t overworld_segment = 0;
// The level that the scene logic knows its objects by.
constexpr std::uint32_t on_the_terrain = 0;
// As far over the ground as the camera of a level is over its floor at a waypoint. The camera
// carries the light of a member of the party whose feet are this far under it.
constexpr double camera_height_over_ground = 144.0 * 16.0;
constexpr float nearest = 32.0F;
// A block is unloaded only this far beyond the distance within which blocks are loaded.
constexpr double unload_margin = Terrain::block_size / 4.0;
constexpr std::size_t blocks_taken_a_frame = 4;
constexpr double min_view_distance = 8.0 * Terrain::cell_size;
constexpr double max_view_distance = 4096.0 * Terrain::cell_size;
constexpr double block_size = Terrain::block_size;
constexpr double overworld_size = block_size * Terrain::blocks_per_side;

data::SegmentTable segments_of(const TerrainOptions& options) {
    if (importer::import_needed(options.game_dir, options.import_dir)) {
        fs::create_directories(options.import_dir);
        importer::import_game(options.game_dir, options.import_dir);
    }
    return data::SegmentTable::parse(formats::read_file(options.import_dir / data::SegmentTable::file_name));
}

// What the scenery is made by. Nothing, with a word on why, for a game whose models cannot be
// had.
std::optional<terrain::ScenerySource> scenery_source(const TerrainOptions& options, const terrain::Rules& rules,
                                                     std::shared_ptr<const ModelLibrary>& models) {
    if (!options.props) {
        return std::nullopt;
    }
    try {
        const auto kinds = formats::find_file_ignoring_case(options.game_dir, prop_kinds);
        if (!kinds) {
            throw std::runtime_error("no " + std::string(prop_kinds) + " in " + formats::text_of(options.game_dir));
        }
        models = std::make_shared<const ModelLibrary>(options.game_dir, options.import_dir);
        std::function<std::optional<formats::Image>(std::size_t)> sprite;
        if (options.cover) {
            sprite = [models](std::size_t kind) -> std::optional<formats::Image> {
                const auto& file = models->sprite_kinds().kind(kind).file;
                try {
                    return models->sprite(file);
                } catch (const std::exception& error) {
                    std::cerr << "dlview: the sprite " << file << " of the ground cover: " << error.what() << '\n';
                    return std::nullopt;
                }
            };
        }
        using Read = std::optional<model::Drawable> (ModelLibrary::*)(std::size_t) const;
        const auto reading = [models](Read read, const char* what) {
            return [models, read, what](std::size_t number) -> std::optional<model::Drawable> {
                try {
                    if (auto drawable = ((*models).*read)(number)) {
                        return drawable;
                    }
                    std::cerr << "dlview: " << what << ' ' << number << ": the game has no file for it\n";
                } catch (const std::exception& error) {
                    std::cerr << "dlview: " << what << ' ' << number << ": " << error.what() << '\n';
                }
                return std::nullopt;
            };
        };
        std::optional<terrain::ScenerySource::Inhabitants> inhabitants;
        if (options.monsters || options.items) {
            const auto monsters = formats::find_file_ignoring_case(options.game_dir, monster_kinds);
            if (!monsters) {
                throw std::runtime_error("no " + std::string(monster_kinds) + " in " +
                                         formats::text_of(options.game_dir));
            }
            inhabitants = terrain::ScenerySource::Inhabitants{
                formats::RecordTable::parse(formats::read_file(*monsters), formats::MonsterRecord::size),
                models->bodies(),
                models->items(),
                models->item_models(),
                reading(&ModelLibrary::load_body, "body"),
                reading(&ModelLibrary::load_item_model, "item model"),
                models->attachments(),
                [models](std::size_t model, std::size_t body) -> std::optional<model::Drawable> {
                    try {
                        return models->load_worn(model, body);
                    } catch (const std::exception& error) {
                        std::cerr << "dlview: item model " << model << " on body " << body << ": " << error.what()
                                  << '\n';
                        return std::nullopt;
                    }
                },
                models->body_textures(),
                [models](std::size_t body, const std::vector<data::TextureSwap>& swaps)
                    -> std::optional<model::Drawable> {
                    try {
                        return models->load_dressed_body(body, swaps);
                    } catch (const std::exception& error) {
                        std::cerr << "dlview: body " << body << " as a monster is dressed: " << error.what() << '\n';
                        return std::nullopt;
                    }
                }};
        }
        return terrain::ScenerySource{
            formats::RecordTable::parse(formats::read_file(*kinds), formats::PropRecord::size), models->models(),
            reading(&ModelLibrary::load_model, "model"), models->sprite_kinds().kinds, std::move(sprite), rules,
            models->prop_lights(), std::move(inhabitants)};
    } catch (const std::exception& error) {
        std::cerr << "dlview: no scenery, " << error.what() << '\n';
        return std::nullopt;
    }
}

fs::path terrain_folder(const fs::path& game_dir) {
    const auto folder = formats::TerrainFiles::find(game_dir);
    if (!folder) {
        throw std::runtime_error("no overworld in " + formats::text_of(game_dir));
    }
    return *folder;
}

terrain::BlockSource block_source(const formats::TerrainFiles& files, const TerrainOptions& options) {
    auto source = terrain::BlockSource::reading(files);
    if (!options.placed && !options.monsters && !options.items) {
        source.placements.clear();
    }
    return source;
}

// The overworld on show and the camera over it.
class Stage {
public:
    Stage(render::TerrainRenderer& renderer, render::SceneryRenderer& scenery, SkyView& sky,
          render::BillboardRenderer& billboards, render::ModelRenderer& effect_models, const TerrainOptions& options)
        : water_shown(options.water), cover_shown(options.cover), placed_shown(options.placed),
          monsters_shown(options.monsters), gear_shown(options.gear), items_shown(options.items),
          fog_shown(options.fog), party_light_shown(options.party_light),
          sky_shown(options.sky), noticed(options.noticed),
          hour(std::clamp(options.hour, 0.0F, 24.0F)),
          steam_release_(is_steam_release(options.game_dir)),
          weather(steam_release_ ? std::min(options.weather, sky::weather_count - 1) : sky::fair_weather),
          renderer_(renderer), scenery_(scenery), sky_(sky), files_(terrain_folder(options.game_dir)),
          segments_(segments_of(options)),
          rules_(steam_release_ ? terrain::steam_rules : terrain::collectors_rules),
          party_light_(steam_release_ ? terrain::steam_party_light : terrain::collectors_party_light),
          lens_(steam_release_, options.field_of_view),
          loader_(block_source(files_, options),
                  formats::read_indexed_bmp(read_in(options.game_dir, noise_folder, noise_file)),
                  with_inhabitants(scenery_source(options, rules_, models_), options)),
          effects_(options.game_dir, options.import_dir, billboards, effect_models, models_.get()) {
        has_props_ = models_ != nullptr;
        if (models_) {
            scenery_.rules = rules_;
            scenery_.factors = models_->prop_lights().usual;
        }
        try {
            if (models_) {
                sky_.load_models(*models_);
            } else {
                sky_.load_models(ModelLibrary(options.game_dir, options.import_dir));
            }
        } catch (const std::exception& error) {
            std::cerr << "dlview: no models in the sky, " << error.what() << '\n';
        }
        const auto& segment = segments_.segment(overworld_segment);
        if (!segment.settings || !segment.settings->terrain) {
            throw std::runtime_error("the imported segments have no overworld");
        }
        settings_ = *segment.settings;
        view_distance_ = options.view_distance ? double{*options.view_distance} * Terrain::cell_size
                                               : game_view_distance();
        for (const auto& entry : segment.entries) {
            arrivals_.push_back(entry.arrival);
        }
        if (arrivals_.empty() && segment.arrival) {
            arrivals_.push_back(*segment.arrival);
        }

        const auto roads = frames_of(read_in(options.game_dir, road_folder, road_textures));
        const auto water = water_textures(options.game_dir, settings_.water_texture);
        has_water_ = water.has_value();
        renderer_.load({static_cast<std::uint32_t>(files_.textures().textures.size()),
                        static_cast<std::uint32_t>(formats::TerrainTextureIndex::texture_size), roads,
                        water ? &*water : nullptr});
        renderer_.textured = options.textured;
        renderer_.lit = options.lit;
        renderer_.roads = options.roads;
        renderer_.texture_inset = rules_.texture_inset;

        if (options.arrival) {
            const auto found = std::find_if(segment.entries.begin(), segment.entries.end(),
                                            [&](const data::SegmentEntry& entry) {
                                                return entry.number == *options.arrival;
                                            });
            if (found == segment.entries.end()) {
                throw std::runtime_error("the overworld has no arrival " + std::to_string(*options.arrival));
            }
            move_camera_to(static_cast<std::size_t>(found - segment.entries.begin()));
        } else {
            move_camera_to(0);
        }
        if (options.position) {
            camera_position = *options.position;
            look = {};
        }
        look.yaw = options.yaw.value_or(look.yaw);
        look.pitch = options.pitch.value_or(look.pitch);
        start_camera_position_ = camera_position;
        start_look_ = look;
        if (options.launch) {
            launch(*options.launch);
        }
        emit_ = options.emit;
        emit();
    }

    void emit() {
        if (emit_) {
            const auto ahead = look.ahead();
            effects_.emit(*emit_, camera_in_world_units(), {ahead.x, ahead.y, ahead.z}, ground_in_the_way());
        }
    }

    // The nearest character that the camera looks at hears it, if that is near enough.
    void speak() {
        const auto ahead = look.ahead();
        Inhabitant* spoken_to = nullptr;
        float closest = std::numeric_limits<float>::infinity();
        for (auto& inhabitant : inhabitants_) {
            const auto along = inhabitant.actor.seen_along(camera_in_world_units(), {ahead.x, ahead.y, ahead.z});
            if (monsters_shown && along && *along < closest) {
                spoken_to = &inhabitant;
                closest = *along;
            }
        }
        if (spoken_to != nullptr) {
            spoken_to->actor.life.speak();
        }
    }

    void launch(effects::EffectKind kind) {
        const auto ahead = look.ahead();
        effects_.launch(kind, camera_in_world_units(), {ahead.x, ahead.y, ahead.z}, ground_in_the_way());
    }

    // Only its orientation is used; the camera position is `camera_position`.
    Fly look;
    glm::dvec3 camera_position{0.0};
    bool water_shown = true;
    bool props_shown = true;
    bool cover_shown = true;
    bool placed_shown = true;
    bool monsters_shown = true;
    bool gear_shown = true;
    bool items_shown = true;
    bool fog_shown = true;
    bool party_light_shown = true;
    bool sky_shown = true;
    // Whether the creatures take the camera for a member of the party.
    bool noticed = true;
    float hour = 12.0F;

private:
    bool steam_release_ = false;

public:
    std::size_t weather = sky::fair_weather;
    // For the title; 0 before any were counted.
    long frames_a_second = 0;

    void move(glm::vec3 along) {
        look.position = glm::vec3(0.0F);
        look.move(along);
        camera_position += glm::dvec3(look.position);
        look.position = glm::vec3(0.0F);
    }

    void back_to_start() {
        camera_position = start_camera_position_;
        look = start_look_;
    }

    // Places the camera where the party arrives by an entry, looking along the entry's heading;
    // over the centre of the overworld when the game has no arrivals.
    void move_camera_to(std::size_t arrival) {
        look = {};
        if (arrivals_.empty()) {
            const double centre = block_size * Terrain::blocks_per_side / 2.0;
            camera_position = {centre, ground_at(centre, centre) + camera_height_over_ground, centre};
            return;
        }
        arrival_ = arrival % arrivals_.size();
        const auto& place = arrivals_[arrival_];
        const double x = place.x;
        const double z = place.z;
        camera_position = {x, ground_at(x, z) + camera_height_over_ground, z};
        look.yaw = static_cast<float>(place.heading) * 2.0F * std::numbers::pi_v<float> /
                   static_cast<float>(data::SegmentArrival::heading_units_per_turn);
    }

    void step_arrival(bool forwards) {
        const auto count = arrivals_.size();
        if (count != 0) {
            move_camera_to((arrival_ + (forwards ? 1 : count - 1)) % count);
        }
    }

    void step_hour(float hours) { hour = std::fmod(hour + hours + 24.0F, 24.0F); }

    void show_or_hide_roads() { renderer_.roads = !renderer_.roads; }

    void step_weather(bool forwards) {
        if (steam_release_) {
            weather = (weather + (forwards ? 1 : sky::weather_count - 1)) % sky::weather_count;
        }
    }

    void scale_view_distance(double times) {
        view_distance_ = std::clamp(view_distance_ * times, min_view_distance, max_view_distance);
    }

    // Requests the blocks within the view distance that are not loaded, the nearest first,
    // unloads those out of range, and takes at most `most` of those that are ready.
    void stream(std::size_t most) {
        const double far = view_distance();
        // To the nearest of a block and of the monsters that have left it.
        std::array<double, Terrain::block_count> distances{};
        for (std::uint32_t block = 0; block < Terrain::block_count; ++block) {
            distances[block] = distance_to(block);
        }
        for (const auto& inhabitant : inhabitants_) {
            auto& distance = distances[inhabitant.block];
            distance = std::min(distance, distance_to(inhabitant.actor.creature.position));
        }
        std::vector<std::pair<double, std::uint32_t>> missing;
        for (std::uint32_t block = 0; block < Terrain::block_count; ++block) {
            const double away = distances[block];
            if (renderer_.has_block(block)) {
                if (away > far + unload_margin) {
                    renderer_.drop_block(block);
                    scenery_.drop_block(block);
                    inhabited_.erase(block);
                    obstacles_.drop_props(block);
                    if (const auto dropped = block_emitters_.extract(block)) {
                        std::for_each(dropped.mapped().begin(), dropped.mapped().end(),
                                      [&](effects::Emitters::Id id) { effects_.remove_emitter(id); });
                    }
                }
            } else if (away <= far) {
                missing.emplace_back(away, block);
            }
        }
        std::sort(missing.begin(), missing.end());
        std::vector<std::uint32_t> wanted;
        for (const auto& nearest_first : missing) {
            wanted.push_back(nearest_first.second);
        }
        loader_.request(wanted);
        for (auto& block : loader_.take(most)) {
            if (block.failure) {
                std::cerr << "dlview: block " << block.number << " of the overworld is left out: " << *block.failure
                          << '\n';
                continue;
            }
            for (const auto& texture : block.textures) {
                renderer_.set_texture(texture.number, texture.levels);
            }
            for (auto& model : block.models) {
                scenery_.set_model(model.number, std::move(model.drawable));
            }
            for (auto& body : block.bodies) {
                body_animations_[body.number] = std::move(body.animations);
                scenery_.set_body(body.number, std::move(body.drawable));
            }
            for (auto& model : block.item_models) {
                scenery_.set_item_model(model.number, std::move(model.drawable));
            }
            for (auto& worn : block.worn) {
                worn_animations_[{worn.item_model, worn.body}] = std::move(worn.animations);
                scenery_.set_worn_model(worn.item_model, worn.body, std::move(worn.drawable));
            }
            for (auto& dressed : block.dressed) {
                scenery_.set_dressed_body(dressed.body, std::move(dressed.swaps), std::move(dressed.drawable));
            }
            for (const auto& image : block.images) {
                const float sway = models_->sprite_kinds().kind(image.kind).sway;
                scenery_.set_sprite_kind(image.kind, image.image, sway);
            }
            if (distances[block.number] <= far + unload_margin) {
                const auto corner = corner_of(block.number);
                renderer_.set_block(block.number, {corner.x, 0.0, corner.y}, block.mesh);
                scenery_.set_block(block.number, block.scenery.props, block.scenery.lights);
                scenery_.set_placed(block.number, block.placed.props, block.placed.lights);
                scenery_.set_monsters(block.number, block.monsters.monsters, block.monsters.pieces,
                                      block.monsters.dressed);
                scenery_.set_items(block.number, block.items.items);
                scenery_.set_cover(block.number, block.cover.sprites);
                // shortcut: no warm-up as in a level, so a flame fills in over its particles'
                // life once its block is loaded; step the new emitters alone if that shows.
                for (const auto* scenery : {&block.scenery, &block.placed}) {
                    for (const auto& emitter : scenery->emitters) {
                        if (const auto id = effects_.add_emitter(emitter)) {
                            block_emitters_[block.number].push_back(*id);
                        }
                    }
                }
            }
            monsters_left_out_ += block.monsters.refused + block.monsters.without_model;
            pieces_skipped_ += block.monsters.pieces_skipped;
            if (!inhabitants_.empty() && scenery_.has_block(block.number)) {
                settle(block.number, std::move(block.monsters));
                std::vector<level::SolidProp> solid;
                for (const auto* scenery : {&block.scenery, &block.placed}) {
                    for (const auto& prop : scenery->props) {
                        const auto kind = formats::PropRecord::parse(prop_kinds_.record(prop.kind));
                        // shortcut: one whose model moves blocks where it was at first, have it
                        // follow as in a level once one stands in somebody's way.
                        const auto& model = scenery_.model(prop.model);
                        if (auto made = level::solid_prop(kind, prop.position, model, model.initial_pose(),
                                                          prop.transform)) {
                            solid.push_back(std::move(*made));
                        }
                    }
                }
                obstacles_.set_props(block.number, std::move(solid));
            }
            props_left_out_ += block.scenery.refused + block.scenery.without_model;
            props_left_out_ += block.placed.refused + block.placed.without_model;
            items_left_out_ += block.items.refused + block.items.without_model;
            sprites_left_out_ += block.cover.refused + block.cover.without_texture;
        }
    }

    void load_whole_view() {
        do {
            stream(std::numeric_limits<std::size_t>::max());
        } while (loader_.wait());
    }

    // The clear colour: the game clears to the colour of the fog.
    render::Colour clear_colour() const {
        if (!fog_shown) {
            return background;
        }
        const auto fog = fog_now();
        return {fog.colour[0], fog.colour[1], fog.colour[2], 1.0F};
    }

    void draw(VkCommandBuffer commands, VkExtent2D extent) {
        const auto view_projection =
            render::ModelRenderer::perspective(lens_.vertical_field_of_view(aspect(extent)), aspect(extent), nearest,
                                               static_cast<float>(view_distance())) *
            glm::lookAtLH(glm::vec3(0.0F), look.ahead(), glm::vec3(0.0F, 1.0F, 0.0F));
        if (sky_shown) {
            sky_.draw(commands, extent, view_projection,
                      {overworld_segment, camera_position.x, camera_position.z, hour, daylight(), weather,
                       fog_colour_now()});
        }
        renderer_.fog = fog_shown ? std::optional(fog_now()) : std::nullopt;
        renderer_.day = terrain::day_colours(rules_, daylight(), under_red_sky());
        renderer_.lights = {rules_, {}, hour};
        scenery_.object_lights.clear();
        if (party_light_shown) {
            const formats::Vec3 feet{static_cast<float>(camera_position.x),
                                     static_cast<float>(camera_position.y - camera_height_over_ground),
                                     static_cast<float>(camera_position.z)};
            const formats::Vec3 camera{feet.x, static_cast<float>(camera_position.y), feet.z};
            renderer_.lights.sources.push_back(party_light_.on_ground(feet, look.yaw, hour));
            scenery_.object_lights.push_back(party_light_.on_objects(feet, camera, hour));
        }
        for (const auto& lit : effects_.lights()) {
            renderer_.lights.sources.push_back(lit.light.on_ground(lit.position));
            scenery_.object_lights.push_back(lit.light.on_overworld_objects(lit.position));
        }
        scenery_.ground_lights = renderer_.lights.sources;
        renderer_.draw(commands, extent, view_projection, camera_position);
        if (has_props_ && (props_shown || placed_shown || cover_shown || monsters_shown || items_shown)) {
            scenery_.props_shown = props_shown;
            scenery_.placed_shown = placed_shown;
            scenery_.monsters_shown = monsters_shown;
            scenery_.gear_shown = gear_shown;
            scenery_.items_shown = items_shown;
            scenery_.cover_shown = cover_shown;
            scenery_.lit = renderer_.lit;
            scenery_.day = renderer_.day;
            scenery_.hour = hour;
            scenery_.fog = renderer_.fog;
            scenery_.view_distance = static_cast<float>(double{settings_.view_distance} * view_distance_ /
                                                        game_view_distance());
            scenery_.draw(commands, extent, view_projection, camera_position);
        }
        if (water_shown) {
            renderer_.draw_water(commands, extent, view_projection, camera_position, level::WaterMotion::at(seconds_));
        }
        // Where there is terrain the game lights a lit particle by the light of the day.
        const effects::ParticleLighting by_day{terrain::day_colours(rules_, daylight(), under_red_sky()).ground, {}};
        effects_.draw(commands, extent, {view_projection, camera_position, 1.0F}, renderer_.fog,
                      [&](const formats::Vec3& centre, float radius) { return lighting_of_an_effect(centre, radius); },
                      [&](const formats::Vec3&) { return by_day; });
    }

    void advance(float seconds) {
        seconds_ += std::max(seconds, 0.0F);
        act(seconds);
        effects_.advance(seconds, ground_in_the_way(), camera_in_world_units());
        scenery_.advance(seconds);
        sky_.advance(seconds);
    }

    // The game gives the model of an effect no sunlight.
    std::optional<LaunchedEffects::ModelLighting> lighting_of_an_effect(const formats::Vec3& centre,
                                                                        float radius) const {
        if (!renderer_.lit) {
            return std::nullopt;
        }
        // shortcut: the lights that props carry are left out; have the scenery renderer give those
        // in reach once something flies here whose model is lit.
        std::vector<level::PointLight> lights;
        for (const auto& light : scenery_.object_lights) {
            lights.push_back({light.position, light.range, light.colour, false, light.special});
        }
        return LaunchedEffects::ModelLighting::of(
            level::lighting_of(lights, {}, centre, radius, models_->prop_lights().usual), lights);
    }

    // After a frame was drawn: how many of the loaded blocks were visible, and of their props.
    std::string blocks_shown() const {
        const auto held = renderer_.block_count();
        std::string shown = std::to_string(renderer_.visible_blocks()) + " of " + std::to_string(held) +
                            (held == 1 ? " block" : " blocks") + " visible";
        if (has_props_ && (props_shown || placed_shown)) {
            shown += ", " + std::to_string(scenery_.visible_props()) + " of " +
                     std::to_string(scenery_.prop_count()) + " props";
        }
        const auto among = [&](std::size_t visible, std::size_t held_now, const char* what) {
            if (has_props_ && held_now != 0) {
                shown += ", " + std::to_string(visible) + " of " + std::to_string(held_now) + " " + what;
            }
        };
        among(scenery_.visible_monsters(), scenery_.monster_count(), "monsters");
        among(scenery_.visible_items(), scenery_.item_count(), "items");
        if (has_props_ && cover_shown && scenery_.sprite_count() != 0) {
            shown += ", " + std::to_string(scenery_.visible_sprites()) + " of " +
                     std::to_string(scenery_.sprite_count()) + " sprites";
        }
        return shown;
    }

    // Props and sprites of the ground cover that the blocks taken so far could not make.
    std::size_t props_left_out() const { return props_left_out_; }
    std::size_t monsters_left_out() const { return monsters_left_out_; }
    std::size_t pieces_skipped() const { return pieces_skipped_; }
    std::size_t items_left_out() const { return items_left_out_; }
    std::size_t sprites_left_out() const { return sprites_left_out_; }

    std::string title() const {
        const auto whole = [](double number) { return std::to_string(std::llround(number)); };
        const auto minutes = std::lround(hour * 60.0F) % (24 * 60);
        std::string shown;
        if (!renderer_.lit) {
            shown += ", unlit";
        } else if (!renderer_.textured) {
            shown += ", light alone";
        }
        if (!renderer_.roads) {
            shown += ", no roads";
        }
        if (has_water_ && !water_shown) {
            shown += ", water hidden";
        }
        if (has_props_ && !props_shown) {
            shown += ", scenery's props hidden";
        }
        if (has_props_ && !cover_shown) {
            shown += ", ground cover hidden";
        }
        if (has_props_ && !placed_shown) {
            shown += ", placed props hidden";
        }
        if (has_props_ && !monsters_shown) {
            shown += ", monsters hidden";
        } else if (has_props_ && !gear_shown) {
            shown += ", monsters without their gear";
        }
        if (has_props_ && !items_shown) {
            shown += ", items hidden";
        }
        if (!party_light_shown) {
            shown += ", no party light";
        }
        if (const auto alive = effects_.alive(); alive != 0) {
            shown += ", " + std::to_string(alive) + (alive == 1 ? " effect" : " effects") + " alight";
        }
        if (const auto particles = effects_.particles(); particles != 0) {
            shown += ", " + std::to_string(particles) + (particles == 1 ? " particle" : " particles");
        }
        if (monsters_shown && !inhabitants_.empty()) {
            const auto after_you = std::ranges::count_if(inhabitants_, [](const Inhabitant& inhabitant) {
                return inhabitant.actor.life.behaviour().has_target;
            });
            shown += !noticed ? ", unnoticed"
                     : after_you != 0
                         ? ", " + std::to_string(after_you) + (after_you == 1 ? " has" : " have") + " noticed you"
                         : "";
        }
        if (!fog_shown) {
            shown += ", no fog";
        }
        if (!sky_shown) {
            shown += ", sky hidden";
        }
        if (steam_release_) {
            shown += ", weather " + std::to_string(weather);
        }
        if (under_red_sky()) {
            shown += ", under the red sky";
        }
        const auto two_digits = [](long number) { return (number < 10 ? "0" : "") + std::to_string(number); };
        const std::string rate =
            frames_a_second == 0 ? "" : ", " + std::to_string(frames_a_second) + " frames a second";
        return "overworld, " + blocks_shown() + ", view distance " + whole(view_distance_ / Terrain::cell_size) +
               " cells, " + two_digits(minutes / 60) + ":" + two_digits(minutes % 60) + shown + ", at " +
               whole(camera_position.x) + "," + whole(camera_position.y) + "," + whole(camera_position.z) + rate +
               " - dlview";
    }

private:
    static glm::dvec2 corner_of(std::uint32_t block) {
        return {static_cast<double>(block % Terrain::blocks_per_side) * block_size,
                static_cast<double>(block / Terrain::blocks_per_side) * block_size};
    }

    // The horizontal distance from the camera to the nearest point of a block.
    double distance_to(std::uint32_t block) const {
        const auto corner = corner_of(block);
        const double x = std::clamp(camera_position.x, corner.x, corner.x + block_size);
        const double z = std::clamp(camera_position.z, corner.y, corner.y + block_size);
        return std::hypot(camera_position.x - x, camera_position.z - z);
    }

    double distance_to(const formats::Vec3& position) const {
        return std::hypot(camera_position.x - double{position.x}, camera_position.z - double{position.z});
    }

    // A monster that acts: it goes about from the start, wherever the camera is.
    struct Inhabitant {
        // That it is placed on, and its index among the monsters of that while it is loaded.
        std::uint32_t block = 0;
        Actor actor;
        std::optional<std::size_t> monster = std::nullopt;
        // Of its body, from when that is first loaded.
        const model::AnimationSet* animations = nullptr;
        // The centre of its bounding sphere, in model space.
        glm::vec4 centre{0.0F, 0.0F, 0.0F, 1.0F};
        model::Pose pose{};
        // What it wears on skeletons of their own.
        struct Piece {
            // Among those of the monsters of its block.
            std::size_t index = 0;
            const model::AnimationSet* animations = nullptr;
            model::Pose pose{};
        };
        std::vector<Piece> pieces{};
    };

    // Makes the monsters that act, and has the loader bring what they play.
    std::optional<terrain::ScenerySource> with_inhabitants(std::optional<terrain::ScenerySource> source,
                                                           const TerrainOptions& options) {
        if (!source || !source->inhabitants || !options.monsters) {
            return source;
        }
        prop_kinds_ = source->kinds;
        auto& tables = *source->inhabitants;
        std::optional<formats::NpcPak> scripts;
        try {
            if (const auto file = formats::find_file_ignoring_case(options.game_dir, character_scripts)) {
                scripts = formats::NpcPak::parse(formats::read_file(*file));
            }
        } catch (const std::exception& error) {
            std::cerr << "dlview: the characters do nothing, " << error.what() << '\n';
        }
        const CreatureTables creature_tables{tables.monsters, scripts, models_->actions()};
        const level::GearTables gear{models_->items(), models_->item_models(), models_->attachments(),
                                     models_->body_textures()};
        std::map<std::size_t, std::set<std::uint8_t>> played;
        for (const auto& [block, creature] :
             terrain::placed_creatures_of(files_.placements(), tables.monsters, tables.bodies, &gear,
                                          [this](float x, float z) { return static_cast<float>(ground_at(x, z)); })) {
            if (!creature.dead && !creature.unseen && !creature.hides) {
                const auto kind = formats::MonsterRecord::parse(tables.monsters.record(creature.kind));
                obstacles_.set_creature(creature.number, level::body_of(kind), creature.position);
            }
            if (creature.dead) {
                dead_.insert(creature.object);
            }
            if (acts(creature)) {
                auto script = script_of(creature, creature_tables, played[creature.body]);
                inhabitants_.push_back({static_cast<std::uint32_t>(block),
                                        Actor(creature, creature_tables, 0.0F, std::move(script))});
            }
        }
        scene_ = scene_logic(options.game_dir, overworld_segment);
        if (scene_) {
            events_.emplace(static_cast<std::int32_t>(overworld_segment), std::move(scene_->tables), scene_->scripts,
                            flags_);
        }
        tables.animations = [models = models_, played = std::move(played)](std::size_t body,
                                                                           const model::Model& model) {
            const auto numbers = played.find(body);
            if (numbers == played.end()) {
                return model::AnimationSet{};
            }
            try {
                return models->body_animations(body, models->bodies().body(body).style, model, numbers->second);
            } catch (const std::exception& error) {
                std::cerr << "dlview: the animations of body " << body << ": " << error.what() << '\n';
                return model::AnimationSet{};
            }
        };
        return source;
    }

    // The ground for a creature that steps to `feet`.
    float ground_under(const formats::Vec3& feet, const level::Obstacles& obstacles) const {
        const auto ground = static_cast<float>(ground_at(feet.x, feet.z));
        // Where the props are not loaded, one that is over the ground is on one of them, and stays as high.
        const bool on_a_prop =
            feet.y - ground > level::Walk::highest_step && !obstacles.has_props(block_at(feet.x, feet.z));
        return on_a_prop ? feet.y : ground;
    }

    bool under_water(const formats::Vec3& place) const {
        const auto block = block_at(place.x, place.z);
        const auto corner = corner_of(block);
        const auto& land = land_of(block);
        const auto surface = terrain::water_height_at(land.grid, land.quadtree, static_cast<float>(place.x - corner.x),
                                                      static_cast<float>(place.z - corner.y));
        return surface && place.y < *surface;
    }

    // Finds the monsters that act among those of a block that has been loaded.
    void settle(std::uint32_t block, terrain::Monsters monsters) {
        bool inhabited = false;
        for (auto& inhabitant : inhabitants_) {
            if (inhabitant.block != block) {
                continue;
            }
            inhabitant.monster.reset();
            inhabitant.pieces.clear();
            const auto found = std::ranges::find(monsters.numbers, inhabitant.actor.creature.number);
            if (found == monsters.numbers.end()) {
                continue;
            }
            inhabited = true;
            const auto index = static_cast<std::size_t>(found - monsters.numbers.begin());
            const auto& monster = monsters.monsters[index];
            inhabitant.monster = index;
            inhabitant.centre = glm::inverse(to_world(monster.transform)) *
                                glm::vec4(monster.centre.x, monster.centre.y, monster.centre.z, 1.0F);
            const auto body = inhabitant.actor.creature.body;
            for (std::size_t i = 0; i < monsters.pieces.size(); ++i) {
                const auto& piece = monsters.pieces[i];
                if (piece.monster == index && !piece.bone) {
                    inhabitant.pieces.push_back({i, &worn_animations_.at({piece.model, body})});
                }
            }
            if (inhabitant.animations == nullptr) {
                inhabitant.animations = &body_animations_.at(body);
                inhabitant.actor.start(*inhabitant.animations, models_->actions(), seconds_);
            }
        }
        if (inhabited) {
            inhabited_[block] = std::move(monsters);
        }
    }

    static glm::mat4 to_world(const model::Matrix& transform) {
        return render::ModelRenderer::axis_conversion() * glm::make_mat4(transform.data());
    }

    // Has the monsters go on for the last `seconds`, and shows them where they are now.
    void act(float seconds) {
        in_steps(seconds, seconds_, [&](float step, double now) { act(step, now); });
        for (auto& [block, monsters] : inhabited_) {
            render::SceneryRenderer::Poses poses;
            poses.monsters.resize(monsters.monsters.size());
            poses.pieces.resize(monsters.pieces.size());
            for (auto& inhabitant : inhabitants_) {
                if (inhabitant.block != block || !inhabitant.monster) {
                    continue;
                }
                const auto& actor = inhabitant.actor;
                place(monsters.monsters[*inhabitant.monster], inhabitant);
                if (actor.playback == actor.as_made || distance_to(actor.creature.position) > view_distance()) {
                    continue;
                }
                const auto body = actor.creature.body;
                inhabitant.pose =
                    model::pose_at(scenery_.body(body), *inhabitant.animations, actor.playback, seconds_);
                poses.monsters[*inhabitant.monster] = &inhabitant.pose;
                for (auto& piece : inhabitant.pieces) {
                    piece.pose = model::pose_at(scenery_.worn_model(monsters.pieces[piece.index].model, body),
                                                *piece.animations, actor.playback, seconds_);
                    poses.pieces[piece.index] = &piece.pose;
                }
            }
            scenery_.set_monsters(block, monsters.monsters, monsters.pieces, monsters.dressed, poses);
        }
    }

    std::optional<level::Member> member() const {
        auto feet = camera_in_world_units();
        feet.y -= static_cast<float>(camera_height_over_ground);
        return noticed ? std::optional(member_at(feet)) : std::nullopt;
    }

    // Has the monsters and the scene logic go on for the last `seconds` before `now`.
    void act(float seconds, double now) {
        static const model::AnimationSet none;
        run_events();
        for (auto& inhabitant : inhabitants_) {
            auto& actor = inhabitant.actor;
            const level::Surroundings around{paths_, level::the_open, flags_, actor.random, member()};
            const bool was_seen = actor.is_seen();
            const bool moved = actor.update(seconds, now, around,
                                            inhabitant.animations != nullptr ? *inhabitant.animations : none,
                                            models_->actions());
            if (moved || actor.is_seen() != was_seen) {
                actor.stand_in_the_way(obstacles_);
            }
        }
    }

    // shortcut: the switches of the overworld cannot be used here, have them once props can be.
    void run_events() {
        if (!events_) {
            return;
        }
        std::vector<level::SceneEvents::Occupant> occupants;
        if (const auto someone = member()) {
            occupants.push_back({someone->middle(), std::nullopt});
        }
        for (const auto& inhabitant : inhabitants_) {
            if (!inhabitant.actor.life.gone()) {
                occupants.push_back(inhabitant.actor.occupant(on_the_terrain));
            }
        }
        events_->update(formats::SceneBounds::terrain, occupants, [&](formats::SceneObjectId id) {
            return id.level() == on_the_terrain && (dead_.contains(id.record()) ||
                   std::ranges::any_of(inhabitants_, [&](const Inhabitant& inhabitant) {
                       return inhabitant.actor.life.gone() && inhabitant.actor.creature.object == id.record();
                   }));
        });
        for (const auto id : events_->take_outcome().woken) {
            const auto found = std::ranges::find_if(inhabitants_, [&](const Inhabitant& inhabitant) {
                return inhabitant.actor.id(on_the_terrain) == id;
            });
            if (found != inhabitants_.end()) {
                found->actor.life.wake();
            }
        }
    }

    // Puts a monster of a block where it has gone, with the ground's shade there.
    void place(terrain::SceneryProp& monster, const Inhabitant& inhabitant) const {
        const auto& creature = inhabitant.actor.creature;
        monster.position = creature.position;
        monster.transform = level::transform_of(creature, models_->bodies());
        if (!inhabitant.actor.is_seen()) {
            std::fill_n(monster.transform.begin(), 12, 0.0F);
        }
        const auto centre = to_world(monster.transform) * inhabitant.centre;
        monster.centre = {centre.x, centre.y, centre.z};
        monster.shade = terrain::smooth_shade_under(
            [&](std::int32_t x, std::int32_t z) -> std::optional<std::uint8_t> {
                constexpr auto cells = static_cast<std::int32_t>(Terrain::cells_per_block);
                constexpr auto side = static_cast<std::int32_t>(Terrain::blocks_per_side);
                if (x < 0 || z < 0 || x >= cells * side || z >= cells * side) {
                    return std::nullopt;
                }
                return land_of(static_cast<std::size_t>((z / cells) * side + x / cells))
                    .grid.at(static_cast<std::size_t>(x % cells), static_cast<std::size_t>(z % cells))
                    .shade;
            },
            centre.x, centre.z);
        monster.ground = static_cast<float>(ground_at(centre.x, centre.z));
    }

    static std::uint32_t block_at(double x, double z) {
        const auto along = [](double place) {
            return static_cast<std::uint32_t>(std::clamp(place, 0.0, overworld_size - 1.0) / block_size);
        };
        return along(z) * std::uint32_t{Terrain::blocks_per_side} + along(x);
    }

    double ground_at(double x, double z) const {
        const double within_x = std::clamp(x, 0.0, overworld_size - 1.0);
        const double within_z = std::clamp(z, 0.0, overworld_size - 1.0);
        const auto block = block_at(x, z);
        const auto corner = corner_of(block);
        return terrain::height_at(land_of(block).grid, static_cast<float>(within_x - corner.x),
                                  static_cast<float>(within_z - corner.y));
    }

    // The ground of a block, from when it is first asked for: 77 MB once it was asked for everywhere.
    struct Land {
        std::once_flag read;
        formats::TerrainGrid grid;
        formats::TerrainQuadtree quadtree;
    };

    // Monsters look for ways on other threads, which come here too.
    const Land& land_of(std::size_t block) const {
        auto& land = land_[block];
        std::call_once(land.read, [&] {
            try {
                land.grid = files_.grid(block);
                land.quadtree = files_.quadtree(block);
            } catch (const std::exception&) {
                // The loader cannot read the block either, and reports it.
                land.grid.points.assign(Terrain::points_per_side * Terrain::points_per_side, {});
                land.quadtree.tiles.assign(
                    formats::TerrainQuadtree::tiles_per_side * formats::TerrainQuadtree::tiles_per_side, {});
            }
        });
        return land;
    }

    formats::Vec3 camera_in_world_units() const {
        return {static_cast<float>(camera_position.x), static_cast<float>(camera_position.y),
                static_cast<float>(camera_position.z)};
    }

    effects::Obstacle ground_in_the_way() const {
        return [this](const formats::Vec3& from, const formats::Vec3& to) -> std::optional<formats::Vec3> {
            const auto at = [&](float share) {
                return formats::Vec3{std::lerp(from.x, to.x, share), std::lerp(from.y, to.y, share),
                                     std::lerp(from.z, to.z, share)};
            };
            const auto under_the_ground = [&](const formats::Vec3& point) {
                return double{point.y} < ground_at(point.x, point.z);
            };
            const double length = std::hypot(to.x - from.x, to.y - from.y, to.z - from.z);
            const auto steps = static_cast<int>(std::ceil(length / (Terrain::cell_size * 0.5))) + 1;
            float over = 0.0F;
            for (int step = 1; step <= steps; ++step) {
                float under = static_cast<float>(step) / static_cast<float>(steps);
                if (!under_the_ground(at(under))) {
                    over = under;
                    continue;
                }
                constexpr int halvings = 12;
                for (int halving = 0; halving < halvings; ++halving) {
                    const float middle = (over + under) * 0.5F;
                    (under_the_ground(at(middle)) ? under : over) = middle;
                }
                return at(over);
            }
            return std::nullopt;
        };
    }

    bool under_red_sky() const { return terrain::under_red_sky(camera_position.x, camera_position.z); }

    float daylight() const {
        const auto whole_hour = static_cast<std::size_t>(hour) % data::SegmentTable::hours_per_day;
        return segments_.daylight_at(whole_hour, hour - std::floor(hour));
    }

    data::SegmentSettings settings_now() const {
        return under_red_sky() ? terrain::under_red_sky(settings_) : settings_;
    }

    data::FogColour::Rgb fog_colour_now() const {
        return sky::fog_colour(segments_.fog_colours, settings_now().fog_colour, daylight(), weather);
    }

    level::Fog fog_now() const {
        return terrain::stretched(terrain::fog_of(settings_now(), as_colour(fog_colour_now())),
                                  static_cast<float>(view_distance_ / game_view_distance()));
    }

    // The view distance of the ground, in world units.
    double view_distance() const { return view_distance_; }

    double game_view_distance() const {
        return std::max(double{settings_.view_distance}, double{terrain::fog_of(settings_, {}).wall_end});
    }

    render::TerrainRenderer& renderer_;
    render::SceneryRenderer& scenery_;
    SkyView& sky_;
    // What the loader reads the models of the scenery by; none without scenery.
    std::shared_ptr<const ModelLibrary> models_;
    bool has_props_ = false;
    std::size_t props_left_out_ = 0;
    std::size_t monsters_left_out_ = 0;
    std::size_t pieces_skipped_ = 0;
    std::size_t items_left_out_ = 0;
    std::size_t sprites_left_out_ = 0;
    formats::TerrainFiles files_;
    data::SegmentTable segments_;
    terrain::Rules rules_;
    terrain::PartyLight party_light_;
    Lens lens_;
    data::SegmentSettings settings_;
    double view_distance_ = 0.0;
    std::vector<data::SegmentArrival> arrivals_;
    std::size_t arrival_ = 0;
    bool has_water_ = false;
    double seconds_ = 0.0;
    glm::dvec3 start_camera_position_{0.0};
    Fly start_look_;
    mutable std::array<Land, Terrain::block_count> land_;
    // What the monsters collide with, of which the props are those of the loaded blocks.
    level::Obstacles obstacles_;
    const level::Paths paths_{
        [this](const formats::Vec3& feet, const level::Obstacles& obstacles) { return ground_under(feet, obstacles); },
        [this](const formats::Vec3& place) { return under_water(place); }, obstacles_};
    std::vector<Inhabitant> inhabitants_;
    // The numbers of those that are dead from the start, among the objects of the overworld.
    std::set<std::uint32_t> dead_;
    // What has happened in the overworld, and what makes things happen there.
    level::WorldFlags flags_;
    std::optional<SceneLogic> scene_;
    std::optional<level::SceneEvents> events_;
    formats::RecordTable prop_kinds_;
    // The monsters of the loaded blocks that inhabitants are placed on.
    std::map<std::uint32_t, terrain::Monsters> inhabited_;
    std::map<std::size_t, model::AnimationSet> body_animations_;
    // By the numbers of an item model and of the body that wears it.
    std::map<std::pair<std::size_t, std::size_t>, model::AnimationSet> worn_animations_;
    terrain::BlockLoader loader_;
    LaunchedEffects effects_;
    // The emitters of the props of each block that has any.
    std::map<std::uint32_t, std::vector<effects::Emitters::Id>> block_emitters_;
    std::optional<std::size_t> emit_;
};

} // namespace

int shoot_terrain(const TerrainOptions& options) {
    const render::Device device(options.device);
    render::OffscreenTarget target(device, options.size);
    render::TerrainRenderer renderer(device, target.render_pass());
    render::SceneryRenderer scenery(device, target.render_pass());
    SkyView sky(device, target.render_pass(), options.game_dir, is_steam_release(options.game_dir));
    render::BillboardRenderer billboards(device, target.render_pass());
    render::ModelRenderer effect_models(device, target.render_pass());
    Stage stage(renderer, scenery, sky, billboards, effect_models, options);
    stage.load_whole_view();
    if (stage.props_left_out() != 0) {
        std::cerr << "dlview: " << stage.props_left_out() << " props left out, they cannot be made\n";
    }
    if (stage.monsters_left_out() != 0) {
        std::cerr << "dlview: " << stage.monsters_left_out() << " monsters left out, they cannot be made\n";
    }
    if (stage.pieces_skipped() != 0) {
        std::cerr << "dlview: " << stage.pieces_skipped()
                  << " pieces of what the monsters wear left out: a body without the bone, or a model that cannot"
                     " be shown\n";
    }
    if (stage.items_left_out() != 0) {
        std::cerr << "dlview: " << stage.items_left_out() << " items left out, they cannot be made\n";
    }
    if (stage.sprites_left_out() != 0) {
        std::cerr << "dlview: " << stage.sprites_left_out() << " sprites of the ground cover left out\n";
    }
    stage.advance(options.seconds);
    const auto image = target.render(
        [&](VkCommandBuffer commands, VkExtent2D extent) { stage.draw(commands, extent); }, stage.clear_colour());
    formats::write_file(*options.shot, formats::encode_png(image));
    std::cout << "wrote " << formats::text_of(*options.shot) << " with " << device.name() << '\n';
    if (options.frames) {
        std::cout << "drawing " << stage.blocks_shown() << '\n';
        time_frames(
            target, *options.frames, [&](float seconds) { stage.advance(seconds); },
            [&](VkCommandBuffer commands, VkExtent2D extent) { stage.draw(commands, extent); }, stage.clear_colour());
    }
    return finish(device);
}

int show_terrain(const TerrainOptions& options) {
    constexpr double view_distance_step = 1.25;
    constexpr double seconds_per_count = 0.5;

    const Sdl sdl;
    const Window window(options.size);
    const render::Device device(for_window(options.device, window));
    std::cout << "drawing with " << device.name() << std::endl;
    render::WindowTarget target(device, window.pixels(), options.vsync);
    render::TerrainRenderer renderer(device, target.render_pass());
    render::SceneryRenderer scenery(device, target.render_pass());
    SkyView sky(device, target.render_pass(), options.game_dir, is_steam_release(options.game_dir));
    render::BillboardRenderer billboards(device, target.render_pass());
    render::ModelRenderer effect_models(device, target.render_pass());
    Stage stage(renderer, scenery, sky, billboards, effect_models, options);
    stage.load_whole_view();

    FlyingInput input(6400.0F);
    std::string title;
    std::uint64_t shown = 0;
    std::uint64_t counted_from_frame = 0;
    const Uint64 start = SDL_GetTicksNS();
    Uint64 counted_from = start;
    Uint64 last = start;
    for (bool running = true; running;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            input.handle(event, stage.look);
            switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                running = false;
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                target.resize(window.pixels());
                break;
            case SDL_EVENT_KEY_DOWN:
                if (is_unwanted_repeat(event.key)) {
                    break;
                }
                switch (event.key.key) {
                case SDLK_ESCAPE:
                    running = false;
                    break;
                case SDLK_PAGEDOWN:
                    stage.step_hour(1.0F);
                    break;
                case SDLK_PAGEUP:
                    stage.step_hour(-1.0F);
                    break;
                case SDLK_N:
                    stage.step_arrival(true);
                    break;
                case SDLK_P:
                    stage.step_arrival(false);
                    break;
                case SDLK_R:
                    stage.back_to_start();
                    break;
                case SDLK_L:
                    show_next_part(renderer);
                    break;
                case SDLK_K:
                    stage.show_or_hide_roads();
                    break;
                case SDLK_0:
                    stage.noticed = !stage.noticed;
                    break;
                case SDLK_H:
                    stage.water_shown = !stage.water_shown;
                    break;
                case SDLK_T:
                    stage.party_light_shown = !stage.party_light_shown;
                    break;
                case SDLK_1:
                case SDLK_2:
                case SDLK_3:
                case SDLK_4:
                case SDLK_5:
                    stage.launch(launches[event.key.key - SDLK_1].kind);
                    break;
                case SDLK_6:
                    stage.emit();
                    break;
                case SDLK_O:
                    stage.props_shown = !stage.props_shown;
                    break;
                case SDLK_RETURN:
                    stage.speak();
                    break;
                case SDLK_U:
                    stage.cover_shown = !stage.cover_shown;
                    break;
                case SDLK_B:
                    stage.placed_shown = !stage.placed_shown;
                    break;
                case SDLK_X:
                    stage.monsters_shown = !stage.monsters_shown;
                    break;
                case SDLK_I:
                    stage.items_shown = !stage.items_shown;
                    break;
                case SDLK_J:
                    stage.gear_shown = !stage.gear_shown;
                    break;
                case SDLK_G:
                    stage.fog_shown = !stage.fog_shown;
                    break;
                case SDLK_Y:
                    stage.sky_shown = !stage.sky_shown;
                    break;
                case SDLK_HOME:
                    stage.step_weather(false);
                    break;
                case SDLK_END:
                    stage.step_weather(true);
                    break;
                case SDLK_V:
                    stage.scale_view_distance(view_distance_step);
                    break;
                case SDLK_C:
                    stage.scale_view_distance(1.0 / view_distance_step);
                    break;
                default:
                    break;
                }
                break;
            default:
                break;
            }
        }

        const Uint64 now = SDL_GetTicksNS();
        const float passed = static_cast<float>(now - last) * 1e-9F;
        last = now;
        if (const double counting = static_cast<double>(now - counted_from) * 1e-9; counting >= seconds_per_count) {
            stage.frames_a_second = std::lround(static_cast<double>(shown - counted_from_frame) / counting);
            counted_from = now;
            counted_from_frame = shown;
        }
        stage.move(input.hold(passed, stage.look));

        stage.stream(blocks_taken_a_frame);
        if (auto current = stage.title(); current != title) {
            title = std::move(current);
            SDL_SetWindowTitle(window.handle, title.c_str());
        }
        stage.advance(passed);
        const bool drawn = target.render(
            [&](VkCommandBuffer commands, VkExtent2D extent) { stage.draw(commands, extent); }, stage.clear_colour());
        if (!drawn) {
            SDL_Delay(20);
        } else if (++shown; options.frames && shown >= *options.frames) {
            running = false;
        }
    }
    device.wait_idle();
    if (!options.vsync && shown != 0) {
        const double seconds = static_cast<double>(SDL_GetTicksNS() - start) * 1e-9;
        std::cout << "showed " << shown << " frames in " << seconds << " s with " << device.name() << ", "
                  << static_cast<double>(shown) / seconds << " a second\n";
    }
    return finish(device);
}

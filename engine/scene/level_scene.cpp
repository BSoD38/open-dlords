#include "engine/scene/level_scene.h"

#include "engine/data/body_texture_table.h"
#include "engine/formats/data_tables.h"
#include "engine/level/creatures.h"
#include "engine/level/floor.h"
#include "engine/level/props.h"
#include "engine/level/water.h"
#include "engine/model/wind.h"
#include "engine/model/world_transform.h"
#include "engine/sky/sky.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <chrono>
#include <concepts>
#include <exception>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace odl::scene {

namespace {

// The game picks a new intensity for the player's light with every frame it draws.
constexpr double flickers_per_second = 60.0;
constexpr float level_units_per_world_unit = 1.0F / level::world_units_per_level_unit;

formats::Vec3 in_world_units(const formats::Vec3& position) { return position * level::world_units_per_level_unit; }

formats::Vec3 vec3(const glm::dvec3& position) {
    return {static_cast<float>(position.x), static_cast<float>(position.y), static_cast<float>(position.z)};
}

} // namespace

// Creates the objects of a level. A model is added to the renderer with the first of the objects that share it.
class LevelScene::Loading {
public:
    explicit Loading(LevelScene& scene)
        : scene_(scene), level_(scene.level_), tables_(*scene.tables_), models_(*scene.models_),
          cast_(scene.install_, *scene.tables_, *scene.models_) {}

    // Adds the props with their lights and emitters, and paints their wall lights onto the walls.
    void add_props() {
        std::size_t left_out = level_.props.refused + level_.props.without_model;
        struct MadeModels {
            // The index in `objects_`, and the renderer's indices of the prop's two models.
            std::size_t object = 0;
            std::size_t model = 0;
            std::optional<std::size_t> second_model{};
        };
        std::vector<simulation::ModelledProp> made;
        std::vector<MadeModels> made_models;
        for (const auto& prop : level_.props.props) {
            const auto kind = formats::PropRecord::parse(tables_.prop_kinds->record(prop.kind));
            auto* model = model_of(prop.model);
            Showable showable{prop.object};
            showable.emitter = add_lights_of(prop, kind, model);
            if (showable.emitter && !prop.emitter_stopped) {
                showable.emitting = scene_.effects_->add_emitter(*showable.emitter);
            }

            const auto sphere_of = [&](const Loaded& one) {
                return level::bounding_sphere_of(one.shape, one.pose, prop.transform);
            };
            scene_.placed_props_.push_back({prop.object, model != nullptr ? sphere_of(*model) : std::nullopt});
            if (model != nullptr) {
                add(*model, prop.transform,
                    tables_.prop_lights.factors_of(prop.kind, tables_.models.model(prop.model)), &scene_.moving_props_);
                showable.render_index = scene_.objects_.size() - 1;
                showable.shown = !prop.hidden;
            }
            scene_.showable_props_.push_back(showable);
            if (model == nullptr) {
                ++left_out;
                continue;
            }
            const auto prop_model = [&](Loaded& one) {
                const auto number = number_of(one, &scene_.moving_props_);
                return simulation::PropModel{&scene_.object_renderer_.drawable(number), &scene_.animations_of(number),
                                             sphere_of(one)};
            };
            made.push_back({prop, kind, prop_model(*model)});
            made_models.push_back({scene_.objects_.size() - 1, *model->number});
            if (auto* second = prop.second_model ? model_of(*prop.second_model) : nullptr) {
                made.back().second_model = prop_model(*second);
                made_models.back().second_model = *second->number;
            }
        }
        for (const auto index : scene_.simulation_->add_props(made)) {
            const auto& [object, model, second_model] = made_models[index];
            scene_.active_props_.push_back(object);
            scene_.shown_props_.add(model, second_model, scene_.objects_[object].transform);
        }
        report(left_out, "props left out, they cannot be made or their models shown");
    }

    // Each monster plays its body's standing animation until it acts.
    void add_monsters() {
        const auto& creatures = level_.creatures.creatures;
        std::vector<std::optional<std::size_t>> actors;
        for (const auto& creature : creatures) {
            actors.push_back(cast_.add(*scene_.simulation_, creature));
        }
        std::size_t left_out = level_.creatures.refused;
        std::size_t skipped_pieces = 0;
        for (std::size_t i = 0; i < creatures.size(); ++i) {
            left_out += add_monster(creatures[i], actors[i], skipped_pieces) ? 0 : 1;
        }
        report(left_out, "monsters left out, they cannot be made or their bodies shown");
        report(skipped_pieces, "pieces of what the monsters wear left out: a body without the bone, or a model that "
                               "cannot be shown");
    }

    // Adds a monster after the others. False for one whose body cannot be shown.
    bool add_monster(const level::Creature& creature, std::optional<std::size_t> actor, std::size_t& skipped_pieces) {
        if (creature.unseen) {
            return true;
        }
        auto* body = creature.swaps.empty() ? body_of(creature.body_type) : dressed_body_of(creature);
        if (body == nullptr) {
            return false;
        }
        const std::size_t monster = scene_.objects_.size();
        add(*body, creature.transform, tables_.prop_lights.usual, &scene_.moving_monsters_);
        if (actor) {
            start(*actor, monster);
        }
        if (auto* bare = creature.swaps.empty() ? nullptr : body_of(creature.body_type)) {
            scene_.bare_bodies_.emplace(monster, number_of(*bare, &scene_.moving_monsters_));
        }
        for (const auto& attachment : creature.gear) {
            if (!add_piece(attachment, creature, *body, monster, actor.has_value())) {
                ++skipped_pieces;
            }
        }
        for (const auto& attachment : actor ? creature.put_away : std::vector<level::Attachment>{}) {
            if (add_piece(attachment, creature, *body, monster, true)) {
                scene_.pieces_.back().lost = true;
            } else {
                ++skipped_pieces;
            }
        }
        return true;
    }

    // Has a creature spawned in mid-play act. Nothing for one that is never active.
    std::optional<std::size_t> join(const level::Creature& creature) {
        return cast_.add(*scene_.simulation_, creature);
    }
    const Cast& cast() const { return cast_; }

    // The models and animations of a creature that are not loaded.
    SpawnedCreatureModels lacking(const level::Creature& creature) {
        const auto body_type = creature.body_type;
        SpawnedCreatureModels wanted;
        wanted.body_type = body_type;
        const auto ask_for_more = [&](SpawnedCreatureModels::Animated& part, Loaded& loaded) {
            part.numbers = cast_.missing_from(animations_of(loaded), body_type);
            if (!part.numbers.empty() && !loaded.shape.models.empty()) {
                part.model = loaded.shape.models.front();
            }
        };
        const auto body = bodies_.find(body_type);
        wanted.body.wanted = body == bodies_.end();
        wanted.body.numbers = cast_.missing_from(body_animations_[body_type], body_type);
        const bool can_be_bound = !wanted.body.wanted && body->second && !body->second->shape.models.empty();
        if (can_be_bound && !wanted.body.numbers.empty()) {
            wanted.body.model = body->second->shape.models.front();
        }
        if (!creature.swaps.empty() && !dressed_bodies_.contains({body_type, creature.swaps})) {
            wanted.swaps = creature.swaps;
        }
        const auto ask_for_piece = [&](const level::Attachment& attachment) {
            if (attachment.socket) {
                if (!scene_.item_models_.contains(attachment.model)) {
                    wanted.held[attachment.model];
                }
                return;
            }
            SpawnedCreatureModels::Animated part;
            const auto worn = worn_models_.find({attachment.model, body_type});
            part.wanted = worn == worn_models_.end();
            if (part.wanted) {
                part.numbers = cast_.played(body_type);
            } else if (worn->second) {
                ask_for_more(part, *worn->second);
            }
            if (part.wanted || !part.numbers.empty()) {
                wanted.worn[attachment.model] = std::move(part);
            }
        };
        std::ranges::for_each(creature.gear, ask_for_piece);
        std::ranges::for_each(creature.put_away, ask_for_piece);
        return wanted;
    }

    void take(SpawnedCreatureModels brought) {
        const auto body_type = brought.body_type;
        const auto add_to = [](model::AnimationSet& set, const model::AnimationSet& more) {
            set.animations.insert(more.animations.begin(), more.animations.end());
            set.first = set.first ? set.first : more.first;
        };
        // Every body of a body type, whatever its textures, plays the same animations.
        auto& type_animations = body_animations_[body_type];
        add_to(type_animations, brought.body.animations);
        if (const auto body = bodies_.find(body_type); body != bodies_.end() && body->second) {
            add_to(animations_of(*body->second), brought.body.animations);
        }
        for (auto& [dressed, body] : dressed_bodies_) {
            if (dressed.first == body_type && body) {
                add_to(animations_of(*body), brought.body.animations);
            }
        }
        const auto keep = [&](std::optional<Loaded>& kept, std::optional<model::Drawable>& drawable,
                              const model::AnimationSet& animations) {
            if (drawable) {
                kept = make_loaded(std::move(*drawable));
                kept->animations = animations;
            }
        };
        if (brought.body.wanted) {
            keep(bodies_[body_type], brought.body.drawable, type_animations);
        }
        if (brought.swaps) {
            keep(dressed_bodies_[{body_type, *brought.swaps}], brought.dressed, type_animations);
        }
        for (auto& [item_model, part] : brought.worn) {
            auto& worn = worn_models_[{item_model, body_type}];
            if (part.wanted) {
                keep(worn, part.drawable, part.animations);
            } else if (worn) {
                add_to(animations_of(*worn), part.animations);
            }
        }
        for (auto& [item_model, drawable] : brought.held) {
            scene_.item_models_.add(item_model, [&held = drawable] { return std::move(held); });
        }
    }

    void add_items() {
        scene_.simulation_->add_items(level_.items.items);
        for (const auto& item : scene_.simulation_->items().all()) {
            scene_.item_models_.load(item.ground_item.model);
        }
        scene_.show_items();
        const auto not_shown = scene_.simulation_->items().all().size() - scene_.item_count();
        report(level_.items.refused + level_.items.without_model + not_shown,
               "items left out, they cannot be made or their models shown");
    }

    void add_player(const level::PlayerOutfit& dress) {
        cast_.add(*scene_.simulation_->player(), scene_.simulation_->player()->style());
        const auto creature = player_in(dress);
        auto* body = creature.swaps.empty() ? nullptr : dressed_body_of(creature);
        body = body != nullptr ? body : body_of(creature.body_type);
        if (body == nullptr) {
            return;
        }
        add(*body, level::transform_of(creature, tables_.bodies), tables_.prop_lights.usual, nullptr);
        const std::size_t monster = scene_.objects_.size() - 1;
        start(std::nullopt, monster);
        std::size_t skipped_pieces = 0;
        for (const auto& attachment : creature.gear) {
            skipped_pieces += add_piece(attachment, creature, *body, monster, true) ? 0 : 1;
        }
        report(skipped_pieces, "pieces of what the player wears left out");
    }

    // The models and animations of the player in this outfit and weapon stance that are not loaded.
    SpawnedCreatureModels lacking_for_player(std::uint8_t style, const level::PlayerOutfit& dress) {
        cast_.add(*scene_.simulation_->player(), style);
        return lacking(player_in(dress));
    }

private:
    level::Creature player_in(const level::PlayerOutfit& dress) const {
        const auto gear = tables_.gear();
        auto creature = scene_.simulation_->player()->drawn();
        const auto number = static_cast<std::int32_t>(creature.body_type);
        creature.swaps = level::player_texture_swaps(number, dress.look, level::armour_of_player(dress.worn, gear),
                                                     tables_.body_textures);
        creature.gear = level::attachments_of_player(number, dress, gear);
        return creature;
    }

    struct Loaded {
        // Until it is moved into the renderer.
        model::Drawable drawable;
        // The renderer's index of it.
        std::optional<std::size_t> number;
        // The meshes without their textures, in the model's initial pose, used to compute the bounds.
        model::Drawable shape;
        model::Pose pose;
        // The animations that an object of this model may play, until they are moved into the renderer.
        model::AnimationSet animations;
    };
    // Empty for a model that cannot be shown.
    template <typename Key>
    using Cache = std::map<Key, std::optional<Loaded>>;

    static Loaded make_loaded(model::Drawable drawable) {
        Loaded model;
        model.drawable = std::move(drawable);
        model.shape.meshes = model.drawable.meshes;
        model.shape.models = model.drawable.models;
        model.shape.animation = model.drawable.animation;
        model.pose = model.shape.initial_pose();
        return model;
    }

    // Where the animations of a model are now.
    model::AnimationSet& animations_of(Loaded& model) {
        return model.number ? scene_.animations_[*model.number] : model.animations;
    }

    template <typename Key, std::invocable Read, std::invocable<const model::Model&> Animations>
    Loaded* loaded(Cache<Key>& cache, const Key& key, const char* what, std::size_t number, Read read,
                   Animations animations) {
        const auto [found, is_new] = cache.try_emplace(key);
        if (is_new) {
            try {
                if (std::optional<model::Drawable> drawable = read()) {
                    auto model = make_loaded(std::move(*drawable));
                    if (!model.shape.models.empty()) {
                        model.animations = animations(model.shape.models.front());
                    }
                    found->second = std::move(model);
                }
            } catch (const std::exception& error) {
                scene_.install_.report(std::string(what) + ' ' + std::to_string(number) + ": " + error.what());
            }
        }
        return found->second ? &*found->second : nullptr;
    }

    Loaded* model_of(std::size_t number) {
        return loaded(
            prop_models_, number, "model", number, [&] { return models_.load_model(number); },
            [&](const model::Model& model) {
                try {
                    return models_.prop_animations(number, model);
                } catch (const std::exception& error) {
                    scene_.install_.report("the animations of model " + std::to_string(number) + ": " + error.what());
                    return model::AnimationSet{};
                }
            });
    }

    Loaded* body_of(std::size_t number) {
        return loaded(
            bodies_, number, "body type", number, [&] { return models_.load_body(number); },
            [&](const model::Model& model) { return animations_of_body(number, model); });
    }

    Loaded* dressed_body_of(const level::Creature& creature) {
        return loaded(
            dressed_bodies_, {creature.body_type, creature.swaps}, "body type", creature.body_type,
            [&] { return cast_.load_dressed_body(creature.body_type, creature.swaps); },
            [&](const model::Model& model) { return animations_of_body(creature.body_type, model); });
    }

    // A body type has the same skeleton whatever its textures are.
    const model::AnimationSet& animations_of_body(std::size_t body_type, const model::Model& model) {
        const auto [found, is_new] = body_animations_.try_emplace(body_type);
        if (is_new) {
            found->second = cast_.animations(body_type, model);
        }
        return found->second;
    }

    Loaded* worn_model_of(std::size_t number, std::size_t body_type) {
        return loaded(
            worn_models_, {number, body_type}, "item model", number,
            [&] { return models_.load_worn(number, body_type); },
            [&](const model::Model& model) { return cast_.animations(body_type, model); });
    }

    // An animated model is added to `moving`, if given: the game keeps an object's animation playing.
    std::size_t number_of(Loaded& model, std::vector<std::size_t>* moving) {
        if (!model.number) {
            model.number = scene_.object_renderer_.add(std::move(model.drawable));
            if (moving != nullptr && model.shape.animation && !model.shape.animation->still()) {
                moving->push_back(*model.number);
            }
            if (!model.animations.animations.empty()) {
                scene_.animations_.emplace(*model.number, std::move(model.animations));
            }
        }
        return *model.number;
    }

    void add(Loaded& model, const model::Matrix& transform, const data::LightFactors& factors,
             std::vector<std::size_t>* moving) {
        scene_.objects_.push_back({number_of(model, moving), glm::make_mat4(transform.data())});
        scene_.lit_objects_.push_back({level::bounding_sphere_of(model.shape, model.pose, transform), factors});
    }

    std::optional<level::CarriedEmitter> add_lights_of(const level::PlacedProp& prop, const formats::PropRecord& kind,
                                                       const Loaded* model) {
        const auto bone_position = [&](std::string_view bone) {
            return model != nullptr ? level::bone_world_position(model->shape, model->pose, prop.transform, bone)
                                    : std::nullopt;
        };
        const auto carried = level::carried_lights(tables_.prop_lights, prop, kind, bone_position);
        scene_.lights_.insert(scene_.lights_.end(), carried.begin(), carried.end());
        if (!scene_.walls_painted_) {
            for (const auto& light : level::wall_lights(tables_.prop_lights, prop, kind, bone_position)) {
                level::paint(level_.mesh, level_.bsp, light);
            }
        }
        return level::carried_emitter(tables_.prop_lights, prop, kind, bone_position);
    }

    // Without an actor, the monster is the player.
    void start(std::optional<std::size_t> actor, std::size_t monster) {
        const auto& sphere = scene_.lit_objects_[monster].sphere;
        const auto& object = scene_.objects_[monster];
        ActingMonster acting{actor, monster};
        if (sphere) {
            const auto centre = in_world_units(sphere->centre);
            acting.centre = glm::inverse(render::ModelRenderer::axis_conversion() * object.transform) *
                            glm::vec4(centre.x, centre.y, centre.z, 1.0F);
        }
        const auto& animations = scene_.animations_of(object.model);
        if (actor) {
            scene_.simulation_->actors()[*actor].start(
                animations, sphere ? sphere->radius * level::world_units_per_level_unit : 0.0F, scene_.seconds_);
        } else {
            scene_.simulation_->player()->start(animations, scene_.seconds_);
        }
        scene_.acting_monsters_.push_back(std::move(acting));
    }

    // Adds a piece to the monster added last. False for a piece that cannot be shown.
    bool add_piece(const level::Attachment& attachment, const level::Creature& creature, const Loaded& body,
                   std::size_t monster, bool acts) {
        if (!attachment.socket) {
            auto* worn = worn_model_of(attachment.model, creature.body_type);
            if (worn == nullptr) {
                return false;
            }
            scene_.pieces_.push_back({monster, number_of(*worn, &scene_.moving_monsters_), std::nullopt, 1.0F});
            if (acts) {
                scene_.acting_monsters_.back().pieces.push_back(scene_.pieces_.size() - 1);
            }
            return true;
        }
        const auto bone = body.shape.bone_of(tables_.attachments.sockets[*attachment.socket]);
        const auto model = bone ? scene_.item_models_.load(attachment.model) : std::nullopt;
        if (!model) {
            return false;
        }
        scene_.pieces_.push_back({monster, *model, bone,
                                  model::size_against_body(tables_.item_models.find(attachment.model)->scale,
                                                           tables_.bodies.body_type(creature.body_type).model.scale),
                                  attachment.model});
        return true;
    }

    void report(std::size_t number, const std::string& what) const {
        if (number != 0) {
            scene_.install_.report(level_.name + ": " + std::to_string(number) + ' ' + what);
        }
    }

    LevelScene& scene_;
    assets::Level& level_;
    const assets::Tables& tables_;
    const assets::ModelLibrary& models_;
    Cast cast_;
    Cache<std::size_t> prop_models_;
    Cache<std::size_t> bodies_;
    std::map<std::size_t, model::AnimationSet> body_animations_;
    // By the body type and its texture swaps.
    Cache<std::pair<std::size_t, std::vector<data::TextureSwap>>> dressed_bodies_;
    // By the item's model and the body type that wears it.
    Cache<std::pair<std::size_t, std::size_t>> worn_models_;
};

LevelScene::LevelScene(const render::Device& device, VkRenderPass render_pass, const assets::Install& install,
                       const assets::Tables* tables, const assets::ModelLibrary* models, int difficulty)
    : install_(install), tables_(tables), models_(models), steam_version_(install.is_steam_version()),
      difficulty_(difficulty),
      player_light_(steam_version_ ? level::steam_player_light : level::collectors_player_light),
      renderer_(device, render_pass), object_renderer_(device, render_pass), sky_(device, render_pass, install) {
    if (tables_ != nullptr && models_ != nullptr) {
        effects_.emplace(device, render_pass, install, tables_->effects, models_);
        sky_.load_models(*tables_, *models_);
    }
}

LevelScene::~LevelScene() = default;

void LevelScene::load(assets::Level level, float doors, SegmentLogic* logic, const data::LevelState* state) {
    // Destroyed first: the monsters run pathfinding in the current level on other threads.
    simulation_.reset();
    arriving_.clear();
    brought_ = {};
    level_ = std::move(level);
    const auto& place = level_.place;
    if (place) {
        level::mark_heavy(level_.doors, place->segment, place->number);
    }
    object_renderer_.clear();
    models_of_objects_.reset();
    fitting_.clear();
    player_models_.clear();
    item_models_.clear();
    moving_props_.clear();
    moving_monsters_.clear();
    animations_.clear();
    walls_painted_ = false;
    start(doors, logic, state);
    walls_painted_ = true;
    renderer_.load(level_.mesh, level_.textures, level_.water ? &*level_.water : nullptr);
    level_.textures.clear();
    has_water_ = level_.water.has_value();
    level_.water.reset();
    is_under_sky_ = place && sky::over_level(tables_->segments, place->segment, place->number);
}

void LevelScene::restart(SegmentLogic* logic, const data::LevelState* state) {
    simulation_.reset();
    arriving_.clear();
    if (brought_.valid()) {
        models_of_objects_->take(brought_.get());
    }
    start(0.0F, logic, state);
}

void LevelScene::start(float doors, SegmentLogic* logic, const data::LevelState* state) {
    const auto& place = level_.place;
    own_logic_.reset();
    if (logic == nullptr) {
        logic = &own_logic_.emplace(install_, place ? std::optional(place->segment) : std::nullopt);
    }
    simulation_.emplace(level_.bsp, level_.navigation, level::MovingDoors(level_.bsp, level_.doors, doors),
                        static_cast<std::uint32_t>(place ? place->number : 0), logic->flags(), logic->events());
    if (tables_ != nullptr) {
        simulation_->set_combat_rules(rules::CombatRules(steam_version_, difficulty_), tables_->items);
        simulation_->set_spell_rules(tables_->spells, tables_->character_rules);
        simulation_->set_scene_rules(tables_->scene_rules, place ? place->segment : 0, tables_->attachments.sockets);
        const auto* settings = place ? &tables_->segments.segment(place->segment).settings : nullptr;
        simulation_->set_animation_sounds(tables_->animation_sounds,
                                          settings != nullptr && *settings && (*settings)->terrain);
        simulation_->set_growth_rules(rules::Growth(install_.is_steam_version(), tables_->character_rules));
        if (tables_->treasures && tables_->treasure_lists) {
            simulation_->set_loot_rules({*tables_->treasures, *tables_->treasure_lists, tables_->items},
                                        tables_->item_models);
        }
        if (tables_->monster_sounds) {
            simulation_->set_voices(rules::CreatureVoices(*tables_->monster_sounds));
        }
        if (place && tables_->monsters) {
            const auto& segment = tables_->segments.segment(place->segment);
            simulation_->set_spawning({&tables_->encounters, &*tables_->monsters, rules::Encounters(steam_version_),
                                       static_cast<std::uint8_t>(place->segment),
                                       segment.settings && segment.settings->terrain, segment.encounters});
        }
    }
    simulation_->resume(state != nullptr ? *state : data::LevelState{});
    if (effects_) {
        effects_->clear();
        emitters_of_items_ = {};
        emitters_of_creatures_ = {};
        effects_of_statuses_ = {};
    }
    place_level_models();
    add_objects();
    simulation_->settle(seconds_);
    if (effects_) {
        emitters_of_items_.follow(*effects_, *simulation_);
        effects_->advance(Effects::prop_warm_up_seconds, obstacle(), {});
    }
}

void LevelScene::add_objects() {
    objects_.clear();
    lit_objects_.clear();
    first_monster_ = 0;
    end_of_monsters_ = 0;
    first_item_ = 0;
    shown_items_.clear();
    placed_props_.clear();
    showable_props_.clear();
    active_props_.clear();
    shown_props_.clear();
    acting_monsters_.clear();
    pieces_.clear();
    bare_bodies_.clear();
    own_poses_.clear();
    player_outfit_.reset();
    lights_ = level_.lights;
    lasting_lights_ = lights_.size();
    if (effects_ && tables_->prop_kinds) {
        if (!models_of_objects_) {
            models_of_objects_ = std::make_unique<Loading>(*this);
        }
        auto& loading = *models_of_objects_;
        loading.add_props();
        lasting_lights_ = lights_.size();
        first_monster_ = objects_.size();
        loading.add_monsters();
        end_of_monsters_ = first_item_ = objects_.size();
        loading.add_items();
    }
    find_all_lights();
    fade_lights(0.0F);
}

void LevelScene::show_items() {
    const auto first = static_cast<std::ptrdiff_t>(first_item_);
    std::vector<Lit> lit_before(std::make_move_iterator(lit_objects_.begin() + first),
                                std::make_move_iterator(lit_objects_.end()));
    const auto earlier_items = std::exchange(shown_items_, {});
    objects_.resize(first_item_);
    lit_objects_.resize(first_item_);
    // `id`: 0 for an item in flight, which is lit anew wherever it is.
    const auto show = [&](std::uint32_t id, const level::GroundItem& item) {
        const auto model = item_models_.find_or_request(item.model);
        if (!model) {
            return;
        }
        objects_.push_back({*model, glm::make_mat4(item.transform.data())});
        shown_items_.push_back(id);
        const auto was = std::ranges::find(earlier_items, id);
        if (id != 0 && was != earlier_items.end()) {
            lit_objects_.push_back(std::move(lit_before[static_cast<std::size_t>(was - earlier_items.begin())]));
            return;
        }
        const auto& drawable = object_renderer_.drawable(*model);
        Lit made{level::bounding_sphere_of(drawable, drawable.initial_pose(), item.transform),
                 tables_->prop_lights.usual};
        find_lights_of(made);
        made.lit_by = made.in_reach;
        lit_objects_.push_back(std::move(made));
    };
    for (const auto& item : simulation_->items().all()) {
        show(item.id, item.ground_item);
    }
    for (const auto& missile : simulation_->missiles()) {
        show(0, missile.ground_item);
    }
    item_changes_ = simulation_->items().changes();
    missiles_shown_ = !simulation_->missiles().empty();
}

void LevelScene::set_player(std::size_t body_type, const formats::Vec3& feet, float heading, std::uint8_t style,
                            const level::PlayerOutfit& dress) {
    simulation_->set_player({body_type, feet, heading, tables_->actions, style});
    dress_player(style, dress);
}

void LevelScene::dress_player(std::uint8_t style, const level::PlayerOutfit& dress) {
    auto& player = *simulation_->player();
    if (player.style() == style && player_outfit_ == dress) {
        return;
    }
    if (player_outfit_) {
        auto& models = models_of_player(style);
        if (!fitting_.is_done(
                style, dress, models.cast(), [&] { return models.lacking_for_player(style, dress); },
                [&](std::uint8_t player_style, SpawnedCreatureModels brought) {
                    models_of_player(player_style).take(std::move(brought));
                })) {
            return;
        }
    }
    player.redress(style, dress.is_right_handed);
    player_outfit_ = dress;
    add_player_and_items();
}

LevelScene::Loading& LevelScene::models_of_player(std::uint8_t style) {
    auto& models = player_models_[style];
    if (!models) {
        models = std::make_unique<Loading>(*this);
    }
    return *models;
}

void LevelScene::remove_player_and_items() {
    std::erase_if(acting_monsters_, [](const ActingMonster& monster) { return !monster.actor; });
    std::erase_if(pieces_, [&](const Piece& piece) { return piece.monster >= end_of_monsters_; });
    first_item_ = end_of_monsters_;
    objects_.resize(first_item_);
    lit_objects_.resize(first_item_);
    shown_items_.clear();
}

void LevelScene::add_player_and_items() {
    remove_player_and_items();
    if (player_outfit_) {
        models_of_player(simulation_->player()->style()).add_player(*player_outfit_);
    }
    first_item_ = objects_.size();
    show_items();
    find_all_lights();
    fade_lights(0.0F);
    give_own_poses();
}

void LevelScene::add_spawned(const level::Spawn& spawn) {
    if (!models_of_objects_ || !level_.place) {
        return;
    }
    const auto gear = tables_->gear();
    const auto& segment = tables_->segments.segment(level_.place->segment);
    // The simulation has put it where it stands.
    const auto stays = [](const formats::Vec3&) { return std::optional<formats::Vec3>(); };
    const auto creature = level::spawned(spawn, *tables_->monsters, tables_->bodies,
                                         segment.settings && segment.settings->terrain, stays, &gear);
    if (const auto actor = creature ? models_of_objects_->join(*creature) : std::nullopt) {
        arriving_.push_back({*creature, *actor});
    }
}

void LevelScene::show_arrived() {
    bool added = false;
    while (!arriving_.empty()) {
        const auto& oldest = arriving_.front();
        auto& models = *models_of_objects_;
        if (!brought_.valid()) {
            if (auto wanted = models.lacking(oldest.creature); !wanted.empty()) {
                brought_ = load_async(models.cast(), std::move(wanted));
            }
        }
        if (brought_.valid()) {
            if (brought_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
                break;
            }
            models.take(brought_.get());
        }
        if (!std::exchange(added, true)) {
            remove_player_and_items();
        }
        std::size_t skipped_pieces = 0;
        if (!models.add_monster(oldest.creature, oldest.actor, skipped_pieces)) {
            // Nobody fights what cannot be seen.
            auto& unseen = simulation_->actors()[oldest.actor];
            unseen.life.leave();
            unseen.moved = true;
        }
        end_of_monsters_ = objects_.size();
        arriving_.pop_front();
    }
    if (added) {
        add_player_and_items();
    }
}

void LevelScene::advance(float seconds, const glm::dvec3& camera, const std::optional<simulation::Target>& player) {
    const auto flickers_before = static_cast<std::uint64_t>(seconds_ * flickers_per_second);
    seconds_ += std::max(seconds, 0.0F);
    if (static_cast<std::uint64_t>(seconds_ * flickers_per_second) != flickers_before) {
        flicker_ = static_cast<unsigned>(flickering_() % level::PlayerLight::flickers);
    }
    object_renderer_.advance(seconds);
    const auto play = [&](const std::vector<std::size_t>& models) {
        for (const auto model : models) {
            const auto& drawable = object_renderer_.drawable(model);
            object_renderer_.set_pose(drawable.pose(&*drawable.animation, static_cast<float>(seconds_)), model);
        }
    };
    if (props_shown) {
        play(moving_props_);
    }
    if (monsters_shown) {
        play(moving_monsters_);
    }
    simulation_->set_effect_surroundings(surroundings());
    simulation_->update(seconds, seconds_, player);
    for (const auto& spawn : simulation_->take_spawns()) {
        add_spawned(spawn);
    }
    show_arrived();
    if (effects_) {
        launch_effects(*effects_, *simulation_, surroundings());
        show_beams(*effects_, *simulation_, tables_->scene_rules.beams);
        emitters_of_items_.follow(*effects_, *simulation_);
    }
    const bool has_new_model = item_models_.add_one_read();
    if (has_new_model || item_changes_ != simulation_->items().changes() || missiles_shown_ ||
        !simulation_->missiles().empty()) {
        show_items();
    }
    for (const auto& monster : acting_monsters_) {
        place(monster);
    }
    show_moved();
    show_active_props();
    apply_event_visibility();
    give_own_poses();
    // Advanced after the creatures, because the effects on them follow them.
    if (effects_) {
        const auto around = surroundings();
        emitters_of_creatures_.follow(*effects_, simulation_->hand_emitters(), around);
        effects_of_statuses_.follow(*effects_, simulation_->status_visuals(), around);
        effects_->advance(seconds, obstacle(), in_world_units(vec3(camera)), around);
    }
    sky_.advance(seconds);
    if (simulation_->has_moved_doors()) {
        place_level_models();
        find_all_lights();
    }
    fade_lights(seconds);
}

void LevelScene::draw(VkCommandBuffer commands, VkExtent2D extent, const Camera& camera,
                      const std::optional<LightBearer>& bearer) {
    const auto shown_fog = fog_shown ? fog() : std::nullopt;
    const glm::mat4 to_clip = glm::translate(camera.view_projection, glm::vec3(-camera.position));
    if (sky_shown && is_under_sky_) {
        sky_.draw(commands, extent, camera.view_projection,
                  {level_.place->segment, level_.x + camera.position.x * double{level::world_units_per_level_unit},
                   level_.z + camera.position.z * double{level::world_units_per_level_unit}, hour,
                   tables_->segments.daylight_at(hour), weather, fog_colour(), under_water});
    }
    renderer_.textured = textured;
    renderer_.lit = lit;
    renderer_.lightmap_offset = lightmap_offset;
    renderer_.fog = shown_fog;
    renderer_.lights.clear();
    if (bearer) {
        renderer_.lights.push_back(
            player_light_.on_walls(level_.bsp, bearer->feet, bearer->heading, flicker_, placements()));
    }
    for (const auto& added : added_lights()) {
        renderer_.lights.push_back(added.light.on_walls(added.position));
    }
    if (effects_) {
        for (const auto& effect : effects_->lights()) {
            renderer_.lights.push_back(effect.light.on_walls(effect.position));
        }
    }
    light_circling_objects();
    renderer_.draw(commands, extent, to_clip, model_transforms_);

    gather_lights(camera, bearer);
    if ((props_shown && prop_count() != 0) || (monsters_shown && monster_count() != 0) ||
        (items_shown && item_count() != 0) || first_item_ != end_of_monsters_) {
        draw_objects(commands, extent, camera, to_clip, shown_fog);
    }
    if (water_shown) {
        renderer_.draw_water(commands, extent, to_clip, camera.position, level::WaterMotion::at(seconds_));
    }
    if (effects_) {
        draw_effects(commands, extent, camera, shown_fog);
    }
}

// The game paints these into the lightmaps, which comes to the same as a moving light without `extra`.
std::vector<Effects::Lit> LevelScene::added_lights() const {
    std::vector<Effects::Lit> added;
    for (const auto& prop : showable_props_) {
        if (const auto* light = prop.emitter ? simulation_->added_light(prop.object) : nullptr) {
            added.push_back({emitter_of(prop).position, light_of(*light)});
        }
    }
    return added;
}

// 1.5C `00453e30`, Steam `00468a70`.
void LevelScene::light_circling_objects() {
    constexpr std::size_t augustus = 40;
    constexpr std::size_t shadow_ruins = 45;
    constexpr std::uint16_t shadow_crystal = 212;
    const auto segment = level_.place ? level_.place->segment : 0;
    if (segment != augustus && segment != shadow_ruins) {
        return;
    }
    const effects::Light light{segment == augustus ? std::array{224.0F, 224.0F, 255.0F}
                                                   : std::array{200.0F, 128.0F, 255.0F},
                               360.0F, 32.0F};
    for (const auto& item : simulation_->items().all()) {
        if (simulation_->circles(item.ground_item.object) &&
            (segment == augustus || item.ground_item.item == shadow_crystal)) {
            renderer_.lights.push_back(light.on_walls(item.ground_item.position));
        }
    }
}

void LevelScene::draw_objects(VkCommandBuffer commands, VkExtent2D extent, const Camera& camera,
                              const glm::mat4& to_clip, const std::optional<level::Fog>& fog) {
    render::View view;
    view.world = glm::scale(glm::mat4(1.0F), glm::vec3(level_units_per_world_unit)) *
                 render::ModelRenderer::axis_conversion();
    view.projection = to_clip;
    view.camera_position = camera.position;
    view.leaves = model::leaf_sway_at(seconds_);
    view.light_direction = {0.4F, 1.0F, 0.3F};
    if (fog) {
        view.fog = render::Fog{glm::make_vec3(fog->colour.data()), fog->start, fog->end};
    }
    auto visible = object_renderer_.visible(view, objects_);
    for (const auto& prop : showable_props_) {
        if (is_hidden(prop)) {
            visible[*prop.render_index] = false;
        }
    }
    visible_props_ = static_cast<std::size_t>(
        std::count(visible.begin(), visible.begin() + static_cast<std::ptrdiff_t>(first_monster_), true));
    const bool dressed = monsters_shown && gear_shown;
    if (dressed) {
        // What a creature holds can be visible when its body is culled, and is lit like the body.
        held_.clear();
        for (const auto& piece : pieces_) {
            held_.push_back(worn_by(objects_[piece.monster], piece));
        }
        const auto held_visible = object_renderer_.visible(view, held_);
        for (std::size_t i = 0; i < pieces_.size(); ++i) {
            if (held_visible[i]) {
                visible[pieces_[i].monster] = true;
            }
        }
    }
    for (const auto& monster : acting_monsters_) {
        if (!is_seen(monster)) {
            visible[monster.object] = false;
        }
    }
    if (lit) {
        light_objects(visible);
    } else {
        for (auto& object : objects_) {
            object.lighting.reset();
        }
    }
    drawn_.clear();
    for (std::size_t i = 0; i < objects_.size(); ++i) {
        const bool wanted = i < first_monster_     ? props_shown
                            : i < end_of_monsters_ ? monsters_shown
                            : i < first_item_      ? true
                                                   : items_shown;
        if (!wanted || !visible[i]) {
            continue;
        }
        drawn_.push_back(objects_[i]);
        if (const auto bare = bare_bodies_.find(i); !gear_shown && bare != bare_bodies_.end()) {
            drawn_.back().model = bare->second;
        }
    }
    for (const auto& piece : pieces_) {
        if (dressed && visible[piece.monster] && !piece.lost) {
            drawn_.push_back(worn_by(objects_[piece.monster], piece));
        }
    }
    object_renderer_.draw(commands, extent, view, drawn_);
}

void LevelScene::draw_portrait(VkCommandBuffer commands, VkExtent2D extent, const TakePortrait& take,
                               std::uint32_t of) {
    const auto* drawn = acting(of);
    if (drawn == nullptr) {
        return;
    }
    const auto* actor = drawn->actor ? &simulation_->actors()[*drawn->actor] : nullptr;
    const auto* player = simulation_->player();
    const auto& lit_entry = lit_objects_[drawn->object];
    const auto standing = [&](std::size_t model) {
        return portrait_pose(object_renderer_.drawable(model), animations_of(model));
    };
    auto body = objects_[drawn->object];
    const auto pose = standing(body.model);
    body.pose = &pose;
    const auto portrait = take({actor != nullptr ? actor->creature : player->drawn(),
                                &object_renderer_.drawable(body.model), &pose, drawn->centre,
                                lit_entry.sphere ? lit_entry.sphere->radius * level::world_units_per_level_unit : 0.0F,
                                lit_entry.factors, actor == nullptr},
                               tables_->bodies, level_units_per_world_unit);
    body.transform = glm::make_mat4(portrait.turned.transform.data());
    body.lighting = render::Lighting{{&portrait.light, 1}, portrait.ambient, portrait.specular};
    std::vector<render::ModelRenderer::Instance> instances{body};
    // Of the pieces with their own skeleton. Reserved, so that the instances can point at them.
    std::vector<model::Pose> poses_of_pieces;
    poses_of_pieces.reserve(pieces_.size());
    for (const auto& piece : pieces_) {
        if (piece.monster == drawn->object && !piece.lost) {
            instances.push_back(worn_by(body, piece));
            if (!piece.bone) {
                instances.back().pose = &poses_of_pieces.emplace_back(standing(piece.model));
            }
        }
    }
    render::View view;
    view.world = glm::scale(glm::mat4(1.0F), glm::vec3(level_units_per_world_unit)) *
                 render::ModelRenderer::axis_conversion();
    view.projection = glm::translate(portrait.camera.view_projection, glm::vec3(-portrait.camera.position));
    view.camera_position = portrait.camera.position;
    object_renderer_.draw(commands, extent, view, instances);
}

void LevelScene::draw_effects(VkCommandBuffer commands, VkExtent2D extent, const Camera& camera,
                              const std::optional<level::Fog>& fog) {
    const auto light_model = [&](const formats::Vec3& centre,
                                 float radius) -> std::optional<Effects::ModelLighting> {
        if (!lit) {
            return std::nullopt;
        }
        return Effects::ModelLighting::of(
            level::lighting_of(lights_, level_.bsp, centre, radius, tables_->prop_lights.usual, placements()),
            lights_);
    };
    effects_->draw(commands, extent, {camera.view_projection, camera.position, level_units_per_world_unit}, fog,
                   light_model,
                   [&](const formats::Vec3& emitter) { return lighting_of_particles(emitter); });
}

effects::ParticleLighting LevelScene::lighting_of_particles(const formats::Vec3& emitter) const {
    effects::ParticleLighting lighting;
    if (!lit) {
        lighting.min_colour = {255.0F, 255.0F, 255.0F};
        return lighting;
    }
    // shortcut: a door blocks or unblocks a light instantly; fade it as for the objects when a lit emitter stands
    // near a door.
    for (const auto& light : level::lights_in_reach(lights_, level_.bsp, emitter * level_units_per_world_unit,
                                                    level_units_per_world_unit, placements())) {
        if (light.share > 0.0F) {
            lighting.lights.push_back(lights_[light.source]);
        }
    }
    return lighting;
}

effects::Obstacle LevelScene::obstacle() const {
    return [nearby = level::NearbyTrace(level_.bsp, placements())](
               const formats::Vec3& from, const formats::Vec3& to) mutable -> std::optional<formats::Vec3> {
        const auto end = to * level_units_per_world_unit;
        const auto reached = nearby(from * level_units_per_world_unit, end);
        return reached == end ? std::nullopt : std::optional(in_world_units(reached));
    };
}

const LevelScene::ActingMonster* LevelScene::acting(std::uint32_t creature) const {
    const auto found = std::ranges::find_if(acting_monsters_, [&](const ActingMonster& monster) {
        return monster.actor ? simulation_->actors()[*monster.actor].creature.number == creature
                             : creature < level::first_placed_creature;
    });
    return found != acting_monsters_.end() ? &*found : nullptr;
}

effects::Surroundings LevelScene::surroundings() const {
    effects::Surroundings around = simulation_->surroundings();
    around.socket_of = [this](std::uint32_t creature, std::uint8_t socket) -> std::optional<std::array<float, 16>> {
        const auto* monster = acting(creature);
        if (monster == nullptr) {
            return std::nullopt;
        }
        const auto& body = objects_[monster->object];
        const auto& pose = body.pose != nullptr ? *body.pose : object_renderer_.pose(body.model);
        return socket_transform(object_renderer_.drawable(body.model), pose.bones, body.transform,
                                tables_->attachments.sockets, socket);
    };
    around.water_over = [this](const formats::Vec3& place) {
        return effects::surface_over(place, [this](const formats::Vec3& at) {
            return simulation_->paths().liquid_at(at) == simulation::Liquid::Water;
        });
    };
    around.ground_at = [this](const formats::Vec3& place) -> std::optional<float> {
        const auto rest = level::resting_position(level_.bsp, place * level_units_per_world_unit, placements());
        return rest ? std::optional(rest->y * level::world_units_per_level_unit) : std::nullopt;
    };
    return around;
}

const simulation::ActiveProp* LevelScene::active_prop(std::uint32_t object) const {
    const auto props = simulation_->props();
    const auto found =
        std::ranges::find_if(props, [&](const simulation::ActiveProp& prop) { return prop.prop().object == object; });
    return found != props.end() ? &*found : nullptr;
}

std::vector<level::PropSound> LevelScene::prop_sounds() const {
    auto sounds = level_.props.sounds;
    for (auto& sound : sounds) {
        sound.position = sound.position + simulation_->prop_offset(sound.object);
    }
    return sounds;
}

std::vector<LevelScene::PlacedProp> LevelScene::usable_props() const {
    std::vector<PlacedProp> usable;
    for (const auto& [object, sphere] : placed_props_) {
        const auto* prop = active_prop(object);
        // Without a player, as in the viewer, using a broken prop repairs it.
        if ((prop != nullptr && prop->broken() && simulation_->player() != nullptr) ||
            !simulation_->is_usable(object)) {
            continue;
        }
        const bool turns = prop != nullptr && prop->can_turn();
        const auto& shown = prop != nullptr ? prop->shown().sphere : sphere;
        if (shown && (turns || std::as_const(*simulation_).can_use(object))) {
            usable.push_back({object, level::BoundingSphere{in_world_units(shown->centre),
                                                            shown->radius * level::world_units_per_level_unit}});
        }
    }
    return usable;
}

bool LevelScene::use(std::uint32_t object) { return simulation_->use(object, seconds_); }

camera::Barriers LevelScene::barriers() const {
    camera::Barriers barriers;
    barriers.obstacle = nearest_of(obstacle(), simulation_->obstacles());
    barriers.under_water = [&paths = simulation_->paths()](const formats::Vec3& place) {
        return paths.liquid_at(place) != simulation::Liquid::None;
    };
    return barriers;
}

data::FogColour::Rgb LevelScene::fog_colour() const {
    const auto& segments = tables_->segments;
    const auto rule = under_water ? level::fog_colour_under_water : level_.settings->fog_colour;
    return sky::fog_colour(segments.fog_colours, rule, segments.daylight_at(hour), weather);
}

std::optional<level::Fog> LevelScene::fog() const {
    if (!level_.settings) {
        return std::nullopt;
    }
    const auto wall_end = steam_version_ ? level::WallFogEnd::AsSet : level::WallFogEnd::ByViewDistance;
    return under_water ? level::fog_under_water(*level_.settings, as_colour(fog_colour()), wall_end)
                       : level::fog_of(*level_.settings, as_colour(fog_colour()), wall_end);
}

void LevelScene::gather_lights(const Camera& camera, const std::optional<LightBearer>& bearer) {
    lights_.resize(lasting_lights_);
    if (bearer) {
        lights_.push_back(player_light_.on_objects(level_.bsp, bearer->feet, vec3(camera.position), placements()));
    }
    for (const auto& added : added_lights()) {
        lights_.push_back(added.light.on_level_objects(added.position));
        lights_.back().special = false;
    }
    if (effects_) {
        for (const auto& effect : effects_->lights()) {
            lights_.push_back(effect.light.on_level_objects(effect.position));
        }
    }
}

// Culled objects are not drawn, and are left unlit.
void LevelScene::light_objects(const std::vector<bool>& visible) {
    object_lights_.clear();
    const auto* drawn_player = acting(level::player_number);
    std::vector<level::ObjectLighting> lightings(objects_.size());
    for (std::size_t i = 0; i < objects_.size(); ++i) {
        const auto& object = lit_objects_[i];
        if (!visible[i] || !object.sphere) {
            continue;
        }
        const auto& [centre, radius] = *object.sphere;
        auto lit_by = object.lit_by;
        for (const auto& light :
             level::lights_in_reach(frame_lights(), level_.bsp, centre, radius, placements())) {
            lit_by.push_back({lasting_lights_ + light.source, light.share});
        }
        lightings[i] = level::lighting_by(lit_by, lights_, centre, radius, object.factors,
                                          drawn_player != nullptr && drawn_player->object == i);
        for (const auto& light : lightings[i].lights) {
            const auto& at = lights_[light.source].position;
            object_lights_.push_back({{at.x, at.y, at.z}, light.range, glm::make_vec3(light.colour.data())});
        }
    }
    std::size_t first_light = 0;
    for (std::size_t i = 0; i < objects_.size(); ++i) {
        const auto& lighting = lightings[i];
        objects_[i].lighting =
            render::Lighting{std::span(object_lights_).subspan(first_light, lighting.lights.size()),
                             glm::make_vec3(lighting.ambient.data()), glm::make_vec3(lighting.specular.data())};
        first_light += lighting.lights.size();
    }
}

void LevelScene::find_lights_of(Lit& object) const {
    if (object.sphere) {
        object.in_reach = level::lights_in_reach(lasting_lights(), level_.bsp, object.sphere->centre,
                                                 object.sphere->radius, placements());
    }
}

// What a door occludes changes as the door moves.
void LevelScene::find_all_lights() {
    for (auto& object : lit_objects_) {
        find_lights_of(object);
    }
}

void LevelScene::fade_lights(float seconds) {
    for (auto& object : lit_objects_) {
        if (object.lit_by != object.in_reach) {
            auto lit_by = object.in_reach;
            level::fade(lit_by, object.lit_by, seconds);
            object.lit_by = std::move(lit_by);
        }
    }
}

const model::AnimationSet& LevelScene::animations_of(std::size_t model) const {
    static const model::AnimationSet none;
    const auto found = animations_.find(model);
    return found != animations_.end() ? found->second : none;
}

void LevelScene::place_level_models() {
    model_transforms_.clear();
    for (const auto& placement : placements()) {
        const auto& turn = placement.rotation;
        model_transforms_.emplace_back(
            glm::vec4(turn[0], turn[3], turn[6], 0.0F), glm::vec4(turn[1], turn[4], turn[7], 0.0F),
            glm::vec4(turn[2], turn[5], turn[8], 0.0F),
            glm::vec4(placement.translation.x, placement.translation.y, placement.translation.z, 1.0F));
    }
}

// Moves a monster's drawn object to where the monster is now.
void LevelScene::place(const ActingMonster& monster) {
    auto* actor = monster.actor ? &simulation_->actors()[*monster.actor] : nullptr;
    if (actor != nullptr && !std::exchange(actor->moved, false)) {
        return;
    }
    const auto creature = actor != nullptr ? actor->creature : simulation_->player()->drawn();
    const auto transform = glm::make_mat4(level::transform_of(creature, tables_->bodies).data());
    objects_[monster.object].transform = transform;
    for (auto& piece : pieces_) {
        if (actor != nullptr && piece.monster == monster.object && piece.bone) {
            piece.lost = simulation_->has_lost(*actor, piece.item_model);
        }
    }
    auto& object = lit_objects_[monster.object];
    if (object.sphere) {
        const auto centre = glm::vec3(render::ModelRenderer::axis_conversion() * transform * monster.centre) /
                            level::world_units_per_level_unit;
        object.sphere->centre = {centre.x, centre.y, centre.z};
        find_lights_of(object);
    }
}

bool LevelScene::is_seen(const ActingMonster& monster) const {
    return !monster.actor || simulation_->actors()[*monster.actor].is_seen();
}

bool LevelScene::is_hidden(const Showable& prop) const {
    return prop.render_index && (!prop.shown || !(objects_[*prop.render_index].opacity > 0.0F));
}

std::size_t LevelScene::prop_count() const {
    const auto hidden =
        std::ranges::count_if(showable_props_, [&](const Showable& prop) { return is_hidden(prop); });
    return first_monster_ - static_cast<std::size_t>(hidden);
}

void LevelScene::apply_event_visibility() {
    for (const auto& [object, shown] : simulation_->take_shown_props()) {
        const auto prop = std::ranges::find(showable_props_, object, &Showable::object);
        if (prop == showable_props_.end()) {
            continue;
        }
        if (!prop->emitter) {
            prop->shown = shown;
        } else if (shown && !prop->emitting) {
            prop->emitting = effects_->add_emitter(emitter_of(*prop));
        } else if (!shown && prop->emitting) {
            effects_->remove_emitter(*std::exchange(prop->emitting, std::nullopt));
        }
    }
    for (const auto object : simulation_->take_changed_props()) {
        const auto prop = std::ranges::find(showable_props_, object, &Showable::object);
        if (prop != showable_props_.end() && prop->render_index) {
            // shortcut: only the parts of a model that blend show a fade, the others stay as they are until the prop
            // is not drawn at all; blend the whole model once a prop of opaque parts fades where it is seen.
            objects_[*prop->render_index].opacity =
                1.0F - simulation_->prop_transparency(object) / simulation::SceneEvents::not_drawn;
        }
    }
}

level::CarriedEmitter LevelScene::emitter_of(const Showable& prop) const {
    auto emitter = *prop.emitter;
    emitter.position = emitter.position + simulation_->prop_offset(prop.object);
    return emitter;
}

// The game leaves the light of a prop that an event moves where it was (1.5C `00458be2`).
void LevelScene::show_moved() {
    const auto moved = simulation_->walked_props();
    if (moved.empty()) {
        return;
    }
    const auto has_moved = [&](std::uint32_t object) { return std::ranges::find(moved, object) != moved.end(); };
    const auto put = [&](std::size_t index, const model::Matrix& transform,
                         const std::optional<level::BoundingSphere>& sphere) {
        objects_[index].transform = glm::make_mat4(transform.data());
        lit_objects_[index].sphere = sphere;
        find_lights_of(lit_objects_[index]);
    };
    for (const auto& prop : showable_props_) {
        if (prop.emitting && has_moved(prop.object)) {
            effects_->move_emitter(*prop.emitting, emitter_of(prop).position);
        }
    }
    const auto props = simulation_->props();
    for (std::size_t i = 0; i < active_props_.size(); ++i) {
        if (has_moved(props[i].prop().object)) {
            put(active_props_[i], props[i].prop().transform, props[i].shown().sphere);
        }
    }
    for (std::size_t i = 0; i < shown_items_.size(); ++i) {
        const auto* item = simulation_->items().find(shown_items_[i]);
        if (item != nullptr && item->ground_item.object != 0 && has_moved(item->ground_item.object)) {
            const auto& drawable = object_renderer_.drawable(objects_[first_item_ + i].model);
            put(first_item_ + i, item->ground_item.transform,
                level::bounding_sphere_of(drawable, drawable.initial_pose(), item->ground_item.transform));
        }
    }
}

void LevelScene::show_active_props() {
    const auto props = simulation_->props();
    const auto changed = shown_props_.update(props, seconds_);
    const auto shown = shown_props_.instances();
    for (const auto prop : changed) {
        auto& object = objects_[active_props_[prop]];
        object.pose = shown[prop].pose;
        if (std::exchange(object.model, shown[prop].model) != shown[prop].model) {
            auto& lit_object = lit_objects_[active_props_[prop]];
            lit_object.sphere = props[prop].shown().sphere;
            find_lights_of(lit_object);
        }
    }
}

// Lowers a player that climbs until the bone that it holds on with is at the ledge.
void LevelScene::align_to_ledge(render::ModelRenderer::Instance& body) const {
    const auto ledge_grip_bone = simulation_->player()->ledge_grip_bone();
    if (!ledge_grip_bone || body.pose == nullptr) {
        return;
    }
    if (const auto bone = object_renderer_.drawable(body.model).bone_position(*body.pose, *ledge_grip_bone)) {
        const float height = (body.transform * glm::vec4(bone->x, bone->y, bone->z, 0.0F)).z;
        body.transform[3].z -= height;
    }
}

void LevelScene::give_own_poses() {
    const auto pose_of = [&](const model::Playback* playing, std::size_t model) {
        return playing != nullptr
                   ? own_poses_.at(object_renderer_.drawable(model), animations_of(model), *playing, seconds_)
                   : nullptr;
    };
    for (const auto& monster : acting_monsters_) {
        const auto* playing =
            monster.actor ? simulation_->actors()[*monster.actor].playing() : &simulation_->player()->playing();
        auto& object = objects_[monster.object];
        object.pose = pose_of(playing, object.model);
        if (!monster.actor) {
            align_to_ledge(object);
        }
        for (const auto index : monster.pieces) {
            auto& piece = pieces_[index];
            piece.pose = pose_of(playing, piece.model);
        }
    }
    own_poses_.forget_unused();
}

render::ModelRenderer::Instance LevelScene::worn_by(const render::ModelRenderer::Instance& body,
                                                    const Piece& piece) const {
    if (piece.bone) {
        return object_renderer_.attached(body, piece.model, *piece.bone, piece.scale_relative_to_body);
    }
    auto copy = body;
    copy.model = piece.model;
    copy.pose = piece.pose;
    return copy;
}

} // namespace odl::scene

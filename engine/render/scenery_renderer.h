#pragma once

#include "engine/data/model_table.h"
#include "engine/level/fog.h"
#include "engine/formats/image.h"
#include "engine/model/drawable.h"
#include "engine/render/cover_renderer.h"
#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/terrain/cover.h"
#include "engine/terrain/day.h"
#include "engine/terrain/ground_light.h"
#include "engine/terrain/object_light.h"
#include "engine/terrain/rules.h"
#include "engine/terrain/scenery.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace odl::render {

// Draws the overworld's scenery, block by block: its props in daylight as the game lights an
// object outdoors, one sun for them all, of which each prop has its share by its bounding
// sphere and its shade; and its ground cover. They are drawn camera-relative, as the ground is.
// A prop is culled from the distance at which the game has faded it out; the fade itself is not
// drawn. A prop with light factors of its own has its sunlight computed for itself. The props of
// a model whose animation moves it are posed by it, all alike. The monsters and the items that
// are placed on a block are drawn as its props are; a monster without a pose of its own is posed
// by its body's animation, all those of one body alike, and what it wears and holds follows its pose.
// The lights that props carry and those of the frame light the objects in their reach besides the
// sun, and the lights on the ground light the ground cover and, where the release has them raise
// the ground's shade, the sun of the objects over it.
class SceneryRenderer {
public:
    SceneryRenderer(const Device& device, VkRenderPass render_pass);

    // Setting a model or a block and dropping a block wait for nothing.
    // `number` is the model's in the game's table. A model cannot be set twice.
    void set_model(std::size_t number, model::Drawable drawable);
    bool has_model(std::size_t number) const { return models_by_number_.contains(number); }
    const model::Drawable& model(std::size_t number) const { return models_.drawable(models_by_number_.at(number)); }
    // Likewise a body, by its number in the game's table of bodies, whose animation is the one
    // that poses a monster of it, and the model of an item, by its number in the table of those.
    void set_body(std::size_t number, model::Drawable drawable);
    bool has_body(std::size_t number) const { return bodies_by_number_.contains(number); }
    const model::Drawable& body(std::size_t number) const { return models_.drawable(bodies_by_number_.at(number)); }
    void set_item_model(std::size_t number, model::Drawable drawable);
    bool has_item_model(std::size_t number) const { return item_models_by_number_.contains(number); }
    const model::Drawable& item_model(std::size_t number) const {
        return models_.drawable(item_models_by_number_.at(number));
    }
    // The model of an item as a body wears it on the body's skeleton, by the numbers of the two:
    // its animation is the one that poses a monster of the body.
    void set_worn_model(std::size_t item_model, std::size_t body, model::Drawable drawable);
    bool has_worn_model(std::size_t item_model, std::size_t body) const {
        return worn_by_number_.contains({item_model, body});
    }
    const model::Drawable& worn_model(std::size_t item_model, std::size_t body) const {
        return models_.drawable(worn_by_number_.at({item_model, body}));
    }
    // A body with texture swaps applied, as a monster shows it, by the body's number and those swaps.
    void set_dressed_body(std::size_t body, std::vector<data::TextureSwap> swaps, model::Drawable drawable);
    bool has_dressed_body(std::size_t body, const std::vector<data::TextureSwap>& swaps) const {
        return dressed_by_number_.contains({body, swaps});
    }
    // Replaces the props of a block of the same number. Throws a RenderError, and keeps what
    // the block has, for a prop of a model not set. `lights` are those that the props carry:
    // they light the objects of any block for as long as the props are shown.
    void set_block(std::uint32_t number, const std::vector<terrain::SceneryProp>& props,
                   std::span<const terrain::ObjectLight> lights = {});
    // The props among what is placed on a block by hand, which are shown or hidden apart from
    // those of its scenery. Throws as `set_block` does.
    void set_placed(std::uint32_t number, const std::vector<terrain::SceneryProp>& props,
                    std::span<const terrain::ObjectLight> lights = {});
    // The monsters and the items that are placed on a block: see `terrain::Monsters` and
    // `terrain::Items`. Both throw as `set_block` does, for a body or a model not set.
    // `pieces` is what the monsters wear and hold, and `dressed` says which of them show a
    // dressed body. A monster may leave its block.
    struct Poses {
        // Of each monster, and of each piece that has a skeleton of its own: null for the pose of
        // its model. They must last until the block is dropped or its monsters are set again.
        std::vector<const model::Pose*> monsters;
        std::vector<const model::Pose*> pieces;
    };
    void set_monsters(std::uint32_t number, const std::vector<terrain::SceneryProp>& monsters,
                      std::span<const terrain::WornPiece> pieces = {},
                      std::span<const terrain::DressedMonster> dressed = {}, const Poses& poses = {});
    void set_items(std::uint32_t number, const std::vector<terrain::SceneryProp>& items);
    // The ground cover of a block, by its sprite kinds: see `CoverRenderer`.
    void set_sprite_kind(std::size_t number, const formats::Image& image, float sway);
    bool has_sprite_kind(std::size_t number) const { return cover_.has_kind(number); }
    void set_cover(std::uint32_t number, std::span<const terrain::CoverSprite> sprites);
    // Its props, what is placed on it, its monsters, its items and its ground cover.
    void drop_block(std::uint32_t number);
    bool has_block(std::uint32_t number) const { return blocks_.contains(number); }
    // Of the blocks held, those that are shown.
    std::size_t prop_count() const;
    std::size_t monster_count() const;
    std::size_t item_count() const;
    std::size_t sprite_count() const { return cover_.sprite_count(); }

    // Advances the UV scrolling and the wind in the leaves by one frame.
    void advance(float seconds);

    // To be called inside the render pass, once per frame, with what
    // `TerrainRenderer::draw` takes.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection,
              const glm::dvec3& camera_position);
    // How many props the last `draw` did not cull, how many monsters and items, how many
    // objects that the monsters wear, and how many sprites of the ground cover the blocks
    // hold that it did not cull.
    std::size_t visible_props() const {
        return models_.drawn() - visible_monsters_ - visible_items_ - visible_pieces_;
    }
    std::size_t visible_monsters() const { return visible_monsters_; }
    std::size_t visible_pieces() const { return visible_pieces_; }
    std::size_t visible_items() const { return visible_items_; }
    std::size_t visible_sprites() const { return cover_.visible_sprites(); }

    // Without it the props are lit by the model renderer's default light, and the ground
    // cover is unlit.
    bool lit = true;
    bool props_shown = true;
    bool placed_shown = true;
    bool monsters_shown = true;
    // What the monsters wear and hold, and the texture swaps that it applies to their bodies.
    bool gear_shown = true;
    bool items_shown = true;
    bool cover_shown = true;
    terrain::Rules rules = terrain::collectors_rules;
    terrain::DayColours day;
    // Of the day, from 0 to 24.
    float hour = 12.0F;
    // The light factors of an object whose kind has none of its own.
    data::LightFactors factors;
    // The lights of the frame, in world units from the overworld's corner: on the objects, before
    // those that the props carry, and on the ground.
    std::vector<terrain::ObjectLight> object_lights;
    std::vector<terrain::GroundLight> ground_lights;
    // The view distance, in world units: see `terrain::prop_draw_distance` and
    // `terrain::cover_draw_distance`.
    float view_distance = 0.0F;
    // In world units: on the ground cover as on the ground, on the props as on an object.
    std::optional<level::Fog> fog;

private:
    static constexpr std::uint32_t in_the_shared_sun = 0xFFFFFFFF;
    struct Prop {
        // Its index in `models_`.
        std::uint32_t model = 0;
        // The index in its list's `own_light` of the light on it, or `in_the_shared_sun`.
        std::uint32_t own_light = in_the_shared_sun;
        // As `model::world_transform` gives it, without the translation.
        glm::mat4 rotation_scale{1.0F};
        glm::dvec3 position{0.0};
        glm::dvec3 centre{0.0};
        float radius = 0;
        // Of 255.
        std::uint8_t shade = 0;
        // See `terrain::SceneryProp`.
        float ground = 0;
        bool without_highlight = false;
        // Its own, if it has one.
        const model::Pose* pose = nullptr;
    };
    struct OwnLight {
        data::LightFactors factors;
    };
    struct Props {
        std::vector<Prop> props;
        std::vector<OwnLight> own_light;
        // Those that the props carry.
        std::vector<terrain::ObjectLight> lights;
        // The bounding box of their bounding spheres and of what is drawn of them.
        glm::dvec3 low{0.0};
        glm::dvec3 high{0.0};
        // The models of `moving_models_` among theirs.
        std::vector<std::uint32_t> moving;
    };
    struct Piece {
        // Which of the block's monsters has it.
        std::uint32_t monster = 0;
        // Its index in `models_`.
        std::uint32_t model = 0;
        // See `terrain::WornPiece`.
        std::optional<std::size_t> bone;
        float scale_relative_to_body = 1.0F;
        // As a prop has one.
        const model::Pose* pose = nullptr;
    };
    // A monster that shows a dressed body, and its body without the texture swaps, by its
    // index in `models_`.
    struct BareBody {
        std::uint32_t monster = 0;
        std::uint32_t model = 0;
    };
    struct Block {
        Props scenery;
        Props placed;
        Props monsters;
        std::vector<Piece> pieces;
        std::vector<BareBody> bare_bodies;
        Props items;
    };
    // By a number in one of the game's tables, a model's index in `models_`.
    using ModelNumbers = std::unordered_map<std::size_t, std::size_t>;

    void add(ModelNumbers& numbers, std::size_t number, model::Drawable drawable, const char* what);
    void add_animated(ModelNumbers& numbers, std::size_t number, model::Drawable drawable, const char* what);
    Props make_props(std::uint32_t block, const std::vector<terrain::SceneryProp>& props, const ModelNumbers& numbers,
                     const char* what, std::span<const terrain::ObjectLight> lights = {}) const;
    // What lights an object besides the sun, relative to the camera.
    struct Beside {
        std::vector<Light> lights;
        bool first_is_main = false;
        glm::vec3 ambient{0.0F};
        glm::vec3 specular{0.0F};
    };
    // Stores in `lights_in_reach_` and `ground_lights_in_reach_` those of the frame that reach
    // the bounding box of `props`.
    void find_lights_in_reach(const Props& props);
    // Of the lights in reach.
    std::optional<Beside> lights_beside_the_sun(const Prop& prop, const data::LightFactors& factors,
                                                const glm::dvec3& camera_position) const;
    // Extends the bounding box of `props` to contain the bounding sphere `drawn` of a model at
    // `position`, rotated and scaled by `rotation_scale`, and `margin` world units around that.
    static void extend_bounds(Props& props, const glm::dvec3& position, const glm::mat4& rotation_scale,
                              const ModelRenderer::BoundingSphere& drawn, double margin = 0.0);
    // Poses the models by their animations at the current time.
    void pose(std::vector<std::uint32_t>& models);
    // Among `instances_` from `first` to `last`, in their current poses.
    std::size_t count_visible(const View& view, std::size_t first, std::size_t last) const;
    // Appends to `instances_` what the monsters of `worn_` wear and hold, and returns how many
    // of those are visible: one can be when its monster's body is not.
    std::size_t add_worn_instances(const View& view);
    // With `instance_of_prop`, stores for each prop its index in `instances_`, or `no_instance`.
    void add_instances(const Props& props, const glm::mat4& view_projection, const glm::dvec3& camera_position,
                       double fade_end, std::vector<std::size_t>* instance_of_prop = nullptr);

    ModelRenderer models_;
    CoverRenderer cover_;
    ModelNumbers models_by_number_;
    ModelNumbers bodies_by_number_;
    ModelNumbers item_models_by_number_;
    std::map<std::pair<std::size_t, std::size_t>, std::size_t> worn_by_number_;
    std::map<std::pair<std::size_t, std::vector<data::TextureSwap>>, std::size_t> dressed_by_number_;
    std::map<std::uint32_t, Block> blocks_;
    struct OwnLit {
        // In `instances_`.
        std::size_t instance = 0;
        const Prop* prop = nullptr;
        const OwnLight* light = nullptr;
        // Of 255, as the lights on the ground leave it.
        std::uint8_t shade = 0;
        std::optional<Beside> beside;
    };
    // Of the frame that is being drawn: the instances, those of them with a light of their own,
    // and the lights of each of those, its sun among them.
    std::vector<ModelRenderer::Instance> instances_;
    std::vector<OwnLit> own_lit_;
    std::vector<Light> own_suns_;
    // The lights on the objects, those of them and of the lights on the ground that reach the
    // props being added, and what lights the instances in the shared sun besides it.
    std::vector<terrain::ObjectLight> lights_;
    std::vector<terrain::ObjectLight> lights_in_reach_;
    std::vector<terrain::GroundLight> ground_lights_in_reach_;
    std::deque<Beside> beside_;
    std::deque<Lighting> lighting_beside_;
    // The indices in `models_` of the models of props and monsters that their animation moves, and
    // those of them in the blocks that the frame draws.
    std::unordered_set<std::uint32_t> moving_models_;
    std::vector<std::uint32_t> visible_moving_;
    static constexpr std::size_t no_instance = static_cast<std::size_t>(-1);
    std::vector<std::size_t> instance_of_prop_;
    struct Worn {
        // In `instances_`, the monster that has it.
        std::size_t instance = 0;
        const Piece* piece = nullptr;
    };
    std::vector<Worn> worn_;
    std::size_t visible_monsters_ = 0;
    std::size_t visible_pieces_ = 0;
    std::size_t visible_items_ = 0;
    double seconds_ = 0.0;
};

} // namespace odl::render

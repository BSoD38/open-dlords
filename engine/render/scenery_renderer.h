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

// Draws the overworld's scenery, block by block: its props and its ground cover, camera-relative
// like the ground. Props are lit by daylight as the game lights an object outdoors: there is one
// sun, and each prop's sunlight depends on its bounding sphere and shade. A prop with its own light
// factors has its sunlight computed separately. A prop is culled beyond the distance at which the
// game has faded it out; the fade itself is not drawn. All props of an animated model share one
// pose from its animation. Monsters and items placed on a block are drawn like props. Monsters of
// one body type without their own pose share the pose of the body type's animation, and what a monster wears
// and holds follows its pose. The lights that props carry and the frame's lights also light the
// objects in range. The lights on the ground light the ground cover and, in a release where they
// raise the ground's shade, the sunlight on the objects above.
class SceneryRenderer {
public:
    SceneryRenderer(const Device& device, VkRenderPass render_pass);

    // Setting a model or a block and dropping a block do not wait for the GPU.
    // `number` is the model's index in the game's table. A model cannot be set twice.
    void set_model(std::size_t number, model::Drawable drawable);
    bool has_model(std::size_t number) const { return models_by_number_.contains(number); }
    const model::Drawable& model(std::size_t number) const { return models_.drawable(models_by_number_.at(number)); }
    // Likewise for a body type, by its index in the game's body table (its animation poses the
    // monsters of that body type), and for the model of an item, by its index in the item model table.
    void set_body(std::size_t number, model::Drawable drawable);
    bool has_body(std::size_t number) const { return bodies_by_number_.contains(number); }
    const model::Drawable& body(std::size_t number) const { return models_.drawable(bodies_by_number_.at(number)); }
    void set_item_model(std::size_t number, model::Drawable drawable);
    bool has_item_model(std::size_t number) const { return item_models_by_number_.contains(number); }
    const model::Drawable& item_model(std::size_t number) const {
        return models_.drawable(item_models_by_number_.at(number));
    }
    // The model of an item as worn by a body type, skinned to the body type's skeleton, by the indices
    // of the two. Its animation is the one that poses a monster of that body type.
    void set_worn_model(std::size_t item_model, std::size_t body_type, model::Drawable drawable);
    bool has_worn_model(std::size_t item_model, std::size_t body_type) const {
        return worn_by_number_.contains({item_model, body_type});
    }
    const model::Drawable& worn_model(std::size_t item_model, std::size_t body_type) const {
        return models_.drawable(worn_by_number_.at({item_model, body_type}));
    }
    // A body type with texture swaps applied, as a monster shows it, by its index and the swaps.
    void set_dressed_body(std::size_t body_type, std::vector<data::TextureSwap> swaps, model::Drawable drawable);
    bool has_dressed_body(std::size_t body_type, const std::vector<data::TextureSwap>& swaps) const {
        return dressed_by_number_.contains({body_type, swaps});
    }
    // Replaces the props of a block of the same number. Throws a RenderError, and keeps what
    // the block has, for a prop whose model is not set. `lights` are the lights that the props
    // carry. They light objects in any block while the props are shown.
    void set_block(std::uint32_t number, const std::vector<terrain::SceneryProp>& props,
                   std::span<const terrain::ObjectLight> lights = {});
    // The hand-placed props of a block. They are shown or hidden separately from the props of its
    // scenery. Throws as `set_block` does. `poses` has the pose of each prop that has one of its own,
    // in their order, and null for the others. The poses must stay alive until the block is dropped
    // or its placed props are set again.
    void set_placed(std::uint32_t number, const std::vector<terrain::SceneryProp>& props,
                    std::span<const terrain::ObjectLight> lights = {},
                    std::span<const model::Pose* const> poses = {});
    // The monsters and the items that are placed on a block: see `terrain::Monsters` and
    // `terrain::Items`. Both throw as `set_block` does, for a body type or a model that is not set.
    // `pieces` is what the monsters wear and hold, and `dressed` says which monsters show a
    // dressed body. A monster may be outside its block.
    struct Poses {
        // Poses for the monsters and for the pieces, in their order. Only a piece with its own
        // skeleton uses its entry. Null means the pose of the model. The poses must stay alive until
        // the block is dropped or its monsters are set again.
        std::vector<const model::Pose*> monsters;
        std::vector<const model::Pose*> pieces;
    };
    void set_monsters(std::uint32_t number, const std::vector<terrain::SceneryProp>& monsters,
                      std::span<const terrain::WornPiece> pieces = {},
                      std::span<const terrain::DressedMonster> dressed = {}, const Poses& poses = {});
    void set_items(std::uint32_t number, const std::vector<terrain::SceneryProp>& items);
    // The sprite kinds and, per block, the sprites of the ground cover: see `CoverRenderer`.
    void set_sprite_kind(std::size_t number, const formats::Image& image, float sway);
    bool has_sprite_kind(std::size_t number) const { return cover_.has_kind(number); }
    void set_cover(std::uint32_t number, std::span<const terrain::CoverSprite> sprites);
    // Removes a block's props, placed props, monsters, items and ground cover.
    void drop_block(std::uint32_t number);
    bool has_block(std::uint32_t number) const { return blocks_.contains(number); }
    // The numbers of props, monsters, items and sprites in the loaded blocks. Hidden props,
    // monsters and items are not counted.
    std::size_t prop_count() const;
    std::size_t monster_count() const;
    std::size_t item_count() const;
    std::size_t sprite_count() const { return cover_.sprite_count(); }

    // Advances the UV scrolling and the wind in the leaves by one frame.
    void advance(float seconds);

    // To be called inside the render pass, once per frame, with the same arguments as
    // `TerrainRenderer::draw`.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& view_projection,
              const glm::dvec3& camera_position);
    // Draws the monsters of one block alone, with what they wear and hold, lit by `lighting` only, whose
    // lights are at positions relative to the camera. To be called inside a render pass of its own,
    // while no frame of `draw` is in flight. Draws nothing for a block that is not loaded.
    void draw_monsters_alone(VkCommandBuffer commands, VkExtent2D extent, std::uint32_t block,
                             const glm::mat4& view_projection, const glm::dvec3& camera_position,
                             const Lighting& lighting);
    // The numbers of props, monsters, items, worn or held pieces and ground cover sprites that the
    // last `draw` did not cull.
    std::size_t visible_props() const {
        return models_.drawn() - visible_monsters_ - visible_items_ - visible_pieces_;
    }
    std::size_t visible_monsters() const { return visible_monsters_; }
    std::size_t visible_pieces() const { return visible_pieces_; }
    std::size_t visible_items() const { return visible_items_; }
    std::size_t visible_sprites() const { return cover_.visible_sprites(); }

    // If false, the props are lit by the model renderer's default light and the ground cover is
    // unlit.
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
    // The hour of the day, from 0 to 24.
    float hour = 12.0F;
    // The light factors for an object whose kind has none of its own.
    data::LightFactors factors;
    // This frame's lights, with positions in world units from the overworld's corner.
    // `object_lights` light the objects and are listed before the props' lights. `ground_lights`
    // light the ground.
    std::vector<terrain::ObjectLight> object_lights;
    std::vector<terrain::GroundLight> ground_lights;
    // The view distance, in world units: see `terrain::prop_draw_distance` and
    // `terrain::cover_draw_distance`.
    float view_distance = 0.0F;
    // In world units. It applies to the ground cover as to the ground, and to props as to objects.
    std::optional<level::Fog> fog;

private:
    static constexpr std::uint32_t in_the_shared_sun = 0xFFFFFFFF;
    struct Prop {
        // Its index in `models_`.
        std::uint32_t model = 0;
        // Its index in `Props::own_light`, or `in_the_shared_sun`.
        std::uint32_t own_light = in_the_shared_sun;
        // As `model::world_transform` gives it, without the translation.
        glm::mat4 rotation_scale{1.0F};
        glm::dvec3 position{0.0};
        glm::dvec3 centre{0.0};
        float radius = 0;
        // Out of 255.
        std::uint8_t shade = 0;
        // See `terrain::SceneryProp`.
        float ground = 0;
        bool without_highlight = false;
        // See `terrain::SceneryProp`.
        bool is_player = false;
        // The prop's own pose. Null if it has none.
        const model::Pose* pose = nullptr;
    };
    struct OwnLight {
        data::LightFactors factors;
    };
    struct Props {
        std::vector<Prop> props;
        std::vector<OwnLight> own_light;
        std::vector<terrain::ObjectLight> lights;
        // The bounding box of the props' bounding spheres and of everything drawn for them.
        glm::dvec3 low{0.0};
        glm::dvec3 high{0.0};
        // The models of these props that are in `moving_models_`.
        std::vector<std::uint32_t> moving;
    };
    struct Piece {
        // The index of the block's monster that has this piece.
        std::uint32_t monster = 0;
        // Its index in `models_`.
        std::uint32_t model = 0;
        // See `terrain::WornPiece`.
        std::optional<std::size_t> bone;
        float scale_relative_to_body = 1.0F;
        // As `Prop::pose`.
        const model::Pose* pose = nullptr;
    };
    // A monster that shows a dressed body. `model` is the index in `models_` of its body without
    // the texture swaps.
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
    // Maps an index in one of the game's tables to a model's index in `models_`.
    using ModelNumbers = std::unordered_map<std::size_t, std::size_t>;

    void add(ModelNumbers& numbers, std::size_t number, model::Drawable drawable, const char* what);
    void add_animated(ModelNumbers& numbers, std::size_t number, model::Drawable drawable, const char* what);
    Props make_props(std::uint32_t block, const std::vector<terrain::SceneryProp>& props, const ModelNumbers& numbers,
                     const char* what, std::span<const terrain::ObjectLight> lights = {}) const;
    // The lighting of an object other than the sun, with camera-relative positions.
    struct Beside {
        std::vector<Light> lights;
        bool first_is_main = false;
        glm::vec3 ambient{0.0F};
        glm::vec3 specular{0.0F};
    };
    // Stores the lights that reach the bounding box of `props` in `lights_in_reach_` and
    // `ground_lights_in_reach_`.
    void find_lights_in_reach(const Props& props);
    // The lights of `lights_in_reach_` that light `prop`. Empty if there are none.
    std::optional<Beside> lights_beside_the_sun(const Prop& prop, const data::LightFactors& factors,
                                                const glm::dvec3& camera_position) const;
    // Extends the bounding box of `props` to contain the bounding sphere `drawn` of a model at
    // `position`, rotated and scaled by `rotation_scale`, and `margin` world units around that.
    static void extend_bounds(Props& props, const glm::dvec3& position, const glm::mat4& rotation_scale,
                              const ModelRenderer::BoundingSphere& drawn, double margin = 0.0);
    // Poses the models by their animations at the current time.
    void pose(std::vector<std::uint32_t>& models);
    // The number of visible instances in `instances_` from `first` up to `last`, in their current
    // poses.
    std::size_t count_visible(const View& view, std::size_t first, std::size_t last) const;
    // Without lighting.
    static ModelRenderer::Instance instance_of(const Prop& prop, const glm::dvec3& camera_position);
    ModelRenderer::Instance worn_by(const ModelRenderer::Instance& body, const Piece& piece) const;
    // Appends to `instances_` the pieces in `worn_` and returns how many of them are visible. A
    // piece can be visible when its monster's body is not.
    std::size_t add_worn_instances(const View& view);
    // Appends the props to `instances_`. If `instance_of_prop` is not null, it receives each prop's
    // index in `instances_`, or `no_instance`.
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
        // Index into `instances_`.
        std::size_t instance = 0;
        const Prop* prop = nullptr;
        const OwnLight* light = nullptr;
        // Out of 255, after the lights on the ground have raised it.
        std::uint8_t shade = 0;
        std::optional<Beside> beside;
    };
    // For the frame being drawn: the instances, those with their own sunlight, and the lights of
    // each of those, including its sun.
    std::vector<ModelRenderer::Instance> instances_;
    std::vector<OwnLit> own_lit_;
    std::vector<Light> own_suns_;
    // All lights on the objects, then those lights and ground lights that reach the props being
    // added, then the lighting other than the sun of the instances in the shared sun.
    std::vector<terrain::ObjectLight> lights_;
    std::vector<terrain::ObjectLight> lights_in_reach_;
    std::vector<terrain::GroundLight> ground_lights_in_reach_;
    std::deque<Beside> beside_;
    std::deque<Lighting> lighting_beside_;
    // Indices into `models_`: the models of props and monsters that are animated, and those of them
    // in the blocks that the frame draws.
    std::unordered_set<std::uint32_t> moving_models_;
    std::vector<std::uint32_t> visible_moving_;
    static constexpr std::size_t no_instance = static_cast<std::size_t>(-1);
    std::vector<std::size_t> instance_of_prop_;
    struct Worn {
        // The index in `instances_` of the monster that has the piece.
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

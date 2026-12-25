#pragma once

#include "engine/data/model_table.h"
#include "engine/level/fog.h"
#include "engine/formats/picture.h"
#include "engine/model/drawable.h"
#include "engine/render/cover_renderer.h"
#include "engine/render/device.h"
#include "engine/render/model_renderer.h"
#include "engine/terrain/cover.h"
#include "engine/terrain/day.h"
#include "engine/terrain/rules.h"
#include "engine/terrain/scenery.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace odl::render {

// Draws the overworld's scenery, block by block: its props in the light of the day as the game
// lights a thing outdoors, one sun for them all, of which each prop has its share by its ball
// and its shade; and its ground cover. They are drawn from where the eye is, as the ground is.
// A prop is left out from where the game has let it fade to nothing; the fading itself is not
// drawn. A prop with light factors of its own has its light of the sun worked out for itself.
// The monsters and the items that are placed on a block are drawn as its props are; a monster
// moves as its body's animation has it, all those of one body alike, and what it wears and holds
// moves with it.
class SceneryRenderer {
public:
    SceneryRenderer(const Device& device, VkRenderPass render_pass);

    // Giving a model or a block and dropping a block wait for nothing.
    // `number` is the model's in the game's table. Takes no model twice.
    void set_model(std::size_t number, model::Drawable drawable);
    bool has_model(std::size_t number) const { return models_by_number_.contains(number); }
    // Likewise a body, by its number in the game's table of bodies, whose animation is the one a
    // monster of it stands in, and the model of an item, by its number in the table of those.
    void set_body(std::size_t number, model::Drawable drawable);
    bool has_body(std::size_t number) const { return bodies_by_number_.contains(number); }
    void set_item_model(std::size_t number, model::Drawable drawable);
    bool has_item_model(std::size_t number) const { return item_models_by_number_.contains(number); }
    // The model of an item as a body wears it on its own skeleton, by the numbers of the two:
    // its animation is the one a monster of the body stands in.
    void set_worn_model(std::size_t item_model, std::size_t body, model::Drawable drawable);
    bool has_worn_model(std::size_t item_model, std::size_t body) const {
        return worn_by_number_.contains({item_model, body});
    }
    // A body as a monster shows it with other pictures in place of its textures, by the body's
    // number and those pictures.
    void set_dressed_body(std::size_t body, std::vector<data::TextureSwap> swaps, model::Drawable drawable);
    bool has_dressed_body(std::size_t body, const std::vector<data::TextureSwap>& swaps) const {
        return dressed_by_number_.contains({body, swaps});
    }
    // Takes the place of the props of a block of the same number. Throws a RenderError, and
    // keeps what the block has, for a prop of a model not given.
    void set_block(std::uint32_t number, const std::vector<terrain::SceneryProp>& props);
    // The props among what is placed on a block by hand, which are shown or hidden apart from
    // those of its scenery. Throws as `set_block` does.
    void set_placed(std::uint32_t number, const std::vector<terrain::SceneryProp>& props);
    // The monsters and the items that are placed on a block: see `terrain::Monsters` and
    // `terrain::Items`. Both throw as `set_block` does, for a body or a model not given.
    // `pieces` is what the monsters wear and hold, and `dressed` says which of them show a
    // dressed body.
    void set_monsters(std::uint32_t number, const std::vector<terrain::SceneryProp>& monsters,
                      std::span<const terrain::WornPiece> pieces = {},
                      std::span<const terrain::DressedMonster> dressed = {});
    void set_items(std::uint32_t number, const std::vector<terrain::SceneryProp>& items);
    // The ground cover of a block, by the kinds of sprite it is of: see `CoverRenderer`.
    void set_sprite_kind(std::size_t number, const formats::Picture& picture, float sway);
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

    // Moves the scrolling textures and the wind in the leaves on by one frame.
    void advance(float seconds);

    // To be called inside the render pass, once for a frame, with what `TerrainRenderer::draw`
    // takes.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& eye_to_clip, const glm::dvec3& eye);
    // How many props the last `draw` did not leave out, how many monsters and items, how many
    // things that the monsters wear, and how many sprites of the ground cover the blocks hold
    // that it did not.
    std::size_t props_in_sight() const {
        return models_.drawn() - monsters_in_sight_ - items_in_sight_ - pieces_in_sight_;
    }
    std::size_t monsters_in_sight() const { return monsters_in_sight_; }
    std::size_t pieces_in_sight() const { return pieces_in_sight_; }
    std::size_t items_in_sight() const { return items_in_sight_; }
    std::size_t sprites_in_sight() const { return cover_.sprites_in_sight(); }

    // Without it the props stand in a light of the renderer's own, and the ground cover shows
    // its pictures as they are.
    bool lit = true;
    bool props_shown = true;
    bool placed_shown = true;
    bool monsters_shown = true;
    // What the monsters wear and hold, and the pictures that their bodies show by it.
    bool gear_shown = true;
    bool items_shown = true;
    bool cover_shown = true;
    terrain::Rules rules = terrain::collectors_rules;
    terrain::DayColours day;
    // Of the day, from 0 to 24.
    float hour = 12.0F;
    // What the game sums the light on a thing with when the thing's kind has none of its own.
    data::LightFactors factors;
    // How far the view reaches, in world units: see `terrain::prop_reach` and
    // `terrain::cover_reach`.
    float view_distance = 0.0F;
    // In world units: on the ground cover as on the ground, on the props as on a thing.
    std::optional<level::Fog> fog;

private:
    static constexpr std::uint32_t in_the_shared_sun = 0xFFFFFFFF;
    struct Prop {
        // Its number in `models_`.
        std::uint32_t model = 0;
        // Which of its list's `own_light` it is lit by, or `in_the_shared_sun`.
        std::uint32_t own_light = in_the_shared_sun;
        // As `model::placement` gives it, without where the prop stands.
        glm::mat4 turned{1.0F};
        glm::dvec3 position{0.0};
        glm::dvec3 centre{0.0};
        float radius = 0;
        // From 0 to 1.
        float shade = 0;
    };
    struct OwnLight {
        data::LightFactors factors;
        // Of 255.
        std::uint8_t shade = 0;
    };
    struct Props {
        std::vector<Prop> props;
        std::vector<OwnLight> own_light;
        // Around their balls and what is drawn of them.
        glm::dvec3 low{0.0};
        glm::dvec3 high{0.0};
    };
    struct Piece {
        // Which of the block's monsters has it.
        std::uint32_t monster = 0;
        // Its number in `models_`.
        std::uint32_t model = 0;
        // See `terrain::WornPiece`.
        std::optional<std::size_t> bone;
        float against_the_body = 1.0F;
    };
    // A monster that shows a dressed body, and its body as it is, by its number in `models_`.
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
    // By a number in one of the game's tables, a model's number in `models_`.
    using ModelNumbers = std::unordered_map<std::size_t, std::size_t>;

    void add(ModelNumbers& numbers, std::size_t number, model::Drawable drawable, const char* what);
    Props made_of(std::uint32_t block, const std::vector<terrain::SceneryProp>& props, const ModelNumbers& numbers,
                  const char* what) const;
    // Widens the box of `props` to hold what is drawn of a model that stands at `place`, turned
    // and scaled by `turned`, and `slack` world units around that.
    static void take_in(Props& props, const glm::dvec3& place, const glm::mat4& turned,
                        const ModelRenderer::Sphere& drawn, double slack = 0.0);
    // Stands the bodies of the monsters in sight among `placed_` from `first` to `last`, and of
    // those of `worn_`, as they are at this moment, and gives how many monsters are in sight.
    std::size_t pose_in_sight(const View& view, std::size_t first, std::size_t last);
    // Adds to `placed_` what the monsters of `worn_` wear and hold, and gives how many of those
    // things are in sight: one can be when its monster's body is not.
    std::size_t place_pieces(const View& view);
    // With `copies`, says for each of the props which of `placed_` it is, or `not_placed`.
    void place(const Props& props, const glm::mat4& eye_to_clip, const glm::dvec3& eye, double gone_at,
               std::vector<std::size_t>* copies = nullptr);

    ModelRenderer models_;
    CoverRenderer cover_;
    ModelNumbers models_by_number_;
    ModelNumbers bodies_by_number_;
    ModelNumbers item_models_by_number_;
    std::map<std::pair<std::size_t, std::size_t>, std::size_t> worn_by_number_;
    std::map<std::pair<std::size_t, std::vector<data::TextureSwap>>, std::size_t> dressed_by_number_;
    std::map<std::uint32_t, Block> blocks_;
    struct LitOnItsOwn {
        // In `placed_`.
        std::size_t copy = 0;
        const Prop* prop = nullptr;
        const OwnLight* light = nullptr;
    };
    // Of the frame that is being drawn: the copies, those of them with a light of their own, and
    // the sun of each of those.
    std::vector<ModelRenderer::Placed> placed_;
    std::vector<LitOnItsOwn> lit_on_their_own_;
    std::vector<Light> own_suns_;
    std::vector<std::size_t> bodies_in_sight_;
    static constexpr std::size_t not_placed = static_cast<std::size_t>(-1);
    std::vector<std::size_t> copies_;
    struct Worn {
        // In `placed_`, the monster that has it.
        std::size_t copy = 0;
        const Piece* piece = nullptr;
    };
    std::vector<Worn> worn_;
    std::size_t monsters_in_sight_ = 0;
    std::size_t pieces_in_sight_ = 0;
    std::size_t items_in_sight_ = 0;
    double seconds_ = 0.0;
};

} // namespace odl::render

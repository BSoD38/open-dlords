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
#include <vector>

namespace odl::render {

// Draws the overworld's scenery, block by block: its props in the light of the day as the game
// lights a thing outdoors, one sun for them all, of which each prop has its share by its ball
// and its shade; and its ground cover. They are drawn from where the eye is, as the ground is.
// A prop is left out from where the game has let it fade to nothing; the fading itself is not
// drawn. A prop with light factors of its own has its light of the sun worked out for itself.
class SceneryRenderer {
public:
    SceneryRenderer(const Device& device, VkRenderPass render_pass);

    // Giving a model or a block and dropping a block wait for nothing.
    // `number` is the model's in the game's table. Takes no model twice.
    void set_model(std::size_t number, model::Drawable drawable);
    bool has_model(std::size_t number) const { return models_by_number_.contains(number); }
    // Takes the place of the props of a block of the same number. Throws a RenderError, and
    // keeps what the block has, for a prop of a model not given.
    void set_block(std::uint32_t number, const std::vector<terrain::SceneryProp>& props);
    // The props among what is placed on a block by hand, which are shown or hidden apart from
    // those of its scenery. Throws as `set_block` does.
    void set_placed(std::uint32_t number, const std::vector<terrain::SceneryProp>& props);
    // The ground cover of a block, by the kinds of sprite it is of: see `CoverRenderer`.
    void set_sprite_kind(std::size_t number, const formats::Picture& picture, float sway);
    bool has_sprite_kind(std::size_t number) const { return cover_.has_kind(number); }
    void set_cover(std::uint32_t number, std::span<const terrain::CoverSprite> sprites);
    // Its props, what is placed on it and its ground cover.
    void drop_block(std::uint32_t number);
    bool has_block(std::uint32_t number) const { return blocks_.contains(number); }
    // Of the blocks held, those that are shown.
    std::size_t prop_count() const;
    std::size_t sprite_count() const { return cover_.sprite_count(); }

    // Moves the scrolling textures and the wind in the leaves on by one frame.
    void advance(float seconds);

    // To be called inside the render pass, once for a frame, with what `TerrainRenderer::draw`
    // takes.
    void draw(VkCommandBuffer commands, VkExtent2D extent, const glm::mat4& eye_to_clip, const glm::dvec3& eye);
    // How many props the last `draw` did not leave out, and how many sprites of the ground
    // cover the blocks hold that it did not.
    std::size_t props_in_sight() const { return models_.drawn(); }
    std::size_t sprites_in_sight() const { return cover_.sprites_in_sight(); }

    // Without it the props stand in a light of the renderer's own, and the ground cover shows
    // its pictures as they are.
    bool lit = true;
    bool props_shown = true;
    bool placed_shown = true;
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
    struct Block {
        Props scenery;
        Props placed;
    };

    Props made_of(std::uint32_t block, const std::vector<terrain::SceneryProp>& props) const;
    void place(const Props& props, const glm::mat4& eye_to_clip, const glm::dvec3& eye, double gone_at);

    ModelRenderer models_;
    CoverRenderer cover_;
    // By a model's number in the game's table, its number in `models_`.
    std::unordered_map<std::size_t, std::size_t> models_by_number_;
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
    double seconds_ = 0.0;
};

} // namespace odl::render

#pragma once

#include "engine/data/sprite_kind_table.h"
#include "engine/formats/terrain.h"
#include "engine/formats/vec3.h"
#include "engine/model/wind.h"
#include "engine/terrain/rules.h"
#include "engine/terrain/scenery.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace odl::terrain {

// A sprite of the overworld's ground cover as the game makes it (1.5C `005112f0`): a picture
// that stands upright and is turned to where the camera looks.
struct CoverSprite {
    // Its number among the game's kinds of sprite.
    std::uint16_t kind = 0;
    // Its middle, in world units from the overworld's corner: half its height above the ground
    // where the file leaves the height to the game.
    formats::Vec3 position;
    float width = 0;
    float height = 0;
    // What `shade_under` gives where it stands.
    std::uint8_t shade = 0;
    // Every second sprite of a square of the game's shows its picture the other way round.
    bool mirrored = false;

    bool operator==(const CoverSprite&) const = default;
};

struct Cover {
    // The game keeps the sprites by squares of this many world units.
    static constexpr float square = 4096.0F;

    std::vector<CoverSprite> sprites;
    // Sprites the game refuses: of a kind its table does not have, or more than a square holds.
    std::size_t refused = 0;
    // Sprites whose picture cannot be had.
    std::size_t without_picture = 0;
};

// What the ground cover is made by: the game's kinds of sprite, and how many times as high as
// wide the picture of a kind is, a whole number as the game divides the two. Nothing when the
// picture cannot be had.
struct CoverTables {
    std::span<const data::SpriteKind> kinds;
    std::function<std::optional<std::uint32_t>(std::size_t kind)> tall;
};

// The sprites among the objects of block `block`, whose grid is `grid`.
Cover cover_of(std::span<const formats::TerrainObject> objects, std::size_t block, const formats::TerrainGrid& grid,
               const CoverTables& tables, const ShadeAt& shade_at, const Rules& rules);

// How far through the wind's sway a sprite at a place is ahead of the wind, in 1/1024 of a turn
// (1.5C `0052ac20`).
float cover_lead(const formats::Vec3& position);

// How far from the eye the game draws a sprite in a view that reaches `view_distance`: whole up
// to where it starts to fade, and not from where it is gone (1.5C `0052a900`).
struct CoverReach {
    float fades_from = 0;
    float gone_at = 0;
};
CoverReach cover_reach(float view_distance);

// What a sprite that far from the eye keeps of the alpha of its picture, of 255.
std::uint8_t cover_opacity(const CoverReach& reach, float distance);

// The wind in the ground cover (1.5C `0052afa0`, Steam `0054fcd0`): its gust takes a step of
// (r + 128) / 2 a second, r being any whole number from 0 to 127.
inline constexpr model::WindPace cover_wind{(63.5 + 128.0) / 2.0, 1.25, 0.35};

struct CoverSway {
    // How far the top of a sprite goes to either side of the view when its kind sways fully,
    // in world units. It goes half as far again into the view and out of it.
    float reach = 0;
    // How far through its sway the wind is, in 1/1024 of a turn.
    float phase = 0;

    bool operator==(const CoverSway&) const = default;
};

CoverSway cover_sway_at(const Rules& rules, double seconds);

} // namespace odl::terrain

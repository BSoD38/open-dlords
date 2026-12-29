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

// A sprite of the overworld's ground cover as the game makes it (1.5C `005112f0`): a
// cylindrical billboard aligned to the camera's view direction.
struct CoverSprite {
    // The index of the sprite kind.
    std::uint16_t kind = 0;
    // Its centre, in world units from the overworld's corner: half its height above the ground
    // where the file leaves the height to the game.
    formats::Vec3 position;
    float width = 0;
    float height = 0;
    // The value of `shade_under` at its position.
    std::uint8_t shade = 0;
    // The game mirrors the texture horizontally on every second sprite in one of its cells.
    bool mirrored = false;

    bool operator==(const CoverSprite&) const = default;
};

struct Cover {
    // The game keeps the sprites in grid cells of this many world units.
    static constexpr float cell_size = 4096.0F;

    std::vector<CoverSprite> sprites;
    // Sprites that the game refuses: their kind is not in its table, or their cell is full.
    std::size_t refused = 0;
    // Sprites whose texture cannot be loaded.
    std::size_t without_texture = 0;
};

// What the ground cover is created from: the game's sprite kinds, and the height-to-width ratio of
// the image of a kind, as the integer division that the game does. Empty when the image cannot be
// loaded.
struct CoverTables {
    std::span<const data::SpriteKind> kinds;
    std::function<std::optional<std::uint32_t>(std::size_t kind)> height_per_width;
};

// The sprites among the objects of block `block`, whose grid is `grid`.
Cover cover_of(std::span<const formats::TerrainObject> objects, std::size_t block, const formats::TerrainGrid& grid,
               const CoverTables& tables, const ShadeAt& shade_at, const Rules& rules);

// How far the sway of a sprite at a position leads the wind's phase, in 1/1024 of a turn (1.5C
// `0052ac20`).
float cover_phase_lead(const formats::Vec3& position);

// How far from the camera the game draws a sprite at a view distance of `view_distance`: at
// full opacity up to `fade_start`, and not at all from `fade_end` (1.5C `0052a900`).
struct CoverDrawDistance {
    float fade_start = 0;
    float fade_end = 0;
};
CoverDrawDistance cover_draw_distance(float view_distance);

// How much of its texture's alpha a sprite at `distance` from the camera keeps, out of 255.
std::uint8_t cover_opacity(const CoverDrawDistance& draw_distance, float distance);

// The wind in the ground cover (1.5C `0052afa0`, Steam `0054fcd0`): its gust advances by (r + 128)
// / 2 a second, where r is an integer from 0 to 127.
inline constexpr model::WindPace cover_wind{(63.5 + 128.0) / 2.0, 1.25, 0.35};

struct CoverSway {
    // The amplitude of the sway of a sprite's top across the view when its kind sways fully, in
    // world units. Along the view direction it is half as much again.
    float amplitude = 0;
    // The phase of the wind's sway, in 1/1024 of a turn.
    float phase = 0;

    bool operator==(const CoverSway&) const = default;
};

CoverSway cover_sway_at(const Rules& rules, double seconds);

} // namespace odl::terrain

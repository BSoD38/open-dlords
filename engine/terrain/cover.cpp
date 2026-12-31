#include "engine/terrain/cover.h"

#include "engine/terrain/ground.h"

#include <cmath>
#include <unordered_map>

namespace odl::terrain {

using formats::Terrain;

Cover cover_of(std::span<const formats::TerrainObject> objects, std::size_t block, const formats::TerrainGrid& grid,
               const CoverTables& tables, const ShadeAt& shade_at, const Rules& rules) {
    const float corner_x = static_cast<float>(block % Terrain::blocks_per_side) * Terrain::block_size;
    const float corner_z = static_cast<float>(block / Terrain::blocks_per_side) * Terrain::block_size;
    constexpr std::int64_t squares_a_side = 1 << 20;
    Cover cover;
    std::unordered_map<std::int64_t, std::size_t> held_by_square;
    for (const auto& object : objects) {
        if (object.kind != formats::TerrainObject::Kind::Sprite) {
            continue;
        }
        if (object.number < 0 || static_cast<std::size_t>(object.number) >= tables.kinds.size()) {
            ++cover.refused;
            continue;
        }
        const auto kind = static_cast<std::uint16_t>(object.number);
        const auto height_per_width = tables.height_per_width(kind);
        if (!height_per_width) {
            ++cover.without_texture;
            continue;
        }
        const auto square_x = static_cast<std::int64_t>(std::floor(object.position.x / Cover::cell_size));
        const auto square_z = static_cast<std::int64_t>(std::floor(object.position.z / Cover::cell_size));
        std::size_t& held = held_by_square[square_z * squares_a_side + square_x];
        if (held >= rules.cover_per_cell) {
            ++cover.refused;
            continue;
        }

        CoverSprite sprite;
        sprite.kind = kind;
        sprite.width = object.scale * tables.kinds[kind].size;
        sprite.height = static_cast<float>(*height_per_width) * sprite.width;
        sprite.position = object.position;
        if (sprite.position.y == 0.0F) {
            sprite.position.y = height_at(grid, sprite.position.x - corner_x, sprite.position.z - corner_z) +
                                sprite.height * 0.5F;
        }
        sprite.shade = shade_under(shade_at, sprite.position.x, sprite.position.z);
        sprite.mirrored = held % 2 != 0;
        ++held;
        cover.sprites.push_back(sprite);
    }
    return cover;
}

float cover_phase_lead(const formats::Vec3& position) {
    constexpr float units_a_step = 12.0F;
    constexpr std::int64_t turn = 1024;
    return static_cast<float>(static_cast<std::int64_t>((position.z + position.x) / units_a_step) % turn);
}

CoverDrawDistance cover_draw_distance(float view_distance) {
    constexpr float fade_start = 0.66F;
    constexpr float fade_end = 0.85F;
    return {view_distance * fade_start, view_distance * fade_end};
}

std::uint8_t cover_opacity(const CoverDrawDistance& draw_distance, float distance) {
    constexpr float max_channel = 255.0F;
    if (!(distance > draw_distance.fade_start)) {
        return 255;
    }
    if (!(distance < draw_distance.fade_end)) {
        return 0;
    }
    const float gone = std::trunc((distance - draw_distance.fade_start) * max_channel /
                                  (draw_distance.fade_end - draw_distance.fade_start));
    return static_cast<std::uint8_t>(max_channel - gone);
}

CoverSway cover_sway_at(const Rules& rules, double seconds) {
    constexpr float more_in_a_gust = 0.125F;
    const auto wind = model::wind_at(cover_wind, seconds);
    return {rules.cover_sway * (1.0F + more_in_a_gust * wind.gust), wind.phase};
}

} // namespace odl::terrain

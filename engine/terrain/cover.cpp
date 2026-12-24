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
        const auto tall = tables.tall(kind);
        if (!tall) {
            ++cover.without_picture;
            continue;
        }
        const auto square_x = static_cast<std::int64_t>(std::floor(object.position.x / Cover::square));
        const auto square_z = static_cast<std::int64_t>(std::floor(object.position.z / Cover::square));
        std::size_t& held = held_by_square[square_z * squares_a_side + square_x];
        if (held >= rules.cover_in_a_square) {
            ++cover.refused;
            continue;
        }

        CoverSprite sprite;
        sprite.kind = kind;
        sprite.width = object.scale * tables.kinds[kind].size;
        sprite.height = static_cast<float>(*tall) * sprite.width;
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

float cover_lead(const formats::Vec3& position) {
    constexpr float units_a_step = 12.0F;
    constexpr std::int64_t turn = 1024;
    return static_cast<float>(static_cast<std::int64_t>((position.z + position.x) / units_a_step) % turn);
}

CoverReach cover_reach(float view_distance) {
    constexpr float fades_from = 0.66F;
    constexpr float gone_at = 0.85F;
    return {view_distance * fades_from, view_distance * gone_at};
}

std::uint8_t cover_opacity(const CoverReach& reach, float distance) {
    constexpr float whole = 255.0F;
    if (!(distance > reach.fades_from)) {
        return 255;
    }
    if (!(distance < reach.gone_at)) {
        return 0;
    }
    const float gone = std::trunc((distance - reach.fades_from) * whole / (reach.gone_at - reach.fades_from));
    return static_cast<std::uint8_t>(whole - gone);
}

CoverSway cover_sway_at(const Rules& rules, double seconds) {
    constexpr float more_in_a_gust = 0.125F;
    const auto wind = model::wind_at(cover_wind, seconds);
    return {rules.cover_sway * (1.0F + more_in_a_gust * wind.gust), wind.phase};
}

} // namespace odl::terrain

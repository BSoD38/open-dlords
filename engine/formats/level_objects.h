#pragma once

#include "engine/formats/vec3.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::formats {

// .bol: the props, monsters and items placed in one level.
struct LevelObjects {
    static constexpr float angle_units_per_turn = 1024.0F;

    // The game skips objects of any other kind.
    enum class Kind : char {
        Prop = 'P',    // number is a D6PROP.DAT record
        Monster = 'M', // number is a D6MONS.DAT record
        Item = 'I',    // number is an item
    };

    struct Object {
        Kind kind = Kind::Prop;
        std::uint16_t number = 0;
        Vec3 position; // in world units from the level's origin
        Vec3 angles;
        std::array<std::uint8_t, 4> options{};
    };

    // The game numbers a level's objects from 1 in file order.
    std::vector<Object> objects;

    static LevelObjects parse(std::span<const std::byte> data);
};

} // namespace odl::formats

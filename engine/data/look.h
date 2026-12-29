#pragma once

#include <cstddef>
#include <cstdint>

namespace odl::data {

// The appearance that the player picks when creating a party member (1.5C `004da510`). The game offers every body type
// three skins and four hair colours. Men of two races have seven hair styles, all others three.
struct Look {
    static constexpr std::size_t skins = 3;
    static constexpr std::size_t hair_styles = 7;
    static constexpr std::size_t hair_colours = 4;
    static constexpr std::size_t count = skins * hair_styles * hair_colours;

    std::uint8_t skin = 0;
    std::uint8_t hair_style = 0;
    std::uint8_t hair_colour = 0;

    bool valid() const { return skin < skins && hair_style < hair_styles && hair_colour < hair_colours; }
    // Index of this look among all looks.
    std::size_t number() const { return (skin * hair_styles + hair_style) * hair_colours + hair_colour; }
    static Look numbered(std::size_t number) {
        return {static_cast<std::uint8_t>(number / (hair_styles * hair_colours)),
                static_cast<std::uint8_t>(number / hair_colours % hair_styles),
                static_cast<std::uint8_t>(number % hair_colours)};
    }

    bool operator==(const Look&) const = default;
};

} // namespace odl::data

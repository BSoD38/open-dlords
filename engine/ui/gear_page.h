#pragma once

#include "engine/ui/pack_icon.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace odl::ui {

// What the player wears, at the left edge of the screen beside the pack of the Collector's Edition (1.5C `004e1950`,
// `004e32a0`): docs/systems/ui/pages-collectors.md#the-worn-gear.
struct GearPage {
    static constexpr std::size_t place_count = 16;
    // From the folder of the game. The pixels of pure green show nothing.
    static constexpr const char* page_file = "interface/equippage2D_01.bmp";
    // The slots of the bitmap fonts.
    static constexpr std::size_t label_font_slot = 5;
    static constexpr std::size_t value_font_slot = 13;
    static constexpr std::size_t number_font_slot = 10;
    // The numbers of the words in D6STRING.DAT, that of the penalty with a place for the number.
    enum Word : std::uint8_t { Armour, Parry, Influence, Strike, Damage, Speed, word_count };
    static constexpr std::uint32_t first_word_string = 5114;
    static constexpr std::uint32_t penalty_string = 5049;
    // Where the image of the player is, in pixels of the layout. It shows through the hole of the page.
    static constexpr Rect figure_area{104.0F, 173.0F, 113.0F, 266.0F};

    struct State {
        // By the number of the place.
        std::array<std::optional<PackIcon>, place_count> gear{};
        // By `Word`.
        std::array<int, word_count> numbers{};
        int penalty = 0;
    };

    Texture page;
    Texture white;
    Font label_font;
    Font value_font;
    Font number_font;
    // In UTF-8.
    std::array<std::string, word_count> words;
    std::string penalty_words;
    // The player. Without a size until its image is taken.
    Texture figure;

    // The place whose item answers the pointer at `x`, `y`, in pixels of a screen of `screen_width` by
    // `screen_height`.
    std::optional<std::size_t> under(const State& state, float x, float y, float screen_width,
                                     float screen_height) const;
    void add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const;
    // The top of an item at this place, in pixels of the layout.
    static float top_of(std::size_t place);
};

} // namespace odl::ui

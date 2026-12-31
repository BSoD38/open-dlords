#pragma once

#include "engine/ui/collectors_canvas.h"
#include "engine/ui/sprite.h"

#include <cstdint>
#include <optional>

namespace odl::ui {

// The slider of the Collector's Edition that says how many are meant (1.5C `004dd550`, `004e47b0`): that of the
// quantity box and of the mixture, which have it at the same place across.
struct AmountSlider {
    // From the folder of the game.
    static constexpr const char* left_file = "interface/HSliderLEFT.bmp";
    static constexpr const char* right_file = "interface/HSliderRIGHT.bmp";
    static constexpr const char* skull_file = "interface/HSliderSkull.bmp";

    struct Art {
        Texture left;
        Texture right;
        Texture skull;
    };
    enum class Part : std::uint8_t { Left, Skull, Right };

    int amount = 1;
    // How far the skull is from the left end of its track.
    int skull = 0;
    // The seconds that each arrow stays lit after a press.
    float left_lit = 0;
    float right_lit = 0;

    // One less or one more, up to `most`, with the arrow lit.
    void step(Part arrow, int most);
    // The skull goes to the pointer, `x` pixels of the layout from the left edge of the screen.
    void drag(float x, int most);
    void advance(float seconds);

    // `y` is the top of the arrows, in pixels of the layout.
    void add(const CollectorsCanvas& canvas, const Art& art, float y) const;
    std::optional<Part> at(const Art& art, float y, float pointer_x, float pointer_y) const;
};

} // namespace odl::ui

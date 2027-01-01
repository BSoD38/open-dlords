#pragma once

#include "engine/ui/item_frame.h"
#include "engine/ui/sprite.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace odl::ui {

// The choice of a heraldry of the Collector's Edition, a small page in place of that of the conversation (1.5C
// `004e8380`): docs/systems/ui/new-character.md#the-choice-of-a-heraldry-in-play.
struct HeraldryPage {
    struct State {
        // The numbers of the heraldries to choose from, in increasing order.
        std::span<const std::uint8_t> offered;
    };

    // Both are by heraldry number. The first line about each is its name, in UTF-8.
    std::vector<Region> icons;
    std::vector<std::vector<std::string>> about;

    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels, and the text of the heraldry `lit`.
    void add(std::vector<Sprite>& sprites, const State& state, std::optional<std::uint8_t> lit, const ItemFrame& frame,
             float screen_width, float screen_height) const;

    // The heraldry that a press at `x`, `y` takes, in pixels of that screen.
    std::optional<std::uint8_t> pressed(const State& state, float x, float y, float screen_width,
                                        float screen_height) const;
};

} // namespace odl::ui

#pragma once

#include "engine/ui/message_box.h"
#include "engine/ui/sprite.h"
#include "engine/ui/text.h"
#include "engine/ui/typed_name.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace odl::ui {

// The box of the Collector's Edition where the player types the name of a saved game (1.5C `004db680`):
// docs/systems/ui/menus.md#the-naming-box-of-the-collectors-edition.
struct NameBox {
    using State = TypedName;
    using Key = TypedName::Key;
    using Answer = TypedName::Answer;

    static constexpr const char* box_file = MessageBox::box_file;
    // The slot of the bitmap font.
    static constexpr std::size_t font_slot = 13;
    // The number of the title in D6STRING.DAT.
    static constexpr std::uint32_t title_string = 3009;
    static constexpr std::size_t max_characters = 28;
    // Of the name, in pixels of the layout.
    static constexpr float max_width = 140.0F;

    Texture box;
    Font font;
    // In UTF-8.
    std::string title;

    // Adds each character of `text`, in UTF-8, that the font has and that there is room for.
    void type(State& state, std::string_view text) const { state.type(font, text, max_characters, max_width); }
    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels.
    void add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const;
};

} // namespace odl::ui

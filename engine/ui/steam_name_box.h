#pragma once

#include "engine/ui/item_frame.h"
#include "engine/ui/sprite.h"
#include "engine/ui/steam_message_box.h"
#include "engine/ui/text.h"
#include "engine/ui/typed_name.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace odl::ui {

// The box of the Steam version where the player types the tag of the next saved game (steam `004f4700`):
// docs/systems/ui/menus.md#the-naming-box-of-steam.
struct SteamNameBox {
    using State = TypedName;
    using Key = TypedName::Key;
    using Answer = TypedName::Answer;

    static constexpr const char* texture_file = SteamMessageBox::texture_file;
    static constexpr const char* frame_file = SteamItemFrame::texture_file;
    // The numbers of the atlas fonts.
    static constexpr std::size_t title_font_number = 33;
    static constexpr std::size_t name_font_number = 35;
    static constexpr std::size_t max_characters = 18;
    // Of the name, in pixels of the layout.
    static constexpr float max_width = 240.0F;

    Texture texture;
    // The frame around the name.
    Texture frame;
    // One opaque white texel, for the black behind the name.
    Texture white;
    Font title_font;
    Font name_font;
    // In UTF-8. The game has it in its program.
    std::string title;

    // Adds each character of `text`, in UTF-8, that the font has and that there is room for.
    void type(State& state, std::string_view text) const { state.type(name_font, text, max_characters, max_width); }
    // Whether `name` can be a tag: it has nothing but the letters a to z, digits and spaces. The box lets the player
    // type others, and with one of them the tag stays as it was.
    static bool takes(std::string_view name);
    // Adds its sprites for a screen of `screen_width` by `screen_height` pixels.
    void add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const;
};

} // namespace odl::ui

#include "engine/ui/steam_message_box.h"

#include "engine/ui/steam_canvas.h"

#include <string_view>

namespace odl::ui {

namespace {

// The pieces in texels of the texture, and the places in pixels of Steam's layout.
constexpr Rect box{0.0F, 0.0F, 572.0F, 242.0F};
constexpr Rect button{17.0F, 259.0F, 144.0F, 52.0F};
constexpr Rect lit_button{17.0F, 324.0F, 144.0F, 52.0F};
constexpr float box_x = 354.0F;
constexpr float box_y = 651.0F;
constexpr float text_line = 726.0F;
constexpr Rect left_place{419.0F, 787.0F, button.width, button.height};
constexpr Rect right_place{717.0F, 787.0F, button.width, button.height};
constexpr float word_line = 811.0F;

} // namespace

void SteamMessageBox::add(std::vector<Sprite>& sprites, const Message& message, std::optional<Answer> lit,
                          float screen_width, float screen_height) const {
    const SteamCanvas canvas(sprites, {screen_width, screen_height});
    canvas.put(texture.number, box, box_x, box_y);

    canvas.write_centred(text_font, message.text, SteamLayout::width / 2.0F, text_line);

    const auto put_button = [&](Answer answer, std::string_view word, const Rect& place) {
        const bool is_lit = lit == answer;
        const auto& source = is_lit ? lit_button : button;
        canvas.put(texture.number, source, place.x, place.y);
        canvas.write_centred(is_lit ? lit_word_font : word_font, word, place.x + place.width / 2.0F, word_line);
    };
    if (message.asks) {
        put_button(Answer::No, no_word, right_place);
        put_button(Answer::Yes, yes_word, left_place);
    } else {
        put_button(Answer::Yes, ok_word, right_place);
    }
}

std::optional<SteamMessageBox::Answer> SteamMessageBox::pressed(const Message& message, float x, float y,
                                                                float screen_width, float screen_height) {
    const SteamLayout layout(screen_width, screen_height);
    const float across = (x - layout.margin) / layout.across;
    const float down = y / layout.down;
    if (contains(right_place, across, down)) {
        return message.asks ? Answer::No : Answer::Yes;
    }
    if (message.asks && contains(left_place, across, down)) {
        return Answer::Yes;
    }
    return std::nullopt;
}

} // namespace odl::ui

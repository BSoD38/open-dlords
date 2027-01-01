#include "engine/ui/message_box.h"

#include "engine/ui/collectors_canvas.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <string_view>

namespace odl::ui {

namespace {

constexpr std::size_t max_lines = 3;
using Lines = std::array<std::string_view, max_lines>;
using LineTops = std::array<float, max_lines>;

constexpr float box_y = 395.0F;
// How far the left edge of the box is from the middle of the screen.
constexpr float box_reach = 166.0F;
constexpr float left_button_x = 37.0F;
constexpr float right_button_x = 262.0F;
constexpr float button_y = box_y + 56.0F;
constexpr LineTops question_tops{18.0F, 37.0F};
constexpr LineTops message_tops{22.0F, 32.0F};
constexpr LineTops long_message_tops{14.0F, 24.0F, 44.0F};

float middle_of(const CollectorsLayout& layout) { return std::trunc(layout.width / 2.0F); }

// Gives words a capital. As in the game (1.5C `0048a690`), a word after two characters that are no letters keeps its
// small one. Characters past ASCII are inside a word here: the game starts a new word after each.
std::string with_word_capitals(std::string text) {
    bool starts_a_word = true;
    for (char& letter : text) {
        const bool is_small = letter >= 'a' && letter <= 'z';
        const bool is_inside = is_small || (letter >= 'A' && letter <= 'Z') || letter == '\'' ||
                               static_cast<unsigned char>(letter) >= 0x80;
        if (starts_a_word && is_small) {
            letter = static_cast<char>(letter - 'a' + 'A');
        }
        starts_a_word = !starts_a_word && !is_inside;
    }
    return text;
}

// A `~` past the last line that there is room for stays in that line.
Lines lines_of(std::string_view text, std::size_t most) {
    Lines lines{text};
    for (std::size_t i = 1; i < most; ++i) {
        if (const auto end = lines[i - 1].find('~'); end != std::string_view::npos) {
            lines[i] = lines[i - 1].substr(end + 1);
            lines[i - 1] = lines[i - 1].substr(0, end);
        }
    }
    return lines;
}

} // namespace

std::optional<MessageBox::Answer> MessageBox::pressed(const Message& message, float x, float y, float screen_width,
                                                      float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const float box_x = middle_of(layout) - box_reach;
    const auto is_on = [&](float button_x) {
        return contains({box_x + button_x, button_y, yes.width, yes.height}, x / layout.scale, y / layout.scale);
    };
    if (is_on(left_button_x)) {
        return Answer::Yes;
    }
    if (is_on(right_button_x)) {
        return message.asks ? Answer::No : Answer::Yes;
    }
    return std::nullopt;
}

void MessageBox::add(std::vector<Sprite>& sprites, const Message& message, float screen_width,
                     float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float middle = middle_of(layout);
    const float box_x = middle - box_reach;
    canvas.put(box, box_x, box_y);
    canvas.put(message.asks ? yes : ok, box_x + left_button_x, button_y);
    canvas.put(message.asks ? no : ok, box_x + right_button_x, button_y);

    const auto text = with_word_capitals(message.text);
    const auto lines = lines_of(text, message.asks ? 2 : max_lines);
    const auto& tops = message.asks ? question_tops : lines[2].empty() ? message_tops : long_message_tops;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        canvas.write_centred(text_font, lines[i], middle, box_y + tops[i]);
    }
}

} // namespace odl::ui

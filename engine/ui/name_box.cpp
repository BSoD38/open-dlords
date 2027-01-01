#include "engine/ui/name_box.h"

#include "engine/formats/text.h"
#include "engine/ui/collectors_canvas.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace odl::ui {

namespace {

constexpr float box_y = 223.0F;
// How far the left edge of the box is from the middle of the screen.
constexpr float box_reach = 166.0F;
constexpr float title_y = box_y + 19.0F;
constexpr float name_y = box_y + 101.0F;
// The glyph of this character code is the cursor.
constexpr std::string_view cursor = "\x03";

bool starts_a_character(char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }

// The fallback font has every letter that the fonts of the game have.
bool has_glyph(const Font& font, char32_t character) {
    return character >= U' ' &&
           (font.fallback.empty() ? character < font.glyphs.size() : font.fallback.contains(character));
}

} // namespace

void NameBox::State::advance(float seconds) {
    if (seconds < seconds_to_turn) {
        seconds_to_turn -= seconds;
    } else {
        seconds_to_turn = cursor_seconds;
        shows_cursor = !shows_cursor;
    }
}

std::optional<NameBox::Answer> NameBox::State::press(Key key) {
    switch (key) {
    case Key::Backspace:
        for (bool was_whole = false; !name.empty() && !was_whole; name.pop_back()) {
            was_whole = starts_a_character(name.back());
        }
        return std::nullopt;
    case Key::Clear: name.clear(); return std::nullopt;
    case Key::Enter: return Answer::Done;
    case Key::Escape: return Answer::GivenUp;
    }
    return std::nullopt;
}

void NameBox::type(State& state, std::string_view text) const {
    while (!text.empty()) {
        const char32_t character = formats::take_code_point(text);
        auto longer = state.name;
        formats::append_utf8(longer, character);
        const auto count = static_cast<std::size_t>(std::ranges::count_if(longer, starts_a_character));
        if (has_glyph(font, character) && count <= max_characters && width_of(font, longer) <= max_width) {
            state.name = std::move(longer);
        }
    }
}

void NameBox::add(std::vector<Sprite>& sprites, const State& state, float screen_width, float screen_height) const {
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    const float middle = std::trunc(layout.width / 2.0F);
    canvas.put(box, middle - box_reach, box_y);
    canvas.write_centred(font, title, middle, title_y);
    canvas.write_centred(font, state.name, middle, name_y);
    if (state.shows_cursor) {
        const float width = width_of(font, state.name);
        canvas.write(font, cursor, middle - std::trunc(width / 2.0F) + width + 1.0F, name_y);
    }
}

} // namespace odl::ui

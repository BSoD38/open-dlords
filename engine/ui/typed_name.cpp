#include "engine/ui/typed_name.h"

#include "engine/formats/text.h"

#include <algorithm>
#include <utility>

namespace odl::ui {

namespace {

bool starts_a_character(char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }

// The fallback font has every letter that the fonts of the game have.
bool has_glyph(const Font& font, char32_t character) {
    return character >= U' ' &&
           (font.fallback.empty() ? character < font.glyphs.size() : font.fallback.contains(character));
}

} // namespace

void TypedName::advance(float seconds) {
    if (seconds < seconds_to_turn) {
        seconds_to_turn -= seconds;
    } else {
        seconds_to_turn = cursor_seconds;
        shows_cursor = !shows_cursor;
    }
}

std::optional<TypedName::Answer> TypedName::press(Key key) {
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

void TypedName::type(const Font& font, std::string_view text, std::size_t max_characters, float max_width) {
    while (!text.empty()) {
        const char32_t character = formats::take_code_point(text);
        auto longer = name;
        formats::append_utf8(longer, character);
        const auto count = static_cast<std::size_t>(std::ranges::count_if(longer, starts_a_character));
        if (has_glyph(font, character) && count <= max_characters && width_of(font, longer) <= max_width) {
            name = std::move(longer);
        }
    }
}

} // namespace odl::ui

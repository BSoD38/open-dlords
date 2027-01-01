#pragma once

#include <algorithm>
#include <charconv>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace odl::formats {

// Only the letters A to Z have a case, as in the C library of the game.
constexpr char lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

inline std::string lower(std::string_view text) {
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(), [](char c) { return lower(c); });
    return result;
}

constexpr bool same_ignoring_case(std::string_view a, std::string_view b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](char x, char y) { return lower(x) == lower(y); });
}

constexpr bool starts_with_ignoring_case(std::string_view text, std::string_view start) {
    return same_ignoring_case(text.substr(0, start.size()), start);
}

// Adds the UTF-8 of `point` to `text`.
inline void append_utf8(std::string& text, char32_t point) {
    const auto following = [&](int shift) { text += static_cast<char>(0x80 | ((point >> shift) & 0x3F)); };
    if (point < 0x80) {
        text += static_cast<char>(point);
    } else if (point < 0x800) {
        text += static_cast<char>(0xC0 | (point >> 6));
        following(0);
    } else if (point < 0x10000) {
        text += static_cast<char>(0xE0 | (point >> 12));
        following(6);
        following(0);
    } else {
        text += static_cast<char>(0xF0 | (point >> 18));
        following(12);
        following(6);
        following(0);
    }
}

// Takes the first character off `utf8`, which is not empty, and gives its code point. A byte that starts no
// well-formed character is taken off alone and gives U+FFFD.
constexpr char32_t take_code_point(std::string_view& utf8) {
    const auto lead = static_cast<unsigned char>(utf8.front());
    const std::size_t length = lead < 0x80         ? 1
                               : lead >> 5 == 0x06 ? 2
                               : lead >> 4 == 0x0E ? 3
                               : lead >> 3 == 0x1E ? 4
                                                   : 0;
    char32_t point = length == 1 ? lead : lead & (0x7F >> length);
    bool well_formed = length != 0 && length <= utf8.size();
    for (std::size_t at = 1; well_formed && at < length; ++at) {
        const auto byte = static_cast<unsigned char>(utf8[at]);
        well_formed = byte >> 6 == 0x02;
        point = point << 6 | (byte & 0x3F);
    }
    // The least code point that takes each number of bytes: a lower one in as many bytes is not well-formed.
    constexpr char32_t min_point[] = {0, 0, 0x80, 0x800, 0x10000};
    well_formed = well_formed && point >= min_point[length] && point <= 0x10FFFF && (point < 0xD800 || point > 0xDFFF);
    utf8.remove_prefix(well_formed ? length : 1);
    return well_formed ? point : char32_t{0xFFFD};
}

// The game's texts are in Windows-1252.
inline std::string utf8_of(std::string_view game_text) {
    // The code points of the bytes 0x80 to 0x9F. An undefined byte keeps its own value.
    constexpr char16_t specials[32] = {0x20AC, 0x81,   0x201A, 0x192,  0x201E, 0x2026, 0x2020, 0x2021,
                                       0x2C6,  0x2030, 0x160,  0x2039, 0x152,  0x8D,   0x17D,  0x8F,
                                       0x90,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                       0x2DC,  0x2122, 0x161,  0x203A, 0x153,  0x9D,   0x17E,  0x178};
    std::string utf8;
    for (const char c : game_text) {
        const auto byte = static_cast<unsigned char>(c);
        append_utf8(utf8, byte >= 0x80 && byte < 0xA0 ? specials[byte - 0x80] : char16_t{byte});
    }
    return utf8;
}

// Puts the values at the places %d, %s, %c and %f of the text, in their order. A place can have a width of one digit, as
// in %2d and %02d, and a shorter value gets spaces or zeros before it. The digits behind a point, as in %.1f, are up to
// the value.
inline std::string filled(std::string_view text, std::initializer_list<std::string_view> values) {
    constexpr std::string_view letters = "dscf";
    const auto is_digit = [&](std::size_t at) { return at < text.size() && text[at] >= '0' && text[at] <= '9'; };
    std::string whole;
    const auto* value = values.begin();
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool with_zeros = text.substr(i).starts_with("%0");
        std::size_t letter = i + (with_zeros ? 2 : 1);
        std::size_t width = 0;
        if (is_digit(letter) && text[letter] != '0') {
            width = static_cast<std::size_t>(text[letter++] - '0');
        }
        if (letter < text.size() && text[letter] == '.') {
            letter += is_digit(letter + 1) ? 2 : 1;
        }
        if (text[i] != '%' || letter >= text.size() || letters.find(text[letter]) == std::string_view::npos) {
            whole += text[i];
            continue;
        }
        i = letter;
        const auto filling = value != values.end() ? *value++ : std::string_view();
        whole.append(width - std::min(width, filling.size()), with_zeros ? '0' : ' ');
        whole += filling;
    }
    return whole;
}

// Parses the whole text as a number. Never returns an infinity or a NaN.
template <typename Number>
    requires std::integral<Number> || std::floating_point<Number>
std::optional<Number> number_from(std::string_view text) {
    Number number{};
    if constexpr (std::integral<Number>) {
        const auto* end = text.data() + text.size();
        const auto [stop, error] = std::from_chars(text.data(), end, number);
        return error == std::errc{} && stop == end ? std::optional(number) : std::nullopt;
    } else {
        // libc++ has no std::from_chars for these before its version 20.
        std::istringstream stream{std::string(text)};
        stream.imbue(std::locale::classic());
        stream >> std::noskipws >> number;
        return !stream.fail() && stream.peek() == std::istringstream::traits_type::eof() ? std::optional(number)
                                                                                         : std::nullopt;
    }
}

} // namespace odl::formats

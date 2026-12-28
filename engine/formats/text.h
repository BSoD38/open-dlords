#pragma once

#include <algorithm>
#include <charconv>
#include <concepts>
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

// The game's texts are in Windows-1252.
inline std::string utf8_of(std::string_view game_text) {
    // What the bytes from 0x80 to 0x9F stand for; one that stands for nothing is left as it is.
    constexpr char16_t specials[32] = {0x20AC, 0x81,   0x201A, 0x192,  0x201E, 0x2026, 0x2020, 0x2021,
                                       0x2C6,  0x2030, 0x160,  0x2039, 0x152,  0x8D,   0x17D,  0x8F,
                                       0x90,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                       0x2DC,  0x2122, 0x161,  0x203A, 0x153,  0x9D,   0x17E,  0x178};
    std::string utf8;
    for (const char c : game_text) {
        const auto byte = static_cast<unsigned char>(c);
        const char16_t point = byte >= 0x80 && byte < 0xA0 ? specials[byte - 0x80] : char16_t{byte};
        if (point < 0x80) {
            utf8 += static_cast<char>(point);
        } else if (point < 0x800) {
            utf8 += static_cast<char>(0xC0 | (point >> 6));
            utf8 += static_cast<char>(0x80 | (point & 0x3F));
        } else {
            utf8 += static_cast<char>(0xE0 | (point >> 12));
            utf8 += static_cast<char>(0x80 | ((point >> 6) & 0x3F));
            utf8 += static_cast<char>(0x80 | (point & 0x3F));
        }
    }
    return utf8;
}

// The number that the whole text spells. Never an infinity or a NaN.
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

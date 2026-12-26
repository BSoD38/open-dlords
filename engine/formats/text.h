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

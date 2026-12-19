#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace odl::formats {

// TEXTPAK.000 and QUESTTEXT.PAK, plus their per-language variants.
// Text is in the game's code page, not UTF-8.
struct TextPak {
    struct Entry {
        std::uint32_t id;
        std::string text;
    };

    std::vector<Entry> entries;

    static TextPak parse(std::span<const std::byte> data);
};

} // namespace odl::formats

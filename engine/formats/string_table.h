#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace odl::formats {

// D6STRING.DAT, iname.dat, mname.dat, pname.dat and their per-language variants.
// Text is in the game's code page, not UTF-8.
struct StringTable {
    struct Entry {
        std::uint32_t id;
        std::string text;
    };

    std::vector<Entry> entries;

    static StringTable parse(std::span<const std::byte> data);
    const std::string* find(std::uint32_t id) const;
};

} // namespace odl::formats

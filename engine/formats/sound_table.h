#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace odl::formats {

// MONSOUND.DAT: the sound effects by their numbers, which the other tables, the events and the scripts name.
struct SoundTable {
    struct Entry {
        // In the folder `sounds`. Empty for a number without a sound.
        std::string file;
        // In samples a second. The game plays the file at this rate, whatever the file itself says.
        std::uint32_t rate = 0;
    };

    std::vector<Entry> entries;

    static SoundTable parse(std::span<const std::byte> file);
};

} // namespace odl::formats

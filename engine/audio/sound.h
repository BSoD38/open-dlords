#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace odl::audio {

// A sound in memory, in one channel.
struct Sound {
    std::vector<std::int16_t> samples;
    // In samples a second.
    std::uint32_t rate = 0;
};

// Reads a WAV or an MP3 file and mixes its channels into one. Throws when the file cannot be read.
Sound decode(std::span<const std::byte> file);

} // namespace odl::audio

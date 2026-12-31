#pragma once

#include "byte_builder.h"

#include <cstddef>
#include <cstdint>
#include <vector>

// A WAV file of 16 bits with these samples, the channels in turn.
inline std::vector<std::byte> wav_file(const std::vector<std::int16_t>& samples, std::uint32_t rate,
                                       std::uint16_t channels = 1) {
    const auto size = static_cast<std::uint32_t>(samples.size() * 2);
    ByteBuilder file;
    file.text("RIFF").u32(36 + size).text("WAVEfmt ").u32(16).u16(1).u16(channels).u32(rate);
    file.u32(rate * channels * 2).u16(static_cast<std::uint16_t>(channels * 2)).u16(16).text("data").u32(size);
    for (const auto sample : samples) {
        file.i16(sample);
    }
    return file.bytes;
}

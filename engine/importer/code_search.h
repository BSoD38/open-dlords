#pragma once

#include "engine/importer/pe_image.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace odl::importer {

// Addresses of the zero-terminated `text` where it is a whole string of the image.
std::vector<std::uint32_t> find_text(const PeImage& image, std::string_view text);

// Addresses of the `PUSH value` instructions in a section. A scan of raw bytes can also
// yield addresses that are not instructions.
std::vector<std::uint32_t> pushes_of(const PeImage& image, const PeImage::Section& section, std::uint32_t value);

// Addresses of the `CALL target` instructions in a section. A scan of raw bytes can also
// yield addresses that are not instructions.
std::vector<std::uint32_t> calls_to(const PeImage& image, const PeImage::Section& section, std::uint32_t target);

// Addresses in a section of the four bytes of `value`, as an instruction holds them in a
// 32-bit immediate or displacement.
std::vector<std::uint32_t> mentions_of(const PeImage& image, const PeImage::Section& section, std::uint32_t value);

// Whether an executable section holds the four bytes of `value`.
bool code_mentions(const PeImage& image, std::uint32_t value);

// Targets of CALL instructions that lie at or below `limit`, nearest first. A scan of raw
// bytes also yields spurious targets, so each one still has to be verified.
std::vector<std::uint32_t> call_targets_up_to(const PeImage& image, const PeImage::Section& section,
                                              std::uint32_t limit);

// Targets in a section of every CALL instruction it holds, lowest first. A scan of raw bytes
// also yields spurious targets, so each one still has to be verified.
std::vector<std::uint32_t> call_targets_in(const PeImage& image, const PeImage::Section& section);

} // namespace odl::importer

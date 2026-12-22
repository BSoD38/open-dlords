#pragma once

#include "odl/importer/pe_image.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace odl::importer {

// Addresses of the zero-terminated `text` where it is a whole string of the image.
std::vector<std::uint32_t> find_text(const PeImage& image, std::string_view text);

// Addresses of the `PUSH value` instructions in a section. A scan of raw bytes can also
// yield places that are not instructions.
std::vector<std::uint32_t> pushes_of(const PeImage& image, const PeImage::Section& section, std::uint32_t value);

// Addresses of the `CALL target` instructions in a section. A scan of raw bytes can also
// yield places that are not instructions.
std::vector<std::uint32_t> calls_to(const PeImage& image, const PeImage::Section& section, std::uint32_t target);

// Whether the four bytes of `value` occur in an executable section, as they do where an
// instruction names that address.
bool code_mentions(const PeImage& image, std::uint32_t value);

// Targets of CALL instructions that lie at or below `limit`, nearest first. A scan of raw
// bytes also yields targets that are not real, so each one still has to prove itself.
std::vector<std::uint32_t> call_targets_up_to(const PeImage& image, const PeImage::Section& section,
                                              std::uint32_t limit);

} // namespace odl::importer

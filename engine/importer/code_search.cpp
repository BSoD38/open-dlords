#include "engine/importer/code_search.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>
#include <functional>

namespace odl::importer {

namespace {

constexpr std::size_t maximum_candidates = 256;

std::uint32_t read_u32(std::span<const std::byte> bytes, std::size_t offset) {
    return formats::ByteReader(bytes.subspan(offset, 4)).read<std::uint32_t>();
}

} // namespace

std::vector<std::uint32_t> find_text(const PeImage& image, std::string_view text) {
    std::vector<std::uint32_t> found;
    for (const auto& section : image.sections()) {
        const auto data = image.file_data(section);
        for (std::size_t i = 0; i + text.size() < data.size(); ++i) {
            // A string may directly follow a constant with no zero byte between them, but the compiler
            // aligns strings to four bytes.
            const bool starts_a_string = i == 0 || data[i - 1] == std::byte{0} || (section.address + i) % 4 == 0;
            const bool matches = std::equal(text.begin(), text.end(), data.begin() + static_cast<std::ptrdiff_t>(i),
                                            [](char c, std::byte b) { return static_cast<std::byte>(c) == b; });
            if (starts_a_string && matches && data[i + text.size()] == std::byte{0}) {
                found.push_back(section.address + static_cast<std::uint32_t>(i));
            }
        }
    }
    return found;
}

std::vector<std::uint32_t> calls_to(const PeImage& image, const PeImage::Section& section, std::uint32_t target) {
    const auto code = image.file_data(section);
    std::vector<std::uint32_t> found;
    for (std::size_t i = 0; i + 5 <= code.size(); ++i) {
        const auto address = section.address + static_cast<std::uint32_t>(i);
        if (code[i] == std::byte{0xE8} && address + 5 + read_u32(code, i + 1) == target) {
            found.push_back(address);
        }
    }
    return found;
}

std::vector<std::uint32_t> mentions_of(const PeImage& image, const PeImage::Section& section, std::uint32_t value) {
    const auto code = image.file_data(section);
    std::vector<std::uint32_t> found;
    for (std::size_t i = 0; i + 4 <= code.size(); ++i) {
        if (read_u32(code, i) == value) {
            found.push_back(section.address + static_cast<std::uint32_t>(i));
        }
    }
    return found;
}

bool code_mentions(const PeImage& image, std::uint32_t value) {
    const auto& sections = image.sections();
    return std::any_of(sections.begin(), sections.end(), [&](const PeImage::Section& section) {
        return section.executable && !mentions_of(image, section, value).empty();
    });
}

std::vector<std::uint32_t> call_targets_up_to(const PeImage& image, const PeImage::Section& section,
                                              std::uint32_t limit) {
    const auto code = image.file_data(section);
    std::vector<std::uint32_t> targets;
    for (std::size_t i = 0; i + 5 <= code.size(); ++i) {
        if (code[i] != std::byte{0xE8}) {
            continue;
        }
        const auto target = section.address + static_cast<std::uint32_t>(i) + 5 + read_u32(code, i + 1);
        if (target >= section.address && target <= limit) {
            targets.push_back(target);
        }
    }
    std::sort(targets.begin(), targets.end(), std::greater<>());
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
    targets.resize(std::min(targets.size(), maximum_candidates));
    return targets;
}

std::vector<std::uint32_t> call_targets_in(const PeImage& image, const PeImage::Section& section) {
    const auto code = image.file_data(section);
    std::vector<std::uint32_t> targets;
    for (std::size_t i = 0; i + 5 <= code.size(); ++i) {
        if (code[i] != std::byte{0xE8}) {
            continue;
        }
        const auto target = section.address + static_cast<std::uint32_t>(i) + 5 + read_u32(code, i + 1);
        if (target >= section.address && target - section.address < code.size()) {
            targets.push_back(target);
        }
    }
    std::sort(targets.begin(), targets.end());
    targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
    return targets;
}

std::vector<Mention> routines_mentioning(const PeImage& image, const std::vector<std::uint32_t>& values,
                                         std::uint32_t max_distance) {
    std::vector<Mention> found;
    for (const auto& section : image.sections()) {
        if (!section.executable) {
            continue;
        }
        const auto entries = call_targets_in(image, section);
        for (const auto value : values) {
            for (const auto address : mentions_of(image, section, value)) {
                auto entry = std::upper_bound(entries.begin(), entries.end(), address);
                while (entry != entries.begin() && address - *--entry <= max_distance) {
                    found.push_back({value, address, *entry});
                }
            }
        }
    }
    return found;
}

} // namespace odl::importer

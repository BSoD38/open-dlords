#pragma once

#include "engine/importer/pe_image.h"
#include "engine/importer/x86_decode.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace odl::importer {

// The call graph of an image. Each routine is decoded only once.
class Code {
public:
    static constexpr std::uint32_t max_routine_size = 0x4000;

    explicit Code(const PeImage& image) : image_(image) {}

    const PeImage& image() const { return image_; }

    const X86Flow& flow(std::uint32_t entry);
    // The callers of `target`, each with its number of call sites.
    std::map<std::uint32_t, std::size_t> callers_of(std::uint32_t target);
    std::vector<std::uint32_t> routines_called_by(std::uint32_t entry);
    // The routines that push the address of `text` just before a call.
    std::vector<std::uint32_t> find_text_routines(std::string_view text);
    // 0 for a routine that cannot be read.
    std::uint32_t stack_release_of(std::uint32_t target);

private:
    // The nearest routine that starts at or before `site` and has a call site between `site` and `within`
    // bytes after it.
    std::optional<std::uint32_t> routine_calling_at(const PeImage::Section& section, std::uint32_t site,
                                                    std::uint32_t within);

    const PeImage& image_;
    std::unordered_map<std::uint32_t, X86Flow> flows_;
    StackReleases stack_releases_{image_};
};

} // namespace odl::importer

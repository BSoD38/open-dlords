#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace odl::data {

struct SourceId {
    std::uint64_t size = 0;
    std::uint64_t hash = 0;

    static SourceId of(std::span<const std::byte> file);
    bool operator==(const SourceId&) const = default;
};

} // namespace odl::data

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace odl::formats {

// npccode/CODEFILE.NNN: the source listing of one NPC script, each line tagged
// with the bytecode offset it compiled to.
struct CodeFile {
    struct Line {
        std::uint32_t bytecode_offset;
        std::string text;
    };

    std::vector<Line> lines;

    static CodeFile parse(std::span<const std::byte> data);
};

} // namespace odl::formats

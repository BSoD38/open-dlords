#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace odl::formats {

// NPCDATA.PAK and its per-language variants: compiled NPC scripts with their text.
// Scripts are numbered from 1, matching npccode/CODEFILE.NNN.
struct NpcPak {
    std::vector<std::vector<std::byte>> slots;

    static NpcPak parse(std::span<const std::byte> data);

    // Highest script number the slot layout has room for; some may be empty.
    std::size_t script_capacity() const;

    std::span<const std::byte> bytecode(std::size_t script) const;
    std::vector<std::string> messages(std::size_t script) const;
    std::vector<std::string> keywords(std::size_t script) const;
    std::vector<std::string> global_keywords() const;
};

} // namespace odl::formats

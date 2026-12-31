#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace odl::importer {

// A 32-bit Windows executable (PE32), addressed by virtual address.
class PeImage {
public:
    struct Section {
        std::string name;
        std::uint32_t address = 0;
        std::uint32_t size = 0;
        bool executable = false;
        std::size_t file_offset = 0;
        // The rest of the section, up to `size`, is zero when loaded.
        std::size_t file_size = 0;
    };

    static PeImage parse(std::vector<std::byte> file);

    const std::vector<Section>& sections() const { return sections_; }
    const Section* section_at(std::uint32_t address) const;
    std::span<const std::byte> file_data(const Section& section) const;
    std::uint8_t byte_at(std::uint32_t address) const;
    // A little-endian number of up to four bytes.
    std::uint32_t number_at(std::uint32_t address, std::uint32_t bytes = 4) const;
    // The bytes from `address` on, zero wherever no section is.
    void copy_to(std::span<std::uint8_t> bytes, std::uint32_t address) const;

private:
    std::vector<std::byte> file_;
    std::vector<Section> sections_;
};

} // namespace odl::importer

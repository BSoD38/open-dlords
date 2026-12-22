#pragma once

#include "byte_builder.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

struct PeSection {
    std::string_view name;
    std::uint32_t rva = 0;
    std::uint32_t virtual_size = 0;
    std::vector<std::byte> data;
    bool executable = false;
};

// A minimal PE32 file.
inline std::vector<std::byte> build_pe(std::uint32_t image_base, const std::vector<PeSection>& sections) {
    constexpr std::size_t fixed_headers_size = 0x138;
    constexpr std::size_t section_header_size = 40;
    constexpr std::size_t alignment = 0x200;
    const auto headers_size =
        (fixed_headers_size + sections.size() * section_header_size + alignment - 1) / alignment * alignment;
    ByteBuilder file;
    file.text("MZ").pad_to(0x3C).u32(0x40);
    file.text("PE").u16(0);
    file.u16(0x14C).u16(static_cast<std::uint16_t>(sections.size())).fill(12, 0).u16(0xE0).u16(0);
    const auto optional_header = file.bytes.size();
    file.u16(0x10B).pad_to(optional_header + 28).u32(image_base).pad_to(optional_header + 0xE0);

    std::size_t data_offset = headers_size;
    for (const auto& section : sections) {
        file.fixed_text(section.name, 8).u32(section.virtual_size).u32(section.rva);
        file.u32(static_cast<std::uint32_t>(section.data.size())).u32(static_cast<std::uint32_t>(data_offset));
        file.fill(12, 0).u32(section.executable ? 0x60000020 : 0xC0000040);
        data_offset += section.data.size();
    }
    file.pad_to(headers_size);
    for (const auto& section : sections) {
        file.bytes.insert(file.bytes.end(), section.data.begin(), section.data.end());
    }
    return file.bytes;
}

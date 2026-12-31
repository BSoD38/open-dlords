#include "engine/importer/pe_image.h"

#include "engine/formats/byte_reader.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace odl::importer {

using formats::ByteReader;
using formats::FormatError;

namespace {

constexpr std::uint16_t machine_i386 = 0x14C;
constexpr std::uint16_t magic_pe32 = 0x10B;
constexpr std::uint32_t section_executable = 0x20000000;

} // namespace

PeImage PeImage::parse(std::vector<std::byte> file) {
    ByteReader reader(file);
    if (reader.read<std::uint16_t>() != 0x5A4D) {
        throw FormatError("executable: not an MZ file");
    }
    reader.seek(0x3C);
    reader.seek(reader.read<std::uint32_t>());
    if (reader.read<std::uint32_t>() != 0x00004550) {
        throw FormatError("executable: no PE header");
    }
    if (reader.read<std::uint16_t>() != machine_i386) {
        throw FormatError("executable: not built for 32-bit x86");
    }
    const auto section_count = reader.read<std::uint16_t>();
    reader.read_bytes(12);
    const auto optional_header_size = reader.read<std::uint16_t>();
    reader.read<std::uint16_t>();

    const auto optional_header = reader.position();
    if (reader.read<std::uint16_t>() != magic_pe32) {
        throw FormatError("executable: not a PE32 image");
    }
    reader.seek(optional_header + 28);
    const auto image_base = reader.read<std::uint32_t>();

    PeImage image;
    reader.seek(optional_header + optional_header_size);
    for (std::uint16_t i = 0; i < section_count; ++i) {
        Section section;
        section.name = formats::c_string(reader.read_bytes(8));
        const auto virtual_size = reader.read<std::uint32_t>();
        const auto virtual_address = reader.read<std::uint32_t>();
        const auto raw_size = reader.read<std::uint32_t>();
        section.file_offset = reader.read<std::uint32_t>();
        reader.read_bytes(12);
        section.executable = (reader.read<std::uint32_t>() & section_executable) != 0;

        section.size = virtual_size != 0 ? virtual_size : raw_size;
        section.file_size = std::min(raw_size, section.size);
        const std::uint64_t address = std::uint64_t{image_base} + virtual_address;
        if (address + section.size > 0x100000000ULL) {
            throw FormatError("executable: section outside the address space");
        }
        section.address = static_cast<std::uint32_t>(address);
        reader.slice(section.file_offset, section.file_size);
        image.sections_.push_back(std::move(section));
    }
    image.file_ = std::move(file);
    return image;
}

const PeImage::Section* PeImage::section_at(std::uint32_t address) const {
    for (const auto& section : sections_) {
        if (address >= section.address && address - section.address < section.size) {
            return &section;
        }
    }
    return nullptr;
}

std::span<const std::byte> PeImage::file_data(const Section& section) const {
    return std::span(file_).subspan(section.file_offset, section.file_size);
}

std::uint8_t PeImage::byte_at(std::uint32_t address) const {
    const auto* section = section_at(address);
    if (section == nullptr) {
        throw FormatError("executable: address outside every section");
    }
    const std::size_t offset = address - section->address;
    return offset < section->file_size ? static_cast<std::uint8_t>(file_[section->file_offset + offset]) : 0;
}

std::uint32_t PeImage::number_at(std::uint32_t address, std::uint32_t bytes) const {
    std::uint32_t value = 0;
    const auto* section = section_at(address);
    if (section != nullptr && std::size_t{address - section->address} + bytes <= section->file_size) {
        const auto* from = file_.data() + section->file_offset + (address - section->address);
        for (std::uint32_t i = 0; i < bytes; ++i) {
            value |= std::to_integer<std::uint32_t>(from[i]) << (8 * i);
        }
        return value;
    }
    for (std::uint32_t i = 0; i < bytes; ++i) {
        value |= std::uint32_t{byte_at(address + i)} << (8 * i);
    }
    return value;
}

void PeImage::copy_to(std::span<std::uint8_t> bytes, std::uint32_t address) const {
    std::ranges::fill(bytes, std::uint8_t{0});
    const std::uint64_t end = std::uint64_t{address} + bytes.size();
    for (const auto& section : sections_) {
        const std::uint64_t first = std::max(address, section.address);
        const std::uint64_t last = std::min(end, std::uint64_t{section.address} + section.file_size);
        if (first < last) {
            std::memcpy(bytes.data() + (first - address), file_.data() + section.file_offset + (first - section.address),
                        last - first);
        }
    }
}

} // namespace odl::importer

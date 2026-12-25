#pragma once

#include "byte_builder.h"

#include "engine/formats/gr2.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

// Builds a Granny file out of sections whose pointer fixups are given by their targets.
struct Gr2Builder {
    using Location = odl::formats::Gr2File::Location;
    using Kind = odl::formats::Gr2Kind;

    static constexpr std::uint32_t objects = 0;
    static constexpr std::uint32_t types = 6;
    static constexpr std::uint32_t texts = 7;

    struct Pointer {
        std::uint32_t from = 0;
        Location to;
    };

    struct Section {
        ByteBuilder data;
        std::vector<Pointer> pointers;
        std::uint32_t compression = 0;
        std::uint32_t alignment = 4;
        std::optional<std::uint32_t> first_16bit; // the section's end when not given
        std::optional<std::uint32_t> first_8bit;
        std::optional<std::vector<std::byte>> stored; // what the file holds for the section in place of its data
        std::optional<std::uint32_t> said_size;
    };

    struct Member {
        Kind kind;
        std::string_view name;
        std::optional<Location> type = std::nullopt;
        std::uint32_t count = 0;
    };

    struct Writer {
        Gr2Builder& file;
        std::uint32_t section;

        Location here() const { return file.end(section); }
        Writer& u8(std::uint8_t value) { return put([&](ByteBuilder& b) { b.u8(value); }); }
        Writer& i16(std::int16_t value) { return put([&](ByteBuilder& b) { b.i16(value); }); }
        Writer& u16(std::uint16_t value) { return put([&](ByteBuilder& b) { b.u16(value); }); }
        Writer& i32(std::int32_t value) { return put([&](ByteBuilder& b) { b.i32(value); }); }
        Writer& u32(std::uint32_t value) { return put([&](ByteBuilder& b) { b.u32(value); }); }
        Writer& f32(float value) { return put([&](ByteBuilder& b) { b.f32(value); }); }
        Writer& floats(std::initializer_list<float> values) {
            for (const float value : values) {
                f32(value);
            }
            return *this;
        }

        Writer& pointer(std::optional<Location> to) {
            if (to) {
                file.sections[section].pointers.push_back({here().offset, *to});
            }
            return u32(0);
        }
        Writer& text(std::string_view value) { return pointer(file.text(value)); }
        Writer& array(std::uint32_t count, std::optional<Location> first) { return u32(count).pointer(first); }
        Writer& variant(std::optional<Location> type, std::optional<Location> to) { return pointer(type).pointer(to); }
        Writer& variant_array(std::optional<Location> type, std::uint32_t count, std::optional<Location> first) {
            return pointer(type).u32(count).pointer(first);
        }
        Writer& transform(const odl::formats::Gr2Transform& value) {
            u32(value.flags);
            for (const float number : value.position) {
                f32(number);
            }
            for (const float number : value.orientation) {
                f32(number);
            }
            for (const float number : value.scale_shear) {
                f32(number);
            }
            return *this;
        }

    private:
        template <typename Put>
        Writer& put(Put put) {
            put(file.sections[section].data);
            return *this;
        }
    };

    std::vector<Section> sections = std::vector<Section>(8);
    std::array<std::uint8_t, 16> magic{0xB8, 0x67, 0xB0, 0xCA, 0xF8, 0x6D, 0xB1, 0x0F,
                                       0x84, 0x72, 0x8C, 0x7E, 0x5E, 0x19, 0x00, 0x1E};
    std::uint32_t revision = 6;
    std::uint32_t tag = 0x80000010;
    Location root_type{types, 0};
    Location root{objects, 0};
    std::optional<std::uint32_t> said_file_size;

    Location end(std::uint32_t section) const {
        return {section, static_cast<std::uint32_t>(sections[section].data.bytes.size())};
    }

    Writer in(std::uint32_t section) { return {*this, section}; }

    Location text(std::string_view value) {
        const Location location = end(texts);
        sections[texts].data.c_string(value);
        return location;
    }

    Location type(std::initializer_list<Member> members) {
        const Location location = end(types);
        auto writer = in(types);
        for (const auto& member : members) {
            writer.u32(static_cast<std::uint32_t>(member.kind)).text(member.name).pointer(member.type).u32(member.count);
            writer.u32(0).u32(0).u32(0).u32(0);
        }
        writer.u32(0).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0);
        return location;
    }

    std::vector<std::byte> build() const {
        constexpr std::size_t header_size = 32 + 56;
        const std::size_t table_end = header_size + sections.size() * 44;

        std::size_t position = table_end;
        ByteBuilder table;
        ByteBuilder body;
        for (const auto& section : sections) {
            const auto& stored = section.stored ? *section.stored : section.data.bytes;
            const auto size = static_cast<std::uint32_t>(section.data.bytes.size());
            const std::size_t pointers_at = position;
            position += section.pointers.size() * 12;
            table.u32(section.compression).u32(static_cast<std::uint32_t>(position));
            table.u32(static_cast<std::uint32_t>(stored.size())).u32(section.said_size.value_or(size));
            table.u32(section.alignment).u32(section.first_16bit.value_or(size)).u32(section.first_8bit.value_or(size));
            table.u32(static_cast<std::uint32_t>(pointers_at)).u32(static_cast<std::uint32_t>(section.pointers.size()));
            table.u32(static_cast<std::uint32_t>(position)).u32(0);
            for (const auto& pointer : section.pointers) {
                body.u32(pointer.from).u32(pointer.to.section).u32(pointer.to.offset);
            }
            body.bytes.insert(body.bytes.end(), stored.begin(), stored.end());
            position += stored.size();
        }

        ByteBuilder file;
        for (const auto byte : magic) {
            file.u8(byte);
        }
        file.u32(static_cast<std::uint32_t>(table_end)).u32(0).u32(0).u32(0);
        file.u32(revision).u32(said_file_size.value_or(static_cast<std::uint32_t>(position)));
        file.u32(checksum_of(table, body)).u32(56).u32(static_cast<std::uint32_t>(sections.size()));
        file.u32(root_type.section).u32(root_type.offset).u32(root.section).u32(root.offset);
        file.u32(tag).u32(0).u32(0).u32(0).u32(0);
        file.append(table).append(body);
        return file.bytes;
    }

private:
    static std::uint32_t checksum_of(const ByteBuilder& table, const ByteBuilder& body) {
        std::uint32_t crc = 0xFFFFFFFF;
        for (const auto* part : {&table, &body}) {
            for (const std::byte byte : part->bytes) {
                crc ^= std::to_integer<std::uint32_t>(byte);
                for (int bit = 0; bit < 8; ++bit) {
                    crc = (crc >> 1) ^ ((crc & 1) != 0 ? 0xEDB88320u : 0);
                }
            }
        }
        return ~crc;
    }
};

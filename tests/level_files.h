#pragma once

#include "byte_builder.h"

#include "engine/formats/level_bsp.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <utility>
#include <vector>

inline constexpr std::size_t lump_count = 15;
inline constexpr std::size_t header_size = 4 + lump_count * 8;

enum Lump { Entities, Planes, Textures, Vertices, Visibility, Nodes, TextureInfos, Faces, EdgeTags, ClipNodes, Leaves, MarkSurfaces, Edges, SurfaceEdges, Models };

struct BspFile {
    std::uint32_t version = odl::formats::LevelBsp::format_version;
    std::array<ByteBuilder, lump_count> lumps;

    std::vector<std::byte> bytes() const {
        ByteBuilder file;
        file.u32(version);
        std::size_t offset = header_size;
        for (const auto& lump : lumps) {
            file.u32(static_cast<std::uint32_t>(offset)).u32(static_cast<std::uint32_t>(lump.bytes.size()));
            offset += lump.bytes.size();
        }
        for (const auto& lump : lumps) {
            file.append(lump);
        }
        return file.bytes;
    }
};

// One quad in the z = 0 plane between a solid leaf and an open one.
inline BspFile quad_level() {
    BspFile file;
    file.lumps[Entities].c_string("{\n\"classname\" \"worldspawn\"\n}\n{\n\"classname\" \"light\"\n\"origin\" \"1 2 3\"\n}\n");
    file.lumps[Planes].f32(0).f32(0).f32(1).f32(0).i32(2);
    for (const auto& [x, y] : {std::pair{0.F, 0.F}, {64.F, 0.F}, {64.F, 64.F}, {0.F, 64.F}}) {
        file.lumps[Vertices].f32(x).f32(y).f32(0);
    }
    file.lumps[Visibility].u8(0x01);
    file.lumps[Nodes].i32(0).i32(-1).i32(-2).i16(0).i16(0).i16(-8).i16(64).i16(64).i16(8).u32(0).u32(1);
    file.lumps[TextureInfos].f32(0.5F).f32(0).f32(0).f32(4).f32(0).f32(-0.5F).f32(0).f32(8).f32(10).f32(20).f32(0).i32(0x8003).u32(0);
    file.lumps[Faces].u32(0).u16(1).u32(0).u32(4).u32(0).fill(4, 0xFF).i32(-1);
    file.lumps[EdgeTags].u16(0).u16(4).u16(0).u16(7);
    file.lumps[ClipNodes].i32(0).i32(odl::formats::LevelBsp::ClipNode::empty).i32(odl::formats::LevelBsp::ClipNode::solid);
    file.lumps[Leaves].i32(-2).i32(-1).fill(12, 0).u32(0).u32(0).fill(4, 0);
    file.lumps[Leaves].i32(-1).i32(0).i16(0).i16(0).i16(0).i16(64).i16(64).i16(8).u32(0).u32(1).u8(3).fill(3, 0xFF);
    file.lumps[MarkSurfaces].u32(0);
    file.lumps[Edges].u32(0).u32(0).u32(0).u32(1).u32(1).u32(2).u32(3).u32(2).u32(3).u32(0);
    file.lumps[SurfaceEdges].i32(1).i32(2).i32(-3).i32(4);
    file.lumps[Models].f32(0).f32(0).f32(-8).f32(64).f32(64).f32(8).f32(1).f32(2).f32(3).i32(0).i32(0).i32(0).i32(0).i32(1).u32(0).u32(1).u32(
        odl::formats::LevelBsp::Model::SlidingDoor);
    return file;
}

inline ByteBuilder texture_record(std::string_view stem, std::string_view extension, std::uint32_t width, std::uint32_t height) {
    ByteBuilder record;
    record.c_string(stem).c_string(extension).text("stale").pad_to(80).u32(width).u32(height);
    return record;
}

inline ByteBuilder object_record(std::string_view name, std::array<std::uint8_t, 4> options) {
    ByteBuilder record;
    record.text(name).f32(1).f32(2).f32(3).f32(0).f32(256).f32(-64).u32(0);
    for (const auto option : options) {
        record.u8(option);
    }
    record.pad_to(64);
    return record;
}

inline ByteBuilder object_file(std::uint32_t count, std::initializer_list<ByteBuilder> records) {
    ByteBuilder file;
    file.u32(count).pad_to(64);
    for (const auto& record : records) {
        file.append(record);
    }
    return file;
}

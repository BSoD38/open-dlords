#include "gr2_builder.h"
#include "gr2_compressor.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/gr2.h"
#include "engine/formats/gr2_scene.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <vector>

using namespace odl::formats;

namespace {

using Location = Gr2File::Location;
using Kind = Gr2Kind;

struct Noise {
    std::uint32_t state;

    std::uint32_t next(std::uint32_t limit) {
        state = state * 1664525u + 1013904223u;
        return (state >> 8) % limit;
    }
};

void append_noise(std::vector<std::byte>& data, std::size_t count, std::uint32_t variety, std::uint32_t seed) {
    Noise noise{seed};
    for (std::size_t i = 0; i < count; ++i) {
        data.push_back(static_cast<std::byte>(noise.next(variety)));
    }
}

void append_again(std::vector<std::byte>& data, std::size_t from, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        data.push_back(data[from + i]);
    }
}

// Long stretches of bytes that hardly repeat, long runs of one byte, a stretch that comes back from far
// away and stretches of few values that repeat at every length.
std::vector<std::byte> varied_data() {
    std::vector<std::byte> data;
    append_noise(data, 24000, 256, 1);
    data.insert(data.end(), 3000, std::byte{0});
    append_noise(data, 6000, 200, 2);
    append_again(data, 27000, 6000);
    append_noise(data, 9000, 2, 3);
    append_noise(data, 9000, 5, 4);
    append_noise(data, 3000, 40, 5);
    return data;
}

using Decompress = std::function<std::vector<std::byte>(std::span<const std::byte>, const gr2::SectionRuns&)>;
using Compress = std::function<std::vector<std::byte>(std::span<const std::byte>, const gr2::SectionRuns&)>;

struct Compression {
    std::uint32_t number;
    Compress compress;
    Decompress decompress;
};

const Compression oodle0{1, gr2_compressor::compress_oodle0, gr2::decompress_oodle0};
const Compression oodle1{2, gr2_compressor::compress_oodle1, gr2::decompress_oodle1};

std::vector<std::byte> file_with_compressed_section(const std::vector<std::byte>& data, const gr2::SectionRuns& runs,
                                                    const Compression& compression) {
    Gr2Builder file;
    file.type({});
    auto& section = file.sections[1];
    section.data.bytes = data;
    section.compression = compression.number;
    section.first_16bit = runs.first_16bit;
    section.first_8bit = runs.first_8bit;
    section.stored = compression.compress(data, runs);
    return file.build();
}

void check_round_trip(const std::vector<std::byte>& data, std::uint32_t first_16bit, std::uint32_t first_8bit,
                      const Compression& compression) {
    const gr2::SectionRuns runs{first_16bit, first_8bit, static_cast<std::uint32_t>(data.size())};
    const auto file = Gr2File::parse(file_with_compressed_section(data, runs, compression));
    CHECK(static_cast<std::uint32_t>(file.sections[1].compression) == compression.number);
    CHECK(file.sections[1].data == data);
}

struct SceneFlaws {
    bool index_beyond_vertices = false;
    bool half_a_triangle = false;
    bool group_beyond_triangles = false;
    bool bone_before_parent = false;
    bool weight_on_unnamed_bone = false;
    bool short_positions = false;
    bool curves_of_a_later_kind = false;
    bool curve_of_an_unknown_form = false;
    bool curve_without_data = false;
};

// A tree: a trunk rigidly bound to one bone and a vine skinned to two.
std::vector<std::byte> scene_file(const SceneFlaws& flaws = {}) {
    constexpr std::uint32_t vertices_section = 1;
    constexpr std::uint32_t indices_section = 2;
    Gr2Builder b;
    const auto objects = [&] { return b.in(Gr2Builder::objects); };

    const Location ints = b.type({{Kind::Int32, "Int32"}});
    const Location shorts = b.type({{Kind::Int16, "Int16"}});
    const Location reals = b.type({{Kind::Real32, "Real32"}});
    const Location bytes = b.type({{Kind::UInt8, "UInt8"}});
    const Location art_tool = b.type({{Kind::String, "FromArtToolName"},
                                      {Kind::Real32, "UnitsPerMeter"},
                                      {Kind::Real32, "Origin", {}, 3},
                                      {Kind::Real32, "RightVector", {}, 3},
                                      {Kind::Real32, "UpVector", {}, 3},
                                      {Kind::Real32, "BackVector", {}, 3}});
    const Location layout = b.type(
        {{Kind::Int32, "BytesPerPixel"}, {Kind::Int32, "ShiftForComponent", {}, 4}, {Kind::Int32, "BitsForComponent", {}, 4}});
    const Location level = b.type({{Kind::Int32, "Stride"}, {Kind::ReferenceToArray, "Pixels", bytes}});
    const Location image = b.type({{Kind::ReferenceToArray, "MIPLevels", level}});
    const Location texture = b.type({{Kind::String, "FromFileName"},
                                     {Kind::Int32, "Width"},
                                     {Kind::Int32, "Height"},
                                     {Kind::Int32, "Encoding"},
                                     {Kind::Int32, "SubFormat"},
                                     {Kind::Inline, "Layout", layout},
                                     {Kind::ReferenceToArray, "Images", image}});
    // A map points to a material, so the material's type is referenced before it is written.
    const Location material{Gr2Builder::types, b.end(Gr2Builder::types).offset + 3 * 32};
    const Location map = b.type({{Kind::String, "Usage"}, {Kind::Reference, "Map", material}});
    REQUIRE(b.type({{Kind::String, "Name"},
                    {Kind::ReferenceToArray, "Maps", map},
                    {Kind::Reference, "Texture", texture},
                    {Kind::VariantReference, "ExtendedData"}}) == material);
    const Location bone = b.type({{Kind::String, "Name"},
                                  {Kind::Int32, "ParentIndex"},
                                  {Kind::Transform, "Transform"},
                                  {Kind::Real32, "InverseWorldTransform", {}, 16}});
    const Location skeleton = b.type({{Kind::String, "Name"}, {Kind::ReferenceToArray, "Bones", bone}});
    const Location vertex_data = b.type({{Kind::ReferenceToVariantArray, "Vertices"}});
    const Location group = b.type({{Kind::Int32, "MaterialIndex"}, {Kind::Int32, "TriFirst"},
                                   {Kind::Int32, "TriCount"}});
    const Location topology = b.type({{Kind::ReferenceToArray, "Groups", group},
                                      {Kind::ReferenceToArray, "Indices", ints},
                                      {Kind::ReferenceToArray, "Indices16", shorts}});
    const Location material_binding = b.type({{Kind::Reference, "Material", material}});
    const Location bone_binding =
        b.type({{Kind::String, "BoneName"}, {Kind::Real32, "OBBMin", {}, 3}, {Kind::Real32, "OBBMax", {}, 3}});
    const Location mesh = b.type({{Kind::String, "Name"},
                                  {Kind::Reference, "PrimaryVertexData", vertex_data},
                                  {Kind::Reference, "PrimaryTopology", topology},
                                  {Kind::ReferenceToArray, "MaterialBindings", material_binding},
                                  {Kind::ReferenceToArray, "BoneBindings", bone_binding}});
    const Location mesh_binding = b.type({{Kind::Reference, "Mesh", mesh}});
    const Location model = b.type({{Kind::String, "Name"},
                                   {Kind::Reference, "Skeleton", skeleton},
                                   {Kind::Transform, "InitialPlacement"},
                                   {Kind::ReferenceToArray, "MeshBindings", mesh_binding}});
    const bool later_curves = flaws.curves_of_a_later_kind || flaws.curve_of_an_unknown_form || flaws.curve_without_data;
    const Location curve = later_curves ? b.type({{Kind::VariantReference, "CurveData"}})
                                        : b.type({{Kind::Int32, "Degree"},
                                                  {Kind::ReferenceToArray, "Knots", reals},
                                                  {Kind::ReferenceToArray, "Controls", reals}});
    const Location curve_header = b.type({{Kind::UInt8, "Format"}, {Kind::UInt8, "Degree"}});
    const Location identity_curve =
        b.type({{Kind::Inline, "CurveDataHeader_DaIdentity", curve_header}, {Kind::Int16, "Dimension"}});
    const Location quaternion_curve = b.type({{Kind::Inline, "CurveDataHeader_D4nK8uC7u", curve_header},
                                              {Kind::UInt16, "ScaleOffsetTableEntries"},
                                              {Kind::Real32, "OneOverKnotScale"},
                                              {Kind::ReferenceToArray, "KnotsControls", bytes}});
    const Location unknown_curve = b.type({{Kind::Inline, "CurveDataHeader_Unknown", curve_header}});
    const Location track = b.type({{Kind::String, "Name"},
                                   {Kind::Inline, "PositionCurve", curve},
                                   {Kind::Inline, "OrientationCurve", curve},
                                   {Kind::Inline, "ScaleShearCurve", curve}});
    const Location track_group = b.type({{Kind::String, "Name"},
                                         {Kind::ReferenceToArray, "TransformTracks", track},
                                         {Kind::Transform, "InitialPlacement"},
                                         {Kind::Int32, "AccumulationFlags"},
                                         {Kind::Real32, "LoopTranslation", {}, 3}});
    const Location animation = b.type({{Kind::String, "Name"},
                                       {Kind::Real32, "Duration"},
                                       {Kind::Real32, "TimeStep"},
                                       {Kind::ArrayOfReferences, "TrackGroups", track_group}});
    const Location rigid_vertex = b.type(
        {{Kind::Real32, "Position", {}, flaws.short_positions ? 2u : 3u},
         {Kind::Real32, "Normal", {}, 3},
         {Kind::Real32, "TextureCoordinates0", {}, 2}});
    const Location bending_vertex = b.type({{Kind::Real32, "Position", {}, 3},
                                            {Kind::NormalUInt8, "BoneWeights", {}, 4},
                                            {Kind::UInt8, "BoneIndices", {}, 4},
                                            {Kind::Real32, "Normal", {}, 3},
                                            {Kind::Real32, "TextureCoordinates0", {}, 2}});
    b.root_type = b.type({{Kind::Reference, "ArtToolInfo", art_tool},
                          {Kind::ArrayOfReferences, "Textures", texture},
                          {Kind::ArrayOfReferences, "Materials", material},
                          {Kind::ArrayOfReferences, "Skeletons", skeleton},
                          {Kind::ArrayOfReferences, "Meshes", mesh},
                          {Kind::ArrayOfReferences, "Models", model},
                          {Kind::ArrayOfReferences, "TrackGroups", track_group},
                          {Kind::ArrayOfReferences, "Animations", animation}});

    const auto list_of = [&](std::initializer_list<Location> places) {
        const Location list = objects().here();
        for (const Location location : places) {
            objects().pointer(location);
        }
        return list;
    };

    const Location the_art_tool = objects().here();
    objects().text("Sculptor").f32(39.5F).floats({0, 0, 0}).floats({1, 0, 0}).floats({0, 0, 1}).floats({0, -1, 0});

    const Location pixels = objects().here();
    for (std::uint8_t i = 0; i < 16; ++i) {
        objects().u8(static_cast<std::uint8_t>(i * 3));
    }
    const Location levels = objects().here();
    objects().i32(8).array(16, pixels);
    const Location images = objects().here();
    objects().array(1, levels);
    const Location bark_texture = objects().here();
    objects().text("bark.tga").i32(2).i32(2).i32(1).i32(0);
    objects().i32(4).i32(0).i32(8).i32(16).i32(24).i32(8).i32(8).i32(8).i32(8).array(1, images);

    const Location bark_map = objects().here();
    objects().text("bark map").array(0, {}).pointer(bark_texture).variant({}, {});
    const Location maps = objects().here();
    objects().text("Diffuse Color").pointer(bark_map);
    const Location bark = objects().here();
    objects().text("bark").array(1, maps).pointer({}).variant({}, {});

    Gr2Transform up_the_trunk;
    up_the_trunk.flags = 1;
    up_the_trunk.position = {0, 0, 40};
    const Location bones = objects().here();
    objects().text("root").i32(-1).transform({}).floats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
    objects().text("trunk").i32(flaws.bone_before_parent ? 2 : 0).transform(up_the_trunk);
    objects().floats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, -40, 1});
    objects().text("LeafBase01").i32(1).transform(up_the_trunk);
    objects().floats({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, -80, 1});
    const Location tree_skeleton = objects().here();
    objects().text("tree").array(3, bones);

    const Location trunk_vertices = b.in(vertices_section).here();
    for (const float x : {-1.0F, 1.0F}) {
        for (const float z : {0.0F, 80.0F}) {
            auto vertex = b.in(vertices_section);
            flaws.short_positions ? vertex.floats({x, 2}) : vertex.floats({x, 2, z});
            vertex.floats({0, 1, 0}).floats({x, z / 80});
        }
    }
    const Location trunk_corners = b.in(indices_section).here();
    for (const std::int32_t corner : {0, 1, 2, 2, 1, flaws.index_beyond_vertices ? 4 : 3}) {
        b.in(indices_section).i32(corner);
    }
    const Location trunk_data = objects().here();
    objects().variant_array(rigid_vertex, 4, trunk_vertices);
    const Location trunk_groups = objects().here();
    objects().i32(0).i32(flaws.group_beyond_triangles ? 1 : 0).i32(2);
    const Location trunk_topology = objects().here();
    objects().array(1, trunk_groups).array(flaws.half_a_triangle ? 5 : 6, trunk_corners).array(0, {});
    const Location bark_binding = objects().here();
    objects().pointer(bark);
    const Location trunk_bones = objects().here();
    objects().text("trunk").floats({-1, -1, -40}).floats({1, 1, 40});
    const Location trunk = objects().here();
    objects().text("trunk").pointer(trunk_data).pointer(trunk_topology).array(1, bark_binding).array(1, trunk_bones);

    constexpr std::uint32_t deformable_vertices_section = 3;
    constexpr std::uint32_t deformable_indices_section = 4;
    const Location vine_vertices = b.in(deformable_vertices_section).here();
    for (std::uint8_t i = 0; i < 3; ++i) {
        auto vertex = b.in(deformable_vertices_section);
        vertex.floats({static_cast<float>(i), 0, 50});
        vertex.u8(static_cast<std::uint8_t>(255 - 100 * i)).u8(static_cast<std::uint8_t>(100 * i)).u8(0).u8(0);
        vertex.u8(0).u8(flaws.weight_on_unnamed_bone ? 2 : 1).u8(0).u8(0);
        vertex.floats({0, 0, 1}).floats({0.5F, 0.25F});
    }
    const Location vine_corners = b.in(deformable_indices_section).here();
    b.in(deformable_indices_section).i16(2).i16(1).i16(0);
    const Location vine_data = objects().here();
    objects().variant_array(bending_vertex, 3, vine_vertices);
    const Location vine_groups = objects().here();
    objects().i32(0).i32(0).i32(1);
    const Location vine_topology = objects().here();
    objects().array(1, vine_groups).array(0, {}).array(3, vine_corners);
    const Location vine_bones = objects().here();
    objects().text("trunk").floats({0, 0, 0}).floats({2, 0, 10});
    objects().text("LeafBase01").floats({0, 0, -30}).floats({2, 0, -30});
    const Location vine = objects().here();
    objects().text("vine").pointer(vine_data).pointer(vine_topology).array(1, bark_binding).array(2, vine_bones);

    Gr2Transform beside_the_path;
    beside_the_path.flags = 3;
    beside_the_path.position = {1, 2, 3};
    beside_the_path.orientation = {0, 0, 0.6F, 0.8F};
    const Location bindings = list_of({trunk, vine});
    const Location tree = objects().here();
    objects().text("tree").pointer(tree_skeleton).transform(beside_the_path).array(2, bindings);

    const Location knots = objects().here();
    objects().floats({0, 1});
    const Location positions = objects().here();
    objects().floats({0, 0, 40, 1, 2, 43});
    const Location one_knot = objects().here();
    objects().floats({0});
    const Location upright = objects().here();
    objects().floats({0, 0, 0, 1});
    const Location no_translation = objects().here();
    objects().u8(2).u8(0).i16(3);
    const Location no_scale = objects().here();
    objects().u8(2).u8(0).i16(9);
    const Location knots_and_quaternions = objects().here();
    for (const int byte : {0, 2, 4, 6, 8, 60, 70, 64, 148, 100, 192, 90, 192, 50, 192, 255, 128, 0, 127, 0}) {
        objects().u8(static_cast<std::uint8_t>(byte));
    }
    const Location turning = objects().here();
    objects().u8(9).u8(2).u16(0x8421).f32(4).array(20, knots_and_quaternions);
    const Location unknown = objects().here();
    objects().u8(200).u8(1).u16(0);
    const Location tracks = objects().here();
    if (later_curves) {
        objects().text("trunk");
        if (flaws.curve_of_an_unknown_form) {
            objects().variant(unknown_curve, unknown);
        } else {
            objects().variant(identity_curve, no_translation);
        }
        if (flaws.curve_without_data) {
            objects().variant(quaternion_curve, {});
        } else {
            objects().variant(quaternion_curve, turning);
        }
        objects().variant(identity_curve, no_scale);
    } else {
        objects().text("trunk").i32(1).array(2, knots).array(6, positions);
        objects().i32(0).array(1, one_knot).array(4, upright).i32(0).array(0, {}).array(0, {});
    }
    const Location sway_tracks = objects().here();
    objects().text("tree").array(1, tracks).transform({}).i32(2).floats({0, 0, 5});
    const Location sway_groups = list_of({sway_tracks});
    const Location sway = objects().here();
    objects().text("sway").f32(1.5F).f32(0.125F).array(1, sway_groups);

    const Location textures = list_of({bark_texture});
    const Location materials = list_of({bark, bark_map});
    const Location skeletons = list_of({tree_skeleton});
    const Location meshes = list_of({trunk, vine});
    const Location models = list_of({tree});
    const Location track_groups = list_of({sway_tracks});
    const Location animations = list_of({sway});
    b.root = objects().here();
    objects().pointer(the_art_tool).array(1, textures).array(2, materials).array(1, skeletons).array(2, meshes);
    objects().array(1, models).array(1, track_groups).array(1, animations);
    return b.build();
}

} // namespace

TEST_CASE("Gr2File") {
    Gr2Builder b;
    b.tag = 0x8000000F;
    b.type({});
    b.in(0).u32(0x11223344).pointer(Location{2, 4}).pointer({}).pointer(Location{7, 0});
    b.in(2).u32(1).u32(2);
    b.in(4).u32(0x01010101);
    b.sections[1].alignment = 32;
    b.text("oak");
    b.root = {0, 8};

    SUBCASE("holds the sections' data and the targets of their pointer fixups") {
        const auto file = Gr2File::parse(b.build());
        REQUIRE(file.sections.size() == 8);
        CHECK(file.tag == 0x8000000F);
        CHECK(file.root_type == Location{6, 0});
        CHECK(file.root == Location{0, 8});
        CHECK(file.sections[0].data.size() == 16);
        CHECK(file.sections[0].compression == Gr2File::Compression::None);
        CHECK(file.sections[1].alignment == 32);
        CHECK(file.sections[1].data.empty());
        CHECK(ByteReader(file.bytes({0, 0}, 4)).read<std::uint32_t>() == 0x11223344);
        CHECK(file.bytes({2, 8}, 0).empty());
        CHECK(file.pointer({0, 4}) == Location{2, 4});
        CHECK(!file.pointer({0, 8}));
        CHECK(!file.pointer({0, 0}));
        CHECK(file.pointer({0, 12}) == Location{7, 0});
        CHECK(file.text({7, 0}) == "oak");
        CHECK(file.text({7, 2}) == "k");
        CHECK(file.text({7, 3}).empty());
    }

    SUBCASE("refuses data outside a section") {
        const auto file = Gr2File::parse(b.build());
        CHECK_THROWS_AS(file.bytes({0, 13}, 4), FormatError);
        CHECK_THROWS_AS(file.bytes({0, 17}, 0), FormatError);
        CHECK_THROWS_AS(file.bytes({8, 0}, 0), FormatError);
        CHECK_THROWS_AS(file.pointer({8, 0}), FormatError);
        CHECK_THROWS_AS(file.text({7, 4}), FormatError);
        CHECK_THROWS_WITH_AS(file.text({4, 0}), "gr2: text that does not end", FormatError);
    }

    SUBCASE("accepts both file magics that the game has") {
        b.magic = {0x29, 0xDE, 0x6C, 0xC0, 0xBA, 0xA4, 0x53, 0x2B, 0x25, 0xF5, 0xB7, 0xA5, 0xF6, 0x66, 0xE2, 0xEE};
        CHECK(Gr2File::parse(b.build()).sections.size() == 8);
    }

    SUBCASE("knows the file's checksum") {
        auto bytes = b.build();
        CHECK(Gr2File::checksum(bytes) == Gr2File::stored_checksum(bytes));
        bytes.back() ^= std::byte{1};
        CHECK(Gr2File::checksum(bytes) != Gr2File::stored_checksum(bytes));
        // The checksum covers the file from the section table on.
        bytes.back() ^= std::byte{1};
        bytes[32 + 56 + 4] ^= std::byte{1};
        CHECK(Gr2File::checksum(bytes) != Gr2File::stored_checksum(bytes));
        bytes[32 + 56 + 4] ^= std::byte{1};
        bytes[32 + 52] ^= std::byte{1};
        CHECK(Gr2File::checksum(bytes) == Gr2File::stored_checksum(bytes));
    }

    SUBCASE("refuses files it does not know") {
        const auto good = b.build();
        CHECK_THROWS_AS(Gr2File::parse(std::span(good).first(40)), FormatError);
        CHECK_THROWS_AS(Gr2File::parse(std::span(good).first(good.size() - 1)), FormatError);

        auto other_magic = b;
        other_magic.magic[0] ^= 1;
        CHECK_THROWS_WITH_AS(Gr2File::parse(other_magic.build()), "gr2: not a Granny file of a kind the reader knows",
                             FormatError);
        auto later = b;
        later.revision = 7;
        CHECK_THROWS_WITH_AS(Gr2File::parse(later.build()), "gr2: a revision of the format the reader does not know",
                             FormatError);
        auto longer = b;
        longer.said_file_size = static_cast<std::uint32_t>(good.size() + 1);
        CHECK_THROWS_WITH_AS(Gr2File::parse(longer.build()), "gr2: the file is not as long as it says", FormatError);
        auto crowded = b;
        crowded.sections.resize(Gr2File::max_sections + 1);
        CHECK_THROWS_WITH_AS(Gr2File::parse(crowded.build()), "gr2: more sections than the reader takes", FormatError);
        auto compressed = b;
        compressed.sections[0].compression = 3;
        CHECK_THROWS_WITH_AS(Gr2File::parse(compressed.build()),
                             "gr2: a section compressed in a way the reader does not know",
                             FormatError);
        auto huge = b;
        huge.sections[0].said_size = static_cast<std::uint32_t>(Gr2File::max_decompressed_size + 1);
        CHECK_THROWS_WITH_AS(Gr2File::parse(huge.build()), "gr2: more data than the reader takes", FormatError);
        auto short_section = b;
        short_section.sections[7].said_size = 100;
        CHECK_THROWS_AS(Gr2File::parse(short_section.build()), FormatError);
    }

    SUBCASE("refuses pointers and structures outside the data") {
        auto from_outside = b;
        from_outside.sections[0].pointers.push_back({13, {2, 0}});
        CHECK_THROWS_WITH_AS(Gr2File::parse(from_outside.build()), "gr2: a pointer outside the file's data", FormatError);
        auto to_outside = b;
        to_outside.sections[0].pointers.push_back({0, {2, 9}});
        CHECK_THROWS_WITH_AS(Gr2File::parse(to_outside.build()), "gr2: a pointer outside the file's data", FormatError);
        auto to_no_section = b;
        to_no_section.sections[0].pointers.push_back({0, {8, 0}});
        CHECK_THROWS_WITH_AS(Gr2File::parse(to_no_section.build()), "gr2: a pointer outside the file's data", FormatError);
        auto no_root = b;
        no_root.root = {0, 17};
        CHECK_THROWS_WITH_AS(Gr2File::parse(no_root.build()), "gr2: no location for the file's own structure",
                             FormatError);
    }
}

TEST_CASE("Gr2Object reads members of every kind by their names") {
    Gr2Builder b;
    const Location pair = b.type({{Kind::Int16, "First"}, {Kind::UInt16, "Second"}});
    const Location leaf = b.type({{Kind::String, "Name"}, {Kind::Real32, "Size"}});
    const Location numbers = b.type({{Kind::Int8, "Small"},
                                     {Kind::UInt8, "Bytes", {}, 3},
                                     {Kind::BinormalInt8, "Tilt"},
                                     {Kind::NormalUInt8, "Share"},
                                     {Kind::Int16, "Short"},
                                     {Kind::UInt16, "Word"},
                                     {Kind::BinormalInt16, "Lean"},
                                     {Kind::NormalUInt16, "Part"},
                                     {Kind::Int32, "Whole"},
                                     {Kind::UInt32, "Count"},
                                     {Kind::Real32, "Real", {}, 2},
                                     {Kind::Real16, "Half", {}, 4}});
    b.root_type = b.type({{Kind::Inline, "Numbers", numbers},
                          {Kind::String, "Name"},
                          {Kind::String, "NoName"},
                          {Kind::Transform, "Placement"},
                          {Kind::Inline, "Pairs", pair, 2},
                          {Kind::Reference, "Leaf", leaf},
                          {Kind::Reference, "NoLeaf", leaf},
                          {Kind::VariantReference, "Anything"},
                          {Kind::VariantReference, "Nothing"},
                          {Kind::ReferenceToArray, "Leaves", leaf},
                          {Kind::ArrayOfReferences, "Chosen", leaf},
                          {Kind::ReferenceToVariantArray, "Table"},
                          {Kind::ReferenceToArray, "NoLeaves", leaf},
                          {Kind::EmptyReference, "Unknown"}});

    auto data = b.in(3);
    const Location leaves = data.here();
    data.text("oak").f32(3.5F).text("ash").f32(1.25F).text("yew").f32(9);
    const Location chosen = data.here();
    data.pointer(leaves + 16).pointer(leaves);
    const Location table = data.here();
    data.i16(-7).u16(7).i16(-8).u16(8).i16(-9).u16(9);

    Gr2Transform placement;
    placement.flags = 7;
    placement.position = {1, 2, 3};
    placement.orientation = {0.5F, 0.5F, 0.5F, 0.5F};
    placement.scale_shear = {2, 0, 0, 0, 3, 0, 0, 0, 4};
    auto root = b.in(0);
    root.u32(0xDEADBEEF);
    b.root = root.here();
    root.u8(0x80).u8(1).u8(2).u8(255).u8(0x81).u8(51).i16(-2).u16(0xFFFE).i16(-32767).u16(13107);
    root.i32(-100000).u32(4000000000u).f32(0.5F).f32(-2.25F).u16(0x3C00).u16(0xC100).u16(0x0001).u16(0x7C00);
    root.text("root").pointer({}).transform(placement).i16(1).u16(2).i16(3).u16(4);
    root.pointer(leaves + 8).pointer({}).variant(pair, table + 4).variant(pair, {});
    root.array(3, leaves).array(2, chosen).variant_array(pair, 3, table).array(0, {}).pointer({});
    const auto file = Gr2File::parse(b.build());
    const auto object = Gr2Object::root(file);

    SUBCASE("a structure's members lie one after another") {
        const auto& type = object.type();
        REQUIRE(type.members.size() == 14);
        CHECK(type.members[0].name == "Numbers");
        CHECK(type.members[0].kind == Kind::Inline);
        CHECK(type.members[0].size == 38);
        CHECK(type.members[1].offset == 38);
        CHECK(type.members[3].size == Gr2Transform::serialized_size);
        CHECK(type.members[4].count == 2);
        CHECK(type.members[4].size == 4);
        CHECK(type.members[4].offset == 114);
        CHECK(type.members[5].type == leaf);
        CHECK(!type.members[7].type);
        CHECK(type.size == 38 + 4 + 4 + 68 + 8 + 4 + 4 + 8 + 8 + 8 + 8 + 12 + 8 + 4);
        CHECK(type.find("Chosen") == &type.members[10]);
        CHECK(type.find("chosen") == nullptr);
        CHECK(object.has("Table"));
        CHECK(!object.has("Tables"));
        CHECK(object.location() == Location{0, 4});
    }

    SUBCASE("numbers") {
        const auto numbers_part = object.part("Numbers");
        CHECK(numbers_part.integer("Small") == -128);
        CHECK(numbers_part.integer("Bytes", 0) == 1);
        CHECK(numbers_part.integer("Bytes", 2) == 255);
        CHECK(numbers_part.integer("Tilt") == -127);
        CHECK(numbers_part.real("Tilt") == -1.0F);
        CHECK(numbers_part.integer("Share") == 51);
        CHECK(numbers_part.real("Share") == doctest::Approx(0.2F));
        CHECK(numbers_part.integer("Short") == -2);
        CHECK(numbers_part.integer("Word") == 0xFFFE);
        CHECK(numbers_part.real("Lean") == -1.0F);
        CHECK(numbers_part.real("Part") == doctest::Approx(0.2F));
        CHECK(numbers_part.integer("Whole") == -100000);
        CHECK(numbers_part.integer("Count") == 4000000000LL);
        CHECK(numbers_part.real("Count") == 4000000000.0F);
        CHECK(numbers_part.real("Real", 0) == 0.5F);
        CHECK(numbers_part.real("Real", 1) == -2.25F);
        CHECK(numbers_part.real("Half", 0) == 1.0F);
        CHECK(numbers_part.real("Half", 1) == -2.5F);
        CHECK(numbers_part.real("Half", 2) == std::ldexp(1.0F, -24));
        CHECK(numbers_part.real("Half", 3) == std::numeric_limits<float>::infinity());
        CHECK(is_number(Kind::Real16));
        CHECK(!is_number(Kind::String));
        CHECK(name_of(Kind::ReferenceToVariantArray) == "reference to variant array");
    }

    SUBCASE("strings, transforms and inline structures") {
        CHECK(object.text("Name") == "root");
        CHECK(object.text("NoName").empty());
        CHECK(object.transform("Placement") == placement);
        CHECK(object.part("Pairs", 0).integer("Second") == 2);
        CHECK(object.part("Pairs", 1).integer("First") == 3);
    }

    SUBCASE("references") {
        const auto leaf_object = object.target("Leaf");
        REQUIRE(leaf_object);
        CHECK(leaf_object->text("Name") == "ash");
        CHECK(leaf_object->real("Size") == 1.25F);
        CHECK(leaf_object->location() == leaves + 8);
        CHECK(!object.target("NoLeaf"));
        const auto anything = object.target("Anything");
        REQUIRE(anything);
        CHECK(anything->integer("First") == -8);
        CHECK(anything->integer("Second") == 8);
        CHECK(!object.target("Nothing"));
    }

    SUBCASE("arrays") {
        const auto all = object.array("Leaves");
        REQUIRE(all.size() == 3);
        CHECK(all.contiguous());
        CHECK(all.location() == leaves);
        CHECK(all.type().size == 8);
        CHECK(all[2].text("Name") == "yew");

        const auto picked = object.array("Chosen");
        REQUIRE(picked.size() == 2);
        CHECK(!picked.contiguous());
        CHECK(picked[0].text("Name") == "yew");
        CHECK(picked[1].text("Name") == "oak");

        const auto rows = object.array("Table");
        REQUIRE(rows.size() == 3);
        CHECK(rows.type().members[1].name == "Second");
        CHECK(rows[2].integer("First") == -9);

        const auto none = object.array("NoLeaves");
        CHECK(none.empty());
        CHECK(!none.location());
        CHECK(none.type().members.size() == 2);
        CHECK_THROWS_AS(all[3], FormatError);
        CHECK_THROWS_AS(none[0], FormatError);
    }

    SUBCASE("a member asked for as what it is not is refused") {
        CHECK_THROWS_WITH_AS(object.text("Title"), "gr2: no member Title", FormatError);
        CHECK_THROWS_WITH_AS(object.integer("Name"), "gr2: member Name is no integer", FormatError);
        CHECK_THROWS_WITH_AS(object.real("Name"), "gr2: member Name is no number", FormatError);
        CHECK_THROWS_WITH_AS(object.text("Placement"), "gr2: member Placement is no text", FormatError);
        CHECK_THROWS_WITH_AS(object.transform("Name"), "gr2: member Name is no transform", FormatError);
        CHECK_THROWS_WITH_AS(object.part("Leaf"), "gr2: member Leaf is no structure held in this one", FormatError);
        CHECK_THROWS_WITH_AS(object.target("Leaves"), "gr2: member Leaves is no reference", FormatError);
        CHECK_THROWS_WITH_AS(object.target("Unknown"), "gr2: member Unknown is no reference", FormatError);
        CHECK_THROWS_WITH_AS(object.array("Leaf"), "gr2: member Leaf is no array", FormatError);
        CHECK_THROWS_WITH_AS(object.part("Pairs", 2), "gr2: no such element in member Pairs", FormatError);
        CHECK_THROWS_WITH_AS(object.part("Numbers").real("Real", 2), "gr2: no such element in member Real", FormatError);
        CHECK_THROWS_WITH_AS(object.part("Numbers").integer("Real"), "gr2: member Real is no integer", FormatError);
    }
}

TEST_CASE("Gr2Object refuses structures that do not fit the file") {
    Gr2Builder b;
    const Location leaf = b.type({{Kind::String, "Name"}, {Kind::Real32, "Size"}});

    SUBCASE("an object that runs past its section") {
        b.root_type = leaf;
        b.in(0).text("oak");
        CHECK_THROWS_WITH_AS(Gr2Object::root(Gr2File::parse(b.build())), "gr2: data outside its section", FormatError);
    }

    SUBCASE("arrays that count elements which are not there") {
        b.root_type = b.type({{Kind::ReferenceToArray, "Leaves", leaf},
                              {Kind::ReferenceToArray, "Lost", leaf},
                              {Kind::ArrayOfReferences, "Chosen", leaf},
                              {Kind::ReferenceToVariantArray, "Plain"}});
        const Location leaves = b.in(3).here();
        b.in(3).text("oak").f32(1).text("ash").f32(2);
        const Location chosen = b.in(3).here();
        b.in(3).pointer(leaves).pointer({});
        b.in(0).array(4, leaves).array(1, {}).array(2, chosen).variant_array({}, 1, leaves);
        const auto file = Gr2File::parse(b.build());
        const auto object = Gr2Object::root(file);
        CHECK_THROWS_WITH_AS(object.array("Leaves"), "gr2: data outside its section", FormatError);
        CHECK_THROWS_WITH_AS(object.array("Lost"), "gr2: member Lost counts elements that are not there", FormatError);
        CHECK_THROWS_WITH_AS(object.array("Plain"), "gr2: member Plain counts elements that are not there", FormatError);
        const auto picked = object.array("Chosen");
        CHECK(picked[0].text("Name") == "oak");
        CHECK_THROWS_WITH_AS(picked[1], "gr2: an array with an element that is not there", FormatError);
    }

    SUBCASE("type definitions that make no sense") {
        const Location unknown = b.end(Gr2Builder::types);
        b.in(Gr2Builder::types).u32(6).text("Odd").pointer({}).u32(0).u32(0).u32(0).u32(0).u32(0);
        b.in(Gr2Builder::types).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0);
        const Location nameless = b.type({{Kind::Inline, "Part"}});
        const Location itself{Gr2Builder::types, b.end(Gr2Builder::types).offset};
        REQUIRE(b.type({{Kind::Int32, "Whole"}, {Kind::Inline, "Again", itself}}) == itself);
        const Location vast = b.type({{Kind::Transform, "Many", {}, 0x10000000}});
        const Location endless = b.end(Gr2Builder::types);
        b.in(Gr2Builder::types).u32(static_cast<std::uint32_t>(Kind::Int32)).text("Whole").pointer({}).u32(0);
        b.in(Gr2Builder::types).u32(0).u32(0).u32(0).u32(0);
        b.in(0).u32(0);
        const auto file = Gr2File::parse(b.build());
        CHECK_THROWS_WITH_AS(Gr2Type::read(file, endless), "gr2: data outside its section", FormatError);
        CHECK_THROWS_WITH_AS(Gr2Type::read(file, unknown), "gr2: a member of a kind the reader does not know", FormatError);
        CHECK_THROWS_WITH_AS(Gr2Type::read(file, nameless), "gr2: a structure held in another without a description",
                             FormatError);
        CHECK_THROWS_WITH_AS(Gr2Type::read(file, itself), "gr2: structures held in one another too deep", FormatError);
        CHECK_THROWS_WITH_AS(Gr2Type::read(file, vast), "gr2: a structure larger than the reader takes", FormatError);
    }

    SUBCASE("a structure with too many members") {
        const Location crowded = b.end(Gr2Builder::types);
        for (std::size_t i = 0; i <= Gr2Type::max_members; ++i) {
            b.in(Gr2Builder::types).u32(static_cast<std::uint32_t>(Kind::UInt8)).text("B").pointer({}).u32(0);
            b.in(Gr2Builder::types).u32(0).u32(0).u32(0).u32(0);
        }
        b.in(Gr2Builder::types).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0).u32(0);
        b.in(0).u32(0);
        const auto file = Gr2File::parse(b.build());
        CHECK_THROWS_WITH_AS(Gr2Type::read(file, crowded), "gr2: a structure with more members than the reader takes",
                             FormatError);
    }
}

TEST_CASE("compressed Granny sections decompress to the data they were made from") {
    for (const Compression* compression : {&oodle0, &oodle1}) {
        CAPTURE(compression->number);
        const auto data = varied_data();
        const auto size = static_cast<std::uint32_t>(data.size());

        SUBCASE("three runs") {
            check_round_trip(data, 24000, 36000, *compression);
        }
        SUBCASE("one run of each kind alone") {
            check_round_trip(data, size, size, *compression);
            check_round_trip(data, 0, size, *compression);
            check_round_trip(data, 0, 0, *compression);
        }
        SUBCASE("runs that do not end on a 32-bit boundary") {
            check_round_trip(data, 24001, 36003, *compression);
        }
        SUBCASE("run boundaries that lie beyond the section or out of order") {
            check_round_trip(data, size + 4, size + 8, *compression);
            check_round_trip(data, 36000, 24000, *compression);
        }
        SUBCASE("little data") {
            check_round_trip({std::byte{7}}, 1, 1, *compression);
            check_round_trip({std::byte{7}, std::byte{7}, std::byte{7}, std::byte{7}, std::byte{9}}, 0, 4,
                             *compression);
            check_round_trip(std::vector<std::byte>(4000, std::byte{0xAB}), 0, 0, *compression);
        }
        SUBCASE("data of every byte value") {
            std::vector<std::byte> every;
            for (int round = 0; round < 3; ++round) {
                for (int value = 255; value >= 0; --value) {
                    every.push_back(static_cast<std::byte>(value));
                }
            }
            check_round_trip(every, 256, 512, *compression);
        }
    }
}

TEST_CASE("data that repeats compresses into much less") {
    for (const Compression* compression : {&oodle0, &oodle1}) {
        CAPTURE(compression->number);
        const std::vector<std::byte> same(4000, std::byte{0xAB});
        CHECK(compression->compress(same, {0, 0, 4000}).size() < 120);
        std::vector<std::byte> few;
        append_noise(few, 20000, 4, 21);
        CHECK(compression->compress(few, {20000, 20000, 20000}).size() < 20000 * 3 / 8);
    }
}

TEST_CASE("Oodle0Table") {
    gr2::Oodle0Table table(3);
    CHECK(table.total() == 3);
    CHECK(table.entry_at(2).index == 0);
    CHECK_THROWS_AS(table.entry_at(3), FormatError);

    SUBCASE("a value gets an entry the first time it comes up") {
        REQUIRE(table.count(0));
        table.learn(7);
        CHECK(table.total() == 6);
        const auto entry = table.entry_at(4);
        CHECK(entry.index == 1);
        CHECK(entry.start == 4);
        CHECK(entry.weight == 2);
        CHECK(table.value(1) == 7);
        CHECK(!table.count(1));
        CHECK(table.entry_at(6).weight == 3);
    }

    SUBCASE("once every value has an entry no other can follow") {
        for (const std::uint16_t value : std::array<std::uint16_t, 3>{7, 9, 11}) {
            REQUIRE(table.count(0));
            table.learn(value);
        }
        CHECK(table.total() == 6);
        CHECK(table.entry_at(0).index == 1);
        CHECK(table.entry_at(5).index == 3);
    }

    SUBCASE("weights that reach the limit are halved, and values that hardly came up go") {
        for (const std::uint16_t value : std::array<std::uint16_t, 3>{7, 9, 11}) {
            REQUIRE(table.count(0));
            table.learn(value);
        }
        for (std::uint32_t i = 0; i < gr2::Oodle0Table::weight_limit; ++i) {
            table.count(1);
        }
        CHECK(table.total() == 8193 + 1 + 1);
        CHECK(table.entry_at(8194).index == 3);

        while (table.total() + 1 < gr2::Oodle0Table::weight_limit) {
            table.count(1);
        }
        table.count(1);
        CHECK(table.total() == 2 + 8191);
        CHECK(table.entry_at(1).index == 0);
        CHECK(table.entry_at(2).index == 1);
        CHECK(table.value(1) == 7);
        REQUIRE(table.count(0));
        table.learn(9);
        CHECK(table.entry_at(3 + 8191).index == 2);
    }
}

TEST_CASE("Oodle1Table") {
    gr2::Oodle1Table table(255, 3);
    table.settle_if_due();
    CHECK(table.settled() == 0);
    CHECK(table.share(0) == gr2::Oodle1Table::scale);

    table.count(0);
    table.add(7);
    table.settle_if_due();
    CHECK(table.settled() == 0);
    CHECK(table.late() == 1);
    CHECK(table.value(1) == 7);

    SUBCASE("a value has a share of the scale once the shares are worked out again") {
        table.count(0);
        table.count_late(1);
        table.settle_if_due();
        CHECK(table.settled() == 1);
        CHECK(table.late() == 0);
        CHECK(table.share(0) == 9830);
        CHECK(table.start(1) == 9830);
        CHECK(table.share(1) == gr2::Oodle1Table::scale - 9830);
        CHECK(table.entry_at(9829) == 0);
        CHECK(table.entry_at(9830) == 1);
        CHECK(table.entry_at(gr2::Oodle1Table::scale - 1) == 1);
    }

    SUBCASE("once every value has an entry no other can follow") {
        for (const std::uint16_t value : std::array<std::uint16_t, 2>{9, 11}) {
            table.count(0);
            table.add(value);
        }
        for (int i = 0; i < 10; ++i) {
            table.count(1);
        }
        table.settle_if_due();
        CHECK(table.settled() == 3);
        CHECK(table.share(0) == 0);
        CHECK(table.entry_at(0) == 1);
        CHECK(table.share(1) > table.share(2));
        CHECK(table.share(2) > 0);
        CHECK(table.start(3) + table.share(3) == gr2::Oodle1Table::scale);
    }
}

TEST_CASE("an empty compressed section holds nothing") {
    Gr2Builder b;
    b.type({});
    b.sections[1].compression = 1;
    b.sections[2].compression = 2;
    const auto file = Gr2File::parse(b.build());
    CHECK(file.sections[1].data.empty());
    CHECK(file.sections[1].compression == Gr2File::Compression::Oodle0);
    CHECK(file.sections[2].data.empty());
    CHECK(file.sections[2].compression == Gr2File::Compression::Oodle1);
}

TEST_CASE("damaged compressed Granny sections are refused or decompress to something of the right size") {
    std::vector<std::byte> data;
    append_noise(data, 3000, 9, 11);
    append_noise(data, 1500, 256, 12);
    append_again(data, 500, 1500);
    const gr2::SectionRuns runs{2000, 4000, static_cast<std::uint32_t>(data.size())};

    for (const Compression* compression : {&oodle0, &oodle1}) {
        CAPTURE(compression->number);
        const auto compressed = compression->compress(data, runs);
        const auto survives = [&](std::span<const std::byte> damaged, const gr2::SectionRuns& said) {
            try {
                return compression->decompress(damaged, said).size() == said.size;
            } catch (const FormatError&) {
                return true;
            }
        };
        REQUIRE(compression->decompress(compressed, runs) == data);

        CHECK_THROWS_WITH_AS(compression->decompress(std::span(compressed).first(35), runs),
                             "gr2: a compressed section that is too short",
                             FormatError);
        for (std::size_t length = 36; length < compressed.size(); length += 97) {
            CAPTURE(length);
            CHECK(survives(std::span(compressed).first(length), runs));
        }
        Noise noise{99};
        for (int round = 0; round < 400; ++round) {
            auto damaged = compressed;
            const auto at = noise.next(static_cast<std::uint32_t>(damaged.size()));
            damaged[at] ^= static_cast<std::byte>(1 + noise.next(255));
            CAPTURE(at);
            CHECK(survives(damaged, runs));
        }
        auto longer = runs;
        longer.size += 5000;
        CHECK(survives(compressed, longer));
    }
}

TEST_CASE("Gr2Scene") {
    SUBCASE("reads what a file holds") {
        const auto scene = Gr2Scene::parse(scene_file());

        CHECK(scene.art_tool.name == "Sculptor");
        CHECK(scene.art_tool.units_per_meter == 39.5F);
        CHECK(scene.art_tool.up == Vec3{0, 0, 1});
        CHECK(scene.art_tool.back == Vec3{0, -1, 0});

        REQUIRE(scene.textures.size() == 1);
        const auto& texture = scene.textures[0];
        CHECK(texture.file == "bark.tga");
        CHECK(texture.width == 2);
        CHECK(texture.height == 2);
        CHECK(texture.encoding == Gr2Scene::Texture::raw_encoding);
        CHECK(texture.bytes_per_pixel == 4);
        CHECK(texture.component_shifts == std::array<std::int32_t, 4>{0, 8, 16, 24});
        CHECK(texture.component_bits == std::array<std::int32_t, 4>{8, 8, 8, 8});
        REQUIRE(texture.mip_levels.size() == 1);
        CHECK(texture.mip_levels[0].stride == 8);
        REQUIRE(texture.mip_levels[0].pixels.size() == 16);
        CHECK(texture.mip_levels[0].pixels[5] == std::byte{15});
        CHECK(texture.has_alpha());
        CHECK(texture.rgba() == texture.mip_levels[0].pixels);

        REQUIRE(scene.materials.size() == 2);
        CHECK(scene.materials[0].name == "bark");
        CHECK(!scene.materials[0].texture);
        REQUIRE(scene.materials[0].maps.size() == 1);
        CHECK(scene.materials[0].maps[0].usage == "Diffuse Color");
        CHECK(scene.materials[0].maps[0].material == 1);
        CHECK(scene.materials[1].name == "bark map");
        CHECK(scene.materials[1].texture == 0);
        CHECK(scene.materials[1].maps.empty());

        REQUIRE(scene.skeletons.size() == 1);
        const auto& bones = scene.skeletons[0].bones;
        REQUIRE(bones.size() == 3);
        CHECK(scene.skeletons[0].name == "tree");
        CHECK(bones[0].name == "root");
        CHECK(!bones[0].parent);
        CHECK(bones[1].parent == 0);
        CHECK(bones[2].name == "LeafBase01");
        CHECK(bones[2].parent == 1);
        CHECK(bones[2].transform.position == std::array<float, 3>{0, 0, 40});
        CHECK(bones[2].inverse_world[14] == -80.0F);

        REQUIRE(scene.meshes.size() == 2);
        const auto& trunk = scene.meshes[0];
        CHECK(trunk.name == "trunk");
        REQUIRE(trunk.positions.size() == 4);
        CHECK(trunk.positions[1] == Vec3{-1, 2, 80});
        REQUIRE(trunk.normals.size() == 4);
        CHECK(trunk.normals[3] == Vec3{0, 1, 0});
        REQUIRE(trunk.texture_coordinates.size() == 4);
        CHECK(trunk.texture_coordinates[3] == std::array<float, 2>{1, 1});
        CHECK(trunk.weights_per_vertex == 0);
        CHECK(trunk.bone_weights.empty());
        CHECK(trunk.indices == std::vector<std::uint32_t>{0, 1, 2, 2, 1, 3});
        REQUIRE(trunk.groups.size() == 1);
        CHECK(trunk.groups[0].material == 0);
        CHECK(trunk.groups[0].first_triangle == 0);
        CHECK(trunk.groups[0].triangle_count == 2);
        CHECK(trunk.materials == std::vector<std::optional<std::size_t>>{0});
        REQUIRE(trunk.bones.size() == 1);
        CHECK(trunk.bones[0].bone == "trunk");
        CHECK(trunk.bones[0].box_min == Vec3{-1, -1, -40});
        CHECK(trunk.bones[0].box_max == Vec3{1, 1, 40});

        const auto& vine = scene.meshes[1];
        CHECK(vine.name == "vine");
        REQUIRE(vine.positions.size() == 3);
        CHECK(vine.weights_per_vertex == 4);
        CHECK(vine.bone_weights == std::vector<std::uint8_t>{255, 0, 0, 0, 155, 100, 0, 0, 55, 200, 0, 0});
        CHECK(vine.bone_indices == std::vector<std::uint8_t>{0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0});
        CHECK(vine.indices == std::vector<std::uint32_t>{2, 1, 0});
        REQUIRE(vine.bones.size() == 2);
        CHECK(vine.bones[1].bone == "LeafBase01");

        REQUIRE(scene.models.size() == 1);
        CHECK(scene.models[0].name == "tree");
        CHECK(scene.models[0].skeleton == 0);
        CHECK(scene.models[0].initial_placement.flags == 3);
        CHECK(scene.models[0].initial_placement.position == std::array<float, 3>{1, 2, 3});
        CHECK(scene.models[0].initial_placement.orientation == std::array<float, 4>{0, 0, 0.6F, 0.8F});
        CHECK(scene.models[0].meshes == std::vector<std::size_t>{0, 1});

        REQUIRE(scene.track_groups.size() == 1);
        const auto& group = scene.track_groups[0];
        CHECK(group.name == "tree");
        CHECK(group.accumulation_flags == 2);
        CHECK(group.loop_translation == Vec3{0, 0, 5});
        REQUIRE(group.transform_tracks.size() == 1);
        const auto& track = group.transform_tracks[0];
        CHECK(track.name == "trunk");
        CHECK(track.position == Gr2Scene::Curve{1, {0, 1}, {0, 0, 40, 1, 2, 43}});
        CHECK(track.orientation == Gr2Scene::Curve{0, {0}, {0, 0, 0, 1}});
        CHECK(track.scale_shear == Gr2Scene::Curve{0, {}, {}});

        REQUIRE(scene.animations.size() == 1);
        CHECK(scene.animations[0].name == "sway");
        CHECK(scene.animations[0].duration == 1.5F);
        CHECK(scene.animations[0].time_step == 0.125F);
        CHECK(scene.animations[0].track_groups == std::vector<std::size_t>{0});
    }

    SUBCASE("reads the curves that later revisions keep as structures of a form") {
        const auto scene = Gr2Scene::parse(scene_file({.curves_of_a_later_kind = true}));
        REQUIRE(scene.track_groups.size() == 1);
        REQUIRE(scene.track_groups[0].transform_tracks.size() == 1);
        const auto& track = scene.track_groups[0].transform_tracks[0];
        CHECK(track.name == "trunk");
        CHECK(track.position == Gr2Scene::Curve{0, {}, {}});
        CHECK(track.scale_shear == Gr2Scene::Curve{0, {}, {}});

        CHECK(track.orientation.degree == 2);
        CHECK(track.orientation.knots == std::vector<float>{0, 0.5F, 1, 1.5F, 2});
        // Each of the four components left out in turn, then three that are longer than a unit by themselves.
        const std::vector<float> quaternions = {
            0.854319F, -0.363297F, 0.371649F, -0.005568F,
            0.002784F, -0.883605F, 0.232454F, -0.406447F,
            0.002784F, -0.391136F, 0.871737F, -0.295092F,
            0.002784F, -0.176777F, 0.176777F, -0.968242F,
            0.0F,      -0.530330F, 0.530330F, 0.707107F,
        };
        REQUIRE(track.orientation.control_points.size() == quaternions.size());
        for (std::size_t i = 0; i < quaternions.size(); ++i) {
            CAPTURE(i);
            CHECK(track.orientation.control_points[i] == doctest::Approx(quaternions[i]).epsilon(0.0001));
        }
    }

    SUBCASE("refuses a curve it cannot decode") {
        CHECK_THROWS_WITH_AS(Gr2Scene::parse(scene_file({.curve_of_an_unknown_form = true})),
                             "gr2: a curve of a form the reader does not decode: CurveDataHeader_Unknown", FormatError);
        CHECK_THROWS_WITH_AS(Gr2Scene::parse(scene_file({.curve_without_data = true})),
                             "gr2: CurveData in a layout the reader does not know", FormatError);
    }

    SUBCASE("refuses meshes and skeletons that make no sense") {
        CHECK_THROWS_WITH_AS(Gr2Scene::parse(scene_file({.index_beyond_vertices = true})),
                             "gr2: a triangle with an index that is no vertex of its mesh", FormatError);
        CHECK_THROWS_WITH_AS(Gr2Scene::parse(scene_file({.half_a_triangle = true})),
                             "gr2: a mesh whose indices do not make whole triangles", FormatError);
        CHECK_THROWS_WITH_AS(Gr2Scene::parse(scene_file({.group_beyond_triangles = true})),
                             "gr2: a group of triangles that its mesh does not have", FormatError);
        CHECK_THROWS_WITH_AS(Gr2Scene::parse(scene_file({.bone_before_parent = true})),
                             "gr2: a bone that does not come after its parent", FormatError);
        CHECK_THROWS_WITH_AS(Gr2Scene::parse(scene_file({.weight_on_unnamed_bone = true})),
                             "gr2: a vertex weighted to a bone its mesh does not name", FormatError);
        CHECK_THROWS_WITH_AS(Gr2Scene::parse(scene_file({.short_positions = true})),
                             "gr2: Position in a layout the reader does not know", FormatError);
    }
}

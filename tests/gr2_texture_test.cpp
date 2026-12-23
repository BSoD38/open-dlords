#include "gr2_bink_packer.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/gr2_scene.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

using namespace odl::formats;

namespace {

struct Noise {
    std::uint32_t state;

    std::uint32_t next(std::uint32_t limit) {
        state = state * 1664525u + 1013904223u;
        return (state >> 8) % limit;
    }
};

struct Coder {
    gr2::BinkCoder coder;
    std::vector<std::byte> (*pack)(const gr2::BinkPlane&, std::uint32_t);
};

const std::array<Coder, 2> coders{{
    {gr2::BinkCoder::Arithmetic, gr2_packer::pack_bink_plane<gr2_packer::ArithmeticPacking>},
    {gr2::BinkCoder::Range, gr2_packer::pack_bink_plane<gr2_packer::RangePacking>},
}};

void check_plane_comes_back(const gr2::BinkPlane& plane, std::uint32_t scale) {
    for (const auto& coder : coders) {
        CAPTURE(static_cast<int>(coder.coder));
        const auto packed = coder.pack(plane, scale);
        gr2::BinkPlane read(plane.width, plane.height);
        REQUIRE(gr2::read_bink_plane(packed, coder.coder, read) == packed.size());
        CHECK(read.samples == plane.samples);
        CHECK(read.rows_with_detail == plane.rows_with_detail);
    }
}

// Values and zeros in runs of the given lengths in turn, each band starting further on in both lists.
gr2::BinkPlane plane_of_runs(std::uint32_t width, std::uint32_t height, std::uint32_t scale,
                             std::span<const std::size_t> value_runs, std::span<const std::size_t> zero_runs,
                             std::uint32_t seed) {
    gr2::BinkPlane plane(width, height);
    Noise noise{seed};
    const auto value = [&](std::uint32_t largest) {
        const auto size = static_cast<std::int32_t>(noise.next(8) == 0 ? noise.next(largest) : noise.next(4));
        return static_cast<std::int16_t>(noise.next(2) == 0 ? size : -size);
    };
    const auto averages = plane.band(0);
    for (std::uint32_t y = 0; y < averages.height; ++y) {
        for (std::uint32_t x = 0; x < averages.width; ++x) {
            plane.samples[averages.first + y * averages.pitch + x] = value(9000);
        }
    }
    for (std::size_t index = 1; index < gr2::BinkPlane::band_count; ++index) {
        const auto band = plane.band(index);
        std::size_t turn = index;
        std::size_t left = 0;
        bool zeros = true;
        for (std::uint32_t y = 0; y < band.height; ++y) {
            for (std::uint32_t x = 0; x < band.width; ++x) {
                while (left == 0) {
                    zeros = !zeros;
                    left = zeros ? zero_runs[turn % zero_runs.size()] : value_runs[turn++ % value_runs.size()];
                }
                --left;
                const auto sample = zeros ? 0 : value(600) * static_cast<std::int32_t>(scale);
                plane.samples[band.first + y * band.pitch + x] = static_cast<std::int16_t>(sample);
            }
        }
    }
    for (auto& detail : plane.rows_with_detail) {
        detail = static_cast<std::uint8_t>(noise.next(3) != 0);
    }
    return plane;
}

// Slopes, waves, hard edges, a disc of alpha and, at the bottom, rows of one colour.
std::vector<std::byte> test_picture(std::uint32_t width, std::uint32_t height) {
    std::vector<std::byte> picture(std::size_t{width} * height * 4);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const double wave = std::sin(x / 5.0) * std::cos(y / 7.0);
            std::array<int, 4> colour{static_cast<int>(128 + 100 * wave), static_cast<int>(x * 255 / width),
                                      ((x / 8 + y / 8) & 1) != 0 ? 200 : 40, 255};
            const double from_centre = std::hypot(x - width / 2.0, y - height / 2.0);
            colour[3] = from_centre < std::min(width, height) / 3.0 ? 255 : 0;
            if (y >= height - height / 4) {
                colour = {90, 140, static_cast<int>(y), 255};
            }
            for (std::size_t i = 0; i < 4; ++i) {
                picture[(std::size_t{y} * width + x) * 4 + i] = static_cast<std::byte>(colour[i]);
            }
        }
    }
    return picture;
}

int largest_difference(std::span<const std::byte> one, std::span<const std::byte> other, std::size_t channels) {
    int largest = 0;
    for (std::size_t i = 0; i < one.size(); ++i) {
        if (i % 4 < channels) {
            largest = std::max(largest, std::abs(std::to_integer<int>(one[i]) - std::to_integer<int>(other[i])));
        }
    }
    return largest;
}

Gr2Scene::Texture plain_texture(std::uint32_t width, std::uint32_t height, std::uint32_t bytes_per_pixel,
                                std::array<std::int32_t, 4> shifts, std::array<std::int32_t, 4> bits,
                                std::uint32_t stride, std::vector<std::uint8_t> pixels) {
    Gr2Scene::Texture texture;
    texture.width = width;
    texture.height = height;
    texture.encoding = Gr2Scene::Texture::raw_encoding;
    texture.bytes_per_pixel = bytes_per_pixel;
    texture.component_shifts = shifts;
    texture.component_bits = bits;
    auto& level = texture.mip_levels.emplace_back();
    level.stride = stride;
    for (const std::uint8_t byte : pixels) {
        level.pixels.push_back(static_cast<std::byte>(byte));
    }
    return texture;
}

std::vector<std::byte> bytes_of(std::vector<std::uint8_t> values) {
    std::vector<std::byte> bytes;
    for (const std::uint8_t value : values) {
        bytes.push_back(static_cast<std::byte>(value));
    }
    return bytes;
}

} // namespace

TEST_CASE("the coefficients of a packed plane come back as they were") {
    SUBCASE("values and zeros in runs of every length") {
        const std::array<std::size_t, 9> value_runs{1, 2, 7, 59, 60, 61, 128, 300, 1100};
        const std::array<std::size_t, 16> zero_runs{0,   1,   2,   3,   4,   100,  253,  254,
                                                    255, 256, 514, 515, 600, 1026, 2051, 3500};
        check_plane_comes_back(plane_of_runs(256, 96, 1, value_runs, zero_runs, 1), 1);
        check_plane_comes_back(plane_of_runs(256, 96, 7, value_runs, zero_runs, 2), 7);
    }
    SUBCASE("no zeros at all, and hardly anything else") {
        const std::array<std::size_t, 1> some{5};
        const std::array<std::size_t, 1> none{0};
        const std::array<std::size_t, 1> many{4000};
        const std::array<std::size_t, 1> one{1};
        check_plane_comes_back(plane_of_runs(64, 64, 3, some, none, 3), 3);
        check_plane_comes_back(plane_of_runs(128, 128, 1, one, many, 4), 1);
    }
    SUBCASE("planes with bands of one column or one row") {
        const std::array<std::size_t, 3> value_runs{1, 3, 9};
        const std::array<std::size_t, 3> zero_runs{0, 3, 5};
        check_plane_comes_back(plane_of_runs(16, 16, 1, value_runs, zero_runs, 5), 1);
        check_plane_comes_back(plane_of_runs(16, 80, 2, value_runs, zero_runs, 6), 2);
        check_plane_comes_back(plane_of_runs(80, 16, 2, value_runs, zero_runs, 7), 2);
    }
    SUBCASE("bands of one value") {
        gr2::BinkPlane plane(64, 32);
        check_plane_comes_back(plane, 1);

        const std::array<std::int16_t, 5> values{-300, 12, 0, 700, -5};
        for (std::size_t index = 0; index < gr2::BinkPlane::band_count; index += 3) {
            const auto band = plane.band(index);
            for (std::uint32_t y = 0; y < band.height; ++y) {
                for (std::uint32_t x = 0; x < band.width; ++x) {
                    plane.samples[band.first + y * band.pitch + x] = static_cast<std::int16_t>(values[index / 3] * 5);
                }
            }
        }
        std::fill(plane.rows_with_detail.begin(), plane.rows_with_detail.end(), std::uint8_t{0});
        check_plane_comes_back(plane, 5);
    }
}

TEST_CASE("the bands of a plane cover it without sharing a sample") {
    for (const auto& [width, height] : {std::pair{16u, 16u}, std::pair{64u, 32u}, std::pair{48u, 160u}}) {
        const gr2::BinkPlane plane(width, height);
        std::vector<int> covered(plane.samples.size());
        for (std::size_t index = 0; index < gr2::BinkPlane::band_count; ++index) {
            const auto band = plane.band(index);
            for (std::uint32_t y = 0; y < band.height; ++y) {
                for (std::uint32_t x = 0; x < band.width; ++x) {
                    ++covered.at(band.first + y * band.pitch + x);
                }
            }
        }
        CHECK(std::all_of(covered.begin(), covered.end(), [](int times) { return times == 1; }));
    }
    CHECK_THROWS_AS(gr2::BinkPlane(40, 16), FormatError);
    CHECK_THROWS_AS(gr2::BinkPlane(16, 0), FormatError);
}

TEST_CASE("a packed picture unpacks to nearly the picture it was made from") {
    const std::array<std::pair<std::uint32_t, std::uint32_t>, 5> sizes{
        {{64, 64}, {40, 24}, {16, 80}, {96, 16}, {200, 120}}};
    for (std::uint32_t flags = 0; flags < 8; ++flags) {
        for (const auto& [width, height] : sizes) {
            CAPTURE(flags);
            CAPTURE(width);
            CAPTURE(height);
            const bool has_alpha = (flags & gr2::bink_flags::alpha) != 0;
            const auto picture = test_picture(width, height);
            const auto packed = gr2_packer::pack_bink_picture(picture, width, height, flags);
            const auto unpacked = gr2::unpack_bink_picture(packed, width, height, flags);
            REQUIRE(unpacked.size() == picture.size());
            // Plain colours are stored four times as large, which leaves less of the rounding in them.
            const int allowed = (flags & gr2::bink_flags::plain_colours) != 0 ? 1 : 3;
            CHECK(largest_difference(picture, unpacked, has_alpha ? 4 : 3) <= allowed);
            if (!has_alpha) {
                CHECK(std::all_of(unpacked.begin(), unpacked.end(), [&, i = 0](std::byte value) mutable {
                    return i++ % 4 != 3 || value == std::byte{0xFF};
                }));
            }
        }
    }
}

TEST_CASE("coarser differences cost a packed picture some of its detail, and take fewer bytes") {
    const auto picture = test_picture(128, 128);
    for (const std::uint32_t flags : {gr2::bink_flags::alpha, gr2::bink_flags::alpha | gr2::bink_flags::range_coder}) {
        CAPTURE(flags);
        const auto fine = gr2_packer::pack_bink_picture(picture, 128, 128, flags, 1);
        const auto coarse = gr2_packer::pack_bink_picture(picture, 128, 128, flags, 12);
        CHECK(coarse.size() < fine.size() * 2 / 3);
        const auto unpacked = gr2::unpack_bink_picture(coarse, 128, 128, flags);
        CHECK(largest_difference(picture, unpacked, 4) > 4);
        CHECK(largest_difference(picture, unpacked, 4) < 80);
    }
}

TEST_CASE("a picture of one colour unpacks to that colour") {
    std::vector<std::byte> picture;
    for (int i = 0; i < 48 * 32; ++i) {
        picture.insert(picture.end(), {std::byte{201}, std::byte{17}, std::byte{96}, std::byte{130}});
    }
    for (std::uint32_t flags = 0; flags < 8; ++flags) {
        CAPTURE(flags);
        const auto packed = gr2_packer::pack_bink_picture(picture, 48, 32, flags);
        CHECK(packed.size() < 400);
        const auto unpacked = gr2::unpack_bink_picture(packed, 48, 32, flags);
        CHECK(largest_difference(picture, unpacked, (flags & gr2::bink_flags::alpha) != 0 ? 4 : 3) <= 1);
    }
}

TEST_CASE("a picture of few pixels is stored as it is") {
    const auto picture = test_picture(32, 8);
    for (const std::uint32_t flags : {0u, 1u, 4u, 7u}) {
        CAPTURE(flags);
        const bool has_alpha = (flags & gr2::bink_flags::alpha) != 0;
        const auto packed = gr2_packer::pack_bink_picture(picture, 32, 8, flags);
        REQUIRE(packed.size() == 32 * 8 * (has_alpha ? 4 : 3));
        const auto unpacked = gr2::unpack_bink_picture(packed, 32, 8, flags);
        CHECK(largest_difference(picture, unpacked, has_alpha ? 4 : 3) == 0);
        CHECK((has_alpha || unpacked[3] == std::byte{0xFF}));
        CHECK_THROWS_WITH_AS(gr2::unpack_bink_picture(std::span(packed).first(packed.size() - 1), 32, 8, flags),
                             "gr2: a small texture with too few bytes for its pixels", FormatError);
    }
}

TEST_CASE("packed pictures of sizes that cannot be are refused") {
    const std::vector<std::byte> packed(64);
    CHECK_THROWS_AS(gr2::unpack_bink_picture(packed, 0, 16, 0), FormatError);
    CHECK_THROWS_AS(gr2::unpack_bink_picture(packed, 16, 0, 0), FormatError);
    CHECK_THROWS_AS(gr2::unpack_bink_picture(packed, 1u << 20, 1u << 20, 0), FormatError);
}

TEST_CASE("damaged packed pictures are refused or unpack to a picture of the right size") {
    const auto picture = test_picture(64, 48);
    for (const std::uint32_t flags : {1u, 5u}) {
        CAPTURE(flags);
        const auto packed = gr2_packer::pack_bink_picture(picture, 64, 48, flags, 3);
        const auto survives = [&](std::span<const std::byte> damaged) {
            try {
                return gr2::unpack_bink_picture(damaged, 64, 48, flags).size() == picture.size();
            } catch (const FormatError&) {
                return true;
            }
        };
        for (std::size_t length = 0; length < packed.size(); length += 53) {
            CAPTURE(length);
            CHECK(survives(std::span(packed).first(length)));
        }
        Noise noise{77};
        for (int round = 0; round < 300; ++round) {
            auto damaged = packed;
            const auto at = noise.next(static_cast<std::uint32_t>(damaged.size()));
            damaged[at] ^= static_cast<std::byte>(1 + noise.next(255));
            CAPTURE(at);
            CHECK(survives(damaged));
        }
    }
}

TEST_CASE("Gr2Scene::Texture gives its pixels as red, green, blue and alpha") {
    SUBCASE("pixels of 32 bits, blue first, in rows with room after them") {
        const auto texture = plain_texture(2, 2, 4, {16, 8, 0, 24}, {8, 8, 8, 8}, 11,
                                           {3, 2, 1, 4, 7, 6, 5, 8, 99, 99, 99, 13, 12, 11, 14, 17, 16, 15, 18});
        CHECK(texture.has_pixels());
        CHECK(texture.has_alpha());
        CHECK(texture.rgba() == bytes_of({1, 2, 3, 4, 5, 6, 7, 8, 11, 12, 13, 14, 15, 16, 17, 18}));
    }
    SUBCASE("pixels of 16 bits are widened to the nearest of 0 to 255") {
        const auto pixel = [](unsigned red, unsigned green, unsigned blue) {
            const unsigned value = red | green << 5 | blue << 11;
            return std::array<std::uint8_t, 2>{static_cast<std::uint8_t>(value & 0xFF),
                                               static_cast<std::uint8_t>(value >> 8)};
        };
        const auto one = pixel(31, 0, 0);
        const auto other = pixel(3, 33, 16);
        const auto last = pixel(0, 63, 31);
        const auto texture = plain_texture(3, 1, 2, {0, 5, 11, 0}, {5, 6, 5, 0}, 6,
                                           {one[0], one[1], other[0], other[1], last[0], last[1]});
        CHECK(!texture.has_alpha());
        CHECK(texture.rgba() == bytes_of({255, 0, 0, 255, 25, 134, 132, 255, 0, 255, 255, 255}));
    }
    SUBCASE("alpha of one bit") {
        const auto texture = plain_texture(2, 1, 2, {10, 5, 0, 15}, {5, 5, 5, 1}, 4, {0x1F, 0x80, 0x00, 0x7C});
        CHECK(texture.has_alpha());
        CHECK(texture.rgba() == bytes_of({0, 0, 255, 255, 255, 0, 0, 0}));
    }
    SUBCASE("a packed texture has alpha if its kind or its layout says so") {
        const auto picture = test_picture(64, 32);
        for (const std::int32_t sub_format : {0, 1, 4, 5}) {
            for (const bool alpha_in_layout : {false, true}) {
                CAPTURE(sub_format);
                CAPTURE(alpha_in_layout);
                Gr2Scene::Texture texture;
                texture.width = 64;
                texture.height = 32;
                texture.encoding = Gr2Scene::Texture::bink_encoding;
                texture.sub_format = sub_format;
                texture.bytes_per_pixel = alpha_in_layout ? 4 : 3;
                texture.component_shifts = {0, 8, 16, alpha_in_layout ? 24 : 0};
                texture.component_bits = {8, 8, 8, alpha_in_layout ? 8 : 0};
                const bool has_alpha = alpha_in_layout || (sub_format & 1) != 0;
                const std::uint32_t flags = static_cast<std::uint32_t>(sub_format) | (has_alpha ? 1u : 0u);
                texture.mip_levels.emplace_back().pixels = gr2_packer::pack_bink_picture(picture, 64, 32, flags);

                CHECK(texture.has_alpha() == has_alpha);
                const auto pixels = texture.rgba();
                REQUIRE(pixels.size() == picture.size());
                CHECK(largest_difference(picture, pixels, has_alpha ? 4 : 3) <= 3);
                CHECK((has_alpha || pixels[3] == std::byte{0xFF}));
            }
        }
    }
    SUBCASE("what cannot be a picture is refused") {
        const std::vector<std::uint8_t> pixels(16, 7);
        const auto refused = [](const Gr2Scene::Texture& texture, const char* why) {
            CHECK_THROWS_WITH_AS(texture.rgba(), why, FormatError);
        };
        auto sound = plain_texture(2, 2, 4, {0, 8, 16, 24}, {8, 8, 8, 8}, 8, pixels);
        CHECK(sound.rgba().size() == 16);

        auto named_only = sound;
        named_only.mip_levels.clear();
        CHECK(!named_only.has_pixels());
        refused(named_only, "gr2: a texture without pixels");

        auto other_packing = sound;
        other_packing.encoding = 2;
        refused(other_packing, "gr2: a texture packed in a way the reader does not know");

        refused(plain_texture(2, 2, 4, {0, 8, 16, 24}, {8, 8, 8, 8}, 7, pixels),
                "gr2: a texture with too few bytes for its pixels");
        refused(plain_texture(2, 3, 4, {0, 8, 16, 24}, {8, 8, 8, 8}, 8, pixels),
                "gr2: a texture with too few bytes for its pixels");
        refused(plain_texture(2, 2, 4, {0, 8, 16, 24}, {8, 8, 8, 8}, 9, pixels),
                "gr2: a texture with too few bytes for its pixels");
        refused(plain_texture(2, 2, 5, {0, 8, 16, 24}, {8, 8, 8, 8}, 10, pixels),
                "gr2: a texture with pixels of a size the reader does not know");
        refused(plain_texture(2, 2, 2, {0, 5, 11, 16}, {5, 6, 5, 1}, 4, pixels),
                "gr2: a texture with colours outside its pixels");
        refused(plain_texture(2, 2, 4, {0, 8, -1, 24}, {8, 8, 8, 8}, 8, pixels),
                "gr2: a texture with colours outside its pixels");
    }
}

TEST_CASE("Gr2Scene::Texture is known by its file's name without the folders") {
    Gr2Scene::Texture texture;
    texture.file = "d:\\art\\props/fence\\MASK_wire.tif";
    CHECK(texture.name() == "MASK_wire.tif");
    texture.file = "art\\props/ALPH_veil.tga";
    CHECK(texture.name() == "ALPH_veil.tga");
    texture.file = "stone.bmp";
    CHECK(texture.name() == "stone.bmp");
    texture.file = "art/props/";
    CHECK(texture.name().empty());
    texture.file.clear();
    CHECK(texture.name().empty());
}

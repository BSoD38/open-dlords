#include "byte_builder.h"
#include "engine/formats/byte_reader.h"
#include "engine/formats/mip_levels.h"
#include "engine/formats/image.h"
#include "engine/formats/rgb565.h"
#include "engine/ui/art.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <initializer_list>
#include <span>
#include <vector>

using namespace odl::formats;

namespace {

std::vector<std::byte> pixels(std::initializer_list<std::uint8_t> values) {
    std::vector<std::byte> bytes;
    for (const auto value : values) {
        bytes.push_back(std::byte{value});
    }
    return bytes;
}

// `rows` are as the file stores them, each padded to four bytes for a 24-bit BMP.
std::vector<std::byte> bmp(std::int32_t width, std::int32_t height, int bits, std::initializer_list<std::uint8_t> rows,
                           std::uint32_t compression = 0, std::uint32_t header_size = 40,
                           std::uint32_t palette_colours = 0) {
    ByteBuilder file;
    file.text("BM").u32(0).u32(0).u32(14 + header_size + palette_colours * 4);
    file.u32(header_size).i32(width).i32(height).u16(1).u16(static_cast<std::uint16_t>(bits)).u32(compression);
    file.fill(header_size - 20, 0);
    file.fill(palette_colours * 4, 0xEE);
    for (const auto value : rows) {
        file.fill(1, value);
    }
    return file.bytes;
}

std::vector<std::byte> tga(std::uint32_t width, std::uint32_t height, int bits, std::uint8_t descriptor,
                           std::initializer_list<std::uint8_t> rows, std::uint8_t kind = 2, std::uint8_t id_length = 0) {
    ByteBuilder file;
    file.fill(1, id_length).fill(1, 0).fill(1, kind).fill(5, 0).fill(4, 0);
    file.u16(static_cast<std::uint16_t>(width)).u16(static_cast<std::uint16_t>(height));
    file.u8(static_cast<std::uint8_t>(bits)).u8(descriptor);
    file.fill(id_length, 0x55);
    for (const auto value : rows) {
        file.fill(1, value);
    }
    return file.bytes;
}

std::uint32_t big_endian(std::span<const std::byte> bytes, std::size_t at) {
    return std::to_integer<std::uint32_t>(bytes[at]) << 24 | std::to_integer<std::uint32_t>(bytes[at + 1]) << 16 |
           std::to_integer<std::uint32_t>(bytes[at + 2]) << 8 | std::to_integer<std::uint32_t>(bytes[at + 3]);
}

std::uint32_t crc_of(std::span<const std::byte> bytes) {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (const auto byte : bytes) {
        crc ^= std::to_integer<std::uint32_t>(byte);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ ((crc & 1u) != 0 ? 0xEDB88320u : 0u);
        }
    }
    return ~crc;
}

struct Chunk {
    std::string kind;
    std::vector<std::byte> body;
};

// Splits a PNG into its chunks, checking the CRC of each.
std::vector<Chunk> chunks_of(std::span<const std::byte> png) {
    const auto signature = pixels({0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'});
    REQUIRE(png.size() >= signature.size());
    REQUIRE(std::equal(signature.begin(), signature.end(), png.begin()));
    std::vector<Chunk> chunks;
    std::size_t at = signature.size();
    while (at < png.size()) {
        REQUIRE(png.size() - at >= 12);
        const std::size_t length = big_endian(png, at);
        REQUIRE(png.size() - at - 12 >= length);
        Chunk chunk;
        for (std::size_t i = 0; i < 4; ++i) {
            chunk.kind += std::to_integer<char>(png[at + 4 + i]);
        }
        chunk.body.assign(png.begin() + static_cast<std::ptrdiff_t>(at + 8),
                          png.begin() + static_cast<std::ptrdiff_t>(at + 8 + length));
        CHECK(big_endian(png, at + 8 + length) == crc_of(png.subspan(at + 4, 4 + length)));
        chunks.push_back(std::move(chunk));
        at += 12 + length;
    }
    return chunks;
}

// Unpacks a zlib stream of stored (uncompressed) blocks, checking its Adler-32 checksum.
std::vector<std::byte> stored(std::span<const std::byte> stream) {
    REQUIRE(stream.size() >= 6);
    const auto header = std::to_integer<unsigned>(stream[0]) << 8 | std::to_integer<unsigned>(stream[1]);
    CHECK((std::to_integer<unsigned>(stream[0]) & 0x0Fu) == 8);
    CHECK(header % 31 == 0);
    std::vector<std::byte> out;
    std::size_t at = 2;
    for (bool last = false; !last;) {
        REQUIRE(stream.size() - at >= 5);
        const auto first = std::to_integer<unsigned>(stream[at]);
        REQUIRE((first & 0x06u) == 0);
        last = (first & 1u) != 0;
        const auto length = std::to_integer<unsigned>(stream[at + 1]) | std::to_integer<unsigned>(stream[at + 2]) << 8;
        const auto inverse = std::to_integer<unsigned>(stream[at + 3]) | std::to_integer<unsigned>(stream[at + 4]) << 8;
        REQUIRE((length ^ inverse) == 0xFFFFu);
        REQUIRE(stream.size() - at - 5 >= length);
        out.insert(out.end(), stream.begin() + static_cast<std::ptrdiff_t>(at + 5),
                   stream.begin() + static_cast<std::ptrdiff_t>(at + 5 + length));
        at += 5 + length;
    }
    REQUIRE(stream.size() - at == 4);
    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (const auto byte : out) {
        a = (a + std::to_integer<std::uint32_t>(byte)) % 65521u;
        b = (b + a) % 65521u;
    }
    CHECK(big_endian(stream, at) == (b << 16 | a));
    return out;
}

} // namespace

TEST_CASE("read_bmp gives the rows from the top, red first") {
    SUBCASE("24 bits, bottom-up rows, padded to four bytes") {
        const auto image = read_bmp(bmp(3, 2, 24, {// lower row: blue, green, red
                                                      1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 0, 0,
                                                      // upper row
                                                      11, 12, 13, 14, 15, 16, 17, 18, 19, 0, 0, 0}));
        CHECK(image.width == 3);
        CHECK(image.height == 2);
        CHECK(!image.has_alpha);
        CHECK(image.rgba == pixels({13, 12, 11, 255, 16, 15, 14, 255, 19, 18, 17, 255,
                                    3,  2,  1,  255, 6,  5,  4,  255, 9,  8,  7,  255}));
    }
    SUBCASE("a negative height puts the first row at the top") {
        const auto image = read_bmp(bmp(1, -2, 24, {1, 2, 3, 0, 4, 5, 6, 0}));
        CHECK(image.height == 2);
        CHECK(image.rgba == pixels({3, 2, 1, 255, 6, 5, 4, 255}));
    }
    SUBCASE("the fourth byte of 32 bits is not an alpha") {
        const auto image = read_bmp(bmp(2, 1, 32, {1, 2, 3, 0, 4, 5, 6, 77}));
        CHECK(!image.has_alpha);
        CHECK(image.rgba == pixels({3, 2, 1, 255, 6, 5, 4, 255}));
    }
    SUBCASE("a longer header") {
        const auto image = read_bmp(bmp(1, 1, 24, {1, 2, 3, 0}, 0, 124));
        CHECK(image.rgba == pixels({3, 2, 1, 255}));
    }
}

TEST_CASE("read_bmp_with_alpha takes the fourth byte for alpha unless no pixel has any") {
    SUBCASE("one pixel with alpha gives every pixel its own") {
        const auto image = read_bmp_with_alpha(bmp(2, 2, 32, {1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 9, 77, 10, 11, 12, 0}));
        CHECK(image.has_alpha);
        CHECK(image.rgba == pixels({9, 8, 7, 77, 12, 11, 10, 0, 3, 2, 1, 0, 6, 5, 4, 0}));
    }
    SUBCASE("no pixel with alpha leaves the image without") {
        const auto image = read_bmp_with_alpha(bmp(2, 1, 32, {1, 2, 3, 0, 4, 5, 6, 0}));
        CHECK(!image.has_alpha);
        CHECK(image.rgba == pixels({3, 2, 1, 255, 6, 5, 4, 255}));
    }
    SUBCASE("24 bits have none") {
        const auto file = bmp(1, 1, 24, {1, 2, 3, 0});
        CHECK(read_bmp_with_alpha(file) == read_bmp(file));
    }
    CHECK_THROWS_WITH_AS(read_bmp_with_alpha(bmp(1, 1, 8, {1, 0, 0, 0})), "bmp: a kind the reader does not know",
                         FormatError);
}

TEST_CASE("read_indexed_bmp gives the palette indices of the pixels by rows from the top, without the palette") {
    SUBCASE("bottom-up rows, padded to four bytes, after a palette") {
        const auto image = read_indexed_bmp(bmp(3, 2, 8, {1, 2, 3, 0, 4, 5, 6, 0}, 0, 40, 256));
        CHECK(image.width == 3);
        CHECK(image.height == 2);
        CHECK(image.indices == std::vector<std::uint8_t>{4, 5, 6, 1, 2, 3});
    }
    SUBCASE("a negative height puts the first row at the top") {
        const auto image = read_indexed_bmp(bmp(1, -2, 8, {200, 0, 0, 0, 7, 0, 0, 0}));
        CHECK(image.indices == std::vector<std::uint8_t>{200, 7});
    }
    SUBCASE("only the padding after the last row can be missing") {
        const auto good = bmp(1, 2, 8, {1, 0, 0, 0, 2, 0, 0, 0}, 0, 40, 2);
        CHECK(read_indexed_bmp(std::span(good).first(good.size() - 3)) == read_indexed_bmp(good));
        CHECK_THROWS_AS(read_indexed_bmp(std::span(good).first(good.size() - 4)), FormatError);
    }
    CHECK_THROWS_WITH_AS(read_indexed_bmp(bmp(1, 1, 24, {1, 2, 3, 0})), "bmp: a kind the reader does not know",
                         FormatError);
    CHECK_THROWS_WITH_AS(read_indexed_bmp(bmp(1, 1, 8, {1, 0, 0, 0}, 1)), "bmp: a kind the reader does not know",
                         FormatError);
    CHECK_THROWS_WITH_AS(read_indexed_bmp(bmp(0, 1, 8, {})), "bmp: implausible dimensions", FormatError);
}

TEST_CASE("read_bmp refuses what it cannot read") {
    const auto good = bmp(2, 2, 24, {1, 2, 3, 4, 5, 6, 0, 0, 7, 8, 9, 10, 11, 12, 0, 0});
    CHECK_NOTHROW(read_bmp(good));
    // Only the padding after the last row can be missing.
    constexpr std::size_t padding = 2;
    for (std::size_t length = 0; length < good.size(); ++length) {
        CAPTURE(length);
        if (length < good.size() - padding) {
            CHECK_THROWS_AS(read_bmp(std::span(good).first(length)), FormatError);
        } else {
            CHECK(read_bmp(std::span(good).first(length)) == read_bmp(good));
        }
    }
    auto other = good;
    other[0] = std::byte{'X'};
    CHECK_THROWS_WITH_AS(read_bmp(other), "bmp: bad magic", FormatError);
    CHECK_THROWS_WITH_AS(read_bmp(bmp(1, 1, 8, {1, 0, 0, 0})), "bmp: a kind the reader does not know", FormatError);
    CHECK_THROWS_WITH_AS(read_bmp(bmp(1, 1, 24, {1, 2, 3, 0}, 1)), "bmp: a kind the reader does not know", FormatError);
    CHECK_THROWS_WITH_AS(read_bmp(bmp(0, 1, 24, {})), "bmp: implausible dimensions", FormatError);
    CHECK_THROWS_WITH_AS(read_bmp(bmp(1, 0, 24, {})), "bmp: implausible dimensions", FormatError);
    CHECK_THROWS_WITH_AS(read_bmp(bmp(-1, 1, 24, {})), "bmp: implausible dimensions", FormatError);
    CHECK_THROWS_WITH_AS(read_bmp(bmp(static_cast<std::int32_t>(Image::max_dimension) + 1, 1, 24, {})),
                         "bmp: implausible dimensions", FormatError);
}

TEST_CASE("read_tga gives the rows from the top, red first") {
    SUBCASE("32 bits with alpha, bottom-up rows") {
        const auto image = read_tga(tga(2, 2, 32, 8, {1, 2, 3, 4, 5, 6, 7, 8, 11, 12, 13, 14, 15, 16, 17, 18}));
        CHECK(image.width == 2);
        CHECK(image.height == 2);
        CHECK(image.has_alpha);
        CHECK(image.rgba == pixels({13, 12, 11, 14, 17, 16, 15, 18, 3, 2, 1, 4, 7, 6, 5, 8}));
    }
    SUBCASE("top-down rows") {
        const auto image = read_tga(tga(1, 2, 32, 0x28, {1, 2, 3, 4, 5, 6, 7, 8}));
        CHECK(image.rgba == pixels({3, 2, 1, 4, 7, 6, 5, 8}));
    }
    SUBCASE("32 bits that the file says hold no alpha") {
        const auto image = read_tga(tga(1, 1, 32, 0, {1, 2, 3, 4}));
        CHECK(!image.has_alpha);
        CHECK(image.rgba == pixels({3, 2, 1, 255}));
    }
    SUBCASE("24 bits, after the file's image ID field") {
        const auto image = read_tga(tga(2, 1, 24, 0, {1, 2, 3, 4, 5, 6}, 2, 5));
        CHECK(!image.has_alpha);
        CHECK(image.rgba == pixels({3, 2, 1, 255, 6, 5, 4, 255}));
    }
}

TEST_CASE("read_tga refuses what it cannot read") {
    const auto good = tga(2, 2, 24, 0, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12});
    CHECK_NOTHROW(read_tga(good));
    for (std::size_t length = 0; length < good.size(); ++length) {
        CAPTURE(length);
        CHECK_THROWS_AS(read_tga(std::span(good).first(length)), FormatError);
    }
    CHECK_THROWS_WITH_AS(read_tga(tga(1, 1, 24, 0, {1, 2, 3}, 10)), "tga: a kind the reader does not know", FormatError);
    CHECK_THROWS_WITH_AS(read_tga(tga(1, 1, 16, 0, {1, 2})), "tga: a kind the reader does not know", FormatError);
    CHECK_THROWS_WITH_AS(read_tga(tga(1, 1, 24, 0x10, {1, 2, 3})), "tga: a kind the reader does not know", FormatError);
    CHECK_THROWS_WITH_AS(read_tga(tga(0, 1, 24, 0, {})), "tga: implausible dimensions", FormatError);
    CHECK_THROWS_WITH_AS(read_tga(tga(1, 0, 24, 0, {})), "tga: implausible dimensions", FormatError);
    CHECK_THROWS_WITH_AS(read_tga(tga(Image::max_dimension + 1, 1, 24, 0, {})), "tga: implausible dimensions",
                         FormatError);
}

TEST_CASE("read_image tells a BMP from a TGA") {
    CHECK(read_image(bmp(1, 1, 24, {1, 2, 3, 0})).rgba == pixels({3, 2, 1, 255}));
    CHECK(read_image(tga(1, 1, 24, 0, {4, 5, 6})).rgba == pixels({6, 5, 4, 255}));
    CHECK_THROWS_AS(read_image({}), FormatError);
}

TEST_CASE("encode_bmp writes an image that read_bmp gives back") {
    for (const std::uint32_t width : {1U, 2U, 3U, 4U}) {
        CAPTURE(width);
        Image image{width, 2, false, {}};
        for (std::uint32_t i = 0; i < width * 2; ++i) {
            const auto pixel = pixels({static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(100 + i), 200, 255});
            image.rgba.insert(image.rgba.end(), pixel.begin(), pixel.end());
        }
        const auto file = encode_bmp(image);
        CHECK(read_bmp(file) == image);
        CHECK(ByteReader(std::span(file).subspan(2)).read<std::uint32_t>() == file.size());
    }
    CHECK_THROWS_AS(encode_bmp({}), FormatError);
    CHECK_THROWS_AS(encode_bmp({2, 2, false, pixels({1, 2, 3, 255})}), FormatError);
}

TEST_CASE("encode_png writes an image that any decoder accepts") {
    SUBCASE("with alpha") {
        const Image image{2, 2, true, pixels({1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16})};
        const auto chunks = chunks_of(encode_png(image));
        REQUIRE(chunks.size() == 3);
        CHECK(chunks[0].kind == "IHDR");
        CHECK(chunks[0].body == pixels({0, 0, 0, 2, 0, 0, 0, 2, 8, 6, 0, 0, 0}));
        CHECK(chunks[1].kind == "IDAT");
        CHECK(stored(chunks[1].body) == pixels({0, 1, 2, 3, 4, 5, 6, 7, 8, 0, 9, 10, 11, 12, 13, 14, 15, 16}));
        CHECK(chunks[2].kind == "IEND");
        CHECK(chunks[2].body.empty());
    }
    SUBCASE("without alpha") {
        const Image image{1, 2, false, pixels({1, 2, 3, 255, 5, 6, 7, 255})};
        const auto chunks = chunks_of(encode_png(image));
        REQUIRE(chunks.size() == 3);
        CHECK(chunks[0].body == pixels({0, 0, 0, 1, 0, 0, 0, 2, 8, 2, 0, 0, 0}));
        CHECK(stored(chunks[1].body) == pixels({0, 1, 2, 3, 0, 5, 6, 7}));
    }
    SUBCASE("more bytes than one stored block holds") {
        Image image{200, 100, true, {}};
        for (std::size_t i = 0; i < 200 * 100 * 4; ++i) {
            image.rgba.push_back(static_cast<std::byte>(i * 7 % 251));
        }
        const auto chunks = chunks_of(encode_png(image));
        REQUIRE(chunks.size() == 3);
        const auto rows = stored(chunks[1].body);
        REQUIRE(rows.size() == 100 * (1 + 200 * 4));
        for (std::size_t y = 0; y < 100; ++y) {
            CAPTURE(y);
            const auto row = std::span(rows).subspan(y * 801, 801);
            CHECK(row[0] == std::byte{0});
            CHECK(std::equal(row.begin() + 1, row.end(), image.rgba.begin() + static_cast<std::ptrdiff_t>(y * 800)));
        }
    }
    SUBCASE("an image whose pixels do not match its dimensions is refused") {
        CHECK_THROWS_WITH_AS(encode_png(Image{2, 2, true, pixels({1, 2, 3, 4})}),
                             "png: an image whose size and pixels do not fit", FormatError);
        CHECK_THROWS_AS(encode_png(Image{}), FormatError);
    }
}

TEST_CASE("mip_levels builds the mip chain of an image down to one pixel") {
    const auto image = [](std::uint32_t width, std::uint32_t height, std::initializer_list<std::uint8_t> rgba) {
        return Image{width, height, true, pixels(rgba)};
    };
    const auto levels = mip_levels(image(4, 2, {0,   0,  0, 255, 100, 10, 0, 255, 40, 0, 0, 0,   40, 0, 0, 0,
                                                200, 20, 1, 255, 100, 10, 2, 255, 40, 0, 0, 255, 41, 0, 0, 255}));
    REQUIRE(levels.size() == 3);
    CHECK(levels[0].width == 4);
    CHECK(levels[1] == image(2, 1, {100, 10, 1, 255, 40, 0, 0, 128}));
    CHECK(levels[2] == image(1, 1, {70, 5, 1, 192}));

    const auto uneven = mip_levels(image(1, 3, {10, 0, 0, 255, 20, 0, 0, 255, 90, 0, 0, 255}));
    REQUIRE(uneven.size() == 2);
    CHECK(uneven[1].width == 1);
    CHECK(uneven[1].height == 1);
    CHECK(mip_levels(image(1, 1, {1, 2, 3, 4})).size() == 1);
}

TEST_CASE("alpha_tested_mip_levels preserves the alpha-test coverage of an image in its smaller mip levels") {
    const auto image = [](std::uint32_t width, std::uint32_t height, std::initializer_list<std::uint8_t> rgba) {
        return Image{width, height, true, pixels(rgba)};
    };
    // One colour, with these alphas in a row.
    const auto row = [](std::initializer_list<std::uint8_t> alphas) {
        Image made{static_cast<std::uint32_t>(alphas.size()), 1, true, {}};
        for (const auto alpha : alphas) {
            for (const std::uint8_t part : {std::uint8_t{10}, std::uint8_t{20}, std::uint8_t{30}, alpha}) {
                made.rgba.push_back(std::byte{part});
            }
        }
        return made;
    };
    const auto alphas_of = [](const Image& level) {
        std::vector<int> alphas;
        for (std::size_t pixel = 0; pixel < level.rgba.size() / 4; ++pixel) {
            alphas.push_back(std::to_integer<int>(level.rgba[pixel * 4 + 3]));
        }
        return alphas;
    };

    SUBCASE("a level's colour is weighted by alpha, and it is transparent once less than half a pixel would be drawn") {
        const auto base = image(4, 2, {255, 0, 0, 255, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0,
                                       255, 0, 0, 255, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0});
        const auto levels = alpha_tested_mip_levels(base, 40);
        REQUIRE(levels.size() == 3);
        CHECK(levels[0].width == 4);
        CHECK(levels[1] == image(2, 1, {255, 0, 0, 128, 0, 255, 0, 0}));
        CHECK(levels[2] == image(1, 1, {255, 0, 0, 0}));
    }
    SUBCASE("a level with too much coverage has its alpha scaled down, half way to too little coverage") {
        // Of the 4 pixels below, 128 and 45 would both pass the alpha test, but only a quarter of the image passes
        // it.
        const auto levels = alpha_tested_mip_levels(row({255, 0, 90, 0, 0, 0, 0, 0}), 40);
        REQUIRE(levels.size() == 4);
        CHECK(alphas_of(levels[1]) == std::vector<int>{76, 27, 0, 0});
        CHECK(alphas_of(levels[2]) == std::vector<int>{87, 0});
        CHECK(alphas_of(levels[3]) == std::vector<int>{0});
        CHECK(levels[1].rgba[0] == std::byte{10});
        CHECK(levels[1].rgba[13] == std::byte{20});
    }
    SUBCASE("a level with too little coverage has more alpha, twice what draws it when no other pixel can be drawn") {
        const auto levels = alpha_tested_mip_levels(row({60, 0, 0, 0}), 40);
        REQUIRE(levels.size() == 3);
        CHECK(alphas_of(levels[1]) == std::vector<int>{79, 0});
        CHECK(alphas_of(levels[2]) == std::vector<int>{0});
    }
    SUBCASE("a pixel passes the alpha test from the reference up") {
        CHECK(alphas_of(alpha_tested_mip_levels(row({40, 39}), 40).at(1)) == std::vector<int>{40});
        CHECK(alphas_of(alpha_tested_mip_levels(row({40, 39}), 41).at(1)) == std::vector<int>{0});
    }
    SUBCASE("an image drawn everywhere has the plain mip levels, and one drawn nowhere transparent ones") {
        const auto drawn_everywhere = image(2, 2, {10, 0, 0, 255, 20, 0, 0, 255, 30, 0, 0, 255, 41, 0, 0, 255});
        CHECK(alpha_tested_mip_levels(drawn_everywhere, 40) == mip_levels(drawn_everywhere));
        CHECK(alphas_of(alpha_tested_mip_levels(row({39, 39, 39, 39}), 40).at(1)) == std::vector<int>{0, 0});
        CHECK(alpha_tested_mip_levels(image(1, 1, {1, 2, 3, 4}), 40).size() == 1);
        CHECK(alpha_tested_mip_levels(Image{}, 40) == std::vector<Image>{Image{}});
    }
}

TEST_CASE("rgb888_to_rgb565 is the nearest 16-bit colour, and round-trips what rgb565_to_rgb888 expanded") {
    CHECK(rgb888_to_rgb565(255, 255, 255) == 0xFFFF);
    CHECK(rgb888_to_rgb565(0, 0, 0) == 0x0000);
    CHECK(rgb888_to_rgb565(255, 0, 0) == 0xF800);
    CHECK(rgb888_to_rgb565(0, 255, 0) == 0x07E0);
    CHECK(rgb888_to_rgb565(0, 0, 255) == 0x001F);
    CHECK(rgb888_to_rgb565(4, 2, 4) == 0x0000);
    CHECK(rgb888_to_rgb565(5, 3, 5) == 0x0821);
    for (std::uint32_t pixel = 0; pixel <= 0xFFFF; ++pixel) {
        const auto rgb = rgb565_to_rgb888(static_cast<std::uint16_t>(pixel));
        REQUIRE(rgb888_to_rgb565(rgb[0], rgb[1], rgb[2]) == pixel);
    }
}

TEST_CASE("a bitmap of the interface is read as a texture whose colours are multiplied by their alpha") {
    using odl::ui::read_art;
    using odl::ui::Transparency;
    // Blue, green and red: a pixel of pure green, then one that is nearly so, then the padding of the row.
    const auto image_24_bit = bmp(2, 1, 24, {0, 255, 0, 1, 255, 0, 0, 0});
    // Blue, green, red and alpha: an opaque pixel, one that is half transparent, and one that shows nothing.
    const auto image_32_bit = bmp(3, 1, 32, {10, 20, 30, 255, 100, 200, 255, 128, 9, 9, 9, 0});
    SUBCASE("whole, when nothing of it is transparent") {
        const auto image = read_art(image_24_bit, Transparency::Opaque);
        CHECK(image.width == 2);
        CHECK(image.height == 1);
        CHECK(!image.has_alpha);
        CHECK(image.rgba == pixels({0, 255, 0, 255, 0, 255, 1, 255}));
        CHECK(read_art(image_32_bit, Transparency::Opaque).rgba ==
              pixels({30, 20, 10, 255, 255, 200, 100, 255, 9, 9, 9, 255}));
    }
    SUBCASE("without its pixels of pure green, when green is its key") {
        const auto image = read_art(image_24_bit, Transparency::GreenKey);
        CHECK(image.has_alpha);
        CHECK(image.rgba == pixels({0, 0, 0, 0, 0, 255, 1, 255}));
        CHECK(!read_art(bmp(1, 1, 24, {0, 254, 0, 0}), Transparency::GreenKey).has_alpha);
    }
    SUBCASE("by the fourth byte of each pixel, when it has an alpha channel") {
        const auto image = read_art(image_32_bit, Transparency::Alpha);
        CHECK(image.has_alpha);
        CHECK(image.rgba == pixels({30, 20, 10, 255, 128, 100, 50, 128, 0, 0, 0, 0}));
    }
    SUBCASE("and not at all when it is no bitmap of 24 or 32 bits") {
        CHECK_THROWS_AS(read_art(pixels({'B', 'M', 0}), Transparency::Opaque), FormatError);
        CHECK_THROWS_AS(read_art(bmp(1, 1, 8, {7, 0, 0, 0}), Transparency::GreenKey), FormatError);
    }
}

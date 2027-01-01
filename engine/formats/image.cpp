#include "engine/formats/image.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/crc32.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <string_view>

namespace odl::formats {

namespace {

constexpr std::byte opaque{0xFF};

Image empty_image(std::int64_t width, std::int64_t height, bool has_alpha, const char* what) {
    if (width <= 0 || height <= 0 || width > Image::max_dimension || height > Image::max_dimension) {
        throw FormatError(what);
    }
    Image image;
    image.width = static_cast<std::uint32_t>(width);
    image.height = static_cast<std::uint32_t>(height);
    image.has_alpha = has_alpha;
    image.rgba.resize(std::size_t{image.width} * image.height * 4);
    return image;
}

// Rows of blue, green, red and perhaps a fourth byte, each row `stride` bytes after the one before.
void copy_rows(Image& image, std::span<const std::byte> rows, std::size_t stride, std::size_t bytes_per_pixel,
               bool bottom_up) {
    for (std::uint32_t y = 0; y < image.height; ++y) {
        const auto row = rows.subspan(std::size_t{bottom_up ? image.height - 1 - y : y} * stride);
        auto out = image.rgba.begin() + static_cast<std::ptrdiff_t>(std::size_t{y} * image.width * 4);
        for (std::uint32_t x = 0; x < image.width; ++x) {
            const auto pixel = row.subspan(x * bytes_per_pixel);
            *out++ = pixel[2];
            *out++ = pixel[1];
            *out++ = pixel[0];
            *out++ = image.has_alpha ? pixel[3] : opaque;
        }
    }
}

void check_size_of(const Image& image, const char* what) {
    if (image.width == 0 || image.height == 0 || image.width > Image::max_dimension ||
        image.height > Image::max_dimension || image.rgba.size() != std::size_t{image.width} * image.height * 4) {
        throw FormatError(what);
    }
}

std::uint32_t adler32(std::span<const std::byte> bytes) {
    constexpr std::uint32_t modulus = 65521;
    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (const std::byte byte : bytes) {
        a = (a + std::to_integer<std::uint32_t>(byte)) % modulus;
        b = (b + a) % modulus;
    }
    return b << 16 | a;
}

void append_big_endian(std::vector<std::byte>& out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        out.push_back(static_cast<std::byte>((value >> shift) & 0xFF));
    }
}

void append_chunk(std::vector<std::byte>& png, std::string_view type, std::span<const std::byte> data) {
    append_big_endian(png, static_cast<std::uint32_t>(data.size()));
    const auto start = png.size();
    for (const char c : type) {
        png.push_back(static_cast<std::byte>(c));
    }
    png.insert(png.end(), data.begin(), data.end());
    append_big_endian(png, crc32(std::span(png).subspan(start)));
}

// A zlib stream of stored blocks.
std::vector<std::byte> stored(std::span<const std::byte> bytes) {
    constexpr std::size_t max_block = 0xFFFF;
    std::vector<std::byte> stream{std::byte{0x78}, std::byte{0x01}};
    std::size_t done = 0;
    do {
        const auto length = std::min(bytes.size() - done, max_block);
        const bool last = done + length == bytes.size();
        stream.push_back(last ? std::byte{1} : std::byte{0});
        stream.push_back(static_cast<std::byte>(length & 0xFF));
        stream.push_back(static_cast<std::byte>(length >> 8));
        stream.push_back(static_cast<std::byte>(~length & 0xFF));
        stream.push_back(static_cast<std::byte>((~length >> 8) & 0xFF));
        const auto block = bytes.subspan(done, length);
        stream.insert(stream.end(), block.begin(), block.end());
        done += length;
    } while (done < bytes.size());
    append_big_endian(stream, adler32(bytes));
    return stream;
}

struct BmpRows {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::size_t bytes_per_pixel = 0;
    std::size_t stride = 0;
    bool bottom_up = false;
    std::span<const std::byte> rows;
};

BmpRows bmp_rows(std::span<const std::byte> file, std::initializer_list<std::uint16_t> depths) {
    constexpr std::uint32_t info_header_size = 40;
    ByteReader reader(file);
    if (reader.read<std::uint8_t>() != 'B' || reader.read<std::uint8_t>() != 'M') {
        throw FormatError("bmp: bad magic");
    }
    reader.seek(10);
    const auto pixels_at = reader.read<std::uint32_t>();
    const auto header_size = reader.read<std::uint32_t>();
    const auto width = reader.read<std::int32_t>();
    const auto height = reader.read<std::int32_t>();
    reader.read<std::uint16_t>();
    const auto bits = reader.read<std::uint16_t>();
    const auto compression = reader.read<std::uint32_t>();
    const bool known_depth = std::find(depths.begin(), depths.end(), bits) != depths.end();
    if (header_size < info_header_size || compression != 0 || !known_depth) {
        throw FormatError("bmp: a kind the reader does not know");
    }
    BmpRows bmp;
    bmp.bottom_up = height > 0;
    const std::int64_t rows = bmp.bottom_up ? height : -std::int64_t{height};
    constexpr std::int64_t max_dimension = Image::max_dimension;
    if (width <= 0 || rows <= 0 || width > max_dimension || rows > max_dimension) {
        throw FormatError("bmp: implausible dimensions");
    }
    bmp.width = static_cast<std::uint32_t>(width);
    bmp.height = static_cast<std::uint32_t>(rows);
    bmp.bytes_per_pixel = bits / 8;
    bmp.stride = (bmp.width * bmp.bytes_per_pixel + 3) / 4 * 4;
    // The padding after the last row may be missing.
    bmp.rows = reader.slice(pixels_at, bmp.stride * (bmp.height - 1) + bmp.width * bmp.bytes_per_pixel);
    return bmp;
}

Image true_colour_bmp(std::span<const std::byte> file, bool with_alpha) {
    const auto bmp = bmp_rows(file, {24, 32});
    bool has_alpha = false;
    if (with_alpha && bmp.bytes_per_pixel == 4) {
        for (std::uint32_t y = 0; y < bmp.height && !has_alpha; ++y) {
            const auto row = bmp.rows.subspan(std::size_t{y} * bmp.stride);
            for (std::uint32_t x = 0; x < bmp.width && !has_alpha; ++x) {
                has_alpha = row[std::size_t{x} * 4 + 3] != std::byte{0};
            }
        }
    }
    auto image = empty_image(bmp.width, bmp.height, has_alpha, "bmp: implausible dimensions");
    copy_rows(image, bmp.rows, bmp.stride, bmp.bytes_per_pixel, bmp.bottom_up);
    return image;
}

} // namespace

Image read_bmp(std::span<const std::byte> file) {
    return true_colour_bmp(file, false);
}

Image read_bmp_with_alpha(std::span<const std::byte> file) {
    return true_colour_bmp(file, true);
}

IndexedImage read_indexed_bmp(std::span<const std::byte> file) {
    const auto bmp = bmp_rows(file, {8});
    IndexedImage image;
    image.width = bmp.width;
    image.height = bmp.height;
    image.indices.reserve(std::size_t{bmp.width} * bmp.height);
    for (std::uint32_t y = 0; y < bmp.height; ++y) {
        const auto from_the_top = bmp.bottom_up ? bmp.height - 1 - y : y;
        const auto row = bmp.rows.subspan(std::size_t{from_the_top} * bmp.stride, bmp.width);
        for (const auto index : row) {
            image.indices.push_back(std::to_integer<std::uint8_t>(index));
        }
    }
    return image;
}

Image read_tga(std::span<const std::byte> file) {
    constexpr std::uint8_t true_colour = 2;
    constexpr std::uint8_t alpha_bits = 0x0F;
    constexpr std::uint8_t right_to_left = 0x10;
    constexpr std::uint8_t top_down = 0x20;
    ByteReader reader(file);
    const auto id_length = reader.read<std::uint8_t>();
    const auto colour_map = reader.read<std::uint8_t>();
    const auto kind = reader.read<std::uint8_t>();
    reader.seek(12);
    const auto width = reader.read<std::uint16_t>();
    const auto height = reader.read<std::uint16_t>();
    const auto bits = reader.read<std::uint8_t>();
    const auto descriptor = reader.read<std::uint8_t>();
    if (colour_map != 0 || kind != true_colour || (bits != 24 && bits != 32) || (descriptor & right_to_left) != 0) {
        throw FormatError("tga: a kind the reader does not know");
    }
    auto image = empty_image(width, height, bits == 32 && (descriptor & alpha_bits) != 0,
                             "tga: implausible dimensions");
    const std::size_t bytes_per_pixel = bits / 8;
    const std::size_t stride = image.width * bytes_per_pixel;
    reader.seek(reader.position() + id_length);
    copy_rows(image, reader.read_bytes(stride * image.height), stride, bytes_per_pixel, (descriptor & top_down) == 0);
    return image;
}

Image read_image(std::span<const std::byte> file) {
    const bool bmp = file.size() >= 2 && file[0] == std::byte{'B'} && file[1] == std::byte{'M'};
    return bmp ? read_bmp(file) : read_tga(file);
}

std::vector<std::byte> encode_bmp(const Image& image) {
    constexpr std::uint32_t info_header_size = 40;
    constexpr std::uint32_t pixels_at = 14 + info_header_size;
    constexpr std::uint32_t one_plane_of_24_bits = 24 << 16 | 1;
    check_size_of(image, "bmp: an image whose size and pixels do not fit");
    const std::uint32_t stride = (image.width * 3 + 3) / 4 * 4;
    const std::uint32_t size_of_rows = stride * image.height;
    std::vector<std::byte> bmp{std::byte{'B'}, std::byte{'M'}};
    bmp.reserve(pixels_at + size_of_rows);
    for (const auto value : {pixels_at + size_of_rows, 0U, pixels_at, info_header_size, image.width, image.height,
                             one_plane_of_24_bits, 0U, size_of_rows, 0U, 0U, 0U, 0U}) {
        for (int shift = 0; shift < 32; shift += 8) {
            bmp.push_back(static_cast<std::byte>((value >> shift) & 0xFF));
        }
    }
    for (std::size_t row = image.height; row-- > 0;) {
        for (std::size_t x = 0; x < image.width; ++x) {
            const auto* pixel = &image.rgba[(row * image.width + x) * 4];
            bmp.insert(bmp.end(), {pixel[2], pixel[1], pixel[0]});
        }
        bmp.resize((bmp.size() - pixels_at + 3) / 4 * 4 + pixels_at);
    }
    return bmp;
}

std::vector<std::byte> encode_png(const Image& image) {
    constexpr std::uint8_t rgb = 2;
    constexpr std::uint8_t rgb_alpha = 6;
    check_size_of(image, "png: an image whose size and pixels do not fit");
    std::vector<std::byte> png;
    for (const unsigned value : {0x89U, 0x50U, 0x4EU, 0x47U, 0x0DU, 0x0AU, 0x1AU, 0x0AU}) {
        png.push_back(static_cast<std::byte>(value));
    }
    std::vector<std::byte> header;
    append_big_endian(header, image.width);
    append_big_endian(header, image.height);
    header.push_back(std::byte{8});
    header.push_back(std::byte{image.has_alpha ? rgb_alpha : rgb});
    header.insert(header.end(), 3, std::byte{0});
    append_chunk(png, "IHDR", header);

    const std::size_t channels = image.has_alpha ? 4 : 3;
    std::vector<std::byte> rows;
    rows.reserve((image.width * channels + 1) * image.height);
    for (std::size_t y = 0; y < image.height; ++y) {
        rows.push_back(std::byte{0});
        for (std::size_t x = 0; x < image.width; ++x) {
            const auto pixel = image.rgba.begin() + static_cast<std::ptrdiff_t>((y * image.width + x) * 4);
            rows.insert(rows.end(), pixel, pixel + static_cast<std::ptrdiff_t>(channels));
        }
    }
    append_chunk(png, "IDAT", stored(rows));
    append_chunk(png, "IEND", {});
    return png;
}

} // namespace odl::formats

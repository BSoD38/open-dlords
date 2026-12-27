#include "engine/formats/al_texture.h"

#include "engine/formats/byte_reader.h"

namespace odl::formats {

namespace {

constexpr std::uint32_t magic_al8 = 0x414C3820; // " 8LA"
constexpr std::uint32_t magic_al4 = 0x414C3420; // " 4LA"
constexpr std::uint32_t max_dimension = 16384;

std::byte expand_nibble(unsigned nibble) {
    return static_cast<std::byte>(nibble * 17);
}

} // namespace

std::uint32_t AlTexture::frame_count(std::span<const std::byte> header) {
    ByteReader reader(header);
    const auto magic = reader.read<std::uint32_t>();
    if (magic != magic_al8 && magic != magic_al4) {
        throw FormatError("al texture: bad magic");
    }
    return reader.read<std::uint32_t>();
}

AlTexture AlTexture::parse(std::span<const std::byte> data) {
    ByteReader reader(data);
    const auto magic = reader.read<std::uint32_t>();
    if (magic != magic_al8 && magic != magic_al4) {
        throw FormatError("al texture: bad magic");
    }

    AlTexture texture;
    texture.format = magic == magic_al8 ? PixelFormat::Bgra8888 : PixelFormat::Argb4444;
    const auto frame_count = reader.read<std::uint32_t>();
    texture.width = reader.read<std::uint32_t>();
    texture.height = reader.read<std::uint32_t>();
    if (texture.width > max_dimension || texture.height > max_dimension) {
        throw FormatError("al texture: implausible dimensions");
    }
    if (frame_count > reader.remaining() / 4) {
        throw FormatError("al texture: frame count exceeds file size");
    }

    const std::size_t frame_size = std::size_t{texture.width} * texture.height * texture.bytes_per_pixel();
    texture.frames.reserve(frame_count);
    for (std::uint32_t i = 0; i < frame_count; ++i) {
        const auto pixels = reader.slice(reader.read<std::uint32_t>(), frame_size);
        texture.frames.emplace_back(pixels.begin(), pixels.end());
    }
    return texture;
}

std::vector<std::byte> AlTexture::frame_as_bgra8888(std::size_t index) const {
    const auto& frame = frames.at(index);
    if (format == PixelFormat::Bgra8888) {
        return frame;
    }

    std::vector<std::byte> bgra;
    bgra.reserve(frame.size() * 2);
    for (std::size_t i = 0; i + 1 < frame.size(); i += 2) {
        const auto low = std::to_integer<unsigned>(frame[i]);
        const auto high = std::to_integer<unsigned>(frame[i + 1]);
        bgra.push_back(expand_nibble(low & 0xF));
        bgra.push_back(expand_nibble(low >> 4));
        bgra.push_back(expand_nibble(high & 0xF));
        bgra.push_back(expand_nibble(high >> 4));
    }
    return bgra;
}

Image AlTexture::frame_as_image(std::size_t index) const {
    Image image{width, height, true, frame_as_bgra8888(index)};
    for (std::size_t pixel = 0; pixel + 3 < image.rgba.size(); pixel += 4) {
        std::swap(image.rgba[pixel], image.rgba[pixel + 2]);
    }
    return image;
}

std::vector<Image> AlTexture::frames_as_images() const {
    std::vector<Image> images;
    for (std::size_t frame = 0; frame < frames.size(); ++frame) {
        images.push_back(frame_as_image(frame));
    }
    return images;
}

} // namespace odl::formats

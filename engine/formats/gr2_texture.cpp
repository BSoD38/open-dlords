#include "engine/formats/byte_reader.h"
#include "engine/formats/gr2_bink.h"
#include "engine/formats/gr2_scene.h"

namespace odl::formats {

namespace {

constexpr std::size_t alpha = 3;

std::uint8_t to_eight_bits(std::uint32_t value, std::uint32_t bits) {
    if (bits >= 8) {
        return static_cast<std::uint8_t>(value >> (bits - 8));
    }
    const std::uint32_t largest = (1u << bits) - 1;
    return static_cast<std::uint8_t>((value * 255 + largest / 2) / largest);
}

std::vector<std::byte> plain_rgba(const Gr2Scene::Texture& texture) {
    const auto& level = texture.mip_levels.front();
    const std::size_t pixel_size = texture.bytes_per_pixel;
    if (pixel_size == 0 || pixel_size > 4) {
        throw FormatError("gr2: a texture with pixels of a size the reader does not know");
    }
    for (std::size_t i = 0; i < 4; ++i) {
        const std::int64_t end = std::int64_t{texture.component_shifts[i]} + texture.component_bits[i];
        if (texture.component_shifts[i] < 0 || texture.component_bits[i] < 0 || end > 8 * std::int64_t(pixel_size)) {
            throw FormatError("gr2: a texture with colours outside its pixels");
        }
    }
    const std::size_t row_size = std::size_t{texture.width} * pixel_size;
    const std::size_t rows = texture.height;
    if (row_size == 0 || rows == 0 || level.stride < row_size || level.pixels.size() / level.stride < rows - 1 ||
        level.pixels.size() - level.stride * (rows - 1) < row_size) {
        throw FormatError("gr2: a texture with too few bytes for its pixels");
    }

    std::vector<std::byte> rgba(std::size_t{texture.width} * rows * 4);
    for (std::size_t y = 0; y < rows; ++y) {
        for (std::size_t x = 0; x < texture.width; ++x) {
            const std::size_t at = y * level.stride + x * pixel_size;
            std::uint32_t pixel = 0;
            for (std::size_t i = 0; i < pixel_size; ++i) {
                pixel |= std::to_integer<std::uint32_t>(level.pixels[at + i]) << (8 * i);
            }
            for (std::size_t i = 0; i < 4; ++i) {
                const auto bits = static_cast<std::uint32_t>(texture.component_bits[i]);
                std::uint8_t value = i == alpha ? 255 : 0;
                if (bits != 0) {
                    const std::uint32_t mask = bits == 32 ? ~0u : (1u << bits) - 1;
                    value = to_eight_bits((pixel >> texture.component_shifts[i]) & mask, bits);
                }
                rgba[(y * texture.width + x) * 4 + i] = static_cast<std::byte>(value);
            }
        }
    }
    return rgba;
}

} // namespace

std::string_view Gr2Scene::Texture::name() const {
    const auto folders_end = file.find_last_of("\\/");
    return std::string_view(file).substr(folders_end == std::string::npos ? 0 : folders_end + 1);
}

bool Gr2Scene::Texture::has_alpha() const {
    return component_bits[alpha] != 0 ||
           (encoding == bink_encoding && (static_cast<std::uint32_t>(sub_format) & gr2::bink_flags::alpha) != 0);
}

std::vector<std::byte> Gr2Scene::Texture::rgba() const {
    if (!has_pixels()) {
        throw FormatError("gr2: a texture without pixels");
    }
    switch (encoding) {
    case raw_encoding:
        return plain_rgba(*this);
    case bink_encoding: {
        auto flags = static_cast<std::uint32_t>(sub_format);
        if (has_alpha()) {
            flags |= gr2::bink_flags::alpha;
        }
        return gr2::decompress_bink_image(mip_levels.front().pixels, width, height, flags);
    }
    default:
        throw FormatError("gr2: a texture compressed in a way the reader does not know");
    }
}

} // namespace odl::formats

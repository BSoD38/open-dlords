#include "engine/formats/font.h"

#include "engine/formats/byte_reader.h"
#include "engine/formats/rgb565.h"

#include <algorithm>
#include <array>

namespace odl::formats {

namespace {

constexpr std::size_t max_glyphs = 256;

} // namespace

FontPalette FontPalette::parse(std::span<const std::byte> data) {
    ByteReader reader(data);
    FontPalette palette;
    palette.colours.resize(row_count * colours_per_row);
    for (auto& colour : palette.colours) {
        colour = reader.read<std::uint16_t>();
    }
    return palette;
}

FontPalette FontPalette::shades_of(std::span<const std::byte> deep6_pal) {
    const auto rgb = ByteReader(deep6_pal).read_bytes(colours_per_row * 3);
    FontPalette palette;
    palette.colours.reserve(row_count * colours_per_row);
    for (unsigned shade = 1; shade <= row_count; ++shade) {
        for (std::size_t colour = 0; colour < colours_per_row; ++colour) {
            const auto channel = [&](std::size_t index) {
                return std::to_integer<unsigned>(rgb[colour * 3 + index]) * shade / row_count;
            };
            palette.colours.push_back(
                static_cast<std::uint16_t>((channel(0) >> 3) << 11 | (channel(1) >> 2) << 5 | channel(2) >> 3));
        }
    }
    return palette;
}

std::span<const std::uint16_t> FontPalette::row(std::size_t index) const {
    return std::span(colours).subspan(index * colours_per_row, colours_per_row);
}

void FontPalette::replace_drawn(std::size_t first, std::span<const std::uint16_t> replacements) {
    if (first > colours_per_row || replacements.size() > colours_per_row - first) {
        throw FormatError("font palette: more colours than the drawn row has");
    }
    const auto entry = drawn_row * colours_per_row + first;
    std::ranges::copy(replacements, colours.begin() + static_cast<std::ptrdiff_t>(entry));
}

BitmapFont BitmapFont::parse(std::span<const std::byte> data) {
    ByteReader reader(data);
    BitmapFont font;
    font.cell_width = reader.read<std::uint16_t>();
    font.height = reader.read<std::uint16_t>();
    const auto kind = reader.read<std::uint16_t>();
    const auto count = reader.read<std::uint16_t>();
    font.spacing = reader.read<std::int16_t>();
    reader.read<std::uint16_t>();
    const auto record_size = reader.read<std::uint16_t>();
    if (kind > 1) {
        throw FormatError("font: unknown kind");
    }
    font.kind = static_cast<Kind>(kind);
    if (count == 0 || count > max_glyphs) {
        throw FormatError("font: implausible glyph count");
    }
    if (font.cell_width == 0 || font.height == 0 || record_size != 2U + std::uint32_t{font.cell_width} * font.height) {
        throw FormatError("font: record size does not match the cell");
    }

    font.glyphs.resize(count);
    for (auto& glyph : font.glyphs) {
        ByteReader record(reader.read_bytes(record_size));
        glyph.width = record.read<std::uint16_t>();
        if (glyph.width > font.cell_width) {
            throw FormatError("font: glyph wider than its cell");
        }
        const auto pixels = record.read_bytes(std::size_t{glyph.width} * font.height);
        glyph.pixels.resize(pixels.size());
        std::transform(pixels.begin(), pixels.end(), glyph.pixels.begin(),
                       [](std::byte pixel) { return std::to_integer<std::uint8_t>(pixel); });
    }
    return font;
}

Image BitmapFont::sheet(const FontPalette& palette, bool with_outline) const {
    const auto colours = palette.row(FontPalette::drawn_row);
    Image image;
    image.width = static_cast<std::uint32_t>(sheet_columns * cell_width);
    image.height = static_cast<std::uint32_t>((glyphs.size() + sheet_columns - 1) / sheet_columns * height);
    image.has_alpha = true;
    image.rgba.resize(std::size_t{image.width} * image.height * 4);
    for (std::size_t index = 0; index < glyphs.size(); ++index) {
        const auto& glyph = glyphs[index];
        const std::size_t left = index % sheet_columns * cell_width;
        const std::size_t top = index / sheet_columns * height;
        for (std::size_t pixel = 0; pixel < glyph.pixels.size(); ++pixel) {
            const auto value = glyph.pixels[pixel];
            if (value == 0 || (value == outline && !with_outline)) {
                continue;
            }
            std::array<std::uint8_t, 3> rgb{};
            if (value != outline) {
                rgb = kind == Kind::Mask ? std::array<std::uint8_t, 3>{255, 255, 255} : rgb565_to_rgb888(colours[value]);
            }
            const std::size_t x = left + pixel % glyph.width;
            const std::size_t y = top + pixel / glyph.width;
            auto* out = &image.rgba[(y * image.width + x) * 4];
            out[0] = std::byte{rgb[0]};
            out[1] = std::byte{rgb[1]};
            out[2] = std::byte{rgb[2]};
            out[3] = std::byte{255};
        }
    }
    return image;
}

AtlasFont AtlasFont::parse(std::span<const std::byte> data) {
    ByteReader reader(data);
    AtlasFont font;
    font.atlas.width = reader.read<std::uint32_t>();
    font.atlas.height = reader.read<std::uint32_t>();
    const auto count = reader.read<std::uint32_t>();
    reader.read_bytes(8);
    if (font.atlas.width == 0 || font.atlas.height == 0 || font.atlas.width > Image::max_dimension ||
        font.atlas.height > Image::max_dimension) {
        throw FormatError("font: implausible atlas dimensions");
    }
    if (count > max_glyphs) {
        throw FormatError("font: implausible glyph count");
    }

    font.glyphs.resize(count);
    for (auto& glyph : font.glyphs) {
        const auto character = reader.read<std::uint32_t>();
        glyph.x = reader.read<std::uint32_t>();
        glyph.y = reader.read<std::uint32_t>();
        glyph.width = reader.read<std::uint32_t>();
        glyph.height = reader.read<std::uint32_t>();
        glyph.ascent = reader.read<std::int32_t>();
        if (character > 0xFF) {
            throw FormatError("font: character code above 255");
        }
        glyph.character = static_cast<std::uint8_t>(character);
        if (glyph.x > font.atlas.width || glyph.width > font.atlas.width - glyph.x || glyph.y > font.atlas.height ||
            glyph.height > font.atlas.height - glyph.y) {
            throw FormatError("font: glyph outside the atlas");
        }
    }

    const auto bgra = reader.read_bytes(std::size_t{font.atlas.width} * font.atlas.height * 4);
    font.atlas.has_alpha = true;
    font.atlas.rgba.assign(bgra.begin(), bgra.end());
    for (std::size_t pixel = 0; pixel < font.atlas.rgba.size(); pixel += 4) {
        std::swap(font.atlas.rgba[pixel], font.atlas.rgba[pixel + 2]);
    }
    return font;
}

} // namespace odl::formats

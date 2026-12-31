#include "engine/ui/fallback_font.h"

#include "engine/formats/rgb565.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>

namespace odl::ui {

namespace {

// shortcut: one weight of each style, the bold one for the letters of a bitmap font and the regular one for small
// capitals; choose by how thick the letters of the font of the game are when a font of another weight is drawn.
const unsigned char alegreya_bold[] = {
#include "alegreya_bold.inc"
};
const unsigned char alegreya_sc[] = {
#include "alegreya_sc.inc"
};

constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
constexpr int atlas_width = 512;

using Rgb = std::array<float, 3>;
using Pixel = std::array<std::uint8_t, 4>;

// A glyph of a font of the game: rows of pixels, each a colour and an alpha.
struct Picture {
    int width = 0;
    int height = 0;
    // How far the first row is below the pen.
    int drop = 0;
    std::vector<Pixel> pixels;

    const Pixel& at(int x, int y) const { return pixels[static_cast<std::size_t>(y * width + x)]; }
    bool shows(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height && at(x, y)[3] >= 128; }
    bool shows_anything() const {
        return std::ranges::any_of(pixels, [](const Pixel& pixel) { return pixel[3] >= 128; });
    }
};
using Pictures = std::array<Picture, 256>;

float brightness(const Pixel& pixel) { return static_cast<float>(pixel[0] + pixel[1] + pixel[2]) / 3.0F; }

// What the glyphs of the fallback font take from a font of the game.
struct Style {
    // How tall the capitals are, in pixels, and how far the line that they stand on is below the pen.
    float cap_height = 0;
    int line = 0;
    // How far right of the pen the H starts, without its dark edge.
    int lead = 0;
    // How much farther than the width of a letter, with its dark edge, the pen moves after it, over all the
    // letters: less than 0 where they overlap.
    float gap = 0;
    // How far the pen moves for a space.
    float space = 0;
    bool small_capitals = false;
    // Whether a pixel shows or not, with nothing between, as in a bitmap font.
    bool hard = false;
    Rgb fill{};
    // The colour of the dark pixels around each letter, in a font that has them.
    std::optional<Rgb> rim;
};

std::optional<Style> style_of(const Pictures& pictures, const Font& made, bool hard) {
    struct Seen {
        float brightness = 0;
        Pixel pixel{};
        bool at_the_edge = false;
    };
    std::vector<Seen> seen;
    for (const char letter : letters) {
        const auto& picture = pictures[static_cast<unsigned char>(letter)];
        for (int y = 0; y < picture.height; ++y) {
            for (int x = 0; x < picture.width; ++x) {
                if (picture.shows(x, y)) {
                    const bool at_the_edge = !picture.shows(x - 1, y) || !picture.shows(x + 1, y) ||
                                             !picture.shows(x, y - 1) || !picture.shows(x, y + 1);
                    seen.push_back({brightness(picture.at(x, y)), picture.at(x, y), at_the_edge});
                }
            }
        }
    }
    if (seen.empty()) {
        return std::nullopt;
    }
    const auto [darkest, brightest] = std::ranges::minmax(seen, {}, &Seen::brightness);
    const float middle = (darkest.brightness + brightest.brightness) / 2.0F;
    // Of the pixels that show in full: the colours of the others may be multiplied by their alpha.
    const auto mean_of = [&](auto&& counts) {
        Rgb sum{};
        float count = 0;
        for (const auto& one : seen) {
            if (one.pixel[3] == 255 && counts(one)) {
                for (std::size_t channel = 0; channel < sum.size(); ++channel) {
                    sum[channel] += static_cast<float>(one.pixel[channel]);
                }
                ++count;
            }
        }
        for (float& channel : sum) {
            channel /= std::max(count, 1.0F);
        }
        return sum;
    };
    const auto dark_at_the_edge = [&](const Seen& one) { return one.at_the_edge && one.brightness < middle; };
    // The letters have a dark edge when nearly every pixel at their edge is a dark one.
    const bool rimmed = hard && brightest.brightness - darkest.brightness >= 64.0F &&
                        std::ranges::count_if(seen, dark_at_the_edge) * 10 >=
                            std::ranges::count_if(seen, &Seen::at_the_edge) * 9;

    // The first and the last row, or column, of a glyph that has a pixel of the letter itself.
    struct Span {
        int first = 0;
        int last = -1;
    };
    const auto lit = [&](const Picture& picture, int x, int y) {
        return picture.shows(x, y) && (!rimmed || brightness(picture.at(x, y)) >= middle);
    };
    const auto rows_of = [&](char letter) {
        const auto& picture = pictures[static_cast<unsigned char>(letter)];
        Span rows{picture.height, -1};
        for (int y = 0; y < picture.height; ++y) {
            for (int x = 0; x < picture.width; ++x) {
                if (lit(picture, x, y)) {
                    rows = {std::min(rows.first, y + picture.drop), y + picture.drop};
                }
            }
        }
        return rows;
    };
    const auto capital = rows_of('H');
    const auto tall = rows_of('h');
    const auto low = rows_of('x');
    if (capital.last < capital.first || tall.last < tall.first || low.last < low.first) {
        return std::nullopt;
    }
    Style style;
    style.cap_height = static_cast<float>(capital.last - capital.first + 1);
    style.line = capital.last + 1;
    const auto& h = pictures['H'];
    style.lead = h.width;
    for (int y = 0; y < h.height; ++y) {
        for (int x = 0; x < style.lead; ++x) {
            if (lit(h, x, y)) {
                style.lead = x;
            }
        }
    }
    float count = 0;
    for (const char letter : letters) {
        const auto& picture = pictures[static_cast<unsigned char>(letter)];
        Span shown{picture.width, -1};
        for (int y = 0; y < picture.height; ++y) {
            for (int x = 0; x < picture.width; ++x) {
                if (picture.shows(x, y)) {
                    shown = {std::min(shown.first, x), std::max(shown.last, x)};
                }
            }
        }
        if (shown.last >= shown.first) {
            const float advance = made.glyphs[static_cast<unsigned char>(letter)].advance;
            style.gap += advance - static_cast<float>(shown.last - shown.first + 1);
            ++count;
        }
    }
    style.gap /= count;
    style.space = made.glyphs[' '].advance;
    style.small_capitals = static_cast<float>(tall.first) >= static_cast<float>(low.first) - style.cap_height / 8.0F;
    style.hard = hard;
    if (rimmed) {
        style.fill = mean_of([&](const Seen& one) { return one.brightness >= middle; });
        style.rim = mean_of(dark_at_the_edge);
    } else {
        style.fill = mean_of([](const Seen&) { return true; });
    }
    return style;
}

struct Baked {
    formats::Image atlas;
    std::unordered_map<char32_t, Font::Glyph> glyphs;
    // The character codes whose glyph shows something.
    std::bitset<256> inked;
};

Baked bake(const Style& style) {
    // How much more a pixel that the letter covers in part shows in a hard glyph, and from which alpha it counts
    // as part of the letter for the dark edge around it.
    constexpr float hard_gain = 2.2F;
    constexpr int strong = 90;

    const unsigned char* file = style.small_capitals ? alegreya_sc : alegreya_bold;
    stbtt_fontinfo font;
    Baked baked;
    if (stbtt_InitFont(&font, file, stbtt_GetFontOffsetForIndex(file, 0)) == 0) {
        return baked;
    }
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    int advance = 0;
    int bearing = 0;
    stbtt_GetCodepointBox(&font, 'H', &x0, &y0, &x1, &y1);
    // A hair less than the height of the capitals, so that none reaches into one more row of pixels.
    const float scale = (style.cap_height - 0.01F) / static_cast<float>(y1);
    const int pad = style.rim ? 1 : 0;
    // An H of the fallback font starts where the H of the font of the game does.
    stbtt_GetCodepointBitmapBox(&font, 'H', scale, scale, &x0, &y0, &x1, &y1);
    const int lead = style.lead - x0;
    // Over all the letters, one is as far from the next as in the font of the game.
    float tracking = style.gap;
    for (const char letter : letters) {
        stbtt_GetCodepointBitmapBox(&font, letter, scale, scale, &x0, &y0, &x1, &y1);
        stbtt_GetCodepointHMetrics(&font, letter, &advance, &bearing);
        const float gap = static_cast<float>(advance) * scale - static_cast<float>(x1 - x0 + 2 * pad);
        tracking -= gap / static_cast<float>(letters.size());
    }

    auto& image = baked.atlas;
    image.width = atlas_width;
    image.has_alpha = true;
    int pen_x = 0;
    int shelf_top = 0;
    int shelf_height = 0;
    std::vector<unsigned char> coverage;
    for (char32_t character = U' '; character <= 0xFFFF; ++character) {
        const int glyph = stbtt_FindGlyphIndex(&font, static_cast<int>(character));
        if (glyph == 0) {
            continue;
        }
        stbtt_GetGlyphHMetrics(&font, glyph, &advance, &bearing);
        auto& made = baked.glyphs[character];
        made.advance = character == U' ' ? style.space : std::round(static_cast<float>(advance) * scale + tracking);
        stbtt_GetGlyphBitmapBox(&font, glyph, scale, scale, &x0, &y0, &x1, &y1);
        const int width = x1 - x0;
        const int height = y1 - y0;
        if (width <= 0 || height <= 0) {
            continue;
        }
        coverage.assign(static_cast<std::size_t>(width * height), 0);
        stbtt_MakeGlyphBitmap(&font, coverage.data(), width, height, width, scale, scale, glyph);
        // Of a pixel of the letter, from 0 to 255, by its place in the box of the letter.
        const auto alpha = [&](int x, int y) {
            if (x < 0 || y < 0 || x >= width || y >= height) {
                return 0;
            }
            const int covered = coverage[static_cast<std::size_t>(y * width + x)];
            return style.hard ? std::min(255, static_cast<int>(static_cast<float>(covered) * hard_gain)) : covered;
        };
        const int inset = std::max(0, lead + x0 - pad) + pad;
        const int cell_width = inset + width + pad;
        const int cell_height = height + 2 * pad;
        if (pen_x + cell_width > atlas_width) {
            pen_x = 0;
            shelf_top += shelf_height + 1;
            shelf_height = 0;
        }
        shelf_height = std::max(shelf_height, cell_height);
        image.height = static_cast<std::uint32_t>(shelf_top + shelf_height);
        image.rgba.resize(std::size_t{image.width} * image.height * 4);
        for (int y = 0; y < cell_height; ++y) {
            for (int x = inset - pad; x < cell_width; ++x) {
                const int in_x = x - inset;
                const int in_y = y - pad;
                const int own = alpha(in_x, in_y);
                Rgb colour = style.fill;
                int shown = own;
                if (style.rim) {
                    bool by_the_letter = false;
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            by_the_letter = by_the_letter || alpha(in_x + dx, in_y + dy) > strong;
                        }
                    }
                    shown = by_the_letter ? 255 : 0;
                    for (std::size_t channel = 0; channel < colour.size(); ++channel) {
                        const float dark = (*style.rim)[channel];
                        colour[channel] = dark + (style.fill[channel] - dark) * static_cast<float>(own) / 255.0F;
                    }
                } else if (style.hard) {
                    shown = own >= 128 ? 255 : 0;
                }
                auto* out = &image.rgba[(static_cast<std::size_t>(shelf_top + y) * image.width +
                                         static_cast<std::size_t>(pen_x + x)) *
                                        4];
                for (std::size_t channel = 0; channel < colour.size(); ++channel) {
                    const float multiplied = colour[channel] * static_cast<float>(shown) / 255.0F;
                    out[channel] = static_cast<std::byte>(std::lround(multiplied));
                }
                out[3] = static_cast<std::byte>(shown);
            }
        }
        made.source = {static_cast<float>(pen_x), static_cast<float>(shelf_top), static_cast<float>(cell_width),
                       static_cast<float>(cell_height)};
        made.drop = static_cast<float>(style.line + y0 - pad);
        if (character < baked.inked.size()) {
            baked.inked.set(character);
        }
        pen_x += cell_width + 1;
    }
    return baked;
}

formats::Image add_fallback(Font& made, const Pictures& pictures, bool hard, std::uint32_t texture) {
    const auto style = style_of(pictures, made, hard);
    if (!style) {
        return {};
    }
    auto baked = bake(*style);
    made.fallback = std::move(baked.glyphs);
    made.fallback_texture = texture;
    for (std::size_t code = U' ' + 1; code < pictures.size(); ++code) {
        made.lacking[code] = baked.inked[code] && !pictures[code].shows_anything();
    }
    // No font of the game has the y with two dots: what one shows for 0xFF is the sharp s, 0xDF.
    made.lacking[0xFF] = baked.inked[0xFF];
    return std::move(baked.atlas);
}

} // namespace

formats::Image add_fallback(Font& made, const formats::BitmapFont& font, const formats::FontPalette& palette,
                            std::uint32_t texture) {
    const auto colours = palette.row(formats::FontPalette::drawn_row);
    Pictures pictures;
    for (std::size_t code = 0; code < std::min(font.glyphs.size(), pictures.size()); ++code) {
        const auto& glyph = font.glyphs[code];
        auto& picture = pictures[code];
        picture.width = glyph.width;
        picture.height = glyph.width == 0 ? 0 : static_cast<int>(glyph.pixels.size() / glyph.width);
        for (const auto value : glyph.pixels) {
            if (value == 0 || value == formats::BitmapFont::outline) {
                picture.pixels.push_back({});
            } else if (font.kind == formats::BitmapFont::Kind::Mask) {
                picture.pixels.push_back({255, 255, 255, 255});
            } else {
                const auto rgb = formats::rgb565_to_rgb888(colours[value]);
                picture.pixels.push_back({rgb[0], rgb[1], rgb[2], 255});
            }
        }
    }
    return add_fallback(made, pictures, true, texture);
}

formats::Image add_fallback(Font& made, const formats::AtlasFont& font, std::uint32_t texture) {
    Pictures pictures;
    for (const auto& glyph : font.glyphs) {
        auto& picture = pictures[glyph.character];
        picture.width = static_cast<int>(glyph.width);
        picture.height = static_cast<int>(glyph.height);
        picture.drop = -glyph.ascent;
        for (std::uint32_t y = glyph.y; y < glyph.y + glyph.height; ++y) {
            for (std::uint32_t x = glyph.x; x < glyph.x + glyph.width; ++x) {
                const auto* texel = &font.atlas.rgba[(std::size_t{y} * font.atlas.width + x) * 4];
                auto& pixel = picture.pixels.emplace_back();
                std::ranges::transform(texel, texel + pixel.size(), pixel.begin(),
                                       [](std::byte channel) { return std::to_integer<std::uint8_t>(channel); });
            }
        }
    }
    return add_fallback(made, pictures, false, texture);
}

} // namespace odl::ui

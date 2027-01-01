#include "engine/ui/art.h"

#include <algorithm>
#include <stdexcept>

namespace odl::ui {

void premultiply(formats::Image& image) {
    for (std::size_t at = 0; at < image.rgba.size(); at += 4) {
        const auto alpha = std::to_integer<unsigned>(image.rgba[at + 3]);
        for (std::size_t channel = at; channel < at + 3; ++channel) {
            const auto colour = std::to_integer<unsigned>(image.rgba[channel]);
            image.rgba[channel] = static_cast<std::byte>((colour * alpha + 127) / 255);
        }
    }
}

void premultiply_to_add(formats::Image& image) {
    premultiply(image);
    for (std::size_t i = 3; i < image.rgba.size(); i += 4) {
        image.rgba[i] = std::byte{0};
    }
}

formats::Image cut_out(const formats::Image& over_black, const formats::Image& over_white) {
    if (over_black.rgba.size() != over_white.rgba.size() || over_black.width != over_white.width) {
        throw std::invalid_argument("ui: the images over black and over white differ in size");
    }
    auto image = over_black;
    image.has_alpha = true;
    for (std::size_t at = 0; at < image.rgba.size(); at += 4) {
        int shines_through = 255;
        for (std::size_t channel = at; channel < at + 3; ++channel) {
            shines_through = std::min(shines_through, std::to_integer<int>(over_white.rgba[channel]) -
                                                          std::to_integer<int>(over_black.rgba[channel]));
        }
        image.rgba[at + 3] = static_cast<std::byte>(255 - std::max(shines_through, 0));
    }
    return image;
}

formats::Image read_art(std::span<const std::byte> bmp, Transparency transparency) {
    auto image = transparency == Transparency::Alpha ? formats::read_bmp_with_alpha(bmp) : formats::read_bmp(bmp);
    if (transparency == Transparency::GreenKey) {
        for (std::size_t at = 0; at < image.rgba.size(); at += 4) {
            const auto pixel = std::span(image.rgba).subspan(at, 4);
            if (pixel[0] == std::byte{0} && pixel[1] == std::byte{255} && pixel[2] == std::byte{0}) {
                pixel[3] = std::byte{0};
                image.has_alpha = true;
            }
        }
    }
    premultiply(image);
    return image;
}

} // namespace odl::ui

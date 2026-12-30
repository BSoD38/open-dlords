#include "engine/ui/art.h"

#include <array>

namespace odl::ui {

formats::Image read_art(std::span<const std::byte> bmp, Transparency transparency) {
    auto image = transparency == Transparency::Alpha ? formats::read_bmp_with_alpha(bmp) : formats::read_bmp(bmp);
    constexpr std::array key{std::byte{0}, std::byte{255}, std::byte{0}};
    for (std::size_t at = 0; at < image.rgba.size(); at += 4) {
        const auto pixel = std::span(image.rgba).subspan(at, 4);
        if (transparency == Transparency::GreenKey && pixel[0] == key[0] && pixel[1] == key[1] && pixel[2] == key[2]) {
            pixel[3] = std::byte{0};
            image.has_alpha = true;
        }
        const auto alpha = std::to_integer<unsigned>(pixel[3]);
        for (std::size_t channel = 0; channel < 3; ++channel) {
            pixel[channel] = static_cast<std::byte>((std::to_integer<unsigned>(pixel[channel]) * alpha + 127) / 255);
        }
    }
    return image;
}

} // namespace odl::ui

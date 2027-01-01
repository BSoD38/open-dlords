#include "engine/ui/pointer_file.h"

#include "engine/formats/byte_reader.h"
#include "engine/ui/art.h"

#include <array>
#include <cstdio>
#include <sstream>
#include <string>

namespace odl::ui {

PointerFile PointerFile::read(std::string_view name, const ReadFile& read_file) {
    constexpr int max_images = 48;
    constexpr int max_side = 32;
    const std::string folder = "interface/MPointers/";
    const auto bytes = read_file(folder + std::string(name));
    std::istringstream text(std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    PointerFile file;
    std::string images;
    int count = 0;
    int width = 0;
    int height = 0;
    int at_rest = 0;
    int milliseconds = 0;
    text >> images >> file.hot_x >> file.hot_y >> count >> width >> height >> at_rest >> milliseconds;
    if (!text || count < 1 || count > max_images || width < 1 || width > max_side || height < 1 || height > max_side ||
        at_rest < 0 || at_rest > count || milliseconds < 1) {
        throw formats::FormatError("a pointer of the mouse that makes no sense: " + std::string(name));
    }
    if (file.hot_x < 0 || file.hot_x >= width) {
        file.hot_x = 0;
    }
    if (file.hot_y < 0 || file.hot_y >= height) {
        file.hot_y = 0;
    }
    file.at_rest = static_cast<std::size_t>(at_rest == 0 ? count : at_rest);
    file.seconds_per_image = static_cast<float>(milliseconds) / 1000.0F;
    for (int number = 0; number < count; ++number) {
        std::array<char, 16> ending{};
        std::snprintf(ending.data(), ending.size(), "%02d.bmp", number);
        const auto path = folder + images + ending.data();
        const auto& image = file.images.emplace_back(read_art(read_file(path), Transparency::GreenKey));
        if (image.width != static_cast<std::uint32_t>(width) || image.height != static_cast<std::uint32_t>(height)) {
            throw formats::FormatError("an image of a pointer of the mouse has the wrong size: " + path);
        }
    }
    return file;
}

} // namespace odl::ui

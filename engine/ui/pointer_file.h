#pragma once

#include "engine/formats/image.h"

#include <cstddef>
#include <functional>
#include <string_view>
#include <vector>

namespace odl::ui {

// An animated pointer of the mouse, a .PTR file with its images: docs/systems/ui/hud.md#the-mouse-pointer.
struct PointerFile {
    static constexpr const char* arrow_file = "MP_POINT.PTR";
    static constexpr const char* hourglass_file = "MP_WAIT.PTR";

    // All of one size. A pixel shows in full or not at all.
    std::vector<formats::Image> images;
    // How many of the images, from the first on, repeat at rest. The others show once at a press.
    std::size_t at_rest = 0;
    float seconds_per_image = 0;
    int hot_x = 0;
    int hot_y = 0;

    // Gives the bytes of a file by its path from the folder of the game.
    using ReadFile = std::function<std::vector<std::byte>(std::string_view path)>;
    // Throws a FormatError for a file that makes no sense, and what `read_file` throws.
    static PointerFile read(std::string_view name, const ReadFile& read_file);
};

} // namespace odl::ui

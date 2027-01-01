#include "engine/ui/compass.h"

#include "engine/ui/collectors_canvas.h"

#include <cmath>
#include <cstdio>

namespace odl::ui {

std::string Compass::needle_file(std::size_t number) {
    std::array<char, 40> name{};
    std::snprintf(name.data(), name.size(), "compass/DLCompass%04zu.bmp", number);
    return name.data();
}

void Compass::add(std::vector<Sprite>& sprites, float heading, float screen_width, float screen_height) const {
    constexpr float units_per_needle = 1024.0F / needle_count;
    const CollectorsLayout layout(screen_width, screen_height);
    const CollectorsCanvas canvas(sprites, layout);
    // Negative for a negative heading. As an unsigned number it is still right modulo 32.
    const auto needle = static_cast<int>(std::floor(heading / units_per_needle + 0.5F));
    canvas.put(dial, layout.width - 65.0F, 1.0F);
    canvas.put(needles.at(static_cast<std::size_t>(needle) % needle_count), layout.width - 49.0F, 17.0F);
}

} // namespace odl::ui

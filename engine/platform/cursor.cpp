#include "engine/platform/cursor.h"

#include <cmath>
#include <utility>

namespace odl::platform {

Cursor::Cursor(ui::PointerFile file)
    : file_(std::move(file)), animation_(file_.images.size(), file_.at_rest, file_.seconds_per_image) {}

void Cursor::advance(float seconds, SDL_Window* window) {
    animation_.advance(seconds);
    int height = 0;
    SDL_GetWindowSizeInPixels(window, nullptr, &height);
    const auto scale = ui::pointer_scale(static_cast<std::uint32_t>(height));
    const float density = SDL_GetWindowPixelDensity(window);
    if (density <= 0.0F) {
        return;
    }
    if (scale_ != scale || density_ != density) {
        scale_ = scale;
        density_ = density;
        make_cursors();
    }
    SDL_SetCursor(cursors_[animation_.image()].get());
}

// Each call of SDL takes the null that the one before gives when it fails.
void Cursor::make_cursors() {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    const auto in_pixels = static_cast<float>(scale_);
    const float in_units = in_pixels / density_;
    cursors_.clear();
    for (auto& image : file_.images) {
        const auto width = static_cast<int>(image.width);
        const auto height = static_cast<int>(image.height);
        const Surface art(
            SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGBA32, image.rgba.data(), width * 4),
            SDL_DestroySurface);
        const auto scaled = [&](float scale) {
            return Surface(SDL_ScaleSurface(art.get(), static_cast<int>(std::lround(static_cast<float>(width) * scale)),
                                            static_cast<int>(std::lround(static_cast<float>(height) * scale)),
                                            SDL_SCALEMODE_NEAREST),
                           SDL_DestroySurface);
        };
        const auto surface = scaled(in_units);
        SDL_AddSurfaceAlternateImage(surface.get(), scaled(in_pixels).get());
        cursors_.emplace_back(SDL_CreateColorCursor(surface.get(),
                                                    static_cast<int>(static_cast<float>(file_.hot_x) * in_units),
                                                    static_cast<int>(static_cast<float>(file_.hot_y) * in_units)));
    }
}

} // namespace odl::platform

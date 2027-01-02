#pragma once

#include "engine/platform/overlay.h"
#include "engine/platform/window.h"
#include "engine/render/device.h"
#include "engine/render/targets.h"
#include "engine/ui/sprite.h"

#include <filesystem>
#include <optional>

namespace odl::platform {

// Where a film of that size goes on a screen of `extent` pixels: in the middle, as large as on the menu screens of the
// two versions, which are 800 x 600 and 1,280 x 1,024 and are scaled to the whole screen here.
ui::Rect place_of_film(VkExtent2D film, VkExtent2D extent);

// The time in a film, `passed` seconds after `seconds`. It keeps in step with the sound, of which `heard` seconds have
// been played, and goes by the clock alone once there is none.
double time_in_film(double seconds, double passed, std::optional<double> heard);

// Where a film is shown.
struct FilmScreen {
    const Window& window;
    const render::Device& device;
    render::WindowTarget& target;
    // Gets the keys and the buttons that are let go during the film.
    Overlay& overlay;
};

// Plays a film on a black screen and returns when it is over. Escape ends it, and Space stops it and lets it go on.
// Returns false when the player has ended it. An event that closes the window does so too, and is then still in the
// queue for the caller. Throws when the file cannot be read.
bool play_film(const std::filesystem::path& file, const FilmScreen& screen, float volume);

} // namespace odl::platform

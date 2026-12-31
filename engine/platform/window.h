#pragma once

#include "engine/render/device.h"

#include <SDL3/SDL.h>

#include <filesystem>

namespace odl::platform {

struct Sdl {
    Sdl();
    ~Sdl();
    Sdl(const Sdl&) = delete;
    Sdl& operator=(const Sdl&) = delete;
};

struct Window {
    Window(const char* title, VkExtent2D size);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    VkExtent2D pixels() const;
    // Fullscreen takes the display mode closest to `size`. The window system may apply either later, and then sends
    // a resize event.
    void resize(VkExtent2D size, bool fullscreen) const;

    SDL_Window* handle;
};

float aspect(VkExtent2D size);

// `options` plus what a device needs to draw to the window. The window must outlive the device.
render::DeviceOptions for_window(render::DeviceOptions options, const Window& window);

// The folders among the user's files for data imported from the game's executable and for saved games. Each version of
// the game has its own.
std::filesystem::path default_import_dir(bool is_steam_version);
std::filesystem::path save_dir(bool is_steam_version);
// The file among the user's files for the engine's settings.
std::filesystem::path settings_file();

} // namespace odl::platform

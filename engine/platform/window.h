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

    SDL_Window* handle;
};

// Width over height.
float aspect(VkExtent2D size);

// `options` plus what a device needs to draw to the window. The window must outlive the device.
render::DeviceOptions for_window(render::DeviceOptions options, const Window& window);

// The folder among the user's files for data imported from the game's executable.
std::filesystem::path default_import_dir();
// The folder among the user's files for saved games.
std::filesystem::path save_dir();

} // namespace odl::platform

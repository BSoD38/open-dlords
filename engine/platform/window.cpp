#include "engine/platform/window.h"

#include "engine/formats/io.h"

#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <stdexcept>
#include <string>

// Mesa's drivers keep a little memory that they allocate once, or on threads of their own. They are
// unloaded before the leak check of a sanitizer build runs, so the check cannot see that the memory
// is still in use. These suppressions also hide leaks from the engine's own threads. SDL's X11
// start-up leaves some memory allocated as well.
extern "C" const char* __lsan_default_suppressions() {
    return "leak:pthread_once\nleak:asan_thread_start\nleak:SDL_InitSubSystem\n";
}

namespace odl::platform {

namespace {

std::runtime_error sdl_error() {
    return std::runtime_error(std::string("SDL: ") + SDL_GetError());
}

} // namespace

Sdl::Sdl() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        throw sdl_error();
    }
}

Sdl::~Sdl() {
    SDL_Quit();
}

Window::Window(const char* title, VkExtent2D size)
    : handle(SDL_CreateWindow(title, static_cast<int>(size.width), static_cast<int>(size.height),
                              SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY)) {
    if (handle == nullptr) {
        throw sdl_error();
    }
}

Window::~Window() {
    SDL_DestroyWindow(handle);
}

VkExtent2D Window::pixels() const {
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(handle, &width, &height);
    return {static_cast<std::uint32_t>(std::max(width, 0)), static_cast<std::uint32_t>(std::max(height, 0))};
}

void Window::resize(VkExtent2D size, bool fullscreen) const {
    const auto width = static_cast<int>(size.width);
    const auto height = static_cast<int>(size.height);
    SDL_DisplayMode mode{};
    const bool has_mode = SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(handle), width, height, 0.0F,
                                                              true, &mode);
    // Without a mode, fullscreen keeps that of the desktop.
    if (!SDL_SetWindowFullscreenMode(handle, has_mode ? &mode : nullptr) ||
        !SDL_SetWindowFullscreen(handle, fullscreen) || !SDL_SetWindowSize(handle, width, height)) {
        throw sdl_error();
    }
}

float aspect(VkExtent2D size) {
    return size.height == 0 ? 1.0F : static_cast<float>(size.width) / static_cast<float>(size.height);
}

render::DeviceOptions for_window(render::DeviceOptions options, const Window& window) {
    Uint32 extension_count = 0;
    const char* const* extensions = SDL_Vulkan_GetInstanceExtensions(&extension_count);
    if (extensions == nullptr) {
        throw sdl_error();
    }
    options.instance_extensions.assign(extensions, extensions + extension_count);
    options.make_surface = [&window](VkInstance instance) {
        VkSurfaceKHR surface = VK_NULL_HANDLE;
        if (!SDL_Vulkan_CreateSurface(window.handle, instance, nullptr, &surface)) {
            throw sdl_error();
        }
        return surface;
    };
    return options;
}

namespace {

std::filesystem::path in_the_players_folder(const char* name, const char* without_one) {
    char* folder = SDL_GetPrefPath("", "open-dlords");
    if (folder == nullptr) {
        throw std::runtime_error(without_one);
    }
    const std::filesystem::path path = formats::path_of(folder) / name;
    SDL_free(folder);
    return path;
}

const char* folder_of(bool is_steam_version) { return is_steam_version ? "steam" : "collectors"; }

} // namespace

std::filesystem::path default_import_dir(bool is_steam_version) {
    return in_the_players_folder("imported", "no folder for the imported data; give one with --import-dir") /
           folder_of(is_steam_version);
}

std::filesystem::path save_dir(bool is_steam_version) {
    return in_the_players_folder("saves", "no folder for the saved games") / folder_of(is_steam_version);
}

std::filesystem::path settings_file() { return in_the_players_folder("settings.json", "no folder for the settings"); }

} // namespace odl::platform

#include "window.h"

#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>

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

Window::Window(VkExtent2D size)
    : handle(SDL_CreateWindow("dlview", static_cast<int>(size.width), static_cast<int>(size.height),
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

odl::render::Colour clear_colour(const std::optional<odl::level::Fog>& fog) {
    return fog ? odl::render::Colour{fog->colour[0], fog->colour[1], fog->colour[2], 1.0F} : background;
}

float aspect(VkExtent2D size) {
    return size.height == 0 ? 1.0F : static_cast<float>(size.width) / static_cast<float>(size.height);
}

bool is_unwanted_repeat(const SDL_KeyboardEvent& key) {
    constexpr std::array repeating{SDLK_LEFT, SDLK_RIGHT, SDLK_UP, SDLK_DOWN, SDLK_PAGEUP, SDLK_PAGEDOWN,
                                   SDLK_HOME, SDLK_END, SDLK_N, SDLK_P, SDLK_V, SDLK_C,
                                   SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5};
    return key.repeat && std::ranges::find(repeating, key.key) == repeating.end();
}

odl::render::DeviceOptions for_window(odl::render::DeviceOptions options, const Window& window) {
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

int finish(const odl::render::Device& device) {
    if (device.validation_messages() != 0) {
        std::cerr << "dlview: Vulkan's validation layer found fault " << device.validation_messages() << " times\n";
        return 3;
    }
    return 0;
}

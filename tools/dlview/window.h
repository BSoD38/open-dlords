#pragma once

#include "engine/level/fog.h"
#include "engine/render/device.h"
#include "engine/render/targets.h"

#include <SDL3/SDL.h>

#include <optional>

inline constexpr odl::render::Colour background{0.16F, 0.18F, 0.22F, 1.0F};

struct Sdl {
    Sdl();
    ~Sdl();
    Sdl(const Sdl&) = delete;
    Sdl& operator=(const Sdl&) = delete;
};

struct Window {
    explicit Window(VkExtent2D size);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    VkExtent2D pixels() const;

    SDL_Window* handle;
};

// The game clears to the colour of the fog, where there is one.
odl::render::Colour clear_colour(const std::optional<odl::level::Fog>& fog);

// Width over height.
float aspect(VkExtent2D size);

// Whether a key that is held down is to do its work only once: any but those that step through
// something or launch an effect.
bool is_unwanted_repeat(const SDL_KeyboardEvent& key);

// `options` with what a device needs to draw to the window, which must outlive the device.
odl::render::DeviceOptions for_window(odl::render::DeviceOptions options, const Window& window);

// The viewer's exit code once it has drawn: 3 when Vulkan's validation layer found fault.
int finish(const odl::render::Device& device);

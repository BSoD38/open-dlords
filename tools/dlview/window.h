#pragma once

#include "engine/render/device.h"

#include <SDL3/SDL.h>

// Whether a key that is held down is to do its work only once: any but those that step through
// something or launch an effect.
bool is_unwanted_repeat(const SDL_KeyboardEvent& key);

// The viewer's exit code once it has drawn: 3 when Vulkan's validation layer found fault.
int finish(const odl::render::Device& device);

#pragma once

#include "engine/render/device.h"

#include <SDL3/SDL.h>

// Whether to ignore a key-repeat event. True for every repeated key except those that step through something or
// launch an effect.
bool is_unwanted_repeat(const SDL_KeyboardEvent& key);

// The viewer's exit code after drawing: 3 if the Vulkan validation layer reported messages.
int finish(const odl::render::Device& device);

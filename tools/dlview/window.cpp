#include "window.h"

#include <algorithm>
#include <array>
#include <iostream>

bool is_unwanted_repeat(const SDL_KeyboardEvent& key) {
    constexpr std::array repeating{SDLK_LEFT, SDLK_RIGHT, SDLK_UP, SDLK_DOWN, SDLK_PAGEUP, SDLK_PAGEDOWN,
                                   SDLK_HOME, SDLK_END, SDLK_N, SDLK_P, SDLK_V, SDLK_C,
                                   SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5};
    return key.repeat && std::ranges::find(repeating, key.key) == repeating.end();
}

int finish(const odl::render::Device& device) {
    if (device.validation_messages() != 0) {
        std::cerr << "dlview: Vulkan's validation layer found fault " << device.validation_messages() << " times\n";
        return 3;
    }
    return 0;
}

#pragma once

#include "engine/render/device.h"

#include <SDL3/SDL.h>

namespace odl::platform {

// Dear ImGui over what a window shows: its one context, which hears of the window's events and is
// drawn with the window's device. A program calls ImGui between `begin_frame` and `draw` for its
// debug windows.
class Overlay {
public:
    // The window and the device have to outlive it. There is one at a time.
    Overlay(SDL_Window* window, const render::Device& device, VkRenderPass render_pass);
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void handle(const SDL_Event& event);
    // Starts a frame, and drops one that was started and not drawn.
    void begin_frame();
    // Ends the frame and draws it. To be called inside the render pass, after everything else.
    void draw(VkCommandBuffer commands);

private:
    const render::Device& device_;
    bool frame_begun_ = false;
};

} // namespace odl::platform

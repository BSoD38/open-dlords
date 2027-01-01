#pragma once

#include "engine/render/device.h"

#include <SDL3/SDL.h>

namespace odl::platform {

// Dear ImGui drawn over a window's contents. It owns the ImGui context, which receives the window's
// events and is drawn with the window's device. For debug windows, a program makes ImGui calls
// between `begin_frame` and `draw`.
class Overlay {
public:
    // The window and the device must outlive it. Only one can exist at a time.
    Overlay(SDL_Window* window, const render::Device& device, VkRenderPass render_pass);
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void handle(const SDL_Event& event);
    // From then on Dear ImGui does not change the cursor of the mouse.
    void leave_the_cursor();
    // Starts a frame, discarding a frame that was started and not drawn.
    void begin_frame();
    // Ends and draws the frame. Call it inside the render pass, after everything else.
    void draw(VkCommandBuffer commands);

private:
    const render::Device& device_;
    bool frame_begun_ = false;
};

} // namespace odl::platform

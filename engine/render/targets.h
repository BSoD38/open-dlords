#pragma once

#include "engine/formats/picture.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"

#include <array>
#include <functional>
#include <optional>
#include <vector>

namespace odl::render {

using Colour = std::array<float, 4>;
// Records what a frame draws. Called inside the target's render pass.
using DrawFrame = std::function<void(VkCommandBuffer commands, VkExtent2D extent)>;

// Colours are kept as the game keeps them: the numbers of the textures go to the screen as
// they are, and blending works on those numbers.

// In milliseconds.
struct DrawTimes {
    // What the program spends on the frame's commands.
    double recording = 0;
    // From the first of the frame's work on the graphics device to the last. Nothing when the
    // device cannot say.
    std::optional<double> on_the_device;
};

class PictureTarget {
public:
    PictureTarget(const Device& device, VkExtent2D extent);
    ~PictureTarget();
    PictureTarget(const PictureTarget&) = delete;
    PictureTarget& operator=(const PictureTarget&) = delete;

    VkRenderPass render_pass() const { return render_pass_; }
    VkExtent2D extent() const { return extent_; }
    formats::Picture render(const DrawFrame& draw, const Colour& background);
    // Draws a frame and waits for it without reading the picture back, to time the drawing.
    DrawTimes draw(const DrawFrame& draw, const Colour& background);

private:
    void destroy();

    const Device& device_;
    VkExtent2D extent_;
    Image colour_;
    Image depth_;
    Buffer pixels_;
    VkRenderPass render_pass_ = VK_NULL_HANDLE;
    VkFramebuffer framebuffer_ = VK_NULL_HANDLE;
    VkQueryPool stamps_ = VK_NULL_HANDLE;
};

// Draws frames to the window whose surface the device was made with.
class WindowTarget {
public:
    // `extent` is the window's size in pixels, used when the surface does not give its own.
    // Without `wait_for_display` frames are shown as fast as they are drawn, where the window
    // system allows it.
    WindowTarget(const Device& device, VkExtent2D extent, bool wait_for_display = true);
    ~WindowTarget();
    WindowTarget(const WindowTarget&) = delete;
    WindowTarget& operator=(const WindowTarget&) = delete;

    VkRenderPass render_pass() const { return render_pass_; }
    VkExtent2D extent() const { return extent_; }
    void resize(VkExtent2D extent);
    // False when nothing was shown, as with a window that has no area.
    bool render(const DrawFrame& draw, const Colour& background);

private:
    void make_swapchain();
    void destroy_swapchain();
    void destroy();

    const Device& device_;
    VkExtent2D wanted_;
    bool wait_for_display_;
    VkExtent2D extent_{};
    VkSurfaceFormatKHR format_{};
    VkRenderPass render_pass_ = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    std::vector<VkImageView> views_;
    std::vector<VkFramebuffer> framebuffers_;
    std::vector<VkSemaphore> drawn_;
    Image depth_;
    VkSemaphore acquired_ = VK_NULL_HANDLE;
    VkFence done_ = VK_NULL_HANDLE;
    VkCommandBuffer commands_ = VK_NULL_HANDLE;
    bool stale_ = false;
};

} // namespace odl::render

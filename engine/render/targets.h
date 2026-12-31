#pragma once

#include "engine/formats/image.h"
#include "engine/render/device.h"
#include "engine/render/gpu_memory.h"

#include <array>
#include <functional>
#include <optional>
#include <vector>

namespace odl::render {

using Colour = std::array<float, 4>;
// Records a frame's draw commands. Called inside the target's render pass.
using DrawFrame = std::function<void(VkCommandBuffer commands, VkExtent2D extent)>;

// No colour-space conversion, as in the game: texel values reach the framebuffer unchanged, and
// blending works on those values.

// In milliseconds.
struct DrawTimes {
    // CPU time spent recording the frame's commands.
    double cpu = 0;
    // GPU time from the start of the frame's commands to their end. Empty when the device has no
    // timestamps.
    std::optional<double> gpu;
};

class OffscreenTarget {
public:
    // A pipeline made for the render pass of another target can draw here when both have the same colour format.
    OffscreenTarget(const Device& device, VkExtent2D extent, VkFormat colour_format = VK_FORMAT_R8G8B8A8_UNORM);
    ~OffscreenTarget();
    OffscreenTarget(const OffscreenTarget&) = delete;
    OffscreenTarget& operator=(const OffscreenTarget&) = delete;

    VkRenderPass render_pass() const { return render_pass_; }
    VkExtent2D extent() const { return extent_; }
    // Waits for the frame in flight before it records, so `draw` may use what that frame's renderers use.
    formats::Image render(const DrawFrame& draw, const Colour& background);
    // Renders a frame and waits for it without reading it back, to time the rendering.
    DrawTimes draw(const DrawFrame& draw, const Colour& background);

private:
    void destroy();

    const Device& device_;
    VkExtent2D extent_;
    VkFormat colour_format_;
    Image colour_;
    Image depth_;
    Buffer pixels_;
    VkRenderPass render_pass_ = VK_NULL_HANDLE;
    VkFramebuffer framebuffer_ = VK_NULL_HANDLE;
    VkQueryPool timestamp_queries_ = VK_NULL_HANDLE;
};

// Renders frames to the swapchain of the window whose surface the device was created with.
class WindowTarget {
public:
    // `extent` is the window's size in pixels, used when the surface does not report its
    // own. Without `vsync` frames are presented as fast as they are rendered, where the
    // window system allows it.
    WindowTarget(const Device& device, VkExtent2D extent, bool vsync = true);
    ~WindowTarget();
    WindowTarget(const WindowTarget&) = delete;
    WindowTarget& operator=(const WindowTarget&) = delete;

    VkRenderPass render_pass() const { return render_pass_; }
    VkFormat colour_format() const { return format_.format; }
    VkExtent2D extent() const { return extent_; }
    void resize(VkExtent2D extent);
    // False when nothing was presented, as with a zero-area window.
    bool render(const DrawFrame& draw, const Colour& background);

private:
    void make_swapchain();
    void destroy_swapchain();
    void destroy();

    const Device& device_;
    VkExtent2D wanted_;
    bool vsync_;
    VkExtent2D extent_{};
    VkSurfaceFormatKHR format_{};
    VkRenderPass render_pass_ = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    std::vector<VkImageView> views_;
    std::vector<VkFramebuffer> framebuffers_;
    std::vector<VkSemaphore> drawn_;
    Image depth_;
    VkSemaphore acquired_ = VK_NULL_HANDLE;
    VkCommandBuffer commands_ = VK_NULL_HANDLE;
    bool swapchain_out_of_date_ = false;
};

} // namespace odl::render

#include "engine/render/targets.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>

namespace odl::render {

namespace {


VkImageAspectFlags depth_aspects(VkFormat format) {
    const bool stencil = format == VK_FORMAT_D24_UNORM_S8_UINT || format == VK_FORMAT_D32_SFLOAT_S8_UINT;
    return stencil ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_DEPTH_BIT;
}

Image depth_buffer(const Device& device, VkExtent2D extent) {
    const auto format = device.depth_format();
    return Image(device, extent, format, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, depth_aspects(format));
}

// The render passes of two targets differ in `final_layout` alone, and in nothing else if they have the same colour
// format: a pipeline that is made for one of them can then draw into the other. So each has the dependency for
// copying the colour attachment out once the pass has ended, whether its target does that or not.
VkRenderPass make_render_pass(const Device& device, VkFormat colour_format, VkImageLayout final_layout) {
    std::array<VkAttachmentDescription, 2> attachments{};
    attachments[0].format = colour_format;
    attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[0].finalLayout = final_layout;
    attachments[1].format = device.depth_format();
    attachments[1].samples = VK_SAMPLE_COUNT_1_BIT;
    attachments[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachments[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachments[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    const VkAttachmentReference colour{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference depth{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colour;
    subpass.pDepthStencilAttachment = &depth;

    std::array<VkSubpassDependency, 2> dependencies{};
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask =
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependencies[0].dstStageMask = dependencies[0].srcStageMask;
    dependencies[0].dstAccessMask =
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = static_cast<std::uint32_t>(attachments.size());
    info.pAttachments = attachments.data();
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = static_cast<std::uint32_t>(dependencies.size());
    info.pDependencies = dependencies.data();
    VkRenderPass pass = VK_NULL_HANDLE;
    check(vkCreateRenderPass(device.handle(), &info, nullptr, &pass), "make a render pass");
    return pass;
}

VkFramebuffer make_framebuffer(const Device& device, VkRenderPass pass, VkImageView colour, VkImageView depth,
                               VkExtent2D extent) {
    const std::array<VkImageView, 2> views{colour, depth};
    VkFramebufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    info.renderPass = pass;
    info.attachmentCount = static_cast<std::uint32_t>(views.size());
    info.pAttachments = views.data();
    info.width = extent.width;
    info.height = extent.height;
    info.layers = 1;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    check(vkCreateFramebuffer(device.handle(), &info, nullptr, &framebuffer), "make a framebuffer");
    return framebuffer;
}

void draw_in_pass(VkCommandBuffer commands, VkRenderPass pass, VkFramebuffer framebuffer, VkExtent2D extent,
                  const DrawFrame& draw, const Colour& background) {
    std::array<VkClearValue, 2> cleared{};
    cleared[0].color = {{background[0], background[1], background[2], background[3]}};
    cleared[1].depthStencil = {0.0F, 0};
    VkRenderPassBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin.renderPass = pass;
    begin.framebuffer = framebuffer;
    begin.renderArea = {{0, 0}, extent};
    begin.clearValueCount = static_cast<std::uint32_t>(cleared.size());
    begin.pClearValues = cleared.data();
    vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
    draw(commands, extent);
    vkCmdEndRenderPass(commands);
}

VkSurfaceFormatKHR choose_format(const Device& device) {
    std::uint32_t count = 0;
    check(vkGetPhysicalDeviceSurfaceFormatsKHR(device.physical(), device.surface(), &count, nullptr),
          "list the window's formats");
    std::vector<VkSurfaceFormatKHR> formats(count);
    check(vkGetPhysicalDeviceSurfaceFormatsKHR(device.physical(), device.surface(), &count, formats.data()),
          "list the window's formats");
    if (formats.empty()) {
        throw RenderError("vulkan: the window has no format to draw in");
    }
    for (const VkFormat wanted : {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM}) {
        for (const auto& format : formats) {
            if (format.format == wanted && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                return format;
            }
        }
    }
    return formats.front();
}

// A present mode that does not wait for vsync, if the surface has one, preferring one without
// tearing. Otherwise FIFO.
VkPresentModeKHR fastest_present_mode(const Device& device) {
    std::uint32_t count = 0;
    check(vkGetPhysicalDeviceSurfacePresentModesKHR(device.physical(), device.surface(), &count, nullptr),
          "list the surface's present modes");
    std::vector<VkPresentModeKHR> modes(count);
    check(vkGetPhysicalDeviceSurfacePresentModesKHR(device.physical(), device.surface(), &count, modes.data()),
          "list the surface's present modes");
    for (const VkPresentModeKHR wanted : {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR}) {
        if (std::find(modes.begin(), modes.end(), wanted) != modes.end()) {
            return wanted;
        }
    }
    return VK_PRESENT_MODE_FIFO_KHR;
}

} // namespace

OffscreenTarget::OffscreenTarget(const Device& device, VkExtent2D extent, VkFormat colour_format)
    : device_(device), extent_(extent), colour_format_(colour_format),
      colour_(device, extent, colour_format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
              VK_IMAGE_ASPECT_COLOR_BIT),
      depth_(depth_buffer(device, extent)),
      pixels_(device, VkDeviceSize{extent.width} * extent.height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
              Buffer::Memory::mapped_readback) {
    try {
        render_pass_ = make_render_pass(device, colour_format, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        framebuffer_ = make_framebuffer(device, render_pass_, colour_.view(), depth_.view(), extent);
        if (device.nanoseconds_between(0, 0)) {
            VkQueryPoolCreateInfo stamps{};
            stamps.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
            stamps.queryType = VK_QUERY_TYPE_TIMESTAMP;
            stamps.queryCount = 2;
            check(vkCreateQueryPool(device.handle(), &stamps, nullptr, &timestamp_queries_),
                  "create the timestamp query pool");
        }
    } catch (...) {
        destroy();
        throw;
    }
}

OffscreenTarget::~OffscreenTarget() {
    destroy();
}

void OffscreenTarget::destroy() {
    if (timestamp_queries_ != VK_NULL_HANDLE) {
        vkDestroyQueryPool(device_.handle(), timestamp_queries_, nullptr);
    }
    if (framebuffer_ != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(device_.handle(), framebuffer_, nullptr);
    }
    if (render_pass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device_.handle(), render_pass_, nullptr);
    }
}

formats::Image OffscreenTarget::render(const DrawFrame& draw, const Colour& background) {
    device_.await_frame();
    device_.run([&](VkCommandBuffer commands) {
        draw_in_pass(commands, render_pass_, framebuffer_, extent_, draw, background);
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {extent_.width, extent_.height, 1};
        vkCmdCopyImageToBuffer(commands, colour_.handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pixels_.handle(), 1,
                               &region);
        VkMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &barrier, 0,
                             nullptr, 0, nullptr);
    });
    formats::Image image;
    image.width = extent_.width;
    image.height = extent_.height;
    image.rgba.assign(pixels_.data(), pixels_.data() + pixels_.size());
    for (std::size_t alpha = 3; alpha < image.rgba.size(); alpha += 4) {
        image.rgba[alpha] = std::byte{0xFF};
        if (colour_format_ == VK_FORMAT_B8G8R8A8_UNORM) {
            std::swap(image.rgba[alpha - 3], image.rgba[alpha - 1]);
        }
    }
    return image;
}

DrawTimes OffscreenTarget::draw(const DrawFrame& draw, const Colour& background) {
    DrawTimes times;
    device_.run([&](VkCommandBuffer commands) {
        const auto start = std::chrono::steady_clock::now();
        if (timestamp_queries_ != VK_NULL_HANDLE) {
            vkCmdResetQueryPool(commands, timestamp_queries_, 0, 2);
            vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, timestamp_queries_, 0);
        }
        draw_in_pass(commands, render_pass_, framebuffer_, extent_, draw, background);
        if (timestamp_queries_ != VK_NULL_HANDLE) {
            vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, timestamp_queries_, 1);
        }
        times.cpu = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    });
    if (timestamp_queries_ != VK_NULL_HANDLE) {
        std::array<std::uint64_t, 2> stamps{};
        check(vkGetQueryPoolResults(device_.handle(), timestamp_queries_, 0, 2, sizeof(stamps), stamps.data(),
                                    sizeof(stamps[0]),
                                    VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT),
              "read the timestamp queries");
        if (const auto taken = device_.nanoseconds_between(stamps[0], stamps[1])) {
            times.gpu = *taken * 1e-6;
        }
    }
    return times;
}

WindowTarget::WindowTarget(const Device& device, VkExtent2D extent, bool vsync)
    : device_(device), wanted_(extent), vsync_(vsync) {
    try {
        format_ = choose_format(device);
        render_pass_ = make_render_pass(device, format_.format, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);

        VkSemaphoreCreateInfo semaphore{};
        semaphore.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        check(vkCreateSemaphore(device.handle(), &semaphore, nullptr, &acquired_), "make a semaphore");
        VkCommandBufferAllocateInfo allocate{};
        allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocate.commandPool = device.command_pool();
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = 1;
        check(vkAllocateCommandBuffers(device.handle(), &allocate, &commands_), "make a command buffer");
        make_swapchain();
    } catch (...) {
        destroy();
        throw;
    }
}

WindowTarget::~WindowTarget() {
    destroy();
}

void WindowTarget::destroy() {
    vkDeviceWaitIdle(device_.handle());
    destroy_swapchain();
    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_.handle(), swapchain_, nullptr);
    }
    if (commands_ != VK_NULL_HANDLE) {
        vkFreeCommandBuffers(device_.handle(), device_.command_pool(), 1, &commands_);
    }
    if (acquired_ != VK_NULL_HANDLE) {
        vkDestroySemaphore(device_.handle(), acquired_, nullptr);
    }
    if (render_pass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device_.handle(), render_pass_, nullptr);
    }
}

void WindowTarget::destroy_swapchain() {
    for (const auto framebuffer : framebuffers_) {
        vkDestroyFramebuffer(device_.handle(), framebuffer, nullptr);
    }
    for (const auto view : views_) {
        vkDestroyImageView(device_.handle(), view, nullptr);
    }
    for (const auto semaphore : drawn_) {
        vkDestroySemaphore(device_.handle(), semaphore, nullptr);
    }
    framebuffers_.clear();
    views_.clear();
    drawn_.clear();
    depth_ = Image();
}

void WindowTarget::make_swapchain() {
    destroy_swapchain();
    VkSurfaceCapabilitiesKHR surface{};
    check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device_.physical(), device_.surface(), &surface),
          "get the surface's capabilities");
    VkExtent2D extent = surface.currentExtent;
    if (extent.width == std::numeric_limits<std::uint32_t>::max()) {
        extent.width = std::clamp(wanted_.width, surface.minImageExtent.width, surface.maxImageExtent.width);
        extent.height = std::clamp(wanted_.height, surface.minImageExtent.height, surface.maxImageExtent.height);
    }
    const VkSwapchainKHR old = swapchain_;
    swapchain_ = VK_NULL_HANDLE;
    extent_ = extent;
    if (extent.width == 0 || extent.height == 0) {
        if (old != VK_NULL_HANDLE) {
            vkDestroySwapchainKHR(device_.handle(), old, nullptr);
        }
        return;
    }

    VkSwapchainCreateInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    info.surface = device_.surface();
    info.minImageCount = surface.minImageCount + 1;
    if (surface.maxImageCount != 0) {
        info.minImageCount = std::min(info.minImageCount, surface.maxImageCount);
    }
    info.imageFormat = format_.format;
    info.imageColorSpace = format_.colorSpace;
    info.imageExtent = extent;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform = surface.currentTransform;
    info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    for (const auto alpha : {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
                             VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR}) {
        if ((surface.supportedCompositeAlpha & alpha) != 0) {
            info.compositeAlpha = alpha;
            break;
        }
    }
    info.presentMode = vsync_ ? VK_PRESENT_MODE_FIFO_KHR : fastest_present_mode(device_);
    info.clipped = VK_TRUE;
    info.oldSwapchain = old;
    const VkResult made = vkCreateSwapchainKHR(device_.handle(), &info, nullptr, &swapchain_);
    if (old != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_.handle(), old, nullptr);
    }
    check(made, "create the swapchain");

    std::uint32_t count = 0;
    check(vkGetSwapchainImagesKHR(device_.handle(), swapchain_, &count, nullptr), "get the swapchain's images");
    std::vector<VkImage> images(count);
    check(vkGetSwapchainImagesKHR(device_.handle(), swapchain_, &count, images.data()), "get the swapchain's images");

    depth_ = depth_buffer(device_, extent);
    for (const auto image : images) {
        VkImageViewCreateInfo view{};
        view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view.image = image;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = format_.format;
        view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        views_.push_back(VK_NULL_HANDLE);
        check(vkCreateImageView(device_.handle(), &view, nullptr, &views_.back()), "make a view of the window's image");
        framebuffers_.push_back(make_framebuffer(device_, render_pass_, views_.back(), depth_.view(), extent));
        VkSemaphoreCreateInfo semaphore{};
        semaphore.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        drawn_.push_back(VK_NULL_HANDLE);
        check(vkCreateSemaphore(device_.handle(), &semaphore, nullptr, &drawn_.back()), "make a semaphore");
    }
}

void WindowTarget::resize(VkExtent2D extent) {
    wanted_ = extent;
    swapchain_out_of_date_ = true;
}

bool WindowTarget::render(const DrawFrame& draw, const Colour& background) {
    if (swapchain_out_of_date_ || swapchain_ == VK_NULL_HANDLE) {
        device_.wait_idle();
        make_swapchain();
        swapchain_out_of_date_ = false;
    }
    if (swapchain_ == VK_NULL_HANDLE) {
        return false;
    }
    device_.await_frame();

    std::uint32_t image = 0;
    const VkResult acquired = vkAcquireNextImageKHR(device_.handle(), swapchain_, std::numeric_limits<std::uint64_t>::max(),
                                                    acquired_, VK_NULL_HANDLE, &image);
    if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
        swapchain_out_of_date_ = true;
        return false;
    }
    if (acquired != VK_SUBOPTIMAL_KHR) {
        check(acquired, "acquire a swapchain image");
    }

    check(vkResetCommandBuffer(commands_, 0), "reset the frame's commands");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(commands_, &begin), "begin the frame's commands");
    draw_in_pass(commands_, render_pass_, framebuffers_[image], extent_, draw, background);
    check(vkEndCommandBuffer(commands_), "end the frame's commands");

    const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &acquired_;
    submit.pWaitDstStageMask = &wait_stage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &commands_;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &drawn_[image];
    device_.submit_frame(submit);

    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &drawn_[image];
    present.swapchainCount = 1;
    present.pSwapchains = &swapchain_;
    present.pImageIndices = &image;
    const VkResult presented = vkQueuePresentKHR(device_.queue(), &present);
    if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR || acquired == VK_SUBOPTIMAL_KHR) {
        swapchain_out_of_date_ = true;
    } else {
        check(presented, "present the frame");
    }
    return true;
}

} // namespace odl::render

#include "texture_upload.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace odl::render {

namespace {

constexpr VkFormat texture_format = VK_FORMAT_R8G8B8A8_UNORM;

void change_layout(VkCommandBuffer commands, const Image& image, VkImageLayout from, VkImageLayout to) {
    const bool filling = to == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = filling ? 0 : VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = filling ? VK_ACCESS_TRANSFER_WRITE_BIT : VK_ACCESS_SHADER_READ_BIT;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image.handle();
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, image.mip_levels(), 0, 1};
    vkCmdPipelineBarrier(commands, filling ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT,
                         filling ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr,
                         0, nullptr, 1, &barrier);
}

struct Level {
    VkExtent2D extent;
    std::span<const std::byte> bytes;
};

// A texture with those levels of detail, largest first.
Image upload(const Device& device, VkFormat format, std::span<const Level> levels) {
    VkDeviceSize size = 0;
    for (const auto& level : levels) {
        size += level.bytes.size();
    }
    const Buffer staging(device, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::vector<VkBufferImageCopy> regions;
    VkDeviceSize offset = 0;
    for (std::uint32_t i = 0; i < levels.size(); ++i) {
        std::memcpy(staging.data() + offset, levels[i].bytes.data(), levels[i].bytes.size());
        VkBufferImageCopy region{};
        region.bufferOffset = offset;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};
        region.imageExtent = {levels[i].extent.width, levels[i].extent.height, 1};
        regions.push_back(region);
        offset += levels[i].bytes.size();
    }
    Image image(device, levels.front().extent, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(levels.size()));
    device.run([&](VkCommandBuffer commands) {
        change_layout(commands, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        vkCmdCopyBufferToImage(commands, staging.handle(), image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<std::uint32_t>(regions.size()), regions.data());
        change_layout(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    return image;
}

} // namespace

VkShaderModule make_shader(const Device& device, std::span<const std::uint32_t> code) {
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = code.size_bytes();
    info.pCode = code.data();
    VkShaderModule shader = VK_NULL_HANDLE;
    check(vkCreateShaderModule(device.handle(), &info, nullptr, &shader), "load a shader");
    return shader;
}

bool can_upload(std::span<const formats::Picture> levels) {
    if (levels.empty() || levels.front().width > formats::Picture::max_side ||
        levels.front().height > formats::Picture::max_side) {
        return false;
    }
    std::uint32_t width = levels.front().width;
    std::uint32_t height = levels.front().height;
    for (const auto& level : levels) {
        if (width == 0 || height == 0 || level.width != width || level.height != height ||
            level.rgba.size() != std::size_t{width} * height * 4) {
            return false;
        }
        const bool smallest = width == 1 && height == 1;
        width = smallest ? 0 : std::max(width / 2, 1U);
        height = smallest ? 0 : std::max(height / 2, 1U);
    }
    return true;
}

Image upload_texture(const Device& device, std::span<const formats::Picture> levels) {
    if (!can_upload(levels)) {
        throw RenderError("a texture whose pictures do not fit together");
    }
    std::vector<Level> parts;
    for (const auto& level : levels) {
        parts.push_back({{level.width, level.height}, std::as_bytes(std::span(level.rgba))});
    }
    return upload(device, texture_format, parts);
}

Image upload_signed_pairs(const Device& device, VkExtent2D extent, std::span<const std::int8_t> pairs) {
    if (extent.width == 0 || extent.height == 0 || extent.width > formats::Picture::max_side ||
        extent.height > formats::Picture::max_side || pairs.size() != std::size_t{extent.width} * extent.height * 2) {
        throw RenderError("a texture whose parts do not fit its size");
    }
    const Level whole{extent, std::as_bytes(pairs)};
    return upload(device, VK_FORMAT_R8G8_SNORM, std::span(&whole, 1));
}

} // namespace odl::render

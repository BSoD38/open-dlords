#include "engine/render/texture_upload.h"

#include "engine/formats/mip_levels.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace odl::render {

namespace {

constexpr VkFormat texture_format = VK_FORMAT_R8G8B8A8_UNORM;

// Transitions layers so that they can be copied into or sampled, after the commands that may use them
// have completed. A transition from `VK_IMAGE_LAYOUT_UNDEFINED` discards their contents.
void change_layout(VkCommandBuffer commands, const Image& image, VkImageLayout from, VkImageLayout to,
                   std::uint32_t first_layer, std::uint32_t layer_count) {
    const bool filled = from == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    const bool filling = to == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = filled ? VK_ACCESS_TRANSFER_WRITE_BIT : 0;
    barrier.dstAccessMask = filling ? VK_ACCESS_TRANSFER_WRITE_BIT : VK_ACCESS_SHADER_READ_BIT;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image.handle();
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, image.mip_levels(), first_layer, layer_count};
    vkCmdPipelineBarrier(commands, filled ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         filling ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr,
                         0, nullptr, 1, &barrier);
}

struct Level {
    std::uint32_t layer;
    std::uint32_t level;
    VkExtent2D extent;
    std::span<const std::byte> bytes;
};

void fill_layers(const Device& device, const Image& image, std::uint32_t first_layer, std::uint32_t layer_count,
                 std::span<const Level> levels) {
    VkDeviceSize size = 0;
    for (const auto& level : levels) {
        size += level.bytes.size();
    }
    const Buffer staging(device, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::vector<VkBufferImageCopy> regions;
    VkDeviceSize offset = 0;
    for (const auto& level : levels) {
        std::memcpy(staging.data() + offset, level.bytes.data(), level.bytes.size());
        VkBufferImageCopy region{};
        region.bufferOffset = offset;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level.level, level.layer, 1};
        region.imageExtent = {level.extent.width, level.extent.height, 1};
        regions.push_back(region);
        offset += level.bytes.size();
    }
    device.record([&](VkCommandBuffer commands) {
        change_layout(commands, image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, first_layer,
                      layer_count);
        vkCmdCopyBufferToImage(commands, staging.handle(), image.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<std::uint32_t>(regions.size()), regions.data());
        change_layout(commands, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      first_layer, layer_count);
    });
}

// A texture with those mip levels, largest first.
Image upload(const Device& device, VkFormat format, std::span<const Level> levels) {
    Image image(device, levels.front().extent, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(levels.size()));
    fill_layers(device, image, 0, 1, levels);
    return image;
}

std::uint32_t full_mip_count(std::uint32_t size) {
    std::uint32_t levels = 1;
    for (; size > 1; size /= 2) {
        ++levels;
    }
    return levels;
}

} // namespace

bool can_upload(std::span<const formats::Image> levels) {
    if (levels.empty() || levels.front().width > formats::Image::max_dimension ||
        levels.front().height > formats::Image::max_dimension) {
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

Image upload_texture(const Device& device, std::span<const formats::Image> levels) {
    if (!can_upload(levels)) {
        throw RenderError("a texture whose images do not fit together");
    }
    std::vector<Level> parts;
    for (std::uint32_t i = 0; i < levels.size(); ++i) {
        parts.push_back({0, i, {levels[i].width, levels[i].height}, std::as_bytes(std::span(levels[i].rgba))});
    }
    return upload(device, texture_format, parts);
}

Image upload_rg8_snorm(const Device& device, VkExtent2D extent, std::span<const std::int8_t> pairs) {
    if (extent.width == 0 || extent.height == 0 || extent.width > formats::Image::max_dimension ||
        extent.height > formats::Image::max_dimension ||
            pairs.size() != std::size_t{extent.width} * extent.height * 2) {
        throw RenderError("a texture whose parts do not fit its size");
    }
    const Level whole{0, 0, extent, std::as_bytes(pairs)};
    return upload(device, VK_FORMAT_R8G8_SNORM, std::span(&whole, 1));
}

Image make_rgb565_texture_array(const Device& device, std::uint32_t size, std::uint32_t count) {
    if (size == 0 || size > formats::Image::max_dimension || count == 0) {
        throw RenderError("a texture array without a size");
    }
    Image texture_array(device, {size, size}, VK_FORMAT_R5G6B5_UNORM_PACK16,
                        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                        full_mip_count(size), count);
    device.record([&](VkCommandBuffer commands) {
        change_layout(commands, texture_array, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0,
                      count);
    });
    return texture_array;
}

void fill_rgb565(const Device& device, const Image& texture_array, std::uint32_t number,
                 std::span<const std::vector<std::uint16_t>> levels) {
    bool fits = number < texture_array.layers() && levels.size() == texture_array.mip_levels();
    std::vector<Level> parts;
    for (std::uint32_t level = 0; fits && level < levels.size(); ++level) {
        const std::uint32_t size = std::max(texture_array.extent().width >> level, 1U);
        fits = levels[level].size() == std::size_t{size} * size;
        parts.push_back({number, level, {size, size}, std::as_bytes(std::span(levels[level]))});
    }
    if (!fits) {
        throw RenderError("a texture that does not fit its texture array");
    }
    fill_layers(device, texture_array, number, 1, parts);
}

Image upload_texture_array(const Device& device, std::span<const formats::Image> images) {
    if (images.empty()) {
        throw RenderError("a texture array without a layer");
    }
    const auto width = images.front().width;
    const auto height = images.front().height;
    std::vector<std::vector<formats::Image>> levels;
    for (const auto& image : images) {
        if (image.width != width || image.height != height || !can_upload(std::span(&image, 1))) {
            throw RenderError("a texture array of layers of different sizes");
        }
        levels.push_back(formats::mip_levels(image));
    }
    const auto count = static_cast<std::uint32_t>(images.size());
    Image texture_array(device, {width, height}, texture_format,
                        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(levels.front().size()), count);
    std::vector<Level> parts;
    for (std::uint32_t layer = 0; layer < count; ++layer) {
        for (std::uint32_t level = 0; level < levels[layer].size(); ++level) {
            const auto& image = levels[layer][level];
            parts.push_back({layer, level, {image.width, image.height}, std::as_bytes(std::span(image.rgba))});
        }
    }
    fill_layers(device, texture_array, 0, count, parts);
    return texture_array;
}

} // namespace odl::render

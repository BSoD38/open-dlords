#include "engine/render/texture_upload.h"

#include "engine/render/mip_levels.h"

#include "engine/formats/rgb565.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace odl::render {

namespace {

constexpr VkFormat texture_format = VK_FORMAT_R8G8B8A8_UNORM;

void change_layout(VkCommandBuffer commands, const Image& image, VkImageLayout from, VkImageLayout to,
                   std::uint32_t first_layer = 0, std::uint32_t layer_count = 1) {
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
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, image.mip_levels(), first_layer, layer_count};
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

// Layers of a stack, whatever is in them, made ready to be filled or to be read by a shader.
// Waits for everything that was told to read them before.
void take_layers(VkCommandBuffer commands, const Image& stack, std::uint32_t first_layer, std::uint32_t layer_count,
                 VkImageLayout to) {
    const bool filling = to == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.dstAccessMask = filling ? VK_ACCESS_TRANSFER_WRITE_BIT : VK_ACCESS_SHADER_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = stack.handle();
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, stack.mip_levels(), first_layer, layer_count};
    const VkPipelineStageFlags next = filling ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, next, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

struct LayerLevel {
    std::uint32_t layer;
    std::uint32_t level;
    Level pixels;
};

void fill_layers(const Device& device, const Image& stack, std::uint32_t first_layer, std::uint32_t layer_count,
                 std::span<const LayerLevel> parts) {
    VkDeviceSize size = 0;
    for (const auto& part : parts) {
        size += part.pixels.bytes.size();
    }
    const Buffer staging(device, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::vector<VkBufferImageCopy> regions;
    VkDeviceSize offset = 0;
    for (const auto& part : parts) {
        std::memcpy(staging.data() + offset, part.pixels.bytes.data(), part.pixels.bytes.size());
        VkBufferImageCopy region{};
        region.bufferOffset = offset;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, part.level, part.layer, 1};
        region.imageExtent = {part.pixels.extent.width, part.pixels.extent.height, 1};
        regions.push_back(region);
        offset += part.pixels.bytes.size();
    }
    device.run([&](VkCommandBuffer commands) {
        take_layers(commands, stack, first_layer, layer_count, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        vkCmdCopyBufferToImage(commands, staging.handle(), stack.handle(), VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               static_cast<std::uint32_t>(regions.size()), regions.data());
        change_layout(commands, stack, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      first_layer, layer_count);
    });
}

std::uint32_t levels_down_to_a_pixel(std::uint32_t side) {
    std::uint32_t levels = 1;
    for (; side > 1; side /= 2) {
        ++levels;
    }
    return levels;
}

std::uint16_t to_rgb565(const std::byte* rgba) {
    const auto part = [rgba](std::size_t channel, unsigned full) {
        return (std::to_integer<unsigned>(rgba[channel]) * full + 127U) / 255U;
    };
    return static_cast<std::uint16_t>((part(0, 31) << 11) | (part(1, 63) << 5) | part(2, 31));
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

Image make_rgb565_stack(const Device& device, std::uint32_t side, std::uint32_t count) {
    if (side == 0 || side > formats::Picture::max_side || count == 0) {
        throw RenderError("a stack of textures without a size");
    }
    Image stack(device, {side, side}, VK_FORMAT_R5G6B5_UNORM_PACK16,
                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                levels_down_to_a_pixel(side), count);
    device.run([&](VkCommandBuffer commands) {
        take_layers(commands, stack, 0, count, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    return stack;
}

void fill_rgb565(const Device& device, const Image& stack, std::uint32_t number,
                 std::span<const std::uint16_t> pixels) {
    const auto side = stack.extent().width;
    if (number >= stack.layers() || pixels.size() != std::size_t{side} * side) {
        throw RenderError("a texture that does not fit its stack");
    }
    formats::Picture whole;
    whole.width = side;
    whole.height = side;
    whole.rgba.reserve(pixels.size() * 4);
    for (const auto pixel : pixels) {
        const auto rgb = formats::rgb565_to_rgb888(pixel);
        whole.rgba.insert(whole.rgba.end(),
                          {std::byte{rgb[0]}, std::byte{rgb[1]}, std::byte{rgb[2]}, std::byte{255}});
    }
    const auto levels = mip_levels(whole);
    std::vector<std::vector<std::uint16_t>> smaller(levels.size());
    std::vector<LayerLevel> parts{{number, 0, {{side, side}, std::as_bytes(pixels)}}};
    for (std::uint32_t level = 1; level < levels.size(); ++level) {
        const auto& picture = levels[level];
        smaller[level].reserve(std::size_t{picture.width} * picture.height);
        for (std::size_t at = 0; at < picture.rgba.size(); at += 4) {
            smaller[level].push_back(to_rgb565(&picture.rgba[at]));
        }
        parts.push_back({number, level, {{picture.width, picture.height}, std::as_bytes(std::span(smaller[level]))}});
    }
    fill_layers(device, stack, number, 1, parts);
}

Image upload_stack(const Device& device, std::span<const formats::Picture> pictures) {
    if (pictures.empty()) {
        throw RenderError("a stack of textures without a texture");
    }
    const auto width = pictures.front().width;
    const auto height = pictures.front().height;
    std::vector<std::vector<formats::Picture>> levels;
    for (const auto& picture : pictures) {
        if (picture.width != width || picture.height != height || !can_upload(std::span(&picture, 1))) {
            throw RenderError("a stack of textures that do not fit together");
        }
        levels.push_back(mip_levels(picture));
    }
    const auto count = static_cast<std::uint32_t>(pictures.size());
    Image stack(device, {width, height}, texture_format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT, static_cast<std::uint32_t>(levels.front().size()), count);
    std::vector<LayerLevel> parts;
    for (std::uint32_t layer = 0; layer < count; ++layer) {
        for (std::uint32_t level = 0; level < levels[layer].size(); ++level) {
            const auto& picture = levels[layer][level];
            parts.push_back({layer, level, {{picture.width, picture.height}, std::as_bytes(std::span(picture.rgba))}});
        }
    }
    fill_layers(device, stack, 0, count, parts);
    return stack;
}

} // namespace odl::render

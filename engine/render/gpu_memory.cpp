#include "engine/render/gpu_memory.h"

#include "engine/render/vma.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace odl::render {

Buffer::Buffer(const Device& device, VkDeviceSize size, VkBufferUsageFlags usage, Memory memory)
    : device_(&device), size_(size) {
    try {
        VkBufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = size;
        info.usage = usage;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo how{};
        how.usage = VMA_MEMORY_USAGE_AUTO;
        if (memory == Memory::device_local) {
            how.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        } else {
            how.flags = VMA_ALLOCATION_CREATE_MAPPED_BIT |
                        (memory == Memory::mapped ? VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT
                                                  : VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT);
            // Writes are visible to the GPU without an explicit flush.
            how.requiredFlags = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        }
        VmaAllocationInfo made{};
        check(vmaCreateBuffer(device.allocator(), &info, &how, &buffer_, &allocation_, &made), "make a buffer");
        mapped_ = made.pMappedData;
    } catch (...) {
        destroy();
        throw;
    }
}

Buffer::~Buffer() {
    destroy();
}

Buffer::Buffer(Buffer&& other) noexcept
    : device_(other.device_), buffer_(std::exchange(other.buffer_, VK_NULL_HANDLE)),
      allocation_(std::exchange(other.allocation_, VK_NULL_HANDLE)), mapped_(std::exchange(other.mapped_, nullptr)),
      size_(std::exchange(other.size_, 0)) {}

Buffer& Buffer::operator=(Buffer&& other) noexcept {
    if (this != &other) {
        destroy();
        device_ = other.device_;
        buffer_ = std::exchange(other.buffer_, VK_NULL_HANDLE);
        allocation_ = std::exchange(other.allocation_, VK_NULL_HANDLE);
        mapped_ = std::exchange(other.mapped_, nullptr);
        size_ = std::exchange(other.size_, 0);
    }
    return *this;
}

void Buffer::destroy() {
    if (buffer_ != VK_NULL_HANDLE) {
        device_->defer_destroy(buffer_, allocation_, size_);
    }
    buffer_ = VK_NULL_HANDLE;
    allocation_ = VK_NULL_HANDLE;
    mapped_ = nullptr;
}

Buffer device_local_buffer(const Device& device, std::span<const std::byte> bytes, VkBufferUsageFlags usage) {
    const VkDeviceSize size = std::max<VkDeviceSize>(bytes.size(), 1);
    Buffer kept(device, size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, Buffer::Memory::device_local);
    if (!bytes.empty()) {
        const Buffer written(device, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        std::memcpy(written.data(), bytes.data(), bytes.size());
        device.record([&](VkCommandBuffer commands) {
            const VkBufferCopy all{0, 0, bytes.size()};
            vkCmdCopyBuffer(commands, written.handle(), kept.handle(), 1, &all);
            VkMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
            vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1,
                                 &barrier, 0, nullptr, 0, nullptr);
        });
    }
    return kept;
}

bool make_room(const Device& device, Buffer& buffer, VkDeviceSize bytes, VkBufferUsageFlags usage) {
    if (buffer.size() >= bytes) {
        return false;
    }
    device.wait_idle();
    buffer = Buffer(device, std::max(bytes, buffer.size() * 2), usage);
    return true;
}

Image::Image(const Device& device, VkExtent2D extent, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
             std::uint32_t mip_levels, std::uint32_t array_layers)
    : device_(&device), extent_(extent), mip_levels_(mip_levels), layers_(std::max(array_layers, 1U)) {
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(device.physical(), &properties);
    const auto& limits = properties.limits;
    if (std::max(extent.width, extent.height) > limits.maxImageDimension2D || layers_ > limits.maxImageArrayLayers) {
        throw RenderError("an image larger than the graphics device supports");
    }
    try {
        VkImageCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = format;
        info.extent = {extent.width, extent.height, 1};
        info.mipLevels = mip_levels;
        info.arrayLayers = layers_;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = usage;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        VmaAllocationCreateInfo how{};
        how.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        // Attachments are large and recreated on every resize, which would fragment a block
        // shared with other allocations.
        if ((usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) != 0) {
            how.flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
        }
        check(vmaCreateImage(device.allocator(), &info, &how, &image_, &allocation_, nullptr), "make an image");

        VkImageViewCreateInfo view{};
        view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view.image = image_;
        view.viewType = array_layers == 0 ? VK_IMAGE_VIEW_TYPE_2D : VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        view.format = format;
        view.subresourceRange = {aspect, 0, mip_levels, 0, layers_};
        check(vkCreateImageView(device.handle(), &view, nullptr, &view_), "make a view of an image");
    } catch (...) {
        destroy();
        throw;
    }
}

Image::~Image() {
    destroy();
}

Image::Image(Image&& other) noexcept
    : device_(other.device_), image_(std::exchange(other.image_, VK_NULL_HANDLE)),
      allocation_(std::exchange(other.allocation_, VK_NULL_HANDLE)), view_(std::exchange(other.view_, VK_NULL_HANDLE)),
      extent_(other.extent_), mip_levels_(other.mip_levels_), layers_(other.layers_) {}

Image& Image::operator=(Image&& other) noexcept {
    if (this != &other) {
        destroy();
        device_ = other.device_;
        image_ = std::exchange(other.image_, VK_NULL_HANDLE);
        allocation_ = std::exchange(other.allocation_, VK_NULL_HANDLE);
        view_ = std::exchange(other.view_, VK_NULL_HANDLE);
        extent_ = other.extent_;
        mip_levels_ = other.mip_levels_;
        layers_ = other.layers_;
    }
    return *this;
}

void Image::destroy() {
    if (image_ != VK_NULL_HANDLE) {
        device_->defer_destroy(image_, view_, allocation_);
    }
    view_ = VK_NULL_HANDLE;
    image_ = VK_NULL_HANDLE;
    allocation_ = VK_NULL_HANDLE;
}

} // namespace odl::render

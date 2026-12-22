#pragma once

#include "odl/render/device.h"

#include <cstddef>
#include <cstdint>

namespace odl::render {

// Memory that the program writes and the graphics device reads, mapped for as long as it lives.
class Buffer {
public:
    Buffer() = default;
    Buffer(const Device& device, VkDeviceSize size, VkBufferUsageFlags usage);
    ~Buffer();
    Buffer(Buffer&& other) noexcept;
    Buffer& operator=(Buffer&& other) noexcept;

    VkBuffer handle() const { return buffer_; }
    std::byte* data() const { return static_cast<std::byte*>(mapped_); }
    VkDeviceSize size() const { return size_; }

private:
    void destroy();

    const Device* device_ = nullptr;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    void* mapped_ = nullptr;
    VkDeviceSize size_ = 0;
};

class Image {
public:
    Image() = default;
    Image(const Device& device, VkExtent2D extent, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
          std::uint32_t mip_levels = 1);
    ~Image();
    Image(Image&& other) noexcept;
    Image& operator=(Image&& other) noexcept;

    VkImage handle() const { return image_; }
    VkImageView view() const { return view_; }
    VkExtent2D extent() const { return extent_; }
    std::uint32_t mip_levels() const { return mip_levels_; }

private:
    void destroy();

    const Device* device_ = nullptr;
    VkImage image_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    VkExtent2D extent_{};
    std::uint32_t mip_levels_ = 0;
};

} // namespace odl::render

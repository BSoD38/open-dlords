#pragma once

#include "engine/render/device.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace odl::render {

// Memory that the graphics device reads. It is a part of a block that the device's allocator
// shares among many buffers. A buffer that is let go lives until the device has done with it.
class Buffer {
public:
    // `mapped` memory is the program's to write for as long as the buffer lives, and slow to
    // read: what the device writes for the program goes `mapped_to_read`. A card of its own
    // reads mapped memory across the bus each time it draws from it, so what is written once
    // and drawn from in every frame goes `on_the_device`, by `on_device`.
    enum class Memory { mapped, mapped_to_read, on_the_device };

    Buffer() = default;
    Buffer(const Device& device, VkDeviceSize size, VkBufferUsageFlags usage, Memory memory = Memory::mapped);
    ~Buffer();
    Buffer(Buffer&& other) noexcept;
    Buffer& operator=(Buffer&& other) noexcept;

    VkBuffer handle() const { return buffer_; }
    // Null for memory on the device.
    std::byte* data() const { return static_cast<std::byte*>(mapped_); }
    VkDeviceSize size() const { return size_; }

private:
    void destroy();

    const Device* device_ = nullptr;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VmaAllocation allocation_ = VK_NULL_HANDLE;
    void* mapped_ = nullptr;
    VkDeviceSize size_ = 0;
};

// A buffer on the device that holds `bytes` from the next frame on. Nothing waits for the
// device to have them: they go to it with what it is sent next.
Buffer on_device(const Device& device, std::span<const std::byte> bytes, VkBufferUsageFlags usage);

class Image {
public:
    Image() = default;
    // `stacked` is how many pictures of that size the image holds for a shader to pick from by
    // number; 0 makes a single picture.
    Image(const Device& device, VkExtent2D extent, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
          std::uint32_t mip_levels = 1, std::uint32_t stacked = 0);
    ~Image();
    Image(Image&& other) noexcept;
    Image& operator=(Image&& other) noexcept;

    VkImage handle() const { return image_; }
    VkImageView view() const { return view_; }
    VkExtent2D extent() const { return extent_; }
    std::uint32_t mip_levels() const { return mip_levels_; }
    std::uint32_t layers() const { return layers_; }

private:
    void destroy();

    const Device* device_ = nullptr;
    VkImage image_ = VK_NULL_HANDLE;
    VmaAllocation allocation_ = VK_NULL_HANDLE;
    VkImageView view_ = VK_NULL_HANDLE;
    VkExtent2D extent_{};
    std::uint32_t mip_levels_ = 0;
    std::uint32_t layers_ = 0;
};

} // namespace odl::render

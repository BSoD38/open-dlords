#pragma once

#include "engine/render/device.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace odl::render {

// A GPU buffer, sub-allocated from a memory block that the device's allocator shares among many
// buffers. Its destruction is deferred until the GPU has finished with it.
class Buffer {
public:
    // `mapped` memory stays mapped for the CPU to write for the buffer's lifetime, and is slow
    // to read back: use `mapped_readback` for data that the GPU writes for the CPU. A discrete GPU
    // reads host-visible memory across the bus each time it draws from it, so put static data that
    // is drawn every frame in `device_local` (device-local) memory, with `device_local_buffer`.
    enum class Memory { mapped, mapped_readback, device_local };

    Buffer() = default;
    Buffer(const Device& device, VkDeviceSize size, VkBufferUsageFlags usage, Memory memory = Memory::mapped);
    ~Buffer();
    Buffer(Buffer&& other) noexcept;
    Buffer& operator=(Buffer&& other) noexcept;

    VkBuffer handle() const { return buffer_; }
    // Null for device-local memory.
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

// A device-local buffer that holds `bytes` from the next frame on. The upload is not waited
// for: its copy is submitted with the next commands.
Buffer device_local_buffer(const Device& device, std::span<const std::byte> bytes, VkBufferUsageFlags usage);

// Reallocates a mapped buffer that is too small, without keeping its contents. Returns whether it did.
bool make_room(const Device& device, Buffer& buffer, VkDeviceSize bytes, VkBufferUsageFlags usage);

class Image {
public:
    Image() = default;
    // `array_layers` is the layer count of a 2D array image, which a shader indexes by layer;
    // 0 makes a plain 2D image. Throws a RenderError for more than the device supports.
    Image(const Device& device, VkExtent2D extent, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
          std::uint32_t mip_levels = 1, std::uint32_t array_layers = 0);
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

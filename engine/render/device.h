#pragma once

#include <vulkan/vulkan.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

// The Vulkan Memory Allocator's handles, whose header is kept out of this one.
VK_DEFINE_HANDLE(VmaAllocator)
VK_DEFINE_HANDLE(VmaAllocation)

namespace odl::render {

class RenderError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// Throws a RenderError that says `what` could not be done, unless the call succeeded.
void check(VkResult result, const char* what);

struct DeviceOptions {
    std::vector<const char*> instance_extensions;
    // Creates the window surface to present to. Without it the device renders offscreen only.
    std::function<VkSurfaceKHR(VkInstance)> make_surface;
    // Enables the validation layer, with synchronization validation, if it is installed.
    bool validate = false;
    // Substring of the name of the GPU to use. If empty, a hardware GPU is preferred over a
    // software one.
    std::string device_name;
};

// How device memory is allocated: as sub-allocations of large blocks.
struct MemoryUse {
    // The blocks allocated from the device, and their bytes.
    std::uint32_t blocks = 0;
    VkDeviceSize block_bytes = 0;
    // The buffers and images sub-allocated from those blocks, and their bytes.
    std::uint32_t allocation_count = 0;
    VkDeviceSize allocation_bytes = 0;
};

class Device {
public:
    // The Vulkan version requested from the instance.
    static constexpr std::uint32_t api_version = VK_API_VERSION_1_1;

    explicit Device(const DeviceOptions& options);
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    VkInstance instance() const { return instance_; }
    VkPhysicalDevice physical() const { return physical_; }
    VkDevice handle() const { return device_; }
    VkSurfaceKHR surface() const { return surface_; }
    VkQueue queue() const { return queue_; }
    std::uint32_t queue_family() const { return queue_family_; }
    VkCommandPool command_pool() const { return command_pool_; }
    // Allocates the memory of buffers and images. Thread-safe.
    VmaAllocator allocator() const { return allocator_; }
    MemoryUse memory_use() const;
    const std::string& name() const { return name_; }

    bool validating() const { return messenger_ != VK_NULL_HANDLE; }
    // The number of messages the validation layer has reported.
    std::uint32_t validation_messages() const { return validation_messages_; }

    VkFormat depth_format() const;
    // The maximum anisotropy of a sampler; 1 when anisotropic filtering is unsupported.
    float max_anisotropy() const { return max_anisotropy_; }
    // The nanoseconds from one of the queue's GPU timestamps to a later one. Empty when the queue
    // does not support timestamps.
    std::optional<double> nanoseconds_between(std::uint64_t earlier, std::uint64_t later) const;
    // The functions from here on are for the render thread only.

    // Records commands that are submitted ahead of the next frame, in recording order, without
    // waiting for them. If `commands` throws, what it recorded is discarded.
    void record(const std::function<void(VkCommandBuffer)>& commands) const;
    // Submits a frame's commands after those from `record`. One frame is in flight at a time.
    void submit_frame(const VkSubmitInfo& frame) const;
    void await_frame() const;
    // Submits commands immediately, after those from `record`, and waits until the GPU is idle.
    void run(const std::function<void(VkCommandBuffer)>& commands) const;
    void wait_idle() const;

    // Destroys a buffer or an image once the GPU has completed all work that may use it: commands
    // recorded or submitted before, and the frame in flight. Destroys it immediately when there is
    // no such work. `Buffer` and `Image` call this for what they own.
    void defer_destroy(VkBuffer buffer, VmaAllocation allocation, VkDeviceSize bytes) const;
    void defer_destroy(VkImage image, VkImageView view, VmaAllocation allocation) const;

    static std::vector<std::string> device_names();

private:
    struct Deferred {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkImage image = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
    };
    // Command buffers submitted together, and the destructions deferred while they were recorded.
    struct Batch {
        std::vector<VkCommandBuffer> commands;
        std::vector<Deferred> deferred;
        VkDeviceSize deferred_bytes = 0;
        // The batch is complete when its fence, if it has one, is signaled and `frames_required`
        // frames have completed.
        VkFence fence = VK_NULL_HANDLE;
        std::uint64_t frames_required = 0;

        bool empty() const { return commands.empty() && deferred.empty(); }
    };

    void make_instance(const DeviceOptions& options);
    void choose_physical(const DeviceOptions& options);
    void make_device();
    void destroy();
    VkCommandBuffer begin_commands() const;
    void flush() const;
    bool idle() const;
    void release(Batch& batch) const;
    void release_completed() const;
    void release_all() const;

    VkInstance instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkQueue queue_ = VK_NULL_HANDLE;
    VkCommandPool command_pool_ = VK_NULL_HANDLE;
    VmaAllocator allocator_ = VK_NULL_HANDLE;
    std::uint32_t queue_family_ = 0;
    float max_anisotropy_ = 1.0F;
    float nanoseconds_per_tick_ = 0.0F;
    std::uint32_t timestamp_bits_ = 0;
    std::string name_;
    std::atomic<std::uint32_t> validation_messages_{0};

    mutable Batch pending_;
    // In submission order. A batch is released only after all earlier ones.
    mutable std::deque<Batch> submitted_;
    mutable std::vector<VkFence> spare_fences_;
    VkFence frame_done_ = VK_NULL_HANDLE;
    mutable std::uint64_t frames_submitted_ = 0;
    mutable std::uint64_t frames_completed_ = 0;
};

} // namespace odl::render

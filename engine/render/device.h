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

// The Vulkan Memory Allocator's, whose header is kept out of this one.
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
    // Makes the surface of the window to draw to. Without it the device draws to pictures only.
    std::function<VkSurfaceKHR(VkInstance)> make_surface;
    // Has the validation layer watch every call, if the layer is installed.
    bool validate = false;
    // Part of the name of the graphics device to use. Empty: a real one before a software one.
    std::string device_name;
};

// How the memory of the device is handed out: in parts of large blocks.
struct MemoryUse {
    // The blocks taken from the device, and their bytes.
    std::uint32_t blocks = 0;
    VkDeviceSize taken = 0;
    // The buffers and images that have a part of a block, and their bytes.
    std::uint32_t parts = 0;
    VkDeviceSize used = 0;
};

class Device {
public:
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
    // Hands out the memory of buffers and images. Any thread may ask it.
    VmaAllocator allocator() const { return allocator_; }
    MemoryUse memory_use() const;
    const std::string& name() const { return name_; }

    bool validating() const { return messenger_ != VK_NULL_HANDLE; }
    // How often the validation layer has found fault.
    std::uint32_t complaints() const { return complaints_; }

    VkFormat depth_format() const;
    // The most a sampler may be told to filter along the slope of a face; 1 when it cannot.
    float max_anisotropy() const { return max_anisotropy_; }
    // The nanoseconds from one of the queue's time stamps to a later one. Nothing when the queue
    // has no time stamps.
    std::optional<double> nanoseconds_between(std::uint64_t earlier, std::uint64_t later) const;
    // What follows is for the thread that draws the frames.

    // Records commands that go to the device ahead of the next frame, in the order they were
    // recorded. Nothing waits for them. Commands that throw are left out.
    void record(const std::function<void(VkCommandBuffer)>& commands) const;
    // Submits a frame's commands behind what was recorded. One frame is in flight at a time.
    void submit_frame(const VkSubmitInfo& frame) const;
    void await_frame() const;
    // Runs commands at once, behind what was recorded, and waits until the device is idle.
    void run(const std::function<void(VkCommandBuffer)>& commands) const;
    void wait_idle() const;

    // Destroys a buffer or an image when the device has completed all that may use it: what
    // was recorded or submitted before, and the frame in flight. At once when there is none
    // of that. `Buffer` and `Image` do this for what they hold.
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
    // Commands submitted together, and what was to be destroyed while they were recorded.
    struct Batch {
        std::vector<VkCommandBuffer> commands;
        std::vector<Deferred> deferred;
        VkDeviceSize deferred_bytes = 0;
        // The batch is completed when its fence, if it has one, is signaled and that many
        // frames are completed.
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
    std::atomic<std::uint32_t> complaints_{0};

    mutable Batch pending_;
    // In the order they were submitted; one is released only after those before it.
    mutable std::deque<Batch> submitted_;
    mutable std::vector<VkFence> spare_fences_;
    VkFence frame_done_ = VK_NULL_HANDLE;
    mutable std::uint64_t frames_submitted_ = 0;
    mutable std::uint64_t frames_completed_ = 0;
};

} // namespace odl::render

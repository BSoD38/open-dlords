#pragma once

#include <vulkan/vulkan.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

// The Vulkan Memory Allocator's, whose header is kept out of this one.
VK_DEFINE_HANDLE(VmaAllocator)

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
    // Runs commands at once and waits until they are done.
    void run(const std::function<void(VkCommandBuffer)>& commands) const;
    void wait_idle() const;

    static std::vector<std::string> device_names();

private:
    void make_instance(const DeviceOptions& options);
    void choose_physical(const DeviceOptions& options);
    void make_device();
    void destroy();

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
};

} // namespace odl::render

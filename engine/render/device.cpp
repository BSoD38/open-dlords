#include "engine/render/device.h"

#include "engine/render/vma.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <optional>

namespace odl::render {

namespace {

// Pending commands are submitted without a frame once more than this many bytes of buffers await destruction.
constexpr VkDeviceSize flush_after_bytes = VkDeviceSize{32} << 20;

constexpr const char* validation_layer = "VK_LAYER_KHRONOS_validation";
// MoltenVK is only enumerated, and only works, with these two extensions.
constexpr const char* portability_enumeration = "VK_KHR_portability_enumeration";
constexpr const char* portability_subset = "VK_KHR_portability_subset";

template <typename Item, typename Enumerate>
std::vector<Item> list_of(const char* what, Enumerate enumerate) {
    std::uint32_t count = 0;
    check(enumerate(&count, nullptr), what);
    std::vector<Item> items(count);
    check(enumerate(&count, items.data()), what);
    items.resize(count);
    return items;
}

bool has_extension(const std::vector<VkExtensionProperties>& extensions, const char* name) {
    return std::any_of(extensions.begin(), extensions.end(),
                       [name](const VkExtensionProperties& e) { return std::strcmp(e.extensionName, name) == 0; });
}

std::vector<VkExtensionProperties> instance_extensions() {
    return list_of<VkExtensionProperties>("list the instance extensions", [](std::uint32_t* count, VkExtensionProperties* out) {
        return vkEnumerateInstanceExtensionProperties(nullptr, count, out);
    });
}

std::vector<VkExtensionProperties> device_extensions(VkPhysicalDevice device) {
    return list_of<VkExtensionProperties>("list the device extensions", [device](std::uint32_t* count, VkExtensionProperties* out) {
        return vkEnumerateDeviceExtensionProperties(device, nullptr, count, out);
    });
}

std::vector<VkPhysicalDevice> physical_devices(VkInstance instance) {
    return list_of<VkPhysicalDevice>("list the GPUs", [instance](std::uint32_t* count, VkPhysicalDevice* out) {
        return vkEnumeratePhysicalDevices(instance, count, out);
    });
}

bool validation_installed() {
    const auto layers = list_of<VkLayerProperties>("list the layers", [](std::uint32_t* count, VkLayerProperties* out) {
        return vkEnumerateInstanceLayerProperties(count, out);
    });
    return std::any_of(layers.begin(), layers.end(),
                       [](const VkLayerProperties& layer) { return std::strcmp(layer.layerName, validation_layer) == 0; });
}

VKAPI_ATTR VkBool32 VKAPI_CALL on_message(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT,
                                          const VkDebugUtilsMessengerCallbackDataEXT* data, void* user) {
    static_cast<std::atomic<std::uint32_t>*>(user)->fetch_add(1);
    std::fprintf(stderr, "vulkan: %s\n", data->pMessage);
    return VK_FALSE;
}

VkDebugUtilsMessengerCreateInfoEXT messenger_info(std::atomic<std::uint32_t>& validation_messages) {
    VkDebugUtilsMessengerCreateInfoEXT info{};
    info.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    info.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    info.pfnUserCallback = on_message;
    info.pUserData = &validation_messages;
    return info;
}

std::vector<VkQueueFamilyProperties> queue_families(VkPhysicalDevice device) {
    std::uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());
    return families;
}

std::optional<std::uint32_t> drawing_queue_family(VkPhysicalDevice device, VkSurfaceKHR surface) {
    const auto families = queue_families(device);
    for (std::uint32_t family = 0; family < families.size(); ++family) {
        if ((families[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) {
            continue;
        }
        VkBool32 presents = VK_TRUE;
        if (surface != VK_NULL_HANDLE) {
            check(vkGetPhysicalDeviceSurfaceSupportKHR(device, family, surface, &presents), "ask whether a device can present");
        }
        if (presents == VK_TRUE) {
            return family;
        }
    }
    return std::nullopt;
}

int rank_of(VkPhysicalDeviceType type) {
    switch (type) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
        return 0;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
        return 1;
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
        return 2;
    case VK_PHYSICAL_DEVICE_TYPE_CPU:
        return 4;
    default:
        return 3;
    }
}

} // namespace

void check(VkResult result, const char* what) {
    if (result != VK_SUCCESS) {
        throw RenderError(std::string("vulkan: could not ") + what + " (" + std::to_string(static_cast<int>(result)) + ")");
    }
}

Device::Device(const DeviceOptions& options) {
    try {
        make_instance(options);
        if (options.make_surface) {
            surface_ = options.make_surface(instance_);
            if (surface_ == VK_NULL_HANDLE) {
                throw RenderError("vulkan: the window gave no surface to draw to");
            }
        }
        choose_physical(options);
        make_device();
    } catch (...) {
        destroy();
        throw;
    }
}

Device::~Device() {
    destroy();
}

void Device::make_instance(const DeviceOptions& options) {
    const auto available = instance_extensions();
    auto extensions = options.instance_extensions;
    VkInstanceCreateFlags flags = 0;
    if (has_extension(available, portability_enumeration)) {
        extensions.push_back(portability_enumeration);
        flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
    const bool validate =
        options.validate && validation_installed() && has_extension(available, VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    if (validate) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        extensions.push_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
    }

    VkApplicationInfo application{};
    application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    application.pApplicationName = "open-dlords";
    application.apiVersion = api_version;

    auto messenger = messenger_info(validation_messages_);
    constexpr auto synchronization = VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT;
    VkValidationFeaturesEXT features{};
    features.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT;
    features.pNext = &messenger;
    features.enabledValidationFeatureCount = 1;
    features.pEnabledValidationFeatures = &synchronization;
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.flags = flags;
    info.pApplicationInfo = &application;
    info.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    if (validate) {
        info.pNext = &features;
        info.enabledLayerCount = 1;
        info.ppEnabledLayerNames = &validation_layer;
    }
    check(vkCreateInstance(&info, nullptr, &instance_), "start Vulkan");

    if (validate) {
        const auto create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"));
        if (create != nullptr) {
            check(create(instance_, &messenger, nullptr, &messenger_), "listen to the validation layer");
        }
    }
}

void Device::choose_physical(const DeviceOptions& options) {
    int best = 0;
    for (const auto candidate : physical_devices(instance_)) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(candidate, &properties);
        const std::string name = properties.deviceName;
        const auto family = drawing_queue_family(candidate, surface_);
        const bool presents = surface_ == VK_NULL_HANDLE ||
                              has_extension(device_extensions(candidate), VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        if (!family || !presents || name.find(options.device_name) == std::string::npos) {
            continue;
        }
        const int rank = rank_of(properties.deviceType);
        if (physical_ == VK_NULL_HANDLE || rank < best) {
            physical_ = candidate;
            queue_family_ = *family;
            name_ = name;
            best = rank;
        }
    }
    if (physical_ == VK_NULL_HANDLE) {
        throw RenderError(options.device_name.empty()
                              ? "vulkan: no GPU that can draw here"
                              : "vulkan: no GPU named '" + options.device_name + "' that can draw here");
    }
}

void Device::make_device() {
    std::vector<const char*> extensions;
    if (surface_ != VK_NULL_HANDLE) {
        extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    }
    if (has_extension(device_extensions(physical_), portability_subset)) {
        extensions.push_back(portability_subset);
    }

    const float priority = 1.0F;
    VkDeviceQueueCreateInfo queue{};
    queue.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue.queueFamilyIndex = queue_family_;
    queue.queueCount = 1;
    queue.pQueuePriorities = &priority;

    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical_, &properties);
    nanoseconds_per_tick_ = properties.limits.timestampPeriod;
    timestamp_bits_ = queue_families(physical_)[queue_family_].timestampValidBits;

    VkPhysicalDeviceFeatures offered{};
    vkGetPhysicalDeviceFeatures(physical_, &offered);
    VkPhysicalDeviceFeatures wanted{};
    wanted.samplerAnisotropy = offered.samplerAnisotropy;
    if (offered.samplerAnisotropy == VK_TRUE) {
        max_anisotropy_ = std::max(properties.limits.maxSamplerAnisotropy, 1.0F);
    }

    VkDeviceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    info.queueCreateInfoCount = 1;
    info.pQueueCreateInfos = &queue;
    info.enabledExtensionCount = static_cast<std::uint32_t>(extensions.size());
    info.ppEnabledExtensionNames = extensions.data();
    info.pEnabledFeatures = &wanted;
    check(vkCreateDevice(physical_, &info, nullptr, &device_), "create the logical device");
    vkGetDeviceQueue(device_, queue_family_, 0, &queue_);

    VkCommandPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool.queueFamilyIndex = queue_family_;
    check(vkCreateCommandPool(device_, &pool, nullptr, &command_pool_), "make a command pool");

    VmaAllocatorCreateInfo allocator{};
    allocator.instance = instance_;
    allocator.physicalDevice = physical_;
    allocator.device = device_;
    allocator.vulkanApiVersion = properties.apiVersion >= VK_API_VERSION_1_1 ? VK_API_VERSION_1_1 : VK_API_VERSION_1_0;
    check(vmaCreateAllocator(&allocator, &allocator_), "make the allocator of the device's memory");

    VkFenceCreateInfo fence{};
    fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    check(vkCreateFence(device_, &fence, nullptr, &frame_done_), "make a fence");
}

void Device::destroy() {
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
        release_all();
        release(pending_);
        for (const auto fence : spare_fences_) {
            vkDestroyFence(device_, fence, nullptr);
        }
        vkDestroyFence(device_, frame_done_, nullptr);
        vmaDestroyAllocator(allocator_);
        vkDestroyCommandPool(device_, command_pool_, nullptr);
        vkDestroyDevice(device_, nullptr);
    }
    if (surface_ != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
    }
    if (messenger_ != VK_NULL_HANDLE) {
        const auto destroy_messenger = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
        if (destroy_messenger != nullptr) {
            destroy_messenger(instance_, messenger_, nullptr);
        }
    }
    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
    }
}

MemoryUse Device::memory_use() const {
    VmaTotalStatistics all{};
    vmaCalculateStatistics(allocator_, &all);
    const VmaStatistics& total = all.total.statistics;
    return {total.blockCount, total.blockBytes, total.allocationCount, total.allocationBytes};
}

VkFormat Device::depth_format() const {
    for (const VkFormat format : {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM}) {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(physical_, format, &properties);
        if ((properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0) {
            return format;
        }
    }
    throw RenderError("vulkan: no format for a depth buffer");
}

std::optional<double> Device::nanoseconds_between(std::uint64_t earlier, std::uint64_t later) const {
    if (timestamp_bits_ == 0) {
        return std::nullopt;
    }
    // The timestamp counter wraps to 0 past its highest valid bit.
    const std::uint64_t mask = timestamp_bits_ >= 64 ? ~std::uint64_t{0} : (std::uint64_t{1} << timestamp_bits_) - 1;
    return static_cast<double>((later - earlier) & mask) * static_cast<double>(nanoseconds_per_tick_);
}

VkCommandBuffer Device::begin_commands() const {
    VkCommandBufferAllocateInfo allocate{};
    allocate.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate.commandPool = command_pool_;
    allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate.commandBufferCount = 1;
    VkCommandBuffer buffer = VK_NULL_HANDLE;
    check(vkAllocateCommandBuffers(device_, &allocate, &buffer), "make a command buffer");

    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (const VkResult result = vkBeginCommandBuffer(buffer, &begin); result != VK_SUCCESS) {
        vkFreeCommandBuffers(device_, command_pool_, 1, &buffer);
        check(result, "begin commands");
    }
    return buffer;
}

void Device::record(const std::function<void(VkCommandBuffer)>& commands) const {
    if (pending_.deferred_bytes > flush_after_bytes) {
        flush();
    }
    const VkCommandBuffer buffer = begin_commands();
    try {
        commands(buffer);
        check(vkEndCommandBuffer(buffer), "end commands");
    } catch (...) {
        vkFreeCommandBuffers(device_, command_pool_, 1, &buffer);
        throw;
    }
    pending_.commands.push_back(buffer);
}

void Device::flush() const {
    if (!pending_.empty()) {
        if (!pending_.commands.empty()) {
            if (spare_fences_.empty()) {
                VkFenceCreateInfo fence{};
                fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
                check(vkCreateFence(device_, &fence, nullptr, &spare_fences_.emplace_back()), "make a fence");
            }
            VkSubmitInfo submit{};
            submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            submit.commandBufferCount = static_cast<std::uint32_t>(pending_.commands.size());
            submit.pCommandBuffers = pending_.commands.data();
            check(vkQueueSubmit(queue_, 1, &submit, spare_fences_.back()), "send commands");
            pending_.fence = spare_fences_.back();
            spare_fences_.pop_back();
        }
        pending_.frames_required = frames_submitted_;
        submitted_.push_back(std::move(pending_));
        pending_ = {};
    }
    release_completed();
}

void Device::submit_frame(const VkSubmitInfo& frame) const {
    await_frame();
    std::array<VkSubmitInfo, 2> submits{};
    std::uint32_t count = 0;
    if (!pending_.commands.empty()) {
        submits[count].sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submits[count].commandBufferCount = static_cast<std::uint32_t>(pending_.commands.size());
        submits[count].pCommandBuffers = pending_.commands.data();
        ++count;
    }
    submits[count++] = frame;
    check(vkResetFences(device_, 1, &frame_done_), "reset a fence");
    check(vkQueueSubmit(queue_, count, submits.data(), frame_done_), "send the frame");
    ++frames_submitted_;
    if (!pending_.empty()) {
        pending_.frames_required = frames_submitted_;
        submitted_.push_back(std::move(pending_));
        pending_ = {};
    }
}

void Device::await_frame() const {
    if (frames_completed_ != frames_submitted_) {
        check(vkWaitForFences(device_, 1, &frame_done_, VK_TRUE, std::numeric_limits<std::uint64_t>::max()),
              "wait for the last frame");
        frames_completed_ = frames_submitted_;
    }
    release_completed();
}

void Device::run(const std::function<void(VkCommandBuffer)>& commands) const {
    const VkCommandBuffer buffer = begin_commands();
    try {
        commands(buffer);
        check(vkEndCommandBuffer(buffer), "end commands");
        // Flush only now, so that anything `commands` itself passed to `record` is submitted first too.
        flush();
        VkSubmitInfo submit{};
        submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &buffer;
        check(vkQueueSubmit(queue_, 1, &submit, VK_NULL_HANDLE), "run commands");
        check(vkQueueWaitIdle(queue_), "run commands");
    } catch (...) {
        vkFreeCommandBuffers(device_, command_pool_, 1, &buffer);
        throw;
    }
    vkFreeCommandBuffers(device_, command_pool_, 1, &buffer);
    release_all();
}

void Device::wait_idle() const {
    flush();
    check(vkDeviceWaitIdle(device_), "wait for the device to idle");
    release_all();
}

bool Device::idle() const {
    return pending_.commands.empty() && submitted_.empty() && frames_completed_ == frames_submitted_;
}

void Device::defer_destroy(VkBuffer buffer, VmaAllocation allocation, VkDeviceSize bytes) const {
    if (idle()) {
        vmaDestroyBuffer(allocator_, buffer, allocation);
        return;
    }
    pending_.deferred.push_back({buffer, VK_NULL_HANDLE, VK_NULL_HANDLE, allocation});
    pending_.deferred_bytes += bytes;
}

void Device::defer_destroy(VkImage image, VkImageView view, VmaAllocation allocation) const {
    if (idle()) {
        vkDestroyImageView(device_, view, nullptr);
        vmaDestroyImage(allocator_, image, allocation);
        return;
    }
    pending_.deferred.push_back({VK_NULL_HANDLE, image, view, allocation});
}

void Device::release(Batch& batch) const {
    for (const auto& deferred : batch.deferred) {
        if (deferred.view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, deferred.view, nullptr);
        }
        if (deferred.image != VK_NULL_HANDLE) {
            vmaDestroyImage(allocator_, deferred.image, deferred.allocation);
        }
        if (deferred.buffer != VK_NULL_HANDLE) {
            vmaDestroyBuffer(allocator_, deferred.buffer, deferred.allocation);
        }
    }
    if (!batch.commands.empty()) {
        vkFreeCommandBuffers(device_, command_pool_, static_cast<std::uint32_t>(batch.commands.size()),
                             batch.commands.data());
    }
    if (batch.fence != VK_NULL_HANDLE) {
        vkResetFences(device_, 1, &batch.fence);
        spare_fences_.push_back(batch.fence);
    }
    batch = {};
}

void Device::release_completed() const {
    while (!submitted_.empty()) {
        Batch& first = submitted_.front();
        const bool completed =
            first.frames_required <= frames_completed_ &&
            (first.fence == VK_NULL_HANDLE || vkGetFenceStatus(device_, first.fence) == VK_SUCCESS);
        if (!completed) {
            return;
        }
        release(first);
        submitted_.pop_front();
    }
    if (pending_.commands.empty() && frames_completed_ == frames_submitted_) {
        release(pending_);
    }
}

// Call only when the device is idle.
void Device::release_all() const {
    frames_completed_ = frames_submitted_;
    for (auto& batch : submitted_) {
        release(batch);
    }
    submitted_.clear();
    if (pending_.commands.empty()) {
        release(pending_);
    }
}

std::vector<std::string> Device::device_names() {
    VkApplicationInfo application{};
    application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    application.apiVersion = api_version;
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &application;
    std::array<const char*, 1> extensions{portability_enumeration};
    if (has_extension(instance_extensions(), portability_enumeration)) {
        info.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
        info.enabledExtensionCount = 1;
        info.ppEnabledExtensionNames = extensions.data();
    }
    VkInstance instance = VK_NULL_HANDLE;
    if (vkCreateInstance(&info, nullptr, &instance) != VK_SUCCESS) {
        return {};
    }
    std::vector<std::string> names;
    std::uint32_t count = 0;
    vkEnumeratePhysicalDevices(instance, &count, nullptr);
    std::vector<VkPhysicalDevice> devices(count);
    vkEnumeratePhysicalDevices(instance, &count, devices.data());
    for (std::uint32_t i = 0; i < count; ++i) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(devices[i], &properties);
        names.emplace_back(properties.deviceName);
    }
    vkDestroyInstance(instance, nullptr);
    return names;
}

} // namespace odl::render

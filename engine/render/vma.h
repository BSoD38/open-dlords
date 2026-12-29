#pragma once

// The Vulkan Memory Allocator, configured identically wherever it is included. It uses nothing
// newer than Vulkan 1.1, which is the API version the device is created with, and it uses the
// statically linked functions of the Vulkan library.
#define VMA_VULKAN_VERSION 1001000
#define VMA_STATIC_VULKAN_FUNCTIONS 1
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0

#include <vk_mem_alloc.h>

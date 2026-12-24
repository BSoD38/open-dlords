#pragma once

// The Vulkan Memory Allocator, set up the same way wherever it is included. It is to use
// nothing past Vulkan 1.1, which is what the device is opened with, and the functions of the
// Vulkan library the program is linked with.
#define VMA_VULKAN_VERSION 1001000
#define VMA_STATIC_VULKAN_FUNCTIONS 1
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0

#include <vk_mem_alloc.h>

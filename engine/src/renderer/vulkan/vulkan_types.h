#pragma once

#include "core/assert.h"
#include "defines.h"
#include "vulkan_device.h"

#include <vulkan/vulkan.h>

#define VK_CHECK(expr)                                                         \
  do {                                                                         \
    MGO_ASSERT((expr) == VK_SUCCESS);                                          \
  } while (0)

struct VulkanContext {
  VkInstance instance;
  VkAllocationCallbacks *allocator;
#if defined(_DEBUG)
  VkDebugUtilsMessengerEXT debug_messenger;
#endif
  VkSurfaceKHR surface;
  VulkanDevice device;
};

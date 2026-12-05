#pragma once

#include "defines.h"

#include <vulkan/vulkan.h>

class VulkanDevice {
public:
  VulkanDevice() = default;
  ~VulkanDevice();

  VulkanDevice(const VulkanDevice &) = delete;
  VulkanDevice &operator=(const VulkanDevice &) = delete;

  b8 init(VkInstance instance, VkSurfaceKHR surface,
          const VkAllocationCallbacks *allocator);
  void shutdown();

private:
  struct QueueFamilies {
    u32 graphics;
    u32 present;
    u32 transfer;
  };

  static b8 find_queues(VkPhysicalDevice physical_device, VkSurfaceKHR surface,
                        QueueFamilies &families);
  static VkPhysicalDevice select_physical_device(VkInstance instance,
                                                 VkSurfaceKHR surface,
                                                 QueueFamilies &families,
                                                 b8 &portability_subset);

  VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
  VkDevice logical_device_ = VK_NULL_HANDLE;
  VkQueue graphics_queue_ = VK_NULL_HANDLE;
  VkQueue present_queue_ = VK_NULL_HANDLE;
  VkQueue transfer_queue_ = VK_NULL_HANDLE;
  QueueFamilies queue_families_{};
  const VkAllocationCallbacks *allocator_ = nullptr;
};

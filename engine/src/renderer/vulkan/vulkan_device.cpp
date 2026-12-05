#include "vulkan_device.h"

#include "containers/darray.h"
#include "core/logger.h"

#include <string.h>

static constexpr u32 no_queue = ~u32{0};

b8 VulkanDevice::find_queues(VkPhysicalDevice physical_device,
                             VkSurfaceKHR surface, QueueFamilies &indices) {
  u32 count = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(physical_device, &count, nullptr);
  if (!count)
    return FALSE;

  darray<VkQueueFamilyProperties> families;
  families.reserve(count);
  for (u32 i = 0; i < count; ++i)
    families.push_back({});
  vkGetPhysicalDeviceQueueFamilyProperties(physical_device, &count,
                                           families.data());

  indices.graphics = no_queue;
  indices.present = no_queue;
  indices.transfer = no_queue;

  for (u32 i = 0; i < count; ++i) {
    if (!families[i].queueCount)
      continue;

    VkBool32 present = VK_FALSE;
    if (vkGetPhysicalDeviceSurfaceSupportKHR(physical_device, i, surface,
                                             &present) != VK_SUCCESS)
      return FALSE;

    const VkQueueFlags flags = families[i].queueFlags;
    const b8 can_draw = (flags & VK_QUEUE_GRAPHICS_BIT) != 0;
    const b8 can_present = present == VK_TRUE;

    if (can_draw && can_present) {
      indices.graphics = i;
      indices.present = i;
    } else if (can_draw && indices.graphics == no_queue) {
      indices.graphics = i;
    } else if (can_present && indices.present == no_queue) {
      indices.present = i;
    }

    const b8 dedicated_transfer =
        (flags & VK_QUEUE_TRANSFER_BIT) &&
        !(flags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT));
    if (dedicated_transfer)
      indices.transfer = i;
  }

  if (indices.transfer == no_queue)
    indices.transfer = indices.graphics;

  return indices.graphics != no_queue && indices.present != no_queue;
}

static b8 supports_swapchain(VkPhysicalDevice device, VkSurfaceKHR surface,
                             b8 &portability_subset) {
  u32 count = 0;
  if (vkEnumerateDeviceExtensionProperties(device, nullptr, &count, nullptr) !=
          VK_SUCCESS ||
      !count)
    return FALSE;

  darray<VkExtensionProperties> extensions;
  extensions.reserve(count);
  for (u32 i = 0; i < count; ++i)
    extensions.push_back({});
  if (vkEnumerateDeviceExtensionProperties(device, nullptr, &count,
                                           extensions.data()) != VK_SUCCESS)
    return FALSE;

  b8 swapchain = FALSE;
  portability_subset = FALSE;
  for (u32 i = 0; i < count; ++i) {
    if (strcmp(extensions[i].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) ==
        0)
      swapchain = TRUE;
    if (strcmp(extensions[i].extensionName, "VK_KHR_portability_subset") == 0)
      portability_subset = TRUE;
  }

  u32 format_count = 0;
  u32 present_mode_count = 0;
  return swapchain &&
         vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &format_count,
                                              nullptr) == VK_SUCCESS &&
         format_count > 0 &&
         vkGetPhysicalDeviceSurfacePresentModesKHR(
             device, surface, &present_mode_count, nullptr) == VK_SUCCESS &&
         present_mode_count > 0;
}

VkPhysicalDevice VulkanDevice::select_physical_device(VkInstance instance,
                                                      VkSurfaceKHR surface,
                                                      QueueFamilies &indices,
                                                      b8 &portability_subset) {
  u32 count = 0;
  if (vkEnumeratePhysicalDevices(instance, &count, nullptr) != VK_SUCCESS ||
      !count) {
    MGO_ERROR("No Vulkan physical devices found.");
    return VK_NULL_HANDLE;
  }

  darray<VkPhysicalDevice> devices;
  devices.reserve(count);
  for (u32 i = 0; i < count; ++i)
    devices.push_back(VK_NULL_HANDLE);
  if (vkEnumeratePhysicalDevices(instance, &count, devices.data()) !=
      VK_SUCCESS) {
    MGO_ERROR("Could not enumerate Vulkan physical devices.");
    return VK_NULL_HANDLE;
  }

  for (u32 i = 0; i < count; ++i) {
    if (!find_queues(devices[i], surface, indices) ||
        !supports_swapchain(devices[i], surface, portability_subset))
      continue;

    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(devices[i], &properties);
    MGO_INFO("Selected Vulkan physical device: %s", properties.deviceName);
    return devices[i];
  }

  MGO_ERROR(
      "No Vulkan device supports graphics and presentation to this window.");
  return VK_NULL_HANDLE;
}

VulkanDevice::~VulkanDevice() { shutdown(); }

b8 VulkanDevice::init(VkInstance instance, VkSurfaceKHR surface,
                      const VkAllocationCallbacks *allocator) {
  if (logical_device_)
    return FALSE;

  QueueFamilies indices{};
  b8 portability_subset = FALSE;
  VkPhysicalDevice physical_device =
      select_physical_device(instance, surface, indices, portability_subset);
  if (!physical_device)
    return FALSE;

  const u32 families[] = {indices.graphics, indices.present, indices.transfer};
  const f32 priority = 1.0f;
  VkDeviceQueueCreateInfo queues[3]{};
  u32 queue_count = 0;
  for (const u32 family : families) {
    u32 i = 0;
    while (i < queue_count && queues[i].queueFamilyIndex != family)
      ++i;
    if (i == queue_count) {
      queues[queue_count++] = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                               nullptr,
                               0,
                               family,
                               1,
                               &priority};
    }
  }

  const char *extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME,
                              "VK_KHR_portability_subset"};
  VkDeviceCreateInfo info = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
  info.queueCreateInfoCount = queue_count;
  info.pQueueCreateInfos = queues;
  info.enabledExtensionCount = portability_subset ? 2 : 1;
  info.ppEnabledExtensionNames = extensions;
  VkDevice logical_device = VK_NULL_HANDLE;
  const VkResult result =
      vkCreateDevice(physical_device, &info, allocator, &logical_device);
  if (result != VK_SUCCESS) {
    MGO_ERROR("Could not create Vulkan logical device: %d", (i32)result);
    return FALSE;
  }

  physical_device_ = physical_device;
  logical_device_ = logical_device;
  queue_families_ = indices;
  allocator_ = allocator;

  vkGetDeviceQueue(logical_device_, indices.graphics, 0, &graphics_queue_);
  vkGetDeviceQueue(logical_device_, indices.present, 0, &present_queue_);
  vkGetDeviceQueue(logical_device_, indices.transfer, 0, &transfer_queue_);
  MGO_INFO(
      "Vulkan logical device created (graphics %u, present %u, transfer %u).",
      indices.graphics, indices.present, indices.transfer);
  return TRUE;
}

void VulkanDevice::shutdown() {
  if (!logical_device_)
    return;

  vkDestroyDevice(logical_device_, allocator_);
  logical_device_ = VK_NULL_HANDLE;
  physical_device_ = VK_NULL_HANDLE;
  graphics_queue_ = VK_NULL_HANDLE;
  present_queue_ = VK_NULL_HANDLE;
  transfer_queue_ = VK_NULL_HANDLE;
  queue_families_ = {};
  allocator_ = nullptr;
}

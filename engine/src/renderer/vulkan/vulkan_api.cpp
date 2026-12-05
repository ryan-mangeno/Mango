#include "vulkan_api.h"
#include "containers/darray.h"
#include "core/logger.h"
#include "platform/platform.h"
#include "vulkan_platform.h"
#include "vulkan_types.h"

#include <string.h>
#include <vulkan/vulkan.h>

static VulkanContext s_context;

#if defined(_DEBUG)
static VKAPI_ATTR VkBool32 VKAPI_CALL vk_debug_callback(
    VkDebugUtilsMessageSeverityFlagBitsEXT message_severity,
    VkDebugUtilsMessageTypeFlagsEXT,
    const VkDebugUtilsMessengerCallbackDataEXT *callback_data, void *) {
  switch (message_severity) {
  default:
  case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT:
    MGO_ERROR("%s", callback_data->pMessage);
    break;
  case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT:
    MGO_WARN("%s", callback_data->pMessage);
    break;
  case VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT:
    MGO_INFO("%s", callback_data->pMessage);
    break;
  case VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT:
    MGO_TRACE("%s", callback_data->pMessage);
    break;
  }
  return VK_FALSE;
}
#endif

b8 VulkanAPI::init(const char *app_name, const Platform &platform) {
  s_context.allocator = 0; // TODO: use custom allocator

  VkApplicationInfo app_info = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app_info.apiVersion = VK_API_VERSION_1_2;
  app_info.pApplicationName = app_name;
  app_info.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
  app_info.pEngineName = "Mango Engine";
  app_info.engineVersion = VK_MAKE_VERSION(1, 0, 0);

  VkInstanceCreateInfo create_info = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  create_info.pApplicationInfo = &app_info;

  darray<const char *> required_extensions;
  get_required_extensions(required_extensions);

#if defined(_DEBUG)
  required_extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

  MGO_DEBUG("Required Extensions:");
  u64 len = required_extensions.size();
  for (u64 i = 0; i < len; ++i) {
    MGO_DEBUG(required_extensions[i]);
  }
#endif

  create_info.enabledExtensionCount = required_extensions.size();
  create_info.ppEnabledExtensionNames = required_extensions.data();
#if MGO_PLATFORM_APPLE
  create_info.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif

  const char **required_validation_layer_names = nullptr;
  u32 required_validation_layer_count = 0;

#if defined(_DEBUG)
  MGO_INFO("Validation layers enabled. Enumerating...");

  darray<const char *> required_validation_layers;
  required_validation_layers.push_back("VK_LAYER_KHRONOS_validation");
  required_validation_layer_names = required_validation_layers.data();
  required_validation_layer_count = required_validation_layers.size();

  u32 available_layer_count = 0;
  VK_CHECK(vkEnumerateInstanceLayerProperties(&available_layer_count, nullptr));

  darray<VkLayerProperties> available_layers;
  available_layers.reserve(available_layer_count);
  for (u32 i = 0; i < available_layer_count; ++i)
    available_layers.push_back({});

  if (available_layer_count > 0)
    VK_CHECK(vkEnumerateInstanceLayerProperties(&available_layer_count,
                                                available_layers.data()));

  for (u32 i = 0; i < required_validation_layer_count; ++i) {
    const char *required_layer = required_validation_layer_names[i];
    MGO_INFO("Searching for layer: %s", required_layer);
    b8 found = FALSE;
    for (u32 j = 0; j < available_layer_count; ++j) {
      if (strcmp(required_layer, available_layers[j].layerName) == 0) {
        found = TRUE;
        break;
      }
    }

    if (!found) {
      MGO_ERROR("Required Vulkan validation layer is missing: %s",
                required_layer);
      return FALSE;
    }
  }
  MGO_INFO("All required validation layers are present");
#endif

  create_info.enabledLayerCount = required_validation_layer_count;
  create_info.ppEnabledLayerNames = required_validation_layer_names;

  VK_CHECK(
      vkCreateInstance(&create_info, s_context.allocator, &s_context.instance));

  MGO_INFO("Vulkan instance created.");

#if defined(_DEBUG)
  MGO_DEBUG("Creating Vulkan debugger...");
  u32 log_severity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT |
                     VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                     VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT;

  VkDebugUtilsMessengerCreateInfoEXT debug_create_info = {
      VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
  debug_create_info.messageSeverity = log_severity;
  debug_create_info.messageType =
      VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
      VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT |
      VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT;
  debug_create_info.pfnUserCallback = vk_debug_callback;

  auto create_debug_messenger =
      reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
          vkGetInstanceProcAddr(s_context.instance,
                                "vkCreateDebugUtilsMessengerEXT"));
  MGO_ASSERT_MSG(create_debug_messenger,
                 "Failed to load vkCreateDebugUtilsMessengerEXT");
  VK_CHECK(create_debug_messenger(s_context.instance, &debug_create_info,
                                  s_context.allocator,
                                  &s_context.debug_messenger));
  MGO_DEBUG("Vulkan debugger created.");
#endif

#if defined(MGO_PLATFORM_LINUX)
  s_context.surface = create_surface(
      s_context.instance, platform.native_window(), s_context.allocator);
  if (!s_context.surface ||
      !s_context.device.init(s_context.instance, s_context.surface,
                             s_context.allocator))
    return FALSE;
#endif

  return TRUE;
}

void VulkanAPI::shutdown() {
  s_context.device.shutdown();
  if (s_context.surface) {
    vkDestroySurfaceKHR(s_context.instance, s_context.surface,
                        s_context.allocator);
    s_context.surface = VK_NULL_HANDLE;
  }

#if defined(_DEBUG)
  if (s_context.debug_messenger) {
    auto destroy_debug_messenger =
        reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(s_context.instance,
                                  "vkDestroyDebugUtilsMessengerEXT"));
    MGO_ASSERT_MSG(destroy_debug_messenger,
                   "Failed to load vkDestroyDebugUtilsMessengerEXT");
    destroy_debug_messenger(s_context.instance, s_context.debug_messenger,
                            s_context.allocator);
    s_context.debug_messenger = VK_NULL_HANDLE;
  }
#endif
  if (s_context.instance) {
    MGO_DEBUG("Destroying Vulkan instance...");
    vkDestroyInstance(s_context.instance, s_context.allocator);
    s_context.instance = nullptr;
  }
}

void VulkanAPI::resized(u16 width, u16 height) {}

b8 VulkanAPI::begin_frame(f32 delta_time) { return TRUE; }

b8 VulkanAPI::end_frame(f32 delta_time) { return TRUE; }

#include "renderer/vulkan/vulkan_platform.h"

#include <X11/Xlib.h>
#include <vulkan/vulkan_xlib.h>

void get_required_extensions(darray<const char *> &extensions) {
  extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
  extensions.push_back(VK_KHR_XLIB_SURFACE_EXTENSION_NAME);
}

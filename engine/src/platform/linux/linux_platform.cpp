#include "platform/platform.h"

#include "core/input.h"
#include "renderer/vulkan/vulkan_platform.h"
#include "utility/type_traits.h"

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <vulkan/vulkan_xlib.h>

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

struct InternalState {
  Display *display;
  Window window;
  Atom wm_protocols;
  Atom wm_delete_window;
  bool running;
};

const void *Platform::native_window() const { return m_internal_state; }

VkSurfaceKHR create_surface(VkInstance instance, const void *native_window,
                            const VkAllocationCallbacks *allocator) {
  const auto *state = static_cast<const InternalState *>(native_window);
  VkXlibSurfaceCreateInfoKHR info = {
      VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR};
  info.dpy = state->display;
  info.window = state->window;

  VkSurfaceKHR surface = VK_NULL_HANDLE;
  const VkResult result =
      vkCreateXlibSurfaceKHR(instance, &info, allocator, &surface);
  if (result != VK_SUCCESS) {
    MGO_ERROR("Could not create Vulkan X11 surface: %d", (i32)result);
    return VK_NULL_HANDLE;
  }
  return surface;
}

static keys translate_key(KeySym symbol) {
  if (symbol >= XK_a && symbol <= XK_z)
    return static_cast<keys>(KEY_A + symbol - XK_a);
  if (symbol >= XK_F1 && symbol <= XK_F24)
    return static_cast<keys>(KEY_F1 + symbol - XK_F1);

  switch (symbol) {
  case XK_Escape:
    return KEY_ESCAPE;
  case XK_Return:
    return KEY_ENTER;
  case XK_BackSpace:
    return KEY_BACKSPACE;
  case XK_Tab:
    return KEY_TAB;
  case XK_space:
    return KEY_SPACE;
  case XK_Left:
    return KEY_LEFT;
  case XK_Right:
    return KEY_RIGHT;
  case XK_Up:
    return KEY_UP;
  case XK_Down:
    return KEY_DOWN;
  default:
    return KEYS_MAX_KEYS;
  }
}

b8 Platform::is_running() {
  return m_internal_state && m_internal_state->running;
}

b8 Platform::startup(const AppConfig &config) {
  Display *display = XOpenDisplay(nullptr);
  if (!display) {
    MGO_ERROR("Could not open the X11 display. Run devtest in an X11 or "
              "XWayland desktop session.");
    return FALSE;
  }

  const int screen = DefaultScreen(display);
  const Window window = XCreateSimpleWindow(
      display, RootWindow(display, screen), config.x, config.y, config.width,
      config.height, 0, 0, BlackPixel(display, screen));
  if (!window) {
    XCloseDisplay(display);
    MGO_ERROR("Could not create the X11 window");
    return FALSE;
  }

  void *storage = malloc(sizeof(InternalState));
  if (!storage) {
    XCloseDisplay(display);
    MGO_ERROR("Could not allocate Linux platform state");
    return FALSE;
  }

  Atom wm_delete_window = XInternAtom(display, "WM_DELETE_WINDOW", False);
  m_internal_state = new (storage) InternalState{
      display, window, XInternAtom(display, "WM_PROTOCOLS", False),
      wm_delete_window, true};

  XStoreName(display, window, config.title);
  XSetWMProtocols(display, window, &wm_delete_window, 1);
  XSelectInput(display, window,
               StructureNotifyMask | KeyPressMask | KeyReleaseMask |
                   PointerMotionMask | ButtonPressMask | ButtonReleaseMask);
  XMapWindow(display, window);
  XFlush(display);
  return TRUE;
}

void Platform::shutdown() {
  if (!m_internal_state)
    return;

  XCloseDisplay(m_internal_state->display);
  ::free(m_internal_state);
  m_internal_state = nullptr;
}

b8 Platform::pump_message() {
  if (!is_running())
    return FALSE;

  auto &state = *m_internal_state;
  while (XPending(state.display)) {
    XEvent event;
    XNextEvent(state.display, &event);

    switch (event.type) {
    case ClientMessage:
      if (event.xclient.window == state.window &&
          event.xclient.message_type == state.wm_protocols &&
          event.xclient.format == 32 &&
          static_cast<Atom>(event.xclient.data.l[0]) ==
              state.wm_delete_window) {
        state.running = false;
        return FALSE;
      }
      break;
    case DestroyNotify:
      if (event.xdestroywindow.window == state.window) {
        state.running = false;
        return FALSE;
      }
      break;
    case KeyPress:
    case KeyRelease: {
      const keys key = translate_key(XLookupKeysym(&event.xkey, 0));
      if (key != KEYS_MAX_KEYS)
        input_process_key(key, event.type == KeyPress);
      break;
    }
    case MotionNotify:
      input_process_mouse_move(event.xmotion.x, event.xmotion.y);
      break;
    case ButtonPress:
    case ButtonRelease: {
      const bool pressed = event.type == ButtonPress;
      switch (event.xbutton.button) {
      case Button1:
        input_process_button(BUTTON_LEFT, pressed);
        break;
      case Button2:
        input_process_button(BUTTON_MIDDLE, pressed);
        break;
      case Button3:
        input_process_button(BUTTON_RIGHT, pressed);
        break;
      case Button4:
      case Button5:
        if (pressed)
          input_process_mouse_wheel(event.xbutton.button == Button4 ? 1 : -1);
        break;
      }
      break;
    }
    }
  }

  return TRUE;
}

void *Platform::allocate(u64 size, b8) noexcept { return malloc(size); }

void Platform::free(void *block, b8) noexcept { ::free(block); }

void *Platform::zero_memory(void *block, u64 size) noexcept {
  return memset(block, 0, size);
}

void *Platform::copy_memory(void *dest, const void *source, u64 size) noexcept {
  return memcpy(dest, source, size);
}

void *Platform::set_memory(void *dest, i32 value, u64 size) noexcept {
  return memset(dest, value, size);
}

static void write_console(FILE *stream, const char *message, log_level level) {
  static constexpr const char *colors[] = {
      "\033[97;41m", "\033[31m", "\033[33m", "\033[32m", "\033[34m", "\033[37m",
  };

  const auto index = static_cast<u32>(level);
  if (isatty(fileno(stream)) && index < sizeof(colors) / sizeof(colors[0]))
    fprintf(stream, "%s%s\033[0m\n", colors[index], message);
  else
    fprintf(stream, "%s\n", message);
}

void Platform::console_write(const char *message, log_level level) {
  write_console(stdout, message, level);
}

void Platform::console_write_error(const char *message, log_level level) {
  write_console(stderr, message, level);
}

f64 Platform::get_absolute_time() noexcept {
  timespec now{};
  if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
    return 0.0;

  return static_cast<f64>(now.tv_sec) + now.tv_nsec / 1'000'000'000.0;
}

void Platform::sleep(u64 ms) noexcept {
  timespec remaining{static_cast<time_t>(ms / 1000),
                     static_cast<long>((ms % 1000) * 1'000'000)};
  while (nanosleep(&remaining, &remaining) == -1 && errno == EINTR) {
  }
}

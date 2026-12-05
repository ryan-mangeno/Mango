cmake_minimum_required(VERSION 3.21)
project(Mango LANGUAGES CXX)

find_package(Vulkan REQUIRED)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_BUILD_RPATH_USE_ORIGIN ON)

add_library(engine SHARED
  engine/src/core/application.cpp
  engine/src/core/assert.cpp
  engine/src/core/event.cpp
  engine/src/core/input.cpp
  engine/src/core/logger.cpp
  engine/src/core/mgmemory.cpp
  engine/src/renderer/renderer.cpp
  engine/src/renderer/renderer_api.cpp
  engine/src/renderer/renderer_backend.cpp
  engine/src/renderer/vulkan/vulkan_api.cpp
  engine/src/renderer/vulkan/vulkan_device.cpp
)
target_include_directories(engine PUBLIC engine/src)
target_compile_features(engine PUBLIC cxx_std_17)
target_compile_definitions(engine PRIVATE MGO_EXPORT)
target_link_libraries(engine PRIVATE Vulkan::Vulkan)
set_target_properties(engine PROPERTIES CXX_VISIBILITY_PRESET hidden)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(X11 REQUIRED)
  target_sources(engine PRIVATE
    engine/src/platform/linux/linux_platform.cpp
    engine/src/platform/linux/linux_vulkan.cpp
  )
  target_link_libraries(engine PRIVATE X11::X11)
  target_link_options(engine PRIVATE "LINKER:-z,defs")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  enable_language(OBJCXX)
  find_library(COCOA_FRAMEWORK Cocoa REQUIRED)
  find_library(QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)
  target_sources(engine PRIVATE
    engine/src/platform/macos/macos_input.mm
    engine/src/platform/macos/macos_platform.mm
    engine/src/platform/macos/macos_vulkan.mm
  )
  set_target_properties(engine PROPERTIES OBJCXX_STANDARD 17 OBJCXX_STANDARD_REQUIRED ON)
  target_link_libraries(engine PRIVATE "${COCOA_FRAMEWORK}" "${QUARTZCORE_FRAMEWORK}")
elseif(WIN32)
  target_sources(engine PRIVATE
    engine/src/platform/windows/windows_platform.cpp
    engine/src/platform/windows/windows_vulkan.cpp
  )
  target_compile_definitions(engine PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(engine PRIVATE user32)
else()
  message(FATAL_ERROR "Unsupported platform: ${CMAKE_SYSTEM_NAME}")
endif()

add_executable(devtest devtest/src/entry.cpp devtest/src/game.cpp)
target_link_libraries(devtest PRIVATE engine)
target_compile_definitions(devtest PRIVATE MGO_IMPORT)

foreach(target IN ITEMS engine devtest)
  target_compile_definitions(${target} PRIVATE "$<$<CONFIG:Debug>:_DEBUG>")
endforeach()

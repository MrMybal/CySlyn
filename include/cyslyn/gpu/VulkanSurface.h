// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// CySlyn::VulkanSurface — minimal bridge between CySlyn windows and a Vulkan renderer (Cyveyl), without
// including <vulkan/vulkan.h> or any SDL/OS header. Handles are passed as opaque integers/pointers:
//   VkInstance       -> VulkanInstanceHandle   (dispatchable: pointer)
//   VkPhysicalDevice -> VulkanPhysicalDeviceHandle (dispatchable: pointer)
//   VkSurfaceKHR     -> VulkanSurfaceHandle    (non-dispatchable: 64-bit on every platform)
//   const VkAllocationCallbacks* -> const void*
// Cast them back in renderer code: reinterpret_cast<VkInstance>(h), (VkSurfaceKHR)surface, etc.
#pragma once

#include <cyslyn/core/Status.h>
#include <cyslyn/core/Types.h>

#include <cstdint>
#include <span>

namespace cyslyn {

class WindowSystem;

using VulkanInstanceHandle = void*;
using VulkanPhysicalDeviceHandle = void*;
using VulkanSurfaceHandle = std::uint64_t;
/// PFN_vkGetInstanceProcAddr as an opaque function pointer.
using VulkanGetInstanceProcAddr = void (*)();

/// Loads the Vulkan loader (vulkan-1.dll / libvulkan.so.1 / MoltenVK) once; refcounted, idempotent.
/// `loaderPath` = nullptr for the platform default. Windows created with SurfaceApi::Vulkan load it implicitly.
Status loadVulkanLibrary(WindowSystem& system, const char* loaderPath = nullptr);
void unloadVulkanLibrary(WindowSystem& system) noexcept;

/// vkGetInstanceProcAddr of the loaded loader (feed it to volkInitializeCustom). nullptr if not loaded.
[[nodiscard]] VulkanGetInstanceProcAddr vulkanGetInstanceProcAddr(WindowSystem& system) noexcept;

/// Instance extensions required to present to this platform's windows ("VK_KHR_surface",
/// "VK_KHR_win32_surface"...). The strings are static and stay valid while the library is loaded.
[[nodiscard]] Result<std::span<const char* const>> requiredVulkanInstanceExtensions(WindowSystem& system);

/// Creates a VkSurfaceKHR for a window created with SurfaceApi::Vulkan. Destroy it with destroyVulkanSurface
/// (or vkDestroySurfaceKHR) *before* the window and the instance. On Android, destroy it on
/// AppWillEnterBackground and recreate it on AppDidEnterForeground (the ANativeWindow changes).
[[nodiscard]] Result<VulkanSurfaceHandle> createVulkanSurface(WindowSystem& system, WindowId window,
                                                              VulkanInstanceHandle instance,
                                                              const void* allocationCallbacks = nullptr);
void destroyVulkanSurface(WindowSystem& system, VulkanInstanceHandle instance, VulkanSurfaceHandle surface,
                          const void* allocationCallbacks = nullptr) noexcept;

/// vkGetPhysicalDevice*PresentationSupportKHR equivalent for queue family selection before any surface exists.
[[nodiscard]] bool vulkanPresentationSupport(WindowSystem& system, VulkanInstanceHandle instance,
                                             VulkanPhysicalDeviceHandle physicalDevice, std::uint32_t queueFamilyIndex);

/// Framebuffer size in pixels to use as the swapchain extent (== WindowState::framebufferSize).
[[nodiscard]] Result<Extent2D> vulkanDrawableSize(WindowSystem& system, WindowId window);

} // namespace cyslyn

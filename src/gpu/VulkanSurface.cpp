// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#include "../core/Backend.h"
#include "../core/Trace.h"

#include <cyslyn/gpu/VulkanSurface.h>

namespace cyslyn {

using detail::WindowSystemAccess;

Status loadVulkanLibrary(WindowSystem& system, const char* loaderPath) {
    CYSLYN_TRACE_SCOPE("CySlyn.Vulkan.loadLibrary");
    return WindowSystemAccess::backend(system).loadVulkanLibrary(loaderPath);
}

void unloadVulkanLibrary(WindowSystem& system) noexcept { WindowSystemAccess::backend(system).unloadVulkanLibrary(); }

VulkanGetInstanceProcAddr vulkanGetInstanceProcAddr(WindowSystem& system) noexcept {
    return WindowSystemAccess::backend(system).vulkanGetInstanceProcAddr();
}

Result<std::span<const char* const>> requiredVulkanInstanceExtensions(WindowSystem& system) {
    CYSLYN_TRACE_SCOPE("CySlyn.Vulkan.requiredInstanceExtensions");
    return WindowSystemAccess::backend(system).requiredVulkanInstanceExtensions();
}

Result<VulkanSurfaceHandle> createVulkanSurface(WindowSystem& system, WindowId window, VulkanInstanceHandle instance,
                                                const void* allocationCallbacks) {
    CYSLYN_TRACE_SCOPE("CySlyn.Vulkan.createSurface");
    if (instance == nullptr) return Status(StatusCode::InvalidArgument, "VkInstance is null");
    return WindowSystemAccess::backend(system).createVulkanSurface(window, instance, allocationCallbacks);
}

void destroyVulkanSurface(WindowSystem& system, VulkanInstanceHandle instance, VulkanSurfaceHandle surface,
                          const void* allocationCallbacks) noexcept {
    CYSLYN_TRACE_SCOPE("CySlyn.Vulkan.destroySurface");
    if (instance == nullptr || surface == 0) return;
    WindowSystemAccess::backend(system).destroyVulkanSurface(instance, surface, allocationCallbacks);
}

bool vulkanPresentationSupport(WindowSystem& system, VulkanInstanceHandle instance,
                               VulkanPhysicalDeviceHandle physicalDevice, std::uint32_t queueFamilyIndex) {
    CYSLYN_TRACE_SCOPE("CySlyn.Vulkan.presentationSupport");
    if (instance == nullptr || physicalDevice == nullptr) return false;
    return WindowSystemAccess::backend(system).vulkanPresentationSupport(instance, physicalDevice, queueFamilyIndex);
}

Result<Extent2D> vulkanDrawableSize(WindowSystem& system, WindowId window) {
    CYSLYN_TRACE_SCOPE("CySlyn.Vulkan.drawableSize");
    auto state = system.windowState(window);
    if (!state) return state.status();
    return state->framebufferSize;
}

} // namespace cyslyn

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// CySlyn::VulkanSurface without SDL3 in sight: required extensions, loader entry point, VkSurfaceKHR creation on
// a SurfaceApi::Vulkan window, presentation support and teardown. Instance/surface creation needs Vulkan-Headers
// (tests only) and a Vulkan loader; each missing piece is reported as a skip, never as a failure.
#include "TestHarness.h"

#include <cyslyn/CySlyn.h>
#include <cyslyn/gpu/VulkanSurface.h>

#if CYSLYN_TEST_HAVE_VULKAN_HEADERS
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace cyslyn;

namespace {

// Presenting needs a real WSI: default to the native desktop driver (hidden windows). On a screenless CI the
// native driver fails to start and the suite reports a skip; CYSLYN_TEST_VULKAN_VIDEO_DRIVER overrides.
std::string videoDriver() {
    const char* forced = std::getenv("CYSLYN_TEST_VULKAN_VIDEO_DRIVER");
    return forced && *forced ? forced : "";
}

} // namespace

void vulkanSurfaceRegression() {
    WindowSystemDesc desc;
    desc.backend = BackendKind::Sdl3;
    desc.videoDriver = videoDriver();
    auto created = WindowSystem::create(desc);
    if (!created) {
        test::skip((std::string("no native video driver: ") + created.status().message()).c_str());
        return;
    }
    WindowSystem& ws = *created.value();
    std::printf("    backend: %s\n", ws.backendName());

    const Status loaded = loadVulkanLibrary(ws);
    if (!loaded) {
        test::skip((std::string("no Vulkan loader on this machine/driver: ") + loaded.message()).c_str());
        return;
    }
    auto extensions = requiredVulkanInstanceExtensions(ws);
    CYSLYN_CHECK_OK(extensions);
    bool hasSurface = false;
    for (const char* name : *extensions) {
        std::printf("    required instance extension: %s\n", name);
        hasSurface = hasSurface || std::strcmp(name, "VK_KHR_surface") == 0;
    }
    CYSLYN_CHECK(hasSurface);
    CYSLYN_CHECK(vulkanGetInstanceProcAddr(ws) != nullptr);

    WindowDesc plain;
    plain.flags = WindowFlags::Hidden;
    auto notVulkan = ws.createWindow(plain);
    CYSLYN_CHECK_OK(notVulkan);
    CYSLYN_CHECK(createVulkanSurface(ws, *notVulkan, reinterpret_cast<VulkanInstanceHandle>(0x1)).status().code() == StatusCode::InvalidState);

    WindowDesc wd;
    wd.title = "CySlyn Vulkan surface";
    wd.size = {640, 360};
    wd.surfaceApi = SurfaceApi::Vulkan;
    wd.flags = WindowFlags::Hidden | WindowFlags::HighPixelDensity | WindowFlags::Resizable;
    auto window = ws.createWindow(wd);
    CYSLYN_CHECK_OK(window);
    auto drawable = vulkanDrawableSize(ws, *window);
    CYSLYN_CHECK(drawable.isOk() && drawable->width >= 640);

#if CYSLYN_TEST_HAVE_VULKAN_HEADERS
    auto gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(vulkanGetInstanceProcAddr(ws));
    auto createInstance = reinterpret_cast<PFN_vkCreateInstance>(gipa(VK_NULL_HANDLE, "vkCreateInstance"));
    CYSLYN_CHECK(createInstance != nullptr);
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "CySlyn VulkanSurfaceRegression";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &app;
    info.enabledExtensionCount = static_cast<std::uint32_t>(extensions->size());
    info.ppEnabledExtensionNames = extensions->data();
    VkInstance instance = VK_NULL_HANDLE;
    const VkResult r = createInstance(&info, nullptr, &instance);
    if (r != VK_SUCCESS) {
        test::skip(("vkCreateInstance failed (" + std::to_string(static_cast<int>(r)) + "): no usable ICD").c_str());
    } else {
        auto destroyInstance = reinterpret_cast<PFN_vkDestroyInstance>(gipa(instance, "vkDestroyInstance"));
        auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(gipa(instance, "vkEnumeratePhysicalDevices"));
        auto queueProps = reinterpret_cast<PFN_vkGetPhysicalDeviceQueueFamilyProperties>(gipa(instance, "vkGetPhysicalDeviceQueueFamilyProperties"));
        auto surfaceSupport = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceSupportKHR>(gipa(instance, "vkGetPhysicalDeviceSurfaceSupportKHR"));
        auto surfaceCaps = reinterpret_cast<PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR>(gipa(instance, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR"));

        auto surface = createVulkanSurface(ws, *window, instance);
        CYSLYN_CHECK_OK(surface);
        CYSLYN_CHECK(*surface != 0);
        std::uint32_t count = 0;
        enumerate(instance, &count, nullptr);
        std::vector<VkPhysicalDevice> devices(count);
        if (count) enumerate(instance, &count, devices.data());
        int presentable = 0;
        for (VkPhysicalDevice device : devices) {
            std::uint32_t families = 0;
            queueProps(device, &families, nullptr);
            for (std::uint32_t f = 0; f < families; ++f) {
                VkBool32 supported = VK_FALSE;
                surfaceSupport(device, f, (VkSurfaceKHR)(*surface), &supported);
                if (supported) {
                    ++presentable;
                    VkSurfaceCapabilitiesKHR caps{};
                    if (surfaceCaps(device, (VkSurfaceKHR)(*surface), &caps) == VK_SUCCESS &&
                        caps.currentExtent.width != 0xFFFFFFFFu) {
                        std::printf("    surface extent %ux%u (CySlyn framebuffer %ux%u)\n", caps.currentExtent.width,
                                    caps.currentExtent.height, drawable->width, drawable->height);
                    }
                    (void)vulkanPresentationSupport(ws, instance, device, f); // must not crash on any driver
                }
            }
        }
        std::printf("    %u physical device(s), %d presentable queue famil%s\n", count, presentable, presentable == 1 ? "y" : "ies");
        destroyVulkanSurface(ws, instance, *surface);
        destroyVulkanSurface(ws, instance, 0); // no-op
        destroyInstance(instance, nullptr);
    }
#else
    test::skip("Vulkan-Headers not found at configure time: instance/surface creation skipped");
#endif
    CYSLYN_CHECK_STATUS(ws.destroyWindow(*window));
    CYSLYN_CHECK_STATUS(ws.destroyWindow(*notVulkan));
    unloadVulkanLibrary(ws);
}

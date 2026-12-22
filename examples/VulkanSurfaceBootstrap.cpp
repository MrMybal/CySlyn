// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// The Cyveyl bridge in practice: CySlyn window -> required instance extensions -> VkInstance -> VkSurfaceKHR ->
// swapchain sized from the *framebuffer* (pixels), recreated on WindowPixelSizeChanged, released on
// AppWillEnterBackground and rebuilt on AppDidEnterForeground (Android). Each frame clears to an animated colour.
// No SDL3 header is included: only <cyslyn/...> and the Vulkan headers (VK_NO_PROTOTYPES, loader via CySlyn).
#include "ExampleArgs.h"

#include <cyslyn/gpu/VulkanSurface.h>

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace cyslyn;

namespace {

struct Vk {
    PFN_vkGetInstanceProcAddr gipa = nullptr;
    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    std::uint32_t family = 0;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    std::vector<VkImage> images;
    VkExtent2D extent{};
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkSemaphore acquired = VK_NULL_HANDLE;
    VkSemaphore rendered = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
#define CYSLYN_VK_FN(name) PFN_##name name = nullptr;
    CYSLYN_VK_FN(vkCreateInstance) CYSLYN_VK_FN(vkDestroyInstance) CYSLYN_VK_FN(vkEnumeratePhysicalDevices)
    CYSLYN_VK_FN(vkGetPhysicalDeviceQueueFamilyProperties) CYSLYN_VK_FN(vkGetPhysicalDeviceSurfaceSupportKHR)
    CYSLYN_VK_FN(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) CYSLYN_VK_FN(vkGetPhysicalDeviceSurfaceFormatsKHR)
    CYSLYN_VK_FN(vkGetPhysicalDeviceProperties) CYSLYN_VK_FN(vkCreateDevice) CYSLYN_VK_FN(vkGetDeviceProcAddr)
    CYSLYN_VK_FN(vkDestroyDevice) CYSLYN_VK_FN(vkGetDeviceQueue) CYSLYN_VK_FN(vkCreateSwapchainKHR)
    CYSLYN_VK_FN(vkDestroySwapchainKHR) CYSLYN_VK_FN(vkGetSwapchainImagesKHR) CYSLYN_VK_FN(vkAcquireNextImageKHR)
    CYSLYN_VK_FN(vkQueuePresentKHR) CYSLYN_VK_FN(vkCreateCommandPool) CYSLYN_VK_FN(vkDestroyCommandPool)
    CYSLYN_VK_FN(vkAllocateCommandBuffers) CYSLYN_VK_FN(vkBeginCommandBuffer) CYSLYN_VK_FN(vkEndCommandBuffer)
    CYSLYN_VK_FN(vkCmdPipelineBarrier) CYSLYN_VK_FN(vkCmdClearColorImage) CYSLYN_VK_FN(vkQueueSubmit)
    CYSLYN_VK_FN(vkCreateSemaphore) CYSLYN_VK_FN(vkDestroySemaphore) CYSLYN_VK_FN(vkCreateFence)
    CYSLYN_VK_FN(vkDestroyFence) CYSLYN_VK_FN(vkWaitForFences) CYSLYN_VK_FN(vkResetFences)
    CYSLYN_VK_FN(vkDeviceWaitIdle) CYSLYN_VK_FN(vkResetCommandBuffer)
#undef CYSLYN_VK_FN
};

#define LOAD_I(vk, name) vk.name = reinterpret_cast<PFN_##name>(vk.gipa(vk.instance, #name))
#define LOAD_D(vk, name) vk.name = reinterpret_cast<PFN_##name>(vk.vkGetDeviceProcAddr(vk.device, #name))

bool createSurface(WindowSystem& ws, WindowId window, Vk& vk) {
    auto surface = createVulkanSurface(ws, window, vk.instance);
    if (!surface) {
        std::printf("createVulkanSurface: %s\n", surface.status().message());
        return false;
    }
    vk.surface = (VkSurfaceKHR)(*surface); // C cast: pointer on 64-bit ABIs, uint64_t on 32-bit ones
    return true;
}

void destroySwapchain(Vk& vk) {
    if (vk.device) vk.vkDeviceWaitIdle(vk.device);
    if (vk.swapchain) vk.vkDestroySwapchainKHR(vk.device, vk.swapchain, nullptr);
    vk.swapchain = VK_NULL_HANDLE;
    vk.images.clear();
}

bool createSwapchain(WindowSystem& ws, WindowId window, Vk& vk) {
    destroySwapchain(vk);
    VkSurfaceCapabilitiesKHR caps{};
    vk.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk.gpu, vk.surface, &caps);
    // currentExtent may be "undefined" (Wayland): the CySlyn framebuffer size is the source of truth.
    const Extent2D fb = vulkanDrawableSize(ws, window).valueOr(Extent2D{});
    vk.extent = caps.currentExtent.width != 0xFFFFFFFFu ? caps.currentExtent : VkExtent2D{fb.width, fb.height};
    vk.extent.width = std::clamp(vk.extent.width, caps.minImageExtent.width, std::max(caps.minImageExtent.width, caps.maxImageExtent.width));
    vk.extent.height = std::clamp(vk.extent.height, caps.minImageExtent.height, std::max(caps.minImageExtent.height, caps.maxImageExtent.height));
    if (vk.extent.width == 0 || vk.extent.height == 0) return false; // minimized
    std::uint32_t formatCount = 0;
    vk.vkGetPhysicalDeviceSurfaceFormatsKHR(vk.gpu, vk.surface, &formatCount, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    vk.vkGetPhysicalDeviceSurfaceFormatsKHR(vk.gpu, vk.surface, &formatCount, formats.data());
    VkSwapchainCreateInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    info.surface = vk.surface;
    info.minImageCount = std::max(caps.minImageCount, 2u);
    if (caps.maxImageCount) info.minImageCount = std::min(info.minImageCount, caps.maxImageCount);
    info.imageFormat = formats.empty() ? VK_FORMAT_B8G8R8A8_UNORM : formats[0].format;
    info.imageColorSpace = formats.empty() ? VK_COLOR_SPACE_SRGB_NONLINEAR_KHR : formats[0].colorSpace;
    info.imageExtent = vk.extent;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    info.preTransform = caps.currentTransform;
    info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    info.clipped = VK_TRUE;
    if (vk.vkCreateSwapchainKHR(vk.device, &info, nullptr, &vk.swapchain) != VK_SUCCESS) return false;
    std::uint32_t count = 0;
    vk.vkGetSwapchainImagesKHR(vk.device, vk.swapchain, &count, nullptr);
    vk.images.resize(count);
    vk.vkGetSwapchainImagesKHR(vk.device, vk.swapchain, &count, vk.images.data());
    std::printf("swapchain %ux%u, %u images (framebuffer %ux%u)\n", vk.extent.width, vk.extent.height, count, fb.width, fb.height);
    return true;
}

void drawFrame(Vk& vk, float t) {
    vk.vkWaitForFences(vk.device, 1, &vk.fence, VK_TRUE, UINT64_MAX);
    std::uint32_t index = 0;
    if (vk.vkAcquireNextImageKHR(vk.device, vk.swapchain, UINT64_MAX, vk.acquired, VK_NULL_HANDLE, &index) < 0) return;
    vk.vkResetFences(vk.device, 1, &vk.fence);
    vk.vkResetCommandBuffer(vk.cmd, 0);
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    vk.vkBeginCommandBuffer(vk.cmd, &begin);
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = vk.images[index];
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vk.vkCmdPipelineBarrier(vk.cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    const VkClearColorValue color{{0.5f + 0.5f * std::sin(t), 0.2f, 0.5f + 0.5f * std::cos(t), 1.0f}};
    vk.vkCmdClearColorImage(vk.cmd, vk.images[index], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &color, 1, &barrier.subresourceRange);
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = 0;
    vk.vkCmdPipelineBarrier(vk.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    vk.vkEndCommandBuffer(vk.cmd);
    const VkPipelineStageFlags wait = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &vk.acquired;
    submit.pWaitDstStageMask = &wait;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &vk.cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &vk.rendered;
    vk.vkQueueSubmit(vk.queue, 1, &submit, vk.fence);
    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &vk.rendered;
    present.swapchainCount = 1;
    present.pSwapchains = &vk.swapchain;
    present.pImageIndices = &index;
    vk.vkQueuePresentKHR(vk.queue, &present);
}

/// What the main loop and the immediate callback share to draw a frame.
struct App {
    WindowSystem* ws = nullptr; ///< Set when everything below is ready to draw.
    WindowId window{};
    Vk vk;
    bool haveSwapchain = false;
    bool paused = false;
    int frame = 0;
};

/// Live move/resize on Windows and macOS: pollEvents() does not return, the frame is drawn from here (LiveResize.cpp).
void onImmediate(const OsEvent& e, void* user) {
    App& app = *static_cast<App*>(user);
    if (e.type != OsEventType::WindowExposed || !app.ws || !(e.window == app.window) || app.paused || !app.vk.surface) return;
    const Extent2D fb = vulkanDrawableSize(*app.ws, app.window).valueOr(Extent2D{});
    if (!app.haveSwapchain || fb.width != app.vk.extent.width || fb.height != app.vk.extent.height) {
        app.haveSwapchain = createSwapchain(*app.ws, app.window, app.vk); // its WindowPixelSizeChanged comes after the drag
    }
    if (app.haveSwapchain) drawFrame(app.vk, static_cast<float>(app.frame++) * 0.05f);
}

} // namespace

int main(int argc, char** argv) {
    const example::Args args = example::parse(argc, argv);
    App state; // outlives the WindowSystem, which holds its address
    WindowSystemDesc system = example::systemDesc(args, "CySlyn VulkanSurfaceBootstrap");
    system.immediateCallback = &onImmediate;
    system.immediateUser = &state;
    auto created = WindowSystem::create(system);
    if (!created) {
        std::printf("WindowSystem::create failed: %s\n", created.status().message());
        return 1;
    }
    WindowSystem& ws = *created.value();

    // --- The 5-line Cyveyl bridge --------------------------------------------------------------
    WindowDesc desc;
    desc.title = "CySlyn - Vulkan surface bootstrap";
    desc.surfaceApi = SurfaceApi::Vulkan;                                         // 1. Vulkan-capable window
    auto window = ws.createWindow(desc);
    if (!window) {
        std::printf("createWindow: %s\n", window.status().message());
        return 1;
    }
    auto extensions = requiredVulkanInstanceExtensions(ws);                       // 2. instance extensions
    Vk& vk = state.vk;
    vk.gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(vulkanGetInstanceProcAddr(ws)); // 3. loader entry point
    if (!extensions || !vk.gipa) {
        std::printf("Vulkan unavailable: %s\n", extensions ? "no vkGetInstanceProcAddr" : extensions.status().message());
        return 1;
    }
    LOAD_I(vk, vkCreateInstance);
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "CySlyn VulkanSurfaceBootstrap";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo instanceInfo{};
    instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceInfo.pApplicationInfo = &app;
    instanceInfo.enabledExtensionCount = static_cast<std::uint32_t>(extensions->size());
    instanceInfo.ppEnabledExtensionNames = extensions->data();
    if (vk.vkCreateInstance(&instanceInfo, nullptr, &vk.instance) != VK_SUCCESS) {      // 4. VkInstance
        std::printf("vkCreateInstance failed\n");
        return 1;
    }
    LOAD_I(vk, vkDestroyInstance); LOAD_I(vk, vkEnumeratePhysicalDevices); LOAD_I(vk, vkGetPhysicalDeviceQueueFamilyProperties);
    LOAD_I(vk, vkGetPhysicalDeviceSurfaceSupportKHR); LOAD_I(vk, vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
    LOAD_I(vk, vkGetPhysicalDeviceSurfaceFormatsKHR); LOAD_I(vk, vkGetPhysicalDeviceProperties); LOAD_I(vk, vkCreateDevice);
    LOAD_I(vk, vkGetDeviceProcAddr);
    if (!createSurface(ws, *window, vk)) return 1;                                     // 5. VkSurfaceKHR

    // Pick the first GPU queue family with graphics + present.
    std::uint32_t gpuCount = 0;
    vk.vkEnumeratePhysicalDevices(vk.instance, &gpuCount, nullptr);
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    vk.vkEnumeratePhysicalDevices(vk.instance, &gpuCount, gpus.data());
    for (VkPhysicalDevice gpu : gpus) {
        std::uint32_t familyCount = 0;
        vk.vkGetPhysicalDeviceQueueFamilyProperties(gpu, &familyCount, nullptr);
        std::vector<VkQueueFamilyProperties> families(familyCount);
        vk.vkGetPhysicalDeviceQueueFamilyProperties(gpu, &familyCount, families.data());
        for (std::uint32_t f = 0; f < familyCount && !vk.gpu; ++f) {
            VkBool32 present = VK_FALSE;
            vk.vkGetPhysicalDeviceSurfaceSupportKHR(gpu, f, vk.surface, &present);
            if (present && (families[f].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
                vk.gpu = gpu;
                vk.family = f;
            }
        }
    }
    if (!vk.gpu) {
        std::printf("no presentable GPU\n");
        return 1;
    }
    VkPhysicalDeviceProperties props{};
    vk.vkGetPhysicalDeviceProperties(vk.gpu, &props);
    std::printf("GPU: %s, backend %s\n", props.deviceName, ws.backendName());
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo queueInfo{};
    queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queueInfo.queueFamilyIndex = vk.family;
    queueInfo.queueCount = 1;
    queueInfo.pQueuePriorities = &priority;
    const char* deviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo deviceInfo{};
    deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    deviceInfo.queueCreateInfoCount = 1;
    deviceInfo.pQueueCreateInfos = &queueInfo;
    deviceInfo.enabledExtensionCount = 1;
    deviceInfo.ppEnabledExtensionNames = deviceExtensions;
    if (vk.vkCreateDevice(vk.gpu, &deviceInfo, nullptr, &vk.device) != VK_SUCCESS) return 1;
    LOAD_D(vk, vkDestroyDevice); LOAD_D(vk, vkGetDeviceQueue); LOAD_D(vk, vkCreateSwapchainKHR); LOAD_D(vk, vkDestroySwapchainKHR);
    LOAD_D(vk, vkGetSwapchainImagesKHR); LOAD_D(vk, vkAcquireNextImageKHR); LOAD_D(vk, vkQueuePresentKHR);
    LOAD_D(vk, vkCreateCommandPool); LOAD_D(vk, vkDestroyCommandPool); LOAD_D(vk, vkAllocateCommandBuffers);
    LOAD_D(vk, vkBeginCommandBuffer); LOAD_D(vk, vkEndCommandBuffer); LOAD_D(vk, vkCmdPipelineBarrier);
    LOAD_D(vk, vkCmdClearColorImage); LOAD_D(vk, vkQueueSubmit); LOAD_D(vk, vkCreateSemaphore); LOAD_D(vk, vkDestroySemaphore);
    LOAD_D(vk, vkCreateFence); LOAD_D(vk, vkDestroyFence); LOAD_D(vk, vkWaitForFences); LOAD_D(vk, vkResetFences);
    LOAD_D(vk, vkDeviceWaitIdle); LOAD_D(vk, vkResetCommandBuffer);
    vk.vkGetDeviceQueue(vk.device, vk.family, 0, &vk.queue);
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = vk.family;
    vk.vkCreateCommandPool(vk.device, &poolInfo, nullptr, &vk.pool);
    VkCommandBufferAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc.commandPool = vk.pool;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = 1;
    vk.vkAllocateCommandBuffers(vk.device, &alloc, &vk.cmd);
    VkSemaphoreCreateInfo semInfo{};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    vk.vkCreateSemaphore(vk.device, &semInfo, nullptr, &vk.acquired);
    vk.vkCreateSemaphore(vk.device, &semInfo, nullptr, &vk.rendered);
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    vk.vkCreateFence(vk.device, &fenceInfo, nullptr, &vk.fence);
    bool& haveSwapchain = state.haveSwapchain;
    bool& paused = state.paused;
    haveSwapchain = createSwapchain(ws, *window, vk);
    state.window = *window;
    state.ws = &ws;

    EventQueue queue;
    bool running = true;
    for (int frame = 0; running && (args.frames == 0 || frame < args.frames); ++frame) {
        queue.clear();
        ws.pollEvents(queue);
        for (const OsEvent& e : queue.events()) {
            switch (e.type) {
            case OsEventType::QuitRequested:
            case OsEventType::WindowCloseRequested: running = false; break;
            case OsEventType::WindowPixelSizeChanged: haveSwapchain = createSwapchain(ws, *window, vk); break; // pixels, not logical
            case OsEventType::WindowMinimized: paused = true; break;
            case OsEventType::WindowRestored: paused = false; break;
            case OsEventType::AppWillEnterBackground: // Android: the ANativeWindow is about to die
                destroySwapchain(vk);
                destroyVulkanSurface(ws, vk.instance, (VulkanSurfaceHandle)(vk.surface));
                vk.surface = VK_NULL_HANDLE;
                haveSwapchain = false;
                paused = true;
                break;
            case OsEventType::AppDidEnterForeground:
                if (!vk.surface && createSurface(ws, *window, vk)) haveSwapchain = createSwapchain(ws, *window, vk);
                paused = false;
                break;
            default: break;
            }
        }
        if (haveSwapchain && !paused) drawFrame(vk, static_cast<float>(state.frame++) * 0.05f);
    }
    state.ws = nullptr; // nothing left to draw with

    destroySwapchain(vk);
    vk.vkDestroyFence(vk.device, vk.fence, nullptr);
    vk.vkDestroySemaphore(vk.device, vk.rendered, nullptr);
    vk.vkDestroySemaphore(vk.device, vk.acquired, nullptr);
    vk.vkDestroyCommandPool(vk.device, vk.pool, nullptr);
    vk.vkDestroyDevice(vk.device, nullptr);
    if (vk.surface) destroyVulkanSurface(ws, vk.instance, (VulkanSurfaceHandle)(vk.surface));
    vk.vkDestroyInstance(vk.instance, nullptr);
    std::printf("clean shutdown\n");
    return 0;
}

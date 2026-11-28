# Vulkan surface bridge (CySlyn::VulkanSurface → Cyveyl)

`CySlyn::VulkanSurface` gives a Vulkan renderer everything it needs from the window system without exposing
SDL3, OS headers or even `vulkan.h` through CySlyn's headers.

```cmake
find_package(CySlyn 0.1 CONFIG REQUIRED COMPONENTS Core VulkanSurface)
target_link_libraries(cyveyl PRIVATE CySlyn::CySlyn CySlyn::VulkanSurface)
```

## The five lines

```cpp
#include <cyslyn/gpu/VulkanSurface.h>

desc.surfaceApi = cyslyn::SurfaceApi::Vulkan;                              // 1. window created Vulkan-capable
auto window = ws.createWindow(desc);
auto exts   = cyslyn::requiredVulkanInstanceExtensions(ws);                // 2. VK_KHR_surface + platform WSI
auto gipa   = (PFN_vkGetInstanceProcAddr)cyslyn::vulkanGetInstanceProcAddr(ws); // 3. loader entry (volkInitializeCustom)
/* vkCreateInstance with exts->data(), exts->size() */                    // 4. Cyveyl owns the instance
VkSurfaceKHR surface = (VkSurfaceKHR)*cyslyn::createVulkanSurface(ws, *window, instance); // 5. surface
```

* Handles are opaque in CySlyn's API: `VulkanInstanceHandle = void*`, `VulkanPhysicalDeviceHandle = void*`,
  `VulkanSurfaceHandle = std::uint64_t`. Use a C-style cast `(VkSurfaceKHR)handle`: it is a pointer on 64-bit ABIs
  and a `uint64_t` on 32-bit ones.
* With volk: `volkInitializeCustom(gipa)` — Cyveyl never links `vulkan-1.lib`; CySlyn (SDL3) loaded the
  platform loader (`vulkan-1.dll`, `libvulkan.so.1`, MoltenVK) once, reference-counted.
* `vulkanPresentationSupport(ws, instance, gpu, family)` answers "can this queue family present to this
  platform?" before any surface exists (multi-GPU selection).
* `vulkanDrawableSize(ws, window)` == `WindowState::framebufferSize`: use it whenever
  `VkSurfaceCapabilitiesKHR::currentExtent` is `0xFFFFFFFF` (Wayland).

## Swapchain lifecycle driven by CySlyn events

| Event | Cyveyl action |
| --- | --- |
| `WindowPixelSizeChanged` (pixels) | recreate the swapchain with the new extent |
| `WindowMinimized` / extent 0×0 | stop presenting until `WindowRestored` |
| `WindowHdrStateChanged`, `WindowMonitorChanged` | re-evaluate surface formats / colour space, AgX white point |
| `WindowExposed` with `windowData.x == 1` (immediate callback) | live resize on Win32/macOS: render from the callback |
| `AppWillEnterBackground` (Android, immediate callback) | destroy swapchain **and** `destroyVulkanSurface` — the `ANativeWindow` dies |
| `AppDidEnterForeground` | `createVulkanSurface` again, recreate the swapchain |
| before `destroyWindow` | destroy swapchain then surface (surface before instance) |

`examples/VulkanSurfaceBootstrap.cpp` implements this whole loop (instance, GPU + present queue pick, device,
swapchain, recreate on resize, Android background/foreground, clear-and-present) using only `<cyslyn/...>` and `<vulkan/vulkan.h>` with `VK_NO_PROTOTYPES`.

## Errors

| Status | Meaning |
| --- | --- |
| `NotSupported` from `loadVulkanLibrary` / `requiredVulkanInstanceExtensions` | no Vulkan loader, or the driver cannot present (Null backend, SDL offscreen without `VK_EXT_headless_surface`) |
| `InvalidState` from `createVulkanSurface` | window not created with `SurfaceApi::Vulkan` |
| `InvalidArgument` | null `VkInstance` |
| `PlatformError` | the WSI call failed (message from the driver) |

---
id: vulkan
title: Vulkan surfaces
description: Create presentation surfaces and manage swapchain lifetime.
section: Manual
order: 50
parent: integration
revision: 1
---

## Create a surface {#surface}

Link `CySlyn::VulkanSurface` and include `cyslyn/gpu/VulkanSurface.h`.
Create the window with `WindowDesc::surfaceApi = SurfaceApi::Vulkan`; an ordinary window cannot gain this capability afterward.

1. Check `requiredVulkanInstanceExtensions(system)`.
2. Obtain `vulkanGetInstanceProcAddr(system)` and check for null before passing it to your Vulkan loader.
3. Create your `VkInstance` with those instance extensions.
4. Call `createVulkanSurface(system, window, instance)` and check its `Result`.
5. Select the presentation queue and create the swapchain in renderer code.

Public CySlyn headers need no Vulkan headers. Dispatchable handles cross as `void*`; surfaces cross as
`std::uint64_t`. Cast back to Vulkan types in renderer code. `vulkanPresentationSupport` queries a queue family
before surface creation; `vulkanDrawableSize` returns framebuffer pixels.

Extension strings remain valid while the Vulkan library is loaded. Vulkan-capable windows load it implicitly;
`loadVulkanLibrary` also accepts an optional path. Keep it loaded while dependent functions/resources are in use.

## Event-driven lifetime {#lifecycle}

| Event / action | Renderer action |
| --- | --- |
| `WindowPixelSizeChanged` | Recreate the swapchain in pixels |
| Minimized / zero extent | Suspend presentation |
| HDR / monitor change | Reconsider surface format and colour space |
| Immediate live-resize `WindowExposed`, `windowData.x == 1` | Redraw when appropriate |
| Android `AppWillEnterBackground` | Immediately destroy swapchain and surface |
| Android `AppDidEnterForeground` | Recreate surface and swapchain |
| Teardown | Destroy swapchain, surface, then window/instance |

Use `destroyVulkanSurface` with the matching instance and allocation callbacks.
CySlyn does not own your renderer resources. `examples/VulkanSurfaceBootstrap.cpp` demonstrates the full loop.

## Errors {#errors}

Null has no native Vulkan surface. SDL offscreen needs a suitable headless extension.
Unavailable presentation returns `NotSupported`; a non-Vulkan window returns `InvalidState`;
a null instance returns `InvalidArgument`. Preserve driver messages for other errors.

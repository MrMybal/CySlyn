---
id: integration
title: CMake and ownership
description: Choose CMake targets, share SDL3 and assign resource ownership.
section: Manual
order: 20
parent: overview
revision: 1
---

## Exported targets {#targets}

```cmake
find_package(CySlyn 0.1 CONFIG REQUIRED COMPONENTS Core VulkanSurface)
target_link_libraries(app PRIVATE CySlyn::CySlyn CySlyn::VulkanSurface)
```

| Target | Purpose |
| --- | --- |
| `CySlyn::CySlyn` | Main interface, links Core |
| `CySlyn::Core` | Windows, monitors, events and OS services |
| `CySlyn::VulkanSurface` | Optional presentation bridge |

A superbuild can use `add_subdirectory(CySlyn)`. `CYSLYN_BUILD_VULKAN_SURFACE` controls the Vulkan target;
`CYSLYN_BUILD_TESTS` and `CYSLYN_BUILD_EXAMPLES` enable development targets.
`CYSLYN_WITH_SDL3=OFF` creates a Null-only library.

## Local SDL3 and sharing {#sdl3}

Resolution order: existing `SDL3::SDL3-static`, `CYSLYN_SDL3_SOURCE_DIR` cache/environment value,
`third_party/sdl3/`, `../third_party/SDL3`, then `find_package(SDL3)`. There is no build-time download.
The installed package resolves the static SDL3 archive while keeping its headers private.

Use one SDL3 static target with CyPylor. CySlyn holds video/events subsystem references; other SDL clients
should use `SDL_InitSubSystem` / `SDL_QuitSubSystem` and avoid global `SDL_Quit`. Pump CySlyn first:
foreign gamepad/joystick, sensor, audio, camera, render and user events remain available in order.

## Resource ownership {#ownership}

Create and operate a `WindowSystem` on one thread, the main thread on Apple platforms. Only `wakeUp()` is
thread-safe. SDL3 allows one live system per process; independent Null systems can coexist.

The system owns windows and cursors. The application owns its rendering device, Vulkan instance, surfaces
and swapchains. Destroy swapchains/surfaces before their window and instance. Copy queue text before clear.

The CMake installation includes the complete manual under `share/CySlyn/Documentation` when the generated
reader exists and `CYSLYN_INSTALL_DOCUMENTATION=ON`. Reading needs no Node.js.

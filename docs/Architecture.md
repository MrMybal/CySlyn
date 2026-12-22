# CySlyn architecture

CySlyn is the windowing, display/HDR, OS-lifecycle and GPU-surface layer of Cyngine. It is a standalone C++20
static library (MIT) with two backends behind one public API:

```text
               include/cyslyn/  (public, OS/SDL/Vulkan-free)
 ┌──────────────────────────────────────────────────────────────────┐
 │ WindowSystem  EventQueue/OsEvent  Scancode  Monitor/HDR  Cursor  │
 │ Clipboard  FileDialog  NativeWindowHandle   gpu/VulkanSurface    │
 └───────────────┬──────────────────────────────────────────────────┘
                 │ detail::Backend (src/core/Backend.h, private)
        ┌────────┴─────────┐
        │                  │
 src/platform/null   src/platform/sdl3 ──► SDL3::SDL3-static (PRIVATE, zlib)
 (Headless: CI,      (Win32, X11, Wayland, Cocoa, UIKit, Android,
  tests, servers)     + SDL offscreen/dummy drivers)
```

## Targets

| Target | Content | Links |
| --- | --- | --- |
| `CySlyn::Core` (`cyslyn_core`) | public API, `EventQueue`, Null backend, private SDL3 backend, DXGI HDR query (Windows) | `SDL3::SDL3-static` **PRIVATE** (`$<LINK_ONLY:>` in the export), `dxgi` on Windows |
| `CySlyn::VulkanSurface` (`cyslyn_vulkan_surface`) | `gpu/VulkanSurface.h`: loader, instance extensions, `VkSurfaceKHR` create/destroy, presentation support | `CySlyn::Core` |
| `CySlyn::CySlyn` | interface target = `Core` | `CySlyn::Core` |

`VulkanSurface` needs no Vulkan headers to build or consume: handles cross the API as `void*` /
`std::uint64_t` (`VkSurfaceKHR` is a 64-bit non-dispatchable handle on every ABI).

## Source map

| Path | Role |
| --- | --- |
| `src/core/Backend.h` | private virtual interface implemented by both backends + `WindowSystemAccess` |
| `src/core/WindowSystem.cpp` | backend selection (`Auto` → SDL3 if compiled, `CYSLYN_BACKEND=null|sdl3` override), argument validation, forwarding, `os/` free functions |
| `src/core/EventQueue.cpp` | pre-allocated event array + UTF-8 text arena |
| `src/core/Core.cpp` | scancode name tables, event names, `computeChromeHitTest` |
| `src/platform/null/NullBackend.cpp` | deterministic headless desktop + `HeadlessControl` injection API |
| `src/platform/sdl3/Sdl3Backend.cpp` | windows, monitors, cursors, keyboard, clipboard, dialogs, Vulkan |
| `src/platform/sdl3/Sdl3Events.cpp` | non-destructive SDL event pump and SDL → `OsEvent` translation |
| `src/platform/sdl3/Sdl3Hdr.cpp` | DXGI 1.6 panel luminance (Windows), stub elsewhere |
| `src/gpu/VulkanSurface.cpp` | `CySlyn::VulkanSurface` front-end |

## Design rules

1. **No OS/SDL/Vulkan leak.** Public headers include only the C++ standard library. Native handles are
   `void*` fields (`NativeWindowHandle`). Enforced by `tests/Contracts.cpp` (token scan of `include/cyslyn/`)
   and by compiling every public header alone with only `include/` on the include path.
2. **Raw events only.** CySlyn reports what the OS says (`OsEvent`); it never maps keys to actions, never
   filters, debounces or applies deadzones and never touches gamepads. That is CyPylor's job.
3. **Zero allocation per frame.** `EventQueue` reserves its events and text arena once; `pollEvents()` appends,
   the caller `clear()`s. When the queue has no room for an event or for its text, it stays in the OS queue for the
   next poll with all that follow, foreign events included (nothing is lost, cut or reordered).
4. **Reference-counted SDL3.** `SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS)` /
   `SDL_QuitSubSystem(...)`; never `SDL_Init`/`SDL_Quit`. One SDL3 `WindowSystem` per process (the OS event
   queue is global); any number of Null systems.
5. **Shared event queue etiquette.** CySlyn pumps once, takes events in order with `SDL_PeepEvents`, consumes
   the app/display/window/keyboard/mouse/touch/pinch/clipboard/drop ranges (pen events are discarded — SDL already
   synthesizes mouse/touch from them) and puts **every other event back** with `SDL_ADDEVENT` (no filter or
   watcher re-run): joystick, gamepad, sensor, audio, camera, render and user events reach CyPylor intact and in
   order. The wake-up event is a registered type tagged with the backend address.
6. **Errors are values.** Every fallible call returns `Status` / `Result<T>`. `NotSupported` means "this
   driver/compositor cannot" (Wayland positioning, offscreen hit testing...), `PlatformError` means the OS failed.

## Threading

All calls on the thread that created the `WindowSystem` (the main thread on macOS/iOS), except
`WindowSystem::wakeUp()`. The `ImmediateEventCallback` may run on the Android Java thread or inside a Win32/macOS
modal resize loop; file-dialog completions are marshalled through a mutex into the next `pollEvents()`, with a wake-up
event that ends `waitEvents()`.

## Platform scope

Windows and Linux are the exercised desktop targets. Android has native build/link coverage only; macOS/iOS have not been built for this publication. See the [manual](../Documentation/Documentation.html#/en/troubleshooting) for backend and platform limitations.

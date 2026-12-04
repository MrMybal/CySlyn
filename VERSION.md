# CySlyn Version History

[Français](VERSION.fr.md)

## 0.1.1 (2026-12-04)

- Optional `CYSLYN_TRACE` integration with a common CyInsightLib runtime, private scopes for window/event/OS/Vulkan operations,
  queue pressure metrics and a host-owned capture example.
- Tracing presets and installed-package resolution; disabled builds need no CyInsightLib SDK or runtime.
- CyInsightLib runtime pinned to 0.1.1 (revision `bc844721`, trace format 1.1); installed packages must match that
  version exactly because CyInsightLib promises no binary compatibility across releases.

## 0.1.0 (2026-11-28)

- Initial standalone C++20 windowing / display / OS-lifecycle / GPU-surface library for Cyngine (MIT).
- Public API without SDL3, OS or Vulkan headers: `WindowSystem`, `WindowDesc`/`WindowState`, `MonitorInfo` +
  `HdrCapabilities`, `DisplayMode`, cursors and `CursorMode`, `NativeWindowHandle`, `EventQueue` + 64-byte
  `OsEvent`, USB HID `Scancode` (247 values, 1:1 with SDL3), clipboard, file dialogs, power, theme.
- Backends: private static SDL3 3.4.2 (Win32, X11, Wayland, Cocoa, UIKit, Android, offscreen) and Null/Headless
  with a full simulation and injection API (`HeadlessControl`).
- Window modes: windowed, borderless fullscreen, exclusive fullscreen, multi-window, custom chrome hit testing.
- Displays: multi-monitor, exact refresh rates, High-DPI logical vs framebuffer sizes, HDR (SDR white, headroom,
  DXGI panel nits on Windows).
- Input as raw OS events only: keys (scancode + keycode + mods), localized key names, UTF-8 text and IME, raw
  relative mouse, confined cursor, wheel, touch, pinch, device hot-plug; drag & drop.
- SDL3 cohabitation with CyPylor: `SDL_InitSubSystem`/`SDL_QuitSubSystem` only, non-destructive event pump that
  re-queues foreign events in order, one shared `SDL3::SDL3-static`.
- `CySlyn::VulkanSurface`: loader, instance extensions, `vkGetInstanceProcAddr`, `VkSurfaceKHR` create/destroy,
  presentation support.
- Tooling: CMake presets, `find_package(CySlyn)` export (SDL3 resolved locally, never downloaded),
  `scripts/build.py`, `scripts/validate.py`, `scripts/build_android.py`, `scripts/generate_scancodes.py`.

- English/French HTML manual generated with CyDoc 0.2.0 and included in the CMake installation.

## Availability and limitations

- Initial source publication; no Alpha, Beta or Stable designation has been established.
- Validated on Windows x64 and Linux x64 (X11, Wayland, offscreen); Android arm64 is build/link validated only;
  macOS/iOS are not built in this release's validation. See the [manual](Documentation/Documentation.html#/en/troubleshooting) and [issue tracker](https://github.com/MrMybal/CySlyn/issues).

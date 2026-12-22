# CySlyn Version History

[Français](VERSION.fr.md)

## Unreleased

Corrections from the audit of 2026-12-22 (commit `33461f7`). No file format is involved. Rebuild the applications: the
library is static and `OsEvent` has a renamed field.

- **B1: a dropped path is never cut or empty any more (behavior change).** Dropping about 950 files filled the 64 KiB
  text arena of `EventQueue`; the next path arrived cut and the following ones empty, as valid events. An event whose
  text does not fit now waits for the next `pollEvents()`, in order, with everything behind it. The same holds for typed
  text and IME text, in both backends. A large drop can therefore span several polls:
  `DropComplete` still comes last. Clear the queue between two polls, or nothing more can arrive.
  - **API:** `OsEvent::reserved` is now `OsEvent::flags` (`OsEventFlags`, same place, same size, 0 by default).
    `OsEventFlags::TextTruncated` marks an event whose text was cut: only a text larger than the whole arena, or a direct
    `pushWithText()` without room.
  - When a queue fills up, the events left to other SDL clients (CyPylor) also keep their order; they were put back
    behind newer ones.
- **B2: no path of a file dialog is lost any more (behavior change).** With SDL3, what did not fit in the queue was
  dropped (more than 4096 files) or cut (more than 64 KiB of paths), while `dialog.count` announced everything. The rest
  of the answer now waits for the next `pollEvents()`, ahead of newer events. Wait for `count` paths instead of expecting
  them all from one poll.
- **B3: a window closes the windows it owns (behavior change).** With SDL3 on a desktop, destroying a parent also
  destroyed its children, but CySlyn still listed them in `windows()`, visible and with a size of 0; elsewhere, and with
  the Null backend, they stayed open. `destroyWindow(parent)` now destroys the whole family on every backend and driver,
  children first, with one `WindowDestroyed` each. Destroying a child after its parent returns `NotFound`.
- **B4: the answer of a file dialog ends `waitEvents()`.** With SDL3 it comes from another thread and woke nobody: a tool
  asleep in `waitEvents()` saw the chosen file at the next event or at the end of the timeout. A `wakeUp()` made just
  before the wait was lost in the same way: it now ends the next `waitEvents()`, as with the Null backend. The Null
  backend no longer sleeps when a queued dialog response is ready.
- **B5: `MonitorHdrChanged` is sent with SDL3.** It was documented but only the Null backend sent it: SDL reports HDR per
  window. It is now deduced from the windows and comes just before their `WindowHdrStateChanged`, once per change of the
  monitor. `MonitorInfo::hdr` follows too: after a switch, `hdrEnabled` kept its value from the start of the program.
  Limit: SDL says nothing about a monitor that has none of your windows; the change is then reported when a window is
  created there (on Windows, `monitorInfo()` gives the current state at any time).
- **A1: a window that freezes while it is moved or resized is easier to fix.** Windows keeps `pollEvents()` from
  returning during that time; only `WindowSystemDesc::immediateCallback` can draw. New ready-to-copy example
  `examples/LiveResize.cpp`; `VulkanSurfaceBootstrap` froze too and now draws from the callback. Debug builds of CySlyn
  give one warning in the SDL log when it happens without a callback; the environment variable `CYSLYN_DEV_WARNINGS`
  (`1` or `0`) decides for any build. Nothing changes for a host that has its callback.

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

# Displays, fullscreen modes, DPI and HDR

## Window modes

| `WindowMode` | What happens | Typical use |
| --- | --- | --- |
| `Windowed` | normal decorated (or `Borderless` / `CustomChrome`) window | editor, tools, windowed games |
| `BorderlessFullscreen` | desktop-sized window on its monitor, **no video mode change** | default "fullscreen": instant alt-tab, overlays work |
| `ExclusiveFullscreen` | real mode switch to `WindowDesc::fullscreenMode` / `setWindowMode(..., &mode)` | lowest latency, non-native resolutions, 360 Hz panels |

```cpp
// Highest refresh rate at the desktop resolution of the monitor hosting the window.
const MonitorId monitor = ws.windowState(window)->monitor;
DisplayMode best = ws.monitorInfo(monitor)->desktopMode;
for (const DisplayMode& m : *ws.displayModes(monitor))
    if (m.size == best.size && m.refreshRateMilliHz > best.refreshRateMilliHz) best = m;
ws.setWindowMode(window, WindowMode::ExclusiveFullscreen, &best);
```

* Modes belong to a monitor: request a mode of the monitor **currently hosting** the window. A size the monitor
  does not offer returns `NotSupported` (no silent fallback). `closestDisplayMode(monitor, size, milliHz)` mirrors
  `SDL_GetClosestFullscreenDisplayMode`.
* `refreshRateMilliHz` is the exact rational rate × 1000 (`59940` = 59.94 Hz, `143912` = 143.912 Hz); the raw
  numerator/denominator are kept too.
* **Mode changes are asynchronous** on X11, Wayland and macOS: the call returns once the request is issued; the
  window manager confirms later through `WindowEnterFullscreen` / `WindowLeaveFullscreen` / `WindowResized` /
  `WindowPixelSizeChanged`. Drive swapchain recreation from those events, not from the call. Some compositors
  refuse requests (observed: WSLg's Weston never honours `unset_fullscreen`); CySlyn reports what the OS does.
* Leaving exclusive fullscreen (or destroying the window) restores the desktop mode.

## Logical size vs framebuffer pixels (High-DPI)

| Field | Unit | Use |
| --- | --- | --- |
| `WindowState::logicalSize`, `WindowResized` | logical units ("points") | UI layout, mouse coordinates |
| `WindowState::framebufferSize`, `WindowPixelSizeChanged` | **pixels** | **swapchain extent** (Cyveyl) |
| `pixelDensity` | framebuffer ÷ logical | 2.0 on Retina, 1.0 on Windows/Linux (DPI-aware) |
| `displayScale` | OS UI scale of the hosting monitor | UI scaling (Windows 150 % → 1.5) |

Create windows with `WindowFlags::HighPixelDensity` (default) to get full-resolution framebuffers on macOS/
Wayland. On Windows CySlyn (through SDL3) is per-monitor-DPI-aware v2: logical = pixels and `displayScale`
carries the 125/150/200 % factor; `WindowDisplayScaleChanged` fires when a window crosses to a monitor with a
different scale. `DisplayMode::size` is in desktop units; scan-out pixels = `size × pixelDensity`.

## Multi-monitor

`monitors()` returns every monitor (`bounds` and `usableBounds` in desktop coordinates, current/desktop mode,
content scale, orientation, HDR). Hot-plug and changes are events: `MonitorAdded/Removed/Moved/ModeChanged/
ContentScaleChanged/OrientationChanged/HdrChanged`; windows report `WindowMonitorChanged`.

## HDR (for Cyveyl's AgX tone mapper)

`HdrCapabilities` (on `MonitorInfo::hdr`, and per window on `WindowState` / `WindowHdrStateChanged`) follows
SDL3 / scRGB conventions where 1.0 = 80 nits:

| Field | Meaning |
| --- | --- |
| `hdrEnabled` | the OS composes this output in HDR (Windows "Use HDR", macOS EDR, Wayland colour management) |
| `sdrWhiteLevel` | value of SDR white in linear HDR space (`sdrWhiteNits()` = level × 80) — AgX "paper white" |
| `hdrHeadroom` | extra range above SDR white (1.0 when HDR is off) |
| `maxLuminanceNits`, `maxFullFrameLuminanceNits`, `minLuminanceNits` | panel EDID values; Windows (DXGI 1.6 `IDXGIOutput6::GetDesc1`) only, 0 = unknown |
| `peakNits()` | what the swapchain can reach **now**: SDR white when HDR is off, else EDID peak, else SDR white × headroom |

SDL3 publishes SDR white and headroom per window: query a window on the monitor (or listen to
`WindowHdrStateChanged`) for exact values; `MonitorInfo::hdr` fills them from one of your windows when present
and otherwise derives the headroom from the EDID peak.

`MonitorHdrChanged` is deduced from the windows: it comes just before their `WindowHdrStateChanged`, once per change of
the monitor. A monitor that has none of your windows reports its change when one is created there. SDL3 does not refresh
the HDR state of a window that moves to another monitor on Windows and macOS: after `WindowMonitorChanged`, prefer
`monitorInfo(monitor)->hdr`.

```cpp
const WindowState st = *ws.windowState(window);
if (st.hdrEnabled) {
    agx.paperWhiteNits = st.sdrWhiteLevel * kScRgbReferenceWhiteNits;
    agx.displayPeakNits = ws.monitorInfo(st.monitor)->hdr.peakNits();
    // Cyveyl picks an HDR swapchain (e.g. VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT / HDR10_ST2084)
}
```

## Power and screen saver

`setKeepScreenAwake(true)` (default via `WindowSystemDesc::keepScreenAwake`) inhibits the screen saver/display
sleep; `powerInfo()` reports battery source, percent and remaining seconds; `systemTheme()` + `SystemThemeChanged`.

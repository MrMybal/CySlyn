---
id: displays
title: Windows, DPI and HDR
description: Choose fullscreen modes and interpret display scaling and HDR.
section: Manual
order: 40
parent: overview
revision: 2
---

## Window modes {#modes}

| Mode | Behavior |
| --- | --- |
| `Windowed` | Ordinary window, optionally borderless or custom chrome |
| `BorderlessFullscreen` | Covers its monitor without changing the video mode |
| `ExclusiveFullscreen` | Requests a supported monitor resolution and refresh rate |

Enumerate `displayModes(monitor)` or use `closestDisplayMode` for the monitor hosting the window.
Pass the chosen mode to `setWindowMode(window, WindowMode::ExclusiveFullscreen, &mode)`.
Unsupported requests return `NotSupported`; leaving exclusive fullscreen restores the desktop mode.

`refreshRateMilliHz` is the rational refresh rate × 1000 (59940 means 59.94 Hz).
Changes can be asynchronous on X11, Wayland and macOS: observe `WindowEnterFullscreen`,
`WindowLeaveFullscreen` and size events. A compositor can refuse a request.

## Logical size and framebuffer {#dpi}

Use `logicalSize` for UI layout and `framebufferSize` for render targets/swapchain extent.
`pixelDensity` relates framebuffer pixels to logical units; `displayScale` is the OS UI scale.
The default `HighPixelDensity` flag requests full-resolution framebuffers.

Listen to `WindowResized`, `WindowPixelSizeChanged`, `WindowDisplayScaleChanged` and
`WindowMonitorChanged`. Refresh monitor information after hot-plug/mode events.
Custom chrome uses `CustomChromeDesc` or `setHitTestCallback` for caption/resize regions and client holes.

## HDR interpretation {#hdr}

| Field | Meaning |
| --- | --- |
| `hdrEnabled` | OS currently composes this output in HDR |
| `sdrWhiteLevel` | Linear SDR white; multiply by 80 for nits |
| `hdrHeadroom` | Available range above SDR white |
| `maxLuminanceNits` and related fields | Windows DXGI panel metadata; 0 means unknown |
| `peakNits()` | SDR white with HDR off; otherwise known panel peak or white × headroom |

SDL3 supplies white/headroom per window. Inspect the target window's state and `WindowHdrStateChanged`.
`MonitorHdrChanged` comes just before them, once per change of the monitor, and `monitorInfo()` agrees with it.
SDL3 says nothing about a monitor that has none of your windows: a change is then reported when a window is created
there. Until then, monitor information may use defaults; on Windows, `hdrEnabled` is always current.
The renderer chooses formats, colour space and tone mapping using these values; see [Vulkan](doc:vulkan#lifecycle).

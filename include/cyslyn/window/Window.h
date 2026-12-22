// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cyslyn/core/Types.h>

#include <cstdint>
#include <string>

namespace cyslyn {

enum class WindowMode : std::uint8_t {
    Windowed = 0,
    BorderlessFullscreen,  ///< Desktop-sized borderless window on its monitor (instant alt-tab, no mode switch).
    ExclusiveFullscreen,   ///< Real video mode switch (WindowDesc::fullscreenMode / setExclusiveFullscreenMode).
};

/// Graphics API the window will be used with. Vulkan loads the Vulkan loader at window creation and is
/// required by CySlyn::VulkanSurface.
enum class SurfaceApi : std::uint8_t {
    None = 0,
    Vulkan,
};

enum class WindowFlags : std::uint32_t {
    None = 0,
    Resizable = 1u << 0,
    Hidden = 1u << 1,           ///< Create hidden; call showWindow() when the first frame is ready.
    Borderless = 1u << 2,       ///< No OS decoration while windowed.
    CustomChrome = 1u << 3,     ///< Borderless + hit-test driven move/resize (see CustomChromeDesc).
    HighPixelDensity = 1u << 4, ///< Request a full-resolution framebuffer on HiDPI/Retina (recommended).
    AlwaysOnTop = 1u << 5,
    Transparent = 1u << 6,      ///< Per-pixel alpha composition with the desktop.
    Utility = 1u << 7,          ///< Tool window (no taskbar entry).
    Maximized = 1u << 8,
    NotFocusable = 1u << 9,
    MouseGrabbed = 1u << 10,
};

[[nodiscard]] constexpr WindowFlags operator|(WindowFlags a, WindowFlags b) noexcept {
    return static_cast<WindowFlags>(static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b));
}
[[nodiscard]] constexpr WindowFlags operator&(WindowFlags a, WindowFlags b) noexcept {
    return static_cast<WindowFlags>(static_cast<std::uint32_t>(a) & static_cast<std::uint32_t>(b));
}
[[nodiscard]] constexpr bool hasFlag(WindowFlags value, WindowFlags flag) noexcept {
    return (static_cast<std::uint32_t>(value) & static_cast<std::uint32_t>(flag)) != 0;
}

/// Result of a custom-chrome hit test (values identical to SDL_HitTestResult).
enum class HitTestResult : std::uint8_t {
    Normal = 0,     ///< Regular client area (buttons, viewport...).
    Draggable,      ///< Title bar: dragging moves the window, double click maximizes (OS behaviour).
    ResizeTopLeft,
    ResizeTop,
    ResizeTopRight,
    ResizeRight,
    ResizeBottomRight,
    ResizeBottom,
    ResizeBottomLeft,
    ResizeLeft,
};

/// Data-driven custom chrome (no callback needed): caption band + resize border, minus client "holes"
/// (min/max/close buttons, tabs, search box...). All values are logical units, relative to the window.
struct CustomChromeDesc {
    static constexpr std::uint32_t kMaxClientRegions = 16;
    std::uint32_t captionHeight = 32;
    std::uint32_t resizeBorder = 6;     ///< 0 disables edge resizing.
    std::uint32_t clientRegionCount = 0;
    Rect clientRegions[kMaxClientRegions]{};
};

/// Pure, backend independent evaluation of CustomChromeDesc (also used by the SDL3 hit-test trampoline).
/// Order: client regions > resize border (if window is resizable and not maximized) > caption > Normal.
[[nodiscard]] HitTestResult computeChromeHitTest(const CustomChromeDesc& desc, Extent2D windowLogicalSize,
                                                 Point2D point, bool resizable = true) noexcept;

/// Optional programmable hit test. Called on the event thread, possibly inside the OS modal move/resize loop:
/// must be fast and must not call back into CySlyn.
using HitTestCallback = HitTestResult (*)(WindowId window, Point2D logicalPoint, void* user);

struct WindowDesc {
    std::string title = "CySlyn";
    Extent2D size{1280, 720};      ///< Logical size for Windowed mode.
    bool centered = true;          ///< Ignore `position` and center on `monitor`.
    Point2D position{};            ///< Desktop logical coordinates when !centered.
    MonitorId monitor{};           ///< 0 = primary.
    WindowMode mode = WindowMode::Windowed;
    DisplayMode fullscreenMode{};  ///< ExclusiveFullscreen target (0 fields = monitor desktop mode / closest).
    WindowFlags flags = WindowFlags::Resizable | WindowFlags::HighPixelDensity;
    SurfaceApi surfaceApi = SurfaceApi::None;
    Extent2D minSize{};            ///< 0 = no constraint.
    Extent2D maxSize{};
    WindowId parent{};             ///< Optional parent (utility / popup windows): kept above it, destroyed with it.
    CustomChromeDesc chrome{};     ///< Used when flags contain CustomChrome.
};

/// Snapshot of a window's state. logicalSize vs framebufferSize:
/// logicalSize is in "points" (what UI layout uses), framebufferSize is in real pixels (what Cyveyl's
/// swapchain must use). pixelDensity = framebuffer / logical. displayScale = OS UI scale of its monitor.
struct WindowState {
    WindowId id{};
    WindowMode mode = WindowMode::Windowed;
    Point2D position{};
    Extent2D logicalSize{};
    Extent2D framebufferSize{};
    float pixelDensity = 1.0f;
    float displayScale = 1.0f;
    MonitorId monitor{};
    Rect safeArea{};               ///< Logical, area not covered by notches/system bars.
    bool visible = false;
    bool focused = false;
    bool mouseFocused = false;
    bool minimized = false;
    bool maximized = false;
    bool occluded = false;
    bool borderless = false;
    bool resizable = false;
    bool customChrome = false;
    bool textInputActive = false;
    bool hdrEnabled = false;
    float sdrWhiteLevel = 1.0f;
    float hdrHeadroom = 1.0f;
};

} // namespace cyslyn

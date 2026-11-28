// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cstdint>

namespace cyslyn {

/// Opaque window identifier. 0 is never a valid window. Stable for the window's lifetime.
struct WindowId {
    std::uint32_t value = 0;
    [[nodiscard]] constexpr bool isValid() const noexcept { return value != 0; }
    friend constexpr bool operator==(WindowId, WindowId) noexcept = default;
};

/// Opaque monitor identifier. 0 means "none / unknown". A replugged monitor may get a new id.
struct MonitorId {
    std::uint32_t value = 0;
    [[nodiscard]] constexpr bool isValid() const noexcept { return value != 0; }
    friend constexpr bool operator==(MonitorId, MonitorId) noexcept = default;
};

/// Opaque cursor identifier returned by createSystemCursor/createCustomCursor. 0 = default cursor.
struct CursorId {
    std::uint32_t value = 0;
    [[nodiscard]] constexpr bool isValid() const noexcept { return value != 0; }
    friend constexpr bool operator==(CursorId, CursorId) noexcept = default;
};

struct Point2D {
    std::int32_t x = 0;
    std::int32_t y = 0;
    friend constexpr bool operator==(Point2D, Point2D) noexcept = default;
};

struct Extent2D {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    [[nodiscard]] constexpr bool isEmpty() const noexcept { return width == 0 || height == 0; }
    friend constexpr bool operator==(Extent2D, Extent2D) noexcept = default;
};

/// Integer rectangle. Desktop coordinates are logical ("screen") units, see docs/DisplayAndHdr.md.
struct Rect {
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;

    [[nodiscard]] constexpr bool contains(Point2D p) const noexcept {
        return p.x >= x && p.y >= y && static_cast<std::int64_t>(p.x) < static_cast<std::int64_t>(x) + width &&
               static_cast<std::int64_t>(p.y) < static_cast<std::int64_t>(y) + height;
    }
    friend constexpr bool operator==(const Rect&, const Rect&) noexcept = default;
};

/// Pixel format of a display mode (informational; swapchain format selection belongs to Cyveyl).
enum class PixelFormat : std::uint8_t {
    Unknown = 0,
    Rgb888,
    Bgr888,
    Xrgb8888,
    Xbgr8888,
    Argb8888,
    Abgr8888,
    Xrgb2101010,
    Xbgr2101010,
    Rgba64Float,
    Other,
};

/// One video mode of a monitor (same semantics as SDL3).
/// - size: in desktop coordinates. Scan-out pixels = size * pixelDensity. On Windows/Linux the two are
///   equal (pixelDensity 1.0); on a Retina "looks like 1440x900" mode size is 1440x900 and pixelDensity 2.0.
/// - pixelDensity: framebuffer pixels per desktop unit.
/// - refreshRateMilliHz: exact rational rate * 1000 (59940 for 59.94 Hz, 360000 for 360 Hz). 0 = unknown.
struct DisplayMode {
    Extent2D size{};
    std::uint32_t refreshRateMilliHz = 0;
    float pixelDensity = 1.0f;
    PixelFormat format = PixelFormat::Unknown;
    std::uint32_t refreshRateNumerator = 0;   ///< Raw rational rate when known (e.g. 60000).
    std::uint32_t refreshRateDenominator = 0; ///< e.g. 1001. 0 if unknown.

    [[nodiscard]] constexpr float refreshRateHz() const noexcept { return static_cast<float>(refreshRateMilliHz) / 1000.0f; }
    friend constexpr bool operator==(const DisplayMode&, const DisplayMode&) noexcept = default;
};

/// Display orientation (mobile panels, rotated desktop monitors).
enum class Orientation : std::uint8_t {
    Unknown = 0,
    Landscape,
    LandscapeFlipped,
    Portrait,
    PortraitFlipped,
};

enum class SystemTheme : std::uint8_t {
    Unknown = 0,
    Light,
    Dark,
};

} // namespace cyslyn

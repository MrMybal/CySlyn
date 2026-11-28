// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cyslyn/core/Types.h>

#include <string>

namespace cyslyn {

/// Reference luminance of scRGB / SDR white (1.0) in nits, as used by Windows, SDL3 and Cyveyl.
inline constexpr float kScRgbReferenceWhiteNits = 80.0f;

/// HDR state of a monitor (or of the monitor a window currently lives on).
/// The values follow SDL3 semantics, expressed relative to scRGB 1.0 = 80 nits:
/// - sdrWhiteLevel: value of SDR white in the linear HDR colourspace (1.0 when HDR is off, e.g. 2.5 = 200 nits).
/// - hdrHeadroom:   additional range above SDR white (1.0 when HDR is off, e.g. 4.0 = 4x SDR white).
/// Cyveyl's AgX tone mapper uses sdrWhiteNits() as paper white and peakNits() as display max.
struct HdrCapabilities {
    bool hdrEnabled = false;      ///< The OS composes this output in HDR (Windows "Use HDR", macOS EDR, Wayland HDR).
    float sdrWhiteLevel = 1.0f;
    float hdrHeadroom = 1.0f;
    float maxLuminanceNits = 0.0f;     ///< Panel peak from EDID/OS when available, 0 if unknown.
    float maxFullFrameLuminanceNits = 0.0f; ///< 0 if unknown.
    float minLuminanceNits = 0.0f;     ///< 0 if unknown.

    [[nodiscard]] constexpr float sdrWhiteNits() const noexcept { return sdrWhiteLevel * kScRgbReferenceWhiteNits; }
    /// Brightest level the swapchain can reach *now*: SDR white when the OS composes in SDR (even if the panel's
    /// EDID peak is higher), otherwise the EDID/DXGI peak if known, else SDR white * headroom.
    [[nodiscard]] constexpr float peakNits() const noexcept {
        if (!hdrEnabled) return sdrWhiteNits();
        return maxLuminanceNits > 0.0f ? maxLuminanceNits : sdrWhiteNits() * (hdrHeadroom > 1.0f ? hdrHeadroom : 1.0f);
    }
    friend constexpr bool operator==(const HdrCapabilities&, const HdrCapabilities&) noexcept = default;
};

struct MonitorInfo {
    MonitorId id{};
    std::string name{};            ///< UTF-8 human readable name ("DELL U2723QE"), may be empty.
    bool primary = false;
    Rect bounds{};               ///< Desktop coordinates (logical units).
    Rect usableBounds{};         ///< Work area: bounds minus taskbar/dock/menu bar.
    DisplayMode currentMode{};   ///< Mode currently scanned out (may differ from desktop during exclusive fullscreen).
    DisplayMode desktopMode{};   ///< Mode of the desktop.
    float contentScale = 1.0f;   ///< OS UI scale (Windows 150% => 1.5). Use for UI sizing, not for the swapchain.
    Orientation orientation = Orientation::Unknown;
    Orientation naturalOrientation = Orientation::Unknown;
    HdrCapabilities hdr{};
};

} // namespace cyslyn

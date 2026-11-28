// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#include "Backend.h"

#include <cyslyn/core/Version.h>
#include <cyslyn/events/OsEvent.h>
#include <cyslyn/events/Scancode.h>
#include <cyslyn/window/Window.h>

#include <array>

namespace cyslyn {

Version linkedVersion() noexcept { return kVersion; }

namespace {

struct ScancodeEntry {
    std::uint16_t value;
    const char* name;
};

constexpr ScancodeEntry kScancodes[] = {
#define CYSLYN_SCANCODE_X(enumerator, value, label) {value, label},
#include <cyslyn/events/ScancodeList.inl>
#undef CYSLYN_SCANCODE_X
};

constexpr std::array<const char*, kScancodeCount> buildNameTable() {
    std::array<const char*, kScancodeCount> table{};
    for (const ScancodeEntry& e : kScancodes) table[e.value] = e.name;
    return table;
}

constexpr std::array<const char*, kScancodeCount> kNameTable = buildNameTable();

char lowerAscii(char c) noexcept { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

} // namespace

bool isKnownScancode(std::uint16_t value) noexcept { return value < kScancodeCount && kNameTable[value] != nullptr; }

std::string_view scancodeName(Scancode code) noexcept {
    const auto v = static_cast<std::uint16_t>(code);
    if (v >= kScancodeCount || kNameTable[v] == nullptr) return {};
    return kNameTable[v];
}

Scancode scancodeFromName(std::string_view name) noexcept {
    if (name.empty()) return Scancode::Unknown;
    for (const ScancodeEntry& e : kScancodes) {
        if (e.name[0] != '\0' && detail::equalsIgnoreCase(name, e.name)) return static_cast<Scancode>(e.value);
    }
    return Scancode::Unknown;
}

const char* osEventTypeName(OsEventType type) noexcept {
    switch (type) {
#define CYSLYN_CASE(x) case OsEventType::x: return #x;
        CYSLYN_CASE(None) CYSLYN_CASE(QuitRequested) CYSLYN_CASE(AppTerminating) CYSLYN_CASE(AppLowMemory)
        CYSLYN_CASE(AppWillEnterBackground) CYSLYN_CASE(AppDidEnterBackground) CYSLYN_CASE(AppWillEnterForeground)
        CYSLYN_CASE(AppDidEnterForeground) CYSLYN_CASE(LocaleChanged) CYSLYN_CASE(SystemThemeChanged)
        CYSLYN_CASE(KeymapChanged) CYSLYN_CASE(ClipboardUpdated)
        CYSLYN_CASE(MonitorAdded) CYSLYN_CASE(MonitorRemoved) CYSLYN_CASE(MonitorMoved)
        CYSLYN_CASE(MonitorOrientationChanged) CYSLYN_CASE(MonitorModeChanged) CYSLYN_CASE(MonitorContentScaleChanged)
        CYSLYN_CASE(MonitorHdrChanged)
        CYSLYN_CASE(WindowShown) CYSLYN_CASE(WindowHidden) CYSLYN_CASE(WindowExposed) CYSLYN_CASE(WindowMoved)
        CYSLYN_CASE(WindowResized) CYSLYN_CASE(WindowPixelSizeChanged) CYSLYN_CASE(WindowMinimized)
        CYSLYN_CASE(WindowMaximized) CYSLYN_CASE(WindowRestored) CYSLYN_CASE(WindowMouseEnter)
        CYSLYN_CASE(WindowMouseLeave) CYSLYN_CASE(WindowFocusGained) CYSLYN_CASE(WindowFocusLost)
        CYSLYN_CASE(WindowCloseRequested) CYSLYN_CASE(WindowDisplayScaleChanged) CYSLYN_CASE(WindowMonitorChanged)
        CYSLYN_CASE(WindowSafeAreaChanged) CYSLYN_CASE(WindowOccluded) CYSLYN_CASE(WindowEnterFullscreen)
        CYSLYN_CASE(WindowLeaveFullscreen) CYSLYN_CASE(WindowHdrStateChanged) CYSLYN_CASE(WindowDestroyed)
        CYSLYN_CASE(KeyDown) CYSLYN_CASE(KeyUp) CYSLYN_CASE(TextInput) CYSLYN_CASE(TextEditing)
        CYSLYN_CASE(KeyboardAdded) CYSLYN_CASE(KeyboardRemoved) CYSLYN_CASE(ScreenKeyboardShown) CYSLYN_CASE(ScreenKeyboardHidden)
        CYSLYN_CASE(MouseMotion) CYSLYN_CASE(MouseButtonDown) CYSLYN_CASE(MouseButtonUp) CYSLYN_CASE(MouseWheel)
        CYSLYN_CASE(MouseAdded) CYSLYN_CASE(MouseRemoved)
        CYSLYN_CASE(TouchDown) CYSLYN_CASE(TouchUp) CYSLYN_CASE(TouchMotion) CYSLYN_CASE(TouchCancelled)
        CYSLYN_CASE(PinchBegin) CYSLYN_CASE(PinchUpdate) CYSLYN_CASE(PinchEnd)
        CYSLYN_CASE(DropBegin) CYSLYN_CASE(DropFile) CYSLYN_CASE(DropText) CYSLYN_CASE(DropPosition)
        CYSLYN_CASE(DropComplete) CYSLYN_CASE(FileDialogResult) CYSLYN_CASE(FileDialogPath)
#undef CYSLYN_CASE
    }
    return "Unknown";
}

HitTestResult computeChromeHitTest(const CustomChromeDesc& desc, Extent2D size, Point2D p, bool resizable) noexcept {
    if (p.x < 0 || p.y < 0 || static_cast<std::uint32_t>(p.x) >= size.width || static_cast<std::uint32_t>(p.y) >= size.height) {
        return HitTestResult::Normal;
    }
    const std::uint32_t count = desc.clientRegionCount < CustomChromeDesc::kMaxClientRegions
                                    ? desc.clientRegionCount
                                    : CustomChromeDesc::kMaxClientRegions;
    for (std::uint32_t i = 0; i < count; ++i) {
        if (desc.clientRegions[i].contains(p)) return HitTestResult::Normal;
    }
    const auto x = static_cast<std::uint32_t>(p.x);
    const auto y = static_cast<std::uint32_t>(p.y);
    if (resizable && desc.resizeBorder > 0) {
        const std::uint32_t b = desc.resizeBorder;
        const bool left = x < b;
        const bool right = x + b >= size.width;
        const bool top = y < b;
        const bool bottom = y + b >= size.height;
        if (top && left) return HitTestResult::ResizeTopLeft;
        if (top && right) return HitTestResult::ResizeTopRight;
        if (bottom && left) return HitTestResult::ResizeBottomLeft;
        if (bottom && right) return HitTestResult::ResizeBottomRight;
        if (top) return HitTestResult::ResizeTop;
        if (bottom) return HitTestResult::ResizeBottom;
        if (left) return HitTestResult::ResizeLeft;
        if (right) return HitTestResult::ResizeRight;
    }
    if (y < desc.captionHeight) return HitTestResult::Draggable;
    return HitTestResult::Normal;
}

namespace detail {

bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (lowerAscii(a[i]) != lowerAscii(b[i])) return false;
    }
    return true;
}

} // namespace detail
} // namespace cyslyn

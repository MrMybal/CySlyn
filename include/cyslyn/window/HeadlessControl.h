// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cyslyn/core/Status.h>
#include <cyslyn/core/Types.h>
#include <cyslyn/display/Monitor.h>
#include <cyslyn/display/Power.h>
#include <cyslyn/events/OsEvent.h>
#include <cyslyn/events/Scancode.h>
#include <cyslyn/window/Window.h>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace cyslyn {

/// Keyboard layouts simulated by the Null backend for localized-name / keycode tests.
enum class KeyboardLayout : std::uint8_t {
    Qwerty = 0, ///< US
    Azerty,     ///< French (SDL3 "french_numbers": the number row reports digits)
    Qwertz,     ///< German
};

/// Simulation & injection interface of the Null / Headless backend (WindowSystem::headless()).
/// Every simulate*() call updates the backend state *and* queues the OS events a real platform would send,
/// so code paths (resize -> swapchain recreate, DPI change -> UI rescale...) can be tested without a screen.
/// The default headless desktop has one 1920x1080 @ 60 Hz SDR monitor, scale 1.0.
class HeadlessControl {
public:
    virtual ~HeadlessControl() = default;

    // Monitors -----------------------------------------------------------------------------------
    /// Adds a monitor (info.id is ignored and assigned). Queues MonitorAdded.
    virtual MonitorId addMonitor(const MonitorInfo& info, std::span<const DisplayMode> modes = {}) = 0;
    /// Queues MonitorRemoved; windows on it move to the primary monitor (WindowMonitorChanged...).
    virtual Status removeMonitor(MonitorId monitor) = 0;
    /// Replaces a monitor's description; queues Mode/ContentScale/Hdr/Moved/Orientation events for what changed,
    /// plus WindowDisplayScaleChanged / WindowHdrStateChanged for the windows it hosts.
    virtual Status updateMonitor(const MonitorInfo& info) = 0;
    virtual Status setDisplayModes(MonitorId monitor, std::span<const DisplayMode> modes) = 0;

    // Windows ------------------------------------------------------------------------------------
    virtual Status simulateResize(WindowId window, Extent2D logicalSize) = 0;
    virtual Status simulatePixelDensity(WindowId window, float pixelDensity) = 0;
    virtual Status simulateMove(WindowId window, Point2D position) = 0;
    virtual Status simulateMoveToMonitor(WindowId window, MonitorId monitor) = 0;
    virtual Status simulateFocus(WindowId window, bool focused) = 0;
    virtual Status simulateMinimize(WindowId window) = 0;
    virtual Status simulateRestore(WindowId window) = 0;
    virtual Status simulateCloseRequest(WindowId window) = 0;
    virtual Status simulateSafeArea(WindowId window, const Rect& safeArea) = 0;
    virtual Status simulateOcclusion(WindowId window, bool occluded) = 0;
    /// Evaluates the window's custom chrome / hit-test callback like the OS would on a mouse press.
    [[nodiscard]] virtual Result<HitTestResult> queryHitTest(WindowId window, Point2D logicalPoint) = 0;

    // Input --------------------------------------------------------------------------------------
    virtual void setKeyboardLayout(KeyboardLayout layout) = 0; ///< Queues KeymapChanged.
    [[nodiscard]] virtual KeyboardLayout keyboardLayout() const = 0;
    /// Queues KeyDown/KeyUp with the layout's keycode; KeyDown of a printable key also queues TextInput when
    /// text input is active on the window.
    virtual Status injectKey(WindowId window, Scancode code, bool down, KeyMod mods = KeyMod::None, bool repeat = false) = 0;
    virtual Status injectTextInput(WindowId window, std::string_view utf8) = 0;
    virtual Status injectTextEditing(WindowId window, std::string_view utf8, std::int32_t start, std::int32_t length) = 0;
    /// Absolute motion in normal modes; in LockedRelative mode the position stays put and only dx/dy move.
    virtual Status injectMouseMotion(WindowId window, float x, float y, float dx, float dy) = 0;
    virtual Status injectMouseButton(WindowId window, MouseButton button, bool down, std::uint8_t clicks = 1) = 0;
    virtual Status injectMouseWheel(WindowId window, float dx, float dy) = 0;
    virtual Status injectTouch(WindowId window, OsEventType type, std::uint64_t fingerId, float x, float y, float pressure = 1.0f) = 0;
    virtual Status injectDropFiles(WindowId window, std::span<const std::string> paths, float x = 0.0f, float y = 0.0f) = 0;
    virtual Status injectDropText(WindowId window, std::string_view utf8, float x = 0.0f, float y = 0.0f) = 0;
    /// Queues any raw event as-is (no state change). Text payloads cannot be injected this way.
    virtual Status injectEvent(const OsEvent& event) = 0;

    // App / system -------------------------------------------------------------------------------
    /// Lifecycle events (AppWillEnterBackground, AppDidEnterForeground, AppLowMemory, AppTerminating...).
    /// Invokes the ImmediateEventCallback synchronously, then queues the event, like SDL3 on Android.
    virtual Status simulateLifecycle(OsEventType type) = 0;
    virtual void simulateQuitRequest() = 0;
    virtual void setPowerInfo(const PowerInfo& info) = 0;
    virtual void setSystemTheme(SystemTheme theme) = 0; ///< Queues SystemThemeChanged.
    /// Next showFileDialog() completes with these paths (empty = cancelled) at the next pollEvents().
    virtual void queueFileDialogResponse(std::vector<std::string> paths, std::int32_t filterIndex = -1) = 0;
    /// Last file dialog request, for assertions (kind, title, filters count...).
    [[nodiscard]] virtual std::uint32_t fileDialogRequestCount() const = 0;

    // Introspection ------------------------------------------------------------------------------
    [[nodiscard]] virtual std::size_t pendingEventCount() const = 0;
    [[nodiscard]] virtual bool isCursorVisible() const = 0;
    [[nodiscard]] virtual bool isMouseGrabbed(WindowId window) const = 0;
    [[nodiscard]] virtual Point2D mousePosition(WindowId window) const = 0;
};

} // namespace cyslyn

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cyslyn/core/Status.h>
#include <cyslyn/core/Types.h>
#include <cyslyn/display/Monitor.h>
#include <cyslyn/display/Power.h>
#include <cyslyn/events/EventQueue.h>
#include <cyslyn/events/OsEvent.h>
#include <cyslyn/events/Scancode.h>
#include <cyslyn/window/Cursor.h>
#include <cyslyn/window/NativeHandle.h>
#include <cyslyn/window/Window.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cyslyn {

namespace detail {
class Backend;
struct WindowSystemAccess;
} // namespace detail

class HeadlessControl;

enum class BackendKind : std::uint8_t {
    Auto = 0, ///< Sdl3 when compiled in, else Null. Environment override: CYSLYN_BACKEND=null|sdl3.
    Sdl3,     ///< Private SDL3 backend (Win32, Wayland/X11, Cocoa, Android...).
    Null,     ///< Headless simulation backend (CI, unit tests, servers). Always available.
};

/// Called synchronously from inside the OS event pump (event watch), *before* the event is queued.
/// Used for events that cannot wait for the next pollEvents(): Android/iOS lifecycle (AppWillEnterBackground,
/// AppTerminating, AppLowMemory...) and WindowExposed during a Win32/macOS live resize, so the renderer can
/// draw while the OS modal loop owns the thread. May run on a non-main thread on some platforms.
/// Without it a window freezes on Windows while the user moves or resizes it: see examples/LiveResize.cpp. Debug builds
/// of CySlyn say so in the log the first time it happens (environment CYSLYN_DEV_WARNINGS=1 or 0 for any build).
using ImmediateEventCallback = void (*)(const OsEvent& event, void* user);

struct WindowSystemDesc {
    BackendKind backend = BackendKind::Auto;
    std::string appName = "CySlyn Application";
    std::string appId{};             ///< Reverse-DNS id (Wayland app_id, taskbar grouping). Optional.
    std::string videoDriver{};       ///< SDL3 driver hint: "" (auto), "windows", "x11", "wayland", "cocoa", "dummy", "offscreen".
    ImmediateEventCallback immediateCallback = nullptr; ///< Needed to keep drawing during a live move/resize.
    void* immediateUser = nullptr;
    bool keepScreenAwake = true;   ///< Inhibit screen saver / display sleep while the system is alive.
    bool quitOnLastWindowClose = true; ///< Emit QuitRequested when the last window gets a close request.
    bool relativeMouseSystemScale = false; ///< false = raw unaccelerated deltas in LockedRelative (gaming default).
};

/// Entry point of CySlyn: owns the backend, the windows, cursors and the OS event pump.
/// Threading: create, poll and call every method from the same thread (the "main" thread on macOS/iOS),
/// except wakeUp() which is thread-safe. Several WindowSystem instances may coexist with the Null backend;
/// the SDL3 backend allows one live instance per process (the OS event queue is global).
class WindowSystem {
public:
    [[nodiscard]] static Result<std::unique_ptr<WindowSystem>> create(const WindowSystemDesc& desc = {});
    [[nodiscard]] static bool isBackendAvailable(BackendKind kind) noexcept;

    ~WindowSystem();
    WindowSystem(const WindowSystem&) = delete;
    WindowSystem& operator=(const WindowSystem&) = delete;

    [[nodiscard]] BackendKind backend() const noexcept;
    [[nodiscard]] const char* backendName() const noexcept; ///< "null", "sdl3:windows", "sdl3:wayland", ...
    [[nodiscard]] NativePlatform platform() const noexcept;

    // --- Events ----------------------------------------------------------------------------------
    /// Appends every pending OS event to `queue` (does not clear it). Never blocks.
    Status pollEvents(EventQueue& queue);
    /// Blocks until at least one event arrives (the answer of a file dialog is one), wakeUp() is called or `timeoutMs`
    /// elapses (0 = poll).
    Status waitEvents(EventQueue& queue, std::uint32_t timeoutMs);
    /// Thread-safe: makes a concurrent waitEvents() return, or the next one if none is waiting.
    void wakeUp() noexcept;

    // --- Monitors --------------------------------------------------------------------------------
    [[nodiscard]] std::vector<MonitorInfo> monitors() const;
    [[nodiscard]] Result<MonitorInfo> monitorInfo(MonitorId monitor) const;
    [[nodiscard]] MonitorId primaryMonitor() const;
    /// Every fullscreen mode of a monitor, sorted by size then refresh rate (descending).
    [[nodiscard]] Result<std::vector<DisplayMode>> displayModes(MonitorId monitor) const;
    /// Closest supported exclusive mode. refreshRateMilliHz 0 = desktop refresh rate.
    [[nodiscard]] Result<DisplayMode> closestDisplayMode(MonitorId monitor, Extent2D size, std::uint32_t refreshRateMilliHz) const;

    // --- Windows ---------------------------------------------------------------------------------
    [[nodiscard]] Result<WindowId> createWindow(const WindowDesc& desc);
    Status destroyWindow(WindowId window);
    [[nodiscard]] std::vector<WindowId> windows() const;
    [[nodiscard]] Result<WindowState> windowState(WindowId window) const;
    [[nodiscard]] Result<NativeWindowHandle> nativeHandle(WindowId window) const;

    Status setWindowTitle(WindowId window, std::string_view utf8Title);
    Status setWindowPosition(WindowId window, Point2D position);
    Status setWindowSize(WindowId window, Extent2D logicalSize);
    Status setWindowSizeLimits(WindowId window, Extent2D minSize, Extent2D maxSize);
    Status setWindowMode(WindowId window, WindowMode mode, const DisplayMode* exclusiveMode = nullptr);
    Status setWindowBordered(WindowId window, bool bordered);
    Status setWindowResizable(WindowId window, bool resizable);
    Status setWindowAlwaysOnTop(WindowId window, bool onTop);
    Status setWindowOpacity(WindowId window, float opacity);
    /// RGBA8, top-down, non-premultiplied.
    Status setWindowIcon(WindowId window, const std::uint8_t* rgbaPixels, Extent2D size);
    Status showWindow(WindowId window);
    Status hideWindow(WindowId window);
    Status raiseWindow(WindowId window);
    Status minimizeWindow(WindowId window);
    Status maximizeWindow(WindowId window);
    Status restoreWindow(WindowId window);
    Status flashWindow(WindowId window, bool untilFocused);

    /// Enables data-driven custom chrome (borderless + caption/resize hit test). Replaces any callback.
    Status setCustomChrome(WindowId window, const CustomChromeDesc& chrome);
    /// Programmable hit test; nullptr disables custom chrome hit testing.
    Status setHitTestCallback(WindowId window, HitTestCallback callback, void* user);

    // --- Cursor / mouse --------------------------------------------------------------------------
    Status setCursorMode(WindowId window, CursorMode mode);
    [[nodiscard]] Result<CursorMode> cursorMode(WindowId window) const;
    /// Confines the cursor to `rect` (window logical coordinates) while in Confined mode. nullptr = whole window.
    Status setConfineRect(WindowId window, const Rect* rect);
    Status warpMouse(WindowId window, float x, float y);
    [[nodiscard]] Result<CursorId> createSystemCursor(SystemCursor cursor);
    [[nodiscard]] Result<CursorId> createCustomCursor(const CustomCursorDesc& desc);
    Status setCursor(CursorId cursor); ///< CursorId{} restores the default arrow.
    Status destroyCursor(CursorId cursor);

    // --- Keyboard / text -------------------------------------------------------------------------
    /// Key cap label under the *current* layout: Scancode::W -> "Z" on AZERTY, "W" on QWERTY.
    /// Non-printable keys fall back to their localized/English name ("Left Shift", "Escape").
    [[nodiscard]] Result<std::string> localizedKeyName(Scancode code) const;
    [[nodiscard]] Keycode keycodeFromScancode(Scancode code, KeyMod mods = KeyMod::None) const;
    [[nodiscard]] Scancode scancodeFromKeycode(Keycode key) const;
    Status startTextInput(WindowId window); ///< Enables TextInput/TextEditing (IME, on-screen keyboard).
    Status stopTextInput(WindowId window);
    /// Tells the IME where the caret is (logical rect, cursor offset in pixels from rect.x).
    Status setTextInputArea(WindowId window, const Rect& area, std::int32_t cursorOffset);
    [[nodiscard]] bool hasScreenKeyboardSupport() const;

    // --- Power / system --------------------------------------------------------------------------
    [[nodiscard]] PowerInfo powerInfo() const;
    Status setKeepScreenAwake(bool awake);
    [[nodiscard]] bool keepScreenAwake() const;
    [[nodiscard]] SystemTheme systemTheme() const;

    /// Simulation controls of the Null backend; nullptr for every other backend.
    [[nodiscard]] HeadlessControl* headless() noexcept;

private:
    explicit WindowSystem(std::unique_ptr<detail::Backend> backend) noexcept;
    friend struct detail::WindowSystemAccess;
    std::unique_ptr<detail::Backend> backend_;
};

} // namespace cyslyn

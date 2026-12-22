// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cyslyn/core/Status.h>
#include <cyslyn/core/Types.h>
#include <cyslyn/events/Scancode.h>

#include <cstdint>
#include <type_traits>

namespace cyslyn {

/// Raw OS event categories. CySlyn only *reports* what the OS says: no actions, bindings, combos,
/// deadzones or gamepads (that is CyPylor's job). Values are stable (ABI contract).
enum class OsEventType : std::uint16_t {
    None = 0,

    // Application -------------------------------------------------------------------------------
    QuitRequested = 1,          ///< Last window closed / Ctrl+C / OS shutdown request.
    AppTerminating,             ///< Android/iOS: the OS is killing the app (also via immediate callback).
    AppLowMemory,               ///< Android/iOS: free caches now.
    AppWillEnterBackground,     ///< Android onPause: stop rendering, release the swapchain.
    AppDidEnterBackground,
    AppWillEnterForeground,
    AppDidEnterForeground,      ///< Android onResume: surface may have been recreated.
    LocaleChanged,
    SystemThemeChanged,         ///< payload: theme
    KeymapChanged,              ///< Keyboard layout changed: refresh localized key names.
    ClipboardUpdated,

    // Monitors ----------------------------------------------------------------------------------
    MonitorAdded = 64,          ///< payload: monitor
    MonitorRemoved,
    MonitorMoved,
    MonitorOrientationChanged,
    MonitorModeChanged,         ///< Desktop or current mode changed (resolution / refresh rate).
    MonitorContentScaleChanged,
    MonitorHdrChanged,          ///< payload: hdr. HDR switched, or its SDR white / headroom changed. With SDL3, known
                                ///< through your windows: a monitor without any reports it once it gets a new one.

    // Windows (event.window is set, payload in event.windowData) -------------------------------------------------------------
    WindowShown = 128,
    WindowHidden,
    WindowExposed,              ///< Needs redraw. payload windowData.x == 1 during a live resize.
    WindowMoved,                ///< payload: window.x/y (desktop logical coords)
    WindowResized,              ///< payload: window.width/height, *logical* size
    WindowPixelSizeChanged,     ///< payload: window.width/height, *framebuffer pixels* (swapchain extent)
    WindowMinimized,
    WindowMaximized,
    WindowRestored,
    WindowMouseEnter,
    WindowMouseLeave,
    WindowFocusGained,
    WindowFocusLost,
    WindowCloseRequested,       ///< User clicked X / Alt+F4. The window is NOT destroyed by CySlyn.
    WindowDisplayScaleChanged,  ///< payload: window.scale (DPI change, e.g. dragged to a 150% monitor)
    WindowMonitorChanged,       ///< payload: window.monitor
    WindowSafeAreaChanged,      ///< payload: window.x/y/width/height (notch / system bars)
    WindowOccluded,
    WindowEnterFullscreen,
    WindowLeaveFullscreen,
    WindowHdrStateChanged,      ///< payload: hdr
    WindowDestroyed,

    // Keyboard / text ---------------------------------------------------------------------------
    KeyDown = 192,              ///< payload: key
    KeyUp,
    TextInput,                  ///< payload: text.text (committed UTF-8, possibly IME result)
    TextEditing,                ///< payload: text (IME composition string + cursor start/length)
    KeyboardAdded,              ///< payload: device
    KeyboardRemoved,
    ScreenKeyboardShown,        ///< Mobile on-screen keyboard appeared (safe area may follow).
    ScreenKeyboardHidden,

    // Mouse ---------------------------------------------------------------------------------------
    MouseMotion = 256,          ///< payload: motion (dx/dy are raw, unaccelerated in LockedRelative mode)
    MouseButtonDown,            ///< payload: button
    MouseButtonUp,
    MouseWheel,                 ///< payload: wheel
    MouseAdded,                 ///< payload: device
    MouseRemoved,

    // Touch ---------------------------------------------------------------------------------------
    TouchDown = 320,            ///< payload: touch (normalized 0..1 window coordinates)
    TouchUp,
    TouchMotion,
    TouchCancelled,
    PinchBegin,                 ///< payload: pinch (OS trackpad/touch pinch gesture, raw scale)
    PinchUpdate,
    PinchEnd,

    // Drag & drop ---------------------------------------------------------------------------------
    DropBegin = 384,
    DropFile,                   ///< payload: drop.text = UTF-8 path
    DropText,                   ///< payload: drop.text = UTF-8 text
    DropPosition,               ///< payload: drop.x/y while hovering
    DropComplete,

    // File dialogs ------------------------------------------------------------------------------
    FileDialogResult = 448,     ///< payload: dialog (status, count). Followed by `count` FileDialogPath events.
    FileDialogPath,             ///< payload: dialog.path, dialog.index
};

/// Reference to UTF-8 bytes stored in the EventQueue text arena (valid until EventQueue::clear()).
struct TextRef {
    std::uint32_t offset = 0;
    std::uint32_t size = 0;
};

enum class MouseButton : std::uint8_t {
    None = 0,
    Left = 1,   ///< values identical to SDL_BUTTON_*
    Middle = 2,
    Right = 3,
    X1 = 4,
    X2 = 5,
};

/// Bit for MouseMotionPayload::buttons: buttonMask(MouseButton::Left) == SDL_BUTTON_LMASK.
[[nodiscard]] constexpr std::uint32_t buttonMask(MouseButton b) noexcept {
    return b == MouseButton::None ? 0u : (1u << (static_cast<std::uint32_t>(b) - 1u));
}

/// Mouse id reported for mouse events synthesized from touch input (SDL_TOUCH_MOUSEID).
inline constexpr std::uint32_t kTouchMouseId = 0xFFFFFFFFu;

struct WindowPayload {
    std::int32_t x;
    std::int32_t y;
    std::uint32_t width;
    std::uint32_t height;
    float scale;
    MonitorId monitor;
};

struct MonitorPayload {
    MonitorId monitor;
};

struct KeyPayload {
    Scancode scancode;   ///< Physical key (USB HID). Use this for gameplay bindings (CyPylor).
    KeyMod mods;
    Keycode keycode;     ///< Layout-dependent key (for shortcuts like Ctrl+Z on any layout).
    std::uint32_t keyboardId;
    bool down;
    bool repeat;
};

struct TextPayload {
    TextRef text;
    std::int32_t start;  ///< TextEditing: cursor position in code points, -1 if unknown.
    std::int32_t length; ///< TextEditing: selection length in code points, -1 if unknown.
};

struct MouseMotionPayload {
    float x;             ///< Window logical coordinates.
    float y;
    float dx;            ///< Relative motion (raw counts scaled by OS only if the user asked for it).
    float dy;
    std::uint32_t buttons; ///< buttonMask() bits.
    std::uint32_t mouseId;
};

struct MouseButtonPayload {
    float x;
    float y;
    std::uint32_t mouseId;
    MouseButton button;
    std::uint8_t clicks; ///< 1 = single, 2 = double click...
    bool down;
};

struct MouseWheelPayload {
    float dx;            ///< Precise scroll (positive = right).
    float dy;            ///< Precise scroll (positive = away from the user / up).
    float x;             ///< Mouse position at scroll time.
    float y;
    std::int32_t ticksX; ///< Accumulated whole wheel notches.
    std::int32_t ticksY;
    std::uint32_t mouseId;
    bool flipped;        ///< OS "natural scrolling": values already flipped back to the convention above.
};

struct TouchPayload {
    std::uint64_t touchId;  ///< Touch device.
    std::uint64_t fingerId;
    float x;                ///< 0..1 across the window.
    float y;
    float dx;
    float dy;
    float pressure;         ///< 0..1
};

struct PinchPayload {
    float scale; ///< Cumulative scale since PinchBegin (1.0 = unchanged).
};

struct DropPayload {
    TextRef text;
    TextRef source;      ///< Source application when the OS reports it (may be empty).
    float x;
    float y;
};

struct DevicePayload {
    std::uint32_t deviceId;
};

struct FileDialogPayload {
    std::uint64_t requestId;
    TextRef path;          ///< FileDialogPath only.
    std::uint32_t index;   ///< FileDialogPath: 0..count-1.
    std::uint32_t count;   ///< FileDialogResult: number of selected paths (0 when cancelled).
    std::int32_t filterIndex; ///< Selected filter, -1 if unknown.
    StatusCode status;     ///< Ok, Cancelled or PlatformError.
};

struct HdrPayload {
    bool enabled;
    float sdrWhiteLevel; ///< See HdrCapabilities.
    float hdrHeadroom;
    MonitorId monitor;   ///< Monitor whose HDR state changed (MonitorHdrChanged) or hosting the window.
};

struct ThemePayload {
    SystemTheme theme;
};

enum class OsEventFlags : std::uint16_t {
    None = 0,
    TextTruncated = 1u << 0, ///< A text of this event was cut to fit the EventQueue arena: never use it as a path.
};

[[nodiscard]] constexpr OsEventFlags operator|(OsEventFlags a, OsEventFlags b) noexcept {
    return static_cast<OsEventFlags>(static_cast<std::uint16_t>(static_cast<unsigned>(a) | static_cast<unsigned>(b)));
}
[[nodiscard]] constexpr bool hasFlag(OsEventFlags value, OsEventFlags flag) noexcept {
    return (static_cast<unsigned>(value) & static_cast<unsigned>(flag)) != 0;
}

/// Fixed-size (64 bytes), trivially copyable raw OS event. Variable-length data lives in the EventQueue arena.
struct OsEvent {
    OsEventType type = OsEventType::None;
    OsEventFlags flags = OsEventFlags::None;
    WindowId window{};            ///< Target window, 0 for app/monitor events.
    std::uint64_t timestampNs = 0; ///< Monotonic OS timestamp (SDL_GetTicksNS clock).
    union {
        WindowPayload windowData;
        MonitorPayload monitor;
        KeyPayload key;
        TextPayload text;
        MouseMotionPayload motion;
        MouseButtonPayload button;
        MouseWheelPayload wheel;
        TouchPayload touch;
        PinchPayload pinch;
        DropPayload drop;
        DevicePayload device;
        FileDialogPayload dialog;
        HdrPayload hdr;
        ThemePayload theme;
        unsigned char raw[48];
    };

    OsEvent() noexcept : raw{} {}
};

static_assert(sizeof(OsEvent) == 64, "OsEvent must stay 64 bytes (one cache line)");
static_assert(std::is_trivially_copyable_v<OsEvent>, "OsEvent must be trivially copyable");
static_assert(alignof(OsEvent) <= 8, "OsEvent alignment must not exceed 8");

[[nodiscard]] const char* osEventTypeName(OsEventType type) noexcept;

[[nodiscard]] constexpr bool isWindowEvent(OsEventType t) noexcept {
    return static_cast<std::uint16_t>(t) >= 128 && static_cast<std::uint16_t>(t) < 192;
}
[[nodiscard]] constexpr bool isKeyboardEvent(OsEventType t) noexcept {
    return static_cast<std::uint16_t>(t) >= 192 && static_cast<std::uint16_t>(t) < 256;
}
[[nodiscard]] constexpr bool isMouseEvent(OsEventType t) noexcept {
    return static_cast<std::uint16_t>(t) >= 256 && static_cast<std::uint16_t>(t) < 320;
}
[[nodiscard]] constexpr bool isTouchEvent(OsEventType t) noexcept {
    return static_cast<std::uint16_t>(t) >= 320 && static_cast<std::uint16_t>(t) < 384;
}

} // namespace cyslyn

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// Null / Headless backend: a deterministic in-memory desktop used by CI, unit tests and dedicated servers.
// It mirrors the event sequences SDL3 produces on real platforms so consumer code paths can be exercised.
#include "../../core/Backend.h"
#include "../../core/Trace.h"
#include "../../core/Utf8.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>

namespace cyslyn::detail {
namespace {

Status unknownWindow() noexcept { return Status(StatusCode::NotFound, "Unknown WindowId"); }
Status unknownMonitor() noexcept { return Status(StatusCode::NotFound, "Unknown MonitorId"); }

std::uint32_t scaled(std::uint32_t v, float s) noexcept {
    return static_cast<std::uint32_t>(std::lround(static_cast<double>(v) * static_cast<double>(s)));
}

DisplayMode makeMode(std::uint32_t w, std::uint32_t h, std::uint32_t milliHz, float density = 1.0f) {
    DisplayMode m;
    m.size = {w, h};
    m.refreshRateMilliHz = milliHz;
    m.pixelDensity = density;
    m.format = PixelFormat::Xrgb8888;
    m.refreshRateNumerator = milliHz;
    m.refreshRateDenominator = 1000;
    return m;
}

void sortModes(std::vector<DisplayMode>& modes) {
    std::sort(modes.begin(), modes.end(), [](const DisplayMode& a, const DisplayMode& b) {
        const std::uint64_t areaA = std::uint64_t(a.size.width) * a.size.height;
        const std::uint64_t areaB = std::uint64_t(b.size.width) * b.size.height;
        if (a.size.width != b.size.width) return a.size.width > b.size.width;
        if (areaA != areaB) return areaA > areaB;
        return a.refreshRateMilliHz > b.refreshRateMilliHz;
    });
}

struct NullMonitor {
    MonitorInfo info;
    std::vector<DisplayMode> modes;
};

struct NullWindow {
    WindowState state;
    WindowId parent{};
    std::string title;
    WindowFlags flags = WindowFlags::None;
    Extent2D windowedSize{};
    Point2D windowedPosition{};
    Extent2D minSize{};
    Extent2D maxSize{};
    CursorMode cursorMode = CursorMode::Normal;
    bool hasConfineRect = false;
    Rect confineRect{};
    bool chromeEnabled = false;
    CustomChromeDesc chrome{};
    HitTestCallback hitTest = nullptr;
    void* hitTestUser = nullptr;
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    std::uint32_t buttons = 0;
    float opacity = 1.0f;
    bool alwaysOnTop = false;
    DisplayMode exclusiveMode{};
    Rect textInputArea{};
};

struct PendingEvent {
    OsEvent event;
    std::string text;
    EventQueue::TextSlot slot = EventQueue::TextSlot::Text;
    bool hasText = false;
};

struct PendingDialog {
    std::uint64_t id = 0;
};

struct DialogResponse {
    std::vector<std::string> paths;
    std::int32_t filterIndex = -1;
};

class NullBackend final : public Backend, public HeadlessControl {
public:
    explicit NullBackend(const WindowSystemDesc& desc)
        : immediate_(desc.immediateCallback), immediateUser_(desc.immediateUser), keepAwake_(desc.keepScreenAwake),
          quitOnLastClose_(desc.quitOnLastWindowClose) {
        MonitorInfo primary;
        primary.name = "CySlyn Headless Display";
        primary.primary = true;
        primary.bounds = {0, 0, 1920, 1080};
        primary.usableBounds = {0, 0, 1920, 1040};
        primary.desktopMode = makeMode(1920, 1080, 60000);
        primary.currentMode = primary.desktopMode;
        primary.orientation = Orientation::Landscape;
        primary.naturalOrientation = Orientation::Landscape;
        const DisplayMode modes[] = {makeMode(1920, 1080, 144000), makeMode(1920, 1080, 60000),
                                     makeMode(1600, 900, 60000), makeMode(1280, 720, 60000)};
        addMonitorInternal(primary, modes, /*emit=*/false);
    }

    // --- Backend identity ------------------------------------------------------------------------
    BackendKind kind() const noexcept override { return BackendKind::Null; }
    const char* name() const noexcept override { return "null"; }
    NativePlatform platform() const noexcept override { return NativePlatform::Headless; }
    HeadlessControl* headless() noexcept override { return this; }

    // --- Events ----------------------------------------------------------------------------------
    Status pollEvents(EventQueue& queue) override {
        CYSLYN_TRACE_SCOPE("CySlyn.Null.pollEvents");
        flushDialogs();
        while (!pending_.empty() && hasRoomFor(queue, pending_.front().text.size())) {
            PendingEvent& p = pending_.front();
            if (p.hasText) {
                queue.pushWithText(p.event, p.text, p.slot);
            } else {
                queue.push(p.event);
            }
            pending_.pop_front();
        }
        return Status::ok();
    }

    Status waitEvents(EventQueue& queue, std::uint32_t timeoutMs) override {
        CYSLYN_TRACE_SCOPE("CySlyn.Null.waitEvents");
        flushDialogs();
        if (pending_.empty() && timeoutMs > 0) {
            std::unique_lock lock(wakeMutex_);
            wakeCv_.wait_for(lock, std::chrono::milliseconds(timeoutMs), [this] { return wakeRequested_.load(); });
            wakeRequested_ = false;
        }
        return pollEvents(queue);
    }

    void wakeUp() noexcept override {
        {
            std::lock_guard lock(wakeMutex_);
            wakeRequested_ = true;
        }
        wakeCv_.notify_all();
    }

    // --- Monitors --------------------------------------------------------------------------------
    std::vector<MonitorInfo> monitors() const override {
        std::vector<MonitorInfo> out;
        out.reserve(monitors_.size());
        for (const auto& [id, m] : monitors_) out.push_back(m.info);
        return out;
    }

    Result<MonitorInfo> monitorInfo(MonitorId monitor) const override {
        const NullMonitor* m = findMonitor(monitor);
        if (!m) return unknownMonitor();
        return m->info;
    }

    MonitorId primaryMonitor() const override {
        for (const auto& [id, m] : monitors_) {
            if (m.info.primary) return m.info.id;
        }
        return monitors_.empty() ? MonitorId{} : monitors_.begin()->second.info.id;
    }

    Result<std::vector<DisplayMode>> displayModes(MonitorId monitor) const override {
        const NullMonitor* m = findMonitor(monitor);
        if (!m) return unknownMonitor();
        return m->modes;
    }

    Result<DisplayMode> closestDisplayMode(MonitorId monitor, Extent2D size, std::uint32_t milliHz) const override {
        const NullMonitor* m = findMonitor(monitor.isValid() ? monitor : primaryMonitor());
        if (!m) return unknownMonitor();
        if (m->modes.empty()) return Status(StatusCode::NotFound, "Monitor has no display modes");
        const std::uint32_t wantedHz = milliHz ? milliHz : m->info.desktopMode.refreshRateMilliHz;
        const Extent2D wanted = size.isEmpty() ? m->info.desktopMode.size : size;
        const DisplayMode* best = nullptr;
        std::uint64_t bestScore = ~0ull;
        for (const DisplayMode& mode : m->modes) {
            const std::uint64_t dw = mode.size.width > wanted.width ? mode.size.width - wanted.width : wanted.width - mode.size.width;
            const std::uint64_t dh = mode.size.height > wanted.height ? mode.size.height - wanted.height : wanted.height - mode.size.height;
            const std::uint64_t dr = mode.refreshRateMilliHz > wantedHz ? mode.refreshRateMilliHz - wantedHz : wantedHz - mode.refreshRateMilliHz;
            const std::uint64_t score = (dw + dh) * 1000000ull + dr;
            if (score < bestScore) {
                bestScore = score;
                best = &mode;
            }
        }
        return *best;
    }

    // --- Windows ---------------------------------------------------------------------------------
    Result<WindowId> createWindow(const WindowDesc& desc) override {
        CYSLYN_TRACE_SCOPE("CySlyn.Null.createWindow");
        if (desc.mode == WindowMode::Windowed && desc.size.isEmpty()) {
            return Status(StatusCode::InvalidArgument, "Window size must be non-zero");
        }
        if (desc.surfaceApi == SurfaceApi::Vulkan) {
            return Status(StatusCode::NotSupported, "The Null backend cannot create Vulkan-presentable windows");
        }
        if (desc.parent.isValid() && !findWindow(desc.parent)) return Status(StatusCode::NotFound, "Unknown parent window");
        const MonitorId monitorId = desc.monitor.isValid() ? desc.monitor : primaryMonitor();
        const NullMonitor* monitor = findMonitor(monitorId);
        if (!monitor) return unknownMonitor();

        NullWindow w;
        w.state.id = WindowId{nextWindowId_++};
        w.parent = desc.parent;
        w.title = desc.title;
        w.flags = desc.flags;
        w.minSize = desc.minSize;
        w.maxSize = desc.maxSize;
        w.windowedSize = clampSize(desc.size.isEmpty() ? Extent2D{1280, 720} : desc.size, desc.minSize, desc.maxSize);
        const Rect& b = monitor->info.bounds;
        w.windowedPosition = desc.centered
                                 ? Point2D{b.x + static_cast<std::int32_t>((b.width - std::min(b.width, w.windowedSize.width)) / 2),
                                           b.y + static_cast<std::int32_t>((b.height - std::min(b.height, w.windowedSize.height)) / 2)}
                                 : desc.position;
        w.state.monitor = monitorId;
        w.state.position = w.windowedPosition;
        w.state.logicalSize = w.windowedSize;
        w.state.pixelDensity = densityFor(w.flags, *monitor);
        w.state.framebufferSize = {scaled(w.windowedSize.width, w.state.pixelDensity), scaled(w.windowedSize.height, w.state.pixelDensity)};
        w.state.displayScale = monitor->info.contentScale;
        w.state.safeArea = {0, 0, w.windowedSize.width, w.windowedSize.height};
        w.state.visible = !hasFlag(desc.flags, WindowFlags::Hidden);
        w.state.borderless = hasFlag(desc.flags, WindowFlags::Borderless) || hasFlag(desc.flags, WindowFlags::CustomChrome);
        w.state.resizable = hasFlag(desc.flags, WindowFlags::Resizable);
        w.state.customChrome = hasFlag(desc.flags, WindowFlags::CustomChrome);
        w.chromeEnabled = w.state.customChrome;
        w.chrome = desc.chrome;
        w.alwaysOnTop = hasFlag(desc.flags, WindowFlags::AlwaysOnTop);
        applyHdr(w, *monitor);
        const WindowId id = w.state.id;
        windows_.emplace(id.value, std::move(w));
        NullWindow& win = windows_.at(id.value);

        if (desc.mode != WindowMode::Windowed) {
            const Status s = applyMode(win, desc.mode, desc.mode == WindowMode::ExclusiveFullscreen ? &desc.fullscreenMode : nullptr,
                                       /*emit=*/false);
            if (!s) {
                windows_.erase(id.value);
                return s;
            }
        }
        if (hasFlag(desc.flags, WindowFlags::Maximized) && desc.mode == WindowMode::Windowed) {
            maximizeInternal(win, /*emit=*/false);
        }
        if (win.state.visible) {
            queueWindow(OsEventType::WindowShown, id);
            queueWindow(OsEventType::WindowExposed, id);
            if (!hasFlag(desc.flags, WindowFlags::NotFocusable)) focusInternal(id);
        }
        if (win.state.mode != WindowMode::Windowed) queueWindow(OsEventType::WindowEnterFullscreen, id);
        return id;
    }

    Status destroyWindow(WindowId window) override {
        CYSLYN_TRACE_SCOPE("CySlyn.Null.destroyWindow");
        const NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        for (;;) { // the windows it owns first, the latest one first, as with SDL3
            const auto child = std::find_if(windows_.rbegin(), windows_.rend(), [&](const auto& c) { return c.second.parent == window; });
            if (child == windows_.rend()) break;
            const WindowId id = child->second.state.id;
            if (const Status s = destroyWindow(id); !s) return s;
        }
        if (w->state.mode == WindowMode::ExclusiveFullscreen) restoreDesktopMode(w->state.monitor);
        if (focused_ == window) focused_ = {};
        windows_.erase(window.value);
        queueWindow(OsEventType::WindowDestroyed, window);
        return Status::ok();
    }

    std::vector<WindowId> windows() const override {
        std::vector<WindowId> out;
        out.reserve(windows_.size());
        for (const auto& [id, w] : windows_) out.push_back(w.state.id);
        return out;
    }

    Result<WindowState> windowState(WindowId window) const override {
        const NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        WindowState s = w->state;
        s.focused = focused_ == window;
        return s;
    }

    Result<NativeWindowHandle> nativeHandle(WindowId window) const override {
        if (!findWindow(window)) return unknownWindow();
        NativeWindowHandle h;
        h.platform = NativePlatform::Headless;
        return h;
    }

    Status setWindowTitle(WindowId window, std::string_view title) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->title = std::string(title);
        return Status::ok();
    }

    Status setWindowPosition(WindowId window, Point2D position) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->windowedPosition = position;
        if (w->state.mode == WindowMode::Windowed && !w->state.maximized) moveInternal(*w, position);
        return Status::ok();
    }

    Status setWindowSize(WindowId window, Extent2D size) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->windowedSize = clampSize(size, w->minSize, w->maxSize);
        if (w->state.mode == WindowMode::Windowed && !w->state.maximized) resizeInternal(*w, w->windowedSize);
        return Status::ok();
    }

    Status setWindowSizeLimits(WindowId window, Extent2D minSize, Extent2D maxSize) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (!maxSize.isEmpty() && !minSize.isEmpty() && (minSize.width > maxSize.width || minSize.height > maxSize.height)) {
            return Status(StatusCode::InvalidArgument, "Minimum size larger than maximum size");
        }
        w->minSize = minSize;
        w->maxSize = maxSize;
        return setWindowSize(window, w->windowedSize);
    }

    Status setWindowMode(WindowId window, WindowMode mode, const DisplayMode* exclusiveMode) override {
        CYSLYN_TRACE_SCOPE("CySlyn.Null.setWindowMode");
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        return applyMode(*w, mode, exclusiveMode, /*emit=*/true);
    }

    Status setWindowBordered(WindowId window, bool bordered) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->state.borderless = !bordered;
        return Status::ok();
    }

    Status setWindowResizable(WindowId window, bool resizable) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->state.resizable = resizable;
        return Status::ok();
    }

    Status setWindowAlwaysOnTop(WindowId window, bool onTop) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->alwaysOnTop = onTop;
        return Status::ok();
    }

    Status setWindowOpacity(WindowId window, float opacity) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->opacity = opacity;
        return Status::ok();
    }

    Status setWindowIcon(WindowId window, const std::uint8_t*, Extent2D) override {
        return findWindow(window) ? Status::ok() : unknownWindow();
    }

    Status showWindow(WindowId window) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (!w->state.visible) {
            w->state.visible = true;
            queueWindow(OsEventType::WindowShown, window);
            queueWindow(OsEventType::WindowExposed, window);
            if (!hasFlag(w->flags, WindowFlags::NotFocusable)) focusInternal(window);
        }
        return Status::ok();
    }

    Status hideWindow(WindowId window) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (w->state.visible) {
            w->state.visible = false;
            if (focused_ == window) unfocusInternal();
            queueWindow(OsEventType::WindowHidden, window);
        }
        return Status::ok();
    }

    Status raiseWindow(WindowId window) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (w->state.visible) focusInternal(window);
        return Status::ok();
    }

    Status minimizeWindow(WindowId window) override { return simulateMinimize(window); }
    Status restoreWindow(WindowId window) override { return simulateRestore(window); }

    Status maximizeWindow(WindowId window) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (w->state.mode != WindowMode::Windowed) return Status(StatusCode::InvalidState, "Cannot maximize a fullscreen window");
        if (!w->state.resizable) return Status(StatusCode::InvalidState, "Window is not resizable");
        maximizeInternal(*w, /*emit=*/true);
        return Status::ok();
    }

    Status flashWindow(WindowId window, bool) override { return findWindow(window) ? Status::ok() : unknownWindow(); }

    Status setCustomChrome(WindowId window, const CustomChromeDesc& chrome) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->chrome = chrome;
        w->chromeEnabled = true;
        w->hitTest = nullptr;
        w->hitTestUser = nullptr;
        w->state.customChrome = true;
        w->state.borderless = true;
        return Status::ok();
    }

    Status setHitTestCallback(WindowId window, HitTestCallback callback, void* user) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->hitTest = callback;
        w->hitTestUser = user;
        w->chromeEnabled = callback != nullptr;
        w->state.customChrome = callback != nullptr;
        return Status::ok();
    }

    // --- Cursor ----------------------------------------------------------------------------------
    Status setCursorMode(WindowId window, CursorMode mode) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->cursorMode = mode;
        return Status::ok();
    }

    Result<CursorMode> cursorMode(WindowId window) const override {
        const NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        return w->cursorMode;
    }

    Status setConfineRect(WindowId window, const Rect* rect) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->hasConfineRect = rect != nullptr;
        if (rect) w->confineRect = *rect;
        return Status::ok();
    }

    Status warpMouse(WindowId window, float x, float y) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (w->cursorMode == CursorMode::LockedRelative) return Status::ok();
        const float oldX = w->mouseX;
        const float oldY = w->mouseY;
        setMouse(*w, x, y);
        queueMotion(*w, w->mouseX - oldX, w->mouseY - oldY);
        return Status::ok();
    }

    Result<CursorId> createSystemCursor(SystemCursor) override {
        const CursorId id{nextCursorId_++};
        cursors_.push_back(id.value);
        return id;
    }

    Result<CursorId> createCustomCursor(const CustomCursorDesc&) override {
        const CursorId id{nextCursorId_++};
        cursors_.push_back(id.value);
        return id;
    }

    Status setCursor(CursorId cursor) override {
        if (cursor.isValid() && std::find(cursors_.begin(), cursors_.end(), cursor.value) == cursors_.end()) {
            return Status(StatusCode::NotFound, "Unknown CursorId");
        }
        activeCursor_ = cursor;
        return Status::ok();
    }

    Status destroyCursor(CursorId cursor) override {
        auto it = std::find(cursors_.begin(), cursors_.end(), cursor.value);
        if (it == cursors_.end()) return Status(StatusCode::NotFound, "Unknown CursorId");
        cursors_.erase(it);
        if (activeCursor_ == cursor) activeCursor_ = {};
        return Status::ok();
    }

    // --- Keyboard --------------------------------------------------------------------------------
    Result<std::string> localizedKeyName(Scancode code) const override {
        const Keycode key = keycodeFromScancode(code, KeyMod::None);
        if (key == 0 && code != Scancode::Unknown) return std::string(scancodeName(code));
        return keyName(key, code);
    }

    Keycode keycodeFromScancode(Scancode code, KeyMod mods) const override {
        Keycode key = layoutKeycode(layout_, code);
        if (key >= 'a' && key <= 'z') {
            const bool upper = hasAny(mods, KeyMod::Shift) != hasAny(mods, KeyMod::CapsLock);
            if (upper) key -= 32;
        }
        return key;
    }

    Scancode scancodeFromKeycode(Keycode key) const override {
        if (key & kKeycodeScancodeMask) return static_cast<Scancode>(key & ~kKeycodeScancodeMask);
        if (key >= 'A' && key <= 'Z') key += 32;
        for (std::uint16_t v = 0; v < kScancodeCount; ++v) {
            if (isKnownScancode(v) && layoutKeycode(layout_, static_cast<Scancode>(v)) == key) return static_cast<Scancode>(v);
        }
        return Scancode::Unknown;
    }

    Status startTextInput(WindowId window) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->state.textInputActive = true;
        return Status::ok();
    }

    Status stopTextInput(WindowId window) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->state.textInputActive = false;
        return Status::ok();
    }

    Status setTextInputArea(WindowId window, const Rect& area, std::int32_t) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->textInputArea = area;
        return Status::ok();
    }

    bool hasScreenKeyboardSupport() const override { return false; }

    // --- Power / system --------------------------------------------------------------------------
    PowerInfo powerInfo() const override { return power_; }
    Status setKeepScreenAwake(bool awake) override {
        keepAwake_ = awake;
        return Status::ok();
    }
    bool keepScreenAwake() const override { return keepAwake_; }
    SystemTheme systemTheme() const override { return theme_; }

    // --- OS services -----------------------------------------------------------------------------
    Status setClipboardText(std::string_view text) override {
        clipboard_ = std::string(text);
        queueSimple(OsEventType::ClipboardUpdated);
        return Status::ok();
    }
    Result<std::string> clipboardText() override { return clipboard_; }
    bool hasClipboardText() override { return !clipboard_.empty(); }
    Status setPrimarySelectionText(std::string_view text) override {
        primarySelection_ = std::string(text);
        return Status::ok();
    }
    Result<std::string> primarySelectionText() override { return primarySelection_; }

    Result<std::uint64_t> showFileDialog(const FileDialogDesc& desc) override {
        if (desc.parent.isValid() && !findWindow(desc.parent)) return Status(StatusCode::NotFound, "Unknown parent window");
        const std::uint64_t id = nextDialogId_++;
        ++dialogRequests_;
        pendingDialogs_.push_back({id});
        return id;
    }

    // ============================================================================================
    // HeadlessControl
    // ============================================================================================
    MonitorId addMonitor(const MonitorInfo& info, std::span<const DisplayMode> modes) override {
        return addMonitorInternal(info, modes, /*emit=*/true);
    }

    Status removeMonitor(MonitorId monitor) override {
        auto it = monitors_.find(monitor.value);
        if (it == monitors_.end()) return unknownMonitor();
        if (monitors_.size() == 1) return Status(StatusCode::InvalidState, "Cannot remove the last monitor");
        const bool wasPrimary = it->second.info.primary;
        monitors_.erase(it);
        if (wasPrimary) monitors_.begin()->second.info.primary = true;
        queueMonitor(OsEventType::MonitorRemoved, monitor);
        const MonitorId fallback = primaryMonitor();
        for (auto& [id, w] : windows_) {
            if (w.state.monitor == monitor) moveToMonitorInternal(w, fallback);
        }
        return Status::ok();
    }

    Status updateMonitor(const MonitorInfo& info) override {
        NullMonitor* m = findMonitor(info.id);
        if (!m) return unknownMonitor();
        const MonitorInfo old = m->info;
        m->info = info;
        if (info.primary) {
            for (auto& [id, other] : monitors_) other.info.primary = other.info.id == info.id;
        }
        if (!(old.bounds == info.bounds)) queueMonitor(OsEventType::MonitorMoved, info.id);
        if (old.orientation != info.orientation) queueMonitor(OsEventType::MonitorOrientationChanged, info.id);
        if (!(old.currentMode == info.currentMode) || !(old.desktopMode == info.desktopMode)) {
            queueMonitor(OsEventType::MonitorModeChanged, info.id);
        }
        if (old.contentScale != info.contentScale) queueMonitor(OsEventType::MonitorContentScaleChanged, info.id);
        if (!(old.hdr == info.hdr)) {
            OsEvent e = makeEvent(OsEventType::MonitorHdrChanged);
            e.hdr = {info.hdr.hdrEnabled, info.hdr.sdrWhiteLevel, info.hdr.hdrHeadroom, info.id};
            queue(e);
        }
        for (auto& [id, w] : windows_) {
            if (w.state.monitor != info.id) continue;
            if (old.contentScale != info.contentScale) {
                w.state.displayScale = info.contentScale;
                OsEvent e = makeWindowEvent(OsEventType::WindowDisplayScaleChanged, w.state.id);
                e.windowData.scale = info.contentScale;
                queue(e);
            }
            if (densityFor(w.flags, old) != densityFor(w.flags, *m)) {
                setDensity(w, densityFor(w.flags, *m));
            }
            if (!(old.hdr == info.hdr)) {
                applyHdr(w, *m);
                queueHdr(w);
            }
        }
        return Status::ok();
    }

    Status setDisplayModes(MonitorId monitor, std::span<const DisplayMode> modes) override {
        NullMonitor* m = findMonitor(monitor);
        if (!m) return unknownMonitor();
        m->modes.assign(modes.begin(), modes.end());
        sortModes(m->modes);
        return Status::ok();
    }

    Status simulateResize(WindowId window, Extent2D logicalSize) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (logicalSize.isEmpty()) return Status(StatusCode::InvalidArgument, "Window size must be non-zero");
        if (w->state.mode == WindowMode::Windowed && !w->state.maximized) w->windowedSize = logicalSize;
        resizeInternal(*w, logicalSize);
        return Status::ok();
    }

    Status simulatePixelDensity(WindowId window, float pixelDensity) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (!(pixelDensity > 0.0f)) return Status(StatusCode::InvalidArgument, "Pixel density must be > 0");
        setDensity(*w, pixelDensity);
        return Status::ok();
    }

    Status simulateMove(WindowId window, Point2D position) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (w->state.mode == WindowMode::Windowed) w->windowedPosition = position;
        moveInternal(*w, position);
        // Moving across a monitor boundary changes the hosting monitor like a real desktop.
        for (const auto& [id, m] : monitors_) {
            const Point2D center{position.x + static_cast<std::int32_t>(w->state.logicalSize.width / 2),
                                 position.y + static_cast<std::int32_t>(w->state.logicalSize.height / 2)};
            if (m.info.bounds.contains(center) && m.info.id != w->state.monitor) {
                changeMonitor(*w, m.info.id);
                break;
            }
        }
        return Status::ok();
    }

    Status simulateMoveToMonitor(WindowId window, MonitorId monitor) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (!findMonitor(monitor)) return unknownMonitor();
        moveToMonitorInternal(*w, monitor);
        return Status::ok();
    }

    Status simulateFocus(WindowId window, bool focused) override {
        if (!findWindow(window)) return unknownWindow();
        if (focused) {
            focusInternal(window);
        } else if (focused_ == window) {
            unfocusInternal();
        }
        return Status::ok();
    }

    Status simulateMinimize(WindowId window) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (w->state.minimized) return Status::ok();
        w->state.minimized = true;
        if (focused_ == window) unfocusInternal();
        queueWindow(OsEventType::WindowMinimized, window);
        queueWindow(OsEventType::WindowOccluded, window);
        return Status::ok();
    }

    Status simulateRestore(WindowId window) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (!w->state.minimized && !w->state.maximized) return Status::ok();
        const bool wasMaximized = w->state.maximized && !w->state.minimized;
        w->state.minimized = false;
        queueWindow(OsEventType::WindowRestored, window);
        if (wasMaximized) {
            w->state.maximized = false;
            moveInternal(*w, w->windowedPosition);
            resizeInternal(*w, w->windowedSize);
        }
        queueWindow(OsEventType::WindowExposed, window);
        return Status::ok();
    }

    Status simulateCloseRequest(WindowId window) override {
        if (!findWindow(window)) return unknownWindow();
        queueWindow(OsEventType::WindowCloseRequested, window);
        if (quitOnLastClose_) {
            std::size_t visible = 0;
            for (const auto& [id, w] : windows_) visible += w.state.visible ? 1u : 0u;
            if (visible <= 1) queueSimple(OsEventType::QuitRequested);
        }
        return Status::ok();
    }

    Status simulateSafeArea(WindowId window, const Rect& safeArea) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        w->state.safeArea = safeArea;
        OsEvent e = makeWindowEvent(OsEventType::WindowSafeAreaChanged, window);
        e.windowData.x = safeArea.x;
        e.windowData.y = safeArea.y;
        e.windowData.width = safeArea.width;
        e.windowData.height = safeArea.height;
        queue(e);
        return Status::ok();
    }

    Status simulateOcclusion(WindowId window, bool occluded) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (w->state.occluded == occluded) return Status::ok();
        w->state.occluded = occluded;
        queueWindow(occluded ? OsEventType::WindowOccluded : OsEventType::WindowExposed, window);
        return Status::ok();
    }

    Result<HitTestResult> queryHitTest(WindowId window, Point2D point) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (!w->chromeEnabled) return HitTestResult::Normal;
        if (w->hitTest) return w->hitTest(window, point, w->hitTestUser);
        return computeChromeHitTest(w->chrome, w->state.logicalSize, point, w->state.resizable && !w->state.maximized);
    }

    void setKeyboardLayout(KeyboardLayout layout) override {
        if (layout_ == layout) return;
        layout_ = layout;
        queueSimple(OsEventType::KeymapChanged);
    }
    KeyboardLayout keyboardLayout() const override { return layout_; }

    Status injectKey(WindowId window, Scancode code, bool down, KeyMod mods, bool repeat) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        OsEvent e = makeWindowEvent(down ? OsEventType::KeyDown : OsEventType::KeyUp, window);
        e.key.scancode = code;
        e.key.mods = mods;
        e.key.keycode = keycodeFromScancode(code, mods);
        e.key.keyboardId = 1;
        e.key.down = down;
        e.key.repeat = repeat;
        queue(e);
        const Keycode key = e.key.keycode;
        const bool printable = key >= 0x20 && key != 0x7F && (key & kKeycodeScancodeMask) == 0;
        if (down && w->state.textInputActive && printable && !hasAny(mods, KeyMod::Ctrl | KeyMod::Alt | KeyMod::Gui)) {
            char utf8[4];
            const std::size_t n = encodeUtf8(key, utf8);
            queueText(OsEventType::TextInput, window, std::string_view(utf8, n), -1, -1);
        }
        return Status::ok();
    }

    Status injectTextInput(WindowId window, std::string_view utf8) override {
        if (!findWindow(window)) return unknownWindow();
        queueText(OsEventType::TextInput, window, utf8, -1, -1);
        return Status::ok();
    }

    Status injectTextEditing(WindowId window, std::string_view utf8, std::int32_t start, std::int32_t length) override {
        if (!findWindow(window)) return unknownWindow();
        queueText(OsEventType::TextEditing, window, utf8, start, length);
        return Status::ok();
    }

    Status injectMouseMotion(WindowId window, float x, float y, float dx, float dy) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (w->cursorMode != CursorMode::LockedRelative) setMouse(*w, x, y);
        queueMotion(*w, dx, dy);
        return Status::ok();
    }

    Status injectMouseButton(WindowId window, MouseButton button, bool down, std::uint8_t clicks) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        if (button == MouseButton::None) return Status(StatusCode::InvalidArgument, "MouseButton::None");
        if (down) {
            w->buttons |= buttonMask(button);
            if (focused_ != window && w->state.visible) focusInternal(window);
        } else {
            w->buttons &= ~buttonMask(button);
        }
        OsEvent e = makeWindowEvent(down ? OsEventType::MouseButtonDown : OsEventType::MouseButtonUp, window);
        e.button = {w->mouseX, w->mouseY, 1u, button, clicks, down};
        queue(e);
        return Status::ok();
    }

    Status injectMouseWheel(WindowId window, float dx, float dy) override {
        NullWindow* w = findWindow(window);
        if (!w) return unknownWindow();
        OsEvent e = makeWindowEvent(OsEventType::MouseWheel, window);
        e.wheel = {dx, dy, w->mouseX, w->mouseY, static_cast<std::int32_t>(dx), static_cast<std::int32_t>(dy), 1u, false};
        queue(e);
        return Status::ok();
    }

    Status injectTouch(WindowId window, OsEventType type, std::uint64_t fingerId, float x, float y, float pressure) override {
        if (!findWindow(window)) return unknownWindow();
        if (type != OsEventType::TouchDown && type != OsEventType::TouchUp && type != OsEventType::TouchMotion &&
            type != OsEventType::TouchCancelled) {
            return Status(StatusCode::InvalidArgument, "Not a touch event type (use injectEvent for pinch gestures)");
        }
        auto& last = fingers_[fingerId];
        OsEvent e = makeWindowEvent(type, window);
        e.touch = {1u, fingerId, x, y, type == OsEventType::TouchDown ? 0.0f : x - last.first,
                   type == OsEventType::TouchDown ? 0.0f : y - last.second, pressure};
        last = {x, y};
        if (type == OsEventType::TouchUp || type == OsEventType::TouchCancelled) fingers_.erase(fingerId);
        queue(e);
        return Status::ok();
    }

    Status injectDropFiles(WindowId window, std::span<const std::string> paths, float x, float y) override {
        if (!findWindow(window)) return unknownWindow();
        queueDrop(OsEventType::DropBegin, window, {}, x, y);
        queueDrop(OsEventType::DropPosition, window, {}, x, y);
        for (const std::string& path : paths) queueDrop(OsEventType::DropFile, window, path, x, y);
        queueDrop(OsEventType::DropComplete, window, {}, x, y);
        return Status::ok();
    }

    Status injectDropText(WindowId window, std::string_view utf8, float x, float y) override {
        if (!findWindow(window)) return unknownWindow();
        queueDrop(OsEventType::DropBegin, window, {}, x, y);
        queueDrop(OsEventType::DropText, window, utf8, x, y);
        queueDrop(OsEventType::DropComplete, window, {}, x, y);
        return Status::ok();
    }

    Status injectEvent(const OsEvent& event) override {
        if (event.type == OsEventType::None) return Status(StatusCode::InvalidArgument, "OsEventType::None");
        OsEvent e = event;
        if (e.timestampNs == 0) e.timestampNs = now();
        queue(e);
        return Status::ok();
    }

    Status simulateLifecycle(OsEventType type) override {
        switch (type) {
        case OsEventType::AppTerminating:
        case OsEventType::AppLowMemory:
        case OsEventType::AppWillEnterBackground:
        case OsEventType::AppDidEnterBackground:
        case OsEventType::AppWillEnterForeground:
        case OsEventType::AppDidEnterForeground:
        case OsEventType::LocaleChanged: break;
        default: return Status(StatusCode::InvalidArgument, "Not a lifecycle event type");
        }
        const OsEvent e = makeEvent(type);
        if (immediate_) immediate_(e, immediateUser_);
        queue(e);
        return Status::ok();
    }

    void simulateQuitRequest() override { queueSimple(OsEventType::QuitRequested); }
    void setPowerInfo(const PowerInfo& info) override { power_ = info; }
    void setSystemTheme(SystemTheme theme) override {
        if (theme_ == theme) return;
        theme_ = theme;
        OsEvent e = makeEvent(OsEventType::SystemThemeChanged);
        e.theme.theme = theme;
        queue(e);
    }

    void queueFileDialogResponse(std::vector<std::string> paths, std::int32_t filterIndex) override {
        responses_.push_back({std::move(paths), filterIndex});
    }
    std::uint32_t fileDialogRequestCount() const override { return dialogRequests_; }

    std::size_t pendingEventCount() const override { return pending_.size(); }
    bool isCursorVisible() const override {
        const NullWindow* w = findWindow(focused_);
        return !(w && (w->cursorMode == CursorMode::Hidden || w->cursorMode == CursorMode::LockedRelative));
    }
    bool isMouseGrabbed(WindowId window) const override {
        const NullWindow* w = findWindow(window);
        return w && (w->cursorMode == CursorMode::Confined || w->cursorMode == CursorMode::LockedRelative);
    }
    Point2D mousePosition(WindowId window) const override {
        const NullWindow* w = findWindow(window);
        return w ? Point2D{static_cast<std::int32_t>(w->mouseX), static_cast<std::int32_t>(w->mouseY)} : Point2D{};
    }

private:
    // --- helpers ---------------------------------------------------------------------------------
    static std::uint64_t now() noexcept {
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    }

    static Extent2D clampSize(Extent2D size, Extent2D minSize, Extent2D maxSize) noexcept {
        if (minSize.width) size.width = std::max(size.width, minSize.width);
        if (minSize.height) size.height = std::max(size.height, minSize.height);
        if (maxSize.width) size.width = std::min(size.width, maxSize.width);
        if (maxSize.height) size.height = std::min(size.height, maxSize.height);
        return size;
    }

    static float densityFor(WindowFlags flags, const NullMonitor& m) noexcept {
        return densityFor(flags, m.info);
    }
    static float densityFor(WindowFlags flags, const MonitorInfo& m) noexcept {
        return hasFlag(flags, WindowFlags::HighPixelDensity) ? m.desktopMode.pixelDensity : 1.0f;
    }

    static void applyHdr(NullWindow& w, const NullMonitor& m) noexcept {
        w.state.hdrEnabled = m.info.hdr.hdrEnabled;
        w.state.sdrWhiteLevel = m.info.hdr.sdrWhiteLevel;
        w.state.hdrHeadroom = m.info.hdr.hdrHeadroom;
    }

    NullWindow* findWindow(WindowId id) noexcept {
        auto it = windows_.find(id.value);
        return it == windows_.end() ? nullptr : &it->second;
    }
    const NullWindow* findWindow(WindowId id) const noexcept {
        auto it = windows_.find(id.value);
        return it == windows_.end() ? nullptr : &it->second;
    }
    NullMonitor* findMonitor(MonitorId id) noexcept {
        auto it = monitors_.find(id.value);
        return it == monitors_.end() ? nullptr : &it->second;
    }
    const NullMonitor* findMonitor(MonitorId id) const noexcept {
        auto it = monitors_.find(id.value);
        return it == monitors_.end() ? nullptr : &it->second;
    }

    OsEvent makeEvent(OsEventType type) const noexcept {
        OsEvent e;
        e.type = type;
        e.timestampNs = now();
        return e;
    }
    OsEvent makeWindowEvent(OsEventType type, WindowId window) const noexcept {
        OsEvent e = makeEvent(type);
        e.window = window;
        return e;
    }

    void queue(const OsEvent& e) { pending_.push_back({e, {}, EventQueue::TextSlot::Text, false}); }
    void queueSimple(OsEventType type) { queue(makeEvent(type)); }
    void queueWindow(OsEventType type, WindowId window) { queue(makeWindowEvent(type, window)); }
    void queueMonitor(OsEventType type, MonitorId monitor) {
        OsEvent e = makeEvent(type);
        e.monitor.monitor = monitor;
        queue(e);
    }
    void queueText(OsEventType type, WindowId window, std::string_view text, std::int32_t start, std::int32_t length) {
        OsEvent e = makeWindowEvent(type, window);
        e.text.start = start;
        e.text.length = length;
        pending_.push_back({e, std::string(text), EventQueue::TextSlot::Text, true});
    }
    void queueDrop(OsEventType type, WindowId window, std::string_view text, float x, float y) {
        OsEvent e = makeWindowEvent(type, window);
        e.drop.x = x;
        e.drop.y = y;
        pending_.push_back({e, std::string(text), EventQueue::TextSlot::DropText, !text.empty()});
    }
    void queueHdr(const NullWindow& w) {
        OsEvent e = makeWindowEvent(OsEventType::WindowHdrStateChanged, w.state.id);
        e.hdr = {w.state.hdrEnabled, w.state.sdrWhiteLevel, w.state.hdrHeadroom, w.state.monitor};
        queue(e);
    }

    void queueMotion(const NullWindow& w, float dx, float dy) {
        OsEvent e = makeWindowEvent(OsEventType::MouseMotion, w.state.id);
        e.motion = {w.mouseX, w.mouseY, dx, dy, w.buttons, 1u};
        queue(e);
    }

    void setMouse(NullWindow& w, float x, float y) noexcept {
        if (w.cursorMode == CursorMode::Confined) {
            Rect r = w.hasConfineRect ? w.confineRect : Rect{0, 0, w.state.logicalSize.width, w.state.logicalSize.height};
            const float maxX = static_cast<float>(r.x) + static_cast<float>(r.width) - 1.0f;
            const float maxY = static_cast<float>(r.y) + static_cast<float>(r.height) - 1.0f;
            x = std::clamp(x, static_cast<float>(r.x), std::max(static_cast<float>(r.x), maxX));
            y = std::clamp(y, static_cast<float>(r.y), std::max(static_cast<float>(r.y), maxY));
        }
        w.mouseX = x;
        w.mouseY = y;
    }

    MonitorId addMonitorInternal(const MonitorInfo& info, std::span<const DisplayMode> modes, bool emit) {
        NullMonitor m;
        m.info = info;
        m.info.id = MonitorId{nextMonitorId_++};
        if (m.info.desktopMode.size.isEmpty()) m.info.desktopMode = makeMode(info.bounds.width, info.bounds.height, 60000);
        if (m.info.currentMode.size.isEmpty()) m.info.currentMode = m.info.desktopMode;
        if (m.info.usableBounds.width == 0) m.info.usableBounds = m.info.bounds;
        m.modes.assign(modes.begin(), modes.end());
        if (m.modes.empty()) m.modes.push_back(m.info.desktopMode);
        sortModes(m.modes);
        if (m.info.primary || monitors_.empty()) {
            for (auto& [id, other] : monitors_) other.info.primary = false;
            m.info.primary = true;
        }
        const MonitorId id = m.info.id;
        monitors_.emplace(id.value, std::move(m));
        if (emit) queueMonitor(OsEventType::MonitorAdded, id);
        return id;
    }

    void moveInternal(NullWindow& w, Point2D position) {
        if (w.state.position == position) return;
        w.state.position = position;
        OsEvent e = makeWindowEvent(OsEventType::WindowMoved, w.state.id);
        e.windowData.x = position.x;
        e.windowData.y = position.y;
        queue(e);
    }

    void resizeInternal(NullWindow& w, Extent2D logical) {
        const Extent2D fb{scaled(logical.width, w.state.pixelDensity), scaled(logical.height, w.state.pixelDensity)};
        if (!(w.state.logicalSize == logical)) {
            w.state.logicalSize = logical;
            w.state.safeArea = {0, 0, logical.width, logical.height};
            OsEvent e = makeWindowEvent(OsEventType::WindowResized, w.state.id);
            e.windowData.width = logical.width;
            e.windowData.height = logical.height;
            queue(e);
        }
        if (!(w.state.framebufferSize == fb)) {
            w.state.framebufferSize = fb;
            OsEvent e = makeWindowEvent(OsEventType::WindowPixelSizeChanged, w.state.id);
            e.windowData.width = fb.width;
            e.windowData.height = fb.height;
            queue(e);
        }
    }

    void setDensity(NullWindow& w, float density) {
        w.state.pixelDensity = density;
        resizeInternal(w, w.state.logicalSize);
    }

    void changeMonitor(NullWindow& w, MonitorId monitor) {
        const NullMonitor& m = *findMonitor(monitor);
        w.state.monitor = monitor;
        OsEvent changed = makeWindowEvent(OsEventType::WindowMonitorChanged, w.state.id);
        changed.windowData.monitor = monitor;
        queue(changed);
        if (w.state.displayScale != m.info.contentScale) {
            w.state.displayScale = m.info.contentScale;
            OsEvent e = makeWindowEvent(OsEventType::WindowDisplayScaleChanged, w.state.id);
            e.windowData.scale = m.info.contentScale;
            queue(e);
        }
        const float density = densityFor(w.flags, m);
        if (density != w.state.pixelDensity) setDensity(w, density);
        const bool hdrChanged = w.state.hdrEnabled != m.info.hdr.hdrEnabled || w.state.sdrWhiteLevel != m.info.hdr.sdrWhiteLevel ||
                                w.state.hdrHeadroom != m.info.hdr.hdrHeadroom;
        applyHdr(w, m);
        if (hdrChanged) queueHdr(w);
    }

    void moveToMonitorInternal(NullWindow& w, MonitorId monitor) {
        const NullMonitor& m = *findMonitor(monitor);
        if (w.state.mode == WindowMode::ExclusiveFullscreen) {
            restoreDesktopMode(w.state.monitor);
            w.state.mode = WindowMode::BorderlessFullscreen;
        }
        const Point2D pos = w.state.mode == WindowMode::Windowed
                                ? Point2D{m.info.bounds.x + 32, m.info.bounds.y + 32}
                                : Point2D{m.info.bounds.x, m.info.bounds.y};
        if (w.state.mode == WindowMode::Windowed) w.windowedPosition = pos;
        moveInternal(w, pos);
        if (w.state.monitor != monitor) changeMonitor(w, monitor);
        if (w.state.mode == WindowMode::BorderlessFullscreen) resizeInternal(w, {m.info.bounds.width, m.info.bounds.height});
    }

    void restoreDesktopMode(MonitorId monitor) {
        NullMonitor* m = findMonitor(monitor);
        if (!m || m->info.currentMode == m->info.desktopMode) return;
        m->info.currentMode = m->info.desktopMode;
        queueMonitor(OsEventType::MonitorModeChanged, monitor);
    }

    void maximizeInternal(NullWindow& w, bool emit) {
        const NullMonitor& m = *findMonitor(w.state.monitor);
        w.state.maximized = true;
        w.state.minimized = false;
        if (emit) queueWindow(OsEventType::WindowMaximized, w.state.id);
        const Rect& u = m.info.usableBounds;
        moveInternal(w, {u.x, u.y});
        resizeInternal(w, {u.width, u.height});
    }

    Status applyMode(NullWindow& w, WindowMode mode, const DisplayMode* exclusive, bool emit) {
        NullMonitor* m = findMonitor(w.state.monitor);
        if (!m) return unknownMonitor();
        const WindowMode previous = w.state.mode;
        DisplayMode target{};
        if (mode == WindowMode::ExclusiveFullscreen) {
            const Extent2D size = exclusive ? exclusive->size : Extent2D{};
            const std::uint32_t hz = exclusive ? exclusive->refreshRateMilliHz : 0u;
            auto closest = closestDisplayMode(m->info.id, size, hz);
            if (!closest) return closest.status();
            target = closest.value();
            if (exclusive && !exclusive->size.isEmpty() && !(target.size == exclusive->size)) {
                return Status(StatusCode::NotSupported, "Requested exclusive fullscreen resolution is not supported by the monitor");
            }
        }
        if (previous == mode && (mode != WindowMode::ExclusiveFullscreen || w.exclusiveMode == target)) return Status::ok();
        if (previous == WindowMode::ExclusiveFullscreen) restoreDesktopMode(m->info.id);
        if (previous == WindowMode::Windowed) {
            w.windowedSize = w.state.logicalSize;
            w.windowedPosition = w.state.position;
        }
        w.state.mode = mode;
        switch (mode) {
        case WindowMode::Windowed:
            if (emit) queueWindow(OsEventType::WindowLeaveFullscreen, w.state.id);
            w.state.pixelDensity = densityFor(w.flags, *m);
            moveInternal(w, w.windowedPosition);
            resizeInternal(w, w.windowedSize);
            break;
        case WindowMode::BorderlessFullscreen:
            if (emit && previous == WindowMode::Windowed) queueWindow(OsEventType::WindowEnterFullscreen, w.state.id);
            w.state.pixelDensity = densityFor(w.flags, *m);
            moveInternal(w, {m->info.bounds.x, m->info.bounds.y});
            resizeInternal(w, {m->info.bounds.width, m->info.bounds.height});
            break;
        case WindowMode::ExclusiveFullscreen: {
            if (emit && previous == WindowMode::Windowed) queueWindow(OsEventType::WindowEnterFullscreen, w.state.id);
            w.exclusiveMode = target;
            if (!(m->info.currentMode == target)) {
                m->info.currentMode = target;
                queueMonitor(OsEventType::MonitorModeChanged, m->info.id);
            }
            const float density = target.pixelDensity > 0.0f ? target.pixelDensity : 1.0f;
            w.state.pixelDensity = density;
            moveInternal(w, {m->info.bounds.x, m->info.bounds.y});
            resizeInternal(w, target.size); // desktop units; framebuffer = size * pixelDensity
            break;
        }
        }
        w.state.maximized = false;
        return Status::ok();
    }

    void focusInternal(WindowId window) {
        if (focused_ == window) return;
        if (focused_.isValid()) queueWindow(OsEventType::WindowFocusLost, focused_);
        focused_ = window;
        queueWindow(OsEventType::WindowFocusGained, window);
    }

    void unfocusInternal() {
        if (!focused_.isValid()) return;
        queueWindow(OsEventType::WindowFocusLost, focused_);
        focused_ = {};
    }

    void flushDialogs() {
        while (!pendingDialogs_.empty() && !responses_.empty()) {
            const PendingDialog dialog = pendingDialogs_.front();
            DialogResponse response = std::move(responses_.front());
            pendingDialogs_.pop_front();
            responses_.pop_front();
            OsEvent result = makeEvent(OsEventType::FileDialogResult);
            result.dialog.requestId = dialog.id;
            result.dialog.count = static_cast<std::uint32_t>(response.paths.size());
            result.dialog.filterIndex = response.filterIndex;
            result.dialog.status = response.paths.empty() ? StatusCode::Cancelled : StatusCode::Ok;
            queue(result);
            for (std::uint32_t i = 0; i < response.paths.size(); ++i) {
                OsEvent path = makeEvent(OsEventType::FileDialogPath);
                path.dialog.requestId = dialog.id;
                path.dialog.index = i;
                path.dialog.count = result.dialog.count;
                path.dialog.filterIndex = response.filterIndex;
                path.dialog.status = StatusCode::Ok;
                pending_.push_back({path, response.paths[i], EventQueue::TextSlot::DialogPath, true});
            }
        }
    }

    static Keycode layoutKeycode(KeyboardLayout layout, Scancode code) noexcept {
        const auto v = static_cast<std::uint16_t>(code);
        if (code == Scancode::Unknown) return 0;
        // Layout-specific printable keys first.
        if (layout == KeyboardLayout::Azerty) {
            switch (code) {
            case Scancode::Q: return 'a';
            case Scancode::A: return 'q';
            case Scancode::W: return 'z';
            case Scancode::Z: return 'w';
            case Scancode::Semicolon: return 'm';
            case Scancode::M: return ',';
            case Scancode::Comma: return ';';
            case Scancode::Period: return ':';
            case Scancode::Slash: return '!';
            case Scancode::LeftBracket: return '^';
            case Scancode::RightBracket: return '$';
            case Scancode::Apostrophe: return 0xF9; // ù
            case Scancode::Grave: return 0xB2;      // ²
            case Scancode::Backslash: return '*';
            case Scancode::Minus: return ')';
            case Scancode::NonUsBackslash: return '<';
            default: break;
            }
        } else if (layout == KeyboardLayout::Qwertz) {
            switch (code) {
            case Scancode::Y: return 'z';
            case Scancode::Z: return 'y';
            case Scancode::Minus: return 0xDF;        // ß
            case Scancode::Equals: return 0xB4;       // ´
            case Scancode::LeftBracket: return 0xFC;  // ü
            case Scancode::RightBracket: return '+';
            case Scancode::Semicolon: return 0xF6;    // ö
            case Scancode::Apostrophe: return 0xE4;   // ä
            case Scancode::Grave: return '^';
            case Scancode::Backslash: return '#';
            case Scancode::Slash: return '-';
            case Scancode::NonUsBackslash: return '<';
            default: break;
            }
        }
        if (v >= static_cast<std::uint16_t>(Scancode::A) && v <= static_cast<std::uint16_t>(Scancode::Z)) {
            return static_cast<Keycode>('a' + (v - static_cast<std::uint16_t>(Scancode::A)));
        }
        if (v >= static_cast<std::uint16_t>(Scancode::Digit1) && v <= static_cast<std::uint16_t>(Scancode::Digit9)) {
            return static_cast<Keycode>('1' + (v - static_cast<std::uint16_t>(Scancode::Digit1)));
        }
        switch (code) {
        case Scancode::Digit0: return '0';
        case Scancode::Return: return '\r';
        case Scancode::Escape: return 0x1B;
        case Scancode::Backspace: return '\b';
        case Scancode::Tab: return '\t';
        case Scancode::Space: return ' ';
        case Scancode::Minus: return '-';
        case Scancode::Equals: return '=';
        case Scancode::LeftBracket: return '[';
        case Scancode::RightBracket: return ']';
        case Scancode::Backslash: return '\\';
        case Scancode::Semicolon: return ';';
        case Scancode::Apostrophe: return '\'';
        case Scancode::Grave: return '`';
        case Scancode::Comma: return ',';
        case Scancode::Period: return '.';
        case Scancode::Slash: return '/';
        case Scancode::Delete: return 0x7F;
        default: break;
        }
        if (!isKnownScancode(v)) return 0;
        return static_cast<Keycode>(v) | kKeycodeScancodeMask;
    }

    static std::string keyName(Keycode key, Scancode code) {
        switch (key) {
        case '\r': return "Return";
        case 0x1B: return "Escape";
        case '\b': return "Backspace";
        case '\t': return "Tab";
        case ' ': return "Space";
        case 0x7F: return "Delete";
        default: break;
        }
        if (key & kKeycodeScancodeMask) return std::string(scancodeName(code));
        Keycode upper = key;
        if (upper >= 'a' && upper <= 'z') upper -= 32;
        else if (upper >= 0xE0 && upper <= 0xFE && upper != 0xF7) upper -= 32; // Latin-1 lower -> upper
        char utf8[4];
        const std::size_t n = encodeUtf8(upper, utf8);
        return std::string(utf8, n);
    }

    std::map<std::uint32_t, NullMonitor> monitors_;
    std::map<std::uint32_t, NullWindow> windows_;
    std::deque<PendingEvent> pending_;
    std::deque<PendingDialog> pendingDialogs_;
    std::deque<DialogResponse> responses_;
    std::vector<std::uint32_t> cursors_;
    std::map<std::uint64_t, std::pair<float, float>> fingers_;
    ImmediateEventCallback immediate_ = nullptr;
    void* immediateUser_ = nullptr;
    WindowId focused_{};
    CursorId activeCursor_{};
    KeyboardLayout layout_ = KeyboardLayout::Qwerty;
    PowerInfo power_{PowerSource::NoBattery, -1, -1};
    SystemTheme theme_ = SystemTheme::Dark;
    std::string clipboard_;
    std::string primarySelection_;
    std::uint32_t nextWindowId_ = 1;
    std::uint32_t nextMonitorId_ = 1;
    std::uint32_t nextCursorId_ = 1;
    std::uint64_t nextDialogId_ = 1;
    std::uint32_t dialogRequests_ = 0;
    bool keepAwake_ = true;
    bool quitOnLastClose_ = true;
    std::mutex wakeMutex_;
    std::condition_variable wakeCv_;
    std::atomic<bool> wakeRequested_{false};
};

} // namespace

std::unique_ptr<Backend> createNullBackend(const WindowSystemDesc& desc) { return std::make_unique<NullBackend>(desc); }

} // namespace cyslyn::detail

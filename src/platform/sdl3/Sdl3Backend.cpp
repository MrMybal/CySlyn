// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#include "Sdl3Backend.h"
#include "../../core/Trace.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <type_traits>

namespace cyslyn::detail {

Result<std::unique_ptr<Backend>> createSdl3Backend(const WindowSystemDesc& desc) {
    auto backend = std::make_unique<sdl3::Sdl3Backend>(desc);
    const Status status = backend->initialize();
    if (!status) return status;
    return std::unique_ptr<Backend>(std::move(backend));
}

namespace sdl3 {
namespace {

std::atomic<bool> gBackendAlive{false};

// Value parity: CySlyn's public enums are numerically identical to SDL3 (static_cast is a no-op).
static_assert(static_cast<int>(HitTestResult::Normal) == SDL_HITTEST_NORMAL);
static_assert(static_cast<int>(HitTestResult::Draggable) == SDL_HITTEST_DRAGGABLE);
static_assert(static_cast<int>(HitTestResult::ResizeTopLeft) == SDL_HITTEST_RESIZE_TOPLEFT);
static_assert(static_cast<int>(HitTestResult::ResizeLeft) == SDL_HITTEST_RESIZE_LEFT);
static_assert(static_cast<int>(SystemCursor::Default) == SDL_SYSTEM_CURSOR_DEFAULT);
static_assert(static_cast<int>(SystemCursor::Pointer) == SDL_SYSTEM_CURSOR_POINTER);
static_assert(static_cast<int>(SystemCursor::ResizeW) == SDL_SYSTEM_CURSOR_W_RESIZE);
static_assert(static_cast<int>(SystemCursor::Count) == SDL_SYSTEM_CURSOR_COUNT);
static_assert(static_cast<int>(Orientation::Landscape) == SDL_ORIENTATION_LANDSCAPE);
static_assert(static_cast<int>(Orientation::PortraitFlipped) == SDL_ORIENTATION_PORTRAIT_FLIPPED);
static_assert(static_cast<unsigned>(KeyMod::LeftShift) == SDL_KMOD_LSHIFT);
static_assert(static_cast<unsigned>(KeyMod::RightGui) == SDL_KMOD_RGUI);
static_assert(static_cast<unsigned>(KeyMod::AltGr) == SDL_KMOD_MODE);
static_assert(static_cast<unsigned>(KeyMod::ScrollLock) == SDL_KMOD_SCROLL);
static_assert(static_cast<int>(MouseButton::X2) == SDL_BUTTON_X2);
static_assert(kKeycodeScancodeMask == SDLK_SCANCODE_MASK);
static_assert(kTouchMouseId == SDL_TOUCH_MOUSEID);
static_assert(kScancodeCount == SDL_SCANCODE_COUNT);

thread_local std::string tErrorMessage;

Status unknownWindow() noexcept { return Status(StatusCode::NotFound, "Unknown WindowId"); }

Status boolStatus(bool ok) noexcept { return ok ? Status::ok() : sdlError(); }
// Compositor/driver capabilities (Wayland positioning, icon, opacity protocols, offscreen hit testing...):
// a refusal means "not available here", not an OS failure.
Status capabilityStatus(bool ok) noexcept { return ok ? Status::ok() : sdlError(StatusCode::NotSupported); }

NativePlatform platformFromDriver(const char* driver) noexcept {
    if (!driver) return NativePlatform::None;
    const std::string_view d(driver);
    if (d == "windows") return NativePlatform::Win32;
    if (d == "x11") return NativePlatform::X11;
    if (d == "wayland") return NativePlatform::Wayland;
    if (d == "cocoa") return NativePlatform::Cocoa;
    if (d == "uikit") return NativePlatform::UIKit;
    if (d == "android") return NativePlatform::Android;
    return NativePlatform::Headless; // dummy, offscreen, emscripten...
}

PixelFormat toPixelFormat(SDL_PixelFormat format) noexcept {
    switch (format) {
    case SDL_PIXELFORMAT_UNKNOWN: return PixelFormat::Unknown;
    case SDL_PIXELFORMAT_RGB24: return PixelFormat::Rgb888;
    case SDL_PIXELFORMAT_BGR24: return PixelFormat::Bgr888;
    case SDL_PIXELFORMAT_XRGB8888: return PixelFormat::Xrgb8888;
    case SDL_PIXELFORMAT_XBGR8888: return PixelFormat::Xbgr8888;
    case SDL_PIXELFORMAT_ARGB8888: return PixelFormat::Argb8888;
    case SDL_PIXELFORMAT_ABGR8888: return PixelFormat::Abgr8888;
    case SDL_PIXELFORMAT_XRGB2101010: return PixelFormat::Xrgb2101010;
    case SDL_PIXELFORMAT_XBGR2101010: return PixelFormat::Xbgr2101010;
    case SDL_PIXELFORMAT_RGBA64_FLOAT: return PixelFormat::Rgba64Float;
    default: return PixelFormat::Other;
    }
}

SDL_Surface* surfaceFromRgba(const std::uint8_t* pixels, Extent2D size) noexcept {
    return SDL_CreateSurfaceFrom(static_cast<int>(size.width), static_cast<int>(size.height), SDL_PIXELFORMAT_RGBA32,
                                 const_cast<std::uint8_t*>(pixels), static_cast<int>(size.width * 4u));
}

template <class Handle>
VulkanSurfaceHandle toSurfaceHandle(Handle surface) noexcept {
    if constexpr (std::is_pointer_v<Handle>) {
        return static_cast<VulkanSurfaceHandle>(reinterpret_cast<std::uintptr_t>(surface));
    } else {
        return static_cast<VulkanSurfaceHandle>(surface);
    }
}

template <class Handle = VkSurfaceKHR>
Handle fromSurfaceHandle(VulkanSurfaceHandle surface) noexcept {
    if constexpr (std::is_pointer_v<Handle>) {
        return reinterpret_cast<Handle>(static_cast<std::uintptr_t>(surface));
    } else {
        return static_cast<Handle>(surface);
    }
}

/// On in a build of CySlyn without NDEBUG; CYSLYN_DEV_WARNINGS=1 or 0 decides for any build.
bool developmentWarnings() noexcept {
    if (const char* forced = SDL_getenv("CYSLYN_DEV_WARNINGS"); forced && *forced) return std::strcmp(forced, "0") != 0;
#ifdef NDEBUG
    return false;
#else
    return true;
#endif
}

} // namespace

void SDLCALL dialogCallback(void* userdata, const char* const* filelist, int filter) {
    std::unique_ptr<DialogRequest> request(static_cast<DialogRequest*>(userdata));
    DialogHub::Completed done;
    done.requestId = request->id;
    done.filterIndex = filter;
    if (filelist == nullptr) {
        done.status = StatusCode::PlatformError;
    } else if (filelist[0] == nullptr) {
        done.status = StatusCode::Cancelled;
    } else {
        for (const char* const* it = filelist; *it; ++it) done.paths.emplace_back(*it);
    }
    DialogHub& hub = *request->hub;
    std::lock_guard lock(hub.mutex); // also keeps the backend, and SDL's queue, alive until the event is in
    hub.completed.push_back(std::move(done));
    if (hub.wakeEventType == 0) return;
    SDL_Event wake{};
    wake.type = hub.wakeEventType;
    wake.user.timestamp = SDL_GetTicksNS();
    wake.user.data1 = hub.wakeTarget;
    // Not SDL_PushEvent(): it takes the lock SDL holds while it runs the event watches, from which the main thread may
    // open a dialog and come here.
    SDL_PeepEvents(&wake, 1, SDL_ADDEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST);
}

Status sdlError(StatusCode code) noexcept {
    const char* message = SDL_GetError();
    // SDL_Unsupported() is how video drivers report missing features (offscreen positioning, Wayland warps...).
    if (message && std::strcmp(message, "That operation is not supported") == 0) code = StatusCode::NotSupported;
    try {
        tErrorMessage = (message && *message) ? message : "SDL3 call failed";
    } catch (...) {
        return Status(code, "SDL3 call failed");
    }
    return Status(code, tErrorMessage.c_str());
}

DisplayMode toDisplayMode(const SDL_DisplayMode& mode) noexcept {
    DisplayMode m;
    m.size = {static_cast<std::uint32_t>(std::max(mode.w, 0)), static_cast<std::uint32_t>(std::max(mode.h, 0))};
    m.pixelDensity = mode.pixel_density > 0.0f ? mode.pixel_density : 1.0f;
    m.format = toPixelFormat(mode.format);
    if (mode.refresh_rate_numerator > 0 && mode.refresh_rate_denominator > 0) {
        m.refreshRateNumerator = static_cast<std::uint32_t>(mode.refresh_rate_numerator);
        m.refreshRateDenominator = static_cast<std::uint32_t>(mode.refresh_rate_denominator);
        m.refreshRateMilliHz = static_cast<std::uint32_t>(
            (static_cast<std::uint64_t>(mode.refresh_rate_numerator) * 1000u + static_cast<std::uint64_t>(mode.refresh_rate_denominator) / 2u) /
            static_cast<std::uint64_t>(mode.refresh_rate_denominator));
    } else {
        m.refreshRateMilliHz = static_cast<std::uint32_t>(std::lround(static_cast<double>(mode.refresh_rate) * 1000.0));
    }
    return m;
}

Sdl3Backend::Sdl3Backend(const WindowSystemDesc& desc) : desc_(desc) {}

Status Sdl3Backend::initialize() {
    CYSLYN_TRACE_SCOPE("CySlyn.SDL3.initialize");
    if (gBackendAlive.exchange(true)) {
        return Status(StatusCode::InvalidState, "Only one SDL3 WindowSystem may be alive per process");
    }
    ownsLiveFlag_ = true;
    SDL_SetAppMetadata(desc_.appName.c_str(), nullptr, desc_.appId.empty() ? nullptr : desc_.appId.c_str());
    if (!SDL_WasInit(SDL_INIT_VIDEO)) {
        if (desc_.videoDriver.empty()) {
            SDL_ResetHint(SDL_HINT_VIDEO_DRIVER); // auto: back to SDL_VIDEO_DRIVER env / platform default
        } else {
            SDL_SetHint(SDL_HINT_VIDEO_DRIVER, desc_.videoDriver.c_str());
        }
    }
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, desc_.quitOnLastWindowClose ? "1" : "0");
    SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, desc_.relativeMouseSystemScale ? "1" : "0");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, desc_.keepScreenAwake ? "0" : "1");
    // Reference-counted: never SDL_Init()/SDL_Quit(), so CyPylor's own SDL_InitSubSystem(GAMEPAD...) is untouched.
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) return sdlError(StatusCode::BackendUnavailable);
    initialized_ = true;
    const char* driver = SDL_GetCurrentVideoDriver();
    platform_ = platformFromDriver(driver);
    name_ = std::string("sdl3:") + (driver ? driver : "unknown");
    if (desc_.keepScreenAwake) {
        SDL_DisableScreenSaver();
    } else {
        SDL_EnableScreenSaver();
    }
    wakeEventType_ = SDL_RegisterEvents(1);
    {
        std::lock_guard lock(dialogs_->mutex);
        dialogs_->wakeEventType = wakeEventType_;
        dialogs_->wakeTarget = this;
    }
    warnFrozen_ = !desc_.immediateCallback && developmentWarnings();
    if (desc_.immediateCallback || warnFrozen_) watchInstalled_ = SDL_AddEventWatch(&Sdl3Backend::eventWatch, this);
    scratch_.resize(256);
    kept_.reserve(256);
    return Status::ok();
}

Sdl3Backend::~Sdl3Backend() {
    CYSLYN_TRACE_SCOPE("CySlyn.SDL3.destroy");
    if (initialized_) {
        {
            std::lock_guard lock(dialogs_->mutex); // a dialog answered from now on has nobody to wake
            dialogs_->wakeEventType = 0;
        }
        while (!windows_.empty()) destroyTree(windows_.begin()->second->id);
        for (auto& [id, cursor] : cursors_) SDL_DestroyCursor(cursor);
        cursors_.clear();
        if (cursorHidden_) SDL_ShowCursor();
        while (vulkanLoads_ > 0) {
            SDL_Vulkan_UnloadLibrary();
            --vulkanLoads_;
        }
        if (watchInstalled_) SDL_RemoveEventWatch(&Sdl3Backend::eventWatch, this);
        SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
    }
    if (ownsLiveFlag_) gBackendAlive = false;
}

Sdl3Window* Sdl3Backend::find(WindowId id) noexcept {
    auto it = windows_.find(id.value);
    return it == windows_.end() ? nullptr : it->second.get();
}

const Sdl3Window* Sdl3Backend::find(WindowId id) const noexcept {
    auto it = windows_.find(id.value);
    return it == windows_.end() ? nullptr : it->second.get();
}

// --- Monitors ---------------------------------------------------------------------------------------
MonitorInfo Sdl3Backend::describeMonitor(SDL_DisplayID display) const {
    CYSLYN_TRACE_SCOPE("CySlyn.SDL3.describeMonitor");
    MonitorInfo info;
    info.id = MonitorId{display};
    if (const char* n = SDL_GetDisplayName(display)) info.name = n;
    info.primary = display == SDL_GetPrimaryDisplay();
    SDL_Rect r{};
    if (SDL_GetDisplayBounds(display, &r)) {
        info.bounds = {r.x, r.y, static_cast<std::uint32_t>(std::max(r.w, 0)), static_cast<std::uint32_t>(std::max(r.h, 0))};
    }
    if (SDL_GetDisplayUsableBounds(display, &r)) {
        info.usableBounds = {r.x, r.y, static_cast<std::uint32_t>(std::max(r.w, 0)), static_cast<std::uint32_t>(std::max(r.h, 0))};
    }
    if (const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(display)) info.currentMode = toDisplayMode(*m);
    if (const SDL_DisplayMode* m = SDL_GetDesktopDisplayMode(display)) info.desktopMode = toDisplayMode(*m);
    const float scale = SDL_GetDisplayContentScale(display);
    info.contentScale = scale > 0.0f ? scale : 1.0f;
    info.orientation = static_cast<Orientation>(SDL_GetCurrentDisplayOrientation(display));
    info.naturalOrientation = static_cast<Orientation>(SDL_GetNaturalDisplayOrientation(display));

    const SDL_PropertiesID props = SDL_GetDisplayProperties(display);
    // SDL3 publishes SDR white / headroom per window, and does not update the property of the display: what our windows
    // reported comes first, the same as MonitorHdrChanged. Failing that, one of our windows on this display.
    bool fromWindow = false;
    if (const auto known = monitorHdr_.find(display); known != monitorHdr_.end()) {
        info.hdr.hdrEnabled = known->second.enabled;
        info.hdr.sdrWhiteLevel = known->second.sdrWhiteLevel;
        info.hdr.hdrHeadroom = known->second.hdrHeadroom;
        fromWindow = true;
    } else {
        info.hdr.hdrEnabled = SDL_GetBooleanProperty(props, SDL_PROP_DISPLAY_HDR_ENABLED_BOOLEAN, false);
        for (const auto& [id, w] : windows_) {
            const HdrPayload seen = windowHdr(w->window);
            if (seen.monitor.value != display) continue;
            info.hdr.sdrWhiteLevel = seen.sdrWhiteLevel;
            info.hdr.hdrHeadroom = seen.hdrHeadroom;
            fromWindow = true;
            break;
        }
    }
    const bool reported = info.hdr.hdrEnabled;
    void* hmonitor = SDL_GetPointerProperty(props, SDL_PROP_DISPLAY_WINDOWS_HMONITOR_POINTER, nullptr);
    if (hmonitor && queryOutputLuminance(hmonitor, info.hdr) && info.hdr.hdrEnabled != reported) {
        info.hdr.sdrWhiteLevel = info.hdr.hdrHeadroom = 1.0f; // switched since: these levels are of the other state
        fromWindow = false;
    }
    if (info.hdr.hdrEnabled && !fromWindow && info.hdr.maxLuminanceNits > 0.0f) {
        info.hdr.hdrHeadroom = std::max(1.0f, info.hdr.maxLuminanceNits / info.hdr.sdrWhiteNits());
    }
    return info;
}

std::vector<MonitorInfo> Sdl3Backend::monitors() const {
    std::vector<MonitorInfo> out;
    int count = 0;
    SDL_DisplayID* displays = SDL_GetDisplays(&count);
    if (!displays) return out;
    out.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) out.push_back(describeMonitor(displays[i]));
    SDL_free(displays);
    return out;
}

Result<MonitorInfo> Sdl3Backend::monitorInfo(MonitorId monitor) const {
    int count = 0;
    SDL_DisplayID* displays = SDL_GetDisplays(&count);
    bool found = false;
    for (int i = 0; displays && i < count; ++i) found = found || displays[i] == monitor.value;
    SDL_free(displays);
    if (!found) return Status(StatusCode::NotFound, "Unknown MonitorId");
    return describeMonitor(monitor.value);
}

MonitorId Sdl3Backend::primaryMonitor() const { return MonitorId{SDL_GetPrimaryDisplay()}; }

Result<std::vector<DisplayMode>> Sdl3Backend::displayModes(MonitorId monitor) const {
    int count = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(monitor.value, &count);
    if (!modes) return sdlError(StatusCode::NotFound);
    std::vector<DisplayMode> out;
    out.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) out.push_back(toDisplayMode(*modes[i]));
    SDL_free(modes);
    if (out.empty()) {
        if (const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(monitor.value)) out.push_back(toDisplayMode(*desktop));
    }
    return out;
}

Result<DisplayMode> Sdl3Backend::closestDisplayMode(MonitorId monitor, Extent2D size, std::uint32_t milliHz) const {
    const SDL_DisplayID display = monitor.isValid() ? monitor.value : SDL_GetPrimaryDisplay();
    const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(display);
    if (!desktop) return sdlError(StatusCode::NotFound);
    const int w = size.isEmpty() ? desktop->w : static_cast<int>(size.width);
    const int h = size.isEmpty() ? desktop->h : static_cast<int>(size.height);
    SDL_DisplayMode closest{};
    if (!SDL_GetClosestFullscreenDisplayMode(display, w, h, static_cast<float>(milliHz) / 1000.0f, true, &closest)) {
        // Headless drivers often expose only the desktop mode.
        if (desktop->w == w && desktop->h == h) return toDisplayMode(*desktop);
        return sdlError(StatusCode::NotSupported);
    }
    return toDisplayMode(closest);
}

// --- Windows ----------------------------------------------------------------------------------------
SDL_HitTestResult SDLCALL Sdl3Backend::hitTestTrampoline(SDL_Window* window, const SDL_Point* point, void* data) {
    const auto* w = static_cast<const Sdl3Window*>(data);
    if (!w || !point || !w->chromeEnabled) return SDL_HITTEST_NORMAL;
    const Point2D p{point->x, point->y};
    if (w->hitTest) return static_cast<SDL_HitTestResult>(w->hitTest(w->id, p, w->hitTestUser));
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(window, &width, &height);
    const SDL_WindowFlags flags = SDL_GetWindowFlags(window);
    const bool resizable = (flags & SDL_WINDOW_RESIZABLE) != 0 && (flags & SDL_WINDOW_MAXIMIZED) == 0;
    return static_cast<SDL_HitTestResult>(computeChromeHitTest(
        w->chrome, {static_cast<std::uint32_t>(std::max(width, 0)), static_cast<std::uint32_t>(std::max(height, 0))}, p, resizable));
}

Result<WindowId> Sdl3Backend::createWindow(const WindowDesc& desc) {
    CYSLYN_TRACE_SCOPE("CySlyn.SDL3.createWindow");
    if (desc.mode == WindowMode::Windowed && desc.size.isEmpty()) {
        return Status(StatusCode::InvalidArgument, "Window size must be non-zero");
    }
    SDL_Window* parent = nullptr;
    if (desc.parent.isValid()) {
        const Sdl3Window* p = find(desc.parent);
        if (!p) return Status(StatusCode::NotFound, "Unknown parent window");
        parent = p->window;
    }
    const SDL_DisplayID display = desc.monitor.isValid() ? desc.monitor.value : SDL_GetPrimaryDisplay();
    SDL_WindowFlags flags = SDL_WINDOW_HIDDEN; // shown after the mode is applied (no flicker)
    if (hasFlag(desc.flags, WindowFlags::Resizable)) flags |= SDL_WINDOW_RESIZABLE;
    if (hasFlag(desc.flags, WindowFlags::Borderless) || hasFlag(desc.flags, WindowFlags::CustomChrome)) flags |= SDL_WINDOW_BORDERLESS;
    if (hasFlag(desc.flags, WindowFlags::HighPixelDensity)) flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (hasFlag(desc.flags, WindowFlags::AlwaysOnTop)) flags |= SDL_WINDOW_ALWAYS_ON_TOP;
    if (hasFlag(desc.flags, WindowFlags::Transparent)) flags |= SDL_WINDOW_TRANSPARENT;
    if (hasFlag(desc.flags, WindowFlags::Utility)) flags |= SDL_WINDOW_UTILITY;
    if (hasFlag(desc.flags, WindowFlags::Maximized)) flags |= SDL_WINDOW_MAXIMIZED;
    if (hasFlag(desc.flags, WindowFlags::NotFocusable)) flags |= SDL_WINDOW_NOT_FOCUSABLE;
    if (hasFlag(desc.flags, WindowFlags::MouseGrabbed)) flags |= SDL_WINDOW_MOUSE_GRABBED;
    if (desc.surfaceApi == SurfaceApi::Vulkan) flags |= SDL_WINDOW_VULKAN;

    const Extent2D size = desc.size.isEmpty() ? Extent2D{1280, 720} : desc.size;
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, desc.title.c_str());
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER,
                          desc.centered ? static_cast<Sint64>(SDL_WINDOWPOS_CENTERED_DISPLAY(display)) : desc.position.x);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER,
                          desc.centered ? static_cast<Sint64>(SDL_WINDOWPOS_CENTERED_DISPLAY(display)) : desc.position.y);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, size.width);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, size.height);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, static_cast<Sint64>(flags));
    SDL_Window* window = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    if (!window) return sdlError();

    auto record = std::make_unique<Sdl3Window>();
    record->window = window;
    record->id = WindowId{SDL_GetWindowID(window)};
    record->parent = desc.parent;
    record->flags = desc.flags;
    record->chrome = desc.chrome;
    Sdl3Window& w = *record;
    windows_.emplace(w.id.value, std::move(record));

    if (isMonitorHdrNews(windowHdr(window))) {
        // Switched while it had no window of ours, so SDL told nobody. This window does, at the next poll.
        SDL_Event e{};
        e.type = SDL_EVENT_WINDOW_HDR_STATE_CHANGED;
        e.window.windowID = w.id.value;
        SDL_PushEvent(&e);
    }
    if (parent) SDL_SetWindowParent(window, parent);
    if (!desc.minSize.isEmpty()) SDL_SetWindowMinimumSize(window, static_cast<int>(desc.minSize.width), static_cast<int>(desc.minSize.height));
    if (!desc.maxSize.isEmpty()) SDL_SetWindowMaximumSize(window, static_cast<int>(desc.maxSize.width), static_cast<int>(desc.maxSize.height));
    if (hasFlag(desc.flags, WindowFlags::CustomChrome)) {
        w.chromeEnabled = true;
        SDL_SetWindowHitTest(window, &Sdl3Backend::hitTestTrampoline, &w);
    }
    if (desc.mode != WindowMode::Windowed) {
        const Status s = applyMode(w, desc.mode, desc.mode == WindowMode::ExclusiveFullscreen ? &desc.fullscreenMode : nullptr);
        if (!s) {
            const WindowId id = w.id;
            SDL_DestroyWindow(window);
            windows_.erase(id.value);
            return s;
        }
    }
    if (!hasFlag(desc.flags, WindowFlags::Hidden)) SDL_ShowWindow(window);
    return w.id;
}

Status Sdl3Backend::destroyWindow(WindowId window) {
    CYSLYN_TRACE_SCOPE("CySlyn.SDL3.destroyWindow");
    if (!find(window)) return unknownWindow();
    destroyTree(window);
    onFocusChanged();
    return Status::ok();
}

void Sdl3Backend::destroyTree(WindowId window) {
    // SDL_DestroyWindow() also destroys the children where the driver knows them (not offscreen nor dummy). Doing it
    // here first gives the same result everywhere and leaves no record with a dead SDL_Window.
    for (;;) {
        const auto child = std::find_if(windows_.rbegin(), windows_.rend(), [&](const auto& w) { return w.second->parent == window; });
        if (child == windows_.rend()) break;
        destroyTree(child->second->id);
    }
    const auto it = windows_.find(window.value);
    SDL_DestroyWindow(it->second->window);
    windows_.erase(it);
}

std::vector<WindowId> Sdl3Backend::windows() const {
    std::vector<WindowId> out;
    out.reserve(windows_.size());
    for (const auto& [id, w] : windows_) out.push_back(w->id);
    return out;
}

Result<WindowState> Sdl3Backend::windowState(WindowId window) const {
    const Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    SDL_Window* win = w->window;
    const SDL_WindowFlags flags = SDL_GetWindowFlags(win);
    WindowState s;
    s.id = window;
    if ((flags & SDL_WINDOW_FULLSCREEN) != 0) {
        s.mode = SDL_GetWindowFullscreenMode(win) ? WindowMode::ExclusiveFullscreen : WindowMode::BorderlessFullscreen;
    }
    int x = 0, y = 0, ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowPosition(win, &x, &y);
    SDL_GetWindowSize(win, &ww, &wh);
    SDL_GetWindowSizeInPixels(win, &pw, &ph);
    s.position = {x, y};
    s.logicalSize = {static_cast<std::uint32_t>(std::max(ww, 0)), static_cast<std::uint32_t>(std::max(wh, 0))};
    s.framebufferSize = {static_cast<std::uint32_t>(std::max(pw, 0)), static_cast<std::uint32_t>(std::max(ph, 0))};
    const float density = SDL_GetWindowPixelDensity(win);
    const float scale = SDL_GetWindowDisplayScale(win);
    s.pixelDensity = density > 0.0f ? density : 1.0f;
    s.displayScale = scale > 0.0f ? scale : 1.0f;
    s.monitor = MonitorId{SDL_GetDisplayForWindow(win)};
    SDL_Rect safe{};
    if (SDL_GetWindowSafeArea(win, &safe)) {
        s.safeArea = {safe.x, safe.y, static_cast<std::uint32_t>(std::max(safe.w, 0)), static_cast<std::uint32_t>(std::max(safe.h, 0))};
    }
    s.visible = (flags & SDL_WINDOW_HIDDEN) == 0;
    s.focused = (flags & SDL_WINDOW_INPUT_FOCUS) != 0;
    s.mouseFocused = (flags & SDL_WINDOW_MOUSE_FOCUS) != 0;
    s.minimized = (flags & SDL_WINDOW_MINIMIZED) != 0;
    s.maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
    s.occluded = (flags & SDL_WINDOW_OCCLUDED) != 0;
    s.borderless = (flags & SDL_WINDOW_BORDERLESS) != 0;
    s.resizable = (flags & SDL_WINDOW_RESIZABLE) != 0;
    s.customChrome = w->chromeEnabled;
    s.textInputActive = SDL_TextInputActive(win);
    const HdrPayload hdr = windowHdr(win);
    s.hdrEnabled = hdr.enabled;
    s.sdrWhiteLevel = hdr.sdrWhiteLevel;
    s.hdrHeadroom = hdr.hdrHeadroom;
    return s;
}

Result<NativeWindowHandle> Sdl3Backend::nativeHandle(WindowId window) const {
    const Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    const SDL_PropertiesID p = SDL_GetWindowProperties(w->window);
    NativeWindowHandle h;
    h.platform = platform_;
    switch (platform_) {
    case NativePlatform::Win32:
        h.hwnd = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
        h.hinstance = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_WIN32_INSTANCE_POINTER, nullptr);
        break;
    case NativePlatform::X11:
        h.display = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
        h.x11Window = static_cast<std::uint64_t>(SDL_GetNumberProperty(p, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
        break;
    case NativePlatform::Wayland:
        h.display = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr);
        h.surface = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr);
        break;
    case NativePlatform::Cocoa: h.window = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr); break;
    case NativePlatform::UIKit: h.window = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, nullptr); break;
    case NativePlatform::Android: h.window = SDL_GetPointerProperty(p, SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER, nullptr); break;
    default: break;
    }
    return h;
}

Status Sdl3Backend::setWindowTitle(WindowId window, std::string_view title) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return boolStatus(SDL_SetWindowTitle(w->window, std::string(title).c_str()));
}

Status Sdl3Backend::setWindowPosition(WindowId window, Point2D position) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return capabilityStatus(SDL_SetWindowPosition(w->window, position.x, position.y));
}

Status Sdl3Backend::setWindowSize(WindowId window, Extent2D size) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return boolStatus(SDL_SetWindowSize(w->window, static_cast<int>(size.width), static_cast<int>(size.height)));
}

Status Sdl3Backend::setWindowSizeLimits(WindowId window, Extent2D minSize, Extent2D maxSize) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    if (!maxSize.isEmpty() && !minSize.isEmpty() && (minSize.width > maxSize.width || minSize.height > maxSize.height)) {
        return Status(StatusCode::InvalidArgument, "Minimum size larger than maximum size");
    }
    if (!SDL_SetWindowMinimumSize(w->window, static_cast<int>(minSize.width), static_cast<int>(minSize.height))) return sdlError();
    return boolStatus(SDL_SetWindowMaximumSize(w->window, static_cast<int>(maxSize.width), static_cast<int>(maxSize.height)));
}

Status Sdl3Backend::applyMode(Sdl3Window& w, WindowMode mode, const DisplayMode* exclusive) {
    CYSLYN_TRACE_SCOPE("CySlyn.SDL3.applyMode");
    SDL_Window* win = w.window;
    switch (mode) {
    case WindowMode::Windowed:
        if (!SDL_SetWindowFullscreen(win, false)) return sdlError();
        break;
    case WindowMode::BorderlessFullscreen:
        if (!SDL_SetWindowFullscreenMode(win, nullptr)) return sdlError();
        if (!SDL_SetWindowFullscreen(win, true)) return sdlError();
        break;
    case WindowMode::ExclusiveFullscreen: {
        SDL_DisplayID display = SDL_GetDisplayForWindow(win);
        if (!display) display = SDL_GetPrimaryDisplay();
        const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(display);
        if (!desktop) return sdlError();
        const bool explicitSize = exclusive && !exclusive->size.isEmpty();
        const int width = explicitSize ? static_cast<int>(exclusive->size.width) : desktop->w;
        const int height = explicitSize ? static_cast<int>(exclusive->size.height) : desktop->h;
        const float hz = exclusive ? static_cast<float>(exclusive->refreshRateMilliHz) / 1000.0f : 0.0f;
        SDL_DisplayMode closest{};
        if (!SDL_GetClosestFullscreenDisplayMode(display, width, height, hz, true, &closest)) {
            return sdlError(StatusCode::NotSupported);
        }
        if (explicitSize && (closest.w != width || closest.h != height)) {
            return Status(StatusCode::NotSupported, "Requested exclusive fullscreen resolution is not supported by the monitor");
        }
        if (!SDL_SetWindowFullscreenMode(win, &closest)) return sdlError();
        if (!SDL_SetWindowFullscreen(win, true)) return sdlError();
        break;
    }
    }
    SDL_SyncWindow(win);
    return Status::ok();
}

Status Sdl3Backend::setWindowMode(WindowId window, WindowMode mode, const DisplayMode* exclusiveMode) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return applyMode(*w, mode, exclusiveMode);
}

Status Sdl3Backend::setWindowBordered(WindowId window, bool bordered) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return boolStatus(SDL_SetWindowBordered(w->window, bordered));
}

Status Sdl3Backend::setWindowResizable(WindowId window, bool resizable) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return boolStatus(SDL_SetWindowResizable(w->window, resizable));
}

Status Sdl3Backend::setWindowAlwaysOnTop(WindowId window, bool onTop) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return capabilityStatus(SDL_SetWindowAlwaysOnTop(w->window, onTop));
}

Status Sdl3Backend::setWindowOpacity(WindowId window, float opacity) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return capabilityStatus(SDL_SetWindowOpacity(w->window, opacity));
}

Status Sdl3Backend::setWindowIcon(WindowId window, const std::uint8_t* rgba, Extent2D size) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    SDL_Surface* surface = surfaceFromRgba(rgba, size);
    if (!surface) return sdlError();
    const bool ok = SDL_SetWindowIcon(w->window, surface);
    SDL_DestroySurface(surface);
    return capabilityStatus(ok);
}

Status Sdl3Backend::showWindow(WindowId window) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return boolStatus(SDL_ShowWindow(w->window));
}

Status Sdl3Backend::hideWindow(WindowId window) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return boolStatus(SDL_HideWindow(w->window));
}

Status Sdl3Backend::raiseWindow(WindowId window) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return boolStatus(SDL_RaiseWindow(w->window));
}

Status Sdl3Backend::minimizeWindow(WindowId window) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return boolStatus(SDL_MinimizeWindow(w->window));
}

Status Sdl3Backend::maximizeWindow(WindowId window) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    if ((SDL_GetWindowFlags(w->window) & SDL_WINDOW_FULLSCREEN) != 0) {
        return Status(StatusCode::InvalidState, "Cannot maximize a fullscreen window");
    }
    return boolStatus(SDL_MaximizeWindow(w->window));
}

Status Sdl3Backend::restoreWindow(WindowId window) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return boolStatus(SDL_RestoreWindow(w->window));
}

Status Sdl3Backend::flashWindow(WindowId window, bool untilFocused) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return capabilityStatus(SDL_FlashWindow(w->window, untilFocused ? SDL_FLASH_UNTIL_FOCUSED : SDL_FLASH_BRIEFLY));
}

Status Sdl3Backend::setCustomChrome(WindowId window, const CustomChromeDesc& chrome) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    w->chrome = chrome;
    w->hitTest = nullptr;
    w->hitTestUser = nullptr;
    w->chromeEnabled = true;
    SDL_SetWindowBordered(w->window, false);
    return capabilityStatus(SDL_SetWindowHitTest(w->window, &Sdl3Backend::hitTestTrampoline, w));
}

Status Sdl3Backend::setHitTestCallback(WindowId window, HitTestCallback callback, void* user) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    w->hitTest = callback;
    w->hitTestUser = user;
    w->chromeEnabled = callback != nullptr;
    return capabilityStatus(SDL_SetWindowHitTest(w->window, callback ? &Sdl3Backend::hitTestTrampoline : nullptr, callback ? w : nullptr));
}

// --- Cursor -----------------------------------------------------------------------------------------
Status Sdl3Backend::applyCursorMode(Sdl3Window& w) {
    const bool relative = w.cursorMode == CursorMode::LockedRelative;
    const bool confined = w.cursorMode == CursorMode::Confined;
    if (!SDL_SetWindowRelativeMouseMode(w.window, relative)) return sdlError(StatusCode::NotSupported);
    if (!relative && !SDL_SetWindowMouseGrab(w.window, confined)) return sdlError(StatusCode::NotSupported);
    if (confined && w.hasConfineRect) {
        const SDL_Rect r{w.confineRect.x, w.confineRect.y, static_cast<int>(w.confineRect.width), static_cast<int>(w.confineRect.height)};
        if (!SDL_SetWindowMouseRect(w.window, &r)) return sdlError(StatusCode::NotSupported);
    } else {
        SDL_SetWindowMouseRect(w.window, nullptr);
    }
    onFocusChanged();
    return Status::ok();
}

void Sdl3Backend::onFocusChanged() {
    // CursorMode::Hidden is per window, SDL's cursor visibility is global: follow the keyboard focus.
    SDL_Window* focus = SDL_GetKeyboardFocus();
    bool hide = false;
    if (focus) {
        const Sdl3Window* w = find(WindowId{SDL_GetWindowID(focus)});
        hide = w && w->cursorMode == CursorMode::Hidden;
    }
    if (hide && !cursorHidden_) {
        SDL_HideCursor();
        cursorHidden_ = true;
    } else if (!hide && cursorHidden_) {
        SDL_ShowCursor();
        cursorHidden_ = false;
    }
}

Status Sdl3Backend::setCursorMode(WindowId window, CursorMode mode) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    const CursorMode previous = w->cursorMode;
    w->cursorMode = mode;
    const Status s = applyCursorMode(*w);
    if (!s) {
        w->cursorMode = previous;
        applyCursorMode(*w);
    }
    return s;
}

Result<CursorMode> Sdl3Backend::cursorMode(WindowId window) const {
    const Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return w->cursorMode;
}

Status Sdl3Backend::setConfineRect(WindowId window, const Rect* rect) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    w->hasConfineRect = rect != nullptr;
    if (rect) w->confineRect = *rect;
    return applyCursorMode(*w);
}

Status Sdl3Backend::warpMouse(WindowId window, float x, float y) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    SDL_WarpMouseInWindow(w->window, x, y);
    return Status::ok();
}

Result<CursorId> Sdl3Backend::createSystemCursor(SystemCursor cursor) {
    SDL_Cursor* c = SDL_CreateSystemCursor(static_cast<SDL_SystemCursor>(cursor));
    if (!c) return sdlError(StatusCode::NotSupported);
    const CursorId id{nextCursorId_++};
    cursors_.emplace(id.value, c);
    return id;
}

Result<CursorId> Sdl3Backend::createCustomCursor(const CustomCursorDesc& desc) {
    SDL_Surface* surface = surfaceFromRgba(desc.pixels, desc.size);
    if (!surface) return sdlError();
    SDL_Cursor* c = SDL_CreateColorCursor(surface, desc.hotspot.x, desc.hotspot.y);
    SDL_DestroySurface(surface);
    if (!c) return sdlError(StatusCode::NotSupported);
    const CursorId id{nextCursorId_++};
    cursors_.emplace(id.value, c);
    return id;
}

Status Sdl3Backend::setCursor(CursorId cursor) {
    if (!cursor.isValid()) return boolStatus(SDL_SetCursor(SDL_GetDefaultCursor()));
    auto it = cursors_.find(cursor.value);
    if (it == cursors_.end()) return Status(StatusCode::NotFound, "Unknown CursorId");
    return boolStatus(SDL_SetCursor(it->second));
}

Status Sdl3Backend::destroyCursor(CursorId cursor) {
    auto it = cursors_.find(cursor.value);
    if (it == cursors_.end()) return Status(StatusCode::NotFound, "Unknown CursorId");
    if (SDL_GetCursor() == it->second) SDL_SetCursor(SDL_GetDefaultCursor());
    SDL_DestroyCursor(it->second);
    cursors_.erase(it);
    return Status::ok();
}

// --- Keyboard ---------------------------------------------------------------------------------------
Result<std::string> Sdl3Backend::localizedKeyName(Scancode code) const {
    const SDL_Keycode key = SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(code), SDL_KMOD_NONE, false);
    const char* name = key != SDLK_UNKNOWN ? SDL_GetKeyName(key) : nullptr;
    if (name && *name) return std::string(name);
    return std::string(scancodeName(code));
}

Keycode Sdl3Backend::keycodeFromScancode(Scancode code, KeyMod mods) const {
    return SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(code), static_cast<SDL_Keymod>(mods), false);
}

Scancode Sdl3Backend::scancodeFromKeycode(Keycode key) const {
    return static_cast<Scancode>(SDL_GetScancodeFromKey(key, nullptr));
}

Status Sdl3Backend::startTextInput(WindowId window) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return capabilityStatus(SDL_StartTextInput(w->window)); // IME needs zwp_text_input_v3 on Wayland
}

Status Sdl3Backend::stopTextInput(WindowId window) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    return capabilityStatus(SDL_StopTextInput(w->window));
}

Status Sdl3Backend::setTextInputArea(WindowId window, const Rect& area, std::int32_t cursorOffset) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    const SDL_Rect r{area.x, area.y, static_cast<int>(area.width), static_cast<int>(area.height)};
    return capabilityStatus(SDL_SetTextInputArea(w->window, &r, cursorOffset));
}

bool Sdl3Backend::hasScreenKeyboardSupport() const { return SDL_HasScreenKeyboardSupport(); }

// --- Power / system ---------------------------------------------------------------------------------
PowerInfo Sdl3Backend::powerInfo() const {
    int seconds = -1;
    int percent = -1;
    PowerInfo info;
    switch (SDL_GetPowerInfo(&seconds, &percent)) {
    case SDL_POWERSTATE_ON_BATTERY: info.source = PowerSource::OnBattery; break;
    case SDL_POWERSTATE_NO_BATTERY: info.source = PowerSource::NoBattery; break;
    case SDL_POWERSTATE_CHARGING: info.source = PowerSource::Charging; break;
    case SDL_POWERSTATE_CHARGED: info.source = PowerSource::Charged; break;
    default: info.source = PowerSource::Unknown; break;
    }
    info.secondsLeft = seconds;
    info.percent = percent;
    return info;
}

Status Sdl3Backend::setKeepScreenAwake(bool awake) { return boolStatus(awake ? SDL_DisableScreenSaver() : SDL_EnableScreenSaver()); }
bool Sdl3Backend::keepScreenAwake() const { return !SDL_ScreenSaverEnabled(); }

SystemTheme Sdl3Backend::systemTheme() const {
    switch (SDL_GetSystemTheme()) {
    case SDL_SYSTEM_THEME_LIGHT: return SystemTheme::Light;
    case SDL_SYSTEM_THEME_DARK: return SystemTheme::Dark;
    default: return SystemTheme::Unknown;
    }
}

// --- Clipboard / dialogs ----------------------------------------------------------------------------
Status Sdl3Backend::setClipboardText(std::string_view text) { return boolStatus(SDL_SetClipboardText(std::string(text).c_str())); }

Result<std::string> Sdl3Backend::clipboardText() {
    char* text = SDL_GetClipboardText();
    if (!text) return sdlError();
    std::string out(text);
    SDL_free(text);
    return out;
}

bool Sdl3Backend::hasClipboardText() { return SDL_HasClipboardText(); }

Status Sdl3Backend::setPrimarySelectionText(std::string_view text) {
    return boolStatus(SDL_SetPrimarySelectionText(std::string(text).c_str()));
}

Result<std::string> Sdl3Backend::primarySelectionText() {
    char* text = SDL_GetPrimarySelectionText();
    if (!text) return sdlError(StatusCode::NotSupported);
    std::string out(text);
    SDL_free(text);
    return out;
}

Result<std::uint64_t> Sdl3Backend::showFileDialog(const FileDialogDesc& desc) {
    CYSLYN_TRACE_SCOPE("CySlyn.SDL3.showFileDialog");
    SDL_Window* parent = nullptr;
    if (desc.parent.isValid()) {
        const Sdl3Window* w = find(desc.parent);
        if (!w) return Status(StatusCode::NotFound, "Unknown parent window");
        parent = w->window;
    }
    auto request = std::make_unique<DialogRequest>();
    request->hub = dialogs_;
    request->id = nextDialogId_++;
    for (const FileFilter& f : desc.filters) {
        request->names.push_back(f.name);
        request->patterns.push_back(f.pattern);
    }
    // Pointers into the request's own strings stay valid until the callback deletes the request.
    for (std::size_t i = 0; i < request->names.size(); ++i) {
        request->filters.push_back({request->names[i].c_str(), request->patterns[i].c_str()});
    }
    SDL_FileDialogType type = SDL_FILEDIALOG_OPENFILE;
    if (desc.kind == FileDialogKind::SaveFile) type = SDL_FILEDIALOG_SAVEFILE;
    if (desc.kind == FileDialogKind::OpenFolder) type = SDL_FILEDIALOG_OPENFOLDER;

    const SDL_PropertiesID props = SDL_CreateProperties();
    if (!request->filters.empty() && desc.kind != FileDialogKind::OpenFolder) {
        SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, request->filters.data());
        SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, static_cast<Sint64>(request->filters.size()));
    }
    if (parent) SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, parent);
    if (!desc.defaultLocation.empty()) SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, desc.defaultLocation.c_str());
    if (!desc.title.empty()) SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, desc.title.c_str());
    if (!desc.acceptLabel.empty()) SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_ACCEPT_STRING, desc.acceptLabel.c_str());
    if (!desc.cancelLabel.empty()) SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_CANCEL_STRING, desc.cancelLabel.c_str());
    SDL_SetBooleanProperty(props, SDL_PROP_FILE_DIALOG_MANY_BOOLEAN, desc.allowMultiple);
    const std::uint64_t id = request->id;
    SDL_ShowFileDialogWithProperties(type, &dialogCallback, request.release(), props); // callback owns the request
    SDL_DestroyProperties(props);
    return id;
}

bool Sdl3Backend::flushDialogs(EventQueue& queue) {
    {
        std::lock_guard lock(dialogs_->mutex);
        for (DialogHub::Completed& c : dialogs_->completed) answers_.push_back(std::move(c));
        dialogs_->completed.clear();
    }
    for (; !answers_.empty(); answers_.pop_front()) {
        DialogHub::Completed& c = answers_.front();
        OsEvent e;
        e.type = OsEventType::FileDialogResult;
        e.timestampNs = SDL_GetTicksNS();
        e.dialog.requestId = c.requestId;
        e.dialog.status = c.status;
        e.dialog.filterIndex = c.filterIndex;
        e.dialog.count = static_cast<std::uint32_t>(c.paths.size());
        if (!c.announced) {
            if (!hasRoomFor(queue, 0)) return false;
            c.announced = queue.push(e);
        }
        e.type = OsEventType::FileDialogPath;
        for (; c.next < c.paths.size(); ++c.next) {
            if (!hasRoomFor(queue, c.paths[c.next].size())) return false;
            e.dialog.index = static_cast<std::uint32_t>(c.next);
            queue.pushWithText(e, c.paths[c.next], EventQueue::TextSlot::DialogPath);
        }
    }
    return true;
}

// --- Vulkan -----------------------------------------------------------------------------------------
Status Sdl3Backend::loadVulkanLibrary(const char* path) {
    if (!SDL_Vulkan_LoadLibrary(path)) return sdlError(StatusCode::NotSupported);
    ++vulkanLoads_;
    return Status::ok();
}

void Sdl3Backend::unloadVulkanLibrary() noexcept {
    if (vulkanLoads_ > 0) {
        SDL_Vulkan_UnloadLibrary();
        --vulkanLoads_;
    }
}

VulkanGetInstanceProcAddr Sdl3Backend::vulkanGetInstanceProcAddr() noexcept {
    return reinterpret_cast<VulkanGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
}

Result<std::span<const char* const>> Sdl3Backend::requiredVulkanInstanceExtensions() {
    if (vulkanLoads_ == 0) {
        bool vulkanWindow = false;
        for (const auto& [id, w] : windows_) vulkanWindow = vulkanWindow || (SDL_GetWindowFlags(w->window) & SDL_WINDOW_VULKAN) != 0;
        if (!vulkanWindow) {
            const Status s = loadVulkanLibrary(nullptr);
            if (!s) return s;
        }
    }
    Uint32 count = 0;
    const char* const* names = SDL_Vulkan_GetInstanceExtensions(&count);
    if (!names) return sdlError(StatusCode::NotSupported);
    return std::span<const char* const>(names, count);
}

Result<VulkanSurfaceHandle> Sdl3Backend::createVulkanSurface(WindowId window, VulkanInstanceHandle instance, const void* allocator) {
    Sdl3Window* w = find(window);
    if (!w) return unknownWindow();
    if ((SDL_GetWindowFlags(w->window) & SDL_WINDOW_VULKAN) == 0) {
        return Status(StatusCode::InvalidState, "Window was not created with SurfaceApi::Vulkan");
    }
    VkSurfaceKHR surface{};
    if (!SDL_Vulkan_CreateSurface(w->window, static_cast<VkInstance>(instance),
                                  static_cast<const struct VkAllocationCallbacks*>(allocator), &surface)) {
        return sdlError();
    }
    return toSurfaceHandle(surface);
}

void Sdl3Backend::destroyVulkanSurface(VulkanInstanceHandle instance, VulkanSurfaceHandle surface, const void* allocator) noexcept {
    SDL_Vulkan_DestroySurface(static_cast<VkInstance>(instance), fromSurfaceHandle(surface),
                              static_cast<const struct VkAllocationCallbacks*>(allocator));
}

bool Sdl3Backend::vulkanPresentationSupport(VulkanInstanceHandle instance, VulkanPhysicalDeviceHandle device, std::uint32_t family) {
    return SDL_Vulkan_GetPresentationSupport(static_cast<VkInstance>(instance), static_cast<VkPhysicalDevice>(device), family);
}

} // namespace sdl3
} // namespace cyslyn::detail

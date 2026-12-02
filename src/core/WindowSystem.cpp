// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#include "Backend.h"
#include "Trace.h"

#include <cstdlib>
#include <string>

namespace cyslyn {

namespace {

std::string environmentValue(const char* name) {
#if defined(_MSC_VER)
    char* buffer = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&buffer, &length, name) != 0 || buffer == nullptr) return {};
    std::string value(buffer);
    std::free(buffer);
    return value;
#else
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
#endif
}

BackendKind resolveAuto() {
    const std::string forced = environmentValue("CYSLYN_BACKEND");
    if (detail::equalsIgnoreCase(forced, "null") || detail::equalsIgnoreCase(forced, "headless")) return BackendKind::Null;
    if (detail::equalsIgnoreCase(forced, "sdl3")) return BackendKind::Sdl3;
#if CYSLYN_HAS_SDL3
    return BackendKind::Sdl3;
#else
    return BackendKind::Null;
#endif
}

} // namespace

bool WindowSystem::isBackendAvailable(BackendKind kind) noexcept {
    switch (kind) {
    case BackendKind::Auto:
    case BackendKind::Null: return true;
    case BackendKind::Sdl3:
#if CYSLYN_HAS_SDL3
        return true;
#else
        return false;
#endif
    }
    return false;
}

Result<std::unique_ptr<WindowSystem>> WindowSystem::create(const WindowSystemDesc& desc) {
    CYSLYN_TRACE_SCOPE("CySlyn.WindowSystem.create");
    const BackendKind kind = desc.backend == BackendKind::Auto ? resolveAuto() : desc.backend;
    std::unique_ptr<detail::Backend> backend;
    if (kind == BackendKind::Null) {
        backend = detail::createNullBackend(desc);
    } else {
#if CYSLYN_HAS_SDL3
        auto created = detail::createSdl3Backend(desc);
        if (!created) return created.status();
        backend = std::move(created.value());
#else
        return Status(StatusCode::BackendUnavailable, "CySlyn was built without SDL3 (CYSLYN_WITH_SDL3=OFF)");
#endif
    }
    if (!backend) return Status(StatusCode::OutOfMemory, "Backend allocation failed");
    return std::unique_ptr<WindowSystem>(new WindowSystem(std::move(backend)));
}

WindowSystem::WindowSystem(std::unique_ptr<detail::Backend> backend) noexcept : backend_(std::move(backend)) {}
WindowSystem::~WindowSystem() {
    CYSLYN_TRACE_SCOPE("CySlyn.WindowSystem.destroy");
    backend_.reset();
}

BackendKind WindowSystem::backend() const noexcept { return backend_->kind(); }
const char* WindowSystem::backendName() const noexcept { return backend_->name(); }
NativePlatform WindowSystem::platform() const noexcept { return backend_->platform(); }

Status WindowSystem::pollEvents(EventQueue& queue) {
    CYSLYN_TRACE_SCOPE("CySlyn.WindowSystem.pollEvents");
    return backend_->pollEvents(queue);
}
Status WindowSystem::waitEvents(EventQueue& queue, std::uint32_t timeoutMs) {
    CYSLYN_TRACE_SCOPE("CySlyn.WindowSystem.waitEvents");
    return backend_->waitEvents(queue, timeoutMs);
}
void WindowSystem::wakeUp() noexcept { backend_->wakeUp(); }

std::vector<MonitorInfo> WindowSystem::monitors() const { return backend_->monitors(); }
Result<MonitorInfo> WindowSystem::monitorInfo(MonitorId monitor) const { return backend_->monitorInfo(monitor); }
MonitorId WindowSystem::primaryMonitor() const { return backend_->primaryMonitor(); }
Result<std::vector<DisplayMode>> WindowSystem::displayModes(MonitorId monitor) const { return backend_->displayModes(monitor); }
Result<DisplayMode> WindowSystem::closestDisplayMode(MonitorId monitor, Extent2D size, std::uint32_t milliHz) const {
    return backend_->closestDisplayMode(monitor, size, milliHz);
}

Result<WindowId> WindowSystem::createWindow(const WindowDesc& desc) {
    CYSLYN_TRACE_SCOPE("CySlyn.WindowSystem.createWindow");
    return backend_->createWindow(desc);
}
Status WindowSystem::destroyWindow(WindowId window) {
    CYSLYN_TRACE_SCOPE("CySlyn.WindowSystem.destroyWindow");
    return backend_->destroyWindow(window);
}
std::vector<WindowId> WindowSystem::windows() const { return backend_->windows(); }
Result<WindowState> WindowSystem::windowState(WindowId window) const { return backend_->windowState(window); }
Result<NativeWindowHandle> WindowSystem::nativeHandle(WindowId window) const { return backend_->nativeHandle(window); }
Status WindowSystem::setWindowTitle(WindowId window, std::string_view title) { return backend_->setWindowTitle(window, title); }
Status WindowSystem::setWindowPosition(WindowId window, Point2D position) { return backend_->setWindowPosition(window, position); }
Status WindowSystem::setWindowSize(WindowId window, Extent2D size) {
    CYSLYN_TRACE_SCOPE("CySlyn.WindowSystem.setWindowSize");
    if (size.isEmpty()) return Status(StatusCode::InvalidArgument, "Window size must be non-zero");
    return backend_->setWindowSize(window, size);
}
Status WindowSystem::setWindowSizeLimits(WindowId window, Extent2D minSize, Extent2D maxSize) {
    return backend_->setWindowSizeLimits(window, minSize, maxSize);
}
Status WindowSystem::setWindowMode(WindowId window, WindowMode mode, const DisplayMode* exclusiveMode) {
    CYSLYN_TRACE_SCOPE("CySlyn.WindowSystem.setWindowMode");
    return backend_->setWindowMode(window, mode, exclusiveMode);
}
Status WindowSystem::setWindowBordered(WindowId window, bool bordered) { return backend_->setWindowBordered(window, bordered); }
Status WindowSystem::setWindowResizable(WindowId window, bool resizable) { return backend_->setWindowResizable(window, resizable); }
Status WindowSystem::setWindowAlwaysOnTop(WindowId window, bool onTop) { return backend_->setWindowAlwaysOnTop(window, onTop); }
Status WindowSystem::setWindowOpacity(WindowId window, float opacity) {
    if (!(opacity >= 0.0f && opacity <= 1.0f)) return Status(StatusCode::InvalidArgument, "Opacity must be in [0, 1]");
    return backend_->setWindowOpacity(window, opacity);
}
Status WindowSystem::setWindowIcon(WindowId window, const std::uint8_t* rgba, Extent2D size) {
    if (!rgba || size.isEmpty()) return Status(StatusCode::InvalidArgument, "Icon pixels and size are required");
    return backend_->setWindowIcon(window, rgba, size);
}
Status WindowSystem::showWindow(WindowId window) { return backend_->showWindow(window); }
Status WindowSystem::hideWindow(WindowId window) { return backend_->hideWindow(window); }
Status WindowSystem::raiseWindow(WindowId window) { return backend_->raiseWindow(window); }
Status WindowSystem::minimizeWindow(WindowId window) { return backend_->minimizeWindow(window); }
Status WindowSystem::maximizeWindow(WindowId window) { return backend_->maximizeWindow(window); }
Status WindowSystem::restoreWindow(WindowId window) { return backend_->restoreWindow(window); }
Status WindowSystem::flashWindow(WindowId window, bool untilFocused) { return backend_->flashWindow(window, untilFocused); }
Status WindowSystem::setCustomChrome(WindowId window, const CustomChromeDesc& chrome) {
    if (chrome.clientRegionCount > CustomChromeDesc::kMaxClientRegions) {
        return Status(StatusCode::InvalidArgument, "Too many custom chrome client regions");
    }
    return backend_->setCustomChrome(window, chrome);
}
Status WindowSystem::setHitTestCallback(WindowId window, HitTestCallback callback, void* user) {
    return backend_->setHitTestCallback(window, callback, user);
}

Status WindowSystem::setCursorMode(WindowId window, CursorMode mode) { return backend_->setCursorMode(window, mode); }
Result<CursorMode> WindowSystem::cursorMode(WindowId window) const { return backend_->cursorMode(window); }
Status WindowSystem::setConfineRect(WindowId window, const Rect* rect) { return backend_->setConfineRect(window, rect); }
Status WindowSystem::warpMouse(WindowId window, float x, float y) { return backend_->warpMouse(window, x, y); }
Result<CursorId> WindowSystem::createSystemCursor(SystemCursor cursor) {
    if (cursor >= SystemCursor::Count) return Status(StatusCode::InvalidArgument, "Unknown system cursor");
    return backend_->createSystemCursor(cursor);
}
Result<CursorId> WindowSystem::createCustomCursor(const CustomCursorDesc& desc) {
    if (!desc.pixels || desc.size.isEmpty()) return Status(StatusCode::InvalidArgument, "Cursor pixels and size are required");
    if (desc.hotspot.x < 0 || desc.hotspot.y < 0 || static_cast<std::uint32_t>(desc.hotspot.x) >= desc.size.width ||
        static_cast<std::uint32_t>(desc.hotspot.y) >= desc.size.height) {
        return Status(StatusCode::InvalidArgument, "Cursor hotspot outside the image");
    }
    return backend_->createCustomCursor(desc);
}
Status WindowSystem::setCursor(CursorId cursor) { return backend_->setCursor(cursor); }
Status WindowSystem::destroyCursor(CursorId cursor) { return backend_->destroyCursor(cursor); }

Result<std::string> WindowSystem::localizedKeyName(Scancode code) const { return backend_->localizedKeyName(code); }
Keycode WindowSystem::keycodeFromScancode(Scancode code, KeyMod mods) const { return backend_->keycodeFromScancode(code, mods); }
Scancode WindowSystem::scancodeFromKeycode(Keycode key) const { return backend_->scancodeFromKeycode(key); }
Status WindowSystem::startTextInput(WindowId window) { return backend_->startTextInput(window); }
Status WindowSystem::stopTextInput(WindowId window) { return backend_->stopTextInput(window); }
Status WindowSystem::setTextInputArea(WindowId window, const Rect& area, std::int32_t cursorOffset) {
    return backend_->setTextInputArea(window, area, cursorOffset);
}
bool WindowSystem::hasScreenKeyboardSupport() const { return backend_->hasScreenKeyboardSupport(); }

PowerInfo WindowSystem::powerInfo() const { return backend_->powerInfo(); }
Status WindowSystem::setKeepScreenAwake(bool awake) { return backend_->setKeepScreenAwake(awake); }
bool WindowSystem::keepScreenAwake() const { return backend_->keepScreenAwake(); }
SystemTheme WindowSystem::systemTheme() const { return backend_->systemTheme(); }
HeadlessControl* WindowSystem::headless() noexcept { return backend_->headless(); }

// --- os/Clipboard.h, os/FileDialog.h ----------------------------------------------------------------
Status setClipboardText(WindowSystem& system, std::string_view utf8) {
    CYSLYN_TRACE_SCOPE("CySlyn.Clipboard.setText");
    return detail::WindowSystemAccess::backend(system).setClipboardText(utf8);
}
Result<std::string> clipboardText(WindowSystem& system) {
    CYSLYN_TRACE_SCOPE("CySlyn.Clipboard.text");
    return detail::WindowSystemAccess::backend(system).clipboardText();
}
bool hasClipboardText(WindowSystem& system) { return detail::WindowSystemAccess::backend(system).hasClipboardText(); }
Status setPrimarySelectionText(WindowSystem& system, std::string_view utf8) {
    return detail::WindowSystemAccess::backend(system).setPrimarySelectionText(utf8);
}
Result<std::string> primarySelectionText(WindowSystem& system) {
    return detail::WindowSystemAccess::backend(system).primarySelectionText();
}
Result<std::uint64_t> showFileDialog(WindowSystem& system, const FileDialogDesc& desc) {
    CYSLYN_TRACE_SCOPE("CySlyn.FileDialog.show");
    if (desc.kind == FileDialogKind::SaveFile && desc.allowMultiple) {
        return Status(StatusCode::InvalidArgument, "Save dialogs cannot select multiple files");
    }
    for (const FileFilter& filter : desc.filters) {
        if (filter.pattern.empty()) return Status(StatusCode::InvalidArgument, "Empty file filter pattern");
    }
    return detail::WindowSystemAccess::backend(system).showFileDialog(desc);
}

} // namespace cyslyn

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// Private backend interface. Never installed, never included by public headers.
#pragma once

#include <cyslyn/gpu/VulkanSurface.h>
#include <cyslyn/os/FileDialog.h>
#include <cyslyn/window/HeadlessControl.h>
#include <cyslyn/window/WindowSystem.h>

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace cyslyn::detail {

inline Status notSupported(const char* what = "Not supported by this backend") noexcept {
    return Status(StatusCode::NotSupported, what);
}

/// Whether `queue` can take one more event carrying `textBytes` of text without dropping or cutting anything.
/// Otherwise the backend keeps the event for the next poll. An empty arena takes any text: one larger than the whole
/// arena would block the events behind it for ever (it is cut and flagged OsEventFlags::TextTruncated).
inline bool hasRoomFor(const EventQueue& queue, std::size_t textBytes) noexcept {
    if (queue.size() >= queue.capacity()) return false;
    return queue.textUsed() == 0 || textBytes <= queue.textCapacity() - queue.textUsed();
}

class Backend {
public:
    virtual ~Backend() = default;

    [[nodiscard]] virtual BackendKind kind() const noexcept = 0;
    [[nodiscard]] virtual const char* name() const noexcept = 0;
    [[nodiscard]] virtual NativePlatform platform() const noexcept = 0;

    virtual Status pollEvents(EventQueue& queue) = 0;
    virtual Status waitEvents(EventQueue& queue, std::uint32_t timeoutMs) = 0;
    virtual void wakeUp() noexcept = 0;

    [[nodiscard]] virtual std::vector<MonitorInfo> monitors() const = 0;
    [[nodiscard]] virtual Result<MonitorInfo> monitorInfo(MonitorId monitor) const = 0;
    [[nodiscard]] virtual MonitorId primaryMonitor() const = 0;
    [[nodiscard]] virtual Result<std::vector<DisplayMode>> displayModes(MonitorId monitor) const = 0;
    [[nodiscard]] virtual Result<DisplayMode> closestDisplayMode(MonitorId monitor, Extent2D size, std::uint32_t milliHz) const = 0;

    [[nodiscard]] virtual Result<WindowId> createWindow(const WindowDesc& desc) = 0;
    virtual Status destroyWindow(WindowId window) = 0;
    [[nodiscard]] virtual std::vector<WindowId> windows() const = 0;
    [[nodiscard]] virtual Result<WindowState> windowState(WindowId window) const = 0;
    [[nodiscard]] virtual Result<NativeWindowHandle> nativeHandle(WindowId window) const = 0;
    virtual Status setWindowTitle(WindowId window, std::string_view title) = 0;
    virtual Status setWindowPosition(WindowId window, Point2D position) = 0;
    virtual Status setWindowSize(WindowId window, Extent2D size) = 0;
    virtual Status setWindowSizeLimits(WindowId window, Extent2D minSize, Extent2D maxSize) = 0;
    virtual Status setWindowMode(WindowId window, WindowMode mode, const DisplayMode* exclusiveMode) = 0;
    virtual Status setWindowBordered(WindowId window, bool bordered) = 0;
    virtual Status setWindowResizable(WindowId window, bool resizable) = 0;
    virtual Status setWindowAlwaysOnTop(WindowId window, bool onTop) = 0;
    virtual Status setWindowOpacity(WindowId window, float opacity) = 0;
    virtual Status setWindowIcon(WindowId window, const std::uint8_t* rgba, Extent2D size) = 0;
    virtual Status showWindow(WindowId window) = 0;
    virtual Status hideWindow(WindowId window) = 0;
    virtual Status raiseWindow(WindowId window) = 0;
    virtual Status minimizeWindow(WindowId window) = 0;
    virtual Status maximizeWindow(WindowId window) = 0;
    virtual Status restoreWindow(WindowId window) = 0;
    virtual Status flashWindow(WindowId window, bool untilFocused) = 0;
    virtual Status setCustomChrome(WindowId window, const CustomChromeDesc& chrome) = 0;
    virtual Status setHitTestCallback(WindowId window, HitTestCallback callback, void* user) = 0;

    virtual Status setCursorMode(WindowId window, CursorMode mode) = 0;
    [[nodiscard]] virtual Result<CursorMode> cursorMode(WindowId window) const = 0;
    virtual Status setConfineRect(WindowId window, const Rect* rect) = 0;
    virtual Status warpMouse(WindowId window, float x, float y) = 0;
    [[nodiscard]] virtual Result<CursorId> createSystemCursor(SystemCursor cursor) = 0;
    [[nodiscard]] virtual Result<CursorId> createCustomCursor(const CustomCursorDesc& desc) = 0;
    virtual Status setCursor(CursorId cursor) = 0;
    virtual Status destroyCursor(CursorId cursor) = 0;

    [[nodiscard]] virtual Result<std::string> localizedKeyName(Scancode code) const = 0;
    [[nodiscard]] virtual Keycode keycodeFromScancode(Scancode code, KeyMod mods) const = 0;
    [[nodiscard]] virtual Scancode scancodeFromKeycode(Keycode key) const = 0;
    virtual Status startTextInput(WindowId window) = 0;
    virtual Status stopTextInput(WindowId window) = 0;
    virtual Status setTextInputArea(WindowId window, const Rect& area, std::int32_t cursorOffset) = 0;
    [[nodiscard]] virtual bool hasScreenKeyboardSupport() const = 0;

    [[nodiscard]] virtual PowerInfo powerInfo() const = 0;
    virtual Status setKeepScreenAwake(bool awake) = 0;
    [[nodiscard]] virtual bool keepScreenAwake() const = 0;
    [[nodiscard]] virtual SystemTheme systemTheme() const = 0;

    // OS services
    virtual Status setClipboardText(std::string_view text) = 0;
    [[nodiscard]] virtual Result<std::string> clipboardText() = 0;
    [[nodiscard]] virtual bool hasClipboardText() = 0;
    virtual Status setPrimarySelectionText(std::string_view text) = 0;
    [[nodiscard]] virtual Result<std::string> primarySelectionText() = 0;
    [[nodiscard]] virtual Result<std::uint64_t> showFileDialog(const FileDialogDesc& desc) = 0;

    // Vulkan (CySlyn::VulkanSurface forwards here)
    virtual Status loadVulkanLibrary(const char* path) { (void)path; return notSupported("Vulkan is not available on this backend"); }
    virtual void unloadVulkanLibrary() noexcept {}
    [[nodiscard]] virtual VulkanGetInstanceProcAddr vulkanGetInstanceProcAddr() noexcept { return nullptr; }
    [[nodiscard]] virtual Result<std::span<const char* const>> requiredVulkanInstanceExtensions() {
        return notSupported("Vulkan is not available on this backend");
    }
    [[nodiscard]] virtual Result<VulkanSurfaceHandle> createVulkanSurface(WindowId, VulkanInstanceHandle, const void*) {
        return notSupported("Vulkan is not available on this backend");
    }
    virtual void destroyVulkanSurface(VulkanInstanceHandle, VulkanSurfaceHandle, const void*) noexcept {}
    [[nodiscard]] virtual bool vulkanPresentationSupport(VulkanInstanceHandle, VulkanPhysicalDeviceHandle, std::uint32_t) { return false; }

    [[nodiscard]] virtual HeadlessControl* headless() noexcept { return nullptr; }
};

struct WindowSystemAccess {
    static Backend& backend(WindowSystem& system) noexcept { return *system.backend_; }
};

std::unique_ptr<Backend> createNullBackend(const WindowSystemDesc& desc);
#if CYSLYN_HAS_SDL3
Result<std::unique_ptr<Backend>> createSdl3Backend(const WindowSystemDesc& desc);
#endif

/// Lower-case ASCII compare helper.
bool equalsIgnoreCase(std::string_view a, std::string_view b) noexcept;

} // namespace cyslyn::detail

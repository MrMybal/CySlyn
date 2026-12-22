// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// Private SDL3 backend. This is the ONLY place (with Sdl3*.cpp) where SDL3 headers are included.
#pragma once

#include "../../core/Backend.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <atomic>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cyslyn::detail::sdl3 {

struct Sdl3Window {
    SDL_Window* window = nullptr;
    WindowId id{};
    WindowId parent{};
    WindowFlags flags = WindowFlags::None;
    CursorMode cursorMode = CursorMode::Normal;
    bool hasConfineRect = false;
    Rect confineRect{};
    bool chromeEnabled = false;
    CustomChromeDesc chrome{};
    HitTestCallback hitTest = nullptr;
    void* hitTestUser = nullptr;
};

/// Shared between the backend and in-flight native dialogs (whose callbacks may fire on another thread,
/// possibly after the backend is gone).
struct DialogHub {
    struct Completed {
        std::uint64_t requestId = 0;
        StatusCode status = StatusCode::Ok;
        std::int32_t filterIndex = -1;
        std::vector<std::string> paths;
        bool announced = false; ///< FileDialogResult delivered; `next` is the first path that is not.
        std::size_t next = 0;
    };
    std::mutex mutex;
    std::vector<Completed> completed;
    Uint32 wakeEventType = 0;    ///< Ends waitEvents(). 0: no backend, or not any more.
    void* wakeTarget = nullptr;  ///< The backend that waits.
};

/// What SDL gives back to dialogCallback(), which deletes it. The filters point into its own strings.
struct DialogRequest {
    std::shared_ptr<DialogHub> hub;
    std::uint64_t id = 0;
    std::vector<std::string> names{};
    std::vector<std::string> patterns{};
    std::vector<SDL_DialogFileFilter> filters{};
};

/// SDL_DialogFileCallback of every file dialog. Any thread.
void SDLCALL dialogCallback(void* userdata, const char* const* filelist, int filter);

class Sdl3Backend final : public Backend {
public:
    explicit Sdl3Backend(const WindowSystemDesc& desc);
    ~Sdl3Backend() override;

    Status initialize();

    BackendKind kind() const noexcept override { return BackendKind::Sdl3; }
    const char* name() const noexcept override { return name_.c_str(); }
    NativePlatform platform() const noexcept override { return platform_; }

    Status pollEvents(EventQueue& queue) override;
    Status waitEvents(EventQueue& queue, std::uint32_t timeoutMs) override;
    void wakeUp() noexcept override;

    std::vector<MonitorInfo> monitors() const override;
    Result<MonitorInfo> monitorInfo(MonitorId monitor) const override;
    MonitorId primaryMonitor() const override;
    Result<std::vector<DisplayMode>> displayModes(MonitorId monitor) const override;
    Result<DisplayMode> closestDisplayMode(MonitorId monitor, Extent2D size, std::uint32_t milliHz) const override;

    Result<WindowId> createWindow(const WindowDesc& desc) override;
    Status destroyWindow(WindowId window) override;
    std::vector<WindowId> windows() const override;
    Result<WindowState> windowState(WindowId window) const override;
    Result<NativeWindowHandle> nativeHandle(WindowId window) const override;
    Status setWindowTitle(WindowId window, std::string_view title) override;
    Status setWindowPosition(WindowId window, Point2D position) override;
    Status setWindowSize(WindowId window, Extent2D size) override;
    Status setWindowSizeLimits(WindowId window, Extent2D minSize, Extent2D maxSize) override;
    Status setWindowMode(WindowId window, WindowMode mode, const DisplayMode* exclusiveMode) override;
    Status setWindowBordered(WindowId window, bool bordered) override;
    Status setWindowResizable(WindowId window, bool resizable) override;
    Status setWindowAlwaysOnTop(WindowId window, bool onTop) override;
    Status setWindowOpacity(WindowId window, float opacity) override;
    Status setWindowIcon(WindowId window, const std::uint8_t* rgba, Extent2D size) override;
    Status showWindow(WindowId window) override;
    Status hideWindow(WindowId window) override;
    Status raiseWindow(WindowId window) override;
    Status minimizeWindow(WindowId window) override;
    Status maximizeWindow(WindowId window) override;
    Status restoreWindow(WindowId window) override;
    Status flashWindow(WindowId window, bool untilFocused) override;
    Status setCustomChrome(WindowId window, const CustomChromeDesc& chrome) override;
    Status setHitTestCallback(WindowId window, HitTestCallback callback, void* user) override;

    Status setCursorMode(WindowId window, CursorMode mode) override;
    Result<CursorMode> cursorMode(WindowId window) const override;
    Status setConfineRect(WindowId window, const Rect* rect) override;
    Status warpMouse(WindowId window, float x, float y) override;
    Result<CursorId> createSystemCursor(SystemCursor cursor) override;
    Result<CursorId> createCustomCursor(const CustomCursorDesc& desc) override;
    Status setCursor(CursorId cursor) override;
    Status destroyCursor(CursorId cursor) override;

    Result<std::string> localizedKeyName(Scancode code) const override;
    Keycode keycodeFromScancode(Scancode code, KeyMod mods) const override;
    Scancode scancodeFromKeycode(Keycode key) const override;
    Status startTextInput(WindowId window) override;
    Status stopTextInput(WindowId window) override;
    Status setTextInputArea(WindowId window, const Rect& area, std::int32_t cursorOffset) override;
    bool hasScreenKeyboardSupport() const override;

    PowerInfo powerInfo() const override;
    Status setKeepScreenAwake(bool awake) override;
    bool keepScreenAwake() const override;
    SystemTheme systemTheme() const override;

    Status setClipboardText(std::string_view text) override;
    Result<std::string> clipboardText() override;
    bool hasClipboardText() override;
    Status setPrimarySelectionText(std::string_view text) override;
    Result<std::string> primarySelectionText() override;
    Result<std::uint64_t> showFileDialog(const FileDialogDesc& desc) override;

    Status loadVulkanLibrary(const char* path) override;
    void unloadVulkanLibrary() noexcept override;
    VulkanGetInstanceProcAddr vulkanGetInstanceProcAddr() noexcept override;
    Result<std::span<const char* const>> requiredVulkanInstanceExtensions() override;
    Result<VulkanSurfaceHandle> createVulkanSurface(WindowId window, VulkanInstanceHandle instance, const void* allocator) override;
    void destroyVulkanSurface(VulkanInstanceHandle instance, VulkanSurfaceHandle surface, const void* allocator) noexcept override;
    bool vulkanPresentationSupport(VulkanInstanceHandle instance, VulkanPhysicalDeviceHandle device, std::uint32_t family) override;

    // --- used by Sdl3Events.cpp ----------------------------------------------------------------
    /// True for SDL event types CySlyn owns (consumed, translated or discarded). Everything else (joystick,
    /// gamepad, sensor, audio, camera, render, user events) belongs to other SDL clients such as CyPylor and is
    /// put back in the SDL queue, in order.
    bool owns(Uint32 type) const noexcept;
    /// Translates one owned SDL event into at most one OsEvent, for which the queue must have room.
    void translate(const SDL_Event& event, EventQueue& queue);
    void onFocusChanged();
    /// SDL reports HDR per window: is what this window sees different from what was last known of its monitor?
    bool isMonitorHdrNews(const HdrPayload& seen);
    static bool SDLCALL eventWatch(void* user, SDL_Event* event);
    const std::shared_ptr<DialogHub>& dialogHub() const noexcept { return dialogs_; } ///< Tests answer dialogs through it.
    static SDL_HitTestResult SDLCALL hitTestTrampoline(SDL_Window* window, const SDL_Point* point, void* data);

private:
    Sdl3Window* find(WindowId id) noexcept;
    const Sdl3Window* find(WindowId id) const noexcept;
    void destroyTree(WindowId window); ///< The windows it owns first, the latest one first.
    Status applyMode(Sdl3Window& w, WindowMode mode, const DisplayMode* exclusive);
    Status applyCursorMode(Sdl3Window& w);
    bool flushDialogs(EventQueue& queue); ///< false: the queue is full, the rest waits in answers_.
    MonitorInfo describeMonitor(SDL_DisplayID display) const;

    WindowSystemDesc desc_;
    std::string name_ = "sdl3";
    NativePlatform platform_ = NativePlatform::None;
    bool initialized_ = false;
    bool watchInstalled_ = false;
    std::atomic<bool> warnFrozen_{false}; ///< Development warning still to give: live resize without immediateCallback.
    std::map<std::uint32_t, std::unique_ptr<Sdl3Window>> windows_;
    std::map<SDL_DisplayID, HdrPayload> monitorHdr_; ///< Last state delivered, or found by the first window there.
    std::map<std::uint32_t, SDL_Cursor*> cursors_;
    std::uint32_t nextCursorId_ = 1;
    std::shared_ptr<DialogHub> dialogs_ = std::make_shared<DialogHub>();
    std::deque<DialogHub::Completed> answers_; ///< Dialogs being delivered, in order.
    std::uint64_t nextDialogId_ = 1;
    int vulkanLoads_ = 0;
    bool cursorHidden_ = false;
    std::vector<SDL_Event> scratch_;  ///< Preallocated pump buffer (no per-frame allocation).
    std::vector<SDL_Event> kept_;     ///< Put back in order: events of other SDL clients (CyPylor gamepads...) and overflow.
    Uint32 wakeEventType_ = 0;
    bool wakeSeen_ = false;   ///< A wake-up came and no waitEvents() has returned since.
    bool leftEvents_ = false; ///< The last poll left events in SDL's queue: waiting would return at once.
    bool ownsLiveFlag_ = false;
};

/// HDR state of a window and the monitor it is on.
HdrPayload windowHdr(SDL_Window* window) noexcept;

/// Windows only: DXGI 1.6 luminance (nits) and current HDR state of the output driving `hmonitor`. false if unavailable.
bool queryOutputLuminance(void* hmonitor, HdrCapabilities& hdr) noexcept;

DisplayMode toDisplayMode(const SDL_DisplayMode& mode) noexcept;
Status sdlError(StatusCode code = StatusCode::PlatformError) noexcept;

} // namespace cyslyn::detail::sdl3

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// SDL3 backend smoke test. Runs on SDL's "offscreen" driver by default (CI without a screen); set
// CYSLYN_TEST_VIDEO_DRIVER=windows|x11|wayland|cocoa to exercise a real desktop with hidden windows.
// Also proves the CyPylor cohabitation contract: refcounted subsystems and foreign events left untouched.
#include "TestHarness.h"

#include <cyslyn/CySlyn.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace cyslyn;

namespace {

std::string videoDriver() {
    const char* forced = std::getenv("CYSLYN_TEST_VIDEO_DRIVER");
    return forced && *forced ? forced : "offscreen";
}

bool realDesktop() {
    const std::string d = videoDriver();
    return d != "offscreen" && d != "dummy";
}

/// Desktops where every optional window feature must work (Wayland compositors may lack icon/opacity protocols).
bool strictDesktop() {
    const std::string d = videoDriver();
    return d == "windows" || d == "x11" || d == "cocoa";
}

/// Features a headless SDL driver or a minimal compositor legitimately lacks (icons, opacity, IME...): required on
/// Windows/X11/macOS, NotSupported tolerated elsewhere. Any other error code is always a failure.
#define CYSLYN_CHECK_DESKTOP(expr)                                                                    \
    do {                                                                                              \
        const ::cyslyn::Status cyslyn_desktop_ = (expr);                                              \
        if (strictDesktop()) {                                                                        \
            CYSLYN_CHECK_STATUS(cyslyn_desktop_);                                                     \
        } else {                                                                                      \
            CYSLYN_CHECK(cyslyn_desktop_.isOk() || cyslyn_desktop_.code() == StatusCode::NotSupported); \
        }                                                                                             \
    } while (0)

std::vector<OsEventType> drain(WindowSystem& ws, EventQueue& q) {
    q.clear();
    CYSLYN_CHECK_STATUS(ws.pollEvents(q));
    std::vector<OsEventType> types;
    for (const OsEvent& e : q.events()) types.push_back(e.type);
    return types;
}

bool contains(const std::vector<OsEventType>& v, OsEventType t) { return std::find(v.begin(), v.end(), t) != v.end(); }

/// X11/Wayland/macOS window managers apply fullscreen changes asynchronously: keep pumping until the OS reports
/// the expected mode (bounded), exactly like an engine waiting for WindowEnterFullscreen.
bool settleMode(WindowSystem& ws, EventQueue& q, WindowId window, bool (*expected)(WindowMode)) {
    for (int i = 0; i < 200; ++i) {
        drain(ws, q);
        if (expected(ws.windowState(window)->mode)) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

struct ImmediateLog {
    std::vector<OsEventType> types;
};

void onImmediate(const OsEvent& e, void* user) { static_cast<ImmediateLog*>(user)->types.push_back(e.type); }

void runSmoke(ImmediateLog& log) {
    WindowSystemDesc desc;
    desc.backend = BackendKind::Sdl3;
    desc.videoDriver = videoDriver();
    desc.appName = "CySlyn Sdl3Smoke";
    desc.appId = "org.cyngine.cyslyn.tests";
    desc.immediateCallback = &onImmediate;
    desc.immediateUser = &log;
    auto created = WindowSystem::create(desc);
    CYSLYN_CHECK_OK(created);
    WindowSystem& ws = *created.value();
    std::printf("    backend: %s\n", ws.backendName());
    CYSLYN_CHECK(ws.backend() == BackendKind::Sdl3);
    CYSLYN_CHECK(std::string(ws.backendName()).rfind("sdl3:", 0) == 0);
    CYSLYN_CHECK(ws.headless() == nullptr);

    // One SDL3 WindowSystem per process (global OS event queue).
    auto second = WindowSystem::create(desc);
    CYSLYN_CHECK(!second && second.status().code() == StatusCode::InvalidState);

    // Monitors / modes / HDR.
    const auto monitors = ws.monitors();
    CYSLYN_CHECK(!monitors.empty());
    const MonitorId primary = ws.primaryMonitor();
    CYSLYN_CHECK(primary.isValid());
    for (const MonitorInfo& m : monitors) {
        std::printf("    monitor %u '%s'%s %ux%u @ %.3f Hz, scale %.2f, density %.2f, HDR %s (SDR white %.0f nits, peak %.0f nits)\n",
                    m.id.value, m.name.c_str(), m.primary ? " [primary]" : "", m.currentMode.size.width,
                    m.currentMode.size.height, m.currentMode.refreshRateHz(), m.contentScale, m.desktopMode.pixelDensity,
                    m.hdr.hdrEnabled ? "on" : "off", m.hdr.sdrWhiteNits(), m.hdr.peakNits());
        CYSLYN_CHECK(m.bounds.width > 0 && m.bounds.height > 0);
        CYSLYN_CHECK(m.contentScale > 0.0f);
        auto info = ws.monitorInfo(m.id);
        CYSLYN_CHECK(info.isOk() && info->id == m.id);
        auto modes = ws.displayModes(m.id);
        CYSLYN_CHECK(modes.isOk() && !modes->empty());
    }
    CYSLYN_CHECK(ws.monitorInfo(MonitorId{0xFFFFFFF0u}).status().code() == StatusCode::NotFound);
    auto desktop = ws.closestDisplayMode(primary, {}, 0);
    CYSLYN_CHECK_OK(desktop);

    // Windows: hidden on real desktops so the test never steals focus.
    WindowDesc wd;
    wd.title = "CySlyn smoke \xC3\xA9";
    wd.size = {640, 360};
    wd.flags = WindowFlags::Resizable | WindowFlags::HighPixelDensity | (realDesktop() ? WindowFlags::Hidden : WindowFlags::None);
    auto a = ws.createWindow(wd);
    CYSLYN_CHECK_OK(a);
    wd.title = "CySlyn smoke tool";
    wd.size = {320, 240};
    wd.parent = *a;
    wd.flags = wd.flags | WindowFlags::CustomChrome;
    wd.chrome.captionHeight = 28;
    auto b = ws.createWindow(wd);
    CYSLYN_CHECK_OK(b);
    CYSLYN_CHECK(!(*a == *b));
    CYSLYN_CHECK_EQ(ws.windows().size(), 2u);
    EventQueue q;
    drain(ws, q);

    auto st = ws.windowState(*a);
    CYSLYN_CHECK_OK(st);
    CYSLYN_CHECK(st->logicalSize == (Extent2D{640, 360}));
    CYSLYN_CHECK(st->framebufferSize.width >= 640 && st->pixelDensity >= 1.0f);
    CYSLYN_CHECK(st->monitor.isValid() && st->mode == WindowMode::Windowed);
    CYSLYN_CHECK(ws.windowState(*b)->customChrome && ws.windowState(*b)->borderless);
    auto handle = ws.nativeHandle(*a);
    CYSLYN_CHECK_OK(handle);
    CYSLYN_CHECK(handle->platform == ws.platform());
    if (handle->platform == NativePlatform::Win32) CYSLYN_CHECK(handle->hwnd != nullptr && handle->hinstance != nullptr);

    CYSLYN_CHECK_STATUS(ws.setWindowTitle(*a, "Renamed"));
    CYSLYN_CHECK_STATUS(ws.setWindowSize(*a, {800, 450}));
    CYSLYN_CHECK_DESKTOP(ws.setWindowSizeLimits(*a, {200, 100}, {}));
    const Status moved = ws.setWindowPosition(*a, {40, 50});
    CYSLYN_CHECK(moved.isOk() || moved.code() == StatusCode::NotSupported); // offscreen/Wayland cannot position
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    auto types = drain(ws, q);
    CYSLYN_CHECK(ws.windowState(*a)->logicalSize == (Extent2D{800, 450}));
    if (!ws.windowState(*a)->visible) CYSLYN_CHECK_STATUS(ws.showWindow(*a));
    drain(ws, q);

    // Fullscreen modes (offscreen/dummy accept the requests; real desktops switch for real).
    CYSLYN_CHECK_STATUS(ws.setWindowMode(*a, WindowMode::BorderlessFullscreen));
    CYSLYN_CHECK(settleMode(ws, q, *a, [](WindowMode m) { return m == WindowMode::BorderlessFullscreen; }));
    // Exclusive modes belong to the monitor currently hosting the window (it may not be the primary one).
    auto hostDesktop = ws.closestDisplayMode(ws.windowState(*a)->monitor, {}, 0);
    CYSLYN_CHECK_OK(hostDesktop);
    const Status exclusive = ws.setWindowMode(*a, WindowMode::ExclusiveFullscreen, &hostDesktop.value());
    if (realDesktop()) {
        CYSLYN_CHECK_STATUS(exclusive); // a real monitor always lists its desktop mode
    } else {
        CYSLYN_CHECK(exclusive.isOk() || exclusive.code() == StatusCode::NotSupported); // offscreen lists no modes
    }
    CYSLYN_CHECK(settleMode(ws, q, *a, [](WindowMode m) { return m != WindowMode::Windowed; }));
    DisplayMode impossible;
    impossible.size = {16000, 9000};
    CYSLYN_CHECK(ws.setWindowMode(*a, WindowMode::ExclusiveFullscreen, &impossible).code() == StatusCode::NotSupported);
    CYSLYN_CHECK_STATUS(ws.setWindowMode(*a, WindowMode::Windowed));
    const bool leftFullscreen = settleMode(ws, q, *a, [](WindowMode m) { return m == WindowMode::Windowed; });
    if (strictDesktop() || !realDesktop()) {
        CYSLYN_CHECK(leftFullscreen);
    } else if (!leftFullscreen) {
        // Observed with WSLg's Weston: xdg_toplevel.unset_fullscreen is never honoured (X11 on the same host is fine).
        test::skip("compositor kept the window fullscreen after unset_fullscreen (compositor limitation)");
    }

    // Custom chrome / hit test, cursors.
    CustomChromeDesc chrome;
    chrome.captionHeight = 32;
    const Status chromed = ws.setCustomChrome(*b, chrome);
    if (realDesktop()) {
        CYSLYN_CHECK_STATUS(chromed);
    } else {
        CYSLYN_CHECK(chromed.isOk() || chromed.code() == StatusCode::NotSupported); // offscreen has no hit testing
    }
    auto pointer = ws.createSystemCursor(SystemCursor::Pointer);
    if (pointer) {
        CYSLYN_CHECK_DESKTOP(ws.setCursor(*pointer));
        CYSLYN_CHECK_DESKTOP(ws.setCursor(CursorId{}));
        CYSLYN_CHECK_STATUS(ws.destroyCursor(*pointer));
    }
    std::vector<std::uint8_t> pixels(16 * 16 * 4, 0xFF);
    auto custom = ws.createCustomCursor({pixels.data(), {16, 16}, {8, 8}});
    if (custom) CYSLYN_CHECK_STATUS(ws.destroyCursor(*custom));
    CYSLYN_CHECK_DESKTOP(ws.setWindowIcon(*a, pixels.data(), {16, 16}));
    for (CursorMode mode : {CursorMode::Hidden, CursorMode::Confined, CursorMode::LockedRelative, CursorMode::Normal}) {
        const Status s = ws.setCursorMode(*a, mode);
        CYSLYN_CHECK(s.isOk() || s.code() == StatusCode::NotSupported); // headless drivers may refuse mouse grabs
        if (s.isOk()) CYSLYN_CHECK(*ws.cursorMode(*a) == mode);
    }
    CYSLYN_CHECK(*ws.cursorMode(*a) == CursorMode::Normal);

    // Text input, clipboard.
    CYSLYN_CHECK_DESKTOP(ws.startTextInput(*a));
    CYSLYN_CHECK_DESKTOP(ws.setTextInputArea(*a, {10, 10, 100, 20}, 0));
    if (strictDesktop()) CYSLYN_CHECK(ws.windowState(*a)->textInputActive);
    CYSLYN_CHECK_DESKTOP(ws.stopTextInput(*a));
    CYSLYN_CHECK_STATUS(setClipboardText(ws, "CySlyn \xE2\x9C\x93"));
    auto clip = clipboardText(ws);
    CYSLYN_CHECK(clip.isOk() && *clip == "CySlyn \xE2\x9C\x93" && hasClipboardText(ws));
    const PowerInfo power = ws.powerInfo();
    (void)power;
    CYSLYN_CHECK_DESKTOP(ws.setKeepScreenAwake(true));
    if (strictDesktop()) CYSLYN_CHECK(ws.keepScreenAwake());
    (void)ws.systemTheme();

    // Raw OS events pushed into SDL are translated...
    drain(ws, q);
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.windowID = a->value;
    key.key.scancode = SDL_SCANCODE_W;
    key.key.key = SDLK_W;
    key.key.mod = SDL_KMOD_LSHIFT;
    key.key.down = true;
    SDL_Event text{};
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.windowID = a->value;
    text.text.text = "\xC3\xA9t\xC3\xA9";
    // ...while events owned by other SDL clients (CyPylor gamepads, user events) stay queued, in order.
    SDL_Event pad{};
    pad.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    pad.gbutton.which = 77;
    pad.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
    pad.gbutton.down = true;
    SDL_Event user{};
    user.type = SDL_EVENT_USER;
    user.user.code = 1234;
    SDL_Event motion{};
    motion.type = SDL_EVENT_MOUSE_MOTION;
    motion.motion.windowID = a->value;
    motion.motion.xrel = 3.5f;
    motion.motion.yrel = -1.0f;
    CYSLYN_CHECK(SDL_PushEvent(&key));
    CYSLYN_CHECK(SDL_PushEvent(&pad));
    CYSLYN_CHECK(SDL_PushEvent(&text));
    CYSLYN_CHECK(SDL_PushEvent(&user));
    CYSLYN_CHECK(SDL_PushEvent(&motion));
    q.clear();
    CYSLYN_CHECK_STATUS(ws.pollEvents(q));
    std::vector<const OsEvent*> mine;
    for (const OsEvent& e : q.events()) {
        if (e.type == OsEventType::KeyDown || e.type == OsEventType::TextInput || e.type == OsEventType::MouseMotion) mine.push_back(&e);
    }
    CYSLYN_CHECK(mine.size() >= 3);
    const OsEvent* k = mine[mine.size() - 3];
    CYSLYN_CHECK(k->type == OsEventType::KeyDown && k->key.scancode == Scancode::W && k->key.keycode == SDLK_W);
    CYSLYN_CHECK(hasAny(k->key.mods, KeyMod::LeftShift) && k->window == *a);
    CYSLYN_CHECK(mine[mine.size() - 2]->type == OsEventType::TextInput && q.text(mine[mine.size() - 2]->text.text) == "\xC3\xA9t\xC3\xA9");
    CYSLYN_CHECK(mine.back()->motion.dx == 3.5f && mine.back()->motion.dy == -1.0f);
    SDL_Event left[4];
    const int remaining = SDL_PeepEvents(left, 4, SDL_GETEVENT, SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_EVENT_USER);
    if (remaining != 2) {
        std::printf("    foreign events left: %d (", remaining);
        for (int i = 0; i < remaining; ++i) std::printf("0x%x ", left[i].type);
        std::printf(")\n");
    }
    CYSLYN_CHECK_EQ(remaining, 2);
    CYSLYN_CHECK(left[0].type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && left[0].gbutton.which == 77);
    CYSLYN_CHECK(left[1].type == SDL_EVENT_USER && left[1].user.code == 1234);

    // Queue overflow keeps SDL events for the next poll.
    for (int i = 0; i < 6; ++i) {
        SDL_Event wheel{};
        wheel.type = SDL_EVENT_MOUSE_WHEEL;
        wheel.wheel.windowID = a->value;
        wheel.wheel.y = static_cast<float>(i);
        wheel.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
        SDL_PushEvent(&wheel);
    }
    EventQueue small({4, 256});
    CYSLYN_CHECK_STATUS(ws.pollEvents(small));
    CYSLYN_CHECK(small.size() == 4 && small.droppedEvents() == 0);
    std::vector<float> wheels;
    for (const OsEvent& e : small.events()) {
        if (e.type == OsEventType::MouseWheel) wheels.push_back(e.wheel.dy);
    }
    small.clear();
    CYSLYN_CHECK_STATUS(ws.pollEvents(small));
    for (const OsEvent& e : small.events()) {
        if (e.type == OsEventType::MouseWheel) wheels.push_back(e.wheel.dy);
    }
    CYSLYN_CHECK(wheels.size() == 6);
    for (std::size_t i = 0; i < wheels.size(); ++i) CYSLYN_CHECK(wheels[i] == static_cast<float>(i));

    // Lifecycle events reach the immediate callback synchronously, then the queue.
    SDL_Event bg{};
    bg.type = SDL_EVENT_WILL_ENTER_BACKGROUND;
    SDL_PushEvent(&bg);
    CYSLYN_CHECK(std::find(log.types.begin(), log.types.end(), OsEventType::AppWillEnterBackground) != log.types.end());
    CYSLYN_CHECK(contains(drain(ws, q), OsEventType::AppWillEnterBackground));

    // waitEvents: timeout and cross-thread wake-up (the wake event itself is never forwarded).
    drain(ws, q);
    q.clear();
    const auto t0 = std::chrono::steady_clock::now();
    CYSLYN_CHECK_STATUS(ws.waitEvents(q, 30));
    CYSLYN_CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(5));
    std::thread waker([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        ws.wakeUp();
    });
    q.clear();
    const auto t1 = std::chrono::steady_clock::now();
    CYSLYN_CHECK_STATUS(ws.waitEvents(q, 20000));
    waker.join();
    CYSLYN_CHECK(std::chrono::steady_clock::now() - t1 < std::chrono::seconds(10));

    // Destroy + unknown ids.
    CYSLYN_CHECK_STATUS(ws.destroyWindow(*b));
    CYSLYN_CHECK(ws.destroyWindow(*b).code() == StatusCode::NotFound);
    CYSLYN_CHECK(ws.windowState(*b).status().code() == StatusCode::NotFound);
    types = drain(ws, q);
    CYSLYN_CHECK(contains(types, OsEventType::WindowDestroyed));
    FileDialogDesc broken;
    broken.parent = *b;
    CYSLYN_CHECK(showFileDialog(ws, broken).status().code() == StatusCode::NotFound); // validated before any native UI
}

} // namespace

void sdl3SmokeRegression() {
    // Simulate CyPylor::Sdl3Devices owning SDL first: CySlyn must only add/remove its own subsystem references.
    const bool pylorLike = SDL_InitSubSystem(SDL_INIT_EVENTS | SDL_INIT_SENSOR);
    CYSLYN_CHECK(pylorLike);
    ImmediateLog log;
    runSmoke(log);
    CYSLYN_CHECK(SDL_WasInit(SDL_INIT_VIDEO) == 0);           // CySlyn released video
    CYSLYN_CHECK(SDL_WasInit(SDL_INIT_EVENTS) != 0);          // ...but not the other client's subsystems
    CYSLYN_CHECK(SDL_WasInit(SDL_INIT_SENSOR) != 0);
    SDL_QuitSubSystem(SDL_INIT_EVENTS | SDL_INIT_SENSOR);

    // A new WindowSystem can be created after the previous one is gone.
    WindowSystemDesc desc;
    desc.backend = BackendKind::Sdl3;
    desc.videoDriver = videoDriver();
    auto again = WindowSystem::create(desc);
    CYSLYN_CHECK_OK(again);
    again.value().reset();
    CYSLYN_CHECK(SDL_WasInit(SDL_INIT_VIDEO) == 0);
}

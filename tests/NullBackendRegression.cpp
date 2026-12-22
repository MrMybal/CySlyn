// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// 100 % headless regression of the Null backend: lifecycle, multi-window, resize, DPI, HDR, fullscreen modes,
// cursor modes, layouts, text, mouse, touch, drag & drop, clipboard, file dialogs and the event queue contract.
#include "TestHarness.h"

#include <cyslyn/CySlyn.h>
#if CYSLYN_TEST_VULKAN_SURFACE
#include <cyslyn/gpu/VulkanSurface.h>
#endif

#include <algorithm>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace cyslyn;

namespace {

std::unique_ptr<WindowSystem> makeNull(const WindowSystemDesc& base = {}) {
    WindowSystemDesc desc = base;
    desc.backend = BackendKind::Null;
    auto created = WindowSystem::create(desc);
    CYSLYN_CHECK(created.isOk());
    return std::move(created.value());
}

std::vector<OsEventType> drainTypes(WindowSystem& ws, EventQueue& q) {
    q.clear();
    CYSLYN_CHECK_STATUS(ws.pollEvents(q));
    std::vector<OsEventType> types;
    for (const OsEvent& e : q.events()) types.push_back(e.type);
    return types;
}

bool contains(const std::vector<OsEventType>& v, OsEventType t) { return std::find(v.begin(), v.end(), t) != v.end(); }

const OsEvent* findEvent(const EventQueue& q, OsEventType t, WindowId w = {}) {
    for (const OsEvent& e : q.events()) {
        if (e.type == t && (!w.isValid() || e.window == w)) return &e;
    }
    return nullptr;
}

void backendSelection() {
    CYSLYN_CHECK(WindowSystem::isBackendAvailable(BackendKind::Null));
    auto ws = makeNull();
    CYSLYN_CHECK(ws->backend() == BackendKind::Null);
    CYSLYN_CHECK(std::string(ws->backendName()) == "null");
    CYSLYN_CHECK(ws->platform() == NativePlatform::Headless);
    CYSLYN_CHECK(ws->headless() != nullptr);
    // Several headless systems can coexist (one per test fixture / server shard).
    auto other = makeNull();
    CYSLYN_CHECK(other->headless() != ws->headless());
}

void monitorsAndModes() {
    auto ws = makeNull();
    HeadlessControl& h = *ws->headless();
    auto monitors = ws->monitors();
    CYSLYN_CHECK_EQ(monitors.size(), 1u);
    const MonitorId primary = ws->primaryMonitor();
    CYSLYN_CHECK(primary.isValid() && monitors[0].primary && monitors[0].id == primary);
    CYSLYN_CHECK_EQ(monitors[0].currentMode.refreshRateMilliHz, 60000u);
    auto modes = ws->displayModes(primary);
    CYSLYN_CHECK(modes.isOk() && modes->size() == 4);
    CYSLYN_CHECK((*modes)[0].refreshRateMilliHz == 144000u); // sorted: largest size, highest rate first
    auto closest = ws->closestDisplayMode(primary, {1920, 1080}, 144000);
    CYSLYN_CHECK(closest.isOk() && closest->refreshRateMilliHz == 144000u);
    auto desktopRate = ws->closestDisplayMode(primary, {1280, 720}, 0);
    CYSLYN_CHECK(desktopRate.isOk() && desktopRate->size == (Extent2D{1280, 720}));
    CYSLYN_CHECK(ws->displayModes(MonitorId{999}).status().code() == StatusCode::NotFound);

    // Second monitor: 4K 240 Hz, 150 % scale, HiDPI, HDR 1000 nits.
    MonitorInfo hdrMon;
    hdrMon.name = "Headless HDR";
    hdrMon.bounds = {1920, 0, 2560, 1440};
    hdrMon.desktopMode.size = {2560, 1440};
    hdrMon.desktopMode.refreshRateMilliHz = 240000;
    hdrMon.desktopMode.pixelDensity = 1.5f;
    hdrMon.contentScale = 1.5f;
    hdrMon.hdr = {true, 2.5f, 5.0f, 1000.0f, 600.0f, 0.05f};
    std::vector<DisplayMode> hdrModes(2);
    hdrModes[0].size = {3840, 2160};
    hdrModes[0].refreshRateMilliHz = 240000;
    hdrModes[0].pixelDensity = 1.0f;
    hdrModes[1].size = {2560, 1440};
    hdrModes[1].refreshRateMilliHz = 360000;
    const MonitorId second = h.addMonitor(hdrMon, hdrModes);
    EventQueue q;
    auto types = drainTypes(*ws, q);
    CYSLYN_CHECK(contains(types, OsEventType::MonitorAdded));
    CYSLYN_CHECK(findEvent(q, OsEventType::MonitorAdded)->monitor.monitor == second);
    auto info = ws->monitorInfo(second);
    CYSLYN_CHECK(info.isOk() && info->hdr.hdrEnabled && info->hdr.peakNits() == 1000.0f && !info->primary);
    CYSLYN_CHECK(info->hdr.sdrWhiteNits() == 200.0f);
    CYSLYN_CHECK_EQ(ws->monitors().size(), 2u);
    auto fast = ws->closestDisplayMode(second, {2560, 1440}, 360000);
    CYSLYN_CHECK(fast.isOk() && fast->refreshRateMilliHz == 360000u && fast->refreshRateHz() == 360.0f);

    // Monitor-level changes generate the matching events.
    MonitorInfo changed = *info;
    changed.hdr.hdrEnabled = false;
    changed.hdr.sdrWhiteLevel = 1.0f;
    changed.hdr.hdrHeadroom = 1.0f;
    changed.contentScale = 2.0f;
    changed.orientation = Orientation::Portrait;
    CYSLYN_CHECK_STATUS(h.updateMonitor(changed));
    types = drainTypes(*ws, q);
    CYSLYN_CHECK(contains(types, OsEventType::MonitorHdrChanged));
    CYSLYN_CHECK(contains(types, OsEventType::MonitorContentScaleChanged));
    CYSLYN_CHECK(contains(types, OsEventType::MonitorOrientationChanged));
    const OsEvent* hdrEvent = findEvent(q, OsEventType::MonitorHdrChanged);
    CYSLYN_CHECK(hdrEvent && !hdrEvent->hdr.enabled && hdrEvent->hdr.monitor == second);

    CYSLYN_CHECK_STATUS(h.removeMonitor(second));
    types = drainTypes(*ws, q);
    CYSLYN_CHECK(contains(types, OsEventType::MonitorRemoved));
    CYSLYN_CHECK(h.removeMonitor(primary).code() == StatusCode::InvalidState); // never zero monitors
}

void windowLifecycleAndMultiWindow() {
    auto ws = makeNull();
    EventQueue q;
    WindowDesc desc;
    desc.title = "Main";
    desc.size = {1280, 720};
    auto main = ws->createWindow(desc);
    CYSLYN_CHECK(main.isOk() && main->isValid());
    desc.title = "Tools";
    desc.size = {400, 800};
    desc.flags = WindowFlags::Resizable | WindowFlags::Utility;
    desc.parent = *main;
    auto tools = ws->createWindow(desc);
    CYSLYN_CHECK(tools.isOk() && !(*tools == *main));
    desc.flags = WindowFlags::Hidden;
    desc.parent = {};
    auto hidden = ws->createWindow(desc);
    CYSLYN_CHECK(hidden.isOk());
    CYSLYN_CHECK_EQ(ws->windows().size(), 3u);

    auto types = drainTypes(*ws, q);
    CYSLYN_CHECK(findEvent(q, OsEventType::WindowShown, *main) && findEvent(q, OsEventType::WindowShown, *tools));
    CYSLYN_CHECK(findEvent(q, OsEventType::WindowShown, *hidden) == nullptr);
    CYSLYN_CHECK(findEvent(q, OsEventType::WindowFocusLost, *main)); // tools took focus
    auto state = ws->windowState(*tools);
    CYSLYN_CHECK(state.isOk() && state->focused && state->visible && state->logicalSize == (Extent2D{400, 800}));
    CYSLYN_CHECK(!ws->windowState(*hidden)->visible);

    CYSLYN_CHECK_STATUS(ws->showWindow(*hidden));
    CYSLYN_CHECK_STATUS(ws->raiseWindow(*main));
    types = drainTypes(*ws, q);
    CYSLYN_CHECK(findEvent(q, OsEventType::WindowShown, *hidden));
    CYSLYN_CHECK(findEvent(q, OsEventType::WindowFocusGained, *main));
    CYSLYN_CHECK(ws->windowState(*main)->focused && !ws->windowState(*hidden)->focused);

    // Invalid arguments never crash and report NotFound / InvalidArgument.
    CYSLYN_CHECK(ws->windowState(WindowId{4242}).status().code() == StatusCode::NotFound);
    CYSLYN_CHECK(ws->setWindowSize(*main, {0, 10}).code() == StatusCode::InvalidArgument);
    CYSLYN_CHECK(ws->setWindowOpacity(*main, 2.0f).code() == StatusCode::InvalidArgument);
    WindowDesc empty;
    empty.size = {0, 0};
    CYSLYN_CHECK(ws->createWindow(empty).status().code() == StatusCode::InvalidArgument);
    WindowDesc vk;
    vk.surfaceApi = SurfaceApi::Vulkan;
    CYSLYN_CHECK(ws->createWindow(vk).status().code() == StatusCode::NotSupported);

    // Close request is reported, never acted upon; the last window close also requests quit.
    auto& h = *ws->headless();
    CYSLYN_CHECK_STATUS(h.simulateCloseRequest(*tools));
    types = drainTypes(*ws, q);
    CYSLYN_CHECK(contains(types, OsEventType::WindowCloseRequested) && !contains(types, OsEventType::QuitRequested));
    CYSLYN_CHECK(ws->windowState(*tools).isOk());
    CYSLYN_CHECK_STATUS(ws->destroyWindow(*tools));
    CYSLYN_CHECK_STATUS(ws->destroyWindow(*hidden));
    types = drainTypes(*ws, q);
    CYSLYN_CHECK(contains(types, OsEventType::WindowDestroyed));
    CYSLYN_CHECK(ws->destroyWindow(*tools).code() == StatusCode::NotFound);
    CYSLYN_CHECK_STATUS(h.simulateCloseRequest(*main));
    types = drainTypes(*ws, q);
    CYSLYN_CHECK(contains(types, OsEventType::QuitRequested));
    CYSLYN_CHECK_STATUS(ws->setWindowTitle(*main, "Renamed \xC3\xA9"));
}

void resizeDpiAndHdr() {
    auto ws = makeNull();
    auto& h = *ws->headless();
    EventQueue q;
    MonitorInfo retina;
    retina.name = "Headless Retina";
    retina.bounds = {1920, 0, 1440, 900};
    retina.desktopMode.size = {1440, 900};
    retina.desktopMode.refreshRateMilliHz = 120000;
    retina.desktopMode.pixelDensity = 2.0f;
    retina.contentScale = 2.0f;
    retina.hdr = {true, 3.0f, 4.0f, 0.0f, 0.0f, 0.0f};
    const MonitorId mon = h.addMonitor(retina);

    WindowDesc desc;
    desc.size = {800, 600};
    auto win = ws->createWindow(desc);
    CYSLYN_CHECK(win.isOk());
    auto st = ws->windowState(*win);
    CYSLYN_CHECK(st->framebufferSize == (Extent2D{800, 600}) && st->pixelDensity == 1.0f && !st->hdrEnabled);

    drainTypes(*ws, q);
    CYSLYN_CHECK_STATUS(h.simulateResize(*win, {1024, 768}));
    drainTypes(*ws, q);
    const OsEvent* resized = findEvent(q, OsEventType::WindowResized, *win);
    const OsEvent* pixels = findEvent(q, OsEventType::WindowPixelSizeChanged, *win);
    CYSLYN_CHECK(resized && resized->windowData.width == 1024u && resized->windowData.height == 768u);
    CYSLYN_CHECK(pixels && pixels->windowData.width == 1024u);

    // Dragging to the Retina HDR monitor: monitor, scale, framebuffer (2x) and HDR state change.
    CYSLYN_CHECK_STATUS(h.simulateMoveToMonitor(*win, mon));
    drainTypes(*ws, q);
    CYSLYN_CHECK(findEvent(q, OsEventType::WindowMonitorChanged, *win)->windowData.monitor == mon);
    CYSLYN_CHECK(findEvent(q, OsEventType::WindowDisplayScaleChanged, *win)->windowData.scale == 2.0f);
    pixels = findEvent(q, OsEventType::WindowPixelSizeChanged, *win);
    CYSLYN_CHECK(pixels && pixels->windowData.width == 2048u && pixels->windowData.height == 1536u);
    const OsEvent* hdr = findEvent(q, OsEventType::WindowHdrStateChanged, *win);
    CYSLYN_CHECK(hdr && hdr->hdr.enabled && hdr->hdr.sdrWhiteLevel == 3.0f && hdr->hdr.hdrHeadroom == 4.0f);
    st = ws->windowState(*win);
    CYSLYN_CHECK(st->logicalSize == (Extent2D{1024, 768}) && st->framebufferSize == (Extent2D{2048, 1536}));
    CYSLYN_CHECK(st->pixelDensity == 2.0f && st->displayScale == 2.0f && st->hdrEnabled && st->monitor == mon);

    // Explicit density change (OS scale slider) and moving by position across monitors.
    CYSLYN_CHECK_STATUS(h.simulatePixelDensity(*win, 1.25f));
    drainTypes(*ws, q);
    CYSLYN_CHECK(findEvent(q, OsEventType::WindowPixelSizeChanged, *win)->windowData.width == 1280u);
    CYSLYN_CHECK_STATUS(h.simulateMove(*win, {100, 100}));
    drainTypes(*ws, q);
    CYSLYN_CHECK(findEvent(q, OsEventType::WindowMoved, *win)->windowData.x == 100);
    CYSLYN_CHECK(findEvent(q, OsEventType::WindowMonitorChanged, *win)->windowData.monitor == ws->primaryMonitor());
    CYSLYN_CHECK(!ws->windowState(*win)->hdrEnabled);

    // Removing the hosting monitor moves windows to the primary.
    CYSLYN_CHECK_STATUS(h.simulateMoveToMonitor(*win, mon));
    CYSLYN_CHECK_STATUS(h.removeMonitor(mon));
    drainTypes(*ws, q);
    CYSLYN_CHECK(ws->windowState(*win)->monitor == ws->primaryMonitor());

    // Size limits clamp.
    CYSLYN_CHECK_STATUS(ws->setWindowSizeLimits(*win, {640, 480}, {1600, 1000}));
    CYSLYN_CHECK_STATUS(ws->setWindowSize(*win, {100, 100}));
    CYSLYN_CHECK(ws->windowState(*win)->logicalSize == (Extent2D{640, 480}));
    CYSLYN_CHECK(ws->setWindowSizeLimits(*win, {900, 900}, {800, 800}).code() == StatusCode::InvalidArgument);

    // Safe area / occlusion / minimize-restore.
    CYSLYN_CHECK_STATUS(h.simulateSafeArea(*win, {0, 44, 640, 400}));
    CYSLYN_CHECK_STATUS(h.simulateMinimize(*win));
    CYSLYN_CHECK_STATUS(h.simulateRestore(*win));
    auto types = drainTypes(*ws, q);
    CYSLYN_CHECK(contains(types, OsEventType::WindowSafeAreaChanged));
    CYSLYN_CHECK(contains(types, OsEventType::WindowMinimized) && contains(types, OsEventType::WindowRestored));
    CYSLYN_CHECK(ws->windowState(*win)->safeArea == (Rect{0, 44, 640, 400}));
}

void fullscreenModes() {
    auto ws = makeNull();
    EventQueue q;
    WindowDesc desc;
    desc.size = {1280, 720};
    desc.centered = false;
    desc.position = {50, 60};
    auto win = ws->createWindow(desc);
    CYSLYN_CHECK(win.isOk());
    drainTypes(*ws, q);

    CYSLYN_CHECK_STATUS(ws->setWindowMode(*win, WindowMode::BorderlessFullscreen));
    auto types = drainTypes(*ws, q);
    CYSLYN_CHECK(contains(types, OsEventType::WindowEnterFullscreen));
    CYSLYN_CHECK(!contains(types, OsEventType::MonitorModeChanged)); // borderless never switches the video mode
    auto st = ws->windowState(*win);
    CYSLYN_CHECK(st->mode == WindowMode::BorderlessFullscreen && st->logicalSize == (Extent2D{1920, 1080}));
    CYSLYN_CHECK(st->position == (Point2D{0, 0}));

    DisplayMode want;
    want.size = {1280, 720};
    want.refreshRateMilliHz = 60000;
    CYSLYN_CHECK_STATUS(ws->setWindowMode(*win, WindowMode::ExclusiveFullscreen, &want));
    types = drainTypes(*ws, q);
    CYSLYN_CHECK(contains(types, OsEventType::MonitorModeChanged));
    CYSLYN_CHECK(ws->monitorInfo(ws->primaryMonitor())->currentMode.size == (Extent2D{1280, 720}));
    st = ws->windowState(*win);
    CYSLYN_CHECK(st->mode == WindowMode::ExclusiveFullscreen && st->framebufferSize == (Extent2D{1280, 720}));

    DisplayMode high;
    high.size = {1920, 1080};
    high.refreshRateMilliHz = 144000;
    CYSLYN_CHECK_STATUS(ws->setWindowMode(*win, WindowMode::ExclusiveFullscreen, &high));
    drainTypes(*ws, q);
    CYSLYN_CHECK(ws->monitorInfo(ws->primaryMonitor())->currentMode.refreshRateMilliHz == 144000u);

    DisplayMode impossible;
    impossible.size = {7680, 4320};
    CYSLYN_CHECK(ws->setWindowMode(*win, WindowMode::ExclusiveFullscreen, &impossible).code() == StatusCode::NotSupported);

    CYSLYN_CHECK_STATUS(ws->setWindowMode(*win, WindowMode::Windowed));
    types = drainTypes(*ws, q);
    CYSLYN_CHECK(contains(types, OsEventType::WindowLeaveFullscreen) && contains(types, OsEventType::MonitorModeChanged));
    st = ws->windowState(*win);
    CYSLYN_CHECK(st->mode == WindowMode::Windowed && st->logicalSize == (Extent2D{1280, 720}));
    CYSLYN_CHECK(st->position == (Point2D{50, 60}));
    CYSLYN_CHECK(ws->monitorInfo(ws->primaryMonitor())->currentMode == ws->monitorInfo(ws->primaryMonitor())->desktopMode);

    // Create directly in exclusive fullscreen, and maximize rules.
    WindowDesc fs;
    fs.mode = WindowMode::ExclusiveFullscreen;
    fs.fullscreenMode.size = {1600, 900};
    auto fsWin = ws->createWindow(fs);
    CYSLYN_CHECK(fsWin.isOk() && ws->windowState(*fsWin)->framebufferSize == (Extent2D{1600, 900}));
    CYSLYN_CHECK(ws->maximizeWindow(*fsWin).code() == StatusCode::InvalidState);
    CYSLYN_CHECK_STATUS(ws->destroyWindow(*fsWin));
    CYSLYN_CHECK(ws->monitorInfo(ws->primaryMonitor())->currentMode.size == (Extent2D{1920, 1080}));
    CYSLYN_CHECK_STATUS(ws->maximizeWindow(*win));
    CYSLYN_CHECK(ws->windowState(*win)->maximized && ws->windowState(*win)->logicalSize == (Extent2D{1920, 1040}));
    CYSLYN_CHECK_STATUS(ws->restoreWindow(*win));
    CYSLYN_CHECK(ws->windowState(*win)->logicalSize == (Extent2D{1280, 720}));
}

HitTestResult everythingDraggable(WindowId, Point2D p, void* user) {
    ++*static_cast<int*>(user);
    return p.y < 10 ? HitTestResult::Draggable : HitTestResult::Normal;
}

void customChrome() {
    auto ws = makeNull();
    auto& h = *ws->headless();
    WindowDesc desc;
    desc.size = {800, 600};
    desc.flags = WindowFlags::Resizable | WindowFlags::CustomChrome;
    desc.chrome.captionHeight = 40;
    desc.chrome.resizeBorder = 4;
    desc.chrome.clientRegionCount = 1;
    desc.chrome.clientRegions[0] = {680, 0, 120, 40};
    auto win = ws->createWindow(desc);
    CYSLYN_CHECK(win.isOk() && ws->windowState(*win)->customChrome && ws->windowState(*win)->borderless);
    CYSLYN_CHECK(*h.queryHitTest(*win, {300, 20}) == HitTestResult::Draggable);
    CYSLYN_CHECK(*h.queryHitTest(*win, {700, 20}) == HitTestResult::Normal);
    CYSLYN_CHECK(*h.queryHitTest(*win, {1, 300}) == HitTestResult::ResizeLeft);
    int calls = 0;
    CYSLYN_CHECK_STATUS(ws->setHitTestCallback(*win, &everythingDraggable, &calls));
    CYSLYN_CHECK(*h.queryHitTest(*win, {300, 5}) == HitTestResult::Draggable);
    CYSLYN_CHECK(*h.queryHitTest(*win, {300, 20}) == HitTestResult::Normal);
    CYSLYN_CHECK_EQ(calls, 2);
    CYSLYN_CHECK_STATUS(ws->setHitTestCallback(*win, nullptr, nullptr));
    CYSLYN_CHECK(*h.queryHitTest(*win, {300, 5}) == HitTestResult::Normal);
    CustomChromeDesc tooMany;
    tooMany.clientRegionCount = CustomChromeDesc::kMaxClientRegions + 1;
    CYSLYN_CHECK(ws->setCustomChrome(*win, tooMany).code() == StatusCode::InvalidArgument);
    CustomChromeDesc chrome;
    chrome.captionHeight = 24;
    CYSLYN_CHECK_STATUS(ws->setCustomChrome(*win, chrome));
    CYSLYN_CHECK(*h.queryHitTest(*win, {300, 20}) == HitTestResult::Draggable);
}

void cursorAndMouse() {
    auto ws = makeNull();
    auto& h = *ws->headless();
    EventQueue q;
    WindowDesc desc;
    desc.size = {800, 600};
    auto win = ws->createWindow(desc);
    drainTypes(*ws, q);

    CYSLYN_CHECK_STATUS(h.injectMouseMotion(*win, 100, 200, 5, 6));
    CYSLYN_CHECK_STATUS(h.injectMouseButton(*win, MouseButton::Left, true, 2));
    CYSLYN_CHECK_STATUS(h.injectMouseMotion(*win, 110, 210, 10, 10));
    CYSLYN_CHECK_STATUS(h.injectMouseButton(*win, MouseButton::Left, false));
    CYSLYN_CHECK_STATUS(h.injectMouseWheel(*win, 0.0f, -1.5f));
    drainTypes(*ws, q);
    auto events = q.events();
    CYSLYN_CHECK(events.size() == 5);
    CYSLYN_CHECK(events[0].type == OsEventType::MouseMotion && events[0].motion.x == 100.0f && events[0].motion.dy == 6.0f);
    CYSLYN_CHECK(events[1].type == OsEventType::MouseButtonDown && events[1].button.clicks == 2 && events[1].button.down);
    CYSLYN_CHECK(events[2].motion.buttons == buttonMask(MouseButton::Left));
    CYSLYN_CHECK(events[3].type == OsEventType::MouseButtonUp && events[3].button.button == MouseButton::Left);
    CYSLYN_CHECK(events[4].type == OsEventType::MouseWheel && events[4].wheel.dy == -1.5f && events[4].wheel.ticksY == -1);
    CYSLYN_CHECK(events[0].timestampNs <= events[4].timestampNs);
    CYSLYN_CHECK(h.mousePosition(*win) == (Point2D{110, 210}));

    // LockedRelative (FPS): position frozen, raw deltas only, cursor hidden & grabbed.
    CYSLYN_CHECK_STATUS(ws->setCursorMode(*win, CursorMode::LockedRelative));
    CYSLYN_CHECK(*ws->cursorMode(*win) == CursorMode::LockedRelative);
    CYSLYN_CHECK(!h.isCursorVisible() && h.isMouseGrabbed(*win));
    CYSLYN_CHECK_STATUS(h.injectMouseMotion(*win, 700, 500, -3.5f, 2.25f));
    drainTypes(*ws, q);
    CYSLYN_CHECK(q.events()[0].motion.x == 110.0f && q.events()[0].motion.dx == -3.5f && q.events()[0].motion.dy == 2.25f);

    // Confined (RTS): cursor visible, absolute, clamped to the window / confine rect.
    CYSLYN_CHECK_STATUS(ws->setCursorMode(*win, CursorMode::Confined));
    CYSLYN_CHECK(h.isCursorVisible() && h.isMouseGrabbed(*win));
    CYSLYN_CHECK_STATUS(h.injectMouseMotion(*win, 5000, -20, 0, 0));
    CYSLYN_CHECK(h.mousePosition(*win) == (Point2D{799, 0}));
    const Rect confine{100, 100, 200, 200};
    CYSLYN_CHECK_STATUS(ws->setConfineRect(*win, &confine));
    CYSLYN_CHECK_STATUS(h.injectMouseMotion(*win, 0, 0, 0, 0));
    CYSLYN_CHECK(h.mousePosition(*win) == (Point2D{100, 100}));
    CYSLYN_CHECK_STATUS(ws->setConfineRect(*win, nullptr));
    CYSLYN_CHECK_STATUS(ws->setCursorMode(*win, CursorMode::Hidden));
    CYSLYN_CHECK(!h.isCursorVisible() && !h.isMouseGrabbed(*win));
    CYSLYN_CHECK_STATUS(ws->setCursorMode(*win, CursorMode::Normal));
    CYSLYN_CHECK(h.isCursorVisible());
    CYSLYN_CHECK_STATUS(ws->warpMouse(*win, 42, 43));
    CYSLYN_CHECK(h.mousePosition(*win) == (Point2D{42, 43}));

    // Cursors.
    auto hand = ws->createSystemCursor(SystemCursor::Pointer);
    CYSLYN_CHECK(hand.isOk());
    const std::uint8_t pixels[4 * 4 * 4] = {};
    CustomCursorDesc custom{pixels, {4, 4}, {1, 1}};
    auto mine = ws->createCustomCursor(custom);
    CYSLYN_CHECK(mine.isOk() && !(*mine == *hand));
    CYSLYN_CHECK_STATUS(ws->setCursor(*mine));
    CYSLYN_CHECK_STATUS(ws->setCursor(CursorId{}));
    CYSLYN_CHECK_STATUS(ws->destroyCursor(*mine));
    CYSLYN_CHECK(ws->setCursor(*mine).code() == StatusCode::NotFound);
    custom.hotspot = {9, 0};
    CYSLYN_CHECK(ws->createCustomCursor(custom).status().code() == StatusCode::InvalidArgument);
    CYSLYN_CHECK(ws->createSystemCursor(SystemCursor::Count).status().code() == StatusCode::InvalidArgument);

    // Touch.
    drainTypes(*ws, q);
    CYSLYN_CHECK_STATUS(h.injectTouch(*win, OsEventType::TouchDown, 7, 0.25f, 0.5f));
    CYSLYN_CHECK_STATUS(h.injectTouch(*win, OsEventType::TouchMotion, 7, 0.5f, 0.5f));
    CYSLYN_CHECK_STATUS(h.injectTouch(*win, OsEventType::TouchUp, 7, 0.5f, 0.75f, 0.0f));
    CYSLYN_CHECK(h.injectTouch(*win, OsEventType::KeyDown, 7, 0, 0).code() == StatusCode::InvalidArgument);
    CYSLYN_CHECK(h.injectTouch(*win, OsEventType::PinchUpdate, 7, 0, 0).code() == StatusCode::InvalidArgument);
    drainTypes(*ws, q);
    CYSLYN_CHECK(q.size() == 3 && q.events()[1].touch.fingerId == 7 && q.events()[1].touch.dx == 0.25f);
    CYSLYN_CHECK(q.events()[2].touch.dy == 0.25f);
}

void keyboardLayoutsAndText() {
    auto ws = makeNull();
    auto& h = *ws->headless();
    EventQueue q;
    auto win = ws->createWindow({});
    drainTypes(*ws, q);

    // Same physical key, different cap labels: W on QWERTY, Z on AZERTY, W on QWERTZ.
    CYSLYN_CHECK(*ws->localizedKeyName(Scancode::W) == "W");
    CYSLYN_CHECK(*ws->localizedKeyName(Scancode::Escape) == "Escape");
    CYSLYN_CHECK(*ws->localizedKeyName(Scancode::LeftShift) == "Left Shift");
    CYSLYN_CHECK(*ws->localizedKeyName(Scancode::Digit2) == "2");
    h.setKeyboardLayout(KeyboardLayout::Azerty);
    CYSLYN_CHECK(contains(drainTypes(*ws, q), OsEventType::KeymapChanged));
    CYSLYN_CHECK(*ws->localizedKeyName(Scancode::W) == "Z");
    CYSLYN_CHECK(*ws->localizedKeyName(Scancode::Q) == "A");
    CYSLYN_CHECK(*ws->localizedKeyName(Scancode::Semicolon) == "M");
    CYSLYN_CHECK(*ws->localizedKeyName(Scancode::Apostrophe) == "\xC3\x99"); // Ù
    CYSLYN_CHECK(*ws->localizedKeyName(Scancode::Digit2) == "2");            // SDL3 french_numbers
    CYSLYN_CHECK(ws->keycodeFromScancode(Scancode::W) == 'z');
    CYSLYN_CHECK(ws->keycodeFromScancode(Scancode::W, KeyMod::LeftShift) == 'Z');
    CYSLYN_CHECK(ws->scancodeFromKeycode('z') == Scancode::W);
    CYSLYN_CHECK(ws->keycodeFromScancode(Scancode::F5) == (static_cast<Keycode>(Scancode::F5) | kKeycodeScancodeMask));
    CYSLYN_CHECK(ws->scancodeFromKeycode(static_cast<Keycode>(Scancode::F5) | kKeycodeScancodeMask) == Scancode::F5);
    h.setKeyboardLayout(KeyboardLayout::Qwertz);
    CYSLYN_CHECK(*ws->localizedKeyName(Scancode::Z) == "Y");
    CYSLYN_CHECK(*ws->localizedKeyName(Scancode::W) == "W");
    h.setKeyboardLayout(KeyboardLayout::Azerty);
    drainTypes(*ws, q);

    // Key events carry the physical scancode (for CyPylor) *and* the layout keycode.
    CYSLYN_CHECK_STATUS(h.injectKey(*win, Scancode::W, true));
    CYSLYN_CHECK_STATUS(h.injectKey(*win, Scancode::W, true, KeyMod::None, true));
    CYSLYN_CHECK_STATUS(h.injectKey(*win, Scancode::W, false));
    drainTypes(*ws, q);
    CYSLYN_CHECK(q.size() == 3); // no TextInput while text input is off
    CYSLYN_CHECK(q.events()[0].key.scancode == Scancode::W && q.events()[0].key.keycode == 'z' && q.events()[0].key.down);
    CYSLYN_CHECK(q.events()[1].key.repeat && !q.events()[2].key.down);

    CYSLYN_CHECK_STATUS(ws->startTextInput(*win));
    CYSLYN_CHECK(ws->windowState(*win)->textInputActive);
    CYSLYN_CHECK_STATUS(ws->setTextInputArea(*win, {10, 10, 200, 20}, 5));
    CYSLYN_CHECK_STATUS(h.injectKey(*win, Scancode::W, true, KeyMod::RightShift));
    CYSLYN_CHECK_STATUS(h.injectKey(*win, Scancode::C, true, KeyMod::LeftCtrl)); // shortcut: no text
    CYSLYN_CHECK_STATUS(h.injectTextEditing(*win, "\xE3\x81\x8B", 1, 0));       // IME composition "か"
    CYSLYN_CHECK_STATUS(h.injectTextInput(*win, "\xE6\xBC\xA2\xE5\xAD\x97"));    // committed "漢字"
    drainTypes(*ws, q);
    std::vector<std::string> texts;
    for (const OsEvent& e : q.events()) {
        if (e.type == OsEventType::TextInput) texts.emplace_back(q.text(e.text.text));
    }
    CYSLYN_CHECK(texts.size() == 2 && texts[0] == "Z" && texts[1] == "\xE6\xBC\xA2\xE5\xAD\x97");
    const OsEvent* editing = findEvent(q, OsEventType::TextEditing);
    CYSLYN_CHECK(editing && q.text(editing->text.text) == "\xE3\x81\x8B" && editing->text.start == 1);
    CYSLYN_CHECK_STATUS(ws->stopTextInput(*win));
    CYSLYN_CHECK(!ws->windowState(*win)->textInputActive);
    CYSLYN_CHECK(!ws->hasScreenKeyboardSupport());
}

void dropClipboardDialogs() {
    auto ws = makeNull();
    auto& h = *ws->headless();
    EventQueue q;
    auto win = ws->createWindow({});
    drainTypes(*ws, q);

    const std::vector<std::string> paths = {"C:/assets/hero.gltf", "/home/user/\xC3\xA9t\xC3\xA9.png"};
    CYSLYN_CHECK_STATUS(h.injectDropFiles(*win, paths, 12.0f, 34.0f));
    CYSLYN_CHECK_STATUS(h.injectDropText(*win, "dropped text"));
    drainTypes(*ws, q);
    std::vector<std::string> dropped;
    for (const OsEvent& e : q.events()) {
        if (e.type == OsEventType::DropFile) dropped.emplace_back(q.text(e.drop.text));
    }
    CYSLYN_CHECK(dropped == paths);
    CYSLYN_CHECK(q.events()[0].type == OsEventType::DropBegin && findEvent(q, OsEventType::DropComplete));
    CYSLYN_CHECK(findEvent(q, OsEventType::DropPosition)->drop.x == 12.0f);
    CYSLYN_CHECK(q.text(findEvent(q, OsEventType::DropText)->drop.text) == "dropped text");

    CYSLYN_CHECK(!hasClipboardText(*ws));
    CYSLYN_CHECK_STATUS(setClipboardText(*ws, "copi\xC3\xA9"));
    CYSLYN_CHECK(hasClipboardText(*ws) && *clipboardText(*ws) == "copi\xC3\xA9");
    CYSLYN_CHECK(contains(drainTypes(*ws, q), OsEventType::ClipboardUpdated));
    CYSLYN_CHECK_STATUS(setPrimarySelectionText(*ws, "sel"));
    CYSLYN_CHECK(*primarySelectionText(*ws) == "sel");

    FileDialogDesc open;
    open.kind = FileDialogKind::OpenFile;
    open.parent = *win;
    open.title = "Open mesh";
    open.filters = {{"glTF", "gltf;glb"}, {"All", "*"}};
    open.allowMultiple = true;
    auto request = showFileDialog(*ws, open);
    CYSLYN_CHECK(request.isOk());
    CYSLYN_CHECK(drainTypes(*ws, q).empty()); // non-blocking: nothing until the "user" answers
    h.queueFileDialogResponse({"C:/a.gltf", "C:/b.glb"}, 0);
    drainTypes(*ws, q);
    CYSLYN_CHECK(q.size() == 3);
    CYSLYN_CHECK(q.events()[0].type == OsEventType::FileDialogResult && q.events()[0].dialog.requestId == *request);
    CYSLYN_CHECK(q.events()[0].dialog.status == StatusCode::Ok && q.events()[0].dialog.count == 2);
    CYSLYN_CHECK(q.text(q.events()[2].dialog.path) == "C:/b.glb" && q.events()[2].dialog.index == 1);

    FileDialogDesc save;
    save.kind = FileDialogKind::SaveFile;
    auto saveRequest = showFileDialog(*ws, save);
    h.queueFileDialogResponse({});
    drainTypes(*ws, q);
    CYSLYN_CHECK(q.size() == 1 && q.events()[0].dialog.status == StatusCode::Cancelled && q.events()[0].dialog.requestId == *saveRequest);
    save.allowMultiple = true;
    CYSLYN_CHECK(showFileDialog(*ws, save).status().code() == StatusCode::InvalidArgument);
    open.filters = {{"Broken", ""}};
    CYSLYN_CHECK(showFileDialog(*ws, open).status().code() == StatusCode::InvalidArgument);
    CYSLYN_CHECK_EQ(h.fileDialogRequestCount(), 2u);
}

/// B3: as with SDL3, closing a window closes the windows it owns.
void childrenGoWithTheirParent() {
    auto ws = makeNull();
    EventQueue q;
    const auto create = [&](WindowId parent) {
        WindowDesc desc;
        desc.parent = parent;
        auto window = ws->createWindow(desc);
        CYSLYN_CHECK_OK(window);
        return *window;
    };
    const WindowId other = create({});
    const WindowId main = create({});
    const WindowId palette = create(main);
    const WindowId popup = create(palette);
    const WindowId tool = create(main);
    CYSLYN_CHECK_STATUS(ws->headless()->simulateFocus(popup, true));
    drainTypes(*ws, q);
    CYSLYN_CHECK_STATUS(ws->destroyWindow(main));
    CYSLYN_CHECK(ws->windows() == std::vector<WindowId>{other});
    for (WindowId gone : {main, palette, popup, tool}) {
        CYSLYN_CHECK(ws->windowState(gone).status().code() == StatusCode::NotFound);
        CYSLYN_CHECK(ws->destroyWindow(gone).code() == StatusCode::NotFound);
    }
    drainTypes(*ws, q);
    std::vector<WindowId> destroyed;
    for (const OsEvent& e : q.events()) {
        if (e.type == OsEventType::WindowDestroyed) destroyed.push_back(e.window);
    }
    CYSLYN_CHECK(destroyed == (std::vector<WindowId>{tool, popup, palette, main})); // owned windows first
    CYSLYN_CHECK_STATUS(ws->destroyWindow(create(other)));
    CYSLYN_CHECK(ws->windows() == std::vector<WindowId>{other});
}

/// B1: a text that does not fit any more waits for the next poll, whole, instead of arriving cut or empty.
void textOverflowWaitsForTheNextPoll() {
    auto ws = makeNull();
    auto& h = *ws->headless();
    EventQueue q;
    auto win = ws->createWindow({});
    drainTypes(*ws, q);

    std::vector<std::string> paths;
    for (int i = 0; i < 1000; ++i) {
        const std::string number = std::to_string(10000 + i).substr(1);
        paths.push_back("D:/Projets/MonJeu/Assets/Textures/Environnement/foret_" + number + "_albedo.png");
    }
    CYSLYN_CHECK_STATUS(h.injectDropFiles(*win, paths));
    std::vector<std::string> received;
    std::vector<OsEventType> types;
    int polls = 0;
    while (h.pendingEventCount() > 0 && polls < 10) {
        ++polls;
        for (OsEventType t : drainTypes(*ws, q)) types.push_back(t);
        for (const OsEvent& e : q.events()) {
            if (e.type == OsEventType::DropFile) received.emplace_back(q.text(e.drop.text));
        }
    }
    CYSLYN_CHECK(received == paths);
    CYSLYN_CHECK(types.front() == OsEventType::DropBegin && types.back() == OsEventType::DropComplete);
    CYSLYN_CHECK_EQ(polls, 2);
    CYSLYN_CHECK(q.truncatedTexts() == 0 && q.droppedEvents() == 0);

    // The paths of a file dialog follow the same rule.
    FileDialogDesc open;
    open.allowMultiple = true;
    CYSLYN_CHECK_OK(showFileDialog(*ws, open));
    h.queueFileDialogResponse(paths);
    received.clear();
    for (polls = 0; received.size() < paths.size() && polls < 10; ++polls) {
        drainTypes(*ws, q);
        for (const OsEvent& e : q.events()) {
            if (e.type == OsEventType::FileDialogPath) received.emplace_back(q.text(e.dialog.path));
        }
    }
    CYSLYN_CHECK(received == paths);

    // Typed text too, and the events behind it keep their place.
    EventQueue small({16, 12});
    CYSLYN_CHECK_STATUS(h.injectTextInput(*win, "0123456789"));
    CYSLYN_CHECK_STATUS(h.injectTextInput(*win, "abcdefghij"));
    CYSLYN_CHECK_STATUS(h.injectMouseWheel(*win, 0.0f, 1.0f));
    CYSLYN_CHECK_STATUS(ws->pollEvents(small));
    CYSLYN_CHECK(small.size() == 1 && small.text(small.events()[0].text.text) == "0123456789");
    CYSLYN_CHECK_STATUS(ws->pollEvents(small)); // not cleared: still no room
    CYSLYN_CHECK_EQ(small.size(), 1u);
    small.clear();
    CYSLYN_CHECK_STATUS(ws->pollEvents(small));
    CYSLYN_CHECK(small.size() == 2 && small.text(small.events()[0].text.text) == "abcdefghij");
    CYSLYN_CHECK(small.events()[1].type == OsEventType::MouseWheel && small.truncatedTexts() == 0);

    // A text larger than the whole arena cannot wait for ever: it comes alone, cut and marked, then the rest follows.
    CYSLYN_CHECK_STATUS(h.injectTextInput(*win, "ab"));
    CYSLYN_CHECK_STATUS(h.injectDropText(*win, "0123456789ABCDEF"));
    small.clear();
    CYSLYN_CHECK_STATUS(ws->pollEvents(small));
    CYSLYN_CHECK(small.size() == 2 && small.events()[1].type == OsEventType::DropBegin);
    small.clear();
    CYSLYN_CHECK_STATUS(ws->pollEvents(small));
    CYSLYN_CHECK(small.size() == 2 && small.text(small.events()[0].drop.text) == "0123456789AB");
    CYSLYN_CHECK(hasFlag(small.events()[0].flags, OsEventFlags::TextTruncated) && small.truncatedTexts() == 1);
    CYSLYN_CHECK(small.events()[1].type == OsEventType::DropComplete && small.events()[1].flags == OsEventFlags::None);
}

struct LifecycleLog {
    std::vector<OsEventType> immediate;
};

void onImmediate(const OsEvent& e, void* user) { static_cast<LifecycleLog*>(user)->immediate.push_back(e.type); }

void lifecycleSystemAndQueue() {
    LifecycleLog log;
    WindowSystemDesc desc;
    desc.immediateCallback = &onImmediate;
    desc.immediateUser = &log;
    desc.keepScreenAwake = false;
    auto ws = makeNull(desc);
    auto& h = *ws->headless();
    EventQueue q;

    // Android-like lifecycle: immediate callback first, then queued.
    CYSLYN_CHECK_STATUS(h.simulateLifecycle(OsEventType::AppWillEnterBackground));
    CYSLYN_CHECK_STATUS(h.simulateLifecycle(OsEventType::AppDidEnterBackground));
    CYSLYN_CHECK_STATUS(h.simulateLifecycle(OsEventType::AppLowMemory));
    CYSLYN_CHECK_STATUS(h.simulateLifecycle(OsEventType::AppWillEnterForeground));
    CYSLYN_CHECK_STATUS(h.simulateLifecycle(OsEventType::AppDidEnterForeground));
    CYSLYN_CHECK(h.simulateLifecycle(OsEventType::KeyDown).code() == StatusCode::InvalidArgument);
    CYSLYN_CHECK_EQ(log.immediate.size(), 5u);
    auto types = drainTypes(*ws, q);
    CYSLYN_CHECK(types == log.immediate);

    // Power / theme / screen saver.
    CYSLYN_CHECK(!ws->keepScreenAwake());
    CYSLYN_CHECK_STATUS(ws->setKeepScreenAwake(true));
    CYSLYN_CHECK(ws->keepScreenAwake());
    h.setPowerInfo({PowerSource::OnBattery, 3600, 42});
    CYSLYN_CHECK(ws->powerInfo().source == PowerSource::OnBattery && ws->powerInfo().percent == 42);
    h.setSystemTheme(SystemTheme::Light);
    drainTypes(*ws, q);
    CYSLYN_CHECK(ws->systemTheme() == SystemTheme::Light && findEvent(q, OsEventType::SystemThemeChanged)->theme.theme == SystemTheme::Light);
    h.simulateQuitRequest();
    CYSLYN_CHECK(contains(drainTypes(*ws, q), OsEventType::QuitRequested));

    // A full queue keeps the remaining OS events for the next poll (no loss, order preserved).
    auto win = ws->createWindow({});
    drainTypes(*ws, q);
    for (int i = 0; i < 10; ++i) CYSLYN_CHECK_STATUS(h.injectMouseWheel(*win, 0.0f, static_cast<float>(i)));
    EventQueue small({4, 64});
    CYSLYN_CHECK_STATUS(ws->pollEvents(small));
    CYSLYN_CHECK(small.size() == 4 && small.droppedEvents() == 0 && h.pendingEventCount() == 6);
    CYSLYN_CHECK(small.events()[3].wheel.dy == 3.0f);
    small.clear();
    CYSLYN_CHECK_STATUS(ws->pollEvents(small));
    CYSLYN_CHECK(small.events()[0].wheel.dy == 4.0f);
    small.clear();
    CYSLYN_CHECK_STATUS(ws->pollEvents(small));
    CYSLYN_CHECK(small.size() == 2 && h.pendingEventCount() == 0);

    // Raw injection, wait with timeout and cross-thread wake-up.
    OsEvent custom;
    custom.type = OsEventType::LocaleChanged;
    CYSLYN_CHECK_STATUS(h.injectEvent(custom));
    q.clear();
    CYSLYN_CHECK_STATUS(ws->waitEvents(q, 1000));
    CYSLYN_CHECK(q.size() == 1 && q.events()[0].timestampNs != 0);
    q.clear();
    const auto t0 = std::chrono::steady_clock::now();
    CYSLYN_CHECK_STATUS(ws->waitEvents(q, 20));
    CYSLYN_CHECK(q.empty() && std::chrono::steady_clock::now() - t0 >= std::chrono::milliseconds(15));
    std::thread waker([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        ws->wakeUp();
    });
    const auto t1 = std::chrono::steady_clock::now();
    CYSLYN_CHECK_STATUS(ws->waitEvents(q, 10000));
    waker.join();
    CYSLYN_CHECK(std::chrono::steady_clock::now() - t1 < std::chrono::seconds(5));
    // B4: a dialog that has its answer is something to deliver, not something to sleep on.
    auto request = showFileDialog(*ws, {});
    CYSLYN_CHECK_OK(request);
    h.queueFileDialogResponse({"a.png"}, 0);
    q.clear();
    const auto t2 = std::chrono::steady_clock::now();
    CYSLYN_CHECK_STATUS(ws->waitEvents(q, 6000));
    CYSLYN_CHECK(std::chrono::steady_clock::now() - t2 < std::chrono::seconds(3));
    CYSLYN_CHECK(q.size() == 2 && q.events()[0].dialog.requestId == *request && q.text(q.events()[1].dialog.path) == "a.png");

    auto handle = ws->nativeHandle(*win);
    CYSLYN_CHECK(handle.isOk() && handle->platform == NativePlatform::Headless && handle->hwnd == nullptr);
#if CYSLYN_TEST_VULKAN_SURFACE
    CYSLYN_CHECK(requiredVulkanInstanceExtensions(*ws).status().code() == StatusCode::NotSupported);
    CYSLYN_CHECK(createVulkanSurface(*ws, *win, reinterpret_cast<VulkanInstanceHandle>(0x1)).status().code() == StatusCode::NotSupported);
    CYSLYN_CHECK(createVulkanSurface(*ws, *win, nullptr).status().code() == StatusCode::InvalidArgument);
    CYSLYN_CHECK(vulkanGetInstanceProcAddr(*ws) == nullptr);
    CYSLYN_CHECK(vulkanDrawableSize(*ws, *win)->width == 1280u);
#endif
}

} // namespace

void nullBackendRegression() {
    backendSelection();
    monitorsAndModes();
    windowLifecycleAndMultiWindow();
    resizeDpiAndHdr();
    fullscreenModes();
    customChrome();
    cursorAndMouse();
    keyboardLayoutsAndText();
    dropClipboardDialogs();
    textOverflowWaitsForTheNextPoll();
    childrenGoWithTheirParent();
    lifecycleSystemAndQueue();
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// Event delivery of the SDL3 backend: nothing is lost, cut or reordered when an EventQueue fills up. Same driver
// rules as the smoke suite: "offscreen" unless CYSLYN_TEST_VIDEO_DRIVER is set, hidden windows on a real desktop.
#include "TestHarness.h"

#include <cyslyn/CySlyn.h>

#include "../src/platform/sdl3/Sdl3Backend.h" // private: answers a file dialog without showing one

#include <SDL3/SDL.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN // rpcndr.h defines "small"
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>
#include <vector>

// Internal to SDL, exported by the static library: what every video driver calls for a dropped file. Unlike
// SDL_PushEvent(), it stores the path in SDL's temporary memory, whose lifetime follows the event.
extern "C" bool SDL_SendDropFile(SDL_Window* window, const char* source, const char* file);
extern "C" bool SDL_SendDropComplete(SDL_Window* window);

// Likewise: what the video drivers call when the HDR state of a display changes (Windows: on WM_DISPLAYCHANGE), and
// how they declare a display.
extern "C" {
struct SDL_VideoDisplay;
struct SDL_HDROutputProperties {
    float SDR_white_level;
    float HDR_headroom;
};
SDL_VideoDisplay* SDL_GetVideoDisplay(SDL_DisplayID display);
void SDL_SetDisplayHDRProperties(SDL_VideoDisplay* display, const SDL_HDROutputProperties* hdr);
SDL_DisplayID SDL_AddBasicVideoDisplay(const SDL_DisplayMode* desktopMode);
}

using namespace cyslyn;

namespace {

std::unique_ptr<WindowSystem> makeSdl3(WindowSystemDesc desc = {}) {
    const char* forced = std::getenv("CYSLYN_TEST_VIDEO_DRIVER");
    desc.backend = BackendKind::Sdl3;
    desc.videoDriver = forced && *forced ? forced : "offscreen";
    desc.appName = "CySlyn Sdl3Events";
    auto created = WindowSystem::create(desc);
    CYSLYN_CHECK_OK(created);
    return std::move(created.value());
}

WindowId makeWindow(WindowSystem& ws, WindowId parent = {}) {
    WindowDesc desc;
    desc.size = {320, 240};
    desc.flags = WindowFlags::Resizable | WindowFlags::Hidden;
    desc.parent = parent;
    auto window = ws.createWindow(desc);
    CYSLYN_CHECK_OK(window);
    return *window;
}

void drain(WindowSystem& ws, EventQueue& q) {
    q.clear();
    CYSLYN_CHECK_STATUS(ws.pollEvents(q));
    q.clear();
}

std::vector<std::string> texturePaths(int count) {
    std::vector<std::string> paths;
    for (int i = 0; i < count; ++i) {
        char path[128];
        std::snprintf(path, sizeof(path), "D:/Projets/MonJeu/Assets/Textures/Environnement/foret_%04d_albedo.png", i);
        paths.emplace_back(path);
    }
    return paths;
}

SDL_Event gamepadButton(int index) {
    SDL_Event pad{};
    pad.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    pad.gbutton.which = static_cast<SDL_JoystickID>(index);
    pad.gbutton.down = true;
    return pad;
}

/// B1: 1000 dropped files need more text than the 64 KiB arena holds. Every path must arrive whole, in order.
void manyDroppedFiles() {
    auto ws = makeSdl3();
    const WindowId window = makeWindow(*ws);
    EventQueue q;
    drain(*ws, q);
    const std::vector<std::string> paths = texturePaths(1000);
    SDL_Window* sdlWindow = SDL_GetWindowFromID(window.value);
    for (const std::string& path : paths) CYSLYN_CHECK(SDL_SendDropFile(sdlWindow, "explorer", path.c_str()));
    CYSLYN_CHECK(SDL_SendDropComplete(sdlWindow));

    std::vector<std::string> received;
    bool complete = false;
    int polls = 0;
    for (; !complete && polls < 10; ++polls) {
        q.clear();
        CYSLYN_CHECK_STATUS(ws->pollEvents(q));
        for (const OsEvent& e : q.events()) {
            if (e.type == OsEventType::DropFile) {
                CYSLYN_CHECK(!complete);
                CYSLYN_CHECK(q.text(e.drop.source) == "explorer");
                received.emplace_back(q.text(e.drop.text));
            }
            complete = complete || e.type == OsEventType::DropComplete;
        }
    }
    CYSLYN_CHECK(complete);
    CYSLYN_CHECK(received == paths);
    CYSLYN_CHECK(polls == 2); // 77 bytes x 1000 in 64 KiB: one more poll is enough
    CYSLYN_CHECK(q.truncatedTexts() == 0 && q.droppedEvents() == 0);
}

/// B1: what waits for the next poll keeps its place, among our events and among those of the other SDL clients.
void overflowKeepsEveryOrder() {
    auto ws = makeSdl3();
    const WindowId window = makeWindow(*ws);
    EventQueue q;
    drain(*ws, q);
    SDL_FlushEvents(SDL_EVENT_JOYSTICK_AXIS_MOTION, SDL_EVENT_GAMEPAD_STEAM_HANDLE_UPDATED);

    const std::string texts[] = {"0123456789", "abcdefghij", "ABCDEFGHIJ"};
    int pad = 0;
    for (const std::string& t : texts) {
        SDL_Event foreign = gamepadButton(pad++);
        CYSLYN_CHECK(SDL_PushEvent(&foreign));
        SDL_Event text{};
        text.type = SDL_EVENT_TEXT_INPUT;
        text.text.windowID = window.value;
        text.text.text = t.c_str();
        CYSLYN_CHECK(SDL_PushEvent(&text));
        SDL_Event wheel{};
        wheel.type = SDL_EVENT_MOUSE_WHEEL;
        wheel.wheel.windowID = window.value;
        CYSLYN_CHECK(SDL_PushEvent(&wheel));
    }
    SDL_Event last = gamepadButton(pad++);
    CYSLYN_CHECK(SDL_PushEvent(&last));

    // Room for one text per poll, then for one event per poll: both limits leave the rest to the next poll.
    for (const EventQueueDesc& limits : {EventQueueDesc{16, 12}, EventQueueDesc{1, 64}}) {
        EventQueue small(limits);
        std::string order;
        for (int polls = 0; polls < 12; ++polls) {
            small.clear();
            CYSLYN_CHECK_STATUS(ws->pollEvents(small));
            for (const OsEvent& e : small.events()) {
                if (e.type == OsEventType::TextInput) order += std::string(small.text(e.text.text)) + " ";
                if (e.type == OsEventType::MouseWheel) order += "wheel ";
            }
        }
        CYSLYN_CHECK(order == "0123456789 wheel abcdefghij wheel ABCDEFGHIJ wheel ");
        CYSLYN_CHECK(small.truncatedTexts() == 0 && small.droppedEvents() == 0);

        SDL_Event foreign[8];
        const int count = SDL_PeepEvents(foreign, 8, SDL_GETEVENT, SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_EVENT_GAMEPAD_BUTTON_DOWN);
        CYSLYN_CHECK_EQ(count, pad);
        for (int i = 0; i < count; ++i) CYSLYN_CHECK_EQ(foreign[i].gbutton.which, static_cast<SDL_JoystickID>(i));

        // Same sequence again for the second limit.
        for (int i = 0; i < pad; ++i) {
            CYSLYN_CHECK(SDL_PushEvent(&foreign[i]));
            if (i + 1 == pad) break;
            SDL_Event text{};
            text.type = SDL_EVENT_TEXT_INPUT;
            text.text.windowID = window.value;
            text.text.text = texts[i].c_str();
            CYSLYN_CHECK(SDL_PushEvent(&text));
            SDL_Event wheel{};
            wheel.type = SDL_EVENT_MOUSE_WHEEL;
            wheel.wheel.windowID = window.value;
            CYSLYN_CHECK(SDL_PushEvent(&wheel));
        }
    }
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
}

/// Answers a file dialog as SDL does, from any thread, without any native window.
void answerDialog(WindowSystem& ws, std::uint64_t requestId, const std::vector<std::string>& paths) {
    auto& backend = static_cast<detail::sdl3::Sdl3Backend&>(detail::WindowSystemAccess::backend(ws));
    std::vector<const char*> list;
    for (const std::string& path : paths) list.push_back(path.c_str());
    list.push_back(nullptr);
    detail::sdl3::dialogCallback(new detail::sdl3::DialogRequest{backend.dialogHub(), requestId}, list.data(), 0);
}

/// B2: more selected files than the queue holds, in events and in text. The rest of the answer waits, ahead of newer
/// events, so that the paths always follow their FileDialogResult.
void manySelectedFiles() {
    auto ws = makeSdl3();
    const WindowId window = makeWindow(*ws);
    const std::vector<std::string> paths = texturePaths(5000);
    for (const EventQueueDesc& limits : {EventQueueDesc{}, EventQueueDesc{4096, 1024u * 1024u}, EventQueueDesc{7, 4096}}) {
        EventQueue q(limits);
        drain(*ws, q);
        answerDialog(*ws, 41, paths);
        answerDialog(*ws, 42, {});
        SDL_Event wheel{};
        wheel.type = SDL_EVENT_MOUSE_WHEEL;
        wheel.wheel.windowID = window.value;
        CYSLYN_CHECK(SDL_PushEvent(&wheel));

        std::vector<std::string> received;
        int results = 0;
        bool wheelSeen = false;
        for (int polls = 0; !wheelSeen && polls < 2000; ++polls) {
            q.clear();
            CYSLYN_CHECK_STATUS(ws->pollEvents(q));
            for (const OsEvent& e : q.events()) {
                if (e.type == OsEventType::FileDialogResult) {
                    ++results;
                    CYSLYN_CHECK(e.dialog.requestId == (results == 1 ? 41u : 42u));
                    CYSLYN_CHECK(e.dialog.count == (results == 1 ? 5000u : 0u));
                    CYSLYN_CHECK(e.dialog.status == (results == 1 ? StatusCode::Ok : StatusCode::Cancelled));
                } else if (e.type == OsEventType::FileDialogPath) {
                    CYSLYN_CHECK(results == 1 && e.dialog.requestId == 41u && e.dialog.index == received.size());
                    received.emplace_back(q.text(e.dialog.path));
                } else if (e.type == OsEventType::MouseWheel) {
                    wheelSeen = true;
                }
            }
        }
        CYSLYN_CHECK(received == paths);
        CYSLYN_CHECK(wheelSeen && results == 2);
        CYSLYN_CHECK(q.droppedEvents() == 0 && q.truncatedTexts() == 0);
    }
}

/// B3: closing a window closes the windows it owns, down to the last one, on every driver.
void childrenGoWithTheirParent() {
    auto ws = makeSdl3();
    const WindowId other = makeWindow(*ws);
    const WindowId main = makeWindow(*ws);
    const WindowId palette = makeWindow(*ws, main);
    const WindowId popup = makeWindow(*ws, palette);
    const WindowId tool = makeWindow(*ws, main);
    EventQueue q;
    drain(*ws, q);
    CYSLYN_CHECK_STATUS(ws->destroyWindow(main));
    CYSLYN_CHECK(ws->windows() == std::vector<WindowId>{other});
    for (WindowId gone : {main, palette, popup, tool}) {
        CYSLYN_CHECK(ws->windowState(gone).status().code() == StatusCode::NotFound);
        CYSLYN_CHECK(ws->destroyWindow(gone).code() == StatusCode::NotFound);
        CYSLYN_CHECK(SDL_GetWindowFromID(gone.value) == nullptr); // the native window too
    }
    std::vector<WindowId> destroyed;
    CYSLYN_CHECK_STATUS(ws->pollEvents(q));
    for (const OsEvent& e : q.events()) {
        if (e.type == OsEventType::WindowDestroyed) destroyed.push_back(e.window);
    }
    CYSLYN_CHECK(destroyed == (std::vector<WindowId>{tool, popup, palette, main})); // owned windows first
    // The other way round, the parent stays.
    const WindowId child = makeWindow(*ws, other);
    CYSLYN_CHECK_STATUS(ws->destroyWindow(child));
    CYSLYN_CHECK(ws->windows() == std::vector<WindowId>{other});
    makeWindow(*ws, other); // and the end of the WindowSystem closes a family without help
}

/// Runs waitEvents() with a long timeout and says whether it came back well before the end.
bool returnsEarly(WindowSystem& ws, EventQueue& q) {
    q.clear();
    const auto start = std::chrono::steady_clock::now();
    CYSLYN_CHECK_STATUS(ws.waitEvents(q, 6000));
    return std::chrono::steady_clock::now() - start < std::chrono::seconds(3);
}

/// B4: the answer of a dialog comes from another thread and must end waitEvents(). So must a wakeUp() made just before.
void dialogAnswerWakesTheWait() {
    auto ws = makeSdl3();
    makeWindow(*ws);
    EventQueue q;
    drain(*ws, q);
    const std::vector<std::string> paths = texturePaths(3);
    std::thread dialog([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        answerDialog(*ws, 7, paths);
    });
    std::vector<std::string> received;
    bool early = true;
    for (int waits = 0; early && received.empty() && waits < 20; ++waits) { // a real desktop has other events
        early = returnsEarly(*ws, q);
        for (const OsEvent& e : q.events()) {
            if (e.type == OsEventType::FileDialogPath && e.dialog.requestId == 7) received.emplace_back(q.text(e.dialog.path));
        }
    }
    dialog.join();
    CYSLYN_CHECK(early);
    CYSLYN_CHECK(received == paths);

    // The wake-up is there before the wait starts: it must not be taken for "nothing to do".
    drain(*ws, q);
    ws->wakeUp();
    CYSLYN_CHECK(returnsEarly(*ws, q));
    ws->wakeUp();
    CYSLYN_CHECK_STATUS(ws->pollEvents(q)); // nor lost when a poll comes first, as with the Null backend
    CYSLYN_CHECK(returnsEarly(*ws, q));
    if (ws->platform() == NativePlatform::Headless) { // and it ends one wait, not two
        q.clear();
        const auto start = std::chrono::steady_clock::now();
        CYSLYN_CHECK_STATUS(ws->waitEvents(q, 60));
        CYSLYN_CHECK(q.empty() && std::chrono::steady_clock::now() - start >= std::chrono::milliseconds(40));
    }

    // The user may answer once the WindowSystem is gone: nothing to wake, nothing for the next one.
    const auto hub = static_cast<detail::sdl3::Sdl3Backend&>(detail::WindowSystemAccess::backend(*ws)).dialogHub();
    ws.reset();
    const char* const late[] = {"late.png", nullptr};
    detail::sdl3::dialogCallback(new detail::sdl3::DialogRequest{hub, 8}, late, 0);
    ws = makeSdl3();
    q.clear();
    CYSLYN_CHECK_STATUS(ws->pollEvents(q));
    for (const OsEvent& e : q.events()) CYSLYN_CHECK(e.type != OsEventType::FileDialogResult);
}

void setDisplayHdr(MonitorId monitor, float sdrWhite, float headroom) {
    const SDL_HDROutputProperties hdr{sdrWhite, headroom};
    SDL_SetDisplayHDRProperties(SDL_GetVideoDisplay(monitor.value), &hdr);
}

/// Every HDR event of the next polls, until one brings nothing.
std::vector<OsEvent> hdrEvents(WindowSystem& ws, EventQueue& q) {
    std::vector<OsEvent> out;
    for (int polls = 0; polls < 1000; ++polls) {
        q.clear();
        CYSLYN_CHECK_STATUS(ws.pollEvents(q));
        if (q.empty()) break;
        for (const OsEvent& e : q.events()) {
            if (e.type == OsEventType::MonitorHdrChanged || e.type == OsEventType::WindowHdrStateChanged) out.push_back(e);
        }
    }
    q.clear();
    return out;
}

/// B5: SDL reports HDR per window only. One MonitorHdrChanged per change of a monitor, ahead of its windows.
void monitorHdrFollowsTheDisplay() {
    auto ws = makeSdl3();
    const WindowId a = makeWindow(*ws);
    const MonitorId monitor = ws->windowState(a)->monitor;
    makeWindow(*ws);
    EventQueue q;
    setDisplayHdr(monitor, 1.0f, 1.0f); // whatever the real display is set to
    hdrEvents(*ws, q);
    const bool simulated = ws->platform() == NativePlatform::Headless; // Windows also asks DXGI, which knows the truth

    const auto expectChange = [&](EventQueue& queue, MonitorId where, bool enabled, float white, float headroom, std::size_t windows) {
        const std::vector<OsEvent> events = hdrEvents(*ws, queue);
        CYSLYN_CHECK_EQ(events.size(), windows + 1);
        CYSLYN_CHECK(events[0].type == OsEventType::MonitorHdrChanged && !events[0].window.isValid() && events[0].timestampNs != 0);
        for (const OsEvent& e : events) {
            CYSLYN_CHECK(e.hdr.monitor == where && e.hdr.enabled == enabled);
            CYSLYN_CHECK(e.hdr.sdrWhiteLevel == white && e.hdr.hdrHeadroom == headroom);
        }
        for (std::size_t i = 1; i < events.size(); ++i) CYSLYN_CHECK(events[i].type == OsEventType::WindowHdrStateChanged);
        if (simulated) { // and whoever asks after the event gets the same answer
            const HdrCapabilities hdr = ws->monitorInfo(where)->hdr;
            CYSLYN_CHECK(hdr.hdrEnabled == enabled && hdr.sdrWhiteLevel == white && hdr.hdrHeadroom == headroom);
        }
    };
    setDisplayHdr(monitor, 2.5f, 4.0f);
    expectChange(q, monitor, true, 2.5f, 4.0f, 2);
    setDisplayHdr(monitor, 2.5f, 4.0f);
    CYSLYN_CHECK(hdrEvents(*ws, q).empty());
    setDisplayHdr(monitor, 3.0f, 4.0f); // the SDR brightness of Windows
    expectChange(q, monitor, true, 3.0f, 4.0f, 2);
    EventQueue one({1, 64}); // nothing lost nor repeated when there is room for one event at a time
    setDisplayHdr(monitor, 1.0f, 1.0f);
    expectChange(one, monitor, false, 1.0f, 1.0f, 2);
    setDisplayHdr(monitor, 2.5f, 4.0f); // on and off again before the poll: the monitor has not changed
    setDisplayHdr(monitor, 1.0f, 1.0f);
    for (const OsEvent& e : hdrEvents(*ws, q)) CYSLYN_CHECK(e.type == OsEventType::WindowHdrStateChanged && !e.hdr.enabled);

    if (!simulated) return;
    // A second display. SDL says nothing as long as it has no window; the first window there tells what happened.
    SDL_DisplayMode mode{};
    mode.w = 1920;
    mode.h = 1080;
    const MonitorId second{SDL_AddBasicVideoDisplay(&mode)};
    CYSLYN_CHECK(second.isValid() && ws->monitors().size() == 2);
    setDisplayHdr(second, 2.0f, 5.0f);
    CYSLYN_CHECK(hdrEvents(*ws, q).empty());
    WindowDesc desc;
    desc.size = {320, 240};
    desc.flags = WindowFlags::Hidden;
    desc.monitor = second;
    auto b = ws->createWindow(desc);
    CYSLYN_CHECK_OK(b);
    CYSLYN_CHECK(ws->windowState(*b)->monitor == second && ws->windowState(*b)->hdrEnabled);
    expectChange(q, second, true, 2.0f, 5.0f, 1);
    CYSLYN_CHECK(!ws->monitorInfo(monitor)->hdr.hdrEnabled);
    CYSLYN_CHECK_OK(ws->createWindow(desc)); // nothing new for the next ones
    CYSLYN_CHECK(hdrEvents(*ws, q).empty());
    setDisplayHdr(second, 1.0f, 1.0f);
    CYSLYN_CHECK_OK(ws->createWindow(desc)); // created before the poll: it must not hide the change
    expectChange(q, second, false, 1.0f, 1.0f, 3);
}

struct LogCapture {
    LogCapture() {
        SDL_GetLogOutputFunction(&previous, &previousUser);
        SDL_SetLogOutputFunction(&LogCapture::write, this);
    }
    ~LogCapture() { SDL_SetLogOutputFunction(previous, previousUser); }
    static void SDLCALL write(void* user, int, SDL_LogPriority priority, const char* message) {
        if (priority == SDL_LOG_PRIORITY_WARN) static_cast<LogCapture*>(user)->warnings.emplace_back(message);
    }
    std::vector<std::string> warnings;
    SDL_LogOutputFunction previous = nullptr;
    void* previousUser = nullptr;
};

void countLiveFrames(const OsEvent& e, void* user) {
    if (e.type == OsEventType::WindowExposed && e.windowData.x == 1) ++*static_cast<int*>(user);
}

/// A1: during a live move/resize the window freezes unless the host draws from the immediate callback. Development
/// builds say so, once, when it happens; never when the callback is there.
void frozenWindowWarning() {
    struct Case {
        const char* setting;
        bool callback;
        std::size_t warnings;
    };
#ifdef NDEBUG
    const Case byDefault{nullptr, false, 0};
#else
    const Case byDefault{nullptr, false, 1};
#endif
    for (const Case& c : {byDefault, Case{"1", false, 1}, Case{"1", true, 0}, Case{"0", false, 0}}) {
        SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "CYSLYN_DEV_WARNINGS");
        if (c.setting) CYSLYN_CHECK(SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "CYSLYN_DEV_WARNINGS", c.setting, true));
        LogCapture log;
        int frames = 0;
        WindowSystemDesc desc;
        if (c.callback) {
            desc.immediateCallback = &countLiveFrames;
            desc.immediateUser = &frames;
        }
        auto ws = makeSdl3(desc);
        const WindowId window = makeWindow(*ws);
        SDL_Event exposed{};
        exposed.type = SDL_EVENT_WINDOW_EXPOSED;
        exposed.window.windowID = window.value;
        CYSLYN_CHECK(SDL_PushEvent(&exposed)); // an ordinary redraw request
        CYSLYN_CHECK(log.warnings.empty());
        exposed.window.data1 = 1; // sent by SDL from the modal loop of the OS
        CYSLYN_CHECK(SDL_PushEvent(&exposed) && SDL_PushEvent(&exposed));
        CYSLYN_CHECK_EQ(log.warnings.size(), c.warnings);
        CYSLYN_CHECK(c.warnings == 0 || log.warnings[0].find("immediateCallback") != std::string::npos);
        CYSLYN_CHECK_EQ(frames, c.callback ? 2 : 0);
    }
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "CYSLYN_DEV_WARNINGS");
}

/// A1, on a real Windows desktop only: the messages Windows sends around a title bar drag do reach the callback.
void liveMoveReachesTheCallback() {
#if defined(_WIN32)
    int frames = 0;
    WindowSystemDesc desc;
    desc.immediateCallback = &countLiveFrames;
    desc.immediateUser = &frames;
    auto ws = makeSdl3(desc);
    if (ws->platform() != NativePlatform::Win32) return;
    const HWND hwnd = static_cast<HWND>(ws->nativeHandle(makeWindow(*ws))->hwnd);
    EventQueue q;
    drain(*ws, q);
    CYSLYN_CHECK_EQ(frames, 0);
    SendMessageW(hwnd, WM_ENTERSIZEMOVE, 0, 0);
    for (int i = 0; i < 100 && frames < 3; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        drain(*ws, q);
    }
    SendMessageW(hwnd, WM_EXITSIZEMOVE, 0, 0);
    CYSLYN_CHECK(frames >= 3);
#endif
}

} // namespace

void sdl3EventsRegression() {
    manyDroppedFiles();
    overflowKeepsEveryOrder();
    manySelectedFiles();
    childrenGoWithTheirParent();
    dialogAnswerWakesTheWait();
    monitorHdrFollowsTheDisplay();
    frozenWindowWarning();
    liveMoveReachesTheCallback();
}

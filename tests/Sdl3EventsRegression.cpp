// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// Event delivery of the SDL3 backend: nothing is lost, cut or reordered when an EventQueue fills up. Same driver
// rules as the smoke suite: "offscreen" unless CYSLYN_TEST_VIDEO_DRIVER is set, hidden windows on a real desktop.
#include "TestHarness.h"

#include <cyslyn/CySlyn.h>

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

// Internal to SDL, exported by the static library: what every video driver calls for a dropped file. Unlike
// SDL_PushEvent(), it stores the path in SDL's temporary memory, whose lifetime follows the event.
extern "C" bool SDL_SendDropFile(SDL_Window* window, const char* source, const char* file);
extern "C" bool SDL_SendDropComplete(SDL_Window* window);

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

} // namespace

void sdl3EventsRegression() {
    manyDroppedFiles();
    overflowKeepsEveryOrder();
}

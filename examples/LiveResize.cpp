// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// A window that keeps drawing while the user drags or resizes it. Copy this pattern into your main loop.
//
// Windows (and macOS) run their own loop from the moment the title bar or a border is held until it is released:
// pollEvents() does not return and the image freezes. During that time CySlyn calls
// WindowSystemDesc::immediateCallback with WindowExposed and windowData.x == 1, about every 10 ms on Windows. Draw one
// frame from there, with the same function as the main loop.
//
// The frame of this example is a counter in the title bar: hold the title bar, it must go on. The Vulkan version is in
// VulkanSurfaceBootstrap.cpp.
#include "ExampleArgs.h"

using namespace cyslyn;

namespace {

struct App {
    WindowSystem* ws = nullptr;
    WindowId window{};
    std::uint64_t frames = 0;
    std::uint64_t liveFrames = 0; ///< Frames that a frozen window would have missed.
};

/// One frame of the application: update, render, present.
void drawFrame(App& app) {
    // Read the size here. WindowPixelSizeChanged is still waiting for pollEvents() during a live resize.
    const auto state = app.ws->windowState(app.window);
    if (!state || state->framebufferSize.isEmpty()) return;
    ++app.frames;
    const std::string title = "CySlyn live resize - frame " + std::to_string(app.frames) + " (" + std::to_string(app.liveFrames) +
                              " while dragging) - " + std::to_string(state->framebufferSize.width) + "x" +
                              std::to_string(state->framebufferSize.height);
    app.ws->setWindowTitle(app.window, title);
}

/// Runs inside pollEvents(), on its thread for WindowExposed. Do not poll events nor destroy the window from here.
void onImmediate(const OsEvent& event, void* user) {
    App& app = *static_cast<App*>(user);
    if (event.type != OsEventType::WindowExposed || !app.ws || !(event.window == app.window)) return;
    ++app.liveFrames;
    drawFrame(app);
}

} // namespace

int main(int argc, char** argv) {
    const example::Args args = example::parse(argc, argv);
    App app; // outlives the WindowSystem, which holds its address
    WindowSystemDesc desc = example::systemDesc(args, "CySlyn LiveResize");
    desc.immediateCallback = &onImmediate; // the one line that is easy to forget
    desc.immediateUser = &app;
    auto created = WindowSystem::create(desc);
    if (!created) {
        std::printf("WindowSystem::create failed: %s\n", created.status().message());
        return 1;
    }
    WindowSystem& ws = *created.value();
    WindowDesc windowDesc;
    windowDesc.title = "CySlyn live resize";
    windowDesc.size = {960, 540};
    auto window = ws.createWindow(windowDesc);
    if (!window) {
        std::printf("createWindow failed: %s\n", window.status().message());
        return 1;
    }
    app.window = *window;
    app.ws = &ws; // the callback may draw from now on

    EventQueue queue;
    bool running = true;
    for (int frame = 0; running && (args.frames == 0 || frame < args.frames); ++frame) {
        queue.clear();
        ws.waitEvents(queue, 16);
        for (const OsEvent& e : queue.events()) {
            if (e.type == OsEventType::QuitRequested || e.type == OsEventType::WindowCloseRequested) running = false;
        }
        drawFrame(app);
    }
    std::printf("%llu frames, %llu of them while the window was dragged\n", static_cast<unsigned long long>(app.frames),
                static_cast<unsigned long long>(app.liveFrames));
    return 0;
}

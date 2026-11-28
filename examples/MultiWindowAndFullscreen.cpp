// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// Two windows (main + custom-chrome tool palette), live mode switching and raw event logging.
//   F11        Windowed <-> BorderlessFullscreen
//   Alt+Enter  Windowed <-> ExclusiveFullscreen (desktop resolution, highest refresh rate)
//   F1..F4     cursor mode Normal / Hidden / Confined / LockedRelative
//   Esc        quit (closing the main window also quits; closing the palette only hides it)
// CySlyn only reports raw events: the key handling below is application logic (CyPylor's job in Cyngine).
#include "ExampleArgs.h"

#include <chrono>
#include <thread>

using namespace cyslyn;

namespace {

void logEvent(const EventQueue& q, const OsEvent& e) {
    switch (e.type) {
    case OsEventType::MouseMotion:
    case OsEventType::WindowExposed:
        return; // too chatty
    case OsEventType::WindowResized:
    case OsEventType::WindowPixelSizeChanged:
        std::printf("[%u] %s %ux%u\n", e.window.value, osEventTypeName(e.type), e.windowData.width, e.windowData.height);
        return;
    case OsEventType::WindowDisplayScaleChanged:
        std::printf("[%u] %s %.2f\n", e.window.value, osEventTypeName(e.type), e.windowData.scale);
        return;
    case OsEventType::KeyDown:
    case OsEventType::KeyUp:
        std::printf("[%u] %s scancode=0x%02X (%.*s) keycode=0x%X%s\n", e.window.value, osEventTypeName(e.type),
                    static_cast<unsigned>(e.key.scancode), static_cast<int>(scancodeName(e.key.scancode).size()),
                    scancodeName(e.key.scancode).data(), e.key.keycode, e.key.repeat ? " (repeat)" : "");
        return;
    case OsEventType::TextInput:
    case OsEventType::DropFile:
    case OsEventType::DropText: {
        const std::string_view text = q.text(e.type == OsEventType::TextInput ? e.text.text : e.drop.text);
        std::printf("[%u] %s \"%.*s\"\n", e.window.value, osEventTypeName(e.type), static_cast<int>(text.size()), text.data());
        return;
    }
    default:
        std::printf("[%u] %s\n", e.window.value, osEventTypeName(e.type));
    }
}

void toggleMode(WindowSystem& ws, WindowId window, WindowMode target) {
    const WindowMode current = ws.windowState(window).value().mode;
    const WindowMode next = current == target ? WindowMode::Windowed : target;
    DisplayMode exclusive{};
    if (next == WindowMode::ExclusiveFullscreen) {
        // Desktop resolution at the highest refresh rate the monitor offers (e.g. 144/240/360 Hz).
        const MonitorId monitor = ws.windowState(window).value().monitor;
        exclusive.size = ws.monitorInfo(monitor).value().desktopMode.size;
        if (auto modes = ws.displayModes(monitor)) {
            for (const DisplayMode& m : *modes) {
                if (m.size == exclusive.size && m.refreshRateMilliHz > exclusive.refreshRateMilliHz) exclusive = m;
            }
        }
    }
    const Status s = ws.setWindowMode(window, next, next == WindowMode::ExclusiveFullscreen ? &exclusive : nullptr);
    std::printf("-> %s %s (%s)\n", example::modeName(next), s ? "ok" : "failed", s.message());
}

} // namespace

int main(int argc, char** argv) {
    const example::Args args = example::parse(argc, argv);
    auto created = WindowSystem::create(example::systemDesc(args, "CySlyn MultiWindowAndFullscreen"));
    if (!created) {
        std::printf("WindowSystem::create failed: %s\n", created.status().message());
        return 1;
    }
    WindowSystem& ws = *created.value();
    std::printf("CySlyn %s, backend %s\n", kVersionString, ws.backendName());

    WindowDesc mainDesc;
    mainDesc.title = "CySlyn - main (F11 / Alt+Enter / F1-F4 / Esc)";
    mainDesc.size = {1280, 720};
    mainDesc.minSize = {640, 360};
    auto mainWindow = ws.createWindow(mainDesc);
    if (!mainWindow) {
        std::printf("createWindow failed: %s\n", mainWindow.status().message());
        return 1;
    }

    WindowDesc paletteDesc;
    paletteDesc.title = "CySlyn - palette";
    paletteDesc.size = {320, 480};
    paletteDesc.centered = false;
    paletteDesc.position = {80, 80};
    paletteDesc.parent = *mainWindow;
    paletteDesc.flags = WindowFlags::Resizable | WindowFlags::HighPixelDensity | WindowFlags::CustomChrome | WindowFlags::Utility;
    paletteDesc.chrome.captionHeight = 28;
    paletteDesc.chrome.resizeBorder = 6;
    paletteDesc.chrome.clientRegionCount = 1;
    paletteDesc.chrome.clientRegions[0] = {320 - 3 * 28, 0, 3 * 28, 28}; // caption buttons stay clickable
    auto palette = ws.createWindow(paletteDesc);
    if (!palette) std::printf("palette window unavailable: %s\n", palette.status().message());

    EventQueue queue;
    bool running = true;
    for (int frame = 0; running && (args.frames == 0 || frame < args.frames); ++frame) {
        queue.clear();
        ws.waitEvents(queue, 16);
        for (const OsEvent& e : queue.events()) {
            logEvent(queue, e);
            if (e.type == OsEventType::QuitRequested) running = false;
            if (e.type == OsEventType::WindowCloseRequested) {
                if (e.window == *mainWindow) {
                    running = false;
                } else {
                    ws.hideWindow(e.window);
                }
            }
            if (e.type == OsEventType::KeyDown && !e.key.repeat) {
                if (e.key.scancode == Scancode::Escape) running = false;
                if (e.key.scancode == Scancode::F11) toggleMode(ws, *mainWindow, WindowMode::BorderlessFullscreen);
                if (e.key.scancode == Scancode::Return && hasAny(e.key.mods, KeyMod::Alt)) {
                    toggleMode(ws, *mainWindow, WindowMode::ExclusiveFullscreen);
                }
                const Scancode modes[] = {Scancode::F1, Scancode::F2, Scancode::F3, Scancode::F4};
                for (int i = 0; i < 4; ++i) {
                    if (e.key.scancode == modes[i]) {
                        const Status s = ws.setCursorMode(e.window, static_cast<CursorMode>(i));
                        std::printf("-> cursor mode %d: %s\n", i, s.message());
                    }
                }
            }
        }
        // Scripted tour for automated runs (--frames): borderless, exclusive, back to windowed.
        if (args.frames > 0) {
            if (frame == args.frames / 4) toggleMode(ws, *mainWindow, WindowMode::BorderlessFullscreen);
            if (frame == args.frames / 2) toggleMode(ws, *mainWindow, WindowMode::ExclusiveFullscreen);
            if (frame == 3 * args.frames / 4) {
                const Status s = ws.setWindowMode(*mainWindow, WindowMode::Windowed);
                std::printf("-> Windowed %s\n", s.message());
            }
        }
        if (HeadlessControl* h = ws.headless(); h && frame == 1) {
            h->injectKey(*mainWindow, Scancode::W, true);
            h->simulateResize(*mainWindow, {1600, 900});
        }
    }
    const WindowState st = ws.windowState(*mainWindow).value();
    std::printf("final: %s logical %ux%u framebuffer %ux%u density %.2f scale %.2f\n", example::modeName(st.mode),
                st.logicalSize.width, st.logicalSize.height, st.framebufferSize.width, st.framebufferSize.height,
                st.pixelDensity, st.displayScale);
    return 0;
}

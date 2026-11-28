// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// Android link-closure check: built as libmain.so with the NDK's default -Wl,--no-undefined, so every symbol of
// CySlyn::Core + CySlyn::VulkanSurface + the private static SDL3 must resolve against Android system libraries.
// SDL3's SDLActivity (Java, shipped by the consumer APK) loads libmain.so and calls SDL_main on its thread.
// This is also the minimal Android lifecycle skeleton consumers can copy (see docs/ConsumerHandoff.md).
#include <cyslyn/CySlyn.h>
#include <cyslyn/gpu/VulkanSurface.h>

#include <cstdio>

namespace {

// Runs synchronously on the Java thread when Android pauses/resumes: release/recreate the VkSurfaceKHR here or
// flag the render thread; the same events are also queued for pollEvents().
void onImmediate(const cyslyn::OsEvent& e, void*) {
    std::printf("CySlyn immediate: %s\n", cyslyn::osEventTypeName(e.type));
}

} // namespace

extern "C" __attribute__((visibility("default"))) int SDL_main(int, char**) {
    using namespace cyslyn;
    WindowSystemDesc desc;
    desc.appName = "CySlyn Android link check";
    desc.immediateCallback = &onImmediate;
    auto ws = WindowSystem::create(desc);
    if (!ws) return 1;
    WindowDesc wd;
    wd.mode = WindowMode::BorderlessFullscreen; // Android windows are always fullscreen
    wd.surfaceApi = SurfaceApi::Vulkan;
    auto window = ws.value()->createWindow(wd);
    if (!window) return 2;
    auto extensions = requiredVulkanInstanceExtensions(*ws.value());
    EventQueue queue;
    bool running = true;
    while (running) {
        queue.clear();
        ws.value()->waitEvents(queue, 100);
        for (const OsEvent& e : queue.events()) {
            if (e.type == OsEventType::QuitRequested || e.type == OsEventType::AppTerminating) running = false;
        }
    }
    return extensions ? 0 : 3;
}

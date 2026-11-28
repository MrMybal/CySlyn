// Installed-package smoke test: only <cyslyn/...> is included; SDL3 must stay invisible to the consumer.
#include <cyslyn/CySlyn.h>
#include <cyslyn/gpu/VulkanSurface.h>

#if defined(SDL_h_) || defined(SDL_stdinc_h_) || defined(_WINDOWS_) || defined(VULKAN_H_)
#error "an installed CySlyn header leaked SDL3 / OS / Vulkan headers"
#endif

#include <cstdio>
#include <string>

int main() {
    using namespace cyslyn;
    std::printf("consumer: CySlyn %s (linked %u.%u.%u), SDL3 backend compiled: %s\n", kVersionString, linkedVersion().major,
                linkedVersion().minor, linkedVersion().patch, WindowSystem::isBackendAvailable(BackendKind::Sdl3) ? "yes" : "no");

    // 1. Headless: always available (CI, servers).
    WindowSystemDesc nullDesc;
    nullDesc.backend = BackendKind::Null;
    auto headless = WindowSystem::create(nullDesc);
    if (!headless) return 1;
    auto window = headless.value()->createWindow({});
    if (!window) return 2;
    headless.value()->headless()->injectKey(*window, Scancode::W, true);
    EventQueue queue;
    headless.value()->pollEvents(queue);
    bool sawKey = false;
    for (const OsEvent& e : queue.events()) sawKey = sawKey || (e.type == OsEventType::KeyDown && e.key.scancode == Scancode::W);
    if (!sawKey) return 3;
    headless.value().reset();

    // README-style C++20 designated initializers must stay warning-free (/W4 /WX, -Wextra -Werror).
    auto readme = WindowSystem::create({.backend = BackendKind::Null, .appName = "consumer"});
    if (!readme || !readme.value()->createWindow({.title = "Hello CySlyn", .size = {640, 360}})) return 6;
    readme.value().reset();

#if CONSUMER_HAS_SDL3
    // 2. Private SDL3 backend through the installed archives (offscreen: no screen needed).
    WindowSystemDesc sdlDesc;
    sdlDesc.backend = BackendKind::Sdl3;
    sdlDesc.videoDriver = "offscreen";
    auto sdl = WindowSystem::create(sdlDesc);
    if (!sdl) {
        std::printf("SDL3 backend failed: %s\n", sdl.status().message());
        return 4;
    }
    WindowDesc wd;
    wd.flags = WindowFlags::Hidden;
    auto sdlWindow = sdl.value()->createWindow(wd);
    if (!sdlWindow) return 5;
    std::printf("consumer: %s, %zu monitor(s), window %u framebuffer %ux%u\n", sdl.value()->backendName(),
                sdl.value()->monitors().size(), sdlWindow->value, sdl.value()->windowState(*sdlWindow)->framebufferSize.width,
                sdl.value()->windowState(*sdlWindow)->framebufferSize.height);
#endif
    std::printf("consumer: OK\n");
    return 0;
}

---
id: quickstart
title: First window
description: Build the library and create a window with checked error handling.
section: Manual
order: 10
parent: overview
revision: 1
---

## Requirements {#requirements}

Use CMake 3.24+, a C++20 compiler and Python 3 for the helper scripts. Windows presets use Visual Studio 2022;
portable presets use Ninja. Supply SDL3 sources locally through `CYSLYN_SDL3_SOURCE_DIR`, a local
`third_party/sdl3/` checkout or an installed static SDL3 package. CySlyn never downloads SDL3 during its build.

```sh
python scripts/build.py --install build/install
```

Add the install prefix to your application's `CMAKE_PREFIX_PATH` and link [the exported targets](doc:integration#targets).
For a screen-free build, select `windows-x64-headless` on Windows or `portable-headless` elsewhere.

## First window {#first-window}

Link this complete program with `CySlyn::CySlyn`. Every fallible call is checked before accessing its value.

```cpp
#include <cyslyn/CySlyn.h>
#include <cstdio>
#include <utility>

int main() {
    auto created = cyslyn::WindowSystem::create();
    if (!created) {
        std::fprintf(stderr, "%s\n", created.status().message());
        return 1;
    }
    auto ws = std::move(created).value();
    auto window = ws->createWindow({.title = "Hello CySlyn"});
    if (!window) {
        std::fprintf(stderr, "%s\n", window.status().message());
        return 1;
    }
    cyslyn::EventQueue queue;
    bool running = true;
    while (running) {
        queue.clear();
        auto status = ws->waitEvents(queue, 16);
        if (!status) {
            std::fprintf(stderr, "%s\n", status.message());
            return 1;
        }
        for (const auto& event : queue.events())
            if (event.type == cyslyn::OsEventType::QuitRequested)
                running = false;
    }
    return 0;
}
```

One window should appear. Closing the last window produces `QuitRequested` by default and ends the loop.
The system owns its windows and destroys them at teardown. For multi-window applications, handle
`WindowCloseRequested` and call `destroyWindow(event.window)` after application cleanup.

## Continue {#next}

Operate the system on the same thread. Pump events before rendering, and use framebuffer pixels for render
targets. Continue with [event lifetimes](doc:events#queue) and [DPI](doc:displays#dpi).
If creation fails, read its status message and follow [backend troubleshooting](doc:troubleshooting#backend).

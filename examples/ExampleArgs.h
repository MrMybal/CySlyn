// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// Tiny shared command line for the examples:
//   --headless        use the Null backend (no screen needed)
//   --driver <name>   SDL3 video driver hint (windows, x11, wayland, cocoa, offscreen...)
//   --frames <n>      run n frames then quit (automated runs); 0 = until the window is closed
#pragma once

#include <cyslyn/CySlyn.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace example {

struct Args {
    bool headless = false;
    std::string driver;
    int frames = 0;
};

inline Args parse(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--headless") == 0) {
            a.headless = true;
        } else if (std::strcmp(argv[i], "--driver") == 0 && i + 1 < argc) {
            a.driver = argv[++i];
        } else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            a.frames = std::atoi(argv[++i]);
        }
    }
    return a;
}

inline cyslyn::WindowSystemDesc systemDesc(const Args& a, const char* appName) {
    cyslyn::WindowSystemDesc d;
    d.backend = a.headless ? cyslyn::BackendKind::Null : cyslyn::BackendKind::Auto;
    d.videoDriver = a.driver;
    d.appName = appName;
    d.appId = "org.cyngine.cyslyn.examples";
    return d;
}

inline const char* modeName(cyslyn::WindowMode m) {
    switch (m) {
    case cyslyn::WindowMode::Windowed: return "Windowed";
    case cyslyn::WindowMode::BorderlessFullscreen: return "BorderlessFullscreen";
    case cyslyn::WindowMode::ExclusiveFullscreen: return "ExclusiveFullscreen";
    }
    return "?";
}

} // namespace example

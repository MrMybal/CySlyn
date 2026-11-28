// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cstdint>

namespace cyslyn {

enum class NativePlatform : std::uint8_t {
    None = 0,
    Headless,  ///< Null backend: no OS window.
    Win32,
    X11,
    Wayland,
    Cocoa,
    UIKit,
    Android,
};

/// Opaque OS handles of a window, without including any OS header. Only the fields matching `platform`
/// are set; everything else is null. Cast them yourself in platform code:
///   Win32   : hwnd = HWND, hinstance = HINSTANCE
///   X11     : display = Display*, x11Window = ::Window (XID)
///   Wayland : display = wl_display*, surface = wl_surface*
///   Cocoa   : window = NSWindow*  (and metalView is null unless created by the caller)
///   UIKit   : window = UIWindow*
///   Android : window = ANativeWindow* (only valid between AppDidEnterForeground and AppWillEnterBackground)
/// The handles are owned by CySlyn and remain valid until the window is destroyed.
struct NativeWindowHandle {
    NativePlatform platform = NativePlatform::None;
    void* hwnd = nullptr;
    void* hinstance = nullptr;
    void* display = nullptr;
    void* surface = nullptr;
    void* window = nullptr;
    std::uint64_t x11Window = 0;
};

} // namespace cyslyn

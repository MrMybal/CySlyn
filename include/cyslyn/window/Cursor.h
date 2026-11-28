// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cyslyn/core/Types.h>

#include <cstdint>

namespace cyslyn {

/// Per-window pointer behaviour.
enum class CursorMode : std::uint8_t {
    Normal = 0,      ///< Visible, free to leave the window.
    Hidden,          ///< Invisible while over the window, still absolute and free.
    Confined,        ///< Visible, cannot leave the window (or confineRect), absolute positions (RTS/MOBA edge pan).
    LockedRelative,  ///< Hidden, locked in place, only raw relative deltas (FPS camera). Unaccelerated by default.
};

/// Standard OS cursors (values identical to SDL_SystemCursor).
enum class SystemCursor : std::uint8_t {
    Default = 0,
    Text,
    Wait,
    Crosshair,
    Progress,
    ResizeNWSE,
    ResizeNESW,
    ResizeEW,
    ResizeNS,
    Move,
    NotAllowed,
    Pointer,
    ResizeNW,
    ResizeN,
    ResizeNE,
    ResizeE,
    ResizeSE,
    ResizeS,
    ResizeSW,
    ResizeW,
    Count,
};

/// Custom colour cursor. `pixels` is tightly packed RGBA8 (non-premultiplied), row-major, top-down.
/// The data is copied by createCustomCursor.
struct CustomCursorDesc {
    const std::uint8_t* pixels = nullptr;
    Extent2D size{};
    Point2D hotspot{};
};

} // namespace cyslyn

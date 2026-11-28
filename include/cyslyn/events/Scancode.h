// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cstdint>
#include <string_view>

namespace cyslyn {

/// Physical key position, layout independent.
/// Values are USB HID Usage Page 0x07 (Keyboard/Keypad) usage IDs, plus the SDL3 extensions (>= 257) for
/// media/mobile keys. They are numerically identical to SDL_Scancode (SDL 3.x) and to CyPylor's Scancode,
/// so a value can cross the CySlyn -> CyPylor boundary with a plain static_cast (no lookup table).
/// Scancode::W is the key *right of Q on a QWERTY board*: it is labelled "Z" on AZERTY (see
/// WindowSystem::getLocalizedKeyName).
enum class Scancode : std::uint16_t {
#define CYSLYN_SCANCODE_X(name, value, label) name = value,
#include <cyslyn/events/ScancodeList.inl>
#undef CYSLYN_SCANCODE_X
};

/// Upper bound (exclusive) of scancode values; matches SDL_SCANCODE_COUNT.
inline constexpr std::uint16_t kScancodeCount = 512;

/// Number of named scancodes in the table (Unknown included).
inline constexpr std::uint16_t kScancodeTableSize = 0
#define CYSLYN_SCANCODE_X(name, value, label) +1
#include <cyslyn/events/ScancodeList.inl>
#undef CYSLYN_SCANCODE_X
    ;

[[nodiscard]] constexpr std::uint16_t toUsbHidUsage(Scancode code) noexcept { return static_cast<std::uint16_t>(code); }

/// True for codes defined by the USB HID Keyboard/Keypad page (0x04..0xE7); false for SDL extensions.
[[nodiscard]] constexpr bool isUsbHidKeyboardPage(Scancode code) noexcept {
    const auto v = static_cast<std::uint16_t>(code);
    return v >= 4 && v <= 0xE7;
}

[[nodiscard]] constexpr bool isModifierScancode(Scancode code) noexcept {
    const auto v = static_cast<std::uint16_t>(code);
    return v >= 224 && v <= 231;
}

/// True if `value` is one of the enumerators above.
[[nodiscard]] bool isKnownScancode(std::uint16_t value) noexcept;

/// Stable, layout-independent English name ("A", "Left Shift", "Keypad 1"), identical to SDL_GetScancodeName.
/// Empty for Unknown/unassigned values. Never localized: use WindowSystem::getLocalizedKeyName for UI.
[[nodiscard]] std::string_view scancodeName(Scancode code) noexcept;

/// Reverse lookup (case-insensitive ASCII). Returns Scancode::Unknown when not found.
[[nodiscard]] Scancode scancodeFromName(std::string_view name) noexcept;

/// Keyboard modifier bitmask, values identical to SDL_Keymod.
enum class KeyMod : std::uint16_t {
    None = 0x0000,
    LeftShift = 0x0001,
    RightShift = 0x0002,
    Level5 = 0x0004,
    LeftCtrl = 0x0040,
    RightCtrl = 0x0080,
    LeftAlt = 0x0100,
    RightAlt = 0x0200,
    LeftGui = 0x0400,
    RightGui = 0x0800,
    NumLock = 0x1000,
    CapsLock = 0x2000,
    AltGr = 0x4000,
    ScrollLock = 0x8000,
    Ctrl = LeftCtrl | RightCtrl,
    Shift = LeftShift | RightShift,
    Alt = LeftAlt | RightAlt,
    Gui = LeftGui | RightGui,
};

[[nodiscard]] constexpr KeyMod operator|(KeyMod a, KeyMod b) noexcept {
    return static_cast<KeyMod>(static_cast<std::uint16_t>(a) | static_cast<std::uint16_t>(b));
}
[[nodiscard]] constexpr KeyMod operator&(KeyMod a, KeyMod b) noexcept {
    return static_cast<KeyMod>(static_cast<std::uint16_t>(a) & static_cast<std::uint16_t>(b));
}
[[nodiscard]] constexpr bool hasAny(KeyMod value, KeyMod mask) noexcept {
    return (static_cast<std::uint16_t>(value) & static_cast<std::uint16_t>(mask)) != 0;
}

/// Layout-dependent virtual key code, values identical to SDL_Keycode: the Unicode code point of the
/// unshifted character for printable keys ('z' for Scancode::W on AZERTY), or (scancode | kKeycodeScancodeMask).
using Keycode = std::uint32_t;
inline constexpr Keycode kKeycodeScancodeMask = 1u << 30;

} // namespace cyslyn

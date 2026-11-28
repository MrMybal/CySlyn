// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// 1:1 parity between cyslyn::Scancode (USB HID page 0x07) and SDL_Scancode, plus modifier/button/keycode values,
// stable names and the live layout mapping of the SDL3 backend.
#include "TestHarness.h"

#include <cyslyn/CySlyn.h>

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace cyslyn;

namespace {

#define CYSLYN_PARITY_X(cy, sdl) static_assert(static_cast<int>(Scancode::cy) == static_cast<int>(sdl), #cy " != " #sdl);
#include "ScancodeParityTable.inl"
#undef CYSLYN_PARITY_X

static_assert(static_cast<unsigned>(KeyMod::Ctrl) == SDL_KMOD_CTRL);
static_assert(static_cast<unsigned>(KeyMod::Shift) == SDL_KMOD_SHIFT);
static_assert(static_cast<unsigned>(KeyMod::Alt) == SDL_KMOD_ALT);
static_assert(static_cast<unsigned>(KeyMod::Gui) == SDL_KMOD_GUI);
static_assert(static_cast<unsigned>(KeyMod::NumLock) == SDL_KMOD_NUM);
static_assert(static_cast<unsigned>(KeyMod::CapsLock) == SDL_KMOD_CAPS);
static_assert(static_cast<unsigned>(KeyMod::Level5) == SDL_KMOD_LEVEL5);
static_assert(buttonMask(MouseButton::Left) == SDL_BUTTON_LMASK);
static_assert(buttonMask(MouseButton::Middle) == SDL_BUTTON_MMASK);
static_assert(buttonMask(MouseButton::Right) == SDL_BUTTON_RMASK);
static_assert(buttonMask(MouseButton::X1) == SDL_BUTTON_X1MASK);
static_assert(buttonMask(MouseButton::X2) == SDL_BUTTON_X2MASK);
static_assert(kScancodeCount == SDL_SCANCODE_COUNT);

std::string videoDriver() {
    const char* forced = std::getenv("CYSLYN_TEST_VIDEO_DRIVER");
    return forced && *forced ? forced : "offscreen";
}

} // namespace

void scancodeParityRegression() {
    int pairs = 0;
#define CYSLYN_PARITY_X(cy, sdl)                                                         \
    CYSLYN_CHECK_EQ(static_cast<int>(Scancode::cy), static_cast<int>(sdl));              \
    ++pairs;
#include "ScancodeParityTable.inl"
#undef CYSLYN_PARITY_X
    CYSLYN_CHECK_EQ(pairs, static_cast<int>(kScancodeTableSize));

    // Names and reverse lookup must match SDL for every value of the scancode space.
    for (int v = 0; v < SDL_SCANCODE_COUNT; ++v) {
        const auto code = static_cast<Scancode>(v);
        const std::string sdlName = SDL_GetScancodeName(static_cast<SDL_Scancode>(v));
        CYSLYN_CHECK(std::string(scancodeName(code)) == sdlName);
        if (!sdlName.empty()) {
            CYSLYN_CHECK(static_cast<int>(scancodeFromName(sdlName)) == static_cast<int>(SDL_GetScancodeFromName(sdlName.c_str())));
        }
    }

    // Live layout mapping through the private backend must equal raw SDL3 for every key.
    WindowSystemDesc desc;
    desc.backend = BackendKind::Sdl3;
    desc.videoDriver = videoDriver();
    auto created = WindowSystem::create(desc);
    CYSLYN_CHECK_OK(created);
    WindowSystem& ws = *created.value();
    for (int v = 0; v < SDL_SCANCODE_COUNT; ++v) {
        if (!isKnownScancode(static_cast<std::uint16_t>(v))) continue;
        const auto code = static_cast<Scancode>(v);
        const SDL_Keycode sdlKey = SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(v), SDL_KMOD_NONE, false);
        CYSLYN_CHECK_EQ(ws.keycodeFromScancode(code), static_cast<Keycode>(sdlKey));
        CYSLYN_CHECK_EQ(ws.keycodeFromScancode(code, KeyMod::LeftShift),
                        static_cast<Keycode>(SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(v), SDL_KMOD_LSHIFT, false)));
        if (sdlKey != SDLK_UNKNOWN) {
            CYSLYN_CHECK(static_cast<int>(ws.scancodeFromKeycode(sdlKey)) == static_cast<int>(SDL_GetScancodeFromKey(sdlKey, nullptr)));
            const char* sdlName = SDL_GetKeyName(sdlKey);
            if (sdlName && *sdlName) CYSLYN_CHECK(*ws.localizedKeyName(code) == sdlName);
        }
    }
    const std::string w = *ws.localizedKeyName(Scancode::W);
    CYSLYN_CHECK(w == "W" || w == "Z"); // "Z" on AZERTY hosts, "W" on QWERTY/QWERTZ
    std::printf("    host layout: Scancode::W -> \"%s\", Scancode::Q -> \"%s\", Scancode::Semicolon -> \"%s\" (%s)\n", w.c_str(),
                ws.localizedKeyName(Scancode::Q)->c_str(), ws.localizedKeyName(Scancode::Semicolon)->c_str(), ws.backendName());
}

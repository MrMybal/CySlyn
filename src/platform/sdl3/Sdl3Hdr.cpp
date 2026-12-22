// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// HDR state of windows and monitors. SDL3 reports HDR on/off, SDR white and headroom, and keeps them up to date for
// windows only: SDL_PROP_DISPLAY_HDR_ENABLED_BOOLEAN is written once, when the display appears. On Windows the DXGI 1.6
// output description gives the current state of any monitor, and the EDID peak / full-frame / minimum luminance (nits)
// that Cyveyl's AgX tone mapper needs. Other platforms keep 0 ("unknown") and rely on SDR white * headroom.
#include "Sdl3Backend.h"
#include "../../core/Trace.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_6.h>
#endif

namespace cyslyn::detail::sdl3 {

HdrPayload windowHdr(SDL_Window* window) noexcept {
    const SDL_PropertiesID props = SDL_GetWindowProperties(window);
    return {SDL_GetBooleanProperty(props, SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN, false),
            SDL_GetFloatProperty(props, SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT, 1.0f),
            SDL_GetFloatProperty(props, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1.0f), MonitorId{SDL_GetDisplayForWindow(window)}};
}

bool Sdl3Backend::isMonitorHdrNews(const HdrPayload& seen) {
    if (!seen.monitor.isValid()) return false;
    auto known = monitorHdr_.find(seen.monitor.value);
    if (known == monitorHdr_.end()) {
        const bool atStart = SDL_GetBooleanProperty(SDL_GetDisplayProperties(seen.monitor.value), SDL_PROP_DISPLAY_HDR_ENABLED_BOOLEAN, false);
        known = monitorHdr_.emplace(seen.monitor.value, atStart == seen.enabled ? seen : HdrPayload{atStart, 1.0f, 1.0f, seen.monitor}).first;
    }
    const HdrPayload& k = known->second;
    return k.enabled != seen.enabled || k.sdrWhiteLevel != seen.sdrWhiteLevel || k.hdrHeadroom != seen.hdrHeadroom;
}

#if defined(_WIN32)

namespace {
template <class T>
void releaseCom(T*& p) noexcept {
    if (p) {
        p->Release();
        p = nullptr;
    }
}
} // namespace

bool queryOutputLuminance(void* hmonitor, HdrCapabilities& hdr) noexcept {
    CYSLYN_TRACE_SCOPE("CySlyn.HDR.queryOutputLuminance");
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory)))) return false;
    bool found = false;
    IDXGIAdapter1* adapter = nullptr;
    for (UINT a = 0; !found && factory->EnumAdapters1(a, &adapter) != DXGI_ERROR_NOT_FOUND; ++a) {
        IDXGIOutput* output = nullptr;
        for (UINT o = 0; !found && adapter->EnumOutputs(o, &output) != DXGI_ERROR_NOT_FOUND; ++o) {
            IDXGIOutput6* output6 = nullptr;
            if (SUCCEEDED(output->QueryInterface(__uuidof(IDXGIOutput6), reinterpret_cast<void**>(&output6)))) {
                DXGI_OUTPUT_DESC1 desc{};
                if (SUCCEEDED(output6->GetDesc1(&desc)) && desc.Monitor == static_cast<HMONITOR>(hmonitor)) {
                    hdr.maxLuminanceNits = desc.MaxLuminance;
                    hdr.maxFullFrameLuminanceNits = desc.MaxFullFrameLuminance;
                    hdr.minLuminanceNits = desc.MinLuminance;
                    hdr.hdrEnabled = desc.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020; // as SDL does
                    found = true;
                }
                releaseCom(output6);
            }
            releaseCom(output);
        }
        releaseCom(adapter);
    }
    releaseCom(factory);
    return found;
}

#else

bool queryOutputLuminance(void*, HdrCapabilities&) noexcept { return false; }

#endif

} // namespace cyslyn::detail::sdl3

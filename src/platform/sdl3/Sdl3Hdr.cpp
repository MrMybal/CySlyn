// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// Panel luminance (nits) for HdrCapabilities. SDL3 reports HDR on/off, SDR white and headroom; on Windows the
// DXGI 1.6 output description adds the EDID peak / full-frame / minimum luminance that Cyveyl's AgX tone
// mapper needs. Other platforms keep 0 ("unknown") and rely on SDR white * headroom.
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

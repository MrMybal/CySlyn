// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
//
// Lists every monitor: bounds, work area, refresh rates (60-360 Hz), DPI scale, logical vs framebuffer density,
// HDR state and luminance (what Cyveyl's AgX tone mapper consumes), then the localized names of a few keys.
// --headless adds a simulated 4K 240 Hz HDR1000 monitor to show the same report without a screen.
#include "ExampleArgs.h"

#include <algorithm>
#include <set>

using namespace cyslyn;

namespace {

const char* orientationName(Orientation o) {
    switch (o) {
    case Orientation::Landscape: return "landscape";
    case Orientation::LandscapeFlipped: return "landscape-flipped";
    case Orientation::Portrait: return "portrait";
    case Orientation::PortraitFlipped: return "portrait-flipped";
    default: return "unknown";
    }
}

} // namespace

int main(int argc, char** argv) {
    const example::Args args = example::parse(argc, argv);
    auto created = WindowSystem::create(example::systemDesc(args, "CySlyn MonitorHdrInspector"));
    if (!created) {
        std::printf("WindowSystem::create failed: %s\n", created.status().message());
        return 1;
    }
    WindowSystem& ws = *created.value();
    if (HeadlessControl* h = ws.headless()) {
        MonitorInfo hdr;
        hdr.name = "Simulated 4K HDR1000";
        hdr.bounds = {1920, 0, 2560, 1440};
        hdr.desktopMode.size = {2560, 1440};
        hdr.desktopMode.refreshRateMilliHz = 240000;
        hdr.desktopMode.pixelDensity = 1.5f;
        hdr.contentScale = 1.5f;
        hdr.hdr = {true, 2.5f, 5.0f, 1000.0f, 600.0f, 0.05f};
        DisplayMode modes[2];
        modes[0] = hdr.desktopMode;
        modes[1] = hdr.desktopMode;
        modes[1].refreshRateMilliHz = 120000;
        h->addMonitor(hdr, modes);
    }
    std::printf("CySlyn %s, backend %s\n\n", kVersionString, ws.backendName());

    for (const MonitorInfo& m : ws.monitors()) {
        std::printf("Monitor %u: \"%s\"%s\n", m.id.value, m.name.c_str(), m.primary ? "  [primary]" : "");
        std::printf("  bounds      %d,%d %ux%u   work area %d,%d %ux%u   %s\n", m.bounds.x, m.bounds.y, m.bounds.width,
                    m.bounds.height, m.usableBounds.x, m.usableBounds.y, m.usableBounds.width, m.usableBounds.height,
                    orientationName(m.orientation));
        std::printf("  desktop     %ux%u @ %.3f Hz, pixel density %.2f -> %ux%u px, UI scale %.0f%%\n", m.desktopMode.size.width,
                    m.desktopMode.size.height, m.desktopMode.refreshRateHz(), m.desktopMode.pixelDensity,
                    static_cast<unsigned>(static_cast<float>(m.desktopMode.size.width) * m.desktopMode.pixelDensity),
                    static_cast<unsigned>(static_cast<float>(m.desktopMode.size.height) * m.desktopMode.pixelDensity), m.contentScale * 100.0f);
        if (auto modes = ws.displayModes(m.id)) {
            std::set<std::uint32_t> rates;
            for (const DisplayMode& d : *modes) rates.insert(d.refreshRateMilliHz);
            std::printf("  modes       %zu fullscreen modes, refresh rates:", modes->size());
            for (std::uint32_t r : rates) std::printf(" %.2f", r / 1000.0);
            std::printf(" Hz\n");
        }
        // Per-window HDR values (SDR white / headroom) are only published for a window on that monitor.
        WindowDesc probe;
        probe.title = "hdr probe";
        probe.size = {64, 64};
        probe.monitor = m.id;
        probe.flags = WindowFlags::Hidden | WindowFlags::HighPixelDensity;
        auto window = ws.createWindow(probe);
        HdrCapabilities hdr = m.hdr;
        if (window) {
            const WindowState st = ws.windowState(*window).value();
            hdr.sdrWhiteLevel = st.sdrWhiteLevel;
            hdr.hdrHeadroom = st.hdrHeadroom;
            ws.destroyWindow(*window);
        }
        std::printf("  HDR         %s, SDR white %.0f nits (level %.2f), headroom %.2fx, peak %.0f nits",
                    hdr.hdrEnabled ? "ON" : "off", hdr.sdrWhiteNits(), hdr.sdrWhiteLevel, hdr.hdrHeadroom, hdr.peakNits());
        if (hdr.maxLuminanceNits > 0.0f) {
            std::printf(" (panel EDID max %.0f, full-frame %.0f, min %.3f nits)", hdr.maxLuminanceNits, hdr.maxFullFrameLuminanceNits,
                        hdr.minLuminanceNits);
        }
        std::printf("\n\n");
    }

    std::printf("Keyboard layout (physical USB HID position -> localized cap):");
    for (Scancode s : {Scancode::Q, Scancode::W, Scancode::A, Scancode::Z, Scancode::M, Scancode::Semicolon}) {
        std::printf("  %.*s=\"%s\"", static_cast<int>(scancodeName(s).size()), scancodeName(s).data(), ws.localizedKeyName(s).valueOr("?").c_str());
    }
    const PowerInfo power = ws.powerInfo();
    std::printf("\nPower: source %d, %d%%, %d s left; theme %d\n", static_cast<int>(power.source), power.percent,
                power.secondsLeft, static_cast<int>(ws.systemTheme()));
    return 0;
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#include "TestHarness.h"
#include <cyslyn/CySlyn.h>
#if CYSLYN_TEST_VULKAN_SURFACE
#include <cyslyn/gpu/VulkanSurface.h>
#endif
#include <CyInsightLib/Trace.hpp>

#include <map>
#include <string>
#include <vector>

namespace {
struct Capture : cyi::TraceVisitor {
    std::map<std::uint64_t, cyi::SiteInfo> sites;
    std::vector<cyi::TraceEvent> events;
    void Site(const cyi::SiteInfo& site) override { sites.emplace(site.id, site); }
    void Event(const cyi::TraceEvent& event) override { events.push_back(event); }
    bool has(const char* name, cyi::Kind kind) const {
        for (const auto& event : events) {
            const auto site = sites.find(event.site);
            if (event.kind == kind && site != sites.end() && site->second.name == name) return true;
        }
        return false;
    }
};

void regression(const std::string& path, bool sdl3) {
    cyslyn::WindowSystemDesc desc;
    desc.backend = sdl3 ? cyslyn::BackendKind::Sdl3 : cyslyn::BackendKind::Null;
    if (sdl3) desc.videoDriver = "offscreen";
    // Library use is valid without a session and must not claim session ownership.
    { auto idle = cyslyn::WindowSystem::create(desc); CYSLYN_CHECK(idle); }

    cyi::Session session;
    cyi::Config config;
    config.file = path;
    config.events_per_thread = 8192;
    config.background_thread = false;
    std::string error;
    CYSLYN_CHECK(session.Start(config, error));
    CYI_THREAD_NAME("CySlyn.TraceTest");
    CYI_FRAME_BEGIN(17);
    {
        CYI_SCOPE("CySlyn.TestApplication.frame");
        auto system = cyslyn::WindowSystem::create(desc);
        CYSLYN_CHECK(system);
        auto& ws = *system.value();
        cyslyn::WindowDesc windowDesc;
        windowDesc.flags = cyslyn::WindowFlags::Hidden | cyslyn::WindowFlags::Resizable;
        auto window = ws.createWindow(windowDesc);
        CYSLYN_CHECK(window);
        cyslyn::EventQueue queue;
        CYSLYN_CHECK_STATUS(ws.pollEvents(queue));
        queue.clear();
        CYSLYN_CHECK_STATUS(ws.setWindowSize(*window, {640, 360}));
        CYSLYN_CHECK_STATUS(ws.waitEvents(queue, 0));
#if CYSLYN_TEST_VULKAN_SURFACE
        CYSLYN_CHECK(cyslyn::vulkanDrawableSize(ws, *window));
        CYSLYN_CHECK(cyslyn::createVulkanSurface(ws, *window, nullptr).status().code() ==
                     cyslyn::StatusCode::InvalidArgument);
#endif
        CYSLYN_CHECK_STATUS(ws.destroyWindow(*window));
        cyslyn::EventQueue pressure({1, 3});
        CYSLYN_CHECK(pressure.push({}));
        CYSLYN_CHECK(!pressure.push({}));
        (void)pressure.storeText("text-that-must-not-be-captured");
        pressure.clear();
    }
    CYI_FRAME_END();
    session.Pump();
    const auto snapshot = session.Read();
    CYSLYN_CHECK(snapshot.error.empty());
    CYSLYN_CHECK(!snapshot.latest_scopes.empty());
    CYSLYN_CHECK(snapshot.dropped == 0);
    session.Stop();

    Capture capture;
    cyi::TraceSummary summary;
    CYSLYN_CHECK(cyi::ReadTrace(path, capture, summary, error, false));
    CYSLYN_CHECK(summary.complete && summary.dropped == 0);
    // CyInsightLib 0.1.1 writes trace format 1.1; CySlyn's lexical scopes must not raise scope errors.
    CYSLYN_CHECK(summary.version_minor >= 1);
    CYSLYN_CHECK(summary.scope_errors == 0);
    CYSLYN_CHECK(capture.has("CySlyn.WindowSystem.createWindow", cyi::Kind::Scope));
    CYSLYN_CHECK(capture.has("CySlyn.WindowSystem.waitEvents", cyi::Kind::Scope));
    CYSLYN_CHECK(capture.has(sdl3 ? "CySlyn.SDL3.pollEvents" : "CySlyn.Null.pollEvents", cyi::Kind::Scope));
    CYSLYN_CHECK(capture.has("CySlyn.EventQueue.full", cyi::Kind::Marker));
    CYSLYN_CHECK(capture.has("CySlyn.EventQueue.textTruncated", cyi::Kind::Marker));
#if CYSLYN_TEST_VULKAN_SURFACE
    CYSLYN_CHECK(capture.has("CySlyn.Vulkan.drawableSize", cyi::Kind::Scope));
    CYSLYN_CHECK(capture.has("CySlyn.Vulkan.createSurface", cyi::Kind::Scope));
#endif
    bool framed = false, dropped = false, truncated = false;
    for (const auto& [id, site] : capture.sites) {
        (void)id;
        CYSLYN_CHECK(site.name.starts_with("CySlyn."));
        CYSLYN_CHECK(site.file.find("third_party") == std::string::npos);
        CYSLYN_CHECK(site.file.find("cyinsightlib-source") == std::string::npos);
    }
    for (const auto& event : capture.events) {
        CYSLYN_CHECK(event.text.find("text-that-must-not-be-captured") == std::string::npos);
        const auto site = capture.sites.find(event.site);
        if (site == capture.sites.end()) continue;
        if (site->second.name == "CySlyn.WindowSystem.createWindow")
            framed = event.frame == 17 && event.parent != 0;
        if (site->second.name == "CySlyn.EventQueue.dropped") dropped |= event.value.AsUnsigned() == 1;
        if (site->second.name == "CySlyn.EventQueue.truncated") truncated |= event.value.AsUnsigned() == 1;
    }
    CYSLYN_CHECK(framed && dropped && truncated);
    // The host can restart collection after all library scopes have closed.
    config.file.clear();
    CYSLYN_CHECK(session.Start(config, error));
    session.Stop();
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    try {
        regression(argv[2], std::string(argv[1]) == "sdl3");
        std::printf("CySlyn CyInsightLib capture: OK (%d checks)\n", cyslyn::test::checkCount());
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#include <cyslyn/CySlyn.h>
#include <CyInsightLib/CyInsight.hpp>

#include <cstdio>

namespace {
int run(cyi::Session& session) {
    CYI_THREAD_NAME("CySlyn example");
    cyslyn::WindowSystemDesc desc;
    desc.backend = cyslyn::BackendKind::Null;
    auto system = cyslyn::WindowSystem::create(desc);
    if (!system) return 1;
    auto& ws = *system.value();
    auto window = ws.createWindow({.title = "CySlyn trace example"});
    if (!window) return 1;
    cyslyn::EventQueue queue;
    for (std::uint64_t frame = 0; frame != 8; ++frame) {
        CYI_FRAME_BEGIN(frame);
        bool ok;
        {
            CYI_SCOPE("CySlyn.Example.frame");
            queue.clear();
            ok = ws.headless()->simulateResize(*window, {640 + static_cast<std::uint32_t>(frame), 360}).isOk();
            ok = ws.pollEvents(queue).isOk() && ok;
        }
        CYI_FRAME_END();
        session.Pump();
        if (!ok) return 1;
    }
    return ws.destroyWindow(*window).isOk() ? 0 : 1;
}
} // namespace

int main(int argc, char** argv) {
    cyi::Session session;
    cyi::Config config;
    config.file = argc > 1 ? argv[1] : "cyslyn.cytrace";
    config.background_thread = false;
    std::string error;
    const bool tracing = session.Start(config, error);
    if (!tracing) std::fprintf(stderr, "Tracing unavailable: %s\n", error.c_str());
    const int result = run(session); // The workload still runs if collection cannot start.
    if (tracing) {
        session.Pump();
        const auto snapshot = session.Read();
        std::printf("%zu scope statistics, %llu events -> %s\n", snapshot.latest_scopes.size(),
                    static_cast<unsigned long long>(snapshot.events), config.file.c_str());
    }
    session.Stop();
    return result;
}

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#include "TestHarness.h"

#include <cyslyn/CySlyn.h>

#include <cstdio>
#include <cstring>
#include <exception>

void contractsRegression();
void nullBackendRegression();
#if CYSLYN_TEST_SDL3
void scancodeParityRegression();
void sdl3SmokeRegression();
void sdl3EventsRegression();
#if CYSLYN_TEST_VULKAN_SURFACE
void vulkanSurfaceRegression();
#endif
#endif

namespace {

struct Suite {
    const char* name;
    void (*run)();
};

// Suites run in this order. Names are the command-line selectors and the CTest entries.
const Suite kSuites[] = {
    {"contracts", &contractsRegression},
    {"nullBackend", &nullBackendRegression},
#if CYSLYN_TEST_SDL3
    {"scancodeParity", &scancodeParityRegression},
    {"sdl3Smoke", &sdl3SmokeRegression},
    {"sdl3Events", &sdl3EventsRegression},
#if CYSLYN_TEST_VULKAN_SURFACE
    {"vulkanSurface", &vulkanSurfaceRegression},
#endif
#endif
};

} // namespace

int main(int argc, char** argv) {
    std::printf("CySlyn %s tests\n", cyslyn::kVersionString);
    int failures = 0;
    int ran = 0;
    for (const Suite& suite : kSuites) {
        bool selected = argc < 2;
        for (int i = 1; i < argc; ++i) selected = selected || std::strcmp(argv[i], suite.name) == 0;
        if (!selected) continue;
        ++ran;
        const int before = cyslyn::test::checkCount();
        try {
            suite.run();
            std::printf("[ OK ] %s (%d checks)\n", suite.name, cyslyn::test::checkCount() - before);
        } catch (const std::exception& e) {
            ++failures;
            std::printf("[FAIL] %s: %s\n", suite.name, e.what());
        }
    }
    if (ran == 0) {
        std::printf("No suite matched the selection\n");
        return 2;
    }
    std::printf("%d suite(s), %d failure(s), %d checks\n", ran, failures, cyslyn::test::checkCount());
    return failures == 0 ? 0 : 1;
}

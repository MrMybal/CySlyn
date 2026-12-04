// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cstdint>

#define CYSLYN_VERSION_MAJOR 0
#define CYSLYN_VERSION_MINOR 1
#define CYSLYN_VERSION_PATCH 1

namespace cyslyn {

struct Version {
    std::uint16_t major = 0;
    std::uint16_t minor = 0;
    std::uint16_t patch = 0;
};

inline constexpr Version kVersion{CYSLYN_VERSION_MAJOR, CYSLYN_VERSION_MINOR, CYSLYN_VERSION_PATCH};
inline constexpr const char* kVersionString = "0.1.1";

/// Version of the library actually linked (may differ from kVersion if headers and binaries mismatch).
[[nodiscard]] Version linkedVersion() noexcept;

} // namespace cyslyn

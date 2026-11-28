// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cstdint>

namespace cyslyn {

enum class PowerSource : std::uint8_t {
    Unknown = 0,
    OnBattery,   ///< Not plugged in, running on the battery.
    NoBattery,   ///< Plugged in, no battery available (desktop).
    Charging,    ///< Plugged in, charging battery.
    Charged,     ///< Plugged in, battery charged.
};

struct PowerInfo {
    PowerSource source = PowerSource::Unknown;
    std::int32_t secondsLeft = -1; ///< -1 if unknown.
    std::int32_t percent = -1;     ///< 0..100, -1 if unknown.
};

} // namespace cyslyn

// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cyslyn/core/Status.h>

#include <string>
#include <string_view>

namespace cyslyn {

class WindowSystem;

/// UTF-8 clipboard. Changes made by other applications are reported as OsEventType::ClipboardUpdated.
Status setClipboardText(WindowSystem& system, std::string_view utf8);
[[nodiscard]] Result<std::string> clipboardText(WindowSystem& system);
[[nodiscard]] bool hasClipboardText(WindowSystem& system);

/// X11/Wayland primary selection (middle-click paste). NotSupported elsewhere.
Status setPrimarySelectionText(WindowSystem& system, std::string_view utf8);
[[nodiscard]] Result<std::string> primarySelectionText(WindowSystem& system);

} // namespace cyslyn

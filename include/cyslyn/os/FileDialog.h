// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cyslyn/core/Status.h>
#include <cyslyn/core/Types.h>

#include <cstdint>
#include <string>
#include <vector>

namespace cyslyn {

class WindowSystem;

enum class FileDialogKind : std::uint8_t {
    OpenFile = 0,
    SaveFile,
    OpenFolder,
};

/// One filter row, e.g. {"Images", "png;jpg;jpeg"}. "*" matches everything.
struct FileFilter {
    std::string name{};
    std::string pattern{};
};

struct FileDialogDesc {
    FileDialogKind kind = FileDialogKind::OpenFile;
    WindowId parent{};               ///< Makes the dialog modal to this window when supported.
    std::string title{};               ///< Empty = OS default.
    std::string defaultLocation{};     ///< Folder or file path (UTF-8). Empty = OS default.
    std::vector<FileFilter> filters{}; ///< Ignored for OpenFolder.
    bool allowMultiple = false;      ///< OpenFile / OpenFolder only.
    std::string acceptLabel{};         ///< Empty = OS default ("Open", "Save").
    std::string cancelLabel{};
};

/// Shows a native, non-blocking file dialog (Windows IFileDialog, GTK/portal, NSOpenPanel, Android SAF).
/// Returns a request id; the outcome arrives through pollEvents() as one OsEventType::FileDialogResult
/// (dialog.requestId, dialog.status = Ok/Cancelled/PlatformError, dialog.count) followed by `count`
/// OsEventType::FileDialogPath events, over several polls when they do not all fit in the EventQueue: count the paths,
/// do not expect them all from one poll. Never blocks the caller; the event loop must keep running.
[[nodiscard]] Result<std::uint64_t> showFileDialog(WindowSystem& system, const FileDialogDesc& desc);

} // namespace cyslyn

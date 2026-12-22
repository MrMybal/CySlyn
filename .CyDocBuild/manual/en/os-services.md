---
id: os-services
title: OS services and lifecycle
description: Use native dialogs, clipboard, power and mobile lifecycle events.
section: Manual
order: 60
parent: overview
revision: 2
---

## Native file dialogs {#dialogs}

Include `cyslyn/os/FileDialog.h`. Set a `FileDialogDesc` with kind (`OpenFile`, `SaveFile` or
`OpenFolder`), optional parent, title, default location and filters such as `{"Images", "png;jpg"}`.
Check `showFileDialog(system, desc)` for a request ID, then keep pumping events.

`FileDialogResult` gives request ID, status and path count, followed by that many `FileDialogPath` events.
Read paths through `queue.text(event.dialog.path)` and copy before clearing. Wait for `count` paths: a large
selection arrives over several polls. The answer ends a `waitEvents()` in progress.
Cancellation is a normal result. Native dialogs can appear even with SDL's offscreen video driver.

## Clipboard, drops and power {#desktop}

The free functions in `cyslyn/os/Clipboard.h` set/read UTF-8 clipboard text; primary selection depends on
X11/Wayland support. Drag/drop emits `DropBegin`, positions, `DropFile`/`DropText` and `DropComplete`.
Their text uses the queue arena.

`powerInfo()` reports source, charge and remaining time when available. `setKeepScreenAwake` controls display
sleep inhibition (enabled by default); `systemTheme()` and `SystemThemeChanged` track theme preferences.
Unsupported native features return `NotSupported`.

## Mobile lifecycle and immediate callbacks {#lifecycle}

Set `WindowSystemDesc::immediateCallback` for events that cannot wait for the next poll, such as Android
backgrounding, termination or low memory, and live-resize redraws. The callback runs inside the OS pump/watch
and may run on another thread on some platforms: keep it short and respect resource/thread ownership.

Windows and macOS keep `pollEvents()` from returning while the user moves or resizes a window. Without a callback the
picture freezes during that time. Draw a frame when the callback receives `WindowExposed`; `examples/LiveResize.cpp`
is a complete program to copy. CySlyn built without `NDEBUG` writes one warning to the SDL log when a window freezes
this way. The environment variable `CYSLYN_DEV_WARNINGS` set to `1` or `0` forces or hides it in any build.

On Android, release presentation resources on `AppWillEnterBackground` and recreate them after
`AppDidEnterForeground`. The engine supplies SDLActivity Java glue and a `libmain.so` exporting `SDL_main`.
The native build helper alone does not package an APK or establish device compatibility.

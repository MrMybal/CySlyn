---
id: os-services
title: OS services and lifecycle
description: Use native dialogs, clipboard, power and mobile lifecycle events.
section: Manual
order: 60
parent: overview
revision: 1
---

## Native file dialogs {#dialogs}

Include `cyslyn/os/FileDialog.h`. Set a `FileDialogDesc` with kind (`OpenFile`, `SaveFile` or
`OpenFolder`), optional parent, title, default location and filters such as `{"Images", "png;jpg"}`.
Check `showFileDialog(system, desc)` for a request ID, then keep pumping events.

`FileDialogResult` gives request ID, status and path count, followed by that many `FileDialogPath` events.
Read paths through `queue.text(event.dialog.path)` and copy before clearing.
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

On Android, release presentation resources on `AppWillEnterBackground` and recreate them after
`AppDidEnterForeground`. The engine supplies SDLActivity Java glue and a `libmain.so` exporting `SDL_main`.
The native build helper alone does not package an APK or establish device compatibility.

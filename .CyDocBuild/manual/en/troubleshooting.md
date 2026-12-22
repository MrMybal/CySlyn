---
id: troubleshooting
title: Troubleshooting and limitations
description: Diagnose backend, event and platform limitations.
section: Manual
order: 90
parent: overview
revision: 2
---

## Backend unavailable {#backend}

If creation returns `BackendUnavailable`, read its message. Confirm SDL3 was compiled in, the requested
video driver exists and a display session is accessible. Use `BackendKind::Null` for screen-free operation.
An explicit SDL3 request on a Null-only build cannot succeed.
A second live SDL3 system returns `InvalidState`: share the existing system or destroy it first.

## Requests ignored or unsupported {#requests}

Check each returned status. Wayland positioning, opacity, icons and IME depend on compositor protocols;
fullscreen may be asynchronous or refused. Observe events/state rather than assuming a successful request
is already visible. Offscreen has limited monitor modes, hit testing and icons.
For unavailable Vulkan presentation, inspect [surface errors](doc:vulkan#errors).

If text is missing/corrupt after a frame, copy it before `EventQueue::clear()`.
If `droppedEvents()` rises, a direct `push()` had no room: enlarge the capacity. If `truncatedTexts()` rises, a text
was larger than the arena. If events stop arriving, clear the queue before each poll.
If the picture freezes while a window is moved or resized, [draw from the immediate callback](doc:os-services#lifecycle).
If rendering looks scaled or clipped, use framebuffer pixels rather than logical UI dimensions.

## Platform scope {#platforms}

| Target / feature | Limitation |
| --- | --- |
| Windows / Linux | Native behavior still depends on the installed driver/compositor |
| Android arm64 | Build/link coverage only; no device/emulator run established |
| macOS / iOS | Not built or run for this publication |
| Physical HDR panel nits | DXGI on Windows; elsewhere 0 means unknown |
| Monitor white/headroom | Per-window data; defaults possible without a window on that monitor |
| Pen | Direct pen events discarded; SDL mouse/touch synthesis remains |
| File dialogs | Native and asynchronous; keep pumping, handle cancellation |

No Alpha, Beta or Stable designation has been established for 0.1.1.
Report reproducible problems to the [issue tracker](https://github.com/MrMybal/CySlyn/issues), including the
backend name, status message and a minimal example. Use synthetic data and omit private paths and credentials.

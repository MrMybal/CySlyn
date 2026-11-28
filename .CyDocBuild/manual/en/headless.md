---
id: headless
title: Headless simulation
description: Simulate monitors, windows and input without a display.
section: Manual
order: 70
parent: overview
revision: 1
---

## Select Null {#simulation}

Null is always available and needs no display or SDL3 installation. Choose it explicitly:

```cpp
cyslyn::WindowSystemDesc desc;
desc.backend = cyslyn::BackendKind::Null;
auto created = cyslyn::WindowSystem::create(desc);
if (!created) return 1;
auto ws = std::move(created).value();
auto* simulation = ws->headless();
```

Include `cyslyn/CySlyn.h` and `<utility>`. Alternatively, `CYSLYN_BACKEND=null` selects Null when using
automatic backend selection. `headless()` returns null on other backends.

## Simulate tasks {#controls}

The default desktop is one 1920×1080, 60 Hz SDR monitor. Add/remove/update monitors and their modes,
simulate resize, pixel density, movement, focus, minimization, safe area or close requests.
These operations update state and queue the same event types consumed by application code.

`injectKey`, text, mouse and touch injection exercise the raw-event path.
`setKeyboardLayout` switches Qwerty/Azerty/Qwertz simulation and emits `KeymapChanged`.
Queued file-dialog responses and clipboard/power/theme controls support deterministic OS-service workflows.

Check each returned status, pump the queue and inspect the resulting state/events. Clear old events before
each scenario and copy text before the next clear. Multiple Null systems may coexist.

## Scope {#scope}

Null simulates application behavior; it does not create a native presentation surface or prove native driver,
compositor, HDR panel or device behavior. Vulkan surface calls return `NotSupported`.
Switch to SDL3 on the actual platform for native integration.

---
id: api
title: Public API and errors
description: Find public headers, key signatures and result contracts.
section: Manual
order: 80
parent: overview
revision: 1
---

## Public headers {#headers}

| Header under `cyslyn/` | Main public entry points |
| --- | --- |
| `CySlyn.h` | Umbrella include |
| `window/WindowSystem.h` | `WindowSystem::create`, monitors, windows, cursor/input/system methods |
| `window/Window.h` | `WindowDesc`, `WindowState`, modes, chrome |
| `events/EventQueue.h` | `EventQueue`, `EventQueueDesc`, text arena and counters |
| `events/OsEvent.h`, `events/Scancode.h` | Event kinds/payloads and USB HID scancodes |
| `display/Monitor.h`, `display/Power.h` | Display modes, HDR, power and theme |
| `window/HeadlessControl.h` | Simulation/injection interface |
| `os/Clipboard.h`, `os/FileDialog.h` | Clipboard functions and asynchronous dialogs |
| `gpu/VulkanSurface.h` | Loader, extensions, create/destroy surface, presentation support |
| `core/Status.h`, `core/Types.h`, `core/Version.h` | Result/status, typed IDs and version |

## Result contract {#errors}

Fallible operations return `Status` or `Result<T>`. Check `isOk()` or the explicit bool conversion before
`value()`, dereference or arrow access; accessing an error result's value violates the contract.
`status().message()` explains failures. Copy messages you retain: backend-owned message storage can change on
the next failing call on the same thread.

| Code | Meaning |
| --- | --- |
| `InvalidArgument` | Invalid input |
| `NotSupported` | Feature unavailable on this backend/driver |
| `NotFound` | Unknown window, monitor or cursor |
| `BackendUnavailable` | Backend absent or initialization failed |
| `OutOfMemory` | Allocation failed |
| `PlatformError` | Native call failed; inspect message |
| `InvalidState` | Invalid lifecycle/state, such as a second SDL3 system |
| `Cancelled` | Operation cancelled |
| `QueueFull` | Capacity exhausted |

## Core signatures {#signatures}

```cpp
static Result<std::unique_ptr<WindowSystem>> create(const WindowSystemDesc& desc = {});
Result<WindowId> createWindow(const WindowDesc& desc);
Status destroyWindow(WindowId window);
Status pollEvents(EventQueue& queue);
Status waitEvents(EventQueue& queue, std::uint32_t timeoutMs);
void wakeUp() noexcept;
Result<WindowState> windowState(WindowId window) const;
```

These are members of `cyslyn::WindowSystem`; headers are the authoritative declarations.
Keep IDs within their owning system, follow [thread ownership](doc:integration#ownership), and use
[task guides](doc:overview#start) for lifetime and parameter context.

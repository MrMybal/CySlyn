---
id: events
title: Raw events and input
description: Read raw input and preserve queue text for the right lifetime.
section: Manual
order: 30
parent: overview
revision: 1
---

## Queue and lifetime {#queue}

Allocate `EventQueue` once, then `clear()` and call `pollEvents(queue)` or `waitEvents(queue, timeoutMs)`.
Pumping appends without clearing. `OsEvent` is a 64-byte trivially copyable record.
Text references point into the queue arena: read through `queue.text(ref)` and copy before the next clear.

Defaults: 4096 events and 64 KiB of UTF-8 text. Direct `push()` counts drops when full; exhausted text storage
truncates on UTF-8 boundaries. `droppedEvents()` and `truncatedTexts()` persist across clears.
The backend pump defers pending events when event capacity is exhausted. Size text storage for your workload too.

A close request does not destroy a window. Handle `WindowCloseRequested`, release application resources, then
call `destroyWindow`. `QuitRequested` signals application shutdown.

## Keyboard and text {#keyboard}

Use `KeyPayload::scancode` for physical bindings (USB HID values aligned with SDL3/CyPylor), `keycode` for
layout-aware shortcuts, and `localizedKeyName` for labels. Physical `Scancode::W` is labelled "Z" on French
AZERTY. Refresh labels on `KeymapChanged`.

Call `startTextInput(window)` while editing. `TextInput` contains committed UTF-8; `TextEditing` describes
IME composition and selection. Position candidates with `setTextInputArea`; call `stopTextInput` afterward.
Do not derive typed text from key-down events.

## Pointer and touch {#pointer}

`LockedRelative` hides/locks the cursor and reports raw unaccelerated `motion.dx/dy` by default;
`relativeMouseSystemScale=true` enables system scaling. `Confined` restricts a logical rectangle.
`Normal` and `Hidden` manage ordinary visibility. Restricted drivers can return `NotSupported`.

Touch uses normalized 0..1 coordinates. Pinch, keyboard/mouse hot-plug and drag/drop have separate events.
Pen events are discarded after SDL's mouse/touch synthesis. Actions, combos, deadzones and gamepad semantics
belong to the consumer. See [SDL3 sharing](doc:integration#sdl3).

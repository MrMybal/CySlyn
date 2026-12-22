# CySlyn 0.1.1 — consumer handoff (Cyveyl, CyPylor, Cyngine)

This is the integration contract for the public library. See the [manual](../Documentation/Documentation.html#/en/integration) for task-oriented guidance and the limitations below before choosing a platform.

## 1. Getting CySlyn

### Installed package

```powershell
python scripts/build.py --install build/install          # Release, SDL3 auto-detected, no download
```

```cmake
find_package(CySlyn 0.1 CONFIG REQUIRED COMPONENTS Core VulkanSurface)   # CMAKE_PREFIX_PATH=<prefix>
target_link_libraries(my_target PRIVATE CySlyn::CySlyn)                  # + CySlyn::VulkanSurface for Cyveyl
```

Installed layout (`<prefix>`): `include/cyslyn/**` (public API), `lib/cyslyn_core.{lib,a}`,
`lib/cyslyn_vulkan_surface.{lib,a}`, `lib/cmake/CySlyn/` (config, version, targets), the private static SDL3
(`lib/SDL3-static.lib` or `lib/libSDL3.a`, its CMake package and headers), `share/CySlyn/licenses/`
(`CySlyn-MIT.txt`, `SDL3-zlib.txt`). `CySlynConfig.cmake` calls `find_dependency(SDL3 COMPONENTS SDL3-static)`
**only if `SDL3::SDL3-static` does not already exist**, so a consumer that already has SDL3 (CyPylor) links one
single SDL3. Variables: `CySlyn_HAS_SDL3`, `CySlyn_HAS_VULKAN_SURFACE`, `CySlyn_SDL3_VERSION`.

Compatibility: `SameMinorVersion` (0.1.x).

### Super-build (Cyngine)

```cmake
# One SDL3 for the whole engine, added first (CyPylor and CySlyn both reuse SDL3::SDL3-static).
set(CYSLYN_SDL3_SOURCE_DIR "${CMAKE_SOURCE_DIR}/third_party/SDL3")
add_subdirectory(CySlyn)   # resolves SDL3 (or reuses an existing SDL3::SDL3-static target)
add_subdirectory(CyPylor)  # must reuse SDL3::SDL3-static if it exists
add_subdirectory(Cyveyl)
```

SDL3 resolution order (never downloads): existing `SDL3::SDL3-static` → `CYSLYN_SDL3_SOURCE_DIR` (cache or env)
→ `third_party/sdl3/` → `../third_party/SDL3` → `find_package(SDL3)`. When CySlyn builds SDL3 itself,
`CYSLYN_SDL3_MINIMAL=ON` disables SDL audio/render/GPU/camera but **keeps joystick, gamepad, haptic, sensor and
HIDAPI for CyPylor**. Options: `CYSLYN_WITH_SDL3` (OFF = headless-only), `CYSLYN_BUILD_VULKAN_SURFACE`,
`CYSLYN_BUILD_TESTS`, `CYSLYN_BUILD_EXAMPLES`, `CYSLYN_SANITIZE_ADDRESS`, `CYSLYN_WARNINGS_AS_ERRORS`, `CYSLYN_INSTALL`.

## 2. Common runtime contract

```cpp
#include <cyslyn/CySlyn.h>

cyslyn::WindowSystemDesc desc;            // backend Auto: SDL3 (CYSLYN_BACKEND=null forces headless)
desc.appName = "My Game";
desc.immediateCallback = &onImmediate;    // Android lifecycle + redraws while a window is moved or resized
auto ws = cyslyn::WindowSystem::create(desc).value();   // check isOk() in real code
auto window = ws->createWindow({.title = "My Game", .surfaceApi = cyslyn::SurfaceApi::Vulkan}).value();

cyslyn::EventQueue queue;                 // allocated once (4096 events, 64 KiB text by default)
while (running) {
    queue.clear();
    ws->pollEvents(queue);                // or waitEvents(queue, ms) for editors/tools
    for (const cyslyn::OsEvent& e : queue.events()) { /* dispatch */ }
}
```

* **Threading**: create, poll and call everything from one thread (the main thread on macOS/iOS). Only
  `wakeUp()` is thread-safe. One SDL3 `WindowSystem` per process (`InvalidState` otherwise); Null systems are
  unlimited.
* **Errors**: `Status` / `Result<T>`; `NotSupported` = this driver/compositor cannot (not a failure);
  `PlatformError` = OS failure, `message()` has the reason. Unknown ids → `NotFound`.
* **Events**: `OsEvent` is 64 bytes, trivially copyable, stable numeric values (ABI). Text (IME, drops, dialog
  paths) lives in the queue arena: `queue.text(e.text.text)`, valid until `clear()`. What does not fit waits for the
  next poll: a large drop ends with `DropComplete`, a file dialog after `dialog.count` paths, maybe some polls later.
* **Drawing during a drag**: on Windows and macOS `pollEvents()` does not return while the user moves or resizes a
  window. Draw a frame from `immediateCallback` on `WindowExposed`, or the picture freezes (`examples/LiveResize.cpp`).
* **Close/quit**: `WindowCloseRequested` never destroys anything; you call `destroyWindow`, which also destroys the
  windows created with this one as `parent`.
  `QuitRequested` arrives on the last window close (configurable), Ctrl+C or OS shutdown.

## 3. Cyveyl (Vulkan renderer)

See [`VulkanSurfaceBridge.md`](VulkanSurfaceBridge.md) and [`DisplayAndHdr.md`](DisplayAndHdr.md).

| Need | CySlyn API |
| --- | --- |
| instance extensions | `requiredVulkanInstanceExtensions(ws)` (static strings) |
| loader (volk) | `vulkanGetInstanceProcAddr(ws)` → `volkInitializeCustom` |
| surface | `createVulkanSurface(ws, window, instance)` / `destroyVulkanSurface(...)` (window needs `SurfaceApi::Vulkan`) |
| queue family selection before a surface | `vulkanPresentationSupport(ws, instance, gpu, family)` |
| swapchain extent | `WindowState::framebufferSize` / `vulkanDrawableSize`, event `WindowPixelSizeChanged` (**pixels**) |
| UI scale | `WindowState::displayScale`, `WindowDisplayScaleChanged` |
| HDR / AgX | `WindowState::{hdrEnabled, sdrWhiteLevel, hdrHeadroom}`, `WindowHdrStateChanged`, `MonitorInfo::hdr.peakNits()`, EDID nits on Windows |
| fullscreen | `setWindowMode(window, Borderless/Exclusive, &mode)`; recreate the swapchain from the resulting events (asynchronous on X11/Wayland/macOS) |
| Android | destroy swapchain + surface on `AppWillEnterBackground` (immediate callback), recreate on `AppDidEnterForeground` |
| live resize (Win32/macOS) | immediate callback receives `WindowExposed` with `windowData.x == 1`: render a frame from there |

Cyveyl never needs SDL3 headers, OS headers or `vulkan-1.lib` from CySlyn.

## 4. CyPylor (input)

CySlyn delivers **raw** OS input; CyPylor owns semantics (actions, bindings, combos, deadzones, gamepads).

* **Scancodes**: `cyslyn::Scancode` values are USB HID Usage Page 0x07 usages, numerically identical to
  `SDL_Scancode` (247 enumerators, `tests/ScancodeParityRegression.cpp` checks all of them). CyPylor's own
  scancode enum must use the same values: `static_cast<cypylor::Scancode>(e.key.scancode)` is the whole bridge.
  `KeyMod` == `SDL_Keymod`, `MouseButton` / `buttonMask()` == `SDL_BUTTON_*` / `SDL_BUTTON_*MASK`,
  `Keycode` == `SDL_Keycode`, `kTouchMouseId` == `SDL_TOUCH_MOUSEID`.
* **Bindings** use `KeyPayload::scancode` (physical position). Shortcuts like Ctrl+Z use `keycode` (layout).
  Rebinding UI shows `ws.localizedKeyName(scancode)`: `Scancode::W` → `"Z"` on AZERTY, `"W"` on QWERTY (validated
  on a French AZERTY host under Windows and X11). Refresh the labels on `KeymapChanged`.
* **Mouse**: `CursorMode::LockedRelative` = FPS camera (hidden, locked, raw unaccelerated `motion.dx/dy`;
  `relativeMouseSystemScale = true` to apply OS acceleration), `Confined` = RTS edge-pan, `Hidden`, `Normal`.
  Wheel values are already un-flipped (`wheel.flipped` tells if the OS used natural scrolling).
* **Text**: `startTextInput(window)` / `stopTextInput` gate `TextInput` (committed UTF-8) and `TextEditing`
  (IME composition with `start`/`length`); `setTextInputArea` positions the IME candidate window.
* **Touch / pinch / devices**: `TouchDown/Up/Motion/Cancelled` (normalized 0..1), `PinchBegin/Update/End`,
  `KeyboardAdded/Removed`, `MouseAdded/Removed`.
* **Sharing SDL3 with `CyPylor::Sdl3Devices`**:
  - Use `SDL_InitSubSystem(SDL_INIT_GAMEPAD | ...)` / `SDL_QuitSubSystem`, never `SDL_Init`/`SDL_Quit`. CySlyn holds
    only `SDL_INIT_VIDEO | SDL_INIT_EVENTS` references (verified: CySlyn's shutdown leaves the other client's
    subsystems initialized).
  - CySlyn's `pollEvents()` consumes app/display/window/keyboard/mouse/touch/pinch/clipboard/drop events and
    discards pen events; it **re-queues, in order and without re-running watchers**, every joystick, gamepad,
    sensor, audio, camera, render and user event. Call `ws.pollEvents()` first, then let CyPylor drain its
    ranges (`SDL_PeepEvents` on `SDL_EVENT_JOYSTICK_AXIS_MOTION..SDL_EVENT_GAMEPAD_STEAM_HANDLE_UPDATED` and the
    sensor range, or `SDL_PollEvent`, which will only see what CySlyn left).
  - Register custom SDL events with `SDL_RegisterEvents`; CySlyn's own wake-up event is a registered type tagged
    with its backend pointer, so a raw `SDL_EVENT_USER` from CyPylor is never swallowed.
  - Do not consume keyboard/mouse events directly from SDL: take them from CySlyn's `EventQueue`.
* **Headless tests**: `BackendKind::Null` + `ws.headless()->injectKey/injectMouseMotion/injectTouch/...` produce
  the same `OsEvent` stream without a screen; `setKeyboardLayout(Azerty)` simulates layouts.

## 5. Cyngine (engine / editor)

* **Main loop order**: `ws.pollEvents(queue)` → CyPylor update (raw events + its SDL ranges) → game/editor →
  Cyveyl render (swapchain changes driven by the window events of this frame).
* **Multi-window editor**: any number of windows; `parent` keeps palettes above the main window and closes them with it; `Utility`
  hides them from the taskbar; `CustomChrome` + `CustomChromeDesc` (caption height, resize border, up to 16
  client holes for buttons/tabs) or `setHitTestCallback` for a custom title bar with native move/resize/snap.
* **OS services**: `setClipboardText` / `clipboardText`, primary selection (X11/Wayland), drag & drop
  (`DropBegin`, `DropPosition`, `DropFile`/`DropText` paths in the arena, `DropComplete`), native non-blocking
  `showFileDialog` (result as `FileDialogResult` + `FileDialogPath` events), `powerInfo()`,
  `setKeepScreenAwake`, `systemTheme()`, `flashWindow`, window icon, opacity, always-on-top.
* **Android packaging** (Cyngine's job; CySlyn validated the native side only):
  1. Build with `scripts/build_android.py` (or the NDK toolchain + `-DSDL_ANDROID_JAR=OFF`).
  2. Put the engine in `libmain.so` exporting `extern "C" int SDL_main(int, char**)` (see
     `tests/AndroidLinkCheck.cpp`, linked with `--no-undefined`).
  3. Ship SDL3's Java glue (`third_party/SDL3/android-project/app/src/main/java/org/libsdl/app/*`) and an
     Activity extending `SDLActivity` that loads `main`.
  4. Handle `AppWillEnterBackground`/`AppDidEnterForeground`/`AppLowMemory`/`AppTerminating` (immediate callback
     + queue), `WindowSafeAreaChanged`, `ScreenKeyboardShown/Hidden`.
* **CI**: `CYSLYN_BACKEND=null` or `BackendKind::Null` for logic tests; SDL tests use the `offscreen` driver
  (`CYSLYN_TEST_VIDEO_DRIVER` / `CYSLYN_TEST_VULKAN_VIDEO_DRIVER` to target a real desktop).

## 6. Known limitations

| Item | Status |
| --- | --- |
| macOS / iOS | SDL3 Cocoa/UIKit paths compiled in by design but **not built or run** here (no Apple host) |
| Android | builds and links (arm64-v8a, API 24, NDK 27.2); **not executed on a device/emulator** |
| HDR panel nits | EDID values on Windows only (DXGI); elsewhere 0 = unknown and `peakNits()` uses SDR white × headroom |
| Monitor SDR white / headroom | SDL3 exposes them per window; without a window on that monitor they default to 1.0 (headroom derived from EDID when known) |
| Wayland | positioning, icons, opacity and IME depend on compositor protocols (`NotSupported` otherwise); WSLg's Weston does not leave fullscreen (compositor issue, X11 fine) |
| Fullscreen changes | asynchronous on X11/Wayland/macOS: rely on events, not on the return of `setWindowMode` |
| SDL offscreen driver | no display modes (exclusive → `NotSupported`), no hit test, no icon; Vulkan needs `VK_EXT_headless_surface` |
| Pen | raw pen events are discarded (SDL synthesizes mouse/touch from pen input) |
| File dialogs | always native: on Windows they appear even with the offscreen driver (tests only check validation paths) |
| Sanitizers | Linux ASan+UBSan clean; LeakSanitizer suppressions only for libX11 caches reached through SDL (`tests/lsan.supp`), leak check off for the Vulkan suite (dlopen'ed ICD); Windows ASan run on the headless suites |

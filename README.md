<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/en/overview">Local HTML manual</a><br>
      <a href="https://github.com/MrMybal/CySlyn">Repository</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"><strong>CySlyn</strong><br><sub>Windowing · Displays · OS events</sub></td>
    <td width="300" align="right" valign="top">
      <p><sub>Library license</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.md"><strong>0.1.0</strong></a><br><strong>Initial source publication</strong></p>
      <p><sub>Windows · Linux · Android¹</sub></p>
    </td>
  </tr>
</table>

<h1 align="center">CySlyn</h1>

Windowing, displays/HDR, OS lifecycle and GPU surfaces for **Cyngine**, provided as a standalone C++20 static
library for engine, renderer and desktop-tool developers.

> **0.1.0 · Initial source publication**
>
> No Alpha, Beta or Stable designation has been established. Windows and Linux are the exercised desktop
> targets. ¹Android arm64 has build/link coverage only; macOS/iOS remain unverified. See the
> [version notes and limitations](VERSION.md) and [issue tracker](https://github.com/MrMybal/CySlyn/issues).

## About CySlyn

Create windows, inspect monitor modes and HDR capabilities, receive raw OS events, and give your renderer
the Vulkan extensions and surface it needs. The same public API has a deterministic Null/Headless backend
for tools, servers and simulations. SDL3 is a private static backend; public headers expose no SDL, OS or
Vulkan headers. Input actions and gamepad semantics belong to the consuming application or CyPylor.

## Features

- **Windows:** multi-window, windowed/borderless/exclusive fullscreen, exact refresh rates, custom chrome and native hit testing.
- **Displays:** multi-monitor, High-DPI logical/framebuffer sizes, HDR white/headroom and Windows panel luminance.
- **Events:** USB HID scancodes, localized key names, UTF-8/IME, raw relative mouse, touch, pinch and drag & drop.
- **OS services:** clipboard, asynchronous native file dialogs, power, screen-saver control, theme and mobile lifecycle events.
- **Vulkan bridge:** loader access, instance extensions, presentation support and surface creation in `CySlyn::VulkanSurface`.
- **Integration:** CMake exports, local SDL3 resolution, shared SDL3 subsystems and preservation of other clients' event ranges.
- **Diagnostics:** optional CyInsightLib scopes and queue metrics from CySlyn, collected by the host application's session.

---

## Installation

This publication provides source code. Build the library and install a CMake package:

```sh
python scripts/build.py --install build/install
```

Link it from your application with the installation prefix on `CMAKE_PREFIX_PATH`:

```cmake
find_package(CySlyn 0.1 CONFIG REQUIRED COMPONENTS Core VulkanSurface)
target_link_libraries(app PRIVATE CySlyn::CySlyn CySlyn::VulkanSurface)
```

The [HTML manual](Documentation/Documentation.html#/en/quickstart) opens from disk after cloning or downloading
the repository. Keep the whole `Documentation/` folder together. GitHub's file viewer does not execute the reader.

## Source, build and required libraries

Requirements: CMake 3.24+, a C++20 compiler and Python 3 for the helper scripts. The Windows presets use
Visual Studio 2022; the portable presets use Ninja. Supply an SDL3 source checkout or an installed static
SDL3 package; the library build never downloads it. The reference backend version is **SDL3 3.4.2**.

```sh
git clone https://github.com/MrMybal/CySlyn.git
cd CySlyn
```

Set `CYSLYN_SDL3_SOURCE_DIR` to your local SDL3 checkout. Alternatively, place it under `third_party/sdl3/`
or at `../third_party/SDL3`, or provide `SDL3::SDL3-static` in a parent project.

```sh
python scripts/build.py
python scripts/validate.py
python scripts/build_android.py
```

Android needs a local NDK. Vulkan-Headers are optional and used only by the Vulkan tests/example; the
library itself does not require them. A dependency-free headless build is also available:

```sh
cmake --preset portable-headless
cmake --build --preset portable-headless
ctest --preset portable-headless
```

On Windows, use `windows-x64-headless` in those three commands. See the manual for error handling,
the event loop, [HDR](Documentation/Documentation.html#/en/displays) and
[Vulkan integration](Documentation/Documentation.html#/en/vulkan).

For tracing, use `cmake --preset windows-x64-trace` (or `portable-trace`), build and run CTest with the
matching preset. `CYSLYN_TRACE=ON` reuses a parent/runtime package or fetches the pinned private CyInsightLib
revision using your Git credentials. OFF needs no CyInsightLib and emits no tracing calls. The application
owns the session; see [capturing a trace](Documentation/Documentation.html#/en/tracing).

---

## License

CySlyn uses the [MIT license](LICENSE), © 2026 MrMybal CyberAlien.
Retain the complete third-party notices when redistributing the corresponding components.

| Library · source | License · text | Use / scope |
| --- | --- | --- |
| [SDL3 3.4.2](https://github.com/libsdl-org/SDL/tree/release-3.4.2) | [zlib](third_party/licenses/SDL3-zlib.txt) | Private static OS backend; optional in headless-only builds. |
| [CyInsightLib 0.1.0](https://github.com/MrMybal/CyInsightLib) | [MIT](third_party/licenses/CyInsightLib-MIT.txt) | Optional common tracing runtime, only with `CYSLYN_TRACE=ON`. |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) | [Apache-2.0 OR MIT](https://github.com/KhronosGroup/Vulkan-Headers/blob/main/LICENSE.md) | Optional tests and example headers; not included in the library. |
| [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc/tree/v0.2.0) | [MIT](Documentation/DocData/licenses/CyDoc-MIT.txt) | Documentation generator and bundled HTML reader; separate from the C++ runtime. |

## References and links

- [Local English manual](Documentation/Documentation.html#/en/overview) · [Manuel français](Documentation/Documentation.html#/fr/overview)
- [Version notes](VERSION.md) · [Dependency provenance](third_party/manifest.json) · [Licensing details](docs/Licensing.md)
- [Source repository](https://github.com/MrMybal/CySlyn) · [Issue tracker](https://github.com/MrMybal/CySlyn/issues)

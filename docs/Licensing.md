# Licensing

## CySlyn — MIT

CySlyn is distributed under the MIT licence, Copyright (c) 2026 MrMybal CyberAlien. The full text is in
[`LICENSE`](../LICENSE) and is installed as `share/CySlyn/licenses/CySlyn-MIT.txt`.

## SDL3 — zlib (private backend)

CySlyn's desktop/mobile backend is **SDL3 3.4.2** (tag `release-3.4.2`, commit
`683181b47cfabd293e3ea409f838915b8297a4fd`), built from **unmodified** upstream sources and linked
**statically and privately**:

| Aspect | Policy |
| --- | --- |
| Licence | zlib (permissive, no copyleft, commercial use allowed) |
| Notice | [`third_party/licenses/SDL3-zlib.txt`](../third_party/licenses/SDL3-zlib.txt), installed as `share/CySlyn/licenses/SDL3-zlib.txt` (SDL3 also installs its own `licenses/SDL3/LICENSE.txt`) |
| Provenance | [`third_party/manifest.json`](../third_party/manifest.json) (repository, tag, revision, licence SHA-256) |
| Modifications | none; altered versions would have to be marked as such (zlib clause 2) |
| Network | never downloaded: `CYSLYN_SDL3_SOURCE_DIR`, `third_party/sdl3/`, `../third_party/SDL3` or `find_package(SDL3)` |
| API exposure | none: no SDL header or `SDL_*` type in `include/cyslyn/` (enforced by `tests/Contracts.cpp` and the per-header compile checks) |

### What shipping products must do

The zlib licence does **not** require attribution in binaries. Clause 1 asks that the origin is not
misrepresented and appreciates an acknowledgment; clause 3 requires keeping the notice in *source*
distributions. CySlyn's recommendation for Cyngine titles:

1. Keep `SDL3-zlib.txt` next to the other third-party notices of the game (credits/legal screen or `licenses/` folder).
2. Keep `third_party/licenses/SDL3-zlib.txt` in any source redistribution of CySlyn.

### Generated tables

`include/cyslyn/events/ScancodeList.inl` and `tests/ScancodeParityTable.inl` are generated from SDL3's
`SDL_scancode.h` / `SDL_keymap.c` (`scripts/generate_scancodes.py`). They contain USB HID usage values (a public
standard) and SDL's short key-name strings; the generated files carry the zlib attribution in their header.

## Other dependencies

CyInsightLib 0.1.0 (revision `fc67532b4e4d4a848820e537b594ccb003ef3895`) is an optional MIT tracing runtime,
used only with `CYSLYN_TRACE=ON`. Its unmodified license is in
[`third_party/licenses/CyInsightLib-MIT.txt`](../third_party/licenses/CyInsightLib-MIT.txt) and is installed with
instrumented CySlyn packages. The application supplies one common runtime and owns its session. CySlyn does
not instrument SDL3 or other dependencies. See the [tracing guide](../Documentation/Documentation.html#/en/tracing).

| Component | Used by | Licence | Shipped? |
| --- | --- | --- | --- |
| Vulkan-Headers | tests and `VulkanSurfaceBootstrap` example only (auto-detected from Cyveyl/CyFold or `CYSLYN_VULKAN_HEADERS_DIR`) | Apache-2.0 OR MIT | no — the library never includes `vulkan.h` |
| DXGI (`dxgi.lib`) | Windows HDR luminance query | Windows SDK system library | system component |

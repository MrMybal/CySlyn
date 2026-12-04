---
id: tracing
title: Debugging with CyInsightLib
description: Capture CySlyn operations in the application's common tracing session.
section: Manual
order: 95
parent: integration
revision: 1
---

## Enable instrumentation {#build}

`CYSLYN_TRACE` defaults to OFF. OFF needs no CyInsightLib checkout, headers or runtime: all private trace
macros disappear and their arguments are not evaluated. SDL3 is still resolved locally as before.

```sh
cmake --preset windows-x64-trace
cmake --build --preset windows-x64-trace
ctest --preset windows-x64-trace
```

Use `portable-trace` with Ninja on other desktop platforms. The helper also accepts `--trace` and
`--cyinsightlib <source-directory>`. With tracing enabled, resolution tries the parent's
`CyInsightLib::CyInsightLib` target, an installed CyInsightLib package of exactly version 0.1.1 (releases promise no
binary compatibility), then GitHub revision
`bc844721f2c1be0d037cc506be4f7d0d921329a4`. The private repository uses your usual Git credential manager;
never put credentials in the URL or CMake files. `FETCHCONTENT_SOURCE_DIR_CYINSIGHTLIB` supplies local sources.

The fallback builds one shared runtime. Its options are scoped so SDL3 and the host keep their build settings.
No CySlyn instrumentation is added to SDL3, Vulkan-Headers, CyDoc or the runtime itself.

## Own the session in the application {#session}

Supply the common runtime before `add_subdirectory(CySlyn)` in a superbuild and enable `CYSLYN_TRACE`.
The application links the same runtime and controls `cyi::Session`; CySlyn creates no session, worker or trace file.
For DLL/plugin hosts, resolve every instrumented module to the same shared runtime, with compatible compiler,
architecture, C++ runtime and Debug/Release configuration.

```cpp
#include <CyInsightLib/CyInsight.hpp>

cyi::Session session;
cyi::Config config;
config.file = "capture.cytrace";
std::string error;
const bool tracing = session.Start(config, error);
// Run your application even if tracing could not start.
// Frame boundaries and thread names belong to the application.
// Close scopes and join producer threads before stopping/unloading modules.
session.Stop();
```

Call `Read()` from an overlay or control path, outside measured work. An empty `config.file` enables live-only
collection. With `background_thread=false`, call `Pump()` explicitly. See the
[upstream session integration guide](https://github.com/MrMybal/CyInsightLib/blob/main/docs/Integration.md).

## Capture an example {#capture}

The trace preset builds a small headless application which owns its session and frame boundaries:

```sh
build/windows-x64-trace/Release/cyslyn_example_TraceCapture.exe capture.cytrace
```

For a portable build, run `build/portable-trace/cyslyn_example_TraceCapture`. The file contains native
CyInsightLib events, suitable for its trace reader. Windows examples/tests copy the runtime DLL next to their
executable. Installed instrumented packages resolve CyInsightLib with `find_dependency`; deploy the compatible
runtime with your application. Default, non-instrumented packages have no such dependency.

## Available measurements {#measurements}

Scopes prefixed `CySlyn.` cover system/window lifetime, event pumping and waiting, fullscreen changes,
clipboard/dialog calls, monitor/HDR queries and Vulkan surface operations. SDL3 backend scopes measure
CySlyn's calls around the native backend; they do not instrument SDL internals. Vulkan scopes measure CPU
surface management, not GPU rendering time.

`CySlyn.EventQueue.events` and `.textBytes` sample queue usage immediately before `clear()`.
`.dropped` and `.truncated` sample the queue's cumulative counters, reset only by `resetCounters()`.
`CySlyn.EventQueue.full` and `.textTruncated` mark capacity pressure. Values from multiple queues share metric
names; the capture does not attach a per-queue identity. Typed text, window titles, clipboard contents and
selected file paths are not trace payloads.

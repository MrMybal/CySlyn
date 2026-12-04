---
id: overview
title: CySlyn
description: Start with windows, raw events and GPU surfaces.
section: Manual
order: 0
revision: 2
---

## Purpose {#purpose}

CySlyn 0.1.1 is the standalone C++20 windowing, display/HDR, OS-lifecycle and GPU-surface layer of Cyngine.
A private SDL3 backend serves native platforms; Null provides a deterministic simulated desktop.
Public headers contain standard C++ types and opaque native/GPU handles.

The consumer owns rendering, input actions and the game loop. Cyveyl can use the Vulkan surface bridge;
CyPylor can receive raw events while sharing SDL3.

## Choose a task {#start}

- [Build and create a first window](doc:quickstart#first-window).
- [Choose CMake targets and share SDL3](doc:integration#targets).
- [Manage windows, DPI and HDR](doc:displays#modes).
- [Read keyboard, mouse and text events](doc:events#queue).
- [Create a Vulkan surface](doc:vulkan#surface).
- [Use OS services and mobile lifecycle](doc:os-services#dialogs).
- [Simulate a headless desktop](doc:headless#simulation).
- [Find public APIs and error contracts](doc:api#headers).
- [Capture CySlyn operations with CyInsightLib](doc:tracing#build).
- [Resolve common problems](doc:troubleshooting#backend).

## Versions and platforms {#versions}

| Component | Version | Role / license |
| --- | --- | --- |
| CySlyn | 0.1.1 | C++ static library, MIT |
| SDL3 | 3.4.2 reference backend | Private OS backend, zlib |
| CyDoc | 0.2.0 | HTML reader, MIT |

Windows and Linux are the exercised desktop targets. Android arm64 currently has build/link coverage only.
macOS/iOS paths exist through SDL3 but have not been built for this publication.
Read [platform limitations](doc:troubleshooting#platforms) before choosing a target.

Open `Documentation.html` alongside its complete `DocData/` folder. Search or Ctrl+K finds tasks and symbols;
the language selector switches between English and French. The library has no separate graphical editor.

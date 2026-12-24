# CornerStoneSDK

> A two-layer SDK skeleton for game engines: an engine-agnostic C++ core
> (Layer1) and thin engine wrappers (Layer2) for Unreal and Unity.

![C++14](https://img.shields.io/badge/C%2B%2B-14-00599C?logo=cplusplus&logoColor=white)
![Unreal](https://img.shields.io/badge/Unreal_Engine-5-0E1128?logo=unrealengine&logoColor=white)
![Unity](https://img.shields.io/badge/Unity-6-000000?logo=unity&logoColor=white)
![Platforms](https://img.shields.io/badge/Win64%2C_macOS%2C_Android%2C_iOS-444444)
![License](https://img.shields.io/badge/License-MIT-green)

## Why

Shipping a platform SDK into live game engines taught me two things.

1. **Memory has to stay on one heap.** An SDK that allocates with the C++
   standard allocator inside an engine that has its own allocator, and lets
   the other side free that memory, is a crash waiting to happen. I debugged
   exactly this in production: a `std::string` handed across the boundary
   between Unreal's binned malloc and the standard allocator crashed only
   once it outgrew the small-string buffer.
2. **A raw C++ core with per-call callbacks is not enough on its own.** When
   every game team integrates the core directly, every team has to know which
   thread a callback runs on and how long its objects live. The result is
   engine objects touched from worker threads, callbacks into destroyed
   objects, and support tickets.

CornerStoneSDK puts each concern in its own layer:

- **Layer1** fixes the boundary rules in one place: host-injected memory and
  threads, a callback queue that the host pumps on a thread it chooses,
  UTF-8 strings copied on entry, and no STL types or exceptions across the
  boundary.
- **Layer2** turns those rules into engine idioms, so game code never has to
  know them: the Unreal module pumps on the game thread and exposes Blueprint
  nodes, and the Unity component pumps from `Update()`.

## Architecture

```
Game code     Blueprint "Download File" node    C# CornerstoneComponent.Download
                          |                                  |
Layer2        Unreal: FCornerStoneUEModule      Unity: CornerstoneComponent
              FMemory + FRunnableThread hooks   C ABI (cornerstone_c_api)
              FTSTicker -> RunCallbacks()       Update() -> CSRunCallbacks()
                          |                                  |
Layer1        src/cornerstonesdkcore.h  (one header + one static library)
              Initialize  RequestDownload  RequestWork  Cancel  RunCallbacks
              task registry, callback queue, thread pool, libcurl download
```

### Layer1 contract (`src/cornerstonesdkcore.h`)

| Rule | How |
|------|-----|
| Callbacks never run on SDK worker threads | Workers queue results. The host calls `RunCallbacks()` on the thread it chooses. |
| Exactly one completion per accepted request | A task cancelled while queued completes with `kCancelled`. `Shutdown()` discards what was not pumped yet. |
| Memory stays on the host heap | `MemoryHooks` are fixed by the first `Initialize()`. SDK containers use an STL allocator routed through them. |
| Threads belong to the host | `ThreadHooks` create the workers (`FRunnableThread` in Unreal). |
| Nothing owned crosses the boundary | UTF-8 `const char*` in, copied before the call returns. Callback pointers are valid only during the call. |
| A fast download cannot flood the host | Progress is coalesced to the latest value per task per pump, in 1% steps. |

```cpp
cornerstone::MemoryHooks memory{ &EngineMalloc, &EngineRealloc, &EngineFree };
cornerstone::InitParams params;
params.memory = &memory;
cornerstone::Initialize(params);

cornerstone::TaskId id;
cornerstone::RequestDownload(url, path, &OnProgress, &OnComplete, user, &id);

// Every frame, on the game thread:
cornerstone::RunCallbacks();
```

### Layer2: Unreal (`unreal/CornerStoneUE`)

- Module startup injects `FMemory` and `FRunnableThread`, then pumps Layer1
  from `FTSTicker`. That runs on the game thread and keeps ticking while no
  world ticks (map travel, menus).
- Layer1 is a private dependency. Game modules include `CornerStoneUE.h`
  and never see Layer1 types or worker threads.
- `FCornerStoneUEModule::Download(Url, Path, OnProgress, OnComplete)` takes
  `TFunction` callbacks that run on the game thread. Requests are looked up
  by id, so the SDK never holds a pointer to an engine object.
- Blueprint: a `Download File` async node with OnProgress, OnSuccess and
  OnFailure pins. It reaches itself through a `TWeakObjectPtr`, task ids are
  `int64` (Blueprint has no `uint64`), and results are a `uint8` `UENUM`.
- libcurl comes from the engine, so the link does not see two copies.

### Layer2: Unity (`unity/`)

- `cornerstone_c_api.*` is the C ABI over Layer1 for P/Invoke.
- `CornerstoneComponent` initializes in `Awake()`, pumps in `Update()` and
  shuts down in `OnDestroy()`. Native callbacks are static
  `[MonoPInvokeCallback]` methods (IL2CPP) that look requests up by id.
- Strings go over as UTF-8 bytes, because the default marshaling uses the
  ANSI code page on Windows and breaks non-ASCII paths.

## Building

| Target | How |
|--------|-----|
| Windows: Layer1 lib, tests, Unity DLL | `cmake -S . -B build -A x64` then `cmake --build build --config Release` |
| Unreal plugin | Build Layer1 (above), run `python tools/copy_headers_and_libs.py Win64`, then copy `unreal/CornerStoneUE` into a project's `Plugins/` |
| Unity | Put `build/Release/CornerStoneSDK.dll` and `unity/CornerStoneSDK/Runtime/*.cs` in a project and add `CornerstoneComponent` to a scene |
| Android (.a / Unity .so) | `android/build_android.py` (CMake/NDK) |
| iOS | `ios/CornerStoneSDK.xcodeproj` |
| Visual Studio | `v143/CornerStoneSDK.sln` (runs cpplint before each build) |

Layer1 links libcurl 8.x from `external/libcurl` on Windows and uses the
system libcurl elsewhere. **The Windows libcurl files are not in this
repository.** Before building, put the headers in `external/libcurl/include`
and `libcurl.lib`, `libssl.lib`, `libcrypto.lib`, `nghttp2.lib` and
`zlibstatic.lib` in `external/libcurl/lib/Win64/Release`. Windows libs are
built with `/MD` to match the Unreal CRT. Style: Google C++ (`cpplint`).

### Tests

| Binary | Checks |
|--------|--------|
| `cs_smoke` (`src/main.cpp`) | Offline: callbacks only inside `RunCallbacks()`, exactly-once completion, cancelling queued and running tasks, nested pumps, `Shutdown()` dropping undelivered callbacks, hooks fixed per process, host allocator in use |
| `cs_console_download` (`samples/console_download`) | Real HTTPS downloads with progress and cancellation, pumped from a main loop |

## Status

This is a sample that shows the two-layer structure. No further features are
planned.

### What works

- Layer1: namespace API, callback pump, task registry, host memory and thread hooks
- Download task: TLS verification on (OS certificate store on Windows), HTTP errors fail, partial files removed, UTF-8 paths on Windows
- Cancellation of queued tasks and of running downloads
- Unity Layer2, verified on Windows against the native DLL with a stub `UnityEngine` harness
- Unreal Layer2 builds and links on UE 5.6 Win64 (Editor and Game targets)

### Known limits

- The Unreal `Download File` node compiles, but it has not been run in an editor session.
- The prebuilt Android libs predate the current Layer1 API, so Android and iOS need a rebuild before use.
- OpenSSL on Android needs a PEM file through `InitParams::ca_bundle_path`.
- `v143/CornerStoneSDK.sln` links only in Debug. Use the CMake build for Release.
- The default allocator is std `malloc` and ignores `align`.
- libcurl's own allocations use its default allocator (`curl_global_init_mem` would conflict with the engine's libcurl).
- There is no CI. The tests are run locally.

## Author

**Eunil Park (박은일)**, Game Client & SDK Engineer (C++, 13 yrs)
[Portfolio](https://souleid.github.io) | [LinkedIn](https://www.linkedin.com/in/eunil-park-kor) | souleid@gmail.com

Licensed under the [MIT License](LICENSE).

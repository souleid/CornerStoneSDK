# CornerStoneSDK Samples

| Sample | Shows | Entry |
|--------|-------|-------|
| [`console_download`](console_download/) | Host-allocator injection, async downloads with progress, cancellation, the `RunCallbacks()` pump in a main loop, shutdown | `console_download/main.cpp` |

## Build (Windows)

From the repository root:

```
cmake -S . -B build -A x64
cmake --build build --config Release
build/Release/cs_console_download.exe
```

Requires libcurl under `external/libcurl` (see the root README).

## Roadmap
- `unity/` sample scene: a download through `CornerstoneComponent` (C#)
- `unreal/` sample: the `Download File` Blueprint node

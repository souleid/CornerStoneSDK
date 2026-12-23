// Copyright 2025 souleid
//
// CornerStoneSDK Layer1 public API.
//
// Layer1 is the engine-agnostic C++ core. It is shipped as a static library
// together with this single header; engine wrappers (Layer2) include nothing
// else from src/.
//
// Threading contract
//   - Every function here may be called from any thread.
//   - Callbacks never run on SDK worker threads. Workers queue their results,
//     and the host delivers them by calling RunCallbacks() on the thread it
//     chooses (game thread, Unity main thread, ...). Call RunCallbacks() from
//     one thread only.
//   - Every accepted request gets exactly one completion callback, as long as
//     RunCallbacks() is pumped before Shutdown(). Shutdown() discards
//     callbacks that have not been delivered yet.
//
// Ownership contract
//   - Strings passed in (UTF-8) are copied before the call returns.
//   - Pointers handed to callbacks are valid only during the callback.
//   - Memory is never freed on the other side of the boundary: the SDK frees
//     only what it allocated, the host frees only what it allocated.
//   - No exceptions and no STL types cross this boundary.

#ifndef SRC_CORNERSTONESDKCORE_H_
#define SRC_CORNERSTONESDKCORE_H_

#include <cstddef>
#include <cstdint>

namespace cornerstone {

using TaskId = std::uint64_t;
constexpr TaskId kInvalidTaskId = 0;

enum class Result : std::int32_t {
  kOk = 0,
  kCancelled = 1,
  kNotInitialized = 2,
  kAlreadyInitialized = 3,
  kInvalidArgument = 4,
  kEnqueueFailed = 5,
  kNotFound = 6,
  kGenericError = 100,
  kFileError = 101,
  kNetworkError = 102,
};

// Host memory hooks. Every allocation the SDK owns goes through these, so the
// SDK shares the engine heap (e.g. Unreal FMemory) and shows up in its
// profiler. Installed once per process; null fields fall back to std malloc.
struct MemoryHooks {
  void* (*malloc_fn)(std::size_t size, std::uint32_t align) = nullptr;
  void* (*realloc_fn)(void* ptr, std::size_t size,
                      std::uint32_t align) = nullptr;
  void (*free_fn)(void* ptr) = nullptr;
};

struct ThreadDesc {
  const char* name = nullptr;
  std::uint32_t stack_size = 0;  // 0 = platform default
};

using ThreadEntry = void (*)(void* arg);

// Host thread hooks. start_fn creates a thread that runs entry(arg) and
// returns an opaque handle; join_fn waits for it and releases the handle.
// Installed once per process; null fields fall back to std::thread.
struct ThreadHooks {
  void* (*start_fn)(const ThreadDesc& desc, ThreadEntry entry,
                    void* arg) = nullptr;
  void (*join_fn)(void* thread) = nullptr;
};

struct InitParams {
  std::uint32_t worker_count = 2;
  const MemoryHooks* memory = nullptr;   // null = std malloc
  const ThreadHooks* threads = nullptr;  // null = std::thread
  // PEM bundle for TLS verification. null = platform default
  // (OS certificate store on Windows).
  const char* ca_bundle_path = nullptr;
};

// Called on the thread that pumps RunCallbacks().
using ProgressCallback = void (*)(TaskId id, double progress, void* user);
using CompleteCallback = void (*)(TaskId id, Result result, void* user);

// Runs on an SDK worker thread. Must not touch engine objects.
using WorkFunction = Result (*)(void* user);

Result Initialize(const InitParams& params);

// Drops queued tasks, asks running tasks to stop, waits for workers, and
// discards undelivered callbacks.
void Shutdown();

bool IsInitialized();

// Downloads url to save_path. Progress is reported in [0, 1] and coalesced to
// at most one callback per task per RunCallbacks().
Result RequestDownload(const char* url, const char* save_path,
                       ProgressCallback on_progress,
                       CompleteCallback on_complete, void* user,
                       TaskId* out_id);

// Runs work(user) on a worker thread, then reports its result.
Result RequestWork(WorkFunction work, CompleteCallback on_complete,
                   void* user, TaskId* out_id);

// A queued task is dropped and completes with kCancelled. A running download
// stops at its next progress check; a running work function runs to the end.
Result Cancel(TaskId id);
void CancelAll();

// Delivers queued callbacks on the calling thread and returns how many ran.
// Safe to call every frame. Nested calls from inside a callback return 0.
std::size_t RunCallbacks();

const char* ResultToString(Result result);

}  // namespace cornerstone

#endif  // SRC_CORNERSTONESDKCORE_H_

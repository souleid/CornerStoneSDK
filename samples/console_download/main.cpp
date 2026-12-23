// Copyright 2026 souleid
//
// CornerStoneSDK sample: async file download with progress and cancellation,
// written the way an engine wrapper (Layer2) uses the Layer1 API.
//
// What this sample demonstrates:
//   1. Host-allocator injection: the host hands its malloc/realloc/free to
//      the SDK at Initialize(). SDK-owned allocations go through it, which
//      keeps the SDK on the engine heap (e.g. Unreal FMemory). A counting
//      allocator stands in for the engine here.
//   2. The callback pump: workers never call back into the host. The main
//      loop calls RunCallbacks() once per "frame", and every progress and
//      completion callback runs right there, on the main thread.
//   3. Cancelling a download by id.
//   4. Shutdown.
//
// Build: CMake target cs_console_download (see samples/README.md).

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "src/cornerstonesdkcore.h"

namespace cs = cornerstone;

namespace {

// ---------------------------------------------------------------------------
// 1) Host allocator: pretend we are the game engine.
// ---------------------------------------------------------------------------
std::atomic<std::size_t> g_host_alloc_count{0};
std::atomic<std::size_t> g_host_free_count{0};

void* HostMalloc(std::size_t size, std::uint32_t /*align*/) {
  g_host_alloc_count.fetch_add(1, std::memory_order_relaxed);
  return std::malloc(size);
}

void* HostRealloc(void* ptr, std::size_t size, std::uint32_t /*align*/) {
  return std::realloc(ptr, size);
}

void HostFree(void* ptr) {
  if (ptr) g_host_free_count.fetch_add(1, std::memory_order_relaxed);
  std::free(ptr);
}

// ---------------------------------------------------------------------------
// 2) Download list. Replace with your own URLs if these are unavailable.
// ---------------------------------------------------------------------------
struct Download {
  const char* url;
  const char* save_path;
};

const Download kDownloads[] = {
  {"https://sample-files.com/downloads/documents/txt/simple.txt",
   "sample_out_1.txt"},
  {"https://sample-files.com/downloads/documents/txt/long-doc.txt",
   "sample_out_2.txt"},
  {"https://sample-files.com/downloads/documents/txt/ascii-art.txt",
   "sample_out_3.txt"},
};

// Lives on the main thread only, because callbacks only run inside
// RunCallbacks() on the main thread. No locks needed.
int g_finished = 0;

void OnProgress(cs::TaskId id, double progress, void* /*user*/) {
  constexpr int kWidth = 24;
  const int filled = static_cast<int>(progress * kWidth);
  std::string bar(static_cast<std::size_t>(filled), '#');
  bar.resize(kWidth, '-');
  std::printf("[task %llu] [%s] %5.1f%%\n",
    static_cast<unsigned long long>(id), bar.c_str(), progress * 100.0);  // NOLINT
}

void OnComplete(cs::TaskId id, cs::Result result, void* user) {
  const Download* d = static_cast<const Download*>(user);
  std::printf("[task %llu] %s -> %s\n",
    static_cast<unsigned long long>(id), d->save_path,  // NOLINT
    cs::ResultToString(result));
  ++g_finished;
}

}  // namespace

int main() {
  cs::MemoryHooks host_alloc;
  host_alloc.malloc_fn = &HostMalloc;
  host_alloc.realloc_fn = &HostRealloc;
  host_alloc.free_fn = &HostFree;

  cs::InitParams params;
  params.worker_count = 2;
  params.memory = &host_alloc;
  if (cs::Initialize(params) != cs::Result::kOk) {
    std::printf("[sdk] init failed\n");
    return 1;
  }
  std::printf("[sdk] init ok (2 workers, host allocator injected)\n");

  std::vector<cs::TaskId> submitted;
  for (const Download& d : kDownloads) {
    cs::TaskId id = cs::kInvalidTaskId;
    // user points at static data, so it outlives the task. A wrapper
    // that passes an engine object here must keep it alive until
    // OnComplete, or look it up by id instead.
    const cs::Result r = cs::RequestDownload(
      d.url, d.save_path, &OnProgress, &OnComplete,
      const_cast<Download*>(&d), &id);
    if (r != cs::Result::kOk) {
      std::printf("[main] request failed: %s\n", cs::ResultToString(r));
      continue;
    }
    submitted.push_back(id);
    std::printf("[main] submitted task %llu\n",
      static_cast<unsigned long long>(id));  // NOLINT
  }

  // Cancel the last one right away. If it is still queued it completes with
  // "cancelled"; if a worker already picked it up, the transfer aborts at its
  // next progress check.
  if (!submitted.empty()) {
    const cs::Result r = cs::Cancel(submitted.back());
    std::printf("[main] cancel task %llu -> %s\n",
      static_cast<unsigned long long>(submitted.back()),  // NOLINT
      cs::ResultToString(r));
  }

  // The "game loop": pump once per frame until everything completed.
  const auto start = std::chrono::steady_clock::now();
  while (g_finished < static_cast<int>(submitted.size())) {
    cs::RunCallbacks();
    if (std::chrono::steady_clock::now() - start > std::chrono::seconds(20)) {
      std::printf("[main] timeout, shutting down\n");
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(16));
  }

  cs::Shutdown();
  std::printf("[sdk] shutdown\n");

  std::printf("[host allocator] malloc calls: %zu / free calls: %zu\n",
    g_host_alloc_count.load(), g_host_free_count.load());
  return 0;
}

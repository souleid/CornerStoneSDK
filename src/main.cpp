// Copyright 2025 souleid
//
// Offline smoke test for the Layer1 API: callback pump, cancellation,
// shutdown rules and host-allocator injection. Exit code 0 = all passed.
// See samples/console_download for a real download with progress.

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <thread>
#include <vector>

#include "src/cornerstonesdkcore.h"

namespace cs = cornerstone;

namespace {

int g_failures = 0;

#define VERIFY(cond)                                                    \
  do {                                                                 \
    if (cond) {                                                        \
      std::printf("  ok    %s\n", #cond);                              \
    } else {                                                           \
      std::printf("  FAIL  %s  (line %d)\n", #cond, __LINE__);         \
      ++g_failures;                                                    \
    }                                                                  \
  } while (0)

std::atomic<std::size_t> g_host_mallocs{ 0 };
std::atomic<std::size_t> g_host_frees{ 0 };

void* HostMalloc(std::size_t size, std::uint32_t /*align*/) {
  g_host_mallocs.fetch_add(1);
  return std::malloc(size);
}
void* HostRealloc(void* ptr, std::size_t size, std::uint32_t /*align*/) {
  return std::realloc(ptr, size);
}
void HostFree(void* ptr) {
  if (ptr) g_host_frees.fetch_add(1);
  std::free(ptr);
}

void* OtherMalloc(std::size_t size, std::uint32_t /*align*/) {
  return std::malloc(size);
}

std::thread::id g_main_thread;

struct Outcome {
  std::atomic<int> calls{ 0 };
  std::atomic<int> result{ -1 };
  std::atomic<bool> on_main_thread{ false };
};

void RecordOutcome(cs::TaskId /*id*/, cs::Result result, void* user) {
  Outcome* o = static_cast<Outcome*>(user);
  o->calls.fetch_add(1);
  o->result.store(static_cast<int>(result));
  o->on_main_thread.store(std::this_thread::get_id() == g_main_thread);
}

cs::Result ReturnOk(void* /*user*/) {
  return cs::Result::kOk;
}

cs::Result ReturnFileError(void* /*user*/) {
  return cs::Result::kFileError;
}

// Holds a worker until the test opens the gate.
std::atomic<bool> g_gate_open{ false };
std::atomic<bool> g_blocker_started{ false };
cs::Result BlockUntilGateOpens(void* /*user*/) {
  g_blocker_started.store(true);
  while (!g_gate_open.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return cs::Result::kOk;
}

std::size_t g_nested_pump_result = 99;
void PumpFromInsideCallback(cs::TaskId, cs::Result, void* user) {
  g_nested_pump_result = cs::RunCallbacks();
  RecordOutcome(0, cs::Result::kOk, user);
}

// Pumps until pred() holds or two seconds pass.
template <class Pred>
bool PumpUntil(Pred pred) {
  const auto deadline =
    std::chrono::steady_clock::now() + std::chrono::seconds(2);
  while (!pred()) {
    if (std::chrono::steady_clock::now() > deadline) return false;
    cs::RunCallbacks();
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return true;
}

void TestBeforeInitialize() {
  std::printf("[before Initialize]\n");
  cs::TaskId id = 123;
  VERIFY(cs::RequestWork(&ReturnOk, nullptr, nullptr, &id) ==
         cs::Result::kNotInitialized);
  VERIFY(id == cs::kInvalidTaskId);
  VERIFY(cs::RunCallbacks() == 0);
  VERIFY(!cs::IsInitialized());
}

void TestInitialize(const cs::MemoryHooks& hooks) {
  std::printf("[Initialize]\n");
  cs::InitParams params;
  params.worker_count = 1;  // one worker keeps queue order predictable
  params.memory = &hooks;
  VERIFY(cs::Initialize(params) == cs::Result::kOk);
  VERIFY(cs::IsInitialized());
  VERIFY(cs::Initialize(params) == cs::Result::kAlreadyInitialized);
}

void TestCallbacksRunOnPumpThread() {
  std::printf("[callbacks run only inside RunCallbacks]\n");
  Outcome ok_outcome, err_outcome;
  cs::TaskId a = 0, b = 0;
  VERIFY(cs::RequestWork(&ReturnOk, &RecordOutcome, &ok_outcome, &a) ==
         cs::Result::kOk);
  VERIFY(cs::RequestWork(&ReturnFileError, &RecordOutcome, &err_outcome,
                         &b) == cs::Result::kOk);
  VERIFY(a != cs::kInvalidTaskId && b != cs::kInvalidTaskId && a != b);

  // Work finishes on the worker, but nothing is delivered without a pump.
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  VERIFY(ok_outcome.calls.load() == 0);

  VERIFY(PumpUntil([&] {
    return ok_outcome.calls.load() && err_outcome.calls.load();
  }));
  VERIFY(ok_outcome.calls.load() == 1);
  VERIFY(ok_outcome.result.load() == static_cast<int>(cs::Result::kOk));
  VERIFY(ok_outcome.on_main_thread.load());
  VERIFY(err_outcome.result.load() ==
         static_cast<int>(cs::Result::kFileError));

  // Exactly once: more pumps deliver nothing new.
  cs::RunCallbacks();
  VERIFY(ok_outcome.calls.load() == 1);
}

void TestCancel() {
  std::printf("[Cancel / CancelAll]\n");
  g_gate_open.store(false);
  g_blocker_started.store(false);
  Outcome blocker, queued, queued2, queued3;
  cs::TaskId blocker_id = 0, queued_id = 0, q2 = 0, q3 = 0;
  cs::RequestWork(&BlockUntilGateOpens, &RecordOutcome, &blocker,
                  &blocker_id);
  while (!g_blocker_started.load()) std::this_thread::yield();

  // The only worker is busy, so these wait in the queue.
  cs::RequestWork(&ReturnOk, &RecordOutcome, &queued, &queued_id);
  cs::RequestWork(&ReturnOk, &RecordOutcome, &queued2, &q2);
  cs::RequestWork(&ReturnOk, &RecordOutcome, &queued3, &q3);

  VERIFY(cs::Cancel(queued_id) == cs::Result::kOk);
  VERIFY(cs::Cancel(queued_id) == cs::Result::kNotFound);  // already done
  VERIFY(cs::Cancel(987654321) == cs::Result::kNotFound);
  cs::CancelAll();

  g_gate_open.store(true);
  VERIFY(PumpUntil([&] {
    return blocker.calls.load() && queued.calls.load() &&
           queued2.calls.load() && queued3.calls.load();
  }));
  VERIFY(queued.result.load() == static_cast<int>(cs::Result::kCancelled));
  VERIFY(queued2.result.load() == static_cast<int>(cs::Result::kCancelled));
  VERIFY(queued3.result.load() == static_cast<int>(cs::Result::kCancelled));
  // A running work function is not interrupted.
  VERIFY(blocker.result.load() == static_cast<int>(cs::Result::kOk));
}

void TestNestedPump() {
  std::printf("[nested RunCallbacks]\n");
  Outcome o;
  cs::RequestWork(&ReturnOk, &PumpFromInsideCallback, &o, nullptr);
  VERIFY(PumpUntil([&] { return o.calls.load() == 1; }));
  VERIFY(g_nested_pump_result == 0);
}

void TestDownloadErrors() {
  std::printf("[download argument and network errors]\n");
  cs::TaskId id = 1;
  VERIFY(cs::RequestDownload(nullptr, "x.bin", nullptr, nullptr, nullptr,
                             &id) == cs::Result::kInvalidArgument);
  VERIFY(id == cs::kInvalidTaskId);
  VERIFY(cs::RequestDownload("cs-test://nowhere", "", nullptr, nullptr,
                             nullptr, &id) == cs::Result::kInvalidArgument);

  // libcurl rejects the unknown scheme at once, so this needs no network.
  const char* path = "cs_smoke_failed.bin";
  Outcome o;
  VERIFY(cs::RequestDownload("cs-test://nowhere/file.bin", path, nullptr,
                             &RecordOutcome, &o, &id) == cs::Result::kOk);
  VERIFY(PumpUntil([&] { return o.calls.load() == 1; }));
  VERIFY(o.result.load() == static_cast<int>(cs::Result::kNetworkError));
  VERIFY(!std::ifstream(path).good());  // partial file removed
}

void TestShutdownDropsUndelivered(const cs::MemoryHooks& hooks) {
  std::printf("[Shutdown drops undelivered callbacks]\n");
  Outcome o;
  cs::RequestWork(&ReturnOk, &RecordOutcome, &o, nullptr);
  std::this_thread::sleep_for(std::chrono::milliseconds(50));  // finished
  cs::Shutdown();
  VERIFY(!cs::IsInitialized());
  VERIFY(cs::RunCallbacks() == 0);
  VERIFY(o.calls.load() == 0);

  std::printf("[re-Initialize]\n");
  cs::MemoryHooks other = hooks;
  other.malloc_fn = &OtherMalloc;
  cs::InitParams bad;
  bad.memory = &other;
  VERIFY(cs::Initialize(bad) == cs::Result::kInvalidArgument);

  cs::InitParams same;
  same.memory = &hooks;
  VERIFY(cs::Initialize(same) == cs::Result::kOk);
  VERIFY(cs::RunCallbacks() == 0);  // nothing from the old session
  Outcome after;
  cs::RequestWork(&ReturnOk, &RecordOutcome, &after, nullptr);
  VERIFY(PumpUntil([&] { return after.calls.load() == 1; }));
  cs::Shutdown();
}

}  // namespace

int main() {
  g_main_thread = std::this_thread::get_id();

  cs::MemoryHooks hooks;
  hooks.malloc_fn = &HostMalloc;
  hooks.realloc_fn = &HostRealloc;
  hooks.free_fn = &HostFree;

  TestBeforeInitialize();
  TestInitialize(hooks);
  TestCallbacksRunOnPumpThread();
  TestCancel();
  TestNestedPump();
  TestDownloadErrors();
  TestShutdownDropsUndelivered(hooks);

  std::printf("[host allocator]\n");
  VERIFY(g_host_mallocs.load() > 0);
  std::printf("  host malloc %zu / free %zu\n", g_host_mallocs.load(),
              g_host_frees.load());

  std::printf(g_failures ? "\n%d check(s) FAILED\n" : "\nall checks passed\n",
              g_failures);
  return g_failures ? 1 : 0;
}

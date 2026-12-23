// Copyright 2025 souleid
#include "src/cornerstonesdkcore.h"

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

#include "src/memory/csmemory_api.h"
#include "src/memory/memoryutils.h"
#include "src/task/task_download.h"
#include "src/task/taskmanager.h"
#include "src/thread/csthread_api.h"
#include "src/thread/managedthreadpool.h"

namespace cornerstone {
namespace {

class WorkTask final : public Task {
 public:
  WorkTask(TaskId id, WorkFunction work, void* user)
    : Task(id), work_(work), user_(user) {}

  Result Run() override {
    if (IsCancelled()) return Result::kCancelled;
    return work_(user_);
  }

 private:
  WorkFunction work_;
  void* user_;
};

class Runtime {
 public:
  // Never destroyed: joining worker threads from a static destructor can
  // deadlock under the loader lock when a plugin DLL unloads.
  static Runtime& Get() {
    static Runtime* runtime = new Runtime();
    return *runtime;
  }

  Result Initialize(const InitParams& params) {
    std::lock_guard<std::mutex> lock(lifecycle_mu_);
    if (running_.load()) return Result::kAlreadyInitialized;

    // The first Initialize fixes the hooks for the whole process, even when
    // none are given (then the std defaults are locked in). Later calls must
    // pass the same hooks, or memory from one heap would be freed on another.
    const MemoryHooks no_memory_hooks;
    const ThreadHooks no_thread_hooks;
    if (!memory::SetAllocator(
          params.memory ? *params.memory : no_memory_hooks) ||
        !thread::SetAllocator(
          params.threads ? *params.threads : no_thread_hooks)) {
      return Result::kInvalidArgument;
    }

    // Built only after the hooks are fixed: its containers allocate through
    // them, some (MSVC unordered_map) already in the constructor.
    if (!task_manager_.load()) {
      TaskManager* tm = nullptr;
      try {
        tm = CSNew<TaskManager>(&pool_);
      }
      catch (...) {
        return Result::kGenericError;
      }
      task_manager_.store(tm);
    }

    if (!TaskDownload::GlobalInit()) return Result::kGenericError;

    ca_bundle_ = params.ca_bundle_path ? params.ca_bundle_path : "";

    const std::size_t workers =
      params.worker_count ? params.worker_count : 1;
    if (pool_.Start(workers) == 0) {
      TaskDownload::GlobalCleanup();
      return Result::kGenericError;
    }
    tasks()->Open();
    running_.store(true);
    return Result::kOk;
  }

  void Shutdown() {
    std::lock_guard<std::mutex> lock(lifecycle_mu_);
    if (!running_.load()) return;
    running_.store(false);

    tasks()->BeginShutdown();  // running downloads abort
    pool_.Stop();              // queued tasks dropped, workers joined
    tasks()->Clear();          // undelivered callbacks dropped
    TaskDownload::GlobalCleanup();
  }

  bool IsRunning() const { return running_.load(); }

  Result Submit(std::shared_ptr<Task> task, ProgressCallback on_progress,
                CompleteCallback on_complete, TaskId id, void* user,
                TaskId* out_id) {
    if (!task) return Result::kGenericError;
    const Result r =
      tasks()->Submit(std::move(task), on_progress, on_complete, user);
    if (r == Result::kOk && out_id) *out_id = id;
    return r;
  }

  TaskId NextId() { return next_id_.fetch_add(1); }

  const char* ca_bundle() const { return ca_bundle_.c_str(); }

  // Null until the first Initialize.
  TaskManager* tasks() { return task_manager_.load(); }

 private:
  Runtime() = default;

  std::mutex lifecycle_mu_;
  std::atomic<bool> running_{ false };
  ManagedThreadPool pool_;
  std::atomic<TaskManager*> task_manager_{ nullptr };
  // Ids keep counting across Shutdown/Initialize so a stale id from an old
  // session never matches a new task.
  std::atomic<TaskId> next_id_{ 1 };
  std::string ca_bundle_;
};

void ForwardProgress(TaskId id, double progress) {
  TaskManager* tm = Runtime::Get().tasks();
  if (tm) tm->ReportProgress(id, progress);
}

}  // namespace

Result Initialize(const InitParams& params) {
  return Runtime::Get().Initialize(params);
}

void Shutdown() {
  Runtime::Get().Shutdown();
}

bool IsInitialized() {
  return Runtime::Get().IsRunning();
}

Result RequestDownload(const char* url, const char* save_path,
                       ProgressCallback on_progress,
                       CompleteCallback on_complete, void* user,
                       TaskId* out_id) {
  if (out_id) *out_id = kInvalidTaskId;
  if (!url || !*url || !save_path || !*save_path) {
    return Result::kInvalidArgument;
  }
  Runtime& rt = Runtime::Get();
  if (!rt.IsRunning()) return Result::kNotInitialized;

  const TaskId id = rt.NextId();
  std::shared_ptr<Task> task;
  try {
    task = util::MakeShared<TaskDownload>(
      id, url, save_path, rt.ca_bundle(),
      on_progress ? &ForwardProgress : nullptr);
  }
  catch (...) {
    return Result::kGenericError;
  }
  return rt.Submit(std::move(task), on_progress, on_complete, id, user,
                   out_id);
}

Result RequestWork(WorkFunction work, CompleteCallback on_complete,
                   void* user, TaskId* out_id) {
  if (out_id) *out_id = kInvalidTaskId;
  if (!work) return Result::kInvalidArgument;
  Runtime& rt = Runtime::Get();
  if (!rt.IsRunning()) return Result::kNotInitialized;

  const TaskId id = rt.NextId();
  std::shared_ptr<Task> task;
  try {
    task = util::MakeShared<WorkTask>(id, work, user);
  }
  catch (...) {
    return Result::kGenericError;
  }
  return rt.Submit(std::move(task), nullptr, on_complete, id, user, out_id);
}

Result Cancel(TaskId id) {
  Runtime& rt = Runtime::Get();
  if (!rt.IsRunning()) return Result::kNotInitialized;
  return rt.tasks()->Cancel(id);
}

void CancelAll() {
  Runtime& rt = Runtime::Get();
  if (!rt.IsRunning()) return;
  rt.tasks()->CancelAll();
}

std::size_t RunCallbacks() {
  TaskManager* tm = Runtime::Get().tasks();
  return tm ? tm->RunCallbacks() : 0;
}

const char* ResultToString(Result result) {
  switch (result) {
    case Result::kOk: return "ok";
    case Result::kCancelled: return "cancelled";
    case Result::kNotInitialized: return "not initialized";
    case Result::kAlreadyInitialized: return "already initialized";
    case Result::kInvalidArgument: return "invalid argument";
    case Result::kEnqueueFailed: return "enqueue failed";
    case Result::kNotFound: return "not found";
    case Result::kGenericError: return "generic error";
    case Result::kFileError: return "file error";
    case Result::kNetworkError: return "network error";
  }
  return "unknown";
}

}  // namespace cornerstone

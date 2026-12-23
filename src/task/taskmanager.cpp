// Copyright 2025 souleid
#include "src/task/taskmanager.h"

#include <utility>
#include <vector>

namespace cornerstone {
namespace {
constexpr double kProgressStep = 0.01;
}  // namespace

TaskManager::TaskManager(ManagedThreadPool* pool) : thread_pool_(pool) {
}

void TaskManager::Open() {
  std::lock_guard<std::mutex> lock(mu_);
  accepting_.store(true);
}

void TaskManager::BeginShutdown() {
  std::lock_guard<std::mutex> lock(mu_);
  accepting_.store(false);
  for (auto& kv : records_) {
    if (kv.second.task) kv.second.task->Cancel();
  }
}

void TaskManager::Clear() {
  std::lock_guard<std::mutex> lock(mu_);
  records_.clear();
  progress_order_.clear();
  completions_.clear();
}

Result TaskManager::Submit(std::shared_ptr<Task> task,
    ProgressCallback on_progress, CompleteCallback on_complete,
    void* user) {
  if (!task) return Result::kInvalidArgument;
  const TaskId id = task->GetTaskId();

  std::lock_guard<std::mutex> lock(mu_);
  if (!accepting_.load()) return Result::kNotInitialized;

  Record record;
  record.task = task;
  record.on_progress = on_progress;
  record.on_complete = on_complete;
  record.user = user;
  records_.emplace(id, std::move(record));

  // The worker owns a reference too, so the task outlives a Cancel() or
  // Shutdown() that removes the record while it is still running.
  const TaskId queued = thread_pool_->EnqueueWithId(id, [this, task]() {
    const Result result = task->Run();
    OnFinished(task->GetTaskId(), result);
  });
  if (queued == 0) {
    records_.erase(id);
    return Result::kEnqueueFailed;
  }
  return Result::kOk;
}

void TaskManager::ReportProgress(TaskId id, double progress) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!accepting_.load()) return;

  auto it = records_.find(id);
  if (it == records_.end()) return;
  Record& r = it->second;
  if (r.finished || !r.on_progress) return;
  if (progress < 1.0 && progress - r.progress < kProgressStep) return;

  r.progress = progress;
  if (!r.progress_pending) {
    r.progress_pending = true;
    progress_order_.push_back(id);
  }
}

void TaskManager::OnFinished(TaskId id, Result result) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!accepting_.load()) return;

  auto it = records_.find(id);
  if (it == records_.end()) return;
  QueueCompletion(id, &it->second, result);
}

void TaskManager::QueueCompletion(TaskId id, Record* record, Result result) {
  if (record->finished) return;
  record->finished = true;
  completions_.push_back(Completion{ id, result });
}

Result TaskManager::Cancel(TaskId id) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!accepting_.load()) return Result::kNotInitialized;

  auto it = records_.find(id);
  if (it == records_.end() || it->second.finished) return Result::kNotFound;

  if (thread_pool_->CancelById(id)) {
    // Still queued: it will never run, so complete it here.
    QueueCompletion(id, &it->second, Result::kCancelled);
  } else if (it->second.task) {
    it->second.task->Cancel();
  }
  return Result::kOk;
}

void TaskManager::CancelAll() {
  std::lock_guard<std::mutex> lock(mu_);
  if (!accepting_.load()) return;

  for (TaskId id : thread_pool_->CancelAll()) {
    auto it = records_.find(id);
    if (it != records_.end()) {
      QueueCompletion(id, &it->second, Result::kCancelled);
    }
  }
  for (auto& kv : records_) {
    if (!kv.second.finished && kv.second.task) kv.second.task->Cancel();
  }
}

std::size_t TaskManager::RunCallbacks() {
  // One pump at a time; a callback that pumps again gets 0.
  if (pumping_.exchange(true)) return 0;

  struct ProgressEvent {
    TaskId id;
    double progress;
    ProgressCallback callback;
    void* user;
  };
  struct CompleteEvent {
    TaskId id;
    Result result;
    CompleteCallback callback;
    void* user;
  };
  std::vector<ProgressEvent, StlAllocator<ProgressEvent>> progress;
  std::vector<CompleteEvent, StlAllocator<CompleteEvent>> completed;

  {
    std::lock_guard<std::mutex> lock(mu_);
    for (TaskId id : progress_order_) {
      auto it = records_.find(id);
      if (it == records_.end()) continue;
      it->second.progress_pending = false;
      progress.push_back(ProgressEvent{ id, it->second.progress,
                                        it->second.on_progress,
                                        it->second.user });
    }
    progress_order_.clear();

    while (!completions_.empty()) {
      const Completion c = completions_.front();
      completions_.pop_front();
      auto it = records_.find(c.id);
      if (it == records_.end()) continue;
      completed.push_back(CompleteEvent{ c.id, c.result,
                                         it->second.on_complete,
                                         it->second.user });
      records_.erase(it);
    }
  }

  // Callbacks run without the lock, so they may request or cancel tasks.
  // If one of them calls Shutdown(), the rest of the batch is dropped.
  std::size_t delivered = 0;
  for (const auto& e : progress) {
    if (!accepting_.load()) break;
    e.callback(e.id, e.progress, e.user);
    ++delivered;
  }
  for (const auto& e : completed) {
    if (!accepting_.load()) break;
    if (e.callback) e.callback(e.id, e.result, e.user);
    ++delivered;
  }

  pumping_.store(false);
  return delivered;
}

}  // namespace cornerstone

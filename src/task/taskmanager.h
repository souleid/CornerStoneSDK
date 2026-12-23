// Copyright 2025 souleid
#ifndef SRC_TASK_TASKMANAGER_H_
#define SRC_TASK_TASKMANAGER_H_

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/cornerstonesdkcore.h"
#include "src/memory/memoryutils.h"
#include "src/task/task.h"
#include "src/thread/managedthreadpool.h"

namespace cornerstone {

// Tracks every accepted task until its completion callback has been
// delivered. Worker threads only record events here; callbacks run later,
// inside RunCallbacks(), on whatever thread the host pumps from.
class TaskManager {
 public:
  explicit TaskManager(ManagedThreadPool* pool);
  ~TaskManager() = default;

  // Starts accepting tasks (after the pool started).
  void Open();

  // Stops accepting tasks and events, and asks running tasks to stop.
  // Call before the pool joins its workers.
  void BeginShutdown();

  // Drops all records and undelivered callbacks. Call after the pool joined.
  void Clear();

  Result Submit(std::shared_ptr<Task> task, ProgressCallback on_progress,
                CompleteCallback on_complete, void* user);

  // Worker side. Keeps only the latest value per task and skips changes
  // smaller than 1%, so a fast download cannot flood the host thread.
  void ReportProgress(TaskId id, double progress);

  Result Cancel(TaskId id);
  void CancelAll();

  std::size_t RunCallbacks();

 private:
  struct Record {
    std::shared_ptr<Task> task;
    ProgressCallback on_progress = nullptr;
    CompleteCallback on_complete = nullptr;
    void* user = nullptr;
    double progress = -1.0;
    bool progress_pending = false;
    bool finished = false;  // completion queued, not delivered yet
  };

  struct Completion {
    TaskId id;
    Result result;
  };

  void OnFinished(TaskId id, Result result);

  // Caller holds mu_.
  void QueueCompletion(TaskId id, Record* record, Result result);

  using RecordMap = std::unordered_map<
    TaskId, Record, std::hash<TaskId>, std::equal_to<TaskId>,
    StlAllocator<std::pair<const TaskId, Record>>>;

  ManagedThreadPool* thread_pool_;

  std::mutex mu_;
  std::atomic<bool> accepting_{ false };
  std::atomic<bool> pumping_{ false };
  RecordMap records_;
  std::vector<TaskId, StlAllocator<TaskId>> progress_order_;
  std::deque<Completion, StlAllocator<Completion>> completions_;
};
}  // namespace cornerstone

#endif  // SRC_TASK_TASKMANAGER_H_

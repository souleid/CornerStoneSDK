// Copyright 2025 souleid
// ManagedThreadPool provides a task queue with worker threads.
// Workers are created through the injected thread hooks.

#ifndef SRC_THREAD_MANAGEDTHREADPOOL_H_
#define SRC_THREAD_MANAGEDTHREADPOOL_H_

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <vector>

#include "src/thread/csthreadallocator.h"

namespace cornerstone {

class ManagedThreadPool {
 public:
  ManagedThreadPool();
  ~ManagedThreadPool();

  // Returns the number of workers that actually started.
  std::size_t Start(std::size_t num_threads);

  // Drops queued tasks, then joins the workers. Running tasks finish first.
  void Stop();

  bool IsRunning() const noexcept { return !stop_.load(); }

  TaskId Enqueue(std::function<void()> task);

  template <typename Func, typename ResultCallback>
  TaskId EnqueueWithResult(Func task_func, ResultCallback callback);

  // Returns 0 if the pool is stopped.
  TaskId EnqueueWithId(TaskId id, std::function<void()> task);

  // Removes a queued task. Returns false if it already started or is unknown.
  bool CancelById(TaskId id);

  // Removes every queued task and returns their ids.
  std::vector<TaskId> CancelAll();

 private:
  struct TaskEntry {
    TaskId id{0};
    std::function<void()> task;
  };

  void WorkerLoop();

  static void ThreadEntryAdapter(void* arg);

  std::vector<ThreadHandle> threads_;
  std::deque<TaskEntry> task_queue_;

  std::mutex queue_mutex_;
  std::condition_variable condition_;
  std::atomic<bool> stop_;
  std::atomic<TaskId> next_task_id_{0};
};

}  // namespace cornerstone

#include "src/thread/managedthreadpool_impl.h"

#endif  // SRC_THREAD_MANAGEDTHREADPOOL_H_

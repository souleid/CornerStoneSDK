// Copyright 2025 souleid
#ifndef SRC_TASK_TASK_H_
#define SRC_TASK_TASK_H_

#include <atomic>
#include <cstdint>

#include "src/cornerstonesdkcore.h"

namespace cornerstone {

// A unit of work that runs on a pool worker. Cancel() is cooperative: Run()
// should check IsCancelled() at safe points and return Result::kCancelled.
class Task {
 public:
  explicit Task(TaskId task_id) : task_id_(task_id) {}
  virtual ~Task() = default;

  virtual Result Run() = 0;

  TaskId GetTaskId() const { return task_id_; }

  void Cancel() { is_cancelled_.store(true); }
  bool IsCancelled() const { return is_cancelled_.load(); }

 protected:
  TaskId task_id_;
  std::atomic<bool> is_cancelled_{ false };
};

}  // namespace cornerstone

#endif  // SRC_TASK_TASK_H_

// Copyright 2025 souleid
#include "src/thread/managedthreadpool.h"

#include <utility>
#include <vector>

#include "src/thread/csthread_api.h"

namespace cornerstone {

ManagedThreadPool::ManagedThreadPool()
    : stop_(true),
      next_task_id_(1) {
}

ManagedThreadPool::~ManagedThreadPool() {
  Stop();
}

std::size_t ManagedThreadPool::Start(std::size_t num_threads) {
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (!stop_.load()) return threads_.size();
    stop_.store(false);
  }

  threads_.reserve(num_threads);

  for (std::size_t i = 0; i < num_threads; ++i) {
    ThreadDesc desc{};
    desc.name = "CornerStoneWorker";
    ThreadHandle handle = thread::Start(desc, &ThreadEntryAdapter, this);
    if (!handle) {
      continue;
    }
    threads_.push_back(handle);
  }

  if (threads_.empty()) {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    stop_.store(true);
  }
  return threads_.size();
}

void ManagedThreadPool::Stop() {
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    stop_.store(true);
    task_queue_.clear();
  }
  condition_.notify_all();

  for (auto& h : threads_) {
    thread::Join(h);
  }
  threads_.clear();
}

TaskId ManagedThreadPool::Enqueue(std::function<void()> task) {
  TaskId id = next_task_id_.fetch_add(1);
  return EnqueueWithId(id, std::move(task));
}

TaskId ManagedThreadPool::EnqueueWithId(
    TaskId id, std::function<void()> task) {
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (stop_.load()) return 0;
    task_queue_.emplace_back(TaskEntry{ id, std::move(task) });
  }
  condition_.notify_one();
  return id;
}

bool ManagedThreadPool::CancelById(TaskId id) {
  std::lock_guard<std::mutex> lock(queue_mutex_);
  for (auto it = task_queue_.begin(); it != task_queue_.end(); ++it) {
    if (it->id == id) {
      task_queue_.erase(it);
      return true;
    }
  }
  return false;
}

std::vector<TaskId> ManagedThreadPool::CancelAll() {
  std::vector<TaskId> removed;
  std::lock_guard<std::mutex> lock(queue_mutex_);
  removed.reserve(task_queue_.size());
  for (const auto& e : task_queue_) {
    removed.push_back(e.id);
  }
  task_queue_.clear();
  return removed;
}

void ManagedThreadPool::ThreadEntryAdapter(void* arg) {
  static_cast<ManagedThreadPool*>(arg)->WorkerLoop();
}

void ManagedThreadPool::WorkerLoop() {
  while (true) {
    TaskEntry entry;
    {
      std::unique_lock<std::mutex> lock(queue_mutex_);
      condition_.wait(lock, [this]() {
        return stop_.load() || !task_queue_.empty();
        });

      // Stop() already dropped whatever was still queued.
      if (stop_.load()) {
        return;
      }

      entry = std::move(task_queue_.front());
      task_queue_.pop_front();
    }

    if (entry.task) entry.task();
  }
}
}  // namespace cornerstone

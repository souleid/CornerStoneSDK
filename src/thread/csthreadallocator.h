// Copyright 2025 souleid
#ifndef SRC_THREAD_CSTHREADALLOCATOR_H_
#define SRC_THREAD_CSTHREADALLOCATOR_H_

#include "src/cornerstonesdkcore.h"

namespace cornerstone {

// Opaque to the core; the host thread hooks decide what it points to.
using ThreadHandle = void*;

class CSThreadAllocator {
 public:
  using StartFn = void* (*)(const ThreadDesc& desc, ThreadEntry entry,
                            void* arg);
  using JoinFn = void (*)(void* thread);

  static CSThreadAllocator& Instance() noexcept;

  // Fixed once per process, like the memory hooks. Null fields fall back to
  // std::thread. Re-installing the same hooks succeeds.
  bool SetAllocator(StartFn start_fn, JoinFn join_fn) noexcept;

  ThreadHandle Start(const ThreadDesc& desc, ThreadEntry entry,
                     void* arg) const noexcept;
  void Join(ThreadHandle handle) const noexcept;

 private:
  CSThreadAllocator() noexcept;
  CSThreadAllocator(const CSThreadAllocator&) = delete;
  CSThreadAllocator& operator=(const CSThreadAllocator&) = delete;

  StartFn start_fn_ = nullptr;
  JoinFn join_fn_ = nullptr;

  bool inited_ = false;
};
}  // namespace cornerstone

#endif  // SRC_THREAD_CSTHREADALLOCATOR_H_

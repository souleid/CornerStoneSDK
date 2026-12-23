// Copyright 2025 souleid
#ifndef SRC_THREAD_CSTHREAD_API_H_
#define SRC_THREAD_CSTHREAD_API_H_

#include "src/cornerstonesdkcore.h"
#include "src/thread/csthreadallocator.h"

namespace cornerstone {
namespace thread {

inline bool SetAllocator(const ThreadHooks& h) noexcept {
  return CSThreadAllocator::Instance().SetAllocator(h.start_fn, h.join_fn);
}

inline ThreadHandle Start(const ThreadDesc& d, ThreadEntry entry,
                          void* arg) noexcept {
  return CSThreadAllocator::Instance().Start(d, entry, arg);
}
inline void Join(ThreadHandle h) noexcept {
  CSThreadAllocator::Instance().Join(h);
}

}  // namespace thread
}  // namespace cornerstone

#endif  // SRC_THREAD_CSTHREAD_API_H_

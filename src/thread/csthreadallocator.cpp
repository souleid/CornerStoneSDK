// Copyright 2025 souleid
#include "src/thread/csthreadallocator.h"

#include <thread>

#include "src/memory/csnewdelete.h"

namespace cornerstone {
namespace {
// std::thread ignores the name and stack size in ThreadDesc.
void* StdStart(const ThreadDesc& /*desc*/, ThreadEntry entry, void* arg) {
  if (!entry) return nullptr;
  try {
    return CSNew<std::thread>(entry, arg);
  }
  catch (...) {
    return nullptr;
  }
}

void StdJoin(void* handle) {
  std::thread* th = static_cast<std::thread*>(handle);
  if (!th) return;

  if (th->joinable()) {
    th->join();
  }
  CSDelete(th);
}
}  // namespace

CSThreadAllocator& CSThreadAllocator::Instance() noexcept {
  static CSThreadAllocator g;
  return g;
}

CSThreadAllocator::CSThreadAllocator() noexcept {
  start_fn_ = &StdStart;
  join_fn_ = &StdJoin;
}

bool CSThreadAllocator::SetAllocator(StartFn start_fn,
  JoinFn join_fn) noexcept {
  start_fn = start_fn ? start_fn : &StdStart;
  join_fn = join_fn ? join_fn : &StdJoin;

  if (inited_) {
    return start_fn_ == start_fn && join_fn_ == join_fn;
  }
  start_fn_ = start_fn;
  join_fn_ = join_fn;
  inited_ = true;
  return true;
}

ThreadHandle CSThreadAllocator::Start(const ThreadDesc& desc,
    ThreadEntry entry, void* arg) const noexcept {
  return start_fn_ ? start_fn_(desc, entry, arg) : nullptr;
}

void CSThreadAllocator::Join(ThreadHandle handle) const noexcept {
  if (join_fn_ && handle) join_fn_(handle);
}
}  // namespace cornerstone

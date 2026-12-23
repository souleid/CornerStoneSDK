// Copyright 2025 souleid
#include "src/memory/csmemoryallocator.h"

#include <cstdlib>  // NOLINT

namespace cornerstone {
namespace {

void* StdMalloc(std::size_t s, std::uint32_t) noexcept {
  return std::malloc(s);
}

void* StdRealloc(void* p,
  std::size_t s,
  std::uint32_t) noexcept {
  return std::realloc(p, s);
}

void StdFree(void* p) noexcept {
  std::free(p);
}
}  // namespace

CSMemoryAllocator::CSMemoryAllocator() noexcept
: malloc_fn_(StdMalloc),
realloc_fn_(StdRealloc),
free_fn_(StdFree),
inited_(false) {
}

CSMemoryAllocator& CSMemoryAllocator::Instance() noexcept {
  static CSMemoryAllocator instance;
  return instance;
}

bool CSMemoryAllocator::SetAllocator(MallocFn malloc_fn,
    ReallocFn realloc_fn, FreeFn free_fn) noexcept {
  malloc_fn = malloc_fn ? malloc_fn : &StdMalloc;
  realloc_fn = realloc_fn ? realloc_fn : &StdRealloc;
  free_fn = free_fn ? free_fn : &StdFree;

  // Swapping allocators after the SDK has allocated would free memory with
  // the wrong heap, so the hooks are fixed once per process. Re-installing
  // the same hooks (e.g. Initialize after Shutdown) is fine.
  if (inited_) {
    return malloc_fn_ == malloc_fn && realloc_fn_ == realloc_fn &&
           free_fn_ == free_fn;
  }
  malloc_fn_ = malloc_fn;
  realloc_fn_ = realloc_fn;
  free_fn_ = free_fn;
  inited_ = true;
  return true;
}

void* CSMemoryAllocator::Malloc(std::size_t size,
    std::uint32_t align) const noexcept {
  return malloc_fn_(size, align);
}

void* CSMemoryAllocator::Realloc(void* ptr,
    std::size_t size,
    std::uint32_t align) const noexcept {
  return realloc_fn_(ptr, size, align);
}

void CSMemoryAllocator::Free(void* ptr) const noexcept {
  free_fn_(ptr);
}

}  // namespace cornerstone

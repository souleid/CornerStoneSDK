// Copyright 2025 souleid

#ifndef SRC_MEMORY_CSMEMORY_API_H_
#define SRC_MEMORY_CSMEMORY_API_H_

#include <cstddef>
#include <cstdint>

#include "src/cornerstonesdkcore.h"
#include "src/memory/csmemoryallocator.h"

namespace cornerstone {
namespace memory {

inline bool SetAllocator(const MemoryHooks& h) noexcept {
  return CSMemoryAllocator::Instance()
    .SetAllocator(h.malloc_fn, h.realloc_fn, h.free_fn);
}

inline void* Malloc(std::size_t size, std::uint32_t align) noexcept {
  return CSMemoryAllocator::Instance().Malloc(size, align);
}
inline void* Realloc(void* ptr, std::size_t size,
                     std::uint32_t align) noexcept {
  return CSMemoryAllocator::Instance().Realloc(ptr, size, align);
}
inline void  Free(void* ptr) noexcept {
  CSMemoryAllocator::Instance().Free(ptr);
}

}  // namespace memory
}  // namespace cornerstone

#endif  // SRC_MEMORY_CSMEMORY_API_H_

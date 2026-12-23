// Copyright 2025 souleid
#ifndef SRC_MEMORY_MEMORYUTILS_H_
#define SRC_MEMORY_MEMORYUTILS_H_

#include <cstddef>
#include <memory>
#include <new>
#include <string>
#include <utility>

#include "src/memory/csnewdelete.h"

namespace cornerstone {

template <class T>
struct CSDeleter {
  void operator()(T* p) const noexcept { CSDelete(p); }
};

template <typename T>
using UniquePtr = std::unique_ptr<T, CSDeleter<T>>;

// STL allocator that routes container storage through the injected host
// allocator, so SDK-internal containers live on the engine heap too.
template <class T>
struct StlAllocator {
  using value_type = T;

  StlAllocator() noexcept = default;
  template <class U>
  StlAllocator(const StlAllocator<U>&) noexcept {}  // NOLINT

  T* allocate(std::size_t n) {
    void* p = CSMemoryAllocator::Instance().Malloc(
      n * sizeof(T), static_cast<std::uint32_t>(alignof(T)));
    if (!p) throw std::bad_alloc();
    return static_cast<T*>(p);
  }

  void deallocate(T* p, std::size_t) noexcept {
    CSMemoryAllocator::Instance().Free(p);
  }
};

template <class T, class U>
bool operator==(const StlAllocator<T>&, const StlAllocator<U>&) noexcept {
  return true;
}
template <class T, class U>
bool operator!=(const StlAllocator<T>&, const StlAllocator<U>&) noexcept {
  return false;
}

using CharTraits = std::char_traits<char>;
using String = std::basic_string<char, CharTraits, StlAllocator<char>>;

namespace util {

template <class T, class... Args>
std::unique_ptr<T, CSDeleter<T>> MakeUnique(Args&&... args) {
  return std::unique_ptr<T, CSDeleter<T>>(
    CSNew<T>(static_cast<Args&&>(args)...));
}

// Object and control block both come from the host allocator.
template <class T, class... Args>
std::shared_ptr<T> MakeShared(Args&&... args) {
  return std::allocate_shared<T>(StlAllocator<T>(),
                                 static_cast<Args&&>(args)...);
}
}  // namespace util
}  // namespace cornerstone

#endif  // SRC_MEMORY_MEMORYUTILS_H_

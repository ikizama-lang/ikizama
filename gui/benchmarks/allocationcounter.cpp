#include "allocationcounter.h"

#include <cstddef>
#include <cstdlib>
#include <new>

namespace {

// Constant-initialized: safe in an allocation made while a thread starts or ends.
thread_local std::uint64_t allocations = 0;

void* allocate(std::size_t size)
{
    ++allocations;
    return std::malloc(size == 0 ? 1 : size);
}

void* allocateAligned(std::size_t size, std::align_val_t alignment)
{
    ++allocations;
    const auto bytes = size == 0 ? 1 : size;
#if defined(_MSC_VER)
    return _aligned_malloc(bytes, std::size_t(alignment));
#else
    // aligned_alloc wants a multiple of the alignment.
    const auto align = std::size_t(alignment);
    return std::aligned_alloc(align, (bytes + align - 1) / align * align);
#endif
}

void releaseAligned(void* pointer) noexcept
{
#if defined(_MSC_VER)
    _aligned_free(pointer);
#else
    std::free(pointer);
#endif
}

} // namespace

namespace ikizama::gui::benchmarks {

std::uint64_t threadAllocations()
{
    return allocations;
}

} // namespace ikizama::gui::benchmarks

void* operator new(std::size_t size)
{
    if (void* pointer = allocate(size); pointer != nullptr) {
        return pointer;
    }

    throw std::bad_alloc();
}

void* operator new[](std::size_t size)
{
    return operator new(size);
}

void* operator new(std::size_t size, const std::nothrow_t&) noexcept
{
    return allocate(size);
}

void* operator new[](std::size_t size, const std::nothrow_t&) noexcept
{
    return allocate(size);
}

void* operator new(std::size_t size, std::align_val_t alignment)
{
    if (void* pointer = allocateAligned(size, alignment); pointer != nullptr) {
        return pointer;
    }

    throw std::bad_alloc();
}

void* operator new[](std::size_t size, std::align_val_t alignment)
{
    return operator new(size, alignment);
}

void* operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    return allocateAligned(size, alignment);
}

void* operator new[](std::size_t size, std::align_val_t alignment, const std::nothrow_t&) noexcept
{
    return allocateAligned(size, alignment);
}

void operator delete(void* pointer) noexcept
{
    std::free(pointer);
}

void operator delete[](void* pointer) noexcept
{
    std::free(pointer);
}

void operator delete(void* pointer, std::size_t) noexcept
{
    std::free(pointer);
}

void operator delete[](void* pointer, std::size_t) noexcept
{
    std::free(pointer);
}

void operator delete(void* pointer, const std::nothrow_t&) noexcept
{
    std::free(pointer);
}

void operator delete[](void* pointer, const std::nothrow_t&) noexcept
{
    std::free(pointer);
}

void operator delete(void* pointer, std::align_val_t) noexcept
{
    releaseAligned(pointer);
}

void operator delete[](void* pointer, std::align_val_t) noexcept
{
    releaseAligned(pointer);
}

void operator delete(void* pointer, std::size_t, std::align_val_t) noexcept
{
    releaseAligned(pointer);
}

void operator delete[](void* pointer, std::size_t, std::align_val_t) noexcept
{
    releaseAligned(pointer);
}

void operator delete(void* pointer, std::align_val_t, const std::nothrow_t&) noexcept
{
    releaseAligned(pointer);
}

void operator delete[](void* pointer, std::align_val_t, const std::nothrow_t&) noexcept
{
    releaseAligned(pointer);
}

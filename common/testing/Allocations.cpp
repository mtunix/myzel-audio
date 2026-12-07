#include "common/testing/Allocations.h"

#include <cstdlib>
#include <new>

namespace
{
    thread_local bool counting = false;
    thread_local long allocations = 0;
    thread_local long long allocatedBytes = 0;

    void* allocate (std::size_t size, bool mayThrow)
    {
        if (counting)
        {
            ++allocations;
            allocatedBytes += (long long) size;
        }
        if (void* p = std::malloc (size > 0 ? size : 1))
            return p;
        if (mayThrow)
            throw std::bad_alloc();
        return nullptr;
    }
} // namespace

// The unaligned forms, replaced as a matched set; the aligned ones keep their defaults.
void* operator new (std::size_t size) { return allocate (size, true); }
void* operator new[] (std::size_t size) { return allocate (size, true); }
void* operator new (std::size_t size, const std::nothrow_t&) noexcept { return allocate (size, false); }
void* operator new[] (std::size_t size, const std::nothrow_t&) noexcept { return allocate (size, false); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }
void operator delete (void* p, const std::nothrow_t&) noexcept { std::free (p); }
void operator delete[] (void* p, const std::nothrow_t&) noexcept { std::free (p); }

namespace myzel::testing
{

CountAllocations::CountAllocations() noexcept
    : start (allocations), startBytes (allocatedBytes), wasCounting (counting)
{
    counting = true;
}

CountAllocations::~CountAllocations()
{
    stop();
}

void CountAllocations::stop() noexcept
{
    if (! running)
        return;
    end = allocations;
    endBytes = allocatedBytes;
    counting = wasCounting;
    running = false;
}

long CountAllocations::count() const noexcept
{
    return (running ? allocations : end) - start;
}

long long CountAllocations::bytes() const noexcept
{
    return (running ? allocatedBytes : endBytes) - startBytes;
}

} // namespace myzel::testing

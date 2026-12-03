// Counts operator new on threads that ask for it (Basalt's counter, as tests/AllocationTests.cpp):
// the stream's audio-thread calls must allocate nothing (../../src/dsp/stream/NOTES.md, The audio
// thread never waits).

#include "StreamHarness.h"

#include <cstdlib>
#include <new>

namespace
{
    thread_local bool counting = false;
    thread_local long allocations = 0;
    thread_local long long bytes = 0;

    void* allocate (std::size_t size, bool mayThrow)
    {
        if (counting)
        {
            ++allocations;
            bytes += (long long) size;
        }
        if (void* p = std::malloc (size > 0 ? size : 1))
            return p;
        if (mayThrow)
            throw std::bad_alloc();
        return nullptr;
    }
} // namespace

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

namespace agate::stream::testing
{

void setCountingAllocations (bool on) noexcept
{
    if (on)
        allocations = bytes = 0;
    counting = on;
}

long countedAllocations() noexcept { return allocations; }

long long countedBytes() noexcept { return bytes; }

} // namespace agate::stream::testing

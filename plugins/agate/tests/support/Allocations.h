#pragma once

// Counts operator new on the threads that ask for it (Basalt's counter): AgateTests and AgateMeasure
// link support/Allocations.cpp, which replaces the global operator new once for the binary.

namespace agate::testing
{

/** Counts every operator new on the calling thread while alive; nests. */
class CountAllocations
{
public:
    CountAllocations() noexcept;
    ~CountAllocations();

    CountAllocations (const CountAllocations&) = delete;
    CountAllocations& operator= (const CountAllocations&) = delete;

    /** Allocations on this thread since this object was made. */
    long count() const noexcept;

private:
    long start = 0;
    bool wasCounting = false;
};

/** Every allocation counted on this thread so far. */
long countedAllocations() noexcept;

} // namespace agate::testing

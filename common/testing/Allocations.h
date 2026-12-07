#pragma once

// Counts operator new on the threads that ask for it, for the "no allocation on the audio thread"
// tests. Allocations.cpp replaces the global operator new and delete, so a test executable links
// MyzelAllocations exactly once (common/CMakeLists.txt). JUCE-free.

namespace myzel::testing
{

/** Counts every operator new on the calling thread from construction until stop() or destruction; nests. */
class CountAllocations
{
public:
    CountAllocations() noexcept;
    ~CountAllocations();

    CountAllocations (const CountAllocations&) = delete;
    CountAllocations& operator= (const CountAllocations&) = delete;

    /** Ends the count early; count() and bytes() keep what was counted until then. */
    void stop() noexcept;

    long count() const noexcept;
    long long bytes() const noexcept;

private:
    long start = 0, end = 0;
    long long startBytes = 0, endBytes = 0;
    bool wasCounting = false, running = true;
};

} // namespace myzel::testing

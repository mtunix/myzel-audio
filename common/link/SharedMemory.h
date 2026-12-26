#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// Shared memory between plugin instances, whatever process they run in, and who owns a part of it. For Calcite's
// and Spinel's links. JUCE-free.

namespace myzel::link
{

/** One named block of the user's shared memory, zero-filled when new, mapped until the process ends. */
struct SharedMemory
{
    void* data = nullptr;
    int descriptor = -1;    // Linux, for reserve()

    /** Maps the block of that name, creating it at that size; data stays null if the system refuses. */
    static SharedMemory map (const std::string& name, std::size_t size);

    /** Reserves part of the block, so writing it cannot fault on a full /dev/shm (Linux). False if the system
        has no room. Message thread. */
    bool reserve (std::size_t offset, std::size_t size) const;

    /** Removes a block's name from the system (tests' private blocks only). */
    static void unlink (const std::string& name);

    /** The name of a user's block: "/myzel-<plugin>-<layout>-<uid>" (POSIX), "Local\Myzel<Plugin>-<layout>" (Windows). */
    static std::string nameFor (const std::string& plugin, int layoutVersion);
};

std::uint64_t currentProcessId() noexcept;

/** Whether a process of that ID runs. Message thread. */
bool processIsAlive (std::uint64_t processId);

/** A process's start time in an OS unit, 0 if unknown: with the ID it tells a process from a later
    one that was given the same ID. Message thread. */
std::uint64_t processStartTime (std::uint64_t processId);

/** Whether the process that owned a part still runs: its ID runs and, when both are known, started
    at the recorded time. Message thread. */
bool ownerIsAlive (std::uint64_t processId, std::uint64_t startTime);

/** The steady clock in ns, the same across processes on one machine. */
std::int64_t nowNs() noexcept;

} // namespace myzel::link

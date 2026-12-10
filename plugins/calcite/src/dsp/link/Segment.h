#pragma once

#include "dsp/link/Layout.h"

#include <cstdint>
#include <string>

namespace calcite::link
{

/**
    The per-user segment, mapped once per binary on first use and never unmapped (dsp/NOTES.md, The
    segment). Null if the system refused it; Tap then only silences, Switch finds no Tap. Message
    thread.
*/
Segment* segment();

/** Its OS name: "/myzel-calcite-<layout>-<uid>" (POSIX), "Local\MyzelCalcite-<layout>" (Windows). */
std::string segmentName();

/** Tests map a private segment of their own instead; call before the first segment(). */
void setSegmentNameOverride (const std::string& name);

/** Removes a segment's name from the system (tests' private segments only). */
void unlinkSegment (const std::string& name);

std::uint64_t currentProcessId() noexcept;

/** Whether a process of that ID runs. Message thread. */
bool processIsAlive (std::uint64_t processId);

/** A process's start time in an OS unit, 0 if unknown: with the ID it tells a process from a later
    one that was given the same ID. Message thread. */
std::uint64_t processStartTime (std::uint64_t processId);

/** Whether the process that owned a slot still runs: its ID runs and, when both are known, started
    at the recorded time. Message thread. */
bool ownerIsAlive (std::uint64_t processId, std::uint64_t startTime);

/** Reserves the memory of one slot, so writing it cannot fault on a full /dev/shm (Linux). False if
    the system has no room. Message thread. */
bool reserveSlot (const Slot& slot);

/** The steady clock in ns, the same across processes on one machine. */
std::int64_t nowNs() noexcept;

} // namespace calcite::link

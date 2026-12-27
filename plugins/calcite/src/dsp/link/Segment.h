#pragma once

#include "common/link/SharedMemory.h"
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

using myzel::link::currentProcessId;
using myzel::link::nowNs;
using myzel::link::ownerIsAlive;
using myzel::link::processIsAlive;
using myzel::link::processStartTime;

/** Reserves the memory of one slot, so writing it cannot fault on a full /dev/shm (Linux). False if
    the system has no room. Message thread. */
bool reserveSlot (const Slot& slot);

} // namespace calcite::link

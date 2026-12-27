#pragma once

#include "dsp/link/Layout.h"

#include <cstdint>
#include <optional>
#include <string>

namespace calcite::link
{

/**
    A Tap's slot in the segment: claimed when the Tap is built, freed when it goes (dsp/NOTES.md,
    Slots). The message-thread calls set the identity; write() is the audio thread's.
*/
class TapEndpoint
{
public:
    /** Claims a free slot, or one whose owner process is gone; without either the Tap is unlinked. */
    TapEndpoint();
    ~TapEndpoint();

    TapEndpoint (const TapEndpoint&) = delete;
    TapEndpoint& operator= (const TapEndpoint&) = delete;

    bool isLinked() const noexcept { return slot != nullptr; }

    /** Publishes the link ID; false, leaving the slot as it was, if a live Tap already holds it
        (a track duplicated with its Tap). */
    bool setLinkId (std::uint64_t linkId);
    void setName (const std::string& utf8);

    /** A new rate or a restart: data written before is stale from here on. Not while write() runs. */
    void prepare (double sampleRate);

    /** Writes one block at a timeline position (while the transport plays) or in stream order.
        One or two channels; a mono Tap fills both sides. */
    void write (const float* const* channels, int numChannels, int numSamples, std::optional<std::int64_t> timelinePosition) noexcept;

    /** A Switch read this Tap within the last second. Any thread. */
    bool isRead() const noexcept;

    /** The latency a Switch on Any track asks for (dsp/NOTES.md, A host that runs a track ahead by its latency); 0 for none.
        Call it at a steady pace, from one thread: a request lapses after some calls without a new one. */
    int pollRequestedDelay() noexcept;

    /** Whether another live slot holds this link ID. Message thread. */
    static bool isTaken (std::uint64_t linkId, const Slot* except);

private:
    Slot* slot = nullptr;
    std::uint32_t epoch = 0;
    std::int64_t streamCount = 0;
    std::uint32_t generation = 0;
    std::uint64_t lastRequest = 0;
    int pollsWithoutRequest = 0;
};

/** The link ID's 16 hex digits as a number and back (dsp/link/LinkId.h); nullopt if malformed. */
std::optional<std::uint64_t> parseLinkId (const std::string& hex);
std::string formatLinkId (std::uint64_t id);

} // namespace calcite::link

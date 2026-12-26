#pragma once

#include "dsp/link/Layout.h"

#include <cstdint>
#include <string>
#include <vector>

namespace spinel::link
{

/** The per-user segment, mapped on first use and never unmapped; null if the system refused it. */
Segment* segment();
std::string segmentName();

/** Tests map a private segment instead; call before the first segment(). */
void setSegmentNameOverride (const std::string& name);

/** A random ID that is never 0. */
std::uint64_t makeLinkId();
std::string formatLinkId (std::uint64_t id);
std::uint64_t parseLinkId (const std::string& hex);     // 0 if malformed

struct LeadInfo
{
    std::uint64_t linkId = 0;
    std::string name;
    bool sameProcess = false;
};

struct DoubleInfo
{
    std::string name;
    std::uint32_t status = 0;
};

/** Every live lead, in slot order. Not the audio thread. */
std::vector<LeadInfo> listLeads();
/** Every live double that follows a lead. Not the audio thread. */
std::vector<DoubleInfo> listDoubles (std::uint64_t leadId);

/** A lead's place in the segment, from construction to destruction. */
class LeadEndpoint
{
public:
    LeadEndpoint();
    ~LeadEndpoint();
    LeadEndpoint (const LeadEndpoint&) = delete;
    LeadEndpoint& operator= (const LeadEndpoint&) = delete;

    bool isLinked() const noexcept { return slot != nullptr; }
    /** False, changing nothing, if another live lead holds the ID (a duplicated track). */
    bool setLinkId (std::uint64_t id);
    void setName (const std::string& utf8);
    void prepare (double sampleRate);
    /** One block at a song position. Audio thread. */
    void write (const float* const* channels, int numChannels, int numSamples, std::int64_t position) noexcept;
    /** Asks every double that follows to start or stop learning. */
    void askToLearn (bool start) noexcept;

private:
    LeadSlot* slot = nullptr;
    std::uint32_t epoch = 1;
};

/** A double's place in the segment: for its lead's list, and to read its lead. */
class DoubleEndpoint
{
public:
    DoubleEndpoint();
    ~DoubleEndpoint();
    DoubleEndpoint (const DoubleEndpoint&) = delete;
    DoubleEndpoint& operator= (const DoubleEndpoint&) = delete;

    void setName (const std::string& utf8);
    void publish (std::uint64_t leadId, std::uint32_t status) noexcept;

private:
    DoubleSlot* slot = nullptr;
};

/** What a double sees of its lead. Any thread but the audio thread. */
class LeadView
{
public:
    explicit LeadView (std::uint64_t linkId);

    explicit operator bool() const noexcept { return slot != nullptr; }
    double sampleRate() const noexcept;
    std::int64_t lastWriteNs() const noexcept;
    std::uint32_t learnCount() const noexcept;
    bool learnWanted() const noexcept;
    /** Copies frames from a song position until the first one that is not there; returns how many. */
    int read (std::int64_t position, float* out, int numSamples) const noexcept;
    bool has (std::int64_t position) const noexcept;

private:
    const LeadSlot* slot = nullptr;
    std::uint32_t epoch = 0;
};

} // namespace spinel::link

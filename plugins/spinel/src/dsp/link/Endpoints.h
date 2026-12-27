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
    std::uint64_t id = 0;
    std::string name;
    std::uint32_t status = 0;
    /** Percent: what this lead last asked for while the double has yet to answer, else the double's own. */
    float tightness = 0.0f;
    int toCheck = 0;
    std::uint32_t flags = 0;        // DoubleFlags
    Parts learned, changed;
};

/** What a double tells its lead. */
struct DoubleState
{
    std::uint64_t leadId = 0;
    std::uint32_t status = 0;
    float tightness = 0.0f;
    int toCheck = 0;
    std::uint64_t answered = 0;     // the last request (DoubleSlot::asked) this state takes into account
    std::uint32_t flags = 0;
    std::uint64_t learned = 0, changed = 0;     // Parts, packed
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
    /** Every double that follows plays as recorded while this is set. Audio thread. */
    void setBypassed (bool) noexcept;
    /** Asks every double that follows to start or stop learning. */
    void askToLearn (bool start) noexcept;
    /** Asks one double that follows for a Tightness; false if it is gone. `held` while the gesture goes on. One thread at a time. */
    bool askTightness (std::uint64_t doubleId, float percent, bool held) noexcept;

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
    void publish (const DoubleState&) noexcept;

    /** A TightnessRequest not seen before, whoever it is from and for; 0 for none. */
    std::uint64_t takeRequest() noexcept;
    /** Whether a request is that lead's to this double. */
    bool isAddressed (std::uint64_t request, std::uint64_t leadId) const noexcept;

private:
    DoubleSlot* slot = nullptr;
    std::uint64_t id = makeLinkId(), seen = 0;
};

/** LeadEndpoint::setBypassed for a lead by its ID, from any other thread. */
void setLeadBypassed (std::uint64_t linkId, bool) noexcept;

/** Asks a lead to become a double, so that its place and ID come free; `word` is random. False if it is not there. */
bool askToHandOver (std::uint64_t linkId, std::uint64_t word) noexcept;
/** Takes the wish back; false if the lead has taken it, or is gone. */
bool dropHandOver (std::uint64_t linkId, std::uint64_t word) noexcept;

/** The lead's side: true once after it was asked. */
bool takeHandOver (std::uint64_t linkId) noexcept;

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
    /** The lead's place in the segment, mapped as long as the process runs; its linkId says whether it is still that lead's. */
    const LeadSlot* place() const noexcept { return slot; }
    /** Copies frames from a song position until the first one that is not there; returns how many. One written before
        `notBefore` is not there: it is an earlier pass's. */
    int read (std::int64_t position, float* out, int numSamples, std::optional<Ring::Tick> notBefore = {}) const noexcept;
    bool has (std::int64_t position, std::optional<Ring::Tick> notBefore = {}) const noexcept;

private:
    const LeadSlot* slot = nullptr;
    std::uint32_t epoch = 0;
};

} // namespace spinel::link

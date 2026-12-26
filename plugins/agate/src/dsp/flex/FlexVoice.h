#pragma once

#include "dsp/flex/Flex.h"
#include "dsp/flex/Timeline.h"
#include "dsp/stream/HalfBand.h"

#include <bungee/Bungee.h>

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

// One Flex slot on Bungee (NOTES.md, The Flex voice): the stretcher, time only, reading the unrolled
// zone; its output, with plane O made by the loader's half-band, in a ring the voice's player reads.

namespace agate::flex
{

/** The grain hop of a type at a file rate, in frames: Bungee's 2^(⌊log2 rate⌋ − 6 + adjust). */
int grainHop (engine::FlexType, double fileRate) noexcept;

class FlexVoice final : public Voice
{
public:
    /** Message or worker thread: everything a voice will need, allocated here. Null at a rate the stretcher cannot work at (acceptsFileRate). */
    static std::unique_ptr<FlexVoice> make (const Config&, int index);
    ~FlexVoice() override;

    FlexVoice (const FlexVoice&) = delete;
    FlexVoice& operator= (const FlexVoice&) = delete;

    stream::SampleView output() const noexcept override { return { &fifoData, ring.get() }; }
    Supply start (const Start&) noexcept override;
    Supply refill (std::int64_t readFrame, double ratio, double speed, double pitch, int fadeSamples, bool planeO = true) noexcept override;
    Want wanted() const noexcept override { return want; }
    void setLoop (const player::LoopSpec&) noexcept override;
    void release() noexcept override;
    bool finished (std::int64_t readFrame) const noexcept override;
    player::Pos filePosition (player::Pos readPosition) const noexcept override;
    void stop() noexcept override;
    int index() const noexcept override { return slot; }

    const Config& config() const noexcept { return cfg; }
    std::int64_t memoryBytes() const noexcept { return bytes; }

    /** The FIFO frame where the timeline reached the zone's end; Timeline::unknown until then. */
    std::int64_t endFrame() const noexcept { return endIndex; }

    /** The FIFO's frames, both planes valid: [ringLo, written). */
    std::int64_t written() const noexcept { return oddEnd; }

    /** The FIFO's frames the player may read, plane E valid: [ringLo, covered); plane O as far as written(). */
    std::int64_t covered() const noexcept { return evenEnd - stream::halfBand::margin; }

    /** Grains computed since start(): the tests' and the measurements' count. */
    std::int64_t grains() const noexcept { return grainCount; }

    /** The stagger: how far ahead of the minimum this slot keeps its FIFO, in frames. */
    int lead() const noexcept { return leadFrames; }

private:
    FlexVoice (const Config&, int index);

    using Stretcher = Bungee::Stretcher<Bungee::Basic>;

    struct Mapped
    {
        std::int64_t index = 0;                 // the FIFO frame of the grain's first output frame
        std::int64_t fileFrame = 0;             // the file frame at the grain's centre
    };

    static constexpr int historySize = 16;
    static constexpr int maxGrainsPerRefill = 64;

    Config cfg;
    int slot = 0;
    int hop = 256, half = 1024, maxInput = 0, leadFrames = 0;
    std::unique_ptr<Stretcher> stretcher;

    std::vector<float> scratch;                 // channels × maxInput
    std::array<std::vector<float>, 2> even, odd;
    std::array<std::vector<float>, 2> stageE, stageO;
    int stageFrames = 0;
    stream::SampleData fifoData;
    std::unique_ptr<stream::StreamRing> ring;
    std::int64_t ringFrames = 0;
    std::int64_t bytes = 0;

    stream::SampleView source;
    Timeline timeline;
    Bungee::Request request {};
    double nextSpeed = 1.0, nextPitch = 1.0;
    bool started = false;
    std::int64_t evenEnd = 0, oddEnd = 0;       // plane E written to evenEnd; both planes valid to oddEnd
    std::int64_t ringStart = 0;
    std::int64_t endIndex = Timeline::unknown;
    std::int64_t grainCount = 0;
    std::array<Mapped, historySize> history {};
    int historyCount = 0;
    Want want;

    Supply grain() noexcept;
    void push (const float* data, std::intptr_t stride, int frames, double p0, double p1) noexcept;
    void writeEven (std::int64_t frame, int channel, float value) noexcept;
    void makeOdd() noexcept;
    std::int64_t needFor (std::int64_t readFrame, double ratio, int fadeSamples) const noexcept;
};

} // namespace agate::flex

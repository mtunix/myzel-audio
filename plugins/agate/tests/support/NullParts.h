#pragma once

#include "dsp/engine/Engine.h"

#include <algorithm>
#include <cmath>
#include <memory>

// Minimal test doubles of the interfaces the engine reaches through EngineParts: they implement the
// contracts and nothing more, so engine tests can run without the player, voice and stream areas,
// and the interface tests prove each interface can be implemented. Silence everywhere; a NullPlayer
// walks its region at the ratio and finishes at its end; a NullVoice ends when released or faded.

namespace agate::testing
{

class NullPlayer final : public player::SamplePlayer
{
public:
    void start (const player::StartParams& p) noexcept override
    {
        region = p.region;
        ratio = p.ratio;
        numChannels = p.view.sample() != nullptr ? p.view.sample()->channels : 1;
        frame = (double) (region.reverse ? region.end - 1 - p.offset : region.start + p.offset);
        done = false;
    }

    void beginTick (double r) noexcept override { ratio = r; }
    void setLoop (const player::LoopSpec& l) noexcept override { region.loop = l; }
    void release() noexcept override {}

    void render (float* const* out, int numSamples) noexcept override
    {
        for (int c = 0; c < numChannels; ++c)
            std::fill (out[c], out[c] + numSamples, 0.0f);

        frame += (region.reverse ? -ratio : ratio) * numSamples;
        done = region.reverse ? frame < (double) region.start : frame >= (double) region.end;
    }

    bool finished() const noexcept override { return done; }
    int channels() const noexcept override { return numChannels; }
    player::Pos position() const noexcept override { return player::toPos (frame); }
    std::int64_t framesAhead() const noexcept override { return std::int64_t (1) << 40; }
    bool starved() const noexcept override { return false; }

private:
    player::PlayRegion region;
    double ratio = 1.0, frame = 0.0;
    int numChannels = 1;
    bool done = false;
};

class NullPlayerFactory final : public player::PlayerFactory
{
public:
    void prepare (double) override {}
    std::unique_ptr<player::SamplePlayer> create() override { return std::make_unique<NullPlayer>(); }
    double switchRatio() const noexcept override { return 1.0; }
};

class NullVoice final : public voice::VoiceProcessor
{
public:
    void prepare (double, int) override {}
    void start (const voice::VoiceStart&) noexcept override { over = false; }

    void tick (const voice::VoiceControl&, const engine::ModSources&, const voice::CompiledMatrix&,
               engine::TargetSums& sums) noexcept override
    {
        sums.clear();
    }

    void setGains (float, float) noexcept override {}

    void render (const float* const*, float* left, float* right, int numSamples, bool replace) noexcept override
    {
        if (replace)
        {
            std::fill (left, left + numSamples, 0.0f);
            std::fill (right, right + numSamples, 0.0f);
        }
    }

    void release() noexcept override { over = true; }
    void fadeOut (int) noexcept override { over = true; }
    bool ended() const noexcept override { return over; }
    float amplitudeEnvelope() const noexcept override { return over ? 0.0f : 1.0f; }

private:
    bool over = false;
};

class NullInstrumentModulation final : public voice::InstrumentModulation
{
public:
    void prepare (double) override {}
    void reset() noexcept override {}

    void tick (std::int64_t, const engine::VoiceSettings&, const voice::CompiledMatrix&, const voice::TempoAnchor&,
               bool, engine::InstrumentSources& sources) noexcept override
    {
        sources.monoLfo.fill (0.0f);
    }
};

class NullVoiceFactory final : public voice::VoiceFactory
{
public:
    void prepare (double, int) override {}
    std::unique_ptr<voice::VoiceProcessor> createVoice() override { return std::make_unique<NullVoice>(); }
    std::unique_ptr<voice::InstrumentModulation> createInstrumentModulation() override { return std::make_unique<NullInstrumentModulation>(); }

    /** No slot has any effect; the matrix is an opaque token the doubles never read. */
    std::shared_ptr<const voice::CompiledMatrix> compileMatrix (const engine::Instrument&, std::span<const juce::String>) const override
    {
        return std::shared_ptr<const voice::CompiledMatrix> (std::shared_ptr<const void>(),
                                                             reinterpret_cast<const voice::CompiledMatrix*> (&token));
    }

    void evaluateNoteOn (const voice::CompiledMatrix&, const engine::ModSources&, const engine::VoiceSettings&, int,
                         engine::TargetSums& sums) const noexcept override
    {
        sums.clear();
    }

private:
    static inline const int token = 0;
};

/** Nothing streams: no rings, never data to wait for. */
class NullStreamPort final : public stream::StreamPort
{
public:
    std::shared_ptr<stream::RingPool> makeRingPool (int, double) override { return {}; }
    std::int64_t memoryBytes (const stream::RingPool&) const override { return 0; }
    bool allRingsFree (const stream::RingPool&) const override { return true; }
    stream::StreamRing* startStream (stream::RingPool&, const stream::SampleData&, std::int64_t, int) noexcept override { return nullptr; }
    void restartStream (stream::StreamRing&, std::int64_t, int) noexcept override {}
    void stopStream (stream::StreamRing&) noexcept override {}
    bool waitForData (const stream::SampleView&, std::int64_t, int, std::int64_t) noexcept override { return false; }
};

inline engine::EngineParts makeNullParts()
{
    engine::EngineParts parts;
    parts.players = std::make_unique<NullPlayerFactory>();
    parts.voices = std::make_unique<NullVoiceFactory>();
    parts.stream = std::make_unique<NullStreamPort>();
    return parts;
}

} // namespace agate::testing

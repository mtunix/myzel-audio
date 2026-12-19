#pragma once

#include "dsp/engine/voice/Drive.h"
#include "dsp/engine/voice/Envelope.h"
#include "dsp/engine/voice/Lfo.h"
#include "dsp/engine/voice/Matrix.h"
#include "dsp/engine/voice/Smoothing.h"
#include "dsp/engine/voice/Voice.h"
#include "dsp/engine/voice/VoiceFilter.h"

#include <array>
#include <cstdint>

// The voice area's implementations of Voice.h's interfaces (../NOTES.md, The voice; NOTES.md here
// for what the implementation adds).

namespace agate::voice
{

/** render() works in pieces of at most this many samples; the engine's segments are at most 16. */
inline constexpr int chunkSize = 64;

/** The fixed times of ../NOTES.md, Envelopes and Click-free events, in seconds. */
inline constexpr double env1Floor = 0.002;
inline constexpr double env1SmootherTime = 0.0005;
inline constexpr double gainSmootherTime = 0.001;
inline constexpr double filterChangeTime = 0.005;
inline constexpr double driveChangeTime = 0.002;

/** The input the voice keeps while the drive is off, to start the stage warm when it switches on. */
inline constexpr int driveWarmupSamples = 128;

/** ENV 1's smoothed level under which an ended envelope ends the voice (−120 dB). */
inline constexpr double env1EndLevel = 1.0e-6;

/** Everything applyControl() reads that changes from tick to tick: the control and the sums of the voice's own targets. */
struct ControlInputs
{
    static constexpr int numValues = 24 + 6 + 4 + 18;

    std::array<float, numValues> values;
    double tempo;

    void set (const VoiceControl&, const engine::TargetSums&) noexcept;
    bool operator== (const ControlInputs&) const noexcept;

    /** The same as set() then ==, without the copy: bitwise, so a −0 for a +0 counts as a change. */
    bool matches (const VoiceControl&, const engine::TargetSums&) const noexcept;
};

class SamplerVoice final : public VoiceProcessor
{
public:
    void prepare (double sampleRate, int maxBlockSize) override;
    void start (const VoiceStart&) noexcept override;
    void tick (const VoiceControl&, const engine::ModSources&, const CompiledMatrix&, engine::TargetSums&) noexcept override;
    void setGains (float left, float right) noexcept override;
    void render (const float* const* input, float* left, float* right, int numSamples, bool replace) noexcept override;
    void release() noexcept override;
    void fadeOut (int numSamples) noexcept override;
    bool ended() const noexcept override { return over; }
    float amplitudeEnvelope() const noexcept override { return env1AtTick; }
    void remap (const engine::VoiceSettings&, int groupIndex) noexcept override;

    /** For tests and the measurements: the state behind the interface. */
    const Envelope& envelope (int i) const noexcept { return envelopes[(size_t) i]; }
    double lfoOutput (int i) const noexcept { return lfoValues[(size_t) i]; }
    const FilterBank& filters() const noexcept { return bank; }
    bool driving() const noexcept { return driveOn || driveFade.running(); }
    double driveAmount() const noexcept { return driveTarget; }
    double blendValue() const noexcept { return blendSmoother.get(); }

private:
    void applyControl (const VoiceControl&, const engine::TargetSums&, bool immediately) noexcept;
    void renderChunk (const float* const* input, float* left, float* right, int n, bool replace) noexcept;
    void shape (const float* const* input, int n) noexcept;
    void writeOutput (const float* const* source, float* left, float* right, int n, bool replace) noexcept;
    void remember (const float* const* input, int n) noexcept;
    void warmDrive (double d) noexcept;
    bool gainsStationary() const noexcept;
    double killGain() noexcept;
    Envelope::Times envelopeTimes (int envelope, const EnvelopeControl&, const engine::TargetSums&) const noexcept;
    Envelope::Curves envelopeCurves (int envelope) const noexcept;

    double rate = 48000.0;
    const engine::VoiceSettings* settings = nullptr;
    int groupIndex = 0, channels = 1;
    float ampVelocityGain = 1.0f;
    std::array<double, 2> modEnvelopeScale { 1.0, 1.0 };        // ENV 2, 3: 1 − s·(1 − v)
    double cutoffLow = 0.0, cutoffHigh = 0.0;                   // semitones

    std::array<Envelope, engine::numEnvelopes> envelopes;
    TwoPole env1Smoother;                                       // two poles: one leaves a corner at the release's start (NOTES.md)
    float env1AtTick = 0.0f;

    std::array<Lfo, engine::numLfos> lfos;
    std::array<double, engine::numLfos> lfoIncrement {}, lfoDepth {}, lfoValues {};
    std::int64_t age = 0;                                       // samples since the note-on, at the last tick
    int pendingLfo = 0, pendingEnvelopes = 0;                   // samples rendered since they were last advanced

    FilterBank bank, outgoing;
    Fade bankFade;

    Drive drive;
    bool driveOn = false, driveFadingIn = true;
    Fade driveFade;
    TwoPole driveSmoother, blendSmoother;          // d and b glide like gains: a step in either is a step in level
    double driveTarget = 0.0;
    std::array<std::array<float, driveWarmupSamples>, maxChannels> history {};
    int historyPosition = 0, historyFill = 0;

    TwoPole gainLeft, gainRight;
    Fade startRamp, kill;
    double killFrom = 1.0, killLevel = 1.0;
    bool killing = false, over = true, firstTick = true;

    std::array<double, engine::numFilters> cutoffSt {}, resonance {};        // the last tick's, clamped

    // What the last tick's control was computed from: a tick whose inputs match skips the work, which
    // would leave every state as it is (NOTES.md, Cost). Stale after start() and remap().
    bool controlStale = true;
    ControlInputs controlInputs {};
    std::array<std::array<float, 12>, engine::numEnvelopes> envelopeInputs {};      // the control's six values, then the matrix's
    std::array<float, engine::numLfos> lfoRateInputs {};
    double lfoTempo = 0.0;
    std::array<std::array<float, chunkSize>, maxChannels> shaped {};
};

/** The instrument's mono LFOs (../NOTES.md, LFOs: Mono). */
class MonoLfos final : public InstrumentModulation
{
public:
    void prepare (double sampleRate) override { rate = sampleRate; }
    void reset() noexcept override { seeded = false; }

    void tick (std::int64_t t, const engine::VoiceSettings&, const CompiledMatrix&, const TempoAnchor&, bool firstNote,
               engine::InstrumentSources& sources) noexcept override;

private:
    double rate = 48000.0;
    bool seeded = false;
    std::int64_t lastTick = 0, fadeStart = 0;
    std::array<Lfo, engine::numLfos> lfos;
    std::array<double, engine::numLfos> increment {};
};

class VoiceDspFactory final : public VoiceFactory
{
public:
    void prepare (double sampleRate, int maxBlockSize) override;
    std::unique_ptr<VoiceProcessor> createVoice() override;
    std::unique_ptr<InstrumentModulation> createInstrumentModulation() override;
    std::shared_ptr<const CompiledMatrix> compileMatrix (const engine::Instrument&, std::span<const juce::String> groupIds) const override;
    void evaluateNoteOn (const CompiledMatrix&, const engine::ModSources&, const engine::VoiceSettings&, int groupIndex,
                         engine::TargetSums&) const noexcept override;

private:
    double rate = 0.0;
    int blockSize = 0;
};

/** A seed for each of a voice's LFOs, derived from the voice's draw (never 0). */
std::uint32_t lfoSeed (std::uint32_t voiceSeed, int lfo) noexcept;

} // namespace agate::voice

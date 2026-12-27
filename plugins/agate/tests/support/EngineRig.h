#pragma once

// The real engine without the processor, for AgateMeasure and the gate tests: the player, the voice
// DSP and a stream port (the areas makeEngineParts joins, src/dsp/engine/INTERFACES.md) on a loader
// and a store of the rig's own, samples from disk or from memory through the fault-injecting
// reader, events at absolute sample times, all nine stereo buses rendered.

#include "dsp/engine/Engine.h"
#include "dsp/engine/InstrumentModel.h"
#include "dsp/stream/FaultReader.h"
#include "dsp/stream/Store.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace agate::measure
{

inline constexpr int numChannels = 2 * engine::numOutputBuses;

/** Audio files held in memory and opened through the fault-injecting reader (src/dsp/stream/NOTES.md). */
class MemoryFiles
{
public:
    MemoryFiles();

    /** Encodes `audio` as WAV (32-bit float when bits is 32) under a path of its own; the path a SampleRef names. */
    juce::File add (const juce::String& name, const juce::AudioBuffer<float>& audio, double rate, int bits = 32);

    /** The faults of a file added before. */
    std::shared_ptr<stream::FaultFile> faults (const juce::File&) const;

    std::shared_ptr<stream::ReaderSource> source() const { return readers; }

private:
    std::shared_ptr<stream::FaultReaderSource> readers;
    std::map<juce::String, std::shared_ptr<stream::FaultFile>> files;
};

struct RigSetup
{
    double hostRate = 48000.0;
    int maxBlock = 512;
    bool threaded = false;                  // false: the loader runs between blocks on the calling thread (the instant reader)
    int workers = 2;
    stream::StreamSettings streaming;       // whole files in RAM by default
    std::shared_ptr<stream::ReaderSource> readers;  // null: files on disk
    std::function<std::unique_ptr<flex::Factory>()> flexFactory;    // null: flex::makeFactory
    std::function<std::unique_ptr<player::PlayerFactory>()> playerFactory;  // null: player::makePlayerFactory
};

/** How a render cuts its blocks. */
struct Blocks
{
    int size = 512;                         // the block size, or the largest of the random ones
    std::uint32_t randomSeed = 0;           // non-zero: sizes 1 … size drawn from this seed
    bool paced = false;                     // real time: a block never starts before the clock reaches it
    bool keepAudio = true;                  // false: each block overwrites the last (long runs that only count)
};

struct Rendered
{
    std::array<std::vector<float>, numChannels> channels;   // Main L, Main R, Out 2 L, …
    std::int64_t frames = 0;
    long allocations = 0;                   // operator new inside Engine::process
    double worstLateMs = 0.0;               // paced: how far a block finished behind the clock
    double audioCpuSeconds = 0.0;           // CPU time of the thread inside Engine::process
    long long cycles = 0;                   // user-space cycles inside Engine::process (nanoseconds where perf_event_open is refused)
    bool cyclesAreCycles = false;
    std::int64_t startTime = 0;             // the engine's clock at the render's first sample
    std::vector<engine::VoiceEvent> voiceEvents;    // during the render, their times relative to its start

    const std::vector<float>& main (int channel) const { return channels[(size_t) channel]; }
};

/** The note and controller events of the gates, at absolute sample times from the render's start. */
namespace events
{
    engine::Event on (std::int64_t time, int key, float velocity = 1.0f, int channel = 0, std::int32_t noteId = -1);
    engine::Event off (std::int64_t time, int key, int channel = 0, std::int32_t noteId = -1, float velocity = 0.5f);
    engine::Event cc (std::int64_t time, int number, int value, int channel = 0);
    engine::Event bend (std::int64_t time, float value, int channel = 0);
    engine::Event choke (std::int64_t time, int key = -1, int channel = -1, std::int32_t noteId = -1);
} // namespace events

/** The engine's voice events, into storage reserved up front: the audio thread never allocates. */
class EventLog final : public engine::EngineObserver
{
public:
    EventLog() { events.reserve (1 << 16); }

    void voiceEvent (const engine::VoiceEvent& e) noexcept override
    {
        if (events.size() < events.capacity())
            events.push_back (e);
    }

    std::vector<engine::VoiceEvent> events;
};

class EngineRig
{
public:
    explicit EngineRig (RigSetup);
    ~EngineRig();

    EngineRig (const EngineRig&) = delete;
    EngineRig& operator= (const EngineRig&) = delete;

    /**
        Assigns fresh handles, reads each sample's header, plans what stays resident, loads every
        sample through the store and publishes the snapshot; the engine takes it at its next block.
        False, with the reason, when a sample failed to load.
    */
    bool load (engine::Instrument, std::string* error = nullptr);

    /** An edit: the instrument with its handles kept, its samples requested again (the same versions when they cover it), published. */
    bool edit (engine::Instrument, std::string* error = nullptr);

    /** Renders `frames` samples from the engine's present time; event times count from the render's start. beforeBlock runs before each block. */
    Rendered render (std::vector<engine::Event>, std::int64_t frames, const Blocks& = {}, const std::function<void (std::int64_t)>& beforeBlock = {});

    engine::Engine& engine() noexcept { return *eng; }
    stream::Loader& loader() noexcept { return *pool; }
    stream::Store& store() noexcept { return *samples; }
    const engine::EngineTelemetry& telemetry() const noexcept { return eng->telemetry(); }
    const engine::Instrument& instrument() const noexcept { return current; }
    const RigSetup& setup() const noexcept { return config; }

    /** What every block hands the engine: the host parameters (identity values by default) and the transport. */
    engine::BlockContext context;

    /** Buses handed to the engine; a bus switched off is a null pair (a voice routed there plays through Main). */
    std::array<bool, engine::numOutputBuses> busOn;

private:
    bool publish (std::string* error);

    RigSetup config;
    std::shared_ptr<stream::Loader> pool;
    std::shared_ptr<stream::Store> samples;
    std::unique_ptr<engine::Engine> eng;
    EventLog log;
    engine::Instrument current;
    std::vector<engine::ResolvedSample> resolved;
};

//==============================================================================
/** A buffer of `channels` copies of a sine of amplitude a at f Hz, starting at `phase`. */
juce::AudioBuffer<float> sineBuffer (double f, double rate, std::int64_t frames, int channels = 1, double a = 0.5, double phase = 0.0);

/** One zone over the whole sample at its root, every key and velocity. */
engine::Zone wholeZone (const juce::String& id, const juce::String& sampleId, int rootKey);

/** A sample reference to a file (on disk or in MemoryFiles). */
engine::SampleRef sampleOf (const juce::String& id, const juce::File& file);

/** An instrument with one empty group and no matrix slots, ENV 1 at full sustain (the identity's voice). */
engine::Instrument bareInstrument();

/** The pitch, in semitones, that plays a file at fileRate with ratio r under hostRate. */
double semitonesFor (double r, double fileRate, double hostRate);

} // namespace agate::measure

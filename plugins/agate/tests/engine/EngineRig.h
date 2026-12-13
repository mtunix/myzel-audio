#pragma once

#include "dsp/engine/Engine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

// Engine control under test (src/dsp/engine/NOTES.md, M1 test plan): the engine driven through
// EngineParts by recording doubles. A ProbePlayer writes 1.0 while it plays and records its ratio
// and ticks; a ProbeVoice multiplies by its gains, reports its velocity gain as ENV 1, releases
// over a fixed time and fades linearly. Nothing on the audio path of the doubles allocates, so the
// allocation test can count the engine alone.

namespace agate::testing
{

using namespace agate::engine;

//==============================================================================
class ProbePlayer final : public player::SamplePlayer
{
public:
    void start (const player::StartParams& p) noexcept override
    {
        params = p;
        region = p.region;
        ratio = p.ratio;
        numChannels = p.view.sample() != nullptr ? p.view.sample()->channels : 1;
        frame = (double) (region.reverse ? region.end - 1 - p.offset : region.start + p.offset);
        done = released = false;
        ticks = loopSets = 0;
        rendered = 0;
        firstTickAt = -1;
    }

    void beginTick (double r) noexcept override
    {
        ratio = r;
        ++ticks;
        if (firstTickAt < 0)
            firstTickAt = rendered;
    }

    void setLoop (const player::LoopSpec& l) noexcept override
    {
        region.loop = l;
        ++loopSets;
    }

    void release() noexcept override { released = true; }

    void render (float* const* out, int numSamples) noexcept override
    {
        // Per sample, as a real player: where a segment ends never moves the end.
        for (int n = 0; n < numSamples; ++n)
        {
            for (int c = 0; c < numChannels; ++c)
                out[c][n] = done ? 0.0f : 1.0f;

            frame += region.reverse ? -ratio : ratio;
            if (region.loop.mode == player::LoopMode::off)
                done = done || (region.reverse ? frame < (double) region.start : frame >= (double) region.end);
        }

        rendered += numSamples;
    }

    bool finished() const noexcept override { return done; }
    int channels() const noexcept override { return numChannels; }
    player::Pos position() const noexcept override { return player::toPos (frame); }
    std::int64_t framesAhead() const noexcept override { return ahead; }
    bool starved() const noexcept override { return starve; }

    std::int64_t ahead = std::int64_t (1) << 40;
    bool starve = false;
    player::StartParams params;
    player::PlayRegion region;
    double ratio = 1.0, frame = 0.0;
    int numChannels = 1;
    bool done = false, released = false;
    int ticks = 0, loopSets = 0;
    std::int64_t rendered = 0, firstTickAt = -1;
};

class ProbePlayerFactory final : public player::PlayerFactory
{
public:
    void prepare (double) override {}

    std::unique_ptr<player::SamplePlayer> create() override
    {
        auto p = std::make_unique<ProbePlayer>();
        made.push_back (p.get());
        return p;
    }

    double switchRatio() const noexcept override { return 1.0; }

    std::vector<ProbePlayer*> made;
};

//==============================================================================
/** What the tests make every voice's matrix report (TargetSums per target), and the note-on targets. */
struct ProbeModulation
{
    TargetSums tick, noteOn;
};

class ProbeVoice final : public voice::VoiceProcessor
{
public:
    explicit ProbeVoice (const ProbeModulation& m, const int& releaseSamplesRef)
        : modulation (m), releaseSamples (releaseSamplesRef) {}

    void prepare (double, int) override {}

    void start (const voice::VoiceStart& s) noexcept override
    {
        started = s;
        handOver = s.handOver;
        over = released = false;
        fadeLeft = fadeTotal = releaseLeft = 0;
        rendered = 0;
        remaps = 0;
    }

    void tick (const voice::VoiceControl& c, const ModSources& sources, const voice::CompiledMatrix&, TargetSums& sums) noexcept override
    {
        control = c;
        if (sources.note != nullptr)
            note = *sources.note;
        if (sources.instrument != nullptr)
            instrument = *sources.instrument;
        sums = modulation.tick;
        ++ticks;
    }

    void setGains (float l, float r) noexcept override
    {
        left = l;
        right = r;
    }

    void render (const float* const* input, float* l, float* r, int numSamples, bool replace) noexcept override
    {
        // Counted per sample, so where a segment ends never moves a fade or the release's end.
        for (int n = 0; n < numSamples; ++n)
        {
            auto x = input[0][n];
            if (fadeTotal > 0)
            {
                x *= (float) fadeLeft / (float) fadeTotal;
                fadeLeft = std::max (0, fadeLeft - 1);
            }

            if (released)
            {
                if (releaseLeft <= 0)
                    x = 0.0f;
                else
                    --releaseLeft;
            }

            if (over)
                x = 0.0f;

            l[n] = replace ? x * left : l[n] + x * left;
            r[n] = replace ? x * right : r[n] + x * right;
        }

        rendered += numSamples;
        over = over || (fadeTotal > 0 && fadeLeft == 0) || (released && releaseLeft <= 0);
    }

    void release() noexcept override
    {
        released = true;
        releaseLeft = releaseSamples;
    }

    void fadeOut (int numSamples) noexcept override
    {
        fadeTotal = fadeLeft = std::max (1, numSamples);
    }

    bool ended() const noexcept override { return over; }

    /** ENV 1 at full level times the velocity gain; half once released, so a released voice is quieter. */
    float amplitudeEnvelope() const noexcept override { return started.ampVelocityGain * (released ? 0.5f : 1.0f); }

    void remap (const VoiceSettings&, int) noexcept override { ++remaps; }

    const ProbeModulation& modulation;
    const int& releaseSamples;

    voice::VoiceStart started;
    const voice::VoiceProcessor* handOver = nullptr;
    voice::VoiceControl control;
    NoteSources note;
    InstrumentSources instrument;
    float left = 0.0f, right = 0.0f;
    bool over = false, released = false;
    int fadeLeft = 0, fadeTotal = 0, releaseLeft = 0, ticks = 0, remaps = 0;
    std::int64_t rendered = 0;
};

class ProbeInstrumentModulation final : public voice::InstrumentModulation
{
public:
    void prepare (double) override {}
    void reset() noexcept override { firstNotes = 0; }

    void tick (std::int64_t t, const VoiceSettings&, const voice::CompiledMatrix&, const voice::TempoAnchor& a, bool firstNote,
               InstrumentSources& sources) noexcept override
    {
        sources.monoLfo.fill (0.0f);
        anchor = a;
        lastTick = t;
        firstNotes += firstNote ? 1 : 0;
        ++ticks;
    }

    voice::TempoAnchor anchor;
    std::int64_t lastTick = -1;
    int firstNotes = 0, ticks = 0;
};

class ProbeVoiceFactory final : public voice::VoiceFactory
{
public:
    void prepare (double, int) override {}

    std::unique_ptr<voice::VoiceProcessor> createVoice() override
    {
        auto v = std::make_unique<ProbeVoice> (modulation, releaseSamples);
        made.push_back (v.get());
        return v;
    }

    std::unique_ptr<voice::InstrumentModulation> createInstrumentModulation() override
    {
        auto m = std::make_unique<ProbeInstrumentModulation>();
        instrumentModulation = m.get();
        return m;
    }

    std::shared_ptr<const voice::CompiledMatrix> compileMatrix (const Instrument&, std::span<const juce::String> groupIds) const override
    {
        ++compiles;
        lastGroupCount = (int) groupIds.size();
        return std::shared_ptr<const voice::CompiledMatrix> (std::shared_ptr<const void>(), reinterpret_cast<const voice::CompiledMatrix*> (&token));
    }

    void evaluateNoteOn (const voice::CompiledMatrix&, const ModSources&, const VoiceSettings&, int, TargetSums& sums) const noexcept override
    {
        sums = modulation.noteOn;
        ++noteOnEvaluations;
    }

    ProbeModulation modulation;
    int releaseSamples = 4800;
    std::vector<ProbeVoice*> made;
    ProbeInstrumentModulation* instrumentModulation = nullptr;
    mutable int compiles = 0, lastGroupCount = 0, noteOnEvaluations = 0;

private:
    static inline const int token = 0;
};

/** No rings; counts the offline waits and answers them as told. */
class ProbeStreamPort final : public stream::StreamPort
{
public:
    std::shared_ptr<stream::RingPool> makeRingPool (int, double) override { return {}; }
    std::int64_t memoryBytes (const stream::RingPool&) const override { return 0; }
    bool allRingsFree (const stream::RingPool&) const override { return true; }
    stream::StreamRing* startStream (stream::RingPool&, const stream::SampleData&, std::int64_t, int) noexcept override { return nullptr; }
    void restartStream (stream::StreamRing&, std::int64_t, int) noexcept override {}
    void stopStream (stream::StreamRing&) noexcept override {}

    bool waitForData (const stream::SampleView&, std::int64_t, int, std::int64_t) noexcept override
    {
        ++waits;
        return dataArrives;
    }

    int waits = 0;
    bool dataArrives = true;
};

//==============================================================================
class EventLog final : public EngineObserver
{
public:
    EventLog() { events.reserve (1 << 16); }

    void voiceEvent (const VoiceEvent& e) noexcept override
    {
        if (events.size() < events.capacity())
            events.push_back (e);
    }

    std::vector<VoiceEvent> of (VoiceEvent::Kind kind) const
    {
        std::vector<VoiceEvent> out;
        for (const auto& e : events)
            if (e.kind == kind)
                out.push_back (e);
        return out;
    }

    int count (VoiceEvent::Kind kind, VoiceEvent::Reason reason) const
    {
        return (int) std::count_if (events.begin(), events.end(), [&] (const VoiceEvent& e) { return e.kind == kind && e.reason == reason; });
    }

    int starts() const { return (int) of (VoiceEvent::Kind::start).size(); }

    /** Zone handles of the voices started, in order. */
    std::vector<Handle> startedZones() const
    {
        std::vector<Handle> out;
        for (const auto& e : of (VoiceEvent::Kind::start))
            out.push_back (e.zone);
        return out;
    }

    void clear() { events.clear(); }

    std::vector<VoiceEvent> events;
};

inline bool sameEvent (const VoiceEvent& a, const VoiceEvent& b)
{
    return a.kind == b.kind && a.reason == b.reason && a.slot == b.slot && a.time == b.time && a.zone == b.zone && a.group == b.group
        && a.key == b.key && a.channel == b.channel && a.noteId == b.noteId && a.fadeSamples == b.fadeSamples
        && juce::exactlyEqual (a.velocity, b.velocity);
}

//==============================================================================
/** A resolved sample the doubles can play: resident, whole, ready, no frames stored. */
inline ResolvedSample makeSample (const juce::String& id, std::int64_t frames = 480000, double rate = 48000.0, int channels = 1,
                                  std::uint64_t fileId = 0)
{
    static std::uint64_t nextFileId = 1;
    auto data = std::make_shared<stream::SampleData>();
    data->fileRate = rate;
    data->channels = channels;
    data->frames = frames;
    data->wholeFile = true;
    data->fileId = fileId != 0 ? fileId : nextFileId++;
    data->ready.store (true);
    return { id, data };
}

inline Zone makeZone (int keyLo, int keyHi, int velLo = 1, int velHi = 127, int root = 60, const juce::String& sampleId = "s1")
{
    Zone z;
    z.id = "z" + juce::String::toHexString ((int) newHandle()).paddedLeft ('0', 8);
    z.sampleId = sampleId;
    z.rootKey = root;
    z.keyLo = keyLo;
    z.keyHi = keyHi;
    z.velLo = velLo;
    z.velHi = velHi;
    z.handle = newHandle();
    return z;
}

inline Group makeGroup (std::vector<Zone> zones = {})
{
    Group g;
    g.id = "g" + juce::String::toHexString ((int) newHandle()).paddedLeft ('0', 8);
    g.handle = newHandle();
    g.zones = std::move (zones);
    return g;
}

/** One group, one zone over every key, one sample. */
inline Instrument simpleInstrument()
{
    Instrument i;
    i.groups.push_back (makeGroup ({ makeZone (0, 127) }));
    return i;
}

//==============================================================================
inline Event on (std::int32_t t, int key, float velocity = 1.0f, int channel = 0, std::int32_t noteId = -1)
{
    Event e;
    e.time = t;
    e.type = EventType::noteOn;
    e.key = (std::int16_t) key;
    e.channel = (std::int8_t) channel;
    e.noteId = noteId;
    e.value = velocity;
    return e;
}

inline Event off (std::int32_t t, int key, float velocity = 0.0f, int channel = 0, std::int32_t noteId = -1)
{
    auto e = on (t, key, velocity, channel, noteId);
    e.type = EventType::noteOff;
    return e;
}

inline Event cc (std::int32_t t, int number, int value, int channel = 0)
{
    Event e;
    e.time = t;
    e.type = EventType::controlChange;
    e.channel = (std::int8_t) channel;
    e.number = (std::int16_t) number;
    e.value = (float) value;
    return e;
}

inline Event bend (std::int32_t t, float value, int channel = 0)
{
    Event e;
    e.time = t;
    e.type = EventType::pitchBend;
    e.channel = (std::int8_t) channel;
    e.value = value;
    return e;
}

inline Event pressure (std::int32_t t, float value, int channel = 0)
{
    Event e;
    e.time = t;
    e.type = EventType::channelPressure;
    e.channel = (std::int8_t) channel;
    e.value = value;
    return e;
}

inline Event polyPressure (std::int32_t t, int key, float value, int channel = 0)
{
    auto e = pressure (t, value, channel);
    e.type = EventType::polyPressure;
    e.key = (std::int16_t) key;
    return e;
}

inline Event expression (std::int32_t t, Expression which, float value, int key = -1, int channel = -1, std::int32_t noteId = -1)
{
    Event e;
    e.time = t;
    e.type = EventType::noteExpression;
    e.key = (std::int16_t) key;
    e.channel = (std::int8_t) channel;
    e.noteId = noteId;
    e.number = (std::int16_t) which;
    e.value = value;
    return e;
}

inline Event choke (std::int32_t t, int key, int channel = -1, std::int32_t noteId = -1)
{
    auto e = on (t, key, 0.0f, channel, noteId);
    e.type = EventType::noteChoke;
    return e;
}

//==============================================================================
/** An engine on the doubles, prepared, with nine output buses and a recorder for Main (and any bus asked for). */
struct Rig
{
    explicit Rig (double sampleRate = 48000.0, int maxBlock = 512)
        : rate (sampleRate), maxBlockSize (maxBlock), engine (makeParts())
    {
        engine.setObserver (&log);
        engine.prepare (rate, maxBlockSize);

        for (auto& bus : buffers)
            for (auto& c : bus)
                c.assign ((size_t) maxBlockSize, 0.0f);

        enabledBuses.fill (true);
    }

    EngineParts makeParts()
    {
        auto p = std::make_unique<ProbePlayerFactory>();
        auto v = std::make_unique<ProbeVoiceFactory>();
        auto st = std::make_unique<ProbeStreamPort>();
        players = p.get();
        voices = v.get();
        stream = st.get();
        EngineParts parts;
        parts.players = std::move (p);
        parts.voices = std::move (v);
        parts.stream = std::move (st);
        return parts;
    }

    /** Publishes the instrument; it takes effect at the next block. */
    void load (const Instrument& instrument, std::vector<ResolvedSample> samples = { makeSample ("s1") })
    {
        resolved = std::move (samples);
        engine.publish (engine.buildSnapshot (instrument, resolved));
    }

    /** Runs `frames` samples from the engine's current time in blocks of blockSize; events carry absolute times. */
    void run (const std::vector<Event>& events, std::int64_t frames, int blockSize = 64)
    {
        std::vector<Event> block;
        block.reserve (events.size());

        for (std::int64_t done = 0; done < frames;)
        {
            const auto n = (int) std::min<std::int64_t> ({ (std::int64_t) blockSize, frames - done, (std::int64_t) maxBlockSize });
            runBlock (events, n, block);
            done += n;
        }
    }

    /** Runs with block sizes drawn from sizes in turn (cycled). */
    void runSizes (const std::vector<Event>& events, std::int64_t frames, const std::vector<int>& sizes)
    {
        std::vector<Event> block;
        block.reserve (events.size());
        size_t k = 0;

        for (std::int64_t done = 0; done < frames; ++k)
        {
            const auto n = (int) std::min<std::int64_t> ((std::int64_t) sizes[k % sizes.size()], frames - done);
            runBlock (events, n, block);
            done += n;
        }
    }

    void runBlock (const std::vector<Event>& events, int n, std::vector<Event>& block)
    {
        const auto start = engine.time();
        block.clear();
        for (const auto& e : events)
            if ((std::int64_t) e.time >= start && (std::int64_t) e.time < start + n)
            {
                auto local = e;
                local.time = (std::int32_t) ((std::int64_t) e.time - start);
                block.push_back (local);
            }

        OutputBuses out;
        for (size_t b = 0; b < (size_t) numOutputBuses; ++b)
            if (b == 0 || enabledBuses[b])
                out.channels[b] = { buffers[b][0].data(), buffers[b][1].data() };

        for (auto& bus : buffers)
            for (auto& c : bus)
                std::fill (c.begin(), c.begin() + n, 123.0f);

        engine.process (block, context, out, n);

        for (const auto& e : engine.noteEnds())
            ends.push_back ({ e, start + e.time });

        if (record)
            for (size_t b = 0; b < (size_t) numOutputBuses; ++b)
                for (size_t c = 0; c < 2; ++c)
                    if (out.channels[b][0] != nullptr)
                        recorded[b][c].insert (recorded[b][c].end(), buffers[b][c].begin(), buffers[b][c].begin() + n);
    }

    ProbePlayer& player (int slot) { return *players->made[(size_t) slot]; }
    ProbeVoice& voice (int slot) { return *voices->made[(size_t) slot]; }

    /** The slot of the n-th voice started (0 the first). */
    int slotOfStart (int n) const { return log.of (VoiceEvent::Kind::start).at ((size_t) n).slot; }

    int activeVoices() const { return engine.telemetry().activeVoices.load(); }

    struct TimedEnd
    {
        NoteEnd end;
        std::int64_t time;
    };

    double rate;
    int maxBlockSize;
    ProbePlayerFactory* players = nullptr;
    ProbeVoiceFactory* voices = nullptr;
    ProbeStreamPort* stream = nullptr;
    Engine engine;
    EventLog log;
    BlockContext context;
    std::vector<ResolvedSample> resolved;
    std::array<std::array<std::vector<float>, 2>, numOutputBuses> buffers;
    std::array<bool, numOutputBuses> enabledBuses {};
    bool record = false;
    std::array<std::array<std::vector<float>, 2>, numOutputBuses> recorded;
    std::vector<TimedEnd> ends;
};

} // namespace agate::testing
